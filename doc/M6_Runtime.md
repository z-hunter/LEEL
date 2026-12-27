# M6 runtime

This document describes behavior present in the C interpreter as of M6. The release version is **0.0.2**. The language vision is in [LEEL.md](LEEL.md). Historical 0.0.1 behavior is documented in [Ground_Zero_Semantics.md](Ground_Zero_Semantics.md).

## Runtime model

LEEL is concatenative: words run left to right and exchange values through a data stack. A `Block` is both a hierarchical container and a possible unit of code. Named and numeric slots can hold values; executable slots contain immutable `Code` objects. A named Block is called by name whether or not it has a contract. A Block supplied through a named contract input is read as a reference; `'name` also pushes a reference, and `execute` calls a reference from the stack.

Calling a name or qualified Block-valued path executes its Block. An apostrophe or a named contract input obtains the reference without calling it. Re-defining a user name appends a new Root slot and makes it visible; the previous slot remains allocated and hidden. Code and references already resolved to the previous slot keep their old target. Root itself is reserved and cannot be called or replaced, though new definitions can be published into it.

Concrete contracts are checked when a definition is built and again at runtime. The current abstract stack analysis checks input and output types, stack counts, and known operations in the body; it can follow statically known calls and `execute` targets. Runtime call frames check actual input types and output count/types, and restore the original inputs when a contracted call fails. Named inputs are read-only local values. Contracts do not describe effects, field requirements, override compatibility, or arbitrary behavior. An uncontracted Block uses the live caller stack, so its stack effect is not checked.

## Reading a Block argument

The current interpreter supports direct reads through a named Block input. The field name or one-based index is resolved against the actual argument at each call.

```forth
p: ( b:Block -- ) { b.x print } ;
{ x: 10 ; } p
{ y: 20 ; x: "hello" ; } p
first: ( b:Block -- ) { b[1] print } ;
{ 42 } first
```

These calls print `10`, `hello` and `42`. A missing field or index fails the call and restores its inputs. Reading a Block-valued field pushes a reference without executing the field. The contract only guarantees a Block, so consumers such as `print` can accept the result, while `b.x 1 +` requires proof that the field is an integer. This extension covers single-step reads. Writes and chained paths through an argument remain outside this subset.

## Blocks, construction, and methods

The C primitives `new-block`, `move-block` and `initialize-block` back small words in [`lib/core.leel`](../lib/core.leel): `new`, `block.new`, `block.move`, `initialize` and `block.initialize`.

- `new-block` deep-copies a Block into the active construction owner and returns the new reference. It copies data and code without executing the copied body. The copied Block has a new identity.
- A constructor runs with its template as `self`. `self new initialize` creates an instance and applies the constructor's fields. Initialization matches named fields and validates all replacements before writing them.
- `initialize` accepts `params instance`; `block.initialize` accepts `instance params`. Both call the same primitive.
- `move-block` transfers a named child to another owner. A name collision fails without changing either owner. Existing resolved Code retains its prior target. The Root itself cannot move.
- A receiver's own method takes priority over a standard Block method with the same name. The explicit `block.method` path selects the standard method. In both forms, `self` is bound to the receiver for the call and restored when nested execution returns or fails.

`self` pushes the current receiver. The implemented field syntax supports one direct, named field declared on the method template, such as `self.x`; writing requires that existing field to contain an `int` or `String` and preserves its type. Nested paths such as `self.child.x`, numeric fields, and dynamically selected field names are not supported. A copied method remaps its direct receiver field slot to the copied instance.

## Source loading

The loader uses the existing lexer, parser, and evaluator. The standard library defines `import` as a composition of two primitives.

```forth
import: ( String -- Block ) { file-read build-block } ;
```

| LEEL word | Stack effect | Behavior |
|---|---|---|
| `file-read` | `String -- String` | Reads a file's bytes into a String. It does not parse or execute the contents. |
| `compile` | `String --` | Parses and publishes top-level declarations into Root. Ordinary numeric code in a declaration body is built, not run. |
| `build-block` | `String -- Block` | Builds a private Block from source text, deferring its body. |
| `import` | `String -- Block` | Reads and parses a file into a private Block and returns its reference. Its declarations do not become Root names. Its ordinary body is not run by import. |

`compile` accepts declarations, not a free-standing expression. Publication of definitions is atomic: a source error leaves the Root definitions as they were before that compile. Effects caused while evaluating declaration right-hand sides, including output and writes to existing objects, are not transactional and remain if a later declaration fails.

Paths are interpreted relative to the process working directory. On Windows, path strings are decoded as UTF-8; on POSIX, the path bytes are passed to the host file API. File contents are read as a byte stream; the loader does not validate UTF-8 or any other character encoding. NUL bytes are rejected. Each `file-read` is limited to 16 MiB, including file reads performed by nested imports; nested source loading is also limited to 64 active loader calls. The byte limit applies per file, not to the total of all nested files. `compile` consumes source already held in a LEEL String and does not apply the file-read size limit separately.

The CLI compiles the embedded `lib/core.leel` once before reading user input. A startup error stops execution. The C VM API starts with an empty dictionary.

The interpreter also accepts one script path on the command line. In file mode it evaluates the script and stops at the first error. With no path it reads standard input; an interactive terminal gets the REPL prompt, while piped input runs without prompts. `exit` ends a REPL session. `--help` and `--version` print usage and version information.

## C API and kernel map

The public evaluator entry points are declared in [`src/eval.h`](../src/eval.h): `leel_eval_unit` evaluates one input unit, `leel_compile_source` compiles declarations into Root, `leel_import_source` builds a private imported Block, and `leel_run_stream` drives file or REPL input. `leel_file_read` in [`src/file.h`](../src/file.h) reads a bounded source file into a String value.

| Area | Files | Responsibility |
|---|---|---|
| Values and VM | `value.c`, `vm.c`, `vm.h` | Value ownership, stack, Root and diagnostics |
| Blocks | `block.c`, `block.h` | Slots, lexical resolution, ownership, move and deep copy |
| Parsing and publication | `lexer.c`, `eval.c`, `eval.h` | Tokenization, declaration construction, compile/import transactions and REPL units |
| Execution | `execute.c`, `execute.h` | Compact Code dispatch, contract frames, `execute`, method receiver and `self` handling |
| Primitive boundary | `primitives.c`, `primitives.h` | Built-in stack words and the C operations exposed to LEEL |
| Files | `file.c`, `file.h` | Bounded byte reads, path validation and NUL rejection |
| Inspection | `display.c`, `display.h` | Stack, dictionary and Block/Code display |
| Standard words | `lib/core.leel` | LEEL wrappers and reusable words such as `new`, `block.new` and `block.move` |

`file-read`, `compile`, and `build-block` remain C primitives because the current fixed grammar has no LEEL words for host filesystem access or for invoking the parser and publishing its result. The parser and evaluator are not yet self-hosted. The same boundary applies to low-level ownership operations (`new-block`, `move-block`, `initialize-block`); LEEL wrappers provide the surface words where possible.

## Interactive workflow

`words` lists built-in primitives and visible definitions together under a single `Root:` heading. The CLI loads the standard library before the first command.

The B16 workflow starts with the embedded standard library, defines and calls an uncontracted word, constructs an instance with a method, then obtains and inspects references with `'`, `see`, `.s`, and `words`. The canonical session input is [`repl_b16.in`](../tests/cases/repl_b16.in), with its expected transcript in [`repl_b16.out`](../tests/cases/repl_b16.out). The following lines show its core interactions; `exit` ends the session:

```forth
fast: { 1 + } ;
5 fast print
Tposition: ( Block -- Block ) { x: 0 ; step: ( -- ) { self.x 1 + -> self.x } ; self new initialize } ;
p: { x: 10 ; } Tposition ;
p.step
p.x print
'p see
'fast see
'p .s
words
1 0 /
2 3 + print
```

This illustrates that an uncontracted named Block executes directly, while quoting a name leaves its Block reference on the stack for inspection. The division error is followed by a successful expression to show REPL recovery. The CLI loads the LEEL wrappers before the first command.

## Known limits

- The grammar and primitive table are fixed; user-defined syntax and DSL extensions are not available.
- Contracts are concrete and cover stack input/output types and counts only. There are no effect, structural, generic, or behavioral contracts.
- Recursion, closures and explicit capture, arbitrary code mutation, general deletion, sparse arrays and native compilation are outside M6.
- Compilation does not roll back side effects from right-hand-side evaluation, and file import is not a sandbox.
- Reference ownership is deliberately constrained. Cross-owner references do not keep a moved or destroyed target alive; the runtime does not provide general cycle collection.
- Root contents can be changed, but Root cannot be called as a Block.

