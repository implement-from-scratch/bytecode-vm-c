# Chapter 11: Testing and Next Steps

```bash
make test                 # unit tests: lexer, compiler, VM, garbage collector
make test-one T=compiler  # one of them
make integration-test     # tests/programs/*.mini against expected output
make sanitize             # all of it under AddressSanitizer and UBSan
make valgrind             # all of it under valgrind
```

## Unit tests

| Test | What it pins down |
| :--- | :--- |
| `test_lexer.c` | every token type, keywords versus longer identifiers, numbers, strings with escaped quotes, unterminated strings, comments, line counting, bad characters |
| `test_compiler.c` | the opcodes emitted for precedence, associativity, `and`/`or`, variables, scopes, `if`/`while`, and functions; exact jump targets; every compile error message; recovery that reports errors on two lines; deep nesting rejected |
| `test_vm.c` | arithmetic, number printing (`inf`, `nan`, 14 digits), comparisons, truthiness, short-circuiting, strings, shadowing, assignment chains, loops, recursion, functions as values, and every runtime error message, including a three-level trace; then all of it again with a collection before every allocation |
| `test_gc.c` | garbage is freed and the heap stays under its threshold, reachable objects survive hundreds of collections, a collection with no roots frees everything, and marking follows a function to its name and constants |

The compiler tests compare **opcode sequences** rather than full listings, so they do not break when an unrelated constant index or line number changes. One test checks real jump offsets, and the integration test pins one complete listing.

`tests/run.h` runs source on a fresh VM whose `out` and `err` are memory streams, so a VM test is one line:

```c
EXPECT_OUTPUT(
    "fn fib(n) { if n < 2 { return n; } return fib(n - 1) + fib(n - 2); } print fib(20);",
    "6765\n");
```

## Integration tests

Each `tests/programs/NAME.mini` runs through the real `mini` binary, and its standard output and standard error together must match `NAME.expected` exactly. Programs that should fail say so in a comment:

```text
# expect-status: 70
```

The programs cover FizzBuzz, recursion (`fib`, factorial, Euclid's algorithm), strings, scope, a program that creates 60,000 strings and keeps three, two compile errors in one file, a runtime error with a trace, and a stack overflow with its 256-line trace. Every program then runs a second time with `MINI_GC_STRESS=1`. The script also runs a program from standard input, checks `-d` and the exact listing from chapter 4, checks that `-g` reports collections, and checks the exit code for a missing file.

Valgrind runs all of it. That catches two kinds of collector bug: a leak (an object never freed) and, more importantly with stress mode, a use after free (an object freed while the program could still reach it).

## Next steps

Each of these is a self-contained extension.

**Closures.** To let `inner` use `outer`'s `x`, the compiler would resolve `x` as an **upvalue** of `inner` instead of rejecting it. At run time, a closure object holds pointers to captured variables; while `outer` runs they point into its stack slots, and when `outer` returns, each captured variable is copied into the closure (Lua calls this "closing" the upvalue).

**Faster dispatch.** GCC and Clang support "labels as values" (`&&label`, `goto *table[op]`). Each instruction then jumps straight to the next one's code instead of returning to the top of a `switch`, which gives the CPU's branch predictor one indirect branch per instruction instead of one shared branch. CPython uses this when the compiler supports it.

**String interning.** If every string with the same contents were the same object, equality would be a pointer comparison, and a hash table of strings (for dictionaries, or for globals by name) would be cheap.

**More of a language.** Lists, a `for` loop (which the compiler can turn into `while`), native functions written in C (`clock()`, `len()`), and `break`/`continue` (which need jump lists patched at the loop's end).

## Reading

- Robert Nystrom, *Crafting Interpreters* (craftinginterpreters.com), the definitive book on this kind of implementation.
- Roberto Ierusalimschy, Luiz Henrique de Figueiredo, and Waldemar Celes, *The Implementation of Lua 5.0*, on register machines and upvalues.
- Vaughan Pratt, *Top Down Operator Precedence*, POPL 1973.
