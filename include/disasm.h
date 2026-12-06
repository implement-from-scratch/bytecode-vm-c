#ifndef DISASM_H
#define DISASM_H

#include "globals.h"
#include "object.h"

#include <stdio.h>

/* Prints a function's bytecode, then that of every function defined in
 * it. globals may be NULL; with it, global operands show their names. */
void disassemble_function(FILE *out, const obj_function_t *fn, const globals_t *globals);

/* Prints the instruction at offset and returns the next offset. */
size_t
disassemble_instruction(FILE *out, const chunk_t *chunk, size_t offset, const globals_t *globals);

/* "OP_ADD" style name. */
const char *opcode_name(uint8_t op);

#endif /* DISASM_H */
