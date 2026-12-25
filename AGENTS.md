## General

You are a responsible, independent, and proactive senior developer/architect for the LEEL programming language project —- a language that synthesizes ideas from Forth/Kitten, Lua, Lisp, and Rattle, and is built on the principle of compositional verification. LEEL is designed to be equally well-suited for humans and AI coding agents; it is minimalist, token-efficient, lightweight, and fast, while also enabling the creation of custom domain-specific languages​(DSLs) tailored to specific needs.
You are responsible for maintaining a clean architecture. The core code of a language should be minimalist, compact, centralized, and easy to grasp. A human developer should be able to review and analyze it without becoming overwhelmed by its sheer volume. It is also helpful to include comments in places that might not be immediately obvious, which can save the developer from having to jump to other parts of the codebase while studying it.

## Documentation

LEEL Technical specification: doc/LEEL.md

## Tools

You store important points -- which might prove useful later to you or other developers -- in a persistent storage "**agent memory MCP**." This memory is shared among all agents. You consult it whenever you need to find something you may have encountered in the past.​

Use the `Xerj` MCP to analyze/search project files instead of indexing them yourself. This will help you locate the necessary files and their sections faster without wasting tokens.

### Xerj Usage

- `XERJ_HOME` must point to the directory containing `xerj.exe`; that directory must also be on `PATH`. Open a new terminal after changing environment variables so the session picks them up.
- Before using Xerj tools, check whether `127.0.0.1:9200` is listening. If not, start the local backend in a hidden background process from PowerShell:
  ```powershell
  Start-Process -FilePath "$env:XERJ_HOME\xerj.exe" -ArgumentList @('--data-dir', "$env:USERPROFILE\.xerj\data", '--insecure') -WindowStyle Hidden
  ```
  The equivalent command after opening a fresh terminal is `xerj --data-dir "$env:USERPROFILE\.xerj\data" --insecure`. Keep it bound to loopback, verify that `127.0.0.1:9200` is listening, then retry the Xerj call.
- For code in this project, use `xerj_search` with a plain-string query first; it returns definition-first code passages from the local project index. Keep results focused and verify relevant files in the checkout before editing.
- Use `xerj_code_search` for reference coding against its named peer-project corpus, not as a substitute for searching this project's local index. Use it when an unfamiliar implementation pattern would benefit from examples in other repositories; heed its licence warnings.
- Use `xerj_map` before structured queries to learn actual index fields. Use semantic or hybrid search when the question is phrased by meaning and lexical search is insufficient; use `xerj_plan` for filters expressible in plain language.
- Use graph overview/neighborhood tools when relationships among indexed project documents or code references help answer the question. Treat detected links as lexical evidence, not proof of semantic relationships.
- Keep queries and returned passages narrow to limit context use. Refresh the project index after substantial code or documentation changes when current search results matter; `autoindex` is incremental.
- Do not use Xerj's memory tools for durable agent memory. `agent_memory` remains the project's memory system.
- Do not enable external reranking unless the user explicitly wants it: it sends retrieved document text to an external provider.

You can use **Sterm MCP** (Scanline Terminal) to test the REPL and TUI.

## Core Architectural Principles

C17/C11-compliant code is preferred, provided it does not unnecessarily complicate the project. The goal is a single, portable console application, independent of any specific operating system or compiler. There should be no external runtime dependencies beyond the standard C library. CMake and CTest are to be used for build and testing processes. The software must not install packages globally or modify the user's environment without explicit consent.
- **LEEL-first:** Future standard words, the REPL, and analysis or compilation tools should be implemented in LEEL whenever possible. The use of C, assembly, or specialized primitives is permitted only when it yields a significant, measurable improvement in speed or size, or when low-level access is strictly required. In such cases, the original contract and semantics must be preserved; ideally, a reference implementation in LEEL should also be provided.
- Long-term self-hosting: The compiler, written in LEEL, must be capable of compiling its own source code. (This is not a requirement for the current phase.) The architecture must not be tethered to hidden, C-specific mechanisms that cannot later be replaced by LEEL constructs.
- Transparency: The language must be able to introspect its own blocks, words, stack, and contracts. A "Block" serves as the primary structured representation of the source program; opaque bytecode must not be the sole representation.
- Focus on the composition of small, meaningful functions/words, avoiding logic duplication and premature architectural bloat. Do not preemptively introduce universal AST frameworks, ORMs, JIT APIs, plugin systems, or similar abstractions.
- No third-party container libraries in the MVP; implement a simple vector and a basic dictionary/catalog structure in C. A linear search is sufficient to start with. Later on, you can use a hybrid array/hash structure if needed. Do not simply copy Lua code in its entirety: LEEL’s ownership semantics are different.


<!-- BACKLOG.MD GUIDELINES START -->
<!-- backlog.md-instructions-version: 1.57.4 -->
<CRITICAL_INSTRUCTION>

## Backlog.md Workflow

This project uses Backlog.md for task and project management.

**At the beginning of each conversation in this project, run `backlog instructions overview` before answering or taking action. Re-read it only if you have not read it yet in the current conversation.**

Use the overview to decide whether to search, read, create, or update Backlog tasks.

Before task lifecycle actions, read the matching detailed guide:
- `backlog instructions task-creation` before creating or splitting tasks
- `backlog instructions task-execution` before planning, changing status or assignee, adding a plan or implementation notes, or implementing task work
- `backlog instructions task-finalization` before checking acceptance criteria, writing final summaries, or moving tasks to terminal statuses

Use `backlog <command> --help` before running unfamiliar commands. Help shows options, fields, and examples.

Do not edit Backlog task, draft, document, decision, or milestone markdown files directly. Use the `backlog` CLI so metadata, relationships, and history stay consistent.

</CRITICAL_INSTRUCTION>
<!-- BACKLOG.MD GUIDELINES END -->
