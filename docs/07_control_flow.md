# Chapter 07: Control Flow

Bytecode runs straight through, one instruction after another, unless an instruction changes the instruction pointer. Every `if`, `while`, `and`, and `or` turns into **jumps**.

## The jump instructions

| Instruction | Effect |
| :--- | :--- |
| `OP_JUMP off` | jump forward `off` bytes |
| `OP_JUMP_IF_FALSE off` | pop the condition; jump forward if it is falsey |
| `OP_JUMP_IF_FALSE_KEEP off` | jump forward if the top value is falsey, without popping it |
| `OP_JUMP_IF_TRUE_KEEP off` | jump forward if the top value is truthy, without popping it |
| `OP_LOOP off` | jump backward `off` bytes |

Offsets are relative, measured from the end of the jump instruction, so the code does not depend on where it sits in the chunk.

## Patching forward jumps

When the compiler emits the jump at the start of an `if`, it does not know yet how long the body will be. So it emits the jump with a placeholder offset and remembers where it is:

```c
static size_t emit_jump(parser_t *p, opcode_t op)
{
    emit(p, (uint8_t)op);
    emit_u16(p, 0xffff);
    return current_chunk(p)->count - 2;
}
```

After compiling the body, it knows the distance and writes it in:

```c
static void patch_jump(parser_t *p, size_t at)
{
    chunk_t *c = current_chunk(p);
    size_t distance = c->count - at - 2; /* from just after the operand */
    ...
    c->code[at] = (uint8_t)(distance >> 8);
    c->code[at + 1] = (uint8_t)(distance & 0xff);
}
```

This technique is called **backpatching**, and it is what makes single-pass compilation of control flow possible.

## if / else

```text
if cond { A } else { B }

      cond
      JUMP_IF_FALSE --+
      A               |
      JUMP --------+  |
  +-> B <----------|--+
  |   ...  <-------+
```

```c
expression(p);
size_t then_jump = emit_jump(p, OP_JUMP_IF_FALSE);
scoped_block(p, "expected '{' after if condition");
if (match(p, TOK_ELSE)) {
    size_t else_jump = emit_jump(p, OP_JUMP);
    patch_jump(p, then_jump);
    ...the else branch...
    patch_jump(p, else_jump);
} else {
    patch_jump(p, then_jump);
}
```

The `JUMP` after `A` skips `B` when `A` ran. `else if` needs no special support: the else branch is simply another `if` statement. The unit test checks the real offsets for `if true { print 1; } else { print 2; }`: the conditional jump at byte 1 goes to 11, the start of the else branch, and the jump at byte 8 goes to 15, just past it.

## while

```text
while cond { body }

  +-> cond
  |   JUMP_IF_FALSE --+
  |   body            |
  +-- LOOP            |
      ... <-----------+
```

```c
size_t loop_start = current_chunk(p)->count;
expression(p);
size_t exit_jump = emit_jump(p, OP_JUMP_IF_FALSE);
scoped_block(p, "expected '{' after while condition");
emit_loop(p, loop_start);
patch_jump(p, exit_jump);
```

The backward jump's target is already known when it is emitted, so `OP_LOOP` needs no patching. It has its own opcode because the offset is unsigned: one opcode jumps forward, the other backward.

## and / or

`and` and `or` are not operators that compute a boolean. They choose an operand, and they **short-circuit**: the right side runs only if it is needed.

```text
a and b      if a is falsey, the result is a; otherwise it is b
a or b       if a is truthy, the result is a; otherwise it is b
```

So `nil or "default"` is `"default"`, `1 and 2` is `2`, and `false and crash()` never calls `crash`. The code:

```text
a and b:                     a or b:
      a                            a
      JUMP_IF_FALSE_KEEP --+       JUMP_IF_TRUE_KEEP --+
      POP                  |       POP                 |
      b                    |       b                   |
      ... <----------------+       ... <---------------+
```

If the jump is taken, `a` stays on the stack as the result. If not, `a` is popped and `b`'s value takes its place. The `KEEP` variants exist for exactly this; `if` and `while` use the popping `OP_JUMP_IF_FALSE`, because their condition is not needed afterwards.
