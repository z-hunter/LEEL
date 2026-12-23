---
id: LEEL-2.4
title: Зарегистрировать базовые примитивы
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:37:55Z'
updated_date: '2026-12-23T19:35:38Z'
labels: []
milestone: m-1
dependencies:
  - LEEL-2.3
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-2
ordinal: 9000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Описания операций должны служить общей точкой для исполнения и последующей статической проверки.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Единый каталог содержит эффекты dup/drop/swap, + − * / и print; стековые операции сохраняют идентичность Block.
- [x] #2 Границы int64, ноль, INT64_MIN / -1 и округление к нулю проверены; при ошибке операнды сохранены (A02/A20).
- [x] #3 print выводит строки, числа и ограниченное представление Block/Code с LF.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Создать единую таблицу примитивов со структурными стековыми эффектами и обработчиками. Проверить int64 арифметику до смены стека; добавить тесты граничных случаев и print.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Единая таблица восьми примитивов. Проверяемая int64 арифметика сохраняет операнды при ошибке; print проверен на числах, байтовых строках, Code и Block. GCC Debug/Release CTest 5/5.
<!-- SECTION:FINAL_SUMMARY:END -->
