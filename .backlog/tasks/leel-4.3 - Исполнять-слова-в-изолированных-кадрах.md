---
id: LEEL-4.3
title: Исполнять слова в изолированных кадрах
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:38:46Z'
updated_date: '2026-12-23T22:51:04Z'
labels: []
milestone: m-3
dependencies:
  - LEEL-4.2
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-4
ordinal: 20000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Вызов использует состояние лексического Block и защищает нижний стек.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A03, A09–A11 и A24 проходят; неверный вход не запускает тело, именованные входы временные, кадры вызывающих слов не образуют область видимости.
- [x] #2 Успешный возврат проверяет выход; при ошибке восстанавливается стек до вызова с корректными удержаниями, уже сделанные записи и вывод сохраняются.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Подключить execute.c к evaluator и CMake. Запускать обычные имена с контрактом, сохранять ссылки при квалифицированном чтении. Проверить кадры, типы, сохранение внешних эффектов и откат стека.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Вызовы используют проверенные формы, локальные имена и изолированные кадры. Ошибка откатывает входной суффикс и сохраняет внешнюю запись. GCC/MSVC Debug CTest 51/51; A03/A09–A11/A24.
<!-- SECTION:FINAL_SUMMARY:END -->
