#ifndef OBJECT_H
#define OBJECT_H

#include "chunk.h"
#include "value.h"

/*
 * Heap objects. Every object starts with obj_t, so a pointer to any object
 * can be treated as an obj_t * to read its type. All objects are linked
 * into their heap's list. The garbage collector frees the ones the program
 * can no longer reach; heap_free frees the rest at the end.
 */

typedef enum { OBJ_STRING, OBJ_FUNCTION } obj_type_t;

struct obj {
    obj_type_t type;
    bool marked;      /* reached during the current collection */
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

typedef struct heap heap_t;

/* Marks every root (with heap_mark_value or heap_mark_object). */
typedef void (*heap_roots_fn)(heap_t *h, void *arg);

struct heap {
    obj_t *objects;
    size_t count;    /* objects in the list */
    size_t bytes;    /* bytes those objects take */
    size_t next_gc;  /* collect when an allocation would pass this */
    bool gc_enabled; /* off while compiling: the compiler's objects have no roots yet */
    bool stress;     /* collect before every allocation (for tests) */
    heap_roots_fn mark_roots;
    void *roots_arg;
    obj_t **gray; /* marked objects whose references are not yet followed */
    size_t gray_count;
    size_t gray_cap;
    size_t collections; /* statistics */
    size_t objects_freed;
};

void heap_init(heap_t *h);
void heap_free(heap_t *h);

/* Mark and sweep: frees every object not reachable from the roots. */
void heap_collect(heap_t *h);

/* For heap_roots_fn: marks a value or object as reachable. */
void heap_mark_value(heap_t *h, value_t v);
void heap_mark_object(heap_t *h, obj_t *o);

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
