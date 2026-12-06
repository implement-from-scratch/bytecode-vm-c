# Source Code

`main.c` holds `main`; every other file here is linked into the unit tests as well.

| File | What it does |
| :--- | :--- |
| `value.c` | the tagged-union value type, truthiness, equality, printing |
| `object.c` | heap objects (strings, functions) and the heap's object list |
| `lexer.c` | source text to tokens |
| `chunk.c` | bytecode, line numbers, constants |
| `globals.c` | global names to indexes, and their values |
| `compiler.c` | single-pass Pratt parser that emits bytecode |
| `disasm.c` | bytecode listings for `-d` and tests |
| `vm.c` | the dispatch loop, call frames, runtime errors |
| `main.c` | reads the program, compiles, runs, sets the exit code |
