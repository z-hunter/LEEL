---
id: LEEL-2.3
title: Реализовать дерево владения и проверяемые ссылки
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:37:48Z'
updated_date: '2026-12-23T19:24:33Z'
labels: []
milestone: m-1
dependencies:
  - LEEL-2.2
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-2
ordinal: 8000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Стек, кадры и слоты удерживают один объект; уничтожение владельца инвалидирует доступ к потомкам.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A22–A23 покрывают инвалидированные ссылки, отсутствие оживления ID, очистку отклонённых построений, временных Block и Root.
- [x] #2 Алиасы сохраняют идентичность; последнее временное удержание освобождает объект, удержание слотом сохраняет его; смена владельца и циклы отклоняются.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Добавить реестр живых Block с устойчивыми handles и деревом владельцев. Подключить удержание и освобождение через общий путь операций Value/VM. Проверить invalidation, очистку, алиасы и A22–A23 внутренними тестами.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
У Block есть отдельные связи владения и удержания Value, устойчивая идентичность и итеративная инвалидация потомков. Тесты покрывают недействительные ссылки, 1000 временных отклонённых построений, удержание слотами и стеком, запрет перепривязки и циклов. GCC Debug/Release CTest 4/4.
<!-- SECTION:FINAL_SUMMARY:END -->
