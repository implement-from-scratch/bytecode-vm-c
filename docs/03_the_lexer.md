# Chapter 03: The Lexer

The compiler should not have to think about characters. The **lexer** (or scanner) turns the source into **tokens**: keywords, names, numbers, strings, and punctuation, each with its line number.

```text
let total = price * 2;

TOK_LET  TOK_IDENT(total)  TOK_EQUAL  TOK_IDENT(price)  TOK_STAR  TOK_NUMBER(2)  TOK_SEMICOLON
```

## Tokens point into the source

```c
typedef struct {
    token_type_t type;
    const char *start;
    size_t len;
    int line;
} token_t;
```

A token does not copy its text. It records where in the source it starts and how long it is, so the source must stay alive while tokens are in use (it does: `main` keeps it until the end). The lexer produces one token at a time, when the compiler asks with `lexer_next`, so it never holds a list of tokens either.

## Scanning

`lexer_next` skips whitespace and comments, remembers where the token starts, and looks at the first character:

- A letter or `_` starts an identifier or keyword.
- A digit starts a number.
- `"` starts a string.
- Anything else is punctuation, or an error.

Two-character operators look one character ahead:

```c
case '<':
    return make(lx, match(lx, '=') ? TOK_LESS_EQUAL : TOK_LESS);
```

`match` consumes the next character only if it is the expected one, so `<=` becomes one token and `< =` becomes two.

## Keywords

An identifier is scanned as a run of letters, digits, and underscores, then compared with the keyword table:

```c
for (size_t i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); i++) {
    if (strlen(KEYWORDS[i].word) == len && memcmp(KEYWORDS[i].word, lx->start, len) == 0) {
        return make(lx, KEYWORDS[i].type);
    }
}
return make(lx, TOK_IDENT);
```

Scanning the whole word first is what makes `iffy` an identifier rather than the keyword `if` followed by `fy`. With twelve keywords a linear search costs nothing noticeable; a larger language would use a hash table or a hand-built decision tree on the first letters.

## Numbers and strings

A number is digits, optionally followed by a dot and more digits. The dot must be followed by a digit, so `7.` is the number `7` and then a stray `.`. The lexer does not convert the text; the compiler calls `strtod` on it.

A string runs to the next unescaped `"` on the same line. The token includes the quotes and keeps escapes like `\n` as written; the compiler decodes them when it creates the string constant (chapter 5). The lexer only has to know that `\"` does not end the string:

```c
if (peek(lx) == '\\' && peek_next(lx) != '\0' && peek_next(lx) != '\n') {
    advance(lx); /* skip the backslash, so \" does not end the string */
}
```

## Errors are tokens

When the lexer meets something it cannot scan (an unterminated string, a `@`), it returns a `TOK_ERROR` token whose `start` points at a message instead of source text:

```c
static token_t error(const lexer_t *lx, const char *message)
{
    token_t t = {TOK_ERROR, message, strlen(message), lx->line};
    return t;
}
```

The lexer never prints anything and never stops. The compiler reports the error with the right line number and carries on, so one bad character produces one clear message.

## Line numbers

The lexer counts newlines as it skips them, and every token carries the current line. The compiler copies the line of each token into the bytecode (chapter 4), which is how a runtime error deep inside a function can still say `[line 12]`.
