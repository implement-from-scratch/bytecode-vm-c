# Chapter 01: The Mini Language

This guide builds an implementation of a small programming language, Mini, in about 2,300 lines of C, comments included. It does not walk a syntax tree. It compiles the program to **bytecode**, a compact list of instructions for an imaginary machine, and then runs that bytecode on a **virtual machine** written in C. CPython, Lua, Ruby (YARV), and the Java Virtual Machine all work this way.

## A taste of Mini

```text
# Comments start with #.
let greeting = "hello";

fn fib(n) {
    if n < 2 {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

let i = 0;
while i < 5 {
    print greeting + " " + "fib";
    print fib(i * 5);
    i = i + 1;
}
```

| Feature | Syntax |
| :--- | :--- |
| values | numbers (`3`, `2.5`), strings (`"hi\n"`), `true`, `false`, `nil` |
| variables | `let x = 1;` (global at the top level, local inside a block), `x = 2;` |
| arithmetic | `+ - * / %`, unary `-`; `+` also joins two strings |
| comparison | `== != < <= > >=` |
| logic | `and`, `or` (they short-circuit and return an operand), `!` |
| control flow | `if cond { } else if cond { } else { }`, `while cond { }` |
| functions | `fn name(a, b) { return a + b; }`, called as `name(1, 2)`; functions are values |
| output | `print expr;` |

Conditions need no parentheses, and the braces are required. Only `nil` and `false` count as false.

There are no closures: a function can use its own parameters and locals, and globals, but not the locals of a function around it. Chapter 10 explains what closures would take.

## Running it

```bash
make build
./mini program.mini        # run a file
echo 'print 6 * 7;' | ./mini
./mini -d program.mini     # print the bytecode, then run
```

Exit status 65 means a compile error, 70 a runtime error, 66 a file that cannot be read (the `sysexits.h` codes).

## The pipeline

```text
source text --> lexer --> tokens --> compiler --> bytecode --> VM --> output
                lexer.c              compiler.c   chunk.c       vm.c
```

1. The **lexer** groups characters into tokens: `let`, `x`, `=`, `1`, `;`.
2. The **compiler** reads tokens and emits bytecode in a single pass. There is no syntax tree: each construct turns into instructions as soon as it is recognized.
3. The **VM** runs the bytecode with a stack of values and a stack of call frames.

## How the code is laid out

| File | Responsibility | Chapter |
| :--- | :--- | :--- |
| `src/value.c` | the value type: numbers, booleans, nil, objects | 2 |
| `src/object.c` | heap objects: strings and functions | 2 |
| `src/lexer.c` | source text to tokens | 3 |
| `src/chunk.c` | bytecode arrays, constants, line numbers | 4 |
| `src/disasm.c` | printing bytecode (`-d`) | 4 |
| `src/compiler.c` | Pratt parser and code generator | 5 to 8 |
| `src/globals.c` | global variable table | 6 |
| `src/vm.c` | the interpreter loop | 8, 9 |
| `src/main.c` | reading the program, exit codes | 9 |
