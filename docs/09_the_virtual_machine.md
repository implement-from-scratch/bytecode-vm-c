# Chapter 09: The Virtual Machine

The VM is one function, `run`, with a loop around a `switch`: read an opcode, do what it says, repeat. Everything else in this guide exists to feed it.

## State

```c
typedef struct {
    frame_t frames[FRAMES_MAX];
    int frame_count;
    value_t stack[STACK_MAX];
    value_t *top; /* the next free slot */
    heap_t heap;
    globals_t globals;
    FILE *out; /* where print writes */
    FILE *err; /* where errors go */
} vm_t;
```

The stack is a fixed array of 65,536 values (1 MiB), and frames are a fixed array of 256. `main` keeps the VM in a static variable, because 1 MiB is too large for a function's stack frame on some systems.

`out` and `err` are where `print` and error messages go. `main` passes `stdout` and `stderr`; the unit tests pass memory streams from `open_memstream`, so they can check exactly what a program printed.

## The dispatch loop

```c
for (;;) {
    uint8_t op = READ_BYTE();
    switch (op) {
        case OP_CONSTANT:
            PUSH(frame->fn->chunk.constants.items[READ_U16()]);
            break;
        ...
        case OP_ADD: {
            ...
        }
        ...
    }
}
```

This is called **switch dispatch**. Compilers turn a dense `switch` into a jump table, so each instruction costs a bounds check, an indirect jump, and the work itself.

## The instruction pointer in a local

```c
uint8_t *ip = frame->ip;
...
#define READ_BYTE() (*ip++)
```

Every instruction reads at least one byte. Keeping `ip` in a local variable, rather than going through `frame->ip` each time, lets the C compiler keep it in a register. The price is discipline: whenever something else needs the frame's `ip` (a call, which saves where to return to, or an error, which reports the line), it must be written back first:

```c
#define SAVE_IP() (frame->ip = ip)
```

## Stack operations

```c
#define PUSH(v)                       \
    do {                              \
        if (vm->top == stack_end) {   \
            FAIL("stack overflow");   \
        }                             \
        *vm->top++ = (v);             \
    } while (0)
#define POP() (*--vm->top)
#define PEEK(n) (vm->top[-1 - (n)])
```

Binary operators work in place where they can: read the two operands with `PEEK`, drop one slot, and overwrite the other with the result. That skips a pop and a push.

## Types are checked at run time

Mini is dynamically typed, so the VM checks operand types on every operation:

```c
case OP_ADD: {
    value_t b = PEEK(0);
    value_t a = PEEK(1);
    if (a.type == VAL_NUMBER && b.type == VAL_NUMBER) {
        vm->top--;
        PEEK(0) = value_number(a.as.number + b.as.number);
    } else if (is_obj_type(a, OBJ_STRING) && is_obj_type(b, OBJ_STRING)) {
        ...join them...
    } else {
        FAIL("operands of '+' must be two numbers or two strings, not %s and %s",
             value_type_name(a),
             value_type_name(b));
    }
    break;
}
```

These checks are where dynamic languages spend much of their time, and where JIT compilers win: having seen that `a + b` always adds numbers, they generate code that checks once and adds directly.

## Runtime errors

```c
static vm_result_t runtime_error(vm_t *vm, const char *fmt, ...)
{
    /* Output printed before the error must appear before the message, even
     * when both streams go to the same file. */
    fflush(vm->out);
    ...print "runtime error: " and the message...
    for (int i = vm->frame_count - 1; i >= 0; i--) {
        const frame_t *f = &vm->frames[i];
        size_t at = (size_t)(f->ip - f->fn->chunk.code) - 1; /* the failing instruction */
        fprintf(vm->err,
                "  [line %d] in %s\n",
                f->fn->chunk.lines[at],
                f->fn->name ? f->fn->name->chars : "script");
    }
    ...
}
```

The trace walks the frames from the innermost out and looks up the line of the instruction each one was running, using the line table from chapter 4. Every frame's `ip` points just past its current instruction, so `ip - 1` is inside it:

```text
before
runtime error: operands of '/' must be numbers, not number and string
  [line 4] in divide
  [line 7] in average
  [line 10] in script
```

`fflush(vm->out)` comes first so that output printed before the error appears before the message, even when both streams go to one file, as in the integration test.

## Exit codes

`main` reads the whole program into memory, compiles it, and runs it. It exits with 0 on success, 65 after a compile error, 70 after a runtime error, 66 if the file cannot be read, and 64 for bad arguments. These are the `sysexits.h` conventions, and scripts that run `mini` can tell the cases apart.
