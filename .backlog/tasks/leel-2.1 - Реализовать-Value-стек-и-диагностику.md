---
id: LEEL-2.1
title: Реализовать Value, стек и диагностику
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:37:40Z'
updated_date: '2026-12-23T19:05:19Z'
labels: []
milestone: m-1
dependencies:
  - LEEL-1.3
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-2
ordinal: 6000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
VM должна безопасно хранить int64, неизменяемые строки и ссылки Block/Code с границей кадра.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 C-тесты подтверждают порядок, пустой стек, защиту нижней границы, корректное время жизни строк и неизменность стека при отказе.
- [x] #2 Диагностика хранит категорию и позицию при наличии; OOM не приводит к UB.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Добавить tagged Value и управление строками. Реализовать стек с защитой кадра и фиксированной диагностикой. Добавить CTest для операций, границы кадра и владения строками. Проверить Debug и Release.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Value и VM-стек реализованы; vm_stack проверяет порядок, underflow, границу кадра, сохранение стека и строки с embedded NUL. CTest Debug/Release 3/3.
<!-- SECTION:FINAL_SUMMARY:END -->
