#include "chunk.h"

#include <stdlib.h>

void chunk_init(chunk_t *c)
{
    c->code = NULL;
    c->lines = NULL;
    c->count = 0;
    c->cap = 0;
    value_array_init(&c->constants);
}

void chunk_free(chunk_t *c)
{
    free(c->code);
    free(c->lines);
    value_array_free(&c->constants);
    chunk_init(c);
}

bool chunk_write(chunk_t *c, uint8_t byte, int line)
{
    if (c->count == c->cap) {
        size_t cap = c->cap ? c->cap * 2 : 64;
        uint8_t *code = realloc(c->code, cap);
        if (code == NULL) {
            return false;
        }
        c->code = code;
        int *lines = realloc(c->lines, cap * sizeof(*lines));
        if (lines == NULL) {
            return false;
        }
        c->lines = lines;
        c->cap = cap;
    }
    c->code[c->count] = byte;
    c->lines[c->count] = line;
    c->count++;
    return true;
}

long chunk_add_constant(chunk_t *c, value_t v)
{
    if (!value_array_push(&c->constants, v)) {
        return -1;
    }
    return (long)c->constants.count - 1;
}
