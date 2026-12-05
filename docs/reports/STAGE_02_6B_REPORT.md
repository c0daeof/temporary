# Stage 02.6b — Movement Outcome Reporting — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: private `Simulation::move_phase` теперь сообщает фактические успешные
перемещения через `moved`. Tick, tuning, tick counter, физиология, смерть и
removal не добавлялись.

## 1. Файлы

Изменено:
- `core/include/neuralworld/simulation.h` — третий параметр `moved`.
- `core/src/simulation.cpp` — обнуление/заполнение `moved`.
- `tests/simulation_test_access.h` — 3-аргументный wrapper + совместимый 2-арг.
- `tests/test_movement.cpp` — 13 outcome-тестов.
- `docs/architecture/MOVEMENT.md` — сигнатура, семантика `moved`, ошибки, тесты.

Создано:
- `docs/reports/STAGE_02_6B_REPORT.md`.

`World` physics, `Organism`, `Controller`, `Simulation` public API, tuning и
tick counter не менялись. Публичный `Simulation::tick()` не добавлялся.

## 2. Точная семантика `moved`

```cpp
// simulation.h, private
Status move_phase(
    const std::array<ActionCommand, nw::kMaxOrganisms>& commands,
    const std::array<std::uint8_t, nw::kMaxOrganisms>& present,
    std::array<std::uint8_t, nw::kMaxOrganisms>& moved);
```

- `moved` индексируется organism slot.
- При входе все 32 элемента принудительно обнуляются.
- `moved[slot] = 1` только после успешного `World::move_body()`.
- `None`, blocked, dead, inactive → 0.
- Invalid input → `InvalidArgument`; `moved` полностью нулевой; Simulation не
  изменена (validation pass до мутаций).
- Неожиданная ошибка после частичных успехов: уже выполненные перемещения не
  откатываются, их `moved=1` сохраняется, текущий/последующие — 0; возвращается
  Status.
- `intent` semantics не изменились: blocked обновляет intent, но `moved=0`.
- Movement cost не добавлен (Stage 02.6d).

## 3. Тесты

13 новых тестов; всего **176** тестов (33 movement tests).

Новые проверки:
1. Успех всех 8 направлений: `moved[0]=1`, остальные 0 (вход заполнялся `0xAA`
   для проверки обнуления).
2. `None`: `moved=0`.
3. Blocked Soil: `moved=0`, intent обновлён.
4. Blocked World bounds: `moved=0`.
5. Blocked другим телом: `moved=0`, intent обновлён.
6. Dead organism: `moved=0`, hash неизменен.
7. Inactive slots / отсутствие активных: `moved=0`.
8. После успеха неактивные элементы остаются 0.
9. Invalid MoveDir: `InvalidArgument`, `moved` полностью 0, hash неизменен.
10. Missing decision: `InvalidArgument`, `moved=0`, hash неизменен.
11. Stale BodyId: `InvalidArgument`, `moved=0`, hash неизменен.
12. Смешанный сценарий slot0 успех / slot1 blocked / slot2 успех:
    `moved = {1,0,1,0...}`, позиции/intents корректны.
13. Повторяемость: одинаковые sim/commands → одинаковые `moved`, state hashes.

## 4. Валидация (фактические результаты)

- GCC 15.2.0 Release: `cmake -S . -B build -G Ninja
  -DCMAKE_BUILD_TYPE=Release && cmake --build build` — 0 warnings/errors;
  `ctest --test-dir build` — 2/2; **176 tests passed**.
- Clang 22.1.3 Release: 0 warnings/errors; CTest 2/2; 176 tests passed.
- ASan+UBSan Debug: 0 warnings/errors; CTest 2/2; 176 tests passed; без находок.
- ESP32-C6 compile-only: 7/7 Core sources OK, 0 warnings;
  `simulation.o` 14 272 B.
- ESP32-S3 compile-only: 7/7 OK, 0 warnings; `simulation.o` 15 436 B.

Runtime MCU/RAM не измерялся — только compile-only.

## 5. Allocation/ограничения

- Добавлен только fixed `std::array<std::uint8_t,32>` (`moved`), 32 байта; новых
  динамических контейнеров/FP/RNG/timestamps/unordered нет.
- Normal success/blocked пути не аллоцируют; `Status::error` может аллоцировать
  `std::string` только на exceptional/invalid путях.
- Полный `Simulation::tick()`, tuning в Simulation, tick counter, физиология,
  death/removal не реализованы.
- Не тестировался path неожиданной ошибки после частичных успехов (не
  инъектируется без production hooks); семантика зафиксирована в коде и
  документации.
- 2-аргументный test wrapper сохранён для существующих тестов; это test-only.

## 6. Подтверждения

- Все незакоммиченные изменения Stage 02.1–02.5b сохранены.
- Git history operations (commit/push/reset/rebase/stash/amend) не выполнялись.
- Stage 02.6c не начат.
