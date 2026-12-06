# Bytecode VM in C

A small programming language, Mini, built from scratch: a lexer, a single-pass Pratt parser that compiles straight to bytecode, and a stack-based virtual machine with call frames and a mark-and-sweep garbage collector. Mini has numbers, strings, booleans, `nil`, global and block-scoped variables, `if`/`else`, `while`, and recursive first-class functions. It is an educational implementation, not meant for production use.

```text
fn fib(n) {
    if n < 2 {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}
print fib(25);    # 75025
```

## Architecture Overview

```text
source text --> lexer --> tokens --> compiler --> bytecode --> VM --> output
                lexer.c              compiler.c   chunk.c       vm.c
```

- **`src/lexer.c`**: source text to tokens, on demand; tokens point into the source.
- **`src/compiler.c`**: a Pratt parser that emits bytecode as it parses, with no syntax tree. Resolves globals to indexes and locals to stack slots at compile time, backpatches jumps, and compiles each function into its own chunk.
- **`src/chunk.c`**, **`src/disasm.c`**: bytecode arrays with constants and line numbers, and the `-d` listing.
- **`src/vm.c`**: a switch-dispatched loop over a value stack and call frames, with runtime type checks and error traces.
- **`src/value.c`**, **`src/object.c`**, **`src/globals.c`**: values, heap strings and functions, and the global table.

## Memory Layout

Values are 16-byte tagged unions; strings and functions live on the heap, all linked into one list. While a call runs, its frame is a window onto the shared value stack:

```text
value_t (16 bytes)                 obj_string_t (one malloc)
+--------+--------+-----------+    +------+------+-----+-----------------+
| type   | (pad)  | as: bool  |    | type | next | len | chars... '\0'   |
| 4 B    | 4 B    | / double  |    +------+------+-----+-----------------+
|        |        | / obj_t * | -->  every object starts with obj_t {type, next}
+--------+--------+-----------+

vm.stack (65,536 values)                         vm.frames
+--------+-----+-----+-----+-----+-----+-----+   +------------------------+
| script | fib | 3   | fib | 2   | tmp |     |   | [0] fn=script slots=0  |
+--------+-----+-----+-----+-----+-----+-----+   | [1] fn=fib    slots=1  |
  ^        ^           ^                ^        | [2] fn=fib    slots=3  |
  |        |           |                top      +------------------------+
  |        |           frame 2: slot 0 = fib, slot 1 = n (2)
  |        frame 1: slot 0 = fib, slot 1 = n (3)
  frame 0 (script): slot 0 = the script function

heap.objects --> [string "fib"] --> [function fib] --> [function script] --> NULL
```

`OP_GET_LOCAL 1` reads `frame->slots[1]`, so the same instruction finds `n` at any depth. Returning sets `top` back to the frame's first slot, discarding the callee, its arguments, and its locals at once.

## How it Works

1. **Lex**: the compiler pulls tokens from the lexer one at a time.
2. **Compile**: for each construct, the parser emits instructions into the current function's chunk; forward jumps are patched once their targets are known.
3. **Run**: the VM pushes the script as frame 0 and loops: read an opcode, operate on the stack, repeat.
4. **Call**: `OP_CALL n` makes the callee and its `n` arguments the base of a new frame; `OP_RETURN` drops the frame and leaves the result in its place.
5. **Fail**: a runtime error prints the message and the line of every active frame, innermost first.

## Building and Testing

Requires a C11 compiler and `make`.

```bash
make build                     # ./mini
./mini program.mini            # run a file (or pipe a program to ./mini)
./mini -d program.mini         # print the bytecode, then run
./mini -g program.mini         # garbage collector statistics at the end
make test                      # unit tests (lexer, compiler, VM, collector)
make test-one T=vm             # one unit test
make integration-test          # tests/programs/*.mini against expected output
make check                     # format-check, cppcheck, unit and integration tests
make sanitize                  # everything under ASan and UBSan
make valgrind                  # everything under valgrind
make docker-check              # check and sanitize inside the Dockerfile's image
```

Formatting uses clang-format 18.1.8 (`pipx install clang-format==18.1.8`), the version CI pins.

## Documentation

The guide in [docs/](docs/README.md) explains the code chapter by chapter:

1. [The Mini Language](docs/01_the_mini_language.md)
2. [Values](docs/02_values.md)
3. [The Lexer](docs/03_the_lexer.md)
4. [Bytecode and Chunks](docs/04_bytecode_and_chunks.md)
5. [Pratt Parsing](docs/05_pratt_parsing.md)
6. [Variables and Scope](docs/06_variables_and_scope.md)
7. [Control Flow](docs/07_control_flow.md)
8. [Functions and Calls](docs/08_functions_and_calls.md)
9. [The Virtual Machine](docs/09_the_virtual_machine.md)
10. [Garbage Collection](docs/10_garbage_collection.md)
11. [Testing and Next Steps](docs/11_testing_and_next_steps.md)

## Limitations

No closures, no data structures beyond strings, and no native functions. Chapter 11 describes how to add each.

## License

MIT. See [LICENSE](LICENSE).
