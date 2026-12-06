# Chapter 02: Values

Every variable, every stack slot, and every constant in Mini holds a **value**. Mini is dynamically typed: a variable can hold a number now and a string later, so a value must carry its type with it.

## A tagged union

```c
typedef struct {
    value_type_t type;
    union {
        bool boolean;
        double number;
        obj_t *obj;
    } as;
} value_t;
```

The `type` field is the **tag**; the union holds the payload, and only the member matching the tag is meaningful. On x86-64 this is 16 bytes: 4 for the tag, 4 of padding, and 8 for the largest member. Values are copied freely, by value, like `int`s.

Small values (numbers, booleans, `nil`) live entirely inside the struct. Strings and functions do not fit, so the value holds a pointer to a heap object instead.

`VAL_UNDEFINED` is not a Mini value. It marks a global variable whose name the compiler has seen but whose `let` has not run yet (chapter 6).

Real implementations often squeeze values into 8 bytes. **NaN boxing** uses the fact that a 64-bit double has trillions of bit patterns that all mean "not a number": a pointer or a boolean can be hidden inside one of them. It halves the size of every value, at the cost of bit manipulation on every access. The tagged union is the clear version.

## Truth and equality

```c
bool value_is_falsey(value_t v)
{
    return v.type == VAL_NIL || (v.type == VAL_BOOL && !v.as.boolean);
}
```

Only `nil` and `false` are false; `0` and `""` are true. `values_equal` returns false for values of different types (`1 == "1"` is false, with no conversion), compares numbers with `==`, and compares strings by their bytes.

## Heap objects

```c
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
```

Every object type begins with an `obj_t`. A pointer to an `obj_string_t` is therefore also a valid pointer to its first member, an `obj_t`, which C guarantees. The VM can look at `o->type` without knowing the object's type in advance, then cast to the right struct. This is how C does a small form of inheritance.

A string stores its characters in the same allocation as its header, using a flexible array member, so creating a string is one `malloc`. Strings are immutable: `"a" + "b"` creates a third string and leaves both operands alone. The extra NUL byte lets the code pass `chars` to `printf("%s")` for names in error messages.

## Who frees objects

Each object is linked into its **heap**'s list when it is created:

```c
static void link_object(heap_t *h, obj_t *o, obj_type_t type, size_t size)
{
    o->type = type;
    o->marked = false;
    o->next = h->objects;
    h->objects = o;
    h->count++;
    h->bytes += size;
}
```

The list holds every object the program has created, reachable or not, and the heap keeps a running total of their bytes. Both matter to the garbage collector (chapter 10): the byte count decides when to collect, and the list is what it sweeps. `heap_free` walks the list at the end of the run and frees whatever is left.

## Printing numbers

```c
} else if (n == floor(n) && fabs(n) < 1e15) {
    fprintf(out, "%.0f", n); /* whole numbers print without a fraction */
} else {
    fprintf(out, "%.14g", n);
}
```

Mini has one number type, a double, so `7` is stored as `7.0`. Whole numbers print as `7`, not `7.000000`. Other numbers print with 14 significant digits, which hides the rounding noise of binary floating point: `0.1 + 0.2` prints `0.3`, though the double is 0.30000000000000004. `nan` and `inf` are printed by hand, because the C library may print `-nan`.
