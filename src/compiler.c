#include "compiler.h"

#include "lexer.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LOCALS 256  /* slots are addressed by one byte */
#define MAX_PARAMS 255  /* argument counts are one byte */
#define MAX_NESTING 200 /* nested expressions and blocks */
#define MAX_FUNCTION_DEPTH 16

typedef struct {
    token_t name;
    int depth; /* scope depth, or -1 while its initializer is compiled */
} local_t;

/* One per function being compiled; they form a stack as functions nest. */
typedef struct fn_compiler {
    struct fn_compiler *enclosing;
    obj_function_t *fn;
    bool is_script;
    local_t locals[MAX_LOCALS];
    int nlocals;
    int depth; /* 0 is the top level of the script */
} fn_compiler_t;

typedef struct {
    lexer_t lexer;
    token_t current;
    token_t previous;
    bool had_error;
    bool panic; /* after an error, report nothing until the next statement */
    int nesting;
    int function_depth;
    FILE *err;
    heap_t *heap;
    globals_t *globals;
    fn_compiler_t *fc;
} parser_t;

/* Lowest to highest. A binary operator's right operand is parsed at one
 * level above its own, which makes the operators left-associative. */
typedef enum {
    PREC_NONE,
    PREC_ASSIGNMENT, /* = */
    PREC_OR,         /* or */
    PREC_AND,        /* and */
    PREC_EQUALITY,   /* == != */
    PREC_COMPARISON, /* < <= > >= */
    PREC_TERM,       /* + - */
    PREC_FACTOR,     /* * / % */
    PREC_UNARY,      /* - ! */
    PREC_CALL,       /* () */
    PREC_PRIMARY
} precedence_t;

typedef void (*parse_fn)(parser_t *p, bool can_assign);

typedef struct {
    parse_fn prefix; /* when the token starts an expression */
    parse_fn infix;  /* when the token follows a complete operand */
    precedence_t prec;
} rule_t;

static void expression(parser_t *p);
static void declaration(parser_t *p);
static void statement(parser_t *p);
static const rule_t *get_rule(token_type_t type);
static void parse_precedence(parser_t *p, precedence_t prec);

/* ---- errors ----------------------------------------------------------- */

static void error_at(parser_t *p, const token_t *t, const char *fmt, ...)
{
    if (p->panic) {
        return;
    }
    p->panic = true;
    p->had_error = true;
    fprintf(p->err, "[line %d] error", t->line);
    if (t->type == TOK_EOF) {
        fputs(" at end", p->err);
    } else if (t->type != TOK_ERROR) {
        fprintf(p->err, " at '%.*s'", (int)t->len, t->start);
    }
    fputs(": ", p->err);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(p->err, fmt, ap);
    va_end(ap);
    fputc('\n', p->err);
}

#define ERROR(p, ...) error_at((p), &(p)->previous, __VA_ARGS__)
#define ERROR_CURRENT(p, ...) error_at((p), &(p)->current, __VA_ARGS__)

static void out_of_memory(parser_t *p)
{
    fputs("out of memory\n", p->err);
    exit(70);
}

/* ---- tokens ----------------------------------------------------------- */

static void advance(parser_t *p)
{
    p->previous = p->current;
    for (;;) {
        p->current = lexer_next(&p->lexer);
        if (p->current.type != TOK_ERROR) {
            break;
        }
        ERROR_CURRENT(p, "%.*s", (int)p->current.len, p->current.start);
    }
}

static bool check(const parser_t *p, token_type_t type)
{
    return p->current.type == type;
}

static bool match(parser_t *p, token_type_t type)
{
    if (!check(p, type)) {
        return false;
    }
    advance(p);
    return true;
}

static void consume(parser_t *p, token_type_t type, const char *message)
{
    if (check(p, type)) {
        advance(p);
    } else {
        ERROR_CURRENT(p, "%s", message);
    }
}

/* ---- emitting bytecode ------------------------------------------------ */

static chunk_t *current_chunk(parser_t *p)
{
    return &p->fc->fn->chunk;
}

static void emit(parser_t *p, uint8_t byte)
{
    if (!chunk_write(current_chunk(p), byte, p->previous.line)) {
        out_of_memory(p);
    }
}

static void emit2(parser_t *p, uint8_t a, uint8_t b)
{
    emit(p, a);
    emit(p, b);
}

static void emit_u16(parser_t *p, uint16_t v)
{
    emit2(p, (uint8_t)(v >> 8), (uint8_t)(v & 0xff));
}

static void emit_constant(parser_t *p, value_t v)
{
    long index = chunk_add_constant(current_chunk(p), v);
    if (index < 0) {
        out_of_memory(p);
    }
    if (index > 0xffff) {
        ERROR(p, "too many constants in one function");
        return;
    }
    emit(p, OP_CONSTANT);
    emit_u16(p, (uint16_t)index);
}

/* Emits a jump with a placeholder offset and returns where the offset is,
 * so patch_jump can fill it in once the target is known. */
static size_t emit_jump(parser_t *p, opcode_t op)
{
    emit(p, (uint8_t)op);
    emit_u16(p, 0xffff);
    return current_chunk(p)->count - 2;
}

static void patch_jump(parser_t *p, size_t at)
{
    chunk_t *c = current_chunk(p);
    size_t distance = c->count - at - 2; /* from just after the operand */
    if (distance > 0xffff) {
        ERROR(p, "too much code to jump over");
        return;
    }
    c->code[at] = (uint8_t)(distance >> 8);
    c->code[at + 1] = (uint8_t)(distance & 0xff);
}

static void emit_loop(parser_t *p, size_t loop_start)
{
    emit(p, OP_LOOP);
    size_t distance = current_chunk(p)->count - loop_start + 2;
    if (distance > 0xffff) {
        ERROR(p, "loop body is too large");
        return;
    }
    emit_u16(p, (uint16_t)distance);
}

/* ---- functions and scopes --------------------------------------------- */

static void begin_function(parser_t *p, fn_compiler_t *fc, bool is_script)
{
    fc->enclosing = p->fc;
    fc->is_script = is_script;
    fc->nlocals = 0;
    fc->depth = 0;
    fc->fn = function_new(p->heap);
    if (fc->fn == NULL) {
        out_of_memory(p);
    }
    p->fc = fc;
    if (!is_script) {
        fc->fn->name = string_new(p->heap, p->previous.start, p->previous.len);
        if (fc->fn->name == NULL) {
            out_of_memory(p);
        }
    }
    /* Slot 0 of every frame holds the function being called. It has an
     * empty name, so no variable can refer to it. */
    local_t *slot0 = &fc->locals[fc->nlocals++];
    slot0->depth = 0;
    slot0->name.start = "";
    slot0->name.len = 0;
}

static obj_function_t *end_function(parser_t *p)
{
    /* A function that runs off its end returns nil. */
    emit2(p, OP_NIL, OP_RETURN);
    obj_function_t *fn = p->fc->fn;
    p->fc = p->fc->enclosing;
    return fn;
}

static void begin_scope(parser_t *p)
{
    p->fc->depth++;
}

static void end_scope(parser_t *p)
{
    fn_compiler_t *fc = p->fc;
    fc->depth--;
    /* The block's locals are the top values on the stack: pop them. */
    while (fc->nlocals > 0 && fc->locals[fc->nlocals - 1].depth > fc->depth) {
        emit(p, OP_POP);
        fc->nlocals--;
    }
}

/* ---- variables -------------------------------------------------------- */

static bool same_name(const token_t *a, const token_t *b)
{
    return a->len == b->len && memcmp(a->start, b->start, a->len) == 0;
}

/* The slot of the innermost local called name in fc, or -1. */
static int find_local(const fn_compiler_t *fc, const token_t *name)
{
    for (int i = fc->nlocals - 1; i >= 0; i--) {
        if (same_name(&fc->locals[i].name, name)) {
            return i;
        }
    }
    return -1;
}

static void declare_local(parser_t *p, const token_t *name)
{
    fn_compiler_t *fc = p->fc;
    for (int i = fc->nlocals - 1; i >= 0; i--) {
        const local_t *l = &fc->locals[i];
        if (l->depth != -1 && l->depth < fc->depth) {
            break; /* an outer scope: shadowing is allowed */
        }
        if (same_name(&l->name, name)) {
            ERROR(p, "'%.*s' is already declared in this scope", (int)name->len, name->start);
            return;
        }
    }
    if (fc->nlocals == MAX_LOCALS) {
        ERROR(p, "too many local variables in one function");
        return;
    }
    local_t *l = &fc->locals[fc->nlocals++];
    l->name = *name;
    l->depth = -1; /* declared, but its initializer is not compiled yet */
}

static void mark_initialized(parser_t *p)
{
    if (p->fc->depth > 0) {
        p->fc->locals[p->fc->nlocals - 1].depth = p->fc->depth;
    }
}

static uint16_t global_index(parser_t *p, const token_t *name)
{
    long index = globals_index(p->globals, p->heap, name->start, name->len);
    if (index < 0) {
        out_of_memory(p);
    }
    if (index > 0xffff) {
        ERROR(p, "too many global variables");
        return 0;
    }
    return (uint16_t)index;
}

static void named_variable(parser_t *p, token_t name, bool can_assign)
{
    uint8_t get_op;
    uint8_t set_op;
    uint16_t arg;

    int slot = find_local(p->fc, &name);
    if (slot >= 0) {
        if (p->fc->locals[slot].depth == -1) {
            ERROR(p, "cannot read '%.*s' in its own initializer", (int)name.len, name.start);
        }
        get_op = OP_GET_LOCAL;
        set_op = OP_SET_LOCAL;
        arg = (uint16_t)slot;
    } else {
        for (const fn_compiler_t *fc = p->fc->enclosing; fc; fc = fc->enclosing) {
            if (find_local(fc, &name) >= 0) {
                ERROR(p,
                      "'%.*s' is a local variable of an enclosing function (Mini has no closures)",
                      (int)name.len,
                      name.start);
                return;
            }
        }
        get_op = OP_GET_GLOBAL;
        set_op = OP_SET_GLOBAL;
        arg = global_index(p, &name);
    }

    bool assign = can_assign && match(p, TOK_EQUAL);
    if (assign) {
        expression(p);
    }
    emit(p, assign ? set_op : get_op);
    if (get_op == OP_GET_LOCAL) {
        emit(p, (uint8_t)arg);
    } else {
        emit_u16(p, arg);
    }
}

/* ---- expressions ------------------------------------------------------ */

static void number(parser_t *p, bool can_assign)
{
    (void)can_assign;
    /* strtod stops at the first character that is not part of the number,
     * which is where the token ends. */
    emit_constant(p, value_number(strtod(p->previous.start, NULL)));
}

static void string(parser_t *p, bool can_assign)
{
    (void)can_assign;
    /* Decode escapes between the quotes. The result is never longer than
     * the source text. */
    const char *src = p->previous.start + 1;
    size_t len = p->previous.len - 2;
    char *buf = malloc(len + 1);
    if (buf == NULL) {
        out_of_memory(p);
    }
    size_t n = 0;
    for (size_t i = 0; i < len; i++) {
        char c = src[i];
        if (c == '\\' && i + 1 < len) {
            char e = src[++i];
            switch (e) {
                case 'n':
                    c = '\n';
                    break;
                case 't':
                    c = '\t';
                    break;
                case '"':
                case '\\':
                    c = e;
                    break;
                default:
                    ERROR(p, "unknown escape sequence '\\%c'", e);
                    c = e;
                    break;
            }
        }
        buf[n++] = c;
    }
    obj_string_t *s = string_new(p->heap, buf, n);
    free(buf);
    if (s == NULL) {
        out_of_memory(p);
    }
    emit_constant(p, value_obj(&s->obj));
}

static void literal(parser_t *p, bool can_assign)
{
    (void)can_assign;
    switch (p->previous.type) {
        case TOK_TRUE:
            emit(p, OP_TRUE);
            break;
        case TOK_FALSE:
            emit(p, OP_FALSE);
            break;
        default:
            emit(p, OP_NIL);
            break;
    }
}

static void variable(parser_t *p, bool can_assign)
{
    named_variable(p, p->previous, can_assign);
}

static void grouping(parser_t *p, bool can_assign)
{
    (void)can_assign;
    expression(p);
    consume(p, TOK_RPAREN, "expected ')' after expression");
}

static void unary(parser_t *p, bool can_assign)
{
    (void)can_assign;
    token_type_t op = p->previous.type;
    parse_precedence(p, PREC_UNARY); /* the operand: -a.b binds as -(a.b) */
    emit(p, op == TOK_MINUS ? OP_NEGATE : OP_NOT);
}

static void binary(parser_t *p, bool can_assign)
{
    (void)can_assign;
    token_type_t op = p->previous.type;
    parse_precedence(p, (precedence_t)(get_rule(op)->prec + 1));
    switch (op) {
        case TOK_PLUS:
            emit(p, OP_ADD);
            break;
        case TOK_MINUS:
            emit(p, OP_SUBTRACT);
            break;
        case TOK_STAR:
            emit(p, OP_MULTIPLY);
            break;
        case TOK_SLASH:
            emit(p, OP_DIVIDE);
            break;
        case TOK_PERCENT:
            emit(p, OP_MODULO);
            break;
        case TOK_EQUAL_EQUAL:
            emit(p, OP_EQUAL);
            break;
        case TOK_BANG_EQUAL:
            emit(p, OP_NOT_EQUAL);
            break;
        case TOK_LESS:
            emit(p, OP_LESS);
            break;
        case TOK_LESS_EQUAL:
            emit(p, OP_LESS_EQUAL);
            break;
        case TOK_GREATER:
            emit(p, OP_GREATER);
            break;
        case TOK_GREATER_EQUAL:
            emit(p, OP_GREATER_EQUAL);
            break;
        default:
            break;
    }
}

/* a and b: if a is falsey, it is the result and b is skipped. */
static void and_(parser_t *p, bool can_assign)
{
    (void)can_assign;
    size_t end = emit_jump(p, OP_JUMP_IF_FALSE_KEEP);
    emit(p, OP_POP);
    parse_precedence(p, PREC_AND);
    patch_jump(p, end);
}

/* a or b: if a is truthy, it is the result and b is skipped. */
static void or_(parser_t *p, bool can_assign)
{
    (void)can_assign;
    size_t end = emit_jump(p, OP_JUMP_IF_TRUE_KEEP);
    emit(p, OP_POP);
    parse_precedence(p, PREC_OR);
    patch_jump(p, end);
}

static void call(parser_t *p, bool can_assign)
{
    (void)can_assign;
    int argc = 0;
    if (!check(p, TOK_RPAREN)) {
        do {
            expression(p);
            if (argc == MAX_PARAMS) {
                ERROR(p, "a call can pass at most %d arguments", MAX_PARAMS);
            }
            argc++;
        } while (match(p, TOK_COMMA));
    }
    consume(p, TOK_RPAREN, "expected ')' after arguments");
    emit2(p, OP_CALL, (uint8_t)(argc > MAX_PARAMS ? MAX_PARAMS : argc));
}

static const rule_t RULES[] = {
    [TOK_LPAREN] = {grouping, call, PREC_CALL},
    [TOK_MINUS] = {unary, binary, PREC_TERM},
    [TOK_PLUS] = {NULL, binary, PREC_TERM},
    [TOK_STAR] = {NULL, binary, PREC_FACTOR},
    [TOK_SLASH] = {NULL, binary, PREC_FACTOR},
    [TOK_PERCENT] = {NULL, binary, PREC_FACTOR},
    [TOK_BANG] = {unary, NULL, PREC_NONE},
    [TOK_BANG_EQUAL] = {NULL, binary, PREC_EQUALITY},
    [TOK_EQUAL_EQUAL] = {NULL, binary, PREC_EQUALITY},
    [TOK_LESS] = {NULL, binary, PREC_COMPARISON},
    [TOK_LESS_EQUAL] = {NULL, binary, PREC_COMPARISON},
    [TOK_GREATER] = {NULL, binary, PREC_COMPARISON},
    [TOK_GREATER_EQUAL] = {NULL, binary, PREC_COMPARISON},
    [TOK_IDENT] = {variable, NULL, PREC_NONE},
    [TOK_STRING] = {string, NULL, PREC_NONE},
    [TOK_NUMBER] = {number, NULL, PREC_NONE},
    [TOK_AND] = {NULL, and_, PREC_AND},
    [TOK_OR] = {NULL, or_, PREC_OR},
    [TOK_TRUE] = {literal, NULL, PREC_NONE},
    [TOK_FALSE] = {literal, NULL, PREC_NONE},
    [TOK_NIL] = {literal, NULL, PREC_NONE},
    [TOK_EOF] = {NULL, NULL, PREC_NONE},
};

static const rule_t *get_rule(token_type_t type)
{
    return &RULES[type]; /* tokens not listed get {NULL, NULL, PREC_NONE} */
}

/*
 * The heart of the Pratt parser: parse one prefix expression, then keep
 * absorbing infix operators for as long as they bind at least as tightly
 * as prec.
 */
static void parse_precedence(parser_t *p, precedence_t prec)
{
    if (++p->nesting > MAX_NESTING) {
        ERROR_CURRENT(p, "expression is nested too deeply");
        p->nesting--;
        return;
    }
    advance(p);
    parse_fn prefix = get_rule(p->previous.type)->prefix;
    if (prefix == NULL) {
        ERROR(p, "expected an expression");
        p->nesting--;
        return;
    }
    /* Only a low-precedence context may assign: in a * b = c, the b is
     * parsed at factor level and must not take the '='. */
    bool can_assign = prec <= PREC_ASSIGNMENT;
    prefix(p, can_assign);
    while (prec <= get_rule(p->current.type)->prec) {
        advance(p);
        get_rule(p->previous.type)->infix(p, can_assign);
    }
    if (can_assign && match(p, TOK_EQUAL)) {
        ERROR(p, "invalid assignment target");
    }
    p->nesting--;
}

static void expression(parser_t *p)
{
    parse_precedence(p, PREC_ASSIGNMENT);
}

/* ---- statements ------------------------------------------------------- */

static void block(parser_t *p)
{
    if (++p->nesting > MAX_NESTING) {
        ERROR_CURRENT(p, "blocks are nested too deeply");
        p->nesting--;
        return; /* stop recursing; synchronize skips the rest */
    }
    while (!check(p, TOK_RBRACE) && !check(p, TOK_EOF)) {
        declaration(p);
    }
    consume(p, TOK_RBRACE, "expected '}' after block");
    p->nesting--;
}

static void scoped_block(parser_t *p, const char *what)
{
    consume(p, TOK_LBRACE, what);
    begin_scope(p);
    block(p);
    end_scope(p);
}

static void print_statement(parser_t *p)
{
    expression(p);
    consume(p, TOK_SEMICOLON, "expected ';' after value");
    emit(p, OP_PRINT);
}

static void if_statement(parser_t *p)
{
    expression(p);
    size_t then_jump = emit_jump(p, OP_JUMP_IF_FALSE);
    scoped_block(p, "expected '{' after if condition");
    if (match(p, TOK_ELSE)) {
        size_t else_jump = emit_jump(p, OP_JUMP);
        patch_jump(p, then_jump);
        if (match(p, TOK_IF)) {
            if_statement(p); /* else if */
        } else {
            scoped_block(p, "expected '{' after else");
        }
        patch_jump(p, else_jump);
    } else {
        patch_jump(p, then_jump);
    }
}

static void while_statement(parser_t *p)
{
    size_t loop_start = current_chunk(p)->count;
    expression(p);
    size_t exit_jump = emit_jump(p, OP_JUMP_IF_FALSE);
    scoped_block(p, "expected '{' after while condition");
    emit_loop(p, loop_start);
    patch_jump(p, exit_jump);
}

static void return_statement(parser_t *p)
{
    if (p->fc->is_script) {
        ERROR(p, "cannot return from top-level code");
    }
    if (match(p, TOK_SEMICOLON)) {
        emit2(p, OP_NIL, OP_RETURN);
        return;
    }
    expression(p);
    consume(p, TOK_SEMICOLON, "expected ';' after return value");
    emit(p, OP_RETURN);
}

static void expression_statement(parser_t *p)
{
    expression(p);
    consume(p, TOK_SEMICOLON, "expected ';' after expression");
    emit(p, OP_POP); /* the value is not used */
}

static void statement(parser_t *p)
{
    if (match(p, TOK_PRINT)) {
        print_statement(p);
    } else if (match(p, TOK_IF)) {
        if_statement(p);
    } else if (match(p, TOK_WHILE)) {
        while_statement(p);
    } else if (match(p, TOK_RETURN)) {
        return_statement(p);
    } else if (match(p, TOK_LBRACE)) {
        begin_scope(p);
        block(p);
        end_scope(p);
    } else {
        expression_statement(p);
    }
}

/* Emits the code that stores the value on top of the stack in a newly
 * declared variable: a global by index, or (for a local) nothing at all,
 * because the value is already in the local's stack slot. */
static void define_variable(parser_t *p, uint16_t global)
{
    if (p->fc->depth > 0) {
        mark_initialized(p);
        return;
    }
    emit(p, OP_DEFINE_GLOBAL);
    emit_u16(p, global);
}

static uint16_t declare_variable(parser_t *p, const char *message)
{
    consume(p, TOK_IDENT, message);
    token_t name = p->previous;
    if (p->fc->depth > 0) {
        declare_local(p, &name);
        return 0;
    }
    return global_index(p, &name);
}

static void let_declaration(parser_t *p)
{
    uint16_t global = declare_variable(p, "expected a variable name");
    if (match(p, TOK_EQUAL)) {
        expression(p);
    } else {
        emit(p, OP_NIL);
    }
    consume(p, TOK_SEMICOLON, "expected ';' after variable declaration");
    define_variable(p, global);
}

static void function_body(parser_t *p)
{
    if (++p->function_depth > MAX_FUNCTION_DEPTH) {
        ERROR(p, "functions are nested too deeply");
        p->function_depth--;
        return;
    }
    fn_compiler_t fc;
    begin_function(p, &fc, false);
    begin_scope(p); /* parameters are locals of the function's outer scope */

    consume(p, TOK_LPAREN, "expected '(' after function name");
    if (!check(p, TOK_RPAREN)) {
        do {
            if (fc.fn->arity == MAX_PARAMS) {
                ERROR_CURRENT(p, "a function can have at most %d parameters", MAX_PARAMS);
            }
            fc.fn->arity++;
            consume(p, TOK_IDENT, "expected a parameter name");
            declare_local(p, &p->previous);
            mark_initialized(p);
        } while (match(p, TOK_COMMA));
    }
    consume(p, TOK_RPAREN, "expected ')' after parameters");
    consume(p, TOK_LBRACE, "expected '{' before function body");
    block(p);

    /* No end_scope: returning discards the whole frame at once. */
    obj_function_t *fn = end_function(p);
    emit_constant(p, value_obj(&fn->obj));
    p->function_depth--;
}

static void fn_declaration(parser_t *p)
{
    uint16_t global = declare_variable(p, "expected a function name");
    function_body(p);
    define_variable(p, global);
}

/* After an error, skip tokens until something that looks like the start of
 * a statement, so one mistake produces one message rather than dozens. */
static void synchronize(parser_t *p)
{
    p->panic = false;
    while (p->current.type != TOK_EOF) {
        if (p->previous.type == TOK_SEMICOLON) {
            return;
        }
        switch (p->current.type) {
            case TOK_FN:
            case TOK_LET:
            case TOK_IF:
            case TOK_WHILE:
            case TOK_PRINT:
            case TOK_RETURN:
                return;
            default:
                advance(p);
        }
    }
}

static void declaration(parser_t *p)
{
    if (match(p, TOK_FN)) {
        fn_declaration(p);
    } else if (match(p, TOK_LET)) {
        let_declaration(p);
    } else {
        statement(p);
    }
    if (p->panic) {
        synchronize(p);
    }
}

obj_function_t *compile(const char *source, heap_t *heap, globals_t *globals, FILE *err)
{
    parser_t p;
    memset(&p, 0, sizeof(p));
    lexer_init(&p.lexer, source);
    p.err = err;
    p.heap = heap;
    p.globals = globals;

    fn_compiler_t script;
    begin_function(&p, &script, true);
    advance(&p);
    while (!match(&p, TOK_EOF)) {
        declaration(&p);
    }
    obj_function_t *fn = end_function(&p);
    return p.had_error ? NULL : fn;
}
