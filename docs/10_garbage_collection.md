# Chapter 10: Garbage Collection

Every string concatenation creates a new object. A Mini program never frees anything by hand, so without help, a loop that builds strings uses more memory on every iteration until the program ends. A **garbage collector** finds the objects the program can no longer reach and frees them.

```text
let i = 0;
while i < 3000 {
    let line = pad(9) + "|";     # 10 new strings per iteration
    ...
}
```

`tests/programs/garbage.mini` creates 30,000 strings and keeps three. Run with `-g`, the VM reports what the collector did:

```bash
./mini -g tests/programs/garbage.mini
```

The last line has the form `gc: N collections, M objects freed, K objects (B bytes) live`. The integration test checks that the program collects at least once.

## Reachable means live

An object is **garbage** if no chain of references from the running program leads to it. The places the program can reach directly are the **roots**; everything reachable from a root is live; everything else can be freed.

```c
static void mark_vm_roots(heap_t *h, void *arg)
{
    vm_t *vm = arg;
    for (value_t *v = vm->stack; v < vm->top; v++) {
        heap_mark_value(h, *v);
    }
    for (int i = 0; i < vm->frame_count; i++) {
        heap_mark_object(h, &vm->frames[i].fn->obj);
    }
    for (size_t i = 0; i < vm->globals.count; i++) {
        heap_mark_object(h, &vm->globals.names[i]->obj);
        heap_mark_value(h, vm->globals.values[i]);
    }
}
```

Mini has three kinds of root:

- **The value stack.** Every local variable and every temporary of an expression being evaluated lives there (chapter 6).
- **The call frames.** Each active call's function, whose constants the running code still uses.
- **The globals table.** Every global's value, and its name (kept for error messages).

Constants and function names are not roots; they are reached through the functions that own them.

This list is the collector's contract with the VM, and getting it wrong is the classic garbage collector bug: if a root is missing, the collector frees an object the program is still using, and the program later reads freed memory. The bug may stay hidden for a long time, because it only shows when a collection happens at exactly the wrong moment.

## Mark: a worklist of gray objects

Marking follows references from the roots. It uses the **tricolor** scheme:

- **white**: not reached yet (a candidate for freeing),
- **gray**: reached, but the objects it refers to are not marked yet,
- **black**: reached, and everything it refers to is marked.

```c
void heap_mark_object(heap_t *h, obj_t *o)
{
    if (o == NULL || o->marked) {
        return; /* already reached: stops cycles and repeated work */
    }
    o->marked = true;
    /* Gray: marked, but the objects it refers to are not marked yet. */
    if (h->gray_count == h->gray_cap) {
        ...
    }
    h->gray[h->gray_count++] = o;
}
```

Marking a root sets its `marked` bit and pushes it on the gray worklist. Then the collector takes gray objects off the list one at a time and marks everything they refer to:

```c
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
```

A function refers to its name and to its constants, which include the functions declared inside it. A string refers to nothing. When the worklist is empty, every reachable object is black.

The explicit worklist, rather than a recursive function that follows references, keeps marking from overflowing the C stack on a long chain of objects. Its memory comes from `realloc`, not from the heap being collected. If even that fails, the collector aborts: a half-finished mark would make the sweep free live objects, which is worse than stopping.

## Sweep: free the white objects

Every object is on the heap's list (chapter 2), so freeing the unmarked ones is a single walk:

```c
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
```

The pointer-to-pointer `link` unlinks an object from the list without a special case for the head, the same technique the hash table in [kv-store-c](https://github.com/implement-from-scratch/kv-store-c) uses for deletion. Surviving objects have their mark cleared, so the next collection starts with everything white.

## When to collect

```c
static void before_alloc(heap_t *h, size_t size)
{
    if (h->gc_enabled && h->mark_roots && (h->stress || h->bytes + size > h->next_gc)) {
        heap_collect(h);
    }
}
```

Collection runs inside allocation, just before a new object is created. That is the safest moment: the VM is between instructions, and every value it is working on is on its stack.

The threshold adapts to the program:

```c
    h->next_gc = h->bytes * GC_GROWTH;
    if (h->next_gc < GC_MIN_BYTES) {
        h->next_gc = GC_MIN_BYTES;
    }
```

After a collection, the next one happens when the heap has doubled from what survived, and never below 1 MiB. A program with little live data collects often but cheaply; one with a lot of live data collects rarely, so the cost of marking it is spread over many allocations. The total work stays proportional to the amount allocated.

## Two places the collector must not run

**During compilation.** The compiler creates function objects and string constants that are not on the VM's stack yet; nothing would mark them. So the collector is off until the script starts running:

```c
    /* From here on every object is reachable from the roots above, so the
     * collector may run. (During compilation it may not: the functions
     * being compiled are not on the VM's stack yet.) */
    vm->heap.gc_enabled = true;
```

A larger implementation would make the compiler's functions roots too, so that compiling a huge program could also collect.

**In the middle of building a value.** String concatenation allocates the result while it still needs both operands:

```c
obj_string_t *string_concat(heap_t *h, const obj_string_t *a, const obj_string_t *b)
{
    /* a and b must stay reachable through a collection here: the VM keeps
     * both operands on its stack until the result replaces them. */
    obj_string_t *s = string_alloc(h, a->len + b->len);
```

The VM's `OP_ADD` reads its operands with `PEEK`, not `POP`, so they stay on the stack, and stay roots, until the new string is stored in their place. Popping them first would be a one-character bug that frees the operands during the allocation that needs them.

## Stress mode

Bugs like that last one depend on when collections happen, so ordinary tests may never trigger them. **Stress mode** collects before every single allocation:

```bash
MINI_GC_STRESS=1 ./mini program.mini
```

Every possible moment is then tested. `test_vm.c` runs its whole suite twice, once normally and once in stress mode, and the integration test runs every program in stress mode too. Under AddressSanitizer and valgrind, a missing root then shows up as a use-after-free report at the exact instruction, instead of as a rare, unexplained crash.

## What this collector does not do

- **It stops the program.** The VM does nothing else while a collection runs. Incremental and concurrent collectors interleave marking with the program, using write barriers to keep the colors consistent.
- **It does not compact.** Freed objects leave holes in `malloc`'s heap; moving collectors copy live objects together.
- **It scans everything every time.** Generational collectors exploit the observation that most objects die young, and collect young objects far more often than old ones.

Those are the techniques behind the collectors in the JVM, V8, and Go. The mark-and-sweep core here is the same one they start from.
