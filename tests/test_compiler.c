/* Unit tests for src/compiler.c: the bytecode it emits and the errors it
 * reports. */
#include "check.h"
#include "compiler.h"
#include "disasm.h"

#include <stdlib.h>
#include <string.h>

/* Compiles source and returns its disassembly (or NULL on a compile error,
 * with the messages in *errors). */
static char *compile_to_text(const char *source, char **errors)
{
    heap_t heap;
    globals_t globals;
    heap_init(&heap);
    globals_init(&globals);
    char *text = NULL;
    size_t text_len = 0;
    size_t err_len = 0;
    FILE *out = open_memstream(&text, &text_len);
    FILE *err = open_memstream(errors, &err_len);
    CHECK(out && err);
    obj_function_t *fn = compile(source, &heap, &globals, err);
    if (fn) {
        disassemble_function(out, fn, &globals);
    }
    fclose(out);
    fclose(err);
    globals_free(&globals);
    heap_free(&heap);
    if (fn == NULL) {
        free(text);
        return NULL;
    }
    return text;
}

/* The disassembly's opcode column, one name per line, so tests do not
 * depend on offsets and line numbers. */
static char *opcodes(const char *source)
{
    char *errors = NULL;
    char *text = compile_to_text(source, &errors);
    if (text == NULL) {
        fprintf(stderr, "unexpected compile error:\n%s", errors);
    }
    CHECK(text != NULL);
    free(errors);
    char *result = calloc(strlen(text) + 1, 1);
    CHECK(result != NULL);
    for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        char *op = strstr(line, "OP_");
        if (op) {
            size_t n = strcspn(op, " ");
            strncat(result, op, n);
            strcat(result, " ");
        } else if (strncmp(line, "==", 2) == 0) {
            strcat(result, "| ");
        }
    }
    free(text);
    return result;
}

#define EXPECT_OPCODES(source, expected)                                                         \
    do {                                                                                         \
        char *ops_ = opcodes(source);                                                            \
        if (strcmp(ops_, (expected)) != 0) {                                                     \
            fprintf(                                                                             \
                stderr, "source: %s\ngot:      %s\nexpected: %s\n", (source), ops_, (expected)); \
        }                                                                                        \
        CHECK(strcmp(ops_, (expected)) == 0);                                                    \
        free(ops_);                                                                              \
    } while (0)

static void test_expressions(void)
{
    /* Precedence: * before +, and the operands come before the operator. */
    EXPECT_OPCODES("print 1 + 2 * 3;",
                   "| OP_CONSTANT OP_CONSTANT OP_CONSTANT OP_MULTIPLY OP_ADD "
                   "OP_PRINT OP_NIL OP_RETURN ");
    /* Left associativity: (1 - 2) - 3. */
    EXPECT_OPCODES("print 1 - 2 - 3;",
                   "| OP_CONSTANT OP_CONSTANT OP_SUBTRACT OP_CONSTANT "
                   "OP_SUBTRACT OP_PRINT OP_NIL OP_RETURN ");
    EXPECT_OPCODES("print -(1 + 2) <= 3 == !true;",
                   "| OP_CONSTANT OP_CONSTANT OP_ADD OP_NEGATE OP_CONSTANT OP_LESS_EQUAL "
                   "OP_TRUE OP_NOT OP_EQUAL OP_PRINT OP_NIL OP_RETURN ");
    /* and / or jump over their right operand. */
    EXPECT_OPCODES("print nil or false and true;",
                   "| OP_NIL OP_JUMP_IF_TRUE_KEEP OP_POP OP_FALSE OP_JUMP_IF_FALSE_KEEP OP_POP "
                   "OP_TRUE OP_PRINT OP_NIL OP_RETURN ");
}

static void test_variables(void)
{
    EXPECT_OPCODES("let x = 1; x = x + 1;",
                   "| OP_CONSTANT OP_DEFINE_GLOBAL OP_GET_GLOBAL OP_CONSTANT OP_ADD "
                   "OP_SET_GLOBAL OP_POP OP_NIL OP_RETURN ");
    /* Locals live in stack slots and are popped at the end of the block. */
    EXPECT_OPCODES("{ let a = 1; let b = a; print b; }",
                   "| OP_CONSTANT OP_GET_LOCAL OP_GET_LOCAL OP_PRINT OP_POP OP_POP OP_NIL "
                   "OP_RETURN ");
}

static void test_control_flow(void)
{
    EXPECT_OPCODES("if true { print 1; } else { print 2; }",
                   "| OP_TRUE OP_JUMP_IF_FALSE OP_CONSTANT OP_PRINT OP_JUMP OP_CONSTANT "
                   "OP_PRINT OP_NIL OP_RETURN ");
    EXPECT_OPCODES("while false { print 1; }",
                   "| OP_FALSE OP_JUMP_IF_FALSE OP_CONSTANT OP_PRINT OP_LOOP OP_NIL OP_RETURN ");
}

static void test_functions(void)
{
    /* The function is a constant of the script; its own code follows. */
    EXPECT_OPCODES("fn add(a, b) { return a + b; } print add(1, 2);",
                   "| OP_CONSTANT OP_DEFINE_GLOBAL OP_GET_GLOBAL OP_CONSTANT OP_CONSTANT "
                   "OP_CALL OP_PRINT OP_NIL OP_RETURN "
                   "| OP_GET_LOCAL OP_GET_LOCAL OP_ADD OP_RETURN OP_NIL OP_RETURN ");
}

static void test_jump_targets(void)
{
    /* Check the actual offsets once: the if's jump lands on the else
     * branch, and the then branch's jump lands after it. */
    char *errors = NULL;
    char *text = compile_to_text("if true { print 1; } else { print 2; }", &errors);
    CHECK(text != NULL);
    /* 0 TRUE, 1 JUMP_IF_FALSE, 4 CONSTANT, 7 PRINT, 8 JUMP, 11 CONSTANT,
     * 14 PRINT, 15 NIL */
    CHECK(strstr(text, "1 -> 11") != NULL);
    CHECK(strstr(text, "8 -> 15") != NULL);
    free(text);
    free(errors);
}

/* Compiles source and requires a compile error containing message. */
static void expect_compile_error(const char *source, const char *message)
{
    char *errors = NULL;
    char *text = compile_to_text(source, &errors);
    if (text != NULL || strstr(errors, message) == NULL) {
        fprintf(stderr, "source: %s\nerrors: %s\nexpected: %s\n", source, errors, message);
    }
    CHECK(text == NULL);
    CHECK(strstr(errors, message) != NULL);
    free(errors);
}

static void test_errors(void)
{
    expect_compile_error("print 1", "[line 1] error at end: expected ';' after value");
    expect_compile_error("let = 3;", "error at '=': expected a variable name");
    expect_compile_error("1 + 2 = 3;", "error at '=': invalid assignment target");
    expect_compile_error("print );", "error at ')': expected an expression");
    expect_compile_error("{ let a = 1; let a = 2; }", "'a' is already declared in this scope");
    expect_compile_error("{ let a = a; }", "cannot read 'a' in its own initializer");
    expect_compile_error("return 1;", "cannot return from top-level code");
    expect_compile_error("if true print 1;", "expected '{' after if condition");
    expect_compile_error("print \"a\\qb\";", "unknown escape sequence '\\q'");
    expect_compile_error("print @;", "error: unexpected character");
    expect_compile_error("fn outer() { let x = 1; fn inner() { return x; } }",
                         "'x' is a local variable of an enclosing function (Mini has no closures)");

    /* Errors on two lines: both are reported (the parser resynchronizes). */
    char *errors = NULL;
    CHECK(compile_to_text("print 1 +;\nlet = 2;\n", &errors) == NULL);
    CHECK(strstr(errors, "[line 1]") != NULL && strstr(errors, "[line 2]") != NULL);
    free(errors);

    /* Deep nesting is an error, not a crash. */
    size_t depth = 5000;
    char *deep = malloc(depth * 2 + 16);
    CHECK(deep != NULL);
    strcpy(deep, "print ");
    memset(deep + 6, '(', depth);
    strcpy(deep + 6 + depth, "1;");
    expect_compile_error(deep, "expression is nested too deeply");
    free(deep);
}

int main(void)
{
    test_expressions();
    test_variables();
    test_control_flow();
    test_functions();
    test_jump_targets();
    test_errors();
    printf("compiler tests passed\n");
    return 0;
}
