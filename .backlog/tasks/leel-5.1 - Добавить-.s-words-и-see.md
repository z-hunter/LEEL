---
id: LEEL-5.1
title: Добавить .s, words и see
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:39:08Z'
updated_date: '2026-12-24T00:35:14Z'
labels: []
milestone: m-4
dependencies:
  - LEEL-4.5
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-5
ordinal: 24000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Сессию должны уметь исследовать и человек, и агент.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A26 покрывает детерминированный список Root, стек без изменения и see для Block/Code с контрактом, телом и именованными полями; объекты не выполняются при просмотре.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Зарегистрировать .s, words и see в таблице примитивов. Переиспользовать форматирование и проверку типов; проверить детерминированную интроспекцию.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Примитивы .s, words и see используют общий каталог эффектов и одно форматирование значений. Детерминированный вывод и неизменность стека .s проверены. GCC/MSVC Debug CTest 64/64.
<!-- SECTION:FINAL_SUMMARY:END -->
