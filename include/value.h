#ifndef VALUE_H
#define VALUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/*
 * A Mini value. Numbers, booleans, and nil live directly in the struct;
 * strings and functions live on the heap and the value points at them.
 */

typedef struct obj obj_t;

typedef enum {
    VAL_NIL,
    VAL_BOOL,
    VAL_NUMBER,
    VAL_OBJ,
    VAL_UNDEFINED /* only in the globals table: declared but not yet defined */
} value_type_t;

typedef struct {
    value_type_t type;
    union {
        bool boolean;
        double number;
        obj_t *obj;
    } as;
} value_t;

static inline value_t value_nil(void)
{
    value_t v = {.type = VAL_NIL, .as.number = 0};
    return v;
}

static inline value_t value_bool(bool b)
{
    value_t v = {.type = VAL_BOOL, .as.boolean = b};
    return v;
}

static inline value_t value_number(double n)
{
    value_t v = {.type = VAL_NUMBER, .as.number = n};
    return v;
}

static inline value_t value_obj(obj_t *o)
{
    value_t v = {.type = VAL_OBJ, .as.obj = o};
    return v;
}

/* nil and false are false; every other value is true. */
bool value_is_falsey(value_t v);

/* Values of different types are never equal; strings compare by content. */
bool values_equal(value_t a, value_t b);

void value_print(FILE *out, value_t v);

/* "number", "string", ... for error messages. */
const char *value_type_name(value_t v);

/* A growable array of values (a chunk's constants). */
typedef struct {
    value_t *items;
    size_t count;
    size_t cap;
} value_array_t;

void value_array_init(value_array_t *a);
void value_array_free(value_array_t *a);
bool value_array_push(value_array_t *a, value_t v);

#endif /* VALUE_H */
