---
id: LEEL-3.2
title: Запустить общий evaluator, файл и раннюю REPL
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:38:14Z'
updated_date: '2026-12-23T21:56:15Z'
labels: []
milestone: m-2
dependencies:
  - LEEL-3.1
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-3
ordinal: 13000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Первый сквозной срез проверяет одинаковое исполнение литералов и примитивов в обоих режимах.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A01–A02 проходят через файл и REPL; REPL сохраняет VM и выполняет корректный ввод после ошибки.
- [x] #2 Файл оставляет stdout программным, пишет диагностику в stderr, возвращает ненулевой код при ошибке и прекращает исполнение; EOF и exit штатны в REPL.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Создать общий evaluator литералов и примитивов. Подключить файл и REPL с одинаковой VM и диагностикой. Зарегистрировать A01/A02/A20 и восстановление stdin в CTest.
<!-- SECTION:PLAN:END -->

## Implementation Notes

<!-- SECTION:NOTES:BEGIN -->
Windows ConPTY: баннер LEEL 0.0.1, >, ok; Hello TTY, типовая ошибка 2:7, затем 5 и штатный exit (код 0). MSVC Debug/Release, GCC Debug: CTest 17/17.
<!-- SECTION:NOTES:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Общий evaluator для файла и REPL. CTest GCC Debug 17/17: A01/A02 в обоих режимах, A20, восстановление stdin, остановка файла, неполный EOF и exit.
<!-- SECTION:FINAL_SUMMARY:END -->
