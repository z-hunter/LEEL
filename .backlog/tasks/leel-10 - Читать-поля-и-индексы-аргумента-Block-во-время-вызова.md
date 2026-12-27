---
id: LEEL-10
title: Читать поля и индексы аргумента Block во время вызова
status: Done
assignee:
  - codex
created_date: '2026-12-27T01:43:13Z'
updated_date: '2026-12-27T01:51:26Z'
labels: []
dependencies: []
documentation:
  - doc/LEEL.md
  - doc/M6_Runtime.md
ordinal: 45000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Поддержать b.x и b[1] в словах с именованным входом b:Block. Сохранить проверку композиции и существующие статические пути.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 Один вызов p: ( b:Block -- ) { b.x print } ; работает для разных объектов и порядков полей. Индексы с 1. Ошибки отсутствия поля, индекса и недействительной ссылки восстанавливают кадр
- [x] #2 Валидатор допускает потребителя любого значения и отклоняет неподтверждённые типы. Проверены копирование, интроспекция и регрессии
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Проверить представление Code, реализовать чтение по ключу из аргумента, учесть неизвестный тип в анализе, проверить сохранение ссылок и диагностику, обновить документацию.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Чтение b.x и b[1] через READ_LOCAL_FIELD. Ключ хранится в Code, поиск при вызове, вывод через print без предположений о типе. Проверены ошибки, восстановление кадра, копирование и see. Debug и Release по 82/82.
<!-- SECTION:FINAL_SUMMARY:END -->
