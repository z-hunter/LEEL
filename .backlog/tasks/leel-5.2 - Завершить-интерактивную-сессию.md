---
id: LEEL-5.2
title: Завершить интерактивную сессию
status: To Do
assignee: []
created_date: '2026-12-23T18:39:13Z'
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
- [ ] #1 A21 проходит с баннером, >, ..., ok, .s/words/see и exit; многострочный ввод, EOF и неинтерактивный stdin задокументированы.
- [ ] #2 Ошибки дают категорию, позицию и контекст в stderr; предыдущие завершённые действия сохраняются; exit в файлах и определениях отклоняется.
<!-- AC:END -->
