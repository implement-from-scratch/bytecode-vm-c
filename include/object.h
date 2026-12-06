#ifndef OBJECT_H
#define OBJECT_H

#include "chunk.h"
#include "value.h"

/*
 * Heap objects. Every object starts with obj_t, so a pointer to any object
 * can be treated as an obj_t * to read its type. All objects are linked
 * into their heap's list and freed together when the heap is freed.
 */

typedef enum { OBJ_STRING, OBJ_FUNCTION } obj_type_t;

struct obj {
    obj_type_t type;
    struct obj *next; /* every object in the heap, newest first */
};

typedef struct {
    obj_t obj;
    size_t len;
    char chars[]; /* len bytes plus a terminating NUL */
} obj_string_t;

typedef struct {
    obj_t obj;
    int arity;
    chunk_t chunk;
    obj_string_t *name; /* NULL for the top-level script */
} obj_function_t;

typedef struct {
    obj_t *objects;
    size_t count;
} heap_t;

void heap_init(heap_t *h);
void heap_free(heap_t *h);

/* Each returns NULL when out of memory. */
obj_string_t *string_new(heap_t *h, const char *chars, size_t len);
obj_string_t *string_concat(heap_t *h, const obj_string_t *a, const obj_string_t *b);
obj_function_t *function_new(heap_t *h);

static inline bool is_obj_type(value_t v, obj_type_t type)
{
    return v.type == VAL_OBJ && v.as.obj->type == type;
}

#define AS_STRING(v) ((obj_string_t *)(v).as.obj)
#define AS_FUNCTION(v) ((obj_function_t *)(v).as.obj)

#endif /* OBJECT_H */
