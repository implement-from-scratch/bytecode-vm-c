#include "vm.h"

#include "compiler.h"

#include <math.h>
#include <stdarg.h>
#include <string.h>

/*
 * The garbage collector's roots: everything the running program can still
 * reach directly. The stack holds locals and temporaries, each frame its
 * function, and the globals table every global's name and value. Anything
 * else (constants, function names) is reached through these.
 */
static void mark_vm_roots(heap_t *h, void *arg)
{
    vm_t *vm = arg;
    for (value_t *v = vm->stack; v < vm->top; v++) {
        heap_mark_value(h, *v);
    }
    for (int i = 0; i < vm->frame_count; i++) {
        heap_mark_object(h, &vm->frames[i].fn->obj);
    }
    for (size_t i = 0; i < vm->globals.count; i++) {
        heap_mark_object(h, &vm->globals.names[i]->obj);
        heap_mark_value(h, vm->globals.values[i]);
    }
}

void vm_init(vm_t *vm, FILE *out, FILE *err)
{
    vm->frame_count = 0;
    vm->top = vm->stack;
    heap_init(&vm->heap);
    vm->heap.mark_roots = mark_vm_roots;
    vm->heap.roots_arg = vm;
    globals_init(&vm->globals);
    vm->out = out;
    vm->err = err;
}

void vm_free(vm_t *vm)
{
    globals_free(&vm->globals);
    heap_free(&vm->heap);
}

/* Prints the message and a trace of the active calls, innermost first, then
 * resets the stack. Every frame's ip must be up to date. */
static vm_result_t runtime_error(vm_t *vm, const char *fmt, ...)
{
    /* Output printed before the error must appear before the message, even
     * when both streams go to the same file. */
    fflush(vm->out);
    va_list ap;
    va_start(ap, fmt);
    fputs("runtime error: ", vm->err);
    vfprintf(vm->err, fmt, ap);
    va_end(ap);
    fputc('\n', vm->err);
    for (int i = vm->frame_count - 1; i >= 0; i--) {
        const frame_t *f = &vm->frames[i];
        size_t at = (size_t)(f->ip - f->fn->chunk.code) - 1; /* the failing instruction */
        fprintf(vm->err,
                "  [line %d] in %s\n",
                f->fn->chunk.lines[at],
                f->fn->name ? f->fn->name->chars : "script");
    }
    vm->top = vm->stack;
    vm->frame_count = 0;
    return VM_RUNTIME_ERROR;
}

/* Pushes a new frame for callee, whose argc arguments are on the stack. */
static bool call_value(vm_t *vm, value_t callee, int argc)
{
    if (!is_obj_type(callee, OBJ_FUNCTION)) {
        runtime_error(vm, "can only call functions, not a %s", value_type_name(callee));
        return false;
    }
    obj_function_t *fn = AS_FUNCTION(callee);
    if (argc != fn->arity) {
        runtime_error(vm,
                      "%s expects %d argument%s but got %d",
                      fn->name ? fn->name->chars : "script",
                      fn->arity,
                      fn->arity == 1 ? "" : "s",
                      argc);
        return false;
    }
    if (vm->frame_count == FRAMES_MAX) {
        runtime_error(vm, "stack overflow (more than %d nested calls)", FRAMES_MAX);
        return false;
    }
    frame_t *frame = &vm->frames[vm->frame_count++];
    frame->fn = fn;
    frame->ip = fn->chunk.code;
    frame->slots = vm->top - argc - 1; /* slot 0 is the callee itself */
    return true;
}

static const char *op_symbol(uint8_t op)
{
    switch (op) {
        case OP_SUBTRACT:
            return "-";
        case OP_MULTIPLY:
            return "*";
        case OP_DIVIDE:
            return "/";
        case OP_MODULO:
            return "%";
        case OP_LESS:
            return "<";
        case OP_LESS_EQUAL:
            return "<=";
        case OP_GREATER:
            return ">";
        default:
            return ">=";
    }
}

static vm_result_t run(vm_t *vm)
{
    frame_t *frame = &vm->frames[vm->frame_count - 1];
    /* The instruction pointer lives in a local while the loop runs, which
     * lets the compiler keep it in a register. It is written back to the
     * frame before anything that needs it there: calls and errors. */
    uint8_t *ip = frame->ip;
    value_t *const stack_end = vm->stack + STACK_MAX;

#define READ_BYTE() (*ip++)
#define READ_U16() (ip += 2, (uint16_t)((ip[-2] << 8) | ip[-1]))
#define SAVE_IP() (frame->ip = ip)
#define FAIL(...)                              \
    do {                                       \
        SAVE_IP();                             \
        return runtime_error(vm, __VA_ARGS__); \
    } while (0)
#define PUSH(v)                     \
    do {                            \
        if (vm->top == stack_end) { \
            FAIL("stack overflow"); \
        }                           \
        *vm->top++ = (v);           \
    } while (0)
#define POP() (*--vm->top)
#define PEEK(n) (vm->top[-1 - (n)])

    for (;;) {
        uint8_t op = READ_BYTE();
        switch (op) {
            case OP_CONSTANT:
                PUSH(frame->fn->chunk.constants.items[READ_U16()]);
                break;
            case OP_NIL:
                PUSH(value_nil());
                break;
            case OP_TRUE:
                PUSH(value_bool(true));
                break;
            case OP_FALSE:
                PUSH(value_bool(false));
                break;
            case OP_POP:
                vm->top--;
                break;
            case OP_GET_LOCAL:
                PUSH(frame->slots[READ_BYTE()]);
                break;
            case OP_SET_LOCAL:
                frame->slots[READ_BYTE()] = PEEK(0);
                break;
            case OP_GET_GLOBAL: {
                uint16_t index = READ_U16();
                value_t v = vm->globals.values[index];
                if (v.type == VAL_UNDEFINED) {
                    FAIL("undefined variable '%s'", vm->globals.names[index]->chars);
                }
                PUSH(v);
                break;
            }
            case OP_SET_GLOBAL: {
                uint16_t index = READ_U16();
                if (vm->globals.values[index].type == VAL_UNDEFINED) {
                    FAIL("undefined variable '%s'", vm->globals.names[index]->chars);
                }
                vm->globals.values[index] = PEEK(0);
                break;
            }
            case OP_DEFINE_GLOBAL:
                vm->globals.values[READ_U16()] = POP();
                break;
            case OP_EQUAL: {
                value_t b = POP();
                value_t a = POP();
                PUSH(value_bool(values_equal(a, b)));
                break;
            }
            case OP_NOT_EQUAL: {
                value_t b = POP();
                value_t a = POP();
                PUSH(value_bool(!values_equal(a, b)));
                break;
            }
            case OP_ADD: {
                value_t b = PEEK(0);
                value_t a = PEEK(1);
                if (a.type == VAL_NUMBER && b.type == VAL_NUMBER) {
                    vm->top--;
                    PEEK(0) = value_number(a.as.number + b.as.number);
                } else if (is_obj_type(a, OBJ_STRING) && is_obj_type(b, OBJ_STRING)) {
                    obj_string_t *s = string_concat(&vm->heap, AS_STRING(a), AS_STRING(b));
                    if (s == NULL) {
                        FAIL("out of memory");
                    }
                    vm->top--;
                    PEEK(0) = value_obj(&s->obj);
                } else {
                    FAIL("operands of '+' must be two numbers or two strings, not %s and %s",
                         value_type_name(a),
                         value_type_name(b));
                }
                break;
            }
            case OP_SUBTRACT:
            case OP_MULTIPLY:
            case OP_DIVIDE:
            case OP_MODULO:
            case OP_LESS:
            case OP_LESS_EQUAL:
            case OP_GREATER:
            case OP_GREATER_EQUAL: {
                value_t b = PEEK(0);
                value_t a = PEEK(1);
                if (a.type != VAL_NUMBER || b.type != VAL_NUMBER) {
                    FAIL("operands of '%s' must be numbers, not %s and %s",
                         op_symbol(op),
                         value_type_name(a),
                         value_type_name(b));
                }
                double x = a.as.number;
                double y = b.as.number;
                value_t r;
                switch (op) {
                    case OP_SUBTRACT:
                        r = value_number(x - y);
                        break;
                    case OP_MULTIPLY:
                        r = value_number(x * y);
                        break;
                    case OP_DIVIDE:
                        r = value_number(x / y);
                        break;
                    case OP_MODULO:
                        r = value_number(fmod(x, y));
                        break;
                    case OP_LESS:
                        r = value_bool(x < y);
                        break;
                    case OP_LESS_EQUAL:
                        r = value_bool(x <= y);
                        break;
                    case OP_GREATER:
                        r = value_bool(x > y);
                        break;
                    default:
                        r = value_bool(x >= y);
                        break;
                }
                vm->top--;
                PEEK(0) = r;
                break;
            }
            case OP_NEGATE:
                if (PEEK(0).type != VAL_NUMBER) {
                    FAIL("operand of '-' must be a number, not %s", value_type_name(PEEK(0)));
                }
                PEEK(0).as.number = -PEEK(0).as.number;
                break;
            case OP_NOT:
                PEEK(0) = value_bool(value_is_falsey(PEEK(0)));
                break;
            case OP_PRINT:
                value_print(vm->out, POP());
                fputc('\n', vm->out);
                break;
            case OP_JUMP: {
                uint16_t offset = READ_U16();
                ip += offset;
                break;
            }
            case OP_JUMP_IF_FALSE: {
                uint16_t offset = READ_U16();
                if (value_is_falsey(POP())) {
                    ip += offset;
                }
                break;
            }
            case OP_JUMP_IF_FALSE_KEEP: {
                uint16_t offset = READ_U16();
                if (value_is_falsey(PEEK(0))) {
                    ip += offset;
                }
                break;
            }
            case OP_JUMP_IF_TRUE_KEEP: {
                uint16_t offset = READ_U16();
                if (!value_is_falsey(PEEK(0))) {
                    ip += offset;
                }
                break;
            }
            case OP_LOOP: {
                uint16_t offset = READ_U16();
                ip -= offset;
                break;
            }
            case OP_CALL: {
                int argc = READ_BYTE();
                SAVE_IP();
                if (!call_value(vm, PEEK(argc), argc)) {
                    return VM_RUNTIME_ERROR;
                }
                frame = &vm->frames[vm->frame_count - 1];
                ip = frame->ip;
                break;
            }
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
            default:
                FAIL("unknown opcode %d", op);
        }
    }

#undef READ_BYTE
#undef READ_U16
#undef SAVE_IP
#undef FAIL
#undef PUSH
#undef POP
#undef PEEK
}

vm_result_t vm_run(vm_t *vm, obj_function_t *script)
{
    vm->top = vm->stack;
    vm->frame_count = 0;
    *vm->top++ = value_obj(&script->obj);
    /* From here on every object is reachable from the roots above, so the
     * collector may run. (During compilation it may not: the functions
     * being compiled are not on the VM's stack yet.) */
    vm->heap.gc_enabled = true;
    if (!call_value(vm, value_obj(&script->obj), 0)) {
        return VM_RUNTIME_ERROR;
    }
    return run(vm);
}

vm_result_t vm_interpret(vm_t *vm, const char *source)
{
    obj_function_t *script = compile(source, &vm->heap, &vm->globals, vm->err);
    if (script == NULL) {
        return VM_COMPILE_ERROR;
    }
    return vm_run(vm, script);
}
