---
id: LEEL-5.3
title: Написать core.leel и исполняемые примеры
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:39:17Z'
updated_date: '2026-12-24T00:43:42Z'
labels: []
milestone: m-4
dependencies:
  - LEEL-5.1
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-5
ordinal: 26000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Библиотека проверяет, что новые слова определяются на LEEL без изменений C.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A27 выполняет square, inc, twice и примеры hello, blocks, contracts, execute общим evaluator; see показывает структурированное тело square.
- [x] #2 README показывает использование без скрытой загрузки по cwd или неподдерживаемого include.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Проверить lib/core.leel и примеры через общий evaluator. Добавить тесты прямого запуска и явной загрузки core, описать команды в README.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
lib/core.leel, четыре примера и README. Проверены реальные исходники core+contracts и see через общий evaluator; GCC CTest 73/73.
<!-- SECTION:FINAL_SUMMARY:END -->
