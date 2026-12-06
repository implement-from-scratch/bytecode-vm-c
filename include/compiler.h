#ifndef COMPILER_H
#define COMPILER_H

#include "globals.h"
#include "object.h"

#include <stdio.h>

/*
 * Compiles Mini source in one pass: the parser emits bytecode as it
 * recognizes each construct, with no syntax tree in between. Returns the
 * top-level script as a function, or NULL after writing every error found
 * to err. Strings and functions are allocated in heap; global names are
 * added to globals.
 */
obj_function_t *compile(const char *source, heap_t *heap, globals_t *globals, FILE *err);

#endif /* COMPILER_H */
