---
id: LEEL-8.7
title: Обновить core.leel, REPL и интроспекцию
status: Done
assignee:
  - codex
created_date: '2026-12-24T18:40:09Z'
updated_date: '2026-12-24T23:26:01Z'
labels: []
milestone: m-7
dependencies:
  - LEEL-8.2
  - LEEL-8.5
  - LEEL-8.6
documentation:
  - doc/Backlog.md
  - doc/LEEL.md
  - doc/M6_Runtime.md
parent_task_id: LEEL-8
ordinal: 40000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
LEEL-066. Свести стандартные слова к одному каталогу и общей проверке контрактов.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 B16. CLI и REPL проверяют загрузку, бесконтрактный вызов, метод, ссылку и продолжение после ошибки. words, see, .s показывают поля, тело, ID и статус контракта без исполнения
- [x] #2 new, initialize и остальные выразимые операции реализованы на LEEL. Для исключений C есть измеримое обоснование или указание недостающего примитива и задача переноса
- [x] #3 README и описание семантики 0.0.2 показывают проверенную сессию и границы поддержки
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Проверить библиотеку и интроспекцию на живой сессии, ввести явное отображение отсутствующего контракта, обновить примеры и документацию текущего поднабора. Проверить B16 в CLI и REPL, обосновать минимальные C-примитивы.
<!-- SECTION:PLAN:END -->

## Implementation Notes

<!-- SECTION:NOTES:BEGIN -->
B16 repl_b16, Debug 82/82. Проверена загрузка core.leel, вызов без контракта, метод, see, words, .s и восстановление после ошибки. Версия CLI остаётся 0.0.1 до согласования релиза.
<!-- SECTION:NOTES:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Обновлены библиотека, интроспекция, README и описание M6. Отсутствие контракта показывается явно. Вложенные поля выводятся на один уровень. C-примитивы обеспечивают файловый ввод, разбор, владение и проверку параметров до записи.
<!-- SECTION:FINAL_SUMMARY:END -->
