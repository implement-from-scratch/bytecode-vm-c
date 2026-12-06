# Chapter 08: Functions and Calls

A function in Mini is a value: an object holding its own chunk of bytecode, its name, and its number of parameters.

```c
typedef struct {
    obj_t obj;
    int arity;
    chunk_t chunk;
    obj_string_t *name; /* NULL for the top-level script */
} obj_function_t;
```

## Compiling a function

Each function gets its own compiler state, with its own locals and its own chunk to emit into:

```c
typedef struct fn_compiler {
    struct fn_compiler *enclosing;
    obj_function_t *fn;
    bool is_script;
    local_t locals[MAX_LOCALS];
    int nlocals;
    int depth; /* 0 is the top level of the script */
} fn_compiler_t;
```

When the parser meets `fn`, it pushes a new `fn_compiler_t` (on the C stack, linked to the enclosing one), declares the parameters as the function's first locals, and compiles the body into the new chunk. At the closing brace it pops back to the enclosing compiler and emits the finished function as a constant there:

```c
obj_function_t *fn = end_function(p);
emit_constant(p, value_obj(&fn->obj));
```

So `fn add(a, b) { ... }` at the top level compiles to "push this function object; store it in global `add`", exactly like `let add = <function>;`. Functions are created at compile time; running the declaration just binds the name.

## The call stack

The VM keeps one **call frame** per active call:

```c
typedef struct {
    obj_function_t *fn;
    uint8_t *ip;     /* next instruction to run */
    value_t *slots;  /* the frame's first stack slot (the function itself) */
} frame_t;
```

All frames share the one value stack. A frame's `slots` pointer marks where its window on the stack begins. `OP_GET_LOCAL 2` reads `frame->slots[2]`, so the same instruction reaches the right variable no matter how deep the call is.

## Calling

To call `add(1, 2)`, the caller pushes the function, then the arguments, then runs `OP_CALL 2`:

```text
before OP_CALL 2:      [ ... | add | 1 | 2 ]
                              ^
                              new frame's slots (top - argc - 1)
```

```c
frame_t *frame = &vm->frames[vm->frame_count++];
frame->fn = fn;
frame->ip = fn->chunk.code;
frame->slots = vm->top - argc - 1; /* slot 0 is the callee itself */
```

Nothing is copied. The arguments the caller pushed are already where the callee expects its parameters, in slots 1 and 2; the function value sits in slot 0. This is why the compiler reserves local slot 0 in every function, with an empty name nobody can refer to.

Before pushing the frame, `call_value` checks three things, each a runtime error:

- the value is a function (`can only call functions, not a number`),
- the argument count matches (`f expects 2 arguments but got 1`),
- there is room for another frame (`stack overflow (more than 256 nested calls)`).

## Returning

```c
case OP_RETURN: {
    value_t result = POP();
    vm->frame_count--;
    if (vm->frame_count == 0) {
        vm->top = vm->stack;
        return VM_OK;
    }
    /* Drop the callee, its arguments, and its locals at once. */
    vm->top = frame->slots;
    *vm->top++ = result;
    frame = &vm->frames[vm->frame_count - 1];
    ip = frame->ip;
    break;
}
```

Setting `top` back to the frame's first slot discards the function value, the arguments, the locals, and anything else the call left on the stack, in one assignment. Then the result goes where the function value was, which is exactly where the caller expects the value of the call expression. Execution continues in the caller at the instruction after its `OP_CALL`, saved in its frame.

When the frame that returns is the script's, the program is finished.

## Recursion

Recursion needs nothing special. `fib` calls look up the global `fib`, push it, and call it, and each call gets a fresh frame with its own `n` in its own slot 1:

```text
fib(3) calls fib(2):
[ script | fib | 3 | fib | 2 ]
           frame 1      frame 2
           slots        slots
```

The integration test computes `fib(25)`, 242,785 calls. Unbounded recursion stops at 256 frames with a stack overflow error and a trace of every frame.

## Limits

A function has at most 255 parameters and a call passes at most 255 arguments (the `OP_CALL` operand is one byte). Function declarations may nest up to 16 deep, because each nesting level puts a `fn_compiler_t` of about 10 KiB on the C stack.
