# LEEL 0.0.1

LEEL is a small C interpreter prototype for a stack language. The current build supports integer and string values, Blocks, lexical data paths, immutable Code operations, stack primitives, contracts, calls, file execution, and a REPL. It implements the documented 0.0.1 subset, not the full language concept.

## Source map

- `src/value.*` defines tagged values, immutable strings, Block references, and structured Code operations.
- `src/block.*` stores named fields, one-based numeric elements, lexical parents, and Block ownership.
- `src/primitives.*` contains built-in words and their stack effects.
- `src/contract.*` parses and validates stack contracts; `src/execute.*` runs checked Block calls.
- `src/display.*` implements `.s`, `words`, and `see` output.
- `src/lexer.*` tokenizes source and records line/column positions; `src/eval.*` evaluates input units and drives file and REPL streams.
- `src/main.c` selects help, version, file mode, or TTY/promptless stdin REPL mode.
- `lib/core.leel` defines `square`, `inc`, and `twice` as ordinary LEEL words.
- `examples/` contains runnable examples for output, Blocks, contracts, and `execute`.

`object.field` and `object[index]` read values without executing Block or Code values. `'path` returns a Block or Code reference. `-> path` changes an existing scalar slot when the new value has the same type. Numeric slots in Blocks with Code are immutable. Ownership edges let a Block invalidate owned children when it is destroyed.

## Build and test

Windows with MinGW Makefiles:

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

Windows with Visual Studio:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022"
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

Unix with Makefiles or Ninja:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

With a single-config generator, the executable is `build/leel` on Unix or `build\leel.exe` on Windows. Visual Studio places it under `build\Debug\leel.exe`.

See the [acceptance map and build results](doc/Ground_Zero_Acceptance.md) for the A01–A27 scenarios and stress tests.

## Run

```text
leel --help
leel --version
leel examples/hello.leel
```

With no file argument, a terminal gets the interactive banner and prompts. Piped stdin uses the same evaluator without prompts or `ok`; it continues after an input-unit error and exits with status 1 if any unit failed. `exit` ends either REPL mode. File mode stops at the first error, writes program output to stdout and diagnostics to stderr, and rejects `exit`.

`examples/hello.leel` prints `Hello World!`; `examples/blocks.leel` reads and writes named fields; `examples/execute.leel` stores a Block and runs it, then explicitly executes a nested Block. `examples/contracts.leel` calls the three words from `lib/core.leel`.

Load the core definitions and run the contracts example in one VM. In PowerShell, pipe the two sources in order:

```powershell
Get-Content lib/core.leel, examples/contracts.leel | .\build\leel.exe
```

Unix can pipe both files to the promptless REPL:

```sh
cat lib/core.leel examples/contracts.leel | ./build/leel
```

The output is `25`, `6`, and `10`, each on its own line. To inspect a core word in the same session, append `'square see` after the definitions. `see` shows the contract and structured Block body.

A Block without a contract is stored as data. Use `execute` to run its body:

```forth
test: { "hello" print } ;
test execute
```

For a word that runs when you enter its name, declare its stack contract:

```forth
greet: ( -- ) { "hello" print } ;
greet
```

## Scope

Ground Zero checks straight-line stack effects, concrete types and statically known `execute` targets. The lexer uses a fixed grammar. DSL syntax extensions, full effect and behavior contracts, recursion, closure capture, `new`, and self-hosting are later language work. Block nesting, call depth, and effect-inference depth are bounded. See [the prototype requirements](doc/LEEL_Prototype_TZ.md), [the 0.0.1 semantics](doc/Ground_Zero_Semantics.md), and [the language design](doc/LEEL.md).

## Sanitizers

AddressSanitizer and UndefinedBehaviorSanitizer can be requested on supported GCC/Clang toolchains with `-DLEEL_SANITIZERS=ON`. CMake probes compilation and linking before enabling them. The installed MinGW GCC 5.3.0 lacks the required runtime libraries. The [acceptance results](doc/Ground_Zero_Acceptance.md#verified-builds) record the successful MSVC AddressSanitizer run and its commands.
