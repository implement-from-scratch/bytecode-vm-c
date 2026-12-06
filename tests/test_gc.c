/* Unit tests for the garbage collector in src/object.c. */
#include "check.h"
#include "compiler.h"
#include "vm.h"

#include <stdlib.h>
#include <string.h>

static vm_t g_vm; /* large: keep it off the stack */

/* Runs source to completion; the VM stays alive so the heap can be
 * inspected. Output goes to a memory stream. */
static char *run_keep(const char *source, bool stress)
{
    char *out = NULL;
    size_t len = 0;
    FILE *f = open_memstream(&out, &len);
    CHECK(f != NULL);
    vm_init(&g_vm, f, stderr);
    g_vm.heap.stress = stress;
    CHECK(vm_interpret(&g_vm, source) == VM_OK);
    fclose(f);
    return out;
}

static void test_garbage_is_collected(void)
{
    /* 200,000 temporary strings, of which only the last few are kept. */
    char *out = run_keep("let i = 0; let s = \"\";"
                         "while i < 200000 { s = \"item \" + \"number\"; i = i + 1; }"
                         "print s;",
                         false);
    CHECK(strcmp(out, "item number\n") == 0);
    CHECK(g_vm.heap.collections > 0);
    /* Automatic collections keep the heap under its threshold... */
    CHECK(g_vm.heap.bytes <= g_vm.heap.next_gc);
    CHECK(g_vm.heap.count < 200000);
    /* ...and a final one leaves only what the globals still reach. */
    heap_collect(&g_vm.heap);
    CHECK(g_vm.heap.count < 100);
    CHECK(g_vm.heap.objects_freed > 199000);
    free(out);
    vm_free(&g_vm);
}

static void test_reachable_objects_survive(void)
{
    /* Under stress every allocation collects. Strings held by globals, by
     * locals on the stack, and as constants of functions must all survive,
     * including a string built up across many collections. */
    char *out = run_keep("let keep = \"start\";"
                         "fn label(n) { let tag = \"n=\"; return tag + \"x\"; }"
                         "let i = 0;"
                         "while i < 50 { keep = keep + \".\"; let t = label(i); i = i + 1; }"
                         "print keep; print label(1);",
                         true);
    CHECK(strcmp(out,
                 "start..................................................\n"
                 "n=x\n") == 0);
    CHECK(g_vm.heap.collections > 100);
    free(out);
    vm_free(&g_vm);
}

static void test_collect_frees_everything_unreachable(void)
{
    heap_t h;
    heap_init(&h);
    for (int i = 0; i < 1000; i++) {
        CHECK(string_new(&h, "garbage", 7) != NULL);
    }
    CHECK(h.count == 1000 && h.bytes > 0);
    heap_collect(&h); /* no roots at all */
    CHECK(h.count == 0 && h.bytes == 0);
    CHECK(h.objects_freed == 1000 && h.collections == 1);
    heap_free(&h);
}

static void mark_one(heap_t *h, void *arg)
{
    heap_mark_object(h, arg);
}

static void test_marking_follows_references(void)
{
    heap_t h;
    heap_init(&h);
    obj_function_t *fn = function_new(&h);
    fn->name = string_new(&h, "f", 1);
    obj_string_t *constant = string_new(&h, "constant", 8);
    CHECK(chunk_add_constant(&fn->chunk, value_obj(&constant->obj)) == 0);
    for (int i = 0; i < 10; i++) {
        string_new(&h, "garbage", 7);
    }
    h.mark_roots = mark_one;
    h.roots_arg = &fn->obj;
    heap_collect(&h);
    /* The function, its name, and its constant survive; nothing else. */
    CHECK(h.count == 3);
    CHECK(!fn->obj.marked && !constant->obj.marked); /* marks are cleared */
    heap_free(&h);
}

int main(void)
{
    test_garbage_is_collected();
    test_reachable_objects_survive();
    test_collect_frees_everything_unreachable();
    test_marking_follows_references();
    printf("gc tests passed\n");
    return 0;
}
