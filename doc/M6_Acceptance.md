# M6 — карта приёмки

Релиз LEEL 0.0.2. Реализованный поднабор описан в [M6 Runtime](M6_Runtime.md). Сборка CLI включает стандартную библиотеку, а `--version` возвращает `0.0.2`.

Эта карта связывает добавленные критерии B01–B16 с исполняемыми CTest и unit-тестами. Регрессии A01–A27 остаются в [исходной acceptance-матрице](Ground_Zero_Acceptance.md#scenario-coverage); согласованные изменения смысла M6 перечислены в [матрице семантики M6](M6_Semantics.md#a01a27). Статус A01–A27 следует читать в этих матрицах, а не выводить из одного общего числа CTest.

## B01–B16: свидетельства

| Критерий | Тестовое свидетельство |
|---|---|
| B01 | `evaluator_paths`: `test_eval.c` — вызов uncontracted Block по имени и квалифицированному пути, ссылка на Block как аргумент; `a08_inferred_execute` покрывает изменённый A08. |
| B02 | `evaluator_paths`: вывод эффекта uncontracted-вызова и его применение внутри контрактного слова; `contracts` сохраняет отказ на несовместимом эффекте. |
| B03 | `evaluator_paths`: сохранение стека при ошибке RHS, отказ ошибочного переопределения и сохранение старого слова; CTest `failed_redefinition_recovery`, `failed_publication_recovery`. |
| B04 | `block_storage`: перенос имени с сохранением идентичности, слабые межвладельческие ссылки и привязка объекта к новому владельцу; `move_named_via_core`. |
| B05 | `block_storage`: коллизии, перенос в потомка, отказ выделения ёмкости и атомарность операции; `evaluator_stress` проверяет повторные неуспешные построения. |
| B06 | `block_storage`: независимая глубокая копия поддерева; `block_new_via_core` проверяет копирование через стандартное слово без исполнения тела. |
| B07 | `block_storage`: сохранение алиасов внутри копии, переназначение внутренних ссылок и сохранение внешних ссылок. `block_new_via_core` проверяет запись в поле копии через скопированный метод. |
| B08 | `block_storage`: независимость времени жизни копии и отказов; `evaluator_paths` проверяет освобождение временной копии при неудачном RHS; `evaluator_stress` повторяет неуспешные построения. |
| B09 | `method_constructor`: конструктор и независимость экземпляров; `primitives`: `test_initialize_validates_all_fields_before_writing` и `test_initialize_rejects_executable_fields`. |
| B10 | `method_override`: приоритет собственного метода, явный `block.move` и fallback стандартного метода; `move_named_via_core` проверяет перемещение через библиотечное слово. |
| B11 | `method_nested_self`: вложенный вызов и восстановление `self`. `evaluator_paths` проверяет восстановление `self` при ошибке вложенного метода и сохранение аргумента при неудачном неявном вызове `move`. |
| B12 | CTest `file_compile`; `evaluator_paths`: `test_file_read_returns_source_without_execution` и compile/import API tests в `test_eval.c`. |
| B13 | CTest `file_import`; `evaluator_paths`: import строит отдельный Block и не публикует его имена в Root. |
| B14 | `evaluator_paths`: `test_compile_and_import_source_boundaries` проверяет compile-режим и сохранение поведения прямого REPL-ввода. |
| B15 | `evaluator_paths`: ошибки compile/import и атомарность публикации; CTest `malformed_closing_brace`, `failed_publication_recovery`, `file_stops_on_error`. |
| B16 | CTest `repl_b16` сравнивает CLI/REPL transcript с golden-файлом: автоматическая загрузка core, слово без контракта, экземпляр и метод, `see`/`words`/`.s`, восстановление после ошибки. `introspection_display` проверяет детерминированный вывод и неизменность данных. |

## A01–A27: сохранённые регрессии

- [A01–A27: исходная карта Ground Zero](Ground_Zero_Acceptance.md#scenario-coverage) перечисляет каждый сценарий и его CTest/fixture.
- [A01–A27: решения и изменения M6](M6_Semantics.md#a01a27) фиксируют сохранённую либо изменённую семантику каждого сценария.
- В A08 вызов `numbers` теперь выполняет тело. В A26 повторное объявление заменяет пользовательское слово. Проверку сохранения старого определения после ошибки выполняет `failed_redefinition_recovery` вместо исторического `duplicate_declaration_recovery`. Отказ при попытке заменить встроенный примитив проверяет `evaluator_paths`.

## Размер C-ядра

Физические строки в `src/*.c` на `25a3573` и в текущем дереве. Новые файлы в baseline имеют 0 строк. Количество отражает объём реализации, а не оценку сложности.

| Файл | `25a3573` | Сейчас | Δ |
|---|---:|---:|---:|
| `src/block.c` | 456 | 766 | +310 |
| `src/contract.c` | 546 | 609 | +63 |
| `src/display.c` | 286 | 347 | +61 |
| `src/eval.c` | 1,670 | 1,896 | +226 |
| `src/execute.c` | 356 | 584 | +228 |
| `src/file.c` | 0 | 134 | +134 |
| `src/lexer.c` | 335 | 335 | 0 |
| `src/main.c` | 83 | 100 | +17 |
| `src/primitives.c` | 257 | 501 | +244 |
| `src/value.c` | 219 | 227 | +8 |
| `src/vm.c` | 251 | 253 | +2 |
| **Всего** | **4,459** | **5,752** | **+1,293** |

### Архитектурное обоснование

Рост сосредоточен в модели Block и владения (`block.c`), построении/публикации (`eval.c`), исполнении контрактов и методов (`execute.c`) и границе C-примитивов (`primitives.c`). `lexer.c` остался прежним: compile и import используют существующий lexer/parser/evaluator, а не второй парсер. Ограниченный файловый ввод вынесен в `file.c`; `import`, слова инициализации и операций с Block определены в `lib/core.leel`, где они опираются на небольшие C-примитивы. Такой срез удерживает синтаксис и центральный цикл исполнения едиными, хотя рост evaluator/runtime стоит отслеживать отдельно при следующем этапе.

При сборке CMake преобразует байты `lib/core.leel` в массив C в каталоге сборки. CLI компилирует его при старте. Изменение библиотеки запускает повторную генерацию. Отдельно проверены обновление встроенного слова и остановка при ошибке в библиотеке на изолированной копии исходников.

## Проверенные сборки

Проверки на Windows с Visual Studio 2022 и MSVC 19.43.

- Debug: `cmake -S . -B build-m6-clean-debug`, `cmake --build build-m6-clean-debug --config Debug`, `ctest --test-dir build-m6-clean-debug -C Debug --output-on-failure` — **82/82**.
- Release: `cmake -S . -B build-m6-final-release`, `cmake --build build-m6-final-release --config Release`, `ctest --test-dir build-m6-final-release -C Release --output-on-failure` — **82/82**.
- MSVC AddressSanitizer Release: `cmake -S . -B build-m6-asan-vs "-DCMAKE_C_FLAGS_RELEASE=/O2 /MD /fsanitize=address /Zi"`, `cmake --build build-m6-asan-vs --config Release`, `ctest --test-dir build-m6-asan-vs -C Release --output-on-failure` — **82/82**, отчётов ASan нет. Линкер сообщил, что `/DEBUG` улучшит диагностику.
- Интерактивный PTY: `2 3 + print` вывело `5`; `1 0 /` сообщило об ошибке в `2:5`; после неё `4 5 + print` вывело `9`; `exit` завершился с кодом 0.

Clang и clang-cl не установлены. Проверка sanitizer на старом GCC toolchain не прошла конфигурационный probe; она не считается подтверждением поддержки GCC sanitizers. Сквозной B16 fixture `repl_b16` прошёл в CTest.
