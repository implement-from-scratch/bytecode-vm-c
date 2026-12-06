#include "globals.h"

#include <stdlib.h>
#include <string.h>

void globals_init(globals_t *g)
{
    g->names = NULL;
    g->values = NULL;
    g->count = 0;
    g->cap = 0;
}

void globals_free(globals_t *g)
{
    free(g->names);
    free(g->values);
    globals_init(g);
}

long globals_index(globals_t *g, heap_t *heap, const char *name, size_t len)
{
    /* A linear search is fine: it runs at compile time, once per mention
     * of a global name, never while the program runs. */
    for (size_t i = 0; i < g->count; i++) {
        if (g->names[i]->len == len && memcmp(g->names[i]->chars, name, len) == 0) {
            return (long)i;
        }
    }
    if (g->count == g->cap) {
        size_t cap = g->cap ? g->cap * 2 : 16;
        obj_string_t **names = realloc(g->names, cap * sizeof(*names));
        if (names == NULL) {
            return -1;
        }
        g->names = names;
        value_t *values = realloc(g->values, cap * sizeof(*values));
        if (values == NULL) {
            return -1;
        }
        g->values = values;
        g->cap = cap;
    }
    obj_string_t *s = string_new(heap, name, len);
    if (s == NULL) {
        return -1;
    }
    g->names[g->count] = s;
    g->values[g->count].type = VAL_UNDEFINED;
    g->values[g->count].as.number = 0;
    return (long)g->count++;
}
