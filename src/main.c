/* mini: compiles a Mini program to bytecode and runs it on a stack VM. */
#include "compiler.h"
#include "disasm.h"
#include "vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Exit codes from sysexits.h, as many language tools use. */
#define EXIT_USAGE 64
#define EXIT_COMPILE 65
#define EXIT_IO 66
#define EXIT_RUNTIME 70

static vm_t g_vm; /* about 1 MiB of stack slots: too big for main's frame */

/* Reads a whole stream into a NUL-terminated buffer. */
static char *read_all(FILE *f)
{
    size_t cap = 4096;
    size_t len = 0;
    char *buf = malloc(cap);
    while (buf) {
        size_t n = fread(buf + len, 1, cap - len - 1, f);
        len += n;
        if (n == 0) {
            break;
        }
        if (cap - len - 1 == 0) {
            char *bigger = realloc(buf, cap * 2);
            if (bigger == NULL) {
                free(buf);
                return NULL;
            }
            buf = bigger;
            cap *= 2;
        }
    }
    if (buf == NULL || ferror(f) || memchr(buf, '\0', len) != NULL) {
        free(buf);
        return NULL; /* read error, or a NUL byte (not a text file) */
    }
    buf[len] = '\0';
    return buf;
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "Usage: %s [-d] [file]\n"
            "  Runs a Mini program from file, or from standard input.\n"
            "  -d  print the bytecode before running\n",
            prog);
}

int main(int argc, char *argv[])
{
    bool dump = false;
    int opt;
    while ((opt = getopt(argc, argv, "dh")) != -1) {
        if (opt == 'd') {
            dump = true;
        } else {
            usage(argv[0]);
            return opt == 'h' ? 0 : EXIT_USAGE;
        }
    }
    if (argc - optind > 1) {
        usage(argv[0]);
        return EXIT_USAGE;
    }

    const char *path = optind < argc ? argv[optind] : NULL;
    FILE *in = path ? fopen(path, "rb") : stdin;
    if (in == NULL) {
        perror(path);
        return EXIT_IO;
    }
    char *source = read_all(in);
    if (path) {
        fclose(in);
    }
    if (source == NULL) {
        fprintf(stderr, "%s: cannot read the program\n", path ? path : "stdin");
        return EXIT_IO;
    }

    vm_init(&g_vm, stdout, stderr);
    int status = 0;
    obj_function_t *script = compile(source, &g_vm.heap, &g_vm.globals, stderr);
    if (script == NULL) {
        status = EXIT_COMPILE;
    } else {
        if (dump) {
            disassemble_function(stdout, script, &g_vm.globals);
            puts("== output ==");
        }
        if (vm_run(&g_vm, script) != VM_OK) {
            status = EXIT_RUNTIME;
        }
    }
    vm_free(&g_vm);
    free(source);
    return status;
}
