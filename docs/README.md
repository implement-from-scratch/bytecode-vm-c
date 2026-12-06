# bytecode-vm-c Documentation

This guide builds Mini, a small programming language, as a bytecode compiler and a stack-based virtual machine in C. Read the chapters in order; each one explains one part of the code and names the file it lives in.

## Part 1: From Text to Values

1. [The Mini Language](./01_the_mini_language.md): the language, the pipeline, and how the code is laid out.
2. [Values](./02_values.md): a tagged union, heap objects, and strings (`src/value.c`, `src/object.c`).
3. [The Lexer](./03_the_lexer.md): turning characters into tokens (`src/lexer.c`).

## Part 2: The Compiler

4. [Bytecode and Chunks](./04_bytecode_and_chunks.md): instruction formats, constants, line numbers, and the disassembler (`src/chunk.c`, `src/disasm.c`).
5. [Pratt Parsing](./05_pratt_parsing.md): precedence, prefix and infix rules, assignment, and error recovery (`src/compiler.c`).
6. [Variables and Scope](./06_variables_and_scope.md): globals by index, locals as stack slots (`src/compiler.c`, `src/globals.c`).
7. [Control Flow](./07_control_flow.md): jumps, backpatching, `if`, `while`, `and`, `or` (`src/compiler.c`).
8. [Functions and Calls](./08_functions_and_calls.md): function objects, call frames, returning (`src/compiler.c`, `src/vm.c`).

## Part 3: The Machine

9. [The Virtual Machine](./09_the_virtual_machine.md): the dispatch loop, runtime type checks, and error traces (`src/vm.c`).
10. [Garbage Collection](./10_garbage_collection.md): roots, marking, sweeping, and deciding when to collect (`src/object.c`, `src/vm.c`).
11. [Testing and Next Steps](./11_testing_and_next_steps.md): the tests, and closures, faster dispatch, and more (`tests/`).
