---
id: LEEL-3.3
title: Построить Block и атомарные объявления
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:38:18Z'
updated_date: '2026-12-23T22:05:28Z'
labels: []
milestone: m-2
dependencies:
  - LEEL-3.2
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-3
ordinal: 14000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Тело Block хранится структурно, вложенные объявления создают поля при построении.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 RHS без контракта даёт ровно одно значение; чистый поднабор вложенных RHS проверяется, обычное тело не выполняется при построении.
- [x] #2 Многострочные блоки и объявления публикуются только целиком; повторное имя, неизвестное имя, самоссылка, лишние или незакрытые разделители дают отказ без утечки или частичной публикации.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Разобрать верхнеуровневые формы, вложенные блоки и объявления. Связывать токены тела при построении, выполнять вложенные RHS в изолированном стеке, публиковать после успешной проверки. Проверить многострочный ввод и негативные сценарии.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Вложенные Block, изолированный RHS, фиксированное связывание и публикация после успеха. GCC Debug и MSVC Debug/Release CTest 23/23; покрыты дубликаты, forward/self и многострочный ввод.
<!-- SECTION:FINAL_SUMMARY:END -->
