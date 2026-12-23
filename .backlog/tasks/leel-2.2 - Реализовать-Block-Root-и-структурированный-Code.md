---
id: LEEL-2.2
title: Реализовать Block, Root и структурированный Code
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:37:44Z'
updated_date: '2026-12-23T19:10:06Z'
labels: []
milestone: m-1
dependencies:
  - LEEL-2.1
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-2
ordinal: 7000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Представление программы должно оставаться доступным для чтения и будущей интроспекции.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Каталог сохраняет порядок вставки, числовая часть индексируется с 1 независимо от каталога; Root — неявный Block.
- [x] #2 Чтение литерала, Block и Code возвращает значение без запуска; дубликат имени отклоняется.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Добавить структурированный контейнер Block с числовым вектором и каталогом в порядке вставки, непрозрачный Root и тесты чтения. Хранить индексы слотов стабильно при росте массивов.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Block хранит отдельные числовой вектор и упорядоченный каталог. Проверены 1-based индексы, стабильность слотов, дубликаты и чтение Code как значения. Debug/Release CTest 4/4. Разрешение целей Code будет подключено в evaluator.
<!-- SECTION:FINAL_SUMMARY:END -->
