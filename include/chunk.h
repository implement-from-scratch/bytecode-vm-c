#ifndef CHUNK_H
#define CHUNK_H

#include "value.h"

#include <stdint.h>

/*
 * Bytecode. Each instruction is a one-byte opcode followed by its operands.
 * u8 and u16 operands are written after the opcode; u16 is big-endian.
 */
typedef enum {
    OP_CONSTANT,           /* u16 index: push constants[index] */
    OP_NIL,                /* push nil */
    OP_TRUE,               /* push true */
    OP_FALSE,              /* push false */
    OP_POP,                /* discard the top value */
    OP_GET_LOCAL,          /* u8 slot: push the frame's slot */
    OP_SET_LOCAL,          /* u8 slot: store the top value in the slot (keep it) */
    OP_GET_GLOBAL,         /* u16 index: push globals[index] */
    OP_SET_GLOBAL,         /* u16 index: store the top value (keep it) */
    OP_DEFINE_GLOBAL,      /* u16 index: pop into globals[index] */
    OP_EQUAL,              /* a b -> a == b */
    OP_NOT_EQUAL,          /* a b -> a != b */
    OP_LESS,               /* a b -> a < b (numbers) */
    OP_LESS_EQUAL,         /* a b -> a <= b */
    OP_GREATER,            /* a b -> a > b */
    OP_GREATER_EQUAL,      /* a b -> a >= b */
    OP_ADD,                /* a b -> a + b (numbers, or two strings joined) */
    OP_SUBTRACT,           /* a b -> a - b */
    OP_MULTIPLY,           /* a b -> a * b */
    OP_DIVIDE,             /* a b -> a / b */
    OP_MODULO,             /* a b -> fmod(a, b) */
    OP_NEGATE,             /* a -> -a */
    OP_NOT,                /* a -> !a */
    OP_PRINT,              /* pop and print */
    OP_JUMP,               /* u16 offset: jump forward */
    OP_JUMP_IF_FALSE,      /* u16 offset: pop; jump forward if falsey */
    OP_JUMP_IF_FALSE_KEEP, /* u16 offset: jump forward if the top is falsey (no pop) */
    OP_JUMP_IF_TRUE_KEEP,  /* u16 offset: jump forward if the top is truthy (no pop) */
    OP_LOOP,               /* u16 offset: jump backward */
    OP_CALL,               /* u8 argc: call the value below the arguments */
    OP_RETURN              /* pop the result, leave the frame, push the result */
} opcode_t;

typedef struct {
    uint8_t *code;
    int *lines; /* source line of each byte, for error messages */
    size_t count;
    size_t cap;
    value_array_t constants;
} chunk_t;

void chunk_init(chunk_t *c);
void chunk_free(chunk_t *c);

/* Appends one byte. Returns false when out of memory. */
bool chunk_write(chunk_t *c, uint8_t byte, int line);

/* Adds a constant and returns its index, or -1 when out of memory. */
long chunk_add_constant(chunk_t *c, value_t v);

#endif /* CHUNK_H */
