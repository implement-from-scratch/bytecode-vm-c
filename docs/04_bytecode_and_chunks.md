# Chapter 04: Bytecode and Chunks

Bytecode is the program rewritten as instructions for a simple machine. Each instruction is one byte of **opcode**, saying what to do, followed by zero or more bytes of **operands**. A run of bytecode, with the data it refers to, is a **chunk**.

```c
typedef struct {
    uint8_t *code;
    int *lines; /* source line of each byte, for error messages */
    size_t count;
    size_t cap;
    value_array_t constants;
} chunk_t;
```

Every function has its own chunk; the top-level script is a function too.

## A stack machine

Mini's VM is a **stack machine**. Instructions take their inputs from the top of a value stack and push their results back. `1 + 2 * 3` becomes:

```text
OP_CONSTANT 1      stack: 1
OP_CONSTANT 2      stack: 1 2
OP_CONSTANT 3      stack: 1 2 3
OP_MULTIPLY        stack: 1 6
OP_ADD             stack: 7
```

The order is postfix (reverse Polish) notation: operands first, then the operator. No instruction names a register or a memory address for its inputs, which keeps instructions small and the compiler simple. The alternative, a **register machine** (Lua 5 and Dalvik), names its operands in each instruction, which takes fewer instructions per expression but makes each one bigger and the compiler more complicated.

## Instruction formats

```c
OP_CONSTANT,         /* u16 index: push constants[index] */
...
OP_GET_LOCAL,        /* u8 slot: push the frame's slot */
...
OP_ADD,              /* a b -> a + b (numbers, or two strings joined) */
...
OP_JUMP,             /* u16 offset: jump forward */
```

There are three shapes:

| Shape | Size | Instructions |
| :--- | :--- | :--- |
| opcode only | 1 byte | arithmetic, comparisons, `OP_PRINT`, `OP_RETURN`, ... |
| opcode + u8 | 2 bytes | `OP_GET_LOCAL`, `OP_SET_LOCAL`, `OP_CALL` |
| opcode + u16 | 3 bytes | `OP_CONSTANT`, global variable ops, jumps |

A u16 is written as two bytes, high byte first:

```c
static void emit_u16(parser_t *p, uint16_t v)
{
    emit2(p, (uint8_t)(v >> 8), (uint8_t)(v & 0xff));
}
```

and read back as `(ip[0] << 8) | ip[1]`. Operands sit right after the opcode in the byte stream, unaligned, so they are assembled from bytes rather than read as a `uint16_t` through a cast, which could be an unaligned read.

The operand sizes set the language's limits: 256 locals per function (one byte), 65,536 constants per function and 65,536 globals (two bytes), and jumps of up to 65,535 bytes. The compiler checks each limit and reports an error rather than writing a truncated operand.

## Constants

A number or string literal cannot fit in one byte, so it goes in the chunk's **constant table**, and the instruction refers to it by index. `OP_CONSTANT 3` means "push constant number 3". Functions are constants too: compiling `fn add(...) { ... }` produces a function object, which becomes a constant of the enclosing chunk (chapter 8).

## Line numbers

`chunk_write` stores, for each byte, the line of the source that produced it. That is one `int` per byte, four times the size of the code itself, but simple. Real implementations compress it, for example with run-length encoding, since long runs of bytes share a line. The VM looks the line up only when it reports an error.

## Reading bytecode: the disassembler

`./mini -d` prints each function's bytecode before running it. For this program:

```text
fn add(a, b) {
    return a + b;
}
print add(1, 2);
```

the listing is:

```text
== <script> ==
0000    3 OP_CONSTANT               0 '<fn add>'
0003    | OP_DEFINE_GLOBAL          0 'add'
0006    4 OP_GET_GLOBAL             0 'add'
0009    | OP_CONSTANT               1 '1'
0012    | OP_CONSTANT               2 '2'
0015    | OP_CALL                   2
0017    | OP_PRINT
0018    5 OP_NIL
0019    | OP_RETURN

== add ==
0000    2 OP_GET_LOCAL              1
0002    | OP_GET_LOCAL              2
0004    | OP_ADD
0005    | OP_RETURN
0006    3 OP_NIL
0007    | OP_RETURN
== output ==
3
```

The columns are the byte offset, the source line (`|` when it is the same as the previous instruction's), the opcode, and its operand, with the constant's value or the global's name in quotes. Some things to notice:

- The function's constant is emitted on line 3, where its closing brace is: the compiler emits it after compiling the body.
- Inside `add`, `a` and `b` are slots 1 and 2. Slot 0 holds the function itself (chapter 8).
- Every function ends with `OP_NIL OP_RETURN`, even one that already returned, so running off the end returns `nil`. In `add`, those last two instructions are never reached.
- The script's final `OP_NIL` carries line 5: the compiler emits it after reading the end of the file, which comes after the last newline.

This exact listing is checked by the integration test, so it stays true as the compiler changes.
