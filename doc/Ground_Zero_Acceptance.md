# Ground Zero 0.0.1 acceptance map

This page maps the A01–A27 scenarios in `LEEL_Prototype_TZ.md` to CTest and the corresponding source fixtures.

## Scenario coverage

| ID | Current CTest coverage | Main source evidence |
| --- | --- | --- |
| A01 | `a01_file`, `a01_stdin` | `tests/cases/a01.leel`, `a01.out` |
| A02 | `a02_file`, `a02_stdin` | `tests/cases/a02.leel`, `a02.out` |
| A03 | `a03_static_call` | `tests/cases/a03.leel`, `a03.out` |
| A04 | `a04_paths` | `tests/cases/a04.leel`, `a04.out` |
| A05 | `a05_numeric_paths` | `tests/cases/a05.leel`, `a05.out` |
| A06 | `a06_nested_path` | `tests/cases/a06.leel`, `a06.out` |
| A07 | `a07_anonymous_execute` | `tests/cases/a07.leel`, `a07.out` |
| A08 | `a08_inferred_execute` | `tests/cases/a08.leel`, `a08.out` |
| A09 | `a09_named_inputs` | `tests/cases/a09.leel`, `a09.out` |
| A10 | `a10_mixed_inputs` | `tests/cases/a10.leel`, `a10.out` |
| A11 | `a11_call_type_error`, `repl_interactive` | `tests/cases/a11.leel`, `tests/test_repl.c` |
| A12 | `a12_contract_output_mismatch` | `tests/cases/a12_contract.leel`, `tests/test_contract.c` |
| A13 | `a13_contract_underflow` | `tests/cases/a13_contract.leel`, `tests/test_contract.c` |
| A14 | `a14_zero_index`, `a14_out_of_range`, `a14_missing_name` | `tests/cases/a14_zero.leel`, `a14_range.leel`, `a14_missing.leel` |
| A15 | `a15_failed_write_recovery` | `tests/cases/a15_write.in`, `a15_write.out` |
| A16 | `a16_code_write_rejected`, `a16_contract_code_write` | `tests/cases/a16_write.in`, `a16_contract_write.leel` |
| A17 | `a17_code_read` | `tests/cases/a17_code.leel`, `a17_code.out`, `tests/test_eval.c` |
| A18 | `a18_nested_execute` | `tests/cases/a18.leel`, `a18.out` |
| A19 | `a19_block_reference_execute`, `block_storage` | `tests/cases/a19.leel`, `tests/test_block.c` |
| A20 | `a20_overflow`, `a20_divide_by_zero`, `primitives` | `tests/cases/a20_overflow.leel`, `a20_divide_by_zero.leel`, `tests/test_primitives.c` |
| A21 | `repl_interactive`, `multiline_repl`, `repl_recovery`, `exit_stdin` | `tests/test_repl.c`, `tests/cases/multiline_repl.in`, `repl_recovery.in`, `exit.in` |
| A22 | `block_storage`, `vm_stack` | `tests/test_block.c::test_owner_invalidation_and_same_owner_aliases`, `tests/test_vm.c::test_block_and_code_values` |
| A23 | `block_storage`, `evaluator_stress`, `runtime_calls` | `tests/test_block.c`, `tests/test_stress.c`, `tests/test_execute.c` |
| A24 | `a24_internal_data_write` | `tests/cases/a24.leel`, `a24.out` |
| A25 | `a25_contracted_block_execute`, `runtime_calls` | `tests/cases/a25.leel`, `a25.out`, `tests/test_execute.c` |
| A26 | `a26_introspection`, `introspection_display`, `duplicate_declaration_recovery`, `incomplete_stdin`, `malformed_closing_brace`, `incomplete_block_eof` | `tests/cases/a26_introspection.leel`, duplicate/EOF/brace fixtures, `tests/test_display.c` |
| A27 | `a27_example_hello`, `a27_example_blocks`, `a27_example_execute`, `a27_core_contracts`, `a27_core_see` | `examples/*.leel`, `lib/core.leel`, `tests/cases/example_*.out`, `core_see.leel`, `core_see.out` |

Additional cross-cutting regressions are registered as `forward_reference`, `self_reference_outer_fallback`, `nested_pure_rhs`, `failed_publication_recovery`, `call_failure_external_write`, `contract_capture_rejected`, `scope_fixed_binding`, `file_stops_on_error`, and the `execute_*` cases. They cover Ground Zero binding, initializer isolation, publication, call rollback, and file/REPL error boundaries.

`evaluator_stress` checks a 256 KiB string, parser and call depth limits, and 1,000 rejected constructions. It verifies cleanup and stack preservation through the evaluator.

## Verified builds

- GCC 5.3.0 Debug. `cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug`, `cmake --build build`, `ctest --test-dir build --output-on-failure`. **74/74 passed.**
- GCC 5.3.0 Release. `cmake -S . -B build/release -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release`, `cmake --build build/release`, `ctest --test-dir build/release --output-on-failure`. **74/74 passed.**
- MSVC 14.43 AddressSanitizer Release. In the x64 developer prompt, `cmake -S . -B build/m5-asan-msvc-release -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl "-DCMAKE_C_FLAGS_RELEASE=/O2 /MD /fsanitize=address /Zi" "-DCMAKE_EXE_LINKER_FLAGS=/INCREMENTAL:NO"`, `cmake --build build/m5-asan-msvc-release`, `ctest --test-dir build/m5-asan-msvc-release --output-on-failure`. **74/74 passed.**
- A separate copy of the build inputs configured in `build/fresh-check`, built in GCC Release, and passed **74/74**. The Windows delivery binaries are `build/leel.exe` and `build/release/leel.exe`.
- GCC sanitizer linking failed in the local toolchain. The combined probe could not find `-lasan`, and a separate UBSan probe could not find `-lubsan`. UBSan was unavailable with the installed compilers.
- Windows ConPTY verified A21 with a multiline `square` definition, `.s`, a contextual type error, recovery with the preserved value, `words`, `'square see`, and `exit` with status 0.
- The prototype uses C11, which the TZ permits. Windows CLI text streams may translate LF to CRLF. The CLI test harness normalizes line endings, and the binary-stream test checks exact LF output. The tested host was Windows.
