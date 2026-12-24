---
id: LEEL-7
title: Ground Zero — LEEL 0.0.1
status: Done
assignee: []
created_date: '2026-12-23T18:43:16Z'
updated_date: '2026-12-24T00:55:08Z'
labels: []
milestone: m-6
dependencies:
  - LEEL-6.3
documentation:
  - doc/LEEL_Prototype_TZ.md
  - doc/Backlog.md
  - doc/LEEL.md
  - doc/Ground_Zero_Semantics.md
  - doc/Ground_Zero_Acceptance.md
  - README.md
ordinal: 32000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Корневая задача поставки. Этапы M0–M5 отслеживаются в LEEL-1, LEEL-2, LEEL-3, LEEL-4, LEEL-5 и LEEL-6. ТЗ определяет обязательный поднабор и A01–A27; черновик плана даёт исходный контекст.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Приёмка M0–M5 завершена, A01–A27 подтверждены тестами, переданы локальный бинарник 0.0.1 и команды запуска.
<!-- AC:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Ground Zero 0.0.1 завершён. M0–M5 приняты, A01–A27 подтверждены CTest. Для запуска REPL: build/leel.exe. GCC Debug и Release, MSVC ASan Release и чистая копия исходников: по 74/74 теста.
<!-- SECTION:FINAL_SUMMARY:END -->
