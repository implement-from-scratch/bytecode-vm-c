# Chapter 06: Variables and Scope

Mini has two kinds of variables, and the compiler treats them completely differently. **Globals**, declared at the top level, live in a table and are found by index. **Locals**, declared inside a block or a function, live on the VM's stack and are found by slot number. In both cases the name is gone by the time the program runs.

## Globals by index

A tree-walking interpreter often looks globals up by name in a hash table at run time. Mini resolves each name to a number at compile time:

```c
long globals_index(globals_t *g, heap_t *heap, const char *name, size_t len);
```

The first time the compiler sees a global name, anywhere, it adds it to the table and gets an index; every later mention gets the same index. The instructions carry the index:

```text
let count = 0;        OP_CONSTANT 0 '0'
                      OP_DEFINE_GLOBAL 0 'count'
count = count + 1;    OP_GET_GLOBAL 0 'count'
                      OP_CONSTANT 1 '1'
                      OP_ADD
                      OP_SET_GLOBAL 0 'count'
                      OP_POP
```

At run time `OP_GET_GLOBAL 0` is an array access. The table keeps the names only for error messages.

A name may be used before its `let` runs. That is what lets two functions call each other:

```text
fn is_even(n) { if n == 0 { return true; } return is_odd(n - 1); }
fn is_odd(n)  { if n == 0 { return false; } return is_even(n - 1); }
```

When `is_even` is compiled, `is_odd` gets its index even though it is not defined yet. Each slot starts as `VAL_UNDEFINED`, and reading or assigning an undefined slot is a runtime error:

```text
runtime error: undefined variable 'nope'
```

## Locals are stack slots

Inside a function, the stack holds the function's values in order: the function itself, its parameters, then its locals, then temporary values of the expression being evaluated. A local variable is just a position on that stack:

```text
fn area(w, h) {        stack while the body runs:
    let a = w * h;     [ area | w | h | a | (temporaries) ]
    return a;            slot 0   1   2   3
}
```

The compiler keeps a list of the locals in scope, in the order they were declared, which mirrors their order on the stack:

```c
typedef struct {
    token_t name;
    int depth; /* scope depth, or -1 while its initializer is compiled */
} local_t;
```

A variable reference searches the list from the end, so an inner declaration shadows an outer one with the same name, and turns into the slot number:

```text
let a = w * h;   OP_GET_LOCAL 1, OP_GET_LOCAL 2, OP_MULTIPLY   (result stays: it is slot 3)
return a;        OP_GET_LOCAL 3, OP_RETURN
```

Declaring a local emits no store instruction at all. The initializer's value is pushed on the stack, and the place it lands is the new variable's slot. `define_variable` only marks the local as ready.

## Scopes end with pops

A block's locals are the top values on the stack, so leaving the block means popping them:

```c
static void end_scope(parser_t *p)
{
    fn_compiler_t *fc = p->fc;
    fc->depth--;
    /* The block's locals are the top values on the stack: pop them. */
    while (fc->nlocals > 0 && fc->locals[fc->nlocals - 1].depth > fc->depth) {
        emit(p, OP_POP);
        fc->nlocals--;
    }
}
```

The unit test for `{ let a = 1; let b = a; print b; }` checks for exactly two `OP_POP`s at the end.

## Rules the compiler enforces

- **No redeclaration in the same scope.** `{ let a = 1; let a = 2; }` is an error; declaring `a` in an inner block is shadowing and is allowed. The check walks back through the locals until it reaches one from an enclosing scope.
- **No reading a variable in its own initializer.** In `{ let a = a; }`, which `a` is meant? A local is marked with depth -1 while its initializer is compiled, and a reference to it in that state is an error: `cannot read 'a' in its own initializer`. At the top level, `let x = x;` compiles, and fails at run time with `undefined variable 'x'`, the global rule above.
- **At most 256 locals per function**, because the slot operand is one byte.

## No closures

A function may use its parameters, its own locals, and globals, but not a local of a function that encloses it:

```text
fn outer() {
    let x = 1;
    fn inner() { return x; }   # error
}
```

```text
error at 'x': 'x' is a local variable of an enclosing function (Mini has no closures)
```

The reason is lifetime. `x` lives in `outer`'s stack slots, which are discarded when `outer` returns, but `inner` might be returned and called later. Supporting this requires moving such variables off the stack when their function returns ("upvalues", in Lua's terms). Chapter 10 sketches how.
