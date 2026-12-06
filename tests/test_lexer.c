/* Unit tests for src/lexer.c. */
#include "check.h"
#include "lexer.h"

#include <string.h>

/* Lexes source and checks the token types, in order, ending at TOK_EOF. */
static void expect_types(const char *source, const token_type_t *types, size_t n)
{
    lexer_t lx;
    lexer_init(&lx, source);
    for (size_t i = 0; i < n; i++) {
        token_t t = lexer_next(&lx);
        if (t.type != types[i]) {
            fprintf(stderr,
                    "token %zu: got %s, expected %s\n",
                    i,
                    token_type_name(t.type),
                    token_type_name(types[i]));
        }
        CHECK(t.type == types[i]);
    }
    CHECK(lexer_next(&lx).type == TOK_EOF);
    CHECK(lexer_next(&lx).type == TOK_EOF); /* stays at the end */
}

#define EXPECT_TYPES(source, ...)                                           \
    do {                                                                    \
        const token_type_t types_[] = {__VA_ARGS__};                        \
        expect_types((source), types_, sizeof(types_) / sizeof(types_[0])); \
    } while (0)

static void test_punctuation_and_operators(void)
{
    EXPECT_TYPES("(){},;+-*/%",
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
                 TOK_PERCENT);
    EXPECT_TYPES("! != = == < <= > >=",
                 TOK_BANG,
                 TOK_BANG_EQUAL,
                 TOK_EQUAL,
                 TOK_EQUAL_EQUAL,
                 TOK_LESS,
                 TOK_LESS_EQUAL,
                 TOK_GREATER,
                 TOK_GREATER_EQUAL);
}

static void test_keywords_and_identifiers(void)
{
    EXPECT_TYPES("and else false fn if let nil or print return true while",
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
                 TOK_WHILE);
    /* A keyword inside a longer word is an identifier. */
    EXPECT_TYPES(
        "iffy letter _fn x1 printer", TOK_IDENT, TOK_IDENT, TOK_IDENT, TOK_IDENT, TOK_IDENT);
}

static void test_numbers(void)
{
    lexer_t lx;
    lexer_init(&lx, "12 3.25 7.");
    token_t t = lexer_next(&lx);
    CHECK(t.type == TOK_NUMBER && t.len == 2);
    t = lexer_next(&lx);
    CHECK(t.type == TOK_NUMBER && t.len == 4);
    t = lexer_next(&lx); /* "7." is the number 7, then an unexpected '.' */
    CHECK(t.type == TOK_NUMBER && t.len == 1);
    CHECK(lexer_next(&lx).type == TOK_ERROR);
}

static void test_strings(void)
{
    lexer_t lx;
    lexer_init(&lx, "\"hello\" \"say \\\"hi\\\"\" \"open");
    token_t t = lexer_next(&lx);
    CHECK(t.type == TOK_STRING && t.len == 7); /* quotes included */
    t = lexer_next(&lx);
    CHECK(t.type == TOK_STRING && t.len == 12); /* an escaped quote does not end it */
    t = lexer_next(&lx);
    CHECK(t.type == TOK_ERROR && strncmp(t.start, "unterminated string", t.len) == 0);

    lexer_init(&lx, "\"line\nbreak\"");
    CHECK(lexer_next(&lx).type == TOK_ERROR); /* strings end on their line */
}

static void test_lines_and_comments(void)
{
    lexer_t lx;
    lexer_init(&lx, "let # a comment ; with tokens\n\n  x # another\n=");
    token_t t = lexer_next(&lx);
    CHECK(t.type == TOK_LET && t.line == 1);
    t = lexer_next(&lx);
    CHECK(t.type == TOK_IDENT && t.line == 3 && t.len == 1 && t.start[0] == 'x');
    t = lexer_next(&lx);
    CHECK(t.type == TOK_EQUAL && t.line == 4);
    CHECK(lexer_next(&lx).type == TOK_EOF);
}

static void test_unexpected_character(void)
{
    lexer_t lx;
    lexer_init(&lx, "let @");
    CHECK(lexer_next(&lx).type == TOK_LET);
    token_t t = lexer_next(&lx);
    CHECK(t.type == TOK_ERROR && strncmp(t.start, "unexpected character", t.len) == 0);
}

int main(void)
{
    test_punctuation_and_operators();
    test_keywords_and_identifiers();
    test_numbers();
    test_strings();
    test_lines_and_comments();
    test_unexpected_character();
    printf("lexer tests passed\n");
    return 0;
}
