/* Test helper: runs Mini source on a fresh VM and captures what it prints
 * and what it reports as errors. */
#ifndef RUN_H
#define RUN_H

#include "check.h"
#include "vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    vm_result_t result;
    char *out; /* everything print wrote */
    char *err; /* every error message */
} run_result_t;

static vm_t g_test_vm; /* large: keep it off the stack */

/* When set, every run collects garbage before each allocation, which
 * catches any object the collector's roots fail to reach. */
static bool g_gc_stress = false;

static run_result_t run_source(const char *source)
{
    run_result_t r;
    size_t out_len = 0;
    size_t err_len = 0;
    FILE *out = open_memstream(&r.out, &out_len);
    FILE *err = open_memstream(&r.err, &err_len);
    CHECK(out != NULL && err != NULL);
    vm_init(&g_test_vm, out, err);
    g_test_vm.heap.stress = g_gc_stress;
    r.result = vm_interpret(&g_test_vm, source);
    vm_free(&g_test_vm);
    fclose(out);
    fclose(err);
    return r;
}

static void run_free(run_result_t *r)
{
    free(r->out);
    free(r->err);
}

/* Runs source and requires a clean run printing exactly expected. */
#define EXPECT_OUTPUT(source, expected)                                                         \
    do {                                                                                        \
        run_result_t r_ = run_source(source);                                                   \
        if (r_.result != VM_OK || strcmp(r_.out, (expected)) != 0) {                            \
            fprintf(                                                                            \
                stderr, "program:\n%s\nprinted:\n%s\nerrors:\n%s\n", (source), r_.out, r_.err); \
        }                                                                                       \
        CHECK(r_.result == VM_OK);                                                              \
        CHECK(strcmp(r_.out, (expected)) == 0);                                                 \
        run_free(&r_);                                                                          \
    } while (0)

/* Runs source and requires the given result with message in the errors. */
#define EXPECT_ERROR(source, expected_result, message)                        \
    do {                                                                      \
        run_result_t r_ = run_source(source);                                 \
        if (r_.result != (expected_result) || !strstr(r_.err, (message))) {   \
            fprintf(stderr, "program:\n%s\nerrors:\n%s\n", (source), r_.err); \
        }                                                                     \
        CHECK(r_.result == (expected_result));                                \
        CHECK(strstr(r_.err, (message)) != NULL);                             \
        run_free(&r_);                                                        \
    } while (0)

#endif /* RUN_H */
