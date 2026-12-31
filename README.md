<img src="doc/leel-logo.svg" alt="LEEL logo" width="213" />

# LEEL — Lean Executor Lang

**A minimal, extensible, stack-based programming language designed for humans and AI coding agents alike.**

LEEL is an experimental concatenative language and programmable execution environment. It explores how a small Forth-inspired core could offer the flexibility of Lua-like data structures, the code-as-data approach of Lisp, and machine-checkable contracts, without hiding the underlying machine.

The project is at an early stage: the accepted C interpreter prototype is **Ground Zero 0.0.1**. M6 (target release 0.0.2) is implemented and undergoing acceptance. The [language design specification](doc/LEEL.md) describes the evolving target language; document revisions are independent of language releases.

## Why LEEL?

LEEL began with a question: **can a programming language be equally convenient for a human and an AI coding agent?**

A short program is not necessarily easy to understand. Both humans and agents need to know what a word expects, what it returns, what it changes, and which existing words can be reused. LEEL aims to make that information part of the program itself, rather than something that must be reconstructed from its implementation.

The project takes inspiration from:

- **Forth** — a minimal stack machine, composable words, an interactive dictionary and extensibility.
- **Lua** — convenient, flexible containers for structured data.
- **Lisp** — structured code that can be inspected and manipulated as data.
- **Design by Contract** — explicit, machine-checkable guarantees about behavior.

These ideas are brought together in a single object model, with the goal of retaining the directness and simplicity of Forth.

## Design goals

- **Human–AI parity.** One language, one set of tools and one readable representation for everyone. Reduce the amount of code and context needed to make reliable changes.
- **Small, composable words.** Build larger behavior from meaningful, reusable operations rather than duplicating logic.
- **Code, data and contracts as objects.** A hierarchical `Block` can contain code, indexed elements and named fields. The same model is intended to support functions, data structures, modules and domain-specific languages (DSLs).
- **Progressive verification.** Write plain stack code when experimenting; add contracts when guarantees are useful. The longer-term goal is to describe and check stack effects, types, structural requirements and side effects.
- **An inspectable, programmable environment.** The REPL and dictionary should let developers and agents explore words, types, contracts and their implementations. Extending the language should feel like extending the environment itself.
- **Efficiency and self-hosting.** Aim for a lightweight VM and efficient native code, with semantics independent of physical representation. Over time, implement as much of the language and standard library in LEEL itself as practical.

These are design goals, not claims of measured performance or proven reductions in AI token usage.

## A first look

The following examples use the **implemented 0.0.1 subset**.

### Words and contracts

```forth
square: ( int -- int ) { dup * } ;
5 square print
```

Output: `25`. The contract describes the input and output types of the word. The interpreter checks compatible stack effects.

Named inputs can make transformations easier to follow without sacrificing stack-based composition:

```forth
multiply: ( x:int y:int -- int ) { x y * } ;
6 7 multiply print
```

Output: `42`.

### Blocks: structured data

```forth
position: {
    x: 10 ;
    y: 20 ;
} ;

position.x print
30 -> position.y
position.y print
```

Output: `10`, then `30`. A Block holds named fields and indexed elements in a single container.

### Blocks: code as data

```forth
greeting: { "Hello World!" print } ;
greeting execute
```

The same Block syntax can store an executable sequence. In Ground Zero, an uncontracted Block is stored as data and can be run explicitly with `execute`; a word with a declared contract can be called by name.

Try `.s` to inspect the data stack, `words` to list definitions, and `'square see` to inspect the contract and body of a word in the same REPL session.

## Where the language is heading

The full design explores optional contracts for callable words, generic and structural contracts, prototype-based objects, explicit capture, programmable dictionary queries, and safe code modification with re-verification before execution.

For example, the specification proposes the following generic, self-documenting contract:

```forth
p: ( T --
    "Prints an object."
) {
    print
} ;
```

**This example is planned language syntax, not supported by the current prototype.** The goal is for contracts themselves to become inspectable structured objects, allowing tools and AI agents to discover compatible words and, ultimately, generate tests from their declared properties.

## Current implementation — Ground Zero 0.0.1

The reference interpreter is written in C and currently supports:

- Integer and string values, stack primitives and arithmetic.
- Hierarchical Blocks with named fields, one-based indexed elements and lexical paths.
- Scalar field updates with type preservation, Block references and hierarchical ownership.
- Concrete stack contracts, checked calls, named inputs and statically known `execute` targets.
- Immutable structured code, dictionary and stack inspection, file execution and an interactive REPL.

The current grammar is fixed. User-defined generic contracts, full effect and behavior contracts, DSL syntax extensions, recursion, closure capture, `new`, self-modifying code, native compilation and self-hosting remain future work.

The project is an experimental implementation, not a production-ready language. The [prototype semantics](doc/Ground_Zero_Semantics.md) document the actual subset and its limits separately from the language vision.

## Build and try it

You will need CMake and a C compiler.

### Linux / macOS (Makefiles or Ninja)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/leel examples/hello.leel
./build/leel
```

### Windows (MinGW)

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
.\build\leel.exe examples/hello.leel
.\build\leel.exe
```

For Visual Studio 2022:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022"
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
.\build\Debug\leel.exe
```

Run the interpreter without a file argument to enter the REPL. `exit` ends the session. `--help` and `--version` are also available. Piped stdin uses the same evaluator without prompts; file mode stops at the first error.

### Standard words written in LEEL

[`lib/core.leel`](lib/core.leel) already defines `square`, `inc` and `twice` as ordinary LEEL words. Load the core and run the contracts example together:

```sh
cat lib/core.leel examples/contracts.leel | ./build/leel
```

On Windows with PowerShell (MinGW build):

```powershell
Get-Content lib/core.leel, examples/contracts.leel | .\build\leel.exe
```

The output is `25`, `6` and `10` on separate lines.

Optional sanitizer builds use `-DLEEL_SANITIZERS=ON` on supported GCC/Clang toolchains. See the [acceptance results](doc/Ground_Zero_Acceptance.md) for verified configurations, commands and known runtime limitations.

## Documentation and repository

- [Language design specification](doc/LEEL.md) — the evolving specification and design decisions.
- [Ground Zero semantics](doc/Ground_Zero_Semantics.md) — the implemented prototype's intended behavior.
- [Prototype requirements](doc/LEEL_Prototype_TZ.md) — initial implementation scope.
- [Acceptance tests and build results](doc/Ground_Zero_Acceptance.md) — verification of the prototype.
- [Examples](examples/) — runnable programs.
- [Interpreter source](src/) — C implementation of the VM, Blocks, lexer, evaluator, contracts and primitives.
- [Tests](tests/) — automated checks for the interpreter.

Feedback on language semantics, simplicity, DSL design and verification is welcome.
