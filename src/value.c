#include "value.h"

#include "object.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

bool value_is_falsey(value_t v)
{
    return v.type == VAL_NIL || (v.type == VAL_BOOL && !v.as.boolean);
}

bool values_equal(value_t a, value_t b)
{
    if (a.type != b.type) {
        return false;
    }
    switch (a.type) {
        case VAL_NIL:
        case VAL_UNDEFINED:
            return true;
        case VAL_BOOL:
            return a.as.boolean == b.as.boolean;
        case VAL_NUMBER:
            return a.as.number == b.as.number;
        case VAL_OBJ:
            if (is_obj_type(a, OBJ_STRING) && is_obj_type(b, OBJ_STRING)) {
                const obj_string_t *x = AS_STRING(a);
                const obj_string_t *y = AS_STRING(b);
                return x->len == y->len && memcmp(x->chars, y->chars, x->len) == 0;
            }
            return a.as.obj == b.as.obj;
    }
    return false;
}

static void print_number(FILE *out, double n)
{
    if (isnan(n)) {
        fputs("nan", out);
    } else if (isinf(n)) {
        fputs(n > 0 ? "inf" : "-inf", out);
    } else if (n == floor(n) && fabs(n) < 1e15) {
        fprintf(out, "%.0f", n); /* whole numbers print without a fraction */
    } else {
        fprintf(out, "%.14g", n);
    }
}

void value_print(FILE *out, value_t v)
{
    switch (v.type) {
        case VAL_NIL:
            fputs("nil", out);
            break;
        case VAL_BOOL:
            fputs(v.as.boolean ? "true" : "false", out);
            break;
        case VAL_NUMBER:
            print_number(out, v.as.number);
            break;
        case VAL_UNDEFINED:
            fputs("<undefined>", out);
            break;
        case VAL_OBJ:
            if (is_obj_type(v, OBJ_STRING)) {
                fwrite(AS_STRING(v)->chars, 1, AS_STRING(v)->len, out);
            } else {
                const obj_function_t *f = AS_FUNCTION(v);
                if (f->name) {
                    fprintf(out, "<fn %s>", f->name->chars);
                } else {
                    fputs("<script>", out);
                }
            }
            break;
    }
}

const char *value_type_name(value_t v)
{
    switch (v.type) {
        case VAL_NIL:
            return "nil";
        case VAL_BOOL:
            return "boolean";
        case VAL_NUMBER:
            return "number";
        case VAL_UNDEFINED:
            return "undefined";
        case VAL_OBJ:
            return is_obj_type(v, OBJ_STRING) ? "string" : "function";
    }
    return "unknown";
}

void value_array_init(value_array_t *a)
{
    a->items = NULL;
    a->count = 0;
    a->cap = 0;
}

void value_array_free(value_array_t *a)
{
    free(a->items);
    value_array_init(a);
}

bool value_array_push(value_array_t *a, value_t v)
{
    if (a->count == a->cap) {
        size_t cap = a->cap ? a->cap * 2 : 8;
        value_t *items = realloc(a->items, cap * sizeof(*items));
        if (items == NULL) {
            return false;
        }
        a->items = items;
        a->cap = cap;
    }
    a->items[a->count++] = v;
    return true;
}
