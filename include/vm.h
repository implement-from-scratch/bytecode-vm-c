#ifndef VM_H
#define VM_H

#include "globals.h"
#include "object.h"

#include <stdio.h>

#define FRAMES_MAX 256
#define STACK_MAX (FRAMES_MAX * 256)

/* One active function call. */
typedef struct {
    obj_function_t *fn;
    uint8_t *ip;    /* next instruction to run */
    value_t *slots; /* the frame's first stack slot (the function itself) */
} frame_t;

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

typedef enum { VM_OK, VM_COMPILE_ERROR, VM_RUNTIME_ERROR } vm_result_t;

void vm_init(vm_t *vm, FILE *out, FILE *err);
void vm_free(vm_t *vm);

/* Compiles and runs source. */
vm_result_t vm_interpret(vm_t *vm, const char *source);

/* Runs a script function compiled into this VM's heap and globals. */
vm_result_t vm_run(vm_t *vm, obj_function_t *script);

#endif /* VM_H */
