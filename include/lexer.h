#ifndef LEXER_H
#define LEXER_H

#include <stddef.h>

/*
 * Turns source text into tokens, one at a time, on demand. Tokens point
 * into the source; nothing is copied.
 */
typedef enum {
    /* punctuation */
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_LBRACE,
    TOK_RBRACE,
    TOK_COMMA,
    TOK_SEMICOLON,
    TOK_PLUS,
    TOK_MINUS,
    TOK_STAR,
    TOK_SLASH,
    TOK_PERCENT,
    TOK_BANG,
    TOK_BANG_EQUAL,
    TOK_EQUAL,
    TOK_EQUAL_EQUAL,
    TOK_LESS,
    TOK_LESS_EQUAL,
    TOK_GREATER,
    TOK_GREATER_EQUAL,
    /* literals */
    TOK_IDENT,
    TOK_STRING,
    TOK_NUMBER,
    /* keywords */
    TOK_AND,
    TOK_ELSE,
    TOK_FALSE,
    TOK_FN,
    TOK_IF,
    TOK_LET,
    TOK_NIL,
    TOK_OR,
    TOK_PRINT,
    TOK_RETURN,
    TOK_TRUE,
    TOK_WHILE,
    /* special */
    TOK_ERROR, /* start points at an error message instead of source */
    TOK_EOF
} token_type_t;

typedef struct {
    token_type_t type;
    const char *start;
    size_t len;
    int line;
} token_t;

typedef struct {
    const char *start;   /* start of the token being scanned */
    const char *current; /* next character to look at */
    int line;
} lexer_t;

void lexer_init(lexer_t *lx, const char *source);
token_t lexer_next(lexer_t *lx);

/* "TOK_IDENT" style names, for tests and debugging. */
const char *token_type_name(token_type_t type);

#endif /* LEXER_H */
