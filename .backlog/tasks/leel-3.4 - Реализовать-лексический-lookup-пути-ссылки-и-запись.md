---
id: LEEL-3.4
title: Реализовать лексический lookup, пути, ссылки и запись
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:38:23Z'
updated_date: '2026-12-23T22:18:25Z'
labels: []
milestone: m-2
dependencies:
  - LEEL-3.3
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
modified_files:
  - src/eval.c
  - src/value.h
  - src/value.c
  - src/block.h
  - src/block.c
  - CMakeLists.txt
  - README.md
  - tests/test_eval.c
  - tests/cases/a04.leel
  - tests/cases/a04.out
  - tests/cases/a05.leel
  - tests/cases/a05.out
  - tests/cases/a06.leel
  - tests/cases/a06.out
  - tests/cases/a14_zero.leel
  - tests/cases/a14_range.leel
  - tests/cases/a14_missing.leel
  - tests/cases/a15_write.in
  - tests/cases/a15_write.out
  - tests/cases/a16_write.in
  - tests/cases/a16_write.out
  - tests/cases/a17_code.leel
  - tests/cases/a17_code.out
  - tests/cases/data_numeric_write.leel
  - tests/cases/data_numeric_write.out
  - tests/cases/nested_rhs_snapshot.leel
  - tests/cases/nested_rhs_snapshot.out
  - tests/cases/apostrophe_scalar.leel
  - tests/cases/root_reserved_execute.leel
parent_task_id: LEEL-3
ordinal: 15000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Чтение и запись должны сохранять структурную идентичность и типы, от которых зависит верификация.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A04–A06, A14–A15 and A17 pass, along with an M2 equivalent for A16 that rejects writing to a numeric Code body; the first path name resolves lexically and later components resolve directly in Blocks; index 0 and out-of-range indexes fail.
- [x] #2 Paths read Code and Block values without executing them; apostrophe returns Block, primitive Code or stored Code references and rejects scalar values.
- [x] #3 Writes update only an existing INT/STRING slot with the same type, including numeric slots in data-only Blocks; failed writes preserve both stack input and slot value.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
1. Add one shared path parser/validator and component walker in eval.c: first name uses lexical lookup; remaining named/numeric components resolve directly in the current Block; reject zero and decimal overflow.
2. Lower known paths to compact READ/REF/WRITE instructions carrying the final stable owner ID and SlotRef, retaining only required names/values and no permanent Code arena.
3. Enforce reference target types and writes atomically: existing INT/STRING slot, exact type, correct owner, and data-only numeric mutability; preserve stack and slot on failure. Keep Code and executable numeric bodies immutable.
4. Add A04–A06, A14–A17 except contract-specific A16; cover an equivalent code-body write rejection, nested RHS snapshot, scalar apostrophe rejection, and failed-write atomicity.
5. Validate in unique GCC build-path-* directories first, then available MSVC configurations.
<!-- SECTION:PLAN:END -->

## Implementation Notes

<!-- SECTION:NOTES:BEGIN -->
Validation: GCC 5.3 strict C11 and MSVC Debug/Release each passed 37/37 CTests. Path cases: a04_paths, a05_numeric_paths, a06_nested_path, A14 zero/range/missing, A15 failed-write recovery, M2 A16 code-body rejection, A17 Code read, data_numeric_write, nested_rhs_snapshot, apostrophe_scalar, evaluator_paths, root_reserved_execute.

A16's exact contract syntax remains deferred to M3 as directed; the M2 equivalent confirms numeric Code bodies reject writes and preserve stack/Code slot on failure.
<!-- SECTION:NOTES:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Added shared path parsing and resolution for reads, apostrophe references and writes. Paths bind to stable owner IDs and slots; Block body operations use READ_SLOT, REF_SLOT, WRITE_SLOT, and REF_PRIMITIVE Code. Same-type scalar writes are atomic, and numeric Code bodies are sealed. GCC 5.3 strict C11 and MSVC Debug/Release each passed 37/37 CTests. Exact contract-based A16 remains deferred to M3; the equivalent M2 Code-body rejection is covered.
<!-- SECTION:FINAL_SUMMARY:END -->
