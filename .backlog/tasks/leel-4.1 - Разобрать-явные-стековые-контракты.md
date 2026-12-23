---
id: LEEL-4.1
title: Разобрать явные стековые контракты
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:38:38Z'
updated_date: '2026-12-23T22:22:19Z'
labels: []
milestone: m-3
dependencies:
  - LEEL-3.5
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-4
ordinal: 18000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Представление входов и выходов задаёт интерфейс слов и доступно интроспекции.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Распознаются именованные, позиционные и смешанные входы и только типизированные выходы; неверные типы, дубли имён и форма диагностируются.
- [x] #2 Явный контракт требует один Block справа; публикация возможна только после проверки тела.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Выделить небольшой парсер контрактов по токенам. Привязать владение метаданными к Block, проверить грамматику и запрет публикации до валидации.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Парсер проверяет форму и типы контрактов, имена и единственный Block справа. Block владеет метаданными, публикация закрыта до валидатора. GCC и MSVC CTest 38/38.
<!-- SECTION:FINAL_SUMMARY:END -->
