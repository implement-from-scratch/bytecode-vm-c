# Chapter 05: Pratt Parsing

The compiler has to understand that `1 + 2 * 3` means `1 + (2 * 3)` and that `a - b - c` means `(a - b) - c`. It does this with a **Pratt parser** (after Vaughan Pratt, 1973), also called top-down operator precedence parsing. It handles any number of precedence levels with one short function and a table.

## Single pass

Many compilers parse source into a syntax tree and then walk the tree to generate code. Mini's compiler does both at once: when the parser recognizes `a + b`, it has already emitted the code for `a` and `b`, and it emits `OP_ADD` right there. No tree is ever built. This saves memory and code, and it is how Lua's compiler works. The cost is that the compiler cannot look at a whole function before generating code for it, which rules out optimizations that need that view.

## Precedence levels

```c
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
```

Higher levels bind more tightly.

## Prefix and infix

Every token type has a row in the rule table:

```c
static const rule_t RULES[] = {
    [TOK_LPAREN] = {grouping, call, PREC_CALL},
    [TOK_MINUS] = {unary, binary, PREC_TERM},
    [TOK_PLUS] = {NULL, binary, PREC_TERM},
    [TOK_STAR] = {NULL, binary, PREC_FACTOR},
    ...
    [TOK_NUMBER] = {number, NULL, PREC_NONE},
    ...
};
```

- The **prefix** function runs when the token starts an expression: a number, a name, `(` for grouping, `-` for negation.
- The **infix** function runs when the token comes after a complete operand: `+` in `a + b`, `(` in `f(x)`.
- The **precedence** is how tightly the token binds as an infix operator.

The same token can have both roles. `-` is negation as a prefix and subtraction as an infix; `(` is grouping as a prefix and a call as an infix.

## The core loop

```c
static void parse_precedence(parser_t *p, precedence_t prec)
{
    ...nesting check (below)...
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
    ...
}
```

Read it as: "parse an expression, but only absorb operators that bind at least as tightly as `prec`." It parses one prefix expression, then, as long as the next token is an infix operator strong enough, hands the expression so far to that operator, which parses its right side.

The binary operator's right side is parsed one level higher than its own:

```c
static void binary(parser_t *p, bool can_assign)
{
    (void)can_assign;
    token_type_t op = p->previous.type;
    parse_precedence(p, (precedence_t)(get_rule(op)->prec + 1));
    switch (op) {
        case TOK_PLUS:
            emit(p, OP_ADD);
            break;
        ...
```

## Tracing 1 + 2 * 3

```text
parse_precedence(ASSIGNMENT)
  prefix number: emit CONSTANT 1
  next is '+' (TERM >= ASSIGNMENT): call binary
    binary '+': parse_precedence(FACTOR)          <- TERM + 1
      prefix number: emit CONSTANT 2
      next is '*' (FACTOR >= FACTOR): call binary
        binary '*': parse_precedence(UNARY)
          prefix number: emit CONSTANT 3
          next is ';' (NONE): stop
        emit MULTIPLY
      next is ';': stop
    emit ADD
```

The output is `CONSTANT 1, CONSTANT 2, CONSTANT 3, MULTIPLY, ADD`: the multiplication happened first. For `1 - 2 - 3`, the first `-` parses its right side at FACTOR level, which will not absorb the second `-` (TERM < FACTOR). So the first subtraction completes, and the loop in the outer call picks up the second `-`. That gives `(1 - 2) - 3`, left associativity, from the `+ 1` alone.

The unit tests check both orders in the emitted bytecode.

## Assignment

`=` is the lowest-precedence operator and is right-associative, and its left side must be a variable. The parser handles it in the prefix function for names:

```c
bool assign = can_assign && match(p, TOK_EQUAL);
if (assign) {
    expression(p);
}
emit(p, assign ? set_op : get_op);
```

`can_assign` is true only when the expression is being parsed at assignment level. In `a * b = c`, `b` is parsed as the right side of `*`, at FACTOR level, so it may not take the `=`. The `=` is then left over, and `parse_precedence` reports it:

```c
if (can_assign && match(p, TOK_EQUAL)) {
    ERROR(p, "invalid assignment target");
}
```

Because the value of the right side is parsed by `expression`, which starts again at assignment level, `a = b = 3` assigns 3 to `b` and then the result to `a`.

## Errors and recovery

On an error, the parser prints it and enters **panic mode**: further errors are suppressed until `synchronize` skips to a likely statement boundary (after a `;`, or before `let`, `fn`, `if`, ...). This lets one compile report several independent errors without a cascade of nonsense from the first one:

```text
[line 4] error at '=': expected a variable name
[line 5] error at ';': expected an expression
```

A recursive parser can be crashed by deep nesting: `((((...1...))))` with thousands of parentheses would overflow the C stack. The parser counts its nesting and reports `expression is nested too deeply` past 200 levels.

## String escapes

The `string` prefix function decodes `\n`, `\t`, `\"`, and `\\` while copying the token's text (without its quotes) into a new string object, and reports any other escape as an error. The decoded string can only be shorter than the source text, so one buffer of the token's length is enough.
