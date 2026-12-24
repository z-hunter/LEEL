---
id: LEEL-6.2
title: Подготовить локальную поставку LEEL 0.0.1
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:39:36Z'
updated_date: '2026-12-24T00:55:06Z'
labels: []
milestone: m-5
dependencies:
  - LEEL-6.1
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
  - doc/Ground_Zero_Acceptance.md
  - README.md
parent_task_id: LEEL-6
ordinal: 30000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Результат Ground Zero должен собираться и запускаться из чистого checkout.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 README содержит сборку, CLI/REPL, примеры, архитектуру, ограничения и отклонения; запуск не зависит от сети или внешнего сервиса.
- [x] #2 Backlog.md содержит свидетельства приёмки, команды и выявленные блокеры; пользователю передан путь к проверенному бинарнику.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Проверить сборку из нового каталога, CLI, примеры и README. Сверить ограничения и матрицу A01–A27, зафиксировать путь бинарника и проверки.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Поставка 0.0.1: build/leel.exe и build/release/leel.exe. README с запуском и ограничениями; отдельная копия исходников GCC Release CTest 74/74. Проверены --version, stdin core+contracts и файл examples/execute.leel.
<!-- SECTION:FINAL_SUMMARY:END -->
