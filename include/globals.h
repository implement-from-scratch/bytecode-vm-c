#ifndef GLOBALS_H
#define GLOBALS_H

#include "object.h"

/*
 * Global variables. The compiler turns every global name into an index
 * into this table, so at run time a global is read by index, with no name
 * lookup. A slot is VAL_UNDEFINED until a `let` or `fn` at the top level
 * runs and defines it.
 */
typedef struct {
    obj_string_t **names;
    value_t *values;
    size_t count;
    size_t cap;
} globals_t;

void globals_init(globals_t *g);
void globals_free(globals_t *g); /* the name strings belong to the heap */

/* The index of name, adding it (undefined) if it is new. Returns -1 when
 * out of memory. */
long globals_index(globals_t *g, heap_t *heap, const char *name, size_t len);

#endif /* GLOBALS_H */
