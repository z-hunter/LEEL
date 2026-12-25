---
id: LEEL-8.9
title: Перенести import в lib/core.leel
status: Done
assignee:
  - codex
created_date: '2026-12-25T17:19:07Z'
updated_date: '2026-12-25T18:21:18Z'
labels: []
milestone: m-7
dependencies:
  - LEEL-8.7
documentation:
  - doc/M6_Runtime.md
parent_task_id: LEEL-8
ordinal: 42000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Сделать композицию чтения файла и построения модуля доступной на LEEL. Использовать текущий leel_import_source через примитив build-block.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 import: ( String -- Block ) { file-read build-block } ; определён в core.leel. В таблице примитивов вместо import доступен build-block ( String -- Block )
- [x] #2 Проверены построение из строки, изоляция имён, повторное исполнение тела, диагностика и сохранение аргумента при ошибке. compile сохраняет правила Root
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Переиспользовать leel_import_source через build-block, определить import на LEEL, проверить поведение и ошибки.
<!-- SECTION:PLAN:END -->

## Implementation Notes

<!-- SECTION:NOTES:BEGIN -->
Проверены CLI file_import, build-block execute, диагностика и сохранение пути при ошибке import. Контракт принимает String и прежнее string. see показывает file-read и build-block.
<!-- SECTION:NOTES:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Перенесён import в lib/core.leel. Примитив build-block строит Block из исходной строки через leel_import_source.
<!-- SECTION:FINAL_SUMMARY:END -->
