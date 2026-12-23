---
id: LEEL-4.2
title: Проверить определение абстрактным стеком
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:38:42Z'
updated_date: '2026-12-23T22:45:37Z'
labels: []
milestone: m-3
dependencies:
  - LEEL-4.1
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-4
ordinal: 19000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Композиция строится по известным эффектам слов, литералов и путей.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A12–A13 отвергают неверный выход и underflow до публикации; доступны только входы контракта, именованные входы связываются отдельно.
- [x] #2 Учитываются эффекты из каталога, типы слотов и полиморфизм встроенных dup/drop/swap; неизвестные эффекты и рекурсия отклоняются.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Связать именованные аргументы через локальные Code-операции. Применить сигнатуры примитивов и слов к абстрактному стеку, проверить результат и публиковать только проверенные блоки. Подготовить общую операцию поиска цели Code для вызовов.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Общий абстрактный проход по Code проверяет типы, underflow, локальные имена и стековые эффекты. Публикация только после успеха; A12/A13, захват и точный A16 проверены. GCC CTest 42/42.
<!-- SECTION:FINAL_SUMMARY:END -->
