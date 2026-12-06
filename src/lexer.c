#include "lexer.h"

#include <stdbool.h>
#include <string.h>

void lexer_init(lexer_t *lx, const char *source)
{
    lx->start = source;
    lx->current = source;
    lx->line = 1;
}

static bool at_end(const lexer_t *lx)
{
    return *lx->current == '\0';
}

static char advance(lexer_t *lx)
{
    return *lx->current++;
}

static char peek(const lexer_t *lx)
{
    return *lx->current;
}

static char peek_next(const lexer_t *lx)
{
    return at_end(lx) ? '\0' : lx->current[1];
}

static bool match(lexer_t *lx, char expected)
{
    if (at_end(lx) || *lx->current != expected) {
        return false;
    }
    lx->current++;
    return true;
}

static token_t make(const lexer_t *lx, token_type_t type)
{
    token_t t = {type, lx->start, (size_t)(lx->current - lx->start), lx->line};
    return t;
}

static token_t error(const lexer_t *lx, const char *message)
{
    token_t t = {TOK_ERROR, message, strlen(message), lx->line};
    return t;
}

static bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static bool is_alpha(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

/* Skips spaces, tabs, newlines (counting them), and # comments. */
static void skip_space(lexer_t *lx)
{
    for (;;) {
        char c = peek(lx);
        if (c == ' ' || c == '\t' || c == '\r') {
            advance(lx);
        } else if (c == '\n') {
            lx->line++;
            advance(lx);
        } else if (c == '#') {
            while (peek(lx) != '\n' && !at_end(lx)) {
                advance(lx);
            }
        } else {
            return;
        }
    }
}

static const struct {
    const char *word;
    token_type_t type;
} KEYWORDS[] = {
    {"and", TOK_AND},
    {"else", TOK_ELSE},
    {"false", TOK_FALSE},
    {"fn", TOK_FN},
    {"if", TOK_IF},
    {"let", TOK_LET},
    {"nil", TOK_NIL},
    {"or", TOK_OR},
    {"print", TOK_PRINT},
    {"return", TOK_RETURN},
    {"true", TOK_TRUE},
    {"while", TOK_WHILE},
};

static token_t identifier(lexer_t *lx)
{
    while (is_alpha(peek(lx)) || is_digit(peek(lx))) {
        advance(lx);
    }
    size_t len = (size_t)(lx->current - lx->start);
    for (size_t i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); i++) {
        if (strlen(KEYWORDS[i].word) == len && memcmp(KEYWORDS[i].word, lx->start, len) == 0) {
            return make(lx, KEYWORDS[i].type);
        }
    }
    return make(lx, TOK_IDENT);
}

static token_t number(lexer_t *lx)
{
    while (is_digit(peek(lx))) {
        advance(lx);
    }
    /* A fraction needs a digit after the dot, so "1." is not a number. */
    if (peek(lx) == '.' && is_digit(peek_next(lx))) {
        advance(lx);
        while (is_digit(peek(lx))) {
            advance(lx);
        }
    }
    return make(lx, TOK_NUMBER);
}

/* The token includes the quotes and any backslash escapes; the compiler
 * decodes them when it makes the string constant. */
static token_t string(lexer_t *lx)
{
    while (peek(lx) != '"') {
        if (at_end(lx) || peek(lx) == '\n') {
            return error(lx, "unterminated string");
        }
        if (peek(lx) == '\\' && peek_next(lx) != '\0' && peek_next(lx) != '\n') {
            advance(lx); /* skip the backslash, so \" does not end the string */
        }
        advance(lx);
    }
    advance(lx); /* closing quote */
    return make(lx, TOK_STRING);
}

token_t lexer_next(lexer_t *lx)
{
    skip_space(lx);
    lx->start = lx->current;
    if (at_end(lx)) {
        return make(lx, TOK_EOF);
    }
    char c = advance(lx);
    if (is_alpha(c)) {
        return identifier(lx);
    }
    if (is_digit(c)) {
        return number(lx);
    }
    switch (c) {
        case '(':
            return make(lx, TOK_LPAREN);
        case ')':
            return make(lx, TOK_RPAREN);
        case '{':
            return make(lx, TOK_LBRACE);
        case '}':
            return make(lx, TOK_RBRACE);
        case ',':
            return make(lx, TOK_COMMA);
        case ';':
            return make(lx, TOK_SEMICOLON);
        case '+':
            return make(lx, TOK_PLUS);
        case '-':
            return make(lx, TOK_MINUS);
        case '*':
            return make(lx, TOK_STAR);
        case '/':
            return make(lx, TOK_SLASH);
        case '%':
            return make(lx, TOK_PERCENT);
        case '!':
            return make(lx, match(lx, '=') ? TOK_BANG_EQUAL : TOK_BANG);
        case '=':
            return make(lx, match(lx, '=') ? TOK_EQUAL_EQUAL : TOK_EQUAL);
        case '<':
            return make(lx, match(lx, '=') ? TOK_LESS_EQUAL : TOK_LESS);
        case '>':
            return make(lx, match(lx, '=') ? TOK_GREATER_EQUAL : TOK_GREATER);
        case '"':
            return string(lx);
        default:
            return error(lx, "unexpected character");
    }
}

const char *token_type_name(token_type_t type)
{
    static const char *const NAMES[] = {
        "TOK_LPAREN",    "TOK_RPAREN",     "TOK_LBRACE",     "TOK_RBRACE",        "TOK_COMMA",
        "TOK_SEMICOLON", "TOK_PLUS",       "TOK_MINUS",      "TOK_STAR",          "TOK_SLASH",
        "TOK_PERCENT",   "TOK_BANG",       "TOK_BANG_EQUAL", "TOK_EQUAL",         "TOK_EQUAL_EQUAL",
        "TOK_LESS",      "TOK_LESS_EQUAL", "TOK_GREATER",    "TOK_GREATER_EQUAL", "TOK_IDENT",
        "TOK_STRING",    "TOK_NUMBER",     "TOK_AND",        "TOK_ELSE",          "TOK_FALSE",
        "TOK_FN",        "TOK_IF",         "TOK_LET",        "TOK_NIL",           "TOK_OR",
        "TOK_PRINT",     "TOK_RETURN",     "TOK_TRUE",       "TOK_WHILE",         "TOK_ERROR",
        "TOK_EOF",
    };
    return (size_t)type < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[type] : "TOK_?";
}
