# LEEL 0.0.1

This repository contains the portable C build skeleton, value and VM core, Block storage, primitive token evaluator, Block literals and data declarations, and early path read/write/reference syntax. Contract-based calls and full user-word execution are still ahead.

## Source map

- `src/value.h` / `src/value.c` define tagged values, immutable strings, retained Block references, and structured operation values.
- `src/block.h` / `src/block.c` hold ordered named slots, one-based numeric elements, stable slot references, lexical-parent IDs, and Block lifetime/write rules.
- `src/primitives.h` / `src/primitives.c` hold the shared stack effects and implementations for built-in operations.
- `src/vm.h` / `src/vm.c` hold the semantic stack, call-frame boundary, diagnostics, and Root Block.
- `src/storage.h` provides checked vector growth shared by the VM and Block storage.
- `src/lexer.h` / `src/lexer.c` tokenize source with positions; `src/eval.h` / `src/eval.c` evaluate complete primitive-token units and drive file/REPL streams.
- `src/main.c` selects help, version, file mode, or TTY/promptless stdin REPL mode.

Paths resolve their first name through the lexical Block chain and resolve later components directly in the reached Block. `object.field` and `object[index]` read values without executing Block or Code values; `'path` returns a Block or Code reference, and `-> path` changes an existing INT/STRING slot only when the type matches. Numeric slots in Blocks with Code are immutable.

Ownership edges connect a Block to its children for cascading invalidation; slot and stack Values are control references that retain the child until `leel_value_clear` releases them.

## Build on Windows

The available GCC 5.3.0 accepts strict C11 mode (`-std=c11`) but does not recognize `-std=c17`. The code is kept C11-compatible, as permitted by the prototype specification. With the installed GCC and CMake:

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

Run the CLI with `build\leel.exe --help`, `build\leel.exe --version`, or `build\leel.exe script.leel`.

With no file argument, a terminal gets the interactive banner and prompts. Piped stdin uses the same evaluator without prompts or `ok`; it continues after an input-unit error and exits with status 1 if any unit failed. `exit` ends either REPL mode. A file runs without prompts, stops at the first error, writes program output to stdout and diagnostics to stderr, and rejects `exit`.

For a multi-config generator such as Visual Studio, omit `-DCMAKE_BUILD_TYPE=Debug` and use `cmake --build build --config Debug`, `ctest --test-dir build -C Debug --output-on-failure`; the executable is under `build\Debug\leel.exe`. Unix Makefiles and Ninja are single-config generators: set `CMAKE_BUILD_TYPE` at configure time and use `ctest --test-dir build --output-on-failure`.

## Sanitizers

AddressSanitizer and UndefinedBehaviorSanitizer can be requested on supported GCC/Clang toolchains with `-DLEEL_SANITIZERS=ON`. CMake compiles and links a probe with the sanitizer flags before enabling them, and fails configuration for unsupported toolchains. The installed MinGW GCC 5.3.0 rejected `-fsanitize=address,undefined`, so sanitizer builds are unavailable with this toolchain.
