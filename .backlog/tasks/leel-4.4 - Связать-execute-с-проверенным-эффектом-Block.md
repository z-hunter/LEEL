---
id: LEEL-4.4
title: Связать execute с проверенным эффектом Block
status: Done
assignee:
  - '@codex'
created_date: '2026-12-23T18:38:53Z'
updated_date: '2026-12-23T23:04:10Z'
labels: []
milestone: m-3
dependencies:
  - LEEL-4.3
references:
  - doc/Backlog.md
documentation:
  - doc/LEEL_Prototype_TZ.md
parent_task_id: LEEL-4
ordinal: 21000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
Явное исполнение ссылки должно использовать тот же механизм вызова и проверки.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 A07–A08, A18–A19, A25 проходят; нулевой вход выводится для закрытого блока, вложенные Block помещаются как ссылки, имена автоматически не запускаются.
- [x] #2 Code и блок с неустановленным требуемым эффектом отвергаются; внутри проверяемого определения неизвестный эффект отклоняется до публикации.
- [x] #3 Статически известный execute учитывает операнд Block, его входы и выходы; ошибка восстанавливает стек, включая ссылку.
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Подключить execute к parser/evaluator, переиспользовать кадр вызова для явного или выведенного эффекта. При отказе сохранить саму ссылку и аргументы. Проверить статически известный и неизвестный эффекты.
<!-- SECTION:PLAN:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Execute переиспользует проверенный вызов, выводит нулевой вход, сохраняет операнды при сбое. A07/A08/A18/A19/A25 и статические known/unknown эффекты проверены. Удержание цепочки владельцев закрывает A18 и освобождается с последним стековым значением. GCC CTest 62/62.
<!-- SECTION:FINAL_SUMMARY:END -->
