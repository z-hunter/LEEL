---
id: LEEL-5.2
title: Завершить интерактивную сессию
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:39:13Z'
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
ordinal: 25000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Рабочая сессия сохраняет данные и определения между вводами и после ошибки.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A21 проходит с баннером, >, ..., ok, .s/words/see и exit; многострочный ввод, EOF и неинтерактивный stdin задокументированы.
- [x] #2 Ошибки дают категорию, позицию и контекст в stderr; предыдущие завершённые действия сохраняются; exit в файлах и определениях отклоняется.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Добавить контекст слова/пути к диагностике, уточнить незавершённый EOF и закрывающие скобки. Подключить A21 к CTest и проверить сеанс в Windows-терминале.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
A21 проверен CTest и Windows ConPTY: баннер, > и ..., ok, square, .s/words/see, отказ с 6:7 near [square], восстановление и exit 0. GCC/MSVC Debug CTest 68/68.
<!-- SECTION:FINAL_SUMMARY:END -->
