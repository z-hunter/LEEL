---
id: LEEL-6.1
title: Закрыть матрицу A01–A27 и стресс-проверки
status: To Do
assignee: []
created_date: '2026-12-23T18:39:32Z'
labels: []
milestone: m-5
dependencies:
  - LEEL-5.4
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-6
ordinal: 29000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Приёмка должна проверять поведение CLI, VM и владения, включая отрицательные случаи.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [ ] #1 Все A01–A27 сопоставлены с исполняемыми CTest-проверками; отрицательные тесты проверяют отказ и сохранение состояния, а файловые — потоки вывода и коды возврата.
- [ ] #2 Стресс временных объектов, отклонённых объявлений, больших строк, глубины и int64 проходит без падений; есть управляемая диагностика предельной глубины.
- [ ] #3 Debug и Release проверены; ASan/UBSan запущены при поддержке, для недоступных проверок записана причина.
<!-- AC:END -->
