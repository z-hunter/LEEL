---
id: LEEL-8.1
title: Согласовать семантику M6 и базовые проверки
status: Done
assignee:
  - codex
created_date: '2026-12-24T18:39:05Z'
updated_date: '2026-12-24T19:28:24Z'
labels: []
milestone: m-7
dependencies: []
documentation:
  - doc/Backlog.md
  - doc/LEEL.md
  - doc/M6_Semantics.md
parent_task_id: LEEL-8
ordinal: 34000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
LEEL-060. Снять противоречия MVP-01–04 до изменения интерпретатора. Согласовано с автором. Имя слова исполняет тело, апостроф перед именем кладёт ссылку на стек без вызова. Повторное определение имени заменяет прежнее связывание. Уточнить судьбу ранее разрешённых вызовов и ссылок, защиту определений и правила загрузки.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Сверены §2–7.2, ТЗ, код и тесты. Таблица поддерживается / меняется / отложено связывает правила с A01–A27
- [x] #2 Согласованы границы RHS, чтение аргумента Block, перенос имён, ссылки и привязки Code, владелец копии, self, порядок аргументов, вызов Root, коллизии и повторная загрузка
- [x] #3 Записаны свежие configure/build/ctest и карта ядра с объёмом по файлам для сравнения при приёмке
- [x] #4 Проверены сценарии повторного определения в одном словаре, включая ошибку RHS с сохранением прежнего определения
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Сверить спецификацию и Ground Zero по A01–A27, зафиксировать решения M6 и отклонения от черновика. Получить чистую базу сборки, CTest и объём ядра. Проверить сценарии переопределения на текущей версии и определить ожидаемые изменения для LEEL-8.2.
<!-- SECTION:PLAN:END -->

## Implementation Notes

<!-- SECTION:NOTES:BEGIN -->
Проверка Ground Zero через build-baseline/Debug/leel.exe. Повторные hello и a отклонены с duplicate definition, прежнее a остаётся 5. В LEEL-8.2 проверить отдельно ошибку RHS после разрешения переопределения, старые привязки Code и ссылки. При замене нельзя перезаписывать слот, на который ссылается ранее скомпилированный код.

База 25a3573. CMake 4.4.2, VS 2022, MSVC 19.43.34810, Debug, build-baseline. CTest 74/74 за 4.56 с. Строки C по файлам: eval 1670, contract 546, block 456, execute 356, lexer 335, display 286, primitives 257, vm 251, value 219, main 83. Для VS конфигурация выбирается через --config Debug и -C Debug.
<!-- SECTION:NOTES:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Сверены сценарии A01–A27, изменения A08 и A26 отмечены в doc/M6_Semantics.md. Зафиксированы согласованные правила M6 и исходная карта ядра. Свежий Debug 74/74. Повторные объявления в Ground Zero отклоняются до RHS, новая семантика проверяется в LEEL-8.2.
<!-- SECTION:FINAL_SUMMARY:END -->
