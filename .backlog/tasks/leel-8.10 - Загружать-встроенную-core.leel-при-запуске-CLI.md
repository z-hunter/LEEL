---
id: LEEL-8.10
title: Загружать встроенную core.leel при запуске CLI
status: Done
assignee:
  - codex
created_date: '2026-12-25T17:19:19Z'
updated_date: '2026-12-25T18:26:04Z'
labels: []
milestone: m-7
dependencies:
  - LEEL-8.9
documentation:
  - doc/M6_Runtime.md
parent_task_id: LEEL-8
ordinal: 43000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Обеспечить доступность стандартных слов из любого рабочего каталога. Единственный исходник библиотеки — lib/core.leel.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Сборка встраивает текст библиотеки и обновляет его при изменении lib/core.leel. CLI один раз выполняет compile до REPL, stdin или файла. При ошибке загрузки выводит диагностику и завершает работу до исполнения пользовательского кода
- [x] #2 Проверен запуск отдельного бинарника без файла библиотеки. import, new и initialize доступны сразу. Обновлены README, примеры, B16, проверки интроспекции и CTest без повторной загрузки прелюдии
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Встроить единственный исходник core.leel в CLI, проверить запуск и диагностику, убрать повторную загрузку в тестах и обновить документацию. Итоговая проверка после LEEL-8.9.
<!-- SECTION:PLAN:END -->

## Implementation Notes

<!-- SECTION:NOTES:BEGIN -->
Проверены автообновление встроенного текста и ошибка старта на изолированной копии. В пустом каталоге одиночный leel.exe показал тело import, выполнил new и initialize, вывел 1 и 7. Обновлены B16, README, тесты без прелюдии.
<!-- SECTION:NOTES:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
CMake генерирует массив из lib/core.leel, CLI компилирует его при старте. Debug, Release и MSVC ASan по 82/82.
<!-- SECTION:FINAL_SUMMARY:END -->
