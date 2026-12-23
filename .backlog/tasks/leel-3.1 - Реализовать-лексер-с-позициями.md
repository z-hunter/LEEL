---
id: LEEL-3.1
title: Реализовать лексер с позициями
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:38:10Z'
updated_date: '2026-12-23T21:39:14Z'
labels: []
milestone: m-2
dependencies:
  - LEEL-2.5
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-3
ordinal: 12000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Один источник токенов обслуживает файл и REPL.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Покрыты LF/CRLF, ASCII-имена, UTF-8/байтовые строки и разрешённые escapes, комментарии вне строк и пунктуация без пробелов.
- [x] #2 Различаются -1, -, ->, -- и .s/точка пути; переполнение int64 и ошибочные escapes диагностируются; неполный ввод отличим от ошибки.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Реализовать лексер с позициями, токенами MVP и статусом неполного ввода. Проверить границы литералов и конфликтующие токены через CTest.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Потоковый лексер хранит позиции и spans, проверяет int64/escape, различает ошибку и незавершённый литерал. GCC Debug CTest 6/6.
<!-- SECTION:FINAL_SUMMARY:END -->
