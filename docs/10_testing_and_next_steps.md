# Chapter 10: Testing and Next Steps

```bash
make test                 # unit tests: lexer, compiler, VM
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
| `test_vm.c` | arithmetic, number printing (`inf`, `nan`, 14 digits), comparisons, truthiness, short-circuiting, strings, shadowing, assignment chains, loops, recursion, functions as values, and every runtime error message, including a three-level trace |

The compiler tests compare **opcode sequences** rather than full listings, so they do not break when an unrelated constant index or line number changes. One test checks real jump offsets, and the integration test pins one complete listing.

`tests/run.h` runs source on a fresh VM whose `out` and `err` are memory streams, so a VM test is one line:

```c
EXPECT_OUTPUT("fn fib(n) { if n < 2 { return n; } return fib(n - 1) + fib(n - 2); } print fib(20);",
              "6765\n");
```

## Integration tests

Each `tests/programs/NAME.mini` runs through the real `mini` binary, and its standard output and standard error together must match `NAME.expected` exactly. Programs that should fail say so in a comment:

```text
# expect-status: 70
```

The programs cover FizzBuzz, recursion (`fib`, factorial, Euclid's algorithm), strings, scope, two compile errors in one file, a runtime error with a trace, and a stack overflow with its 256-line trace. The script also runs a program from standard input, checks `-d` and the exact listing from chapter 4, and checks the exit code for a missing file.

Valgrind runs all of it, which catches leaks: every object must be on the heap's list and freed by `heap_free`.

## Next steps

Each of these is a self-contained extension.

**Garbage collection.** Unreachable strings are never freed. A mark-and-sweep collector would mark every object reachable from the stack, the globals, and the constants of reachable functions, then free everything on the heap list that is not marked. The list already exists; the work is finding every root, and running the collector at safe points (when allocating).

**Closures.** To let `inner` use `outer`'s `x`, the compiler would resolve `x` as an **upvalue** of `inner` instead of rejecting it. At run time, a closure object holds pointers to captured variables; while `outer` runs they point into its stack slots, and when `outer` returns, each captured variable is copied into the closure (Lua calls this "closing" the upvalue).

**Faster dispatch.** GCC and Clang support "labels as values" (`&&label`, `goto *table[op]`). Each instruction then jumps straight to the next one's code instead of returning to the top of a `switch`, which gives the CPU's branch predictor one indirect branch per instruction instead of one shared branch. CPython uses this when the compiler supports it.

**String interning.** If every string with the same contents were the same object, equality would be a pointer comparison, and a hash table of strings (for dictionaries, or for globals by name) would be cheap.

**More of a language.** Lists, a `for` loop (which the compiler can turn into `while`), native functions written in C (`clock()`, `len()`), and `break`/`continue` (which need jump lists patched at the loop's end).

## Reading

- Robert Nystrom, *Crafting Interpreters* (craftinginterpreters.com), the definitive book on this kind of implementation.
- Roberto Ierusalimschy, Luiz Henrique de Figueiredo, and Waldemar Celes, *The Implementation of Lua 5.0*, on register machines and upvalues.
- Vaughan Pratt, *Top Down Operator Precedence*, POPL 1973.
