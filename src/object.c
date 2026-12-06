#include "object.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The first collection happens after 1 MiB; after each one, the next
 * happens when the heap has doubled from what survived. */
#define GC_MIN_BYTES (1024 * 1024)
#define GC_GROWTH 2

void heap_init(heap_t *h)
{
    memset(h, 0, sizeof(*h));
    h->next_gc = GC_MIN_BYTES;
}

static size_t object_size(const obj_t *o)
{
    if (o->type == OBJ_STRING) {
        return sizeof(obj_string_t) + ((const obj_string_t *)o)->len + 1;
    }
    return sizeof(obj_function_t);
}

/* Called before every allocation: collects when the heap has grown past
 * its threshold, so the program runs in bounded memory. */
static void before_alloc(heap_t *h, size_t size)
{
    if (h->gc_enabled && h->mark_roots && (h->stress || h->bytes + size > h->next_gc)) {
        heap_collect(h);
    }
}

static void link_object(heap_t *h, obj_t *o, obj_type_t type, size_t size)
{
    o->type = type;
    o->marked = false;
    o->next = h->objects;
    h->objects = o;
    h->count++;
    h->bytes += size;
}

static obj_string_t *string_alloc(heap_t *h, size_t len)
{
    size_t size = sizeof(obj_string_t) + len + 1;
    before_alloc(h, size);
    obj_string_t *s = malloc(size);
    if (s == NULL) {
        return NULL;
    }
    s->len = len;
    s->chars[len] = '\0';
    link_object(h, &s->obj, OBJ_STRING, size);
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
    /* a and b must stay reachable through a collection here: the VM keeps
     * both operands on its stack until the result replaces them. */
    obj_string_t *s = string_alloc(h, a->len + b->len);
    if (s) {
        memcpy(s->chars, a->chars, a->len);
        memcpy(s->chars + a->len, b->chars, b->len);
    }
    return s;
}

obj_function_t *function_new(heap_t *h)
{
    before_alloc(h, sizeof(obj_function_t));
    obj_function_t *f = malloc(sizeof(*f));
    if (f == NULL) {
        return NULL;
    }
    f->arity = 0;
    f->name = NULL;
    chunk_init(&f->chunk);
    link_object(h, &f->obj, OBJ_FUNCTION, sizeof(obj_function_t));
    return f;
}

static void free_object(heap_t *h, obj_t *o)
{
    h->bytes -= object_size(o);
    h->count--;
    if (o->type == OBJ_FUNCTION) {
        chunk_free(&((obj_function_t *)o)->chunk);
    }
    free(o);
}

void heap_free(heap_t *h)
{
    obj_t *o = h->objects;
    while (o) {
        obj_t *next = o->next;
        free_object(h, o);
        o = next;
    }
    free(h->gray);
    heap_init(h);
}

/* ---- the collector ------------------------------------------------------ */

void heap_mark_object(heap_t *h, obj_t *o)
{
    if (o == NULL || o->marked) {
        return; /* already reached: stops cycles and repeated work */
    }
    o->marked = true;
    /* Gray: marked, but the objects it refers to are not marked yet. */
    if (h->gray_count == h->gray_cap) {
        size_t cap = h->gray_cap ? h->gray_cap * 2 : 64;
        obj_t **gray = realloc(h->gray, cap * sizeof(*gray));
        if (gray == NULL) {
            /* Without the worklist the mark is incomplete, and sweeping
             * would free live objects. Stopping is the only safe choice. */
            fputs("out of memory during garbage collection\n", stderr);
            abort();
        }
        h->gray = gray;
        h->gray_cap = cap;
    }
    h->gray[h->gray_count++] = o;
}

void heap_mark_value(heap_t *h, value_t v)
{
    if (v.type == VAL_OBJ) {
        heap_mark_object(h, v.as.obj);
    }
}

/* Marks everything o refers to, turning it from gray to black. */
static void blacken(heap_t *h, obj_t *o)
{
    if (o->type == OBJ_FUNCTION) {
        obj_function_t *f = (obj_function_t *)o;
        if (f->name) {
            heap_mark_object(h, &f->name->obj);
        }
        for (size_t i = 0; i < f->chunk.constants.count; i++) {
            heap_mark_value(h, f->chunk.constants.items[i]);
        }
    }
    /* Strings refer to nothing. */
}

static void sweep(heap_t *h)
{
    obj_t **link = &h->objects;
    while (*link) {
        obj_t *o = *link;
        if (o->marked) {
            o->marked = false; /* ready for the next collection */
            link = &o->next;
        } else {
            *link = o->next;
            free_object(h, o);
            h->objects_freed++;
        }
    }
}

void heap_collect(heap_t *h)
{
    if (h->mark_roots) {
        h->mark_roots(h, h->roots_arg);
    }
    while (h->gray_count > 0) {
        blacken(h, h->gray[--h->gray_count]);
    }
    sweep(h);
    h->next_gc = h->bytes * GC_GROWTH;
    if (h->next_gc < GC_MIN_BYTES) {
        h->next_gc = GC_MIN_BYTES;
    }
    h->collections++;
}
