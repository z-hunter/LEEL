---
id: LEEL-1.2
title: Подготовить переносимую сборку C17 и CTest
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:37:25Z'
updated_date: '2026-12-23T18:55:55Z'
labels: []
milestone: m-0
dependencies: []
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-1
ordinal: 3000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Нужна воспроизводимая основа для тестирования каждого слоя, с сохранением существующих правил репозитория.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Configure/build/CTest проходят на доступном компиляторе, предупреждения включены, поддерживаемые ASan/UBSan доступны отдельной опцией.
- [x] #2 CLI отвечает на --help и --version со значением 0.0.1; README содержит фактические команды Windows и различия single/multi-config.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Проверить установленный GCC и генераторы CMake. Добавить минимальный CLI, C17, предупреждения, CTest и опциональные санитайзеры. Проверить Debug и Release, записать фактические команды.
<!-- SECTION:PLAN:END -->

## Implementation Notes

<!-- SECTION:NOTES:BEGIN -->
Windows GCC 5.3.0, MinGW Makefiles, C11. Debug и Release: cmake --build и ctest --output-on-failure, 2/2 в каждой конфигурации. LEEL_SANITIZERS=ON выполняет compile+link проверку и диагностирует отсутствие поддержки у установленного GCC. Команды в README.
<!-- SECTION:NOTES:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Переносимый скелет на C11, CLI --help/--version, строгие предупреждения и CTest. Debug/Release проверены.
<!-- SECTION:FINAL_SUMMARY:END -->
