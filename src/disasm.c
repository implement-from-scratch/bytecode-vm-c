#include "disasm.h"

static const char *const NAMES[] = {
    [OP_CONSTANT] = "OP_CONSTANT",
    [OP_NIL] = "OP_NIL",
    [OP_TRUE] = "OP_TRUE",
    [OP_FALSE] = "OP_FALSE",
    [OP_POP] = "OP_POP",
    [OP_GET_LOCAL] = "OP_GET_LOCAL",
    [OP_SET_LOCAL] = "OP_SET_LOCAL",
    [OP_GET_GLOBAL] = "OP_GET_GLOBAL",
    [OP_SET_GLOBAL] = "OP_SET_GLOBAL",
    [OP_DEFINE_GLOBAL] = "OP_DEFINE_GLOBAL",
    [OP_EQUAL] = "OP_EQUAL",
    [OP_NOT_EQUAL] = "OP_NOT_EQUAL",
    [OP_LESS] = "OP_LESS",
    [OP_LESS_EQUAL] = "OP_LESS_EQUAL",
    [OP_GREATER] = "OP_GREATER",
    [OP_GREATER_EQUAL] = "OP_GREATER_EQUAL",
    [OP_ADD] = "OP_ADD",
    [OP_SUBTRACT] = "OP_SUBTRACT",
    [OP_MULTIPLY] = "OP_MULTIPLY",
    [OP_DIVIDE] = "OP_DIVIDE",
    [OP_MODULO] = "OP_MODULO",
    [OP_NEGATE] = "OP_NEGATE",
    [OP_NOT] = "OP_NOT",
    [OP_PRINT] = "OP_PRINT",
    [OP_JUMP] = "OP_JUMP",
    [OP_JUMP_IF_FALSE] = "OP_JUMP_IF_FALSE",
    [OP_JUMP_IF_FALSE_KEEP] = "OP_JUMP_IF_FALSE_KEEP",
    [OP_JUMP_IF_TRUE_KEEP] = "OP_JUMP_IF_TRUE_KEEP",
    [OP_LOOP] = "OP_LOOP",
    [OP_CALL] = "OP_CALL",
    [OP_RETURN] = "OP_RETURN",
};

const char *opcode_name(uint8_t op)
{
    return op < sizeof(NAMES) / sizeof(NAMES[0]) && NAMES[op] ? NAMES[op] : "OP_UNKNOWN";
}

static uint16_t read_u16(const chunk_t *c, size_t at)
{
    return (uint16_t)((c->code[at] << 8) | c->code[at + 1]);
}

size_t disassemble_instruction(FILE *out, const chunk_t *c, size_t offset, const globals_t *globals)
{
    fprintf(out, "%04zu ", offset);
    if (offset > 0 && c->lines[offset] == c->lines[offset - 1]) {
        fputs("   | ", out);
    } else {
        fprintf(out, "%4d ", c->lines[offset]);
    }
    uint8_t op = c->code[offset];
    fprintf(out, "%-22s", opcode_name(op));
    switch (op) {
        case OP_CONSTANT: {
            uint16_t index = read_u16(c, offset + 1);
            fprintf(out, "%5u '", index);
            value_print(out, c->constants.items[index]);
            fputs("'\n", out);
            return offset + 3;
        }
        case OP_GET_LOCAL:
        case OP_SET_LOCAL:
        case OP_CALL:
            fprintf(out, "%5u\n", c->code[offset + 1]);
            return offset + 2;
        case OP_GET_GLOBAL:
        case OP_SET_GLOBAL:
        case OP_DEFINE_GLOBAL: {
            uint16_t index = read_u16(c, offset + 1);
            fprintf(out, "%5u", index);
            if (globals && index < globals->count) {
                fprintf(out, " '%s'", globals->names[index]->chars);
            }
            fputc('\n', out);
            return offset + 3;
        }
        case OP_JUMP:
        case OP_JUMP_IF_FALSE:
        case OP_JUMP_IF_FALSE_KEEP:
        case OP_JUMP_IF_TRUE_KEEP:
            fprintf(out, "%5zu -> %zu\n", offset, offset + 3 + read_u16(c, offset + 1));
            return offset + 3;
        case OP_LOOP:
            fprintf(out, "%5zu -> %zu\n", offset, offset + 3 - read_u16(c, offset + 1));
            return offset + 3;
        default:
            fputc('\n', out);
            return offset + 1;
    }
}

void disassemble_function(FILE *out, const obj_function_t *fn, const globals_t *globals)
{
    fprintf(out, "== %s ==\n", fn->name ? fn->name->chars : "<script>");
    for (size_t offset = 0; offset < fn->chunk.count;) {
        offset = disassemble_instruction(out, &fn->chunk, offset, globals);
    }
    for (size_t i = 0; i < fn->chunk.constants.count; i++) {
        value_t v = fn->chunk.constants.items[i];
        if (is_obj_type(v, OBJ_FUNCTION)) {
            fputc('\n', out);
            disassemble_function(out, AS_FUNCTION(v), globals);
        }
    }
}
