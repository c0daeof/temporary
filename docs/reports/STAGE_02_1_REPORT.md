# Stage 02.1 — Stable BodyId Migration — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: только идентичность/реестр физических тел и миграция API. Организмы,
физиология, Simulation, контроллеры, сенсоры и биология не реализовывались.

## 1. Итог реализации

- Индексный API тел полностью удалён; deprecated-обёрток нет.
- Добавлен `nw::BodyId { uint32_t slot; uint32_t generation; }`.
- Реестр тел — фиксированная ёмкость `nw::kMaxBodies = 64` в
  `core/include/neuralworld/limits.h`, `std::array` слотов, без динамических
  аллокаций в операциях реестра.
- Состояния слота: `Free`, `Active`, `Retired`.
- Выдача — first-fit по возрастанию `slot`; generation увеличивается при каждой
  выдаче; `generation == 0` недействительно.
- Stale/invalid `BodyId` отклоняется безопасно (slot + generation), без
  изменения мира; `body()` возвращает `nullptr`.
- Переполнение `uint32 generation` переводит слот в `Retired` навсегда; такие
  слоты не выдаются повторно.
- Ёмкость: `ErrorCode::CapacityExhausted`.
- `state_hash()` включает полный реестр в порядке `slot`: состояние слота,
  generation и поля активного `Body`.
- Правила физики Stage 01 не менялись: генерация мира, клетки, копание,
  перемещение грунта, устойчивость/обрушение, коллизии, границы и семантика
  движения тела сохранены.

## 2. Изменённые файлы

- `core/include/neuralworld/limits.h` — `kMaxBodies = 64`.
- `core/include/neuralworld/status.h` — `ErrorCode::CapacityExhausted`.
- `core/include/neuralworld/world.h` — `BodyId`, новый body API, fixed-capacity
  `BodySlot`-реестр, состояния, friend-шов для теста generation-wrap.
- `core/src/world.cpp` — реализация реестра, `BodyId`-операции, `body_at`,
  обновлённый `state_hash`.
- `tests/test_world.cpp` — миграция всех вызовов на `BodyId`; новые тесты
  жизненного цикла, ёмкости, stale-ID, hash и генерации.
- `docs/architecture/WORLD_PHYSICS.md` — BodyId, реестр, ёмкость, hash.
- `docs/architecture/TECHNICAL_BASELINE.md` — раздел 9.1 обновлён.
- `docs/reports/STAGE_02_1_REPORT.md` — этот отчёт.

## 3. API до/после

До:

```cpp
std::size_t body_count() const;
const Body& body(std::size_t index) const;
bool can_place_body(const Body&, std::size_t ignore_index = -1) const;
Status add_body(const Body&);
Status remove_body(std::size_t index);
Status move_body(std::size_t index, int new_x, int new_y);
```

После:

```cpp
std::uint32_t body_capacity() const; // kMaxBodies
std::size_t body_count() const;
Status add_body(const Body&, BodyId& out);
bool can_place_body(const Body&, BodyId ignore = BodyId{}) const;
Status move_body(BodyId, int new_x, int new_y);
Status remove_body(BodyId);
const Body* body(BodyId) const;           // nullptr for stale/invalid
bool body_at(int x, int y, BodyId* out = nullptr) const;
```

`World::BodyId` — публичный alias `nw::BodyId`. `body_at` заполняет `out`
недействительным `BodyId` при отсутствии тела.

## 4. Тесты

Добавлено 7 тестов (всего 51 тест мира, 82 теста проекта):

- `world_body_id_registration_and_allocation_order` — регистрация, порядок
  слотов, generation, `body_at` occupied/empty.
- `world_body_removal_reuse_and_stale_id` — удаление, повторное использование
  слота, generation+1, stale-ID после reuse, повторное удаление, неизменность
  hash при отказах.
- `world_body_invalid_handles_rejected` — неверная generation, неверный slot,
  stale `ignore`, неизменность состояния.
- `world_body_capacity_and_exhaustion` — заполнение 64 слотов,
  `CapacityExhausted`, освобождение слота, reuse слота с generation 2.
- `world_body_generation_wrap_retires_slot` — retirement слота при wrap,
  невозможность повторного использования.
- `world_body_registry_hash_sensitivity` — hash отражает удаление и reuse.
- `world_body_slot_reuse_deterministic` — одинаковая последовательность даёт
  одинаковые ID и hash.

Существующие тесты Stage 01 и физики тел переведены на `BodyId` и сохранены.

## 5. Валидация (фактические результаты)

1. GCC 15.2.0 Release:
   ```sh
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ```
   0 warnings/errors.
2. CTest:
   ```sh
   ctest --test-dir build --output-on-failure
   ```
   2/2 passed; 82 unit tests passed.
3. Clang 22.1.3 Release:
   ```sh
   CC=clang CXX=clang++ cmake -S . -B build-clang -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build-clang
   ctest --test-dir build-clang --output-on-failure
   ```
   0 warnings/errors; 2/2 passed; 82 tests passed.
4. ASan+UBSan Debug:
   ```sh
   cmake -S . -B build-san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
     -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" \
     -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
   cmake --build build-san
   ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 \
   UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
     ctest --test-dir build-san --output-on-failure
   ```
   0 warnings/errors; 2/2 passed; 82 tests passed; санитайзеры чисты.
5. ESP32-C6 compile-only (`riscv32-esp-elf-g++` 14.2.0,
   `-march=rv32imac_zicsr_zifencei -mabi=ilp32`): 4/4 Core sources OK,
   0 warnings; `world.o` 18 528 B.
6. ESP32-S3 compile-only (`xtensa-esp32s3-elf-g++` 14.2.0, `-mlongcalls`):
   4/4 OK, 0 warnings; `world.o` 21 700 B.
7. Детерминизм GCC/Clang: одинаковый сценарий (create, add×5, remove, reuse,
   hash) дал идентичный вывод, включая hash-значения; `diff` пуст.

## 6. Известные ограничения

- `WorldTestAccess` — условный friend-шов в production-заголовке только для
  проверки generation-wrap; не публичный API и не влияет на поведение.
- `World::start_cave()` не добавлялся: размещение организмов вне области этого
  этапа.
- `ErrorCode::PlacementFailed` не добавлялся.
- Фиксированная ёмкость 64 тела; её изменение — отдельное решение с повторной
  валидацией памяти/тестов.
- Hash-значения изменились из-за нового представления реестра (ожидаемо).
- Runtime на MCU не проверялся; только compile-only.
- Форматирование: репозиторий использует 4-пробельные отступы; новые/изменённые
  участки следуют существующему стилю, чтобы не делать несвязанный рефакторинг.

## 7. Подтверждения

- Stage 01 physics rules preserved: да (тесты физики зелёные, логика мира не
  менялась).
- Stage 02.2 functionality not introduced: да. Нет `Organism`, `Simulation`,
  `Controller`, `ActionCommand`, сенсоров, физиологии, спавна, смерти,
  `start_cave`, impact-событий, нейросетей.
- Коммит не создавался; push/reset/rebase не выполнялись.
