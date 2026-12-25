---
id: LEEL-8
title: M6 — Переход от Ground Zero к LEEL 0.0.2
status: Done
assignee: []
created_date: '2026-12-24T18:38:38Z'
updated_date: '2026-12-25T18:30:49Z'
labels: []
milestone: m-7
dependencies:
  - LEEL-7
documentation:
  - doc/LEEL.md
  - doc/Backlog.md
  - doc/M6_Acceptance.md
ordinal: 33000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Единая модель исполнения Block и загрузки исходников. Спецификация 0.0.27, сценарии P и Q. До приёмки M6 не начинать M7.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 B01–B16 и сохранённые регрессии проходят, изменения A01–A27 обоснованы
- [x] #2 Согласована поставка 0.0.2, проверены компактность ядра и документация
<!-- AC:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
M6 принят. LEEL 0.0.2, автономный CLI со встроенной core.leel. Debug, Release и MSVC ASan по 82/82. Проверены B01–B16 и регрессии A01–A27.
<!-- SECTION:FINAL_SUMMARY:END -->
