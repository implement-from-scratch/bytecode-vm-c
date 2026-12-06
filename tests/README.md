# Tests

- `test_*.c`: unit tests, each a standalone program linked against everything
  in `src/` except `main.c`. They use `CHECK` from `check.h`.
  - `test_lexer.c`: tokens, keywords, numbers, strings, comments, lines, errors.
  - `test_compiler.c`: emitted opcodes, jump targets, compile errors.
  - `test_vm.c`: program output and runtime errors, through `run.h`, which runs
    source on a VM whose output goes to memory streams.
- `programs/*.mini`: integration programs. Each one's standard output and
  standard error together must match its `.expected` file. A program that
  should fail has a `# expect-status: N` comment.
- `listing/add.mini`: its exact `-d` bytecode listing is checked.
- `integration.sh`: runs all of the above against `./mini`. It takes the
  program path and, optionally, a command to run it under (for example
  valgrind, which `make valgrind` passes).

```bash
make test                 # all unit tests
make test-one T=vm        # only tests/test_vm.c
make integration-test     # tests/integration.sh
```
