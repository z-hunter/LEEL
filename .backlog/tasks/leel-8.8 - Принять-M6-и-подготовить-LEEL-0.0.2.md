---
id: LEEL-8.8
title: Принять M6 и подготовить LEEL 0.0.2
status: Done
assignee:
  - codex
created_date: '2026-12-24T18:40:12Z'
updated_date: '2026-12-25T18:30:43Z'
labels: []
milestone: m-7
dependencies:
  - LEEL-8.1
  - LEEL-8.2
  - LEEL-8.3
  - LEEL-8.4
  - LEEL-8.5
  - LEEL-8.6
  - LEEL-8.7
  - LEEL-8.9
  - LEEL-8.10
documentation:
  - doc/Backlog.md
  - doc/LEEL.md
  - doc/M6_Acceptance.md
parent_task_id: LEEL-8
ordinal: 41000
---

## Description

<!-- SECTION:DESCRIPTION:BEGIN -->
LEEL-067. Подтвердить готовность по матрице M6 и ревью ядра.
<!-- SECTION:DESCRIPTION:END -->

## Acceptance Criteria
<!-- AC:BEGIN -->
- [x] #1 B01–B16 и A01–A27 сопоставлены с CLI fixtures и C unit-тестами. Изменения ожиданий обоснованы, негативные проверки сохранены
- [x] #2 Записаны команды, числа тестов и результаты Debug, Release, стресса, REPL и доступных ASan/UBSan. Проверены владение, ссылки, защита Code и контрактов
- [x] #3 Сравнены объём и карта ядра с базой. У каждого правила одно место реализации, рост обоснован, локальные комментарии поясняют неочевидные инварианты и причины решений
- [x] #4 Чистая сборка и демонстрация конструктора, копии, переноса, импорта и переопределения проходят. Версия обновлена после согласования релиза
- [x] #5 После переноса import и автозагрузки core.leel обновлены карта приёмки и объём ядра, повторены Debug, Release, ASan и проверка автономного CLI
<!-- AC:END -->

## Implementation Plan

<!-- SECTION:PLAN:BEGIN -->
Проверить итоговую матрицу A01–A27 и B01–B16, провести чистые сборки Debug, Release и доступные проверки санитайзеров. Сравнить объём ядра с 25a3573, проверить инварианты, комментарии и поведение REPL. Записать результаты и получить согласование номера релиза.
<!-- SECTION:PLAN:END -->

## Implementation Notes

<!-- SECTION:NOTES:BEGIN -->
Чистые Debug и Release, MSVC Release ASan по 82/82. Проверены интерактивный REPL, B16, стресс, матрица A01–A27 и B01–B16. UBSan недоступен. C-ядро 4459 → 5742 строки, рост 1283. Сборка build-m6-clean-release/Release/leel.exe готова. Ожидается согласование смены версии 0.0.1 на 0.0.2.

После LEEL-8.9 и 8.10 повторены Debug, Release и MSVC ASan по 82/82. Проверен отдельный бинарник build-m6-final-release/Release/leel.exe. Карта приёмки обновлена, 5752 строки C. Остаётся согласование номера релиза.
<!-- SECTION:NOTES:END -->

## Final Summary

<!-- SECTION:FINAL_SUMMARY:BEGIN -->
Релиз 0.0.2 согласован. Проверен --version и автономный CLI. Повторный CTest Debug, Release и MSVC ASan 82/82 каждый. Карта приёмки doc/M6_Acceptance.md.
<!-- SECTION:FINAL_SUMMARY:END -->
