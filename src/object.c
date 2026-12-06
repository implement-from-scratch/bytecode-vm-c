#include "object.h"

#include <stdlib.h>
#include <string.h>

void heap_init(heap_t *h)
{
    h->objects = NULL;
    h->count = 0;
}

static void link_object(heap_t *h, obj_t *o, obj_type_t type)
{
    o->type = type;
    o->next = h->objects;
    h->objects = o;
    h->count++;
}

static obj_string_t *string_alloc(heap_t *h, size_t len)
{
    obj_string_t *s = malloc(sizeof(obj_string_t) + len + 1);
    if (s == NULL) {
        return NULL;
    }
    s->len = len;
    s->chars[len] = '\0';
    link_object(h, &s->obj, OBJ_STRING);
    return s;
}

obj_string_t *string_new(heap_t *h, const char *chars, size_t len)
{
    obj_string_t *s = string_alloc(h, len);
    if (s) {
        memcpy(s->chars, chars, len);
    }
    return s;
}

obj_string_t *string_concat(heap_t *h, const obj_string_t *a, const obj_string_t *b)
{
    obj_string_t *s = string_alloc(h, a->len + b->len);
    if (s) {
        memcpy(s->chars, a->chars, a->len);
        memcpy(s->chars + a->len, b->chars, b->len);
    }
    return s;
}

obj_function_t *function_new(heap_t *h)
{
    obj_function_t *f = malloc(sizeof(*f));
    if (f == NULL) {
        return NULL;
    }
    f->arity = 0;
    f->name = NULL;
    chunk_init(&f->chunk);
    link_object(h, &f->obj, OBJ_FUNCTION);
    return f;
}

void heap_free(heap_t *h)
{
    obj_t *o = h->objects;
    while (o) {
        obj_t *next = o->next;
        if (o->type == OBJ_FUNCTION) {
            chunk_free(&((obj_function_t *)o)->chunk);
        }
        free(o);
        o = next;
    }
    heap_init(h);
}
