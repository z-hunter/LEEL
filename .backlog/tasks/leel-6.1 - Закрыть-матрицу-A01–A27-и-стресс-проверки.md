---
id: LEEL-6.1
title: Закрыть матрицу A01–A27 и стресс-проверки
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:39:32Z'
updated_date: '2026-12-24T00:54:16Z'
labels: []
milestone: m-5
dependencies:
  - LEEL-5.4
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
  - doc/Ground_Zero_Acceptance.md
parent_task_id: LEEL-6
ordinal: 29000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Приёмка должна проверять поведение CLI, VM и владения, включая отрицательные случаи.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Все A01–A27 сопоставлены с исполняемыми CTest-проверками; отрицательные тесты проверяют отказ и сохранение состояния, а файловые — потоки вывода и коды возврата.
- [x] #2 Стресс временных объектов, отклонённых объявлений, больших строк, глубины и int64 проходит без падений; есть управляемая диагностика предельной глубины.
- [x] #3 Debug и Release проверены; ASan/UBSan запущены при поддержке, для недоступных проверок записана причина.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Сопоставить тесты с A01–A27, добавить стресс для глубины и длинных строк. Чистые сборки GCC Debug/Release, проверить возможность ASan на установленном MSVC и UBSan на доступных инструментах.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
A01–A27 сопоставлены с CTest. Стресс включает 256 КиБ, 1000 отказов построения, пределы разбора и вызовов. GCC Debug/Release и MSVC ASan Release прошли 74/74 каждый. UBSan недоступен: linker cannot find -lubsan.
<!-- SECTION:FINAL_SUMMARY:END -->
