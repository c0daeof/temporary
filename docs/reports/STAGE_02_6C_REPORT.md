# Stage 02.6c — Physiology Tuning and Tick Counter Foundation — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: хранение `PhysiologyTuning` в Simulation, read-only getters, tick counter,
включение в `state_hash`. Публичный tick, Sense/Decide, физиология, смерть и
removal не добавлялись.

## 1. Файлы

Изменено:
- `core/include/neuralworld/simulation.h` — `tuning_`, `tick_count_`, getters,
  create overload.
- `core/src/simulation.cpp` — create overload/делегирование, hash.
- `tests/simulation_test_access.h` — test-only `set_tick_count`.
- `tests/CMakeLists.txt` — `test_tuning_tick.cpp`.
- `docs/architecture/SIMULATION.md` — API, hash, состояние.
- `docs/architecture/STAGE_02_ORGANISM_DESIGN.md` — API summary/determinism.
- `core/include/neuralworld/physiology_tuning.h` — комментарий move_cost.
- `docs/reports/STAGE_02_6C_REPORT.md`.

Создано:
- `tests/test_tuning_tick.cpp`.

`World` physics, движение, `Organism`, `Controller`, Config/parser не менялись;
публичного `tick()` нет.

## 2. PhysiologyTuning

- `Simulation` хранит копию:
  `PhysiologyTuning tuning_ = kDefaultPhysiologyTuning;`.
- `const PhysiologyTuning& physiology_tuning() const;`.
- Сохранён `create(const Config&, Simulation&)`; он делегирует
  `create(config, kDefaultPhysiologyTuning, out)`.
- Новый `create(config, tuning, out)` валидирует
  `physiology_tuning_is_valid()`. Invalid → `InvalidArgument`, `out` сбрасывается
  в неинициализированную Simulation (`world().width()==0`, 0 организмов,
  tick_count 0).
- При успехе `tuning_` — точная копия переданного tuning.
- `spawn_in_cave`/`spawn_initial_group` сохраняют семантику: принимают готовую
  `Physiology` и не перезаписывают её tuning-параметрами. Tuning определяет
  будущие per-tick rates/default-параметры, но не команду изменения существующих
  организмов.

## 3. Tick counter

- `std::uint64_t tick_count_ = 0;`.
- `std::uint64_t tick_count() const;`.
- После create — 0; spawn/remove/move_phase счётчик не меняют; в этом этапе
  нигде не инкрементируется.
- Публичного setter/reset нет. Test-only
  `SimulationTestAccess::set_tick_count()` используется только в тестах.
- Stage 02.6d будет инкрементировать только после успешного полного tick с
  насыщением на `UINT64_MAX`.
- Не путать с `Organism::phys.age_ticks`.

## 4. State hash

Точный порядок `Simulation::state_hash()` (FNV-1a 64, явные байты):
1. 8 байт `World::state_hash()`.
2. `tick_count_` (u64, little-endian).
3. Восемь полей `tuning_` по порядку, каждое как u32:
   1. `default_max_energy`
   2. `default_max_health`
   3. `initial_energy`
   4. `initial_health`
   5. `basal_cost_per_tick`
   6. `starvation_damage_per_tick`
   7. `regeneration_per_tick`
   8. `move_cost_per_tick`
4. Слоты организмов ascending: state, generation; для Active — id, BodyId,
   physiology, intent.

Raw memory/padding/адреса не хэшируются. RNG в Simulation пока отсутствует и в
hash не входит. Старые Simulation-хэши изменились из-за tuning/tick — ожидаемо.

## 5. Тесты

20 новых тестов `tests/test_tuning_tick.cpp`; всего **196** тестов.

Покрыто:
- старый create использует `kDefaultPhysiologyTuning`;
- новый create сохраняет все custom поля;
- getter tuning;
- одинаковые Config/tuning → одинаковый hash;
- invalid tuning → `InvalidArgument`, out неинициализирован даже после ранее
  созданной Simulation с организмами;
- валидные границы min/max;
- invalid значения ниже/выше диапазонов для всех 8 полей;
- tick_count=0 после create; spawn/remove/move_phase не меняют;
- test-only set/get, включая `UINT64_MAX`;
- hash различается при tick 0/1 и совпадает при одинаковом;
- каждый из 8 tuning-полей меняет hash;
- одинаковые custom tuning/counter → одинаковые hash.

## 6. Размеры

Измерено на хосте:
- `sizeof(PhysiologyTuning) = 32`;
- `sizeof(Simulation) = 3688` (было 3648; +40 B: tuning 32 + tick 8).

## 7. Валидация (фактические результаты)

- GCC 15.2.0 Release: 0 warnings/errors; CTest 2/2; **196 tests passed**.
- Clang 22.1.3 Release: 0 warnings/errors; CTest 2/2; 196 tests passed.
- ASan+UBSan Debug: 0 warnings/errors; CTest 2/2; 196 tests passed; без находок.
- ESP32-C6 compile-only: 7/7 Core sources OK, 0 warnings;
  `simulation.o` 17 532 B.
- ESP32-S3 compile-only: 7/7 OK, 0 warnings; `simulation.o` 20 464 B.

Runtime MCU/RAM не измерялся; ESP-проверка — compile-only.

## 8. Ограничения

- Публичного `tick()` нет; `tick_count_` остаётся 0, increment не реализован.
- Sense/Decide/Physiology/Death/Removal не реализованы; движение к расходу
  энергии не подключено.
- RNG отсутствует в Simulation и не хэшируется; будущий биологический поток —
  запланирован.
- Test-only `set_tick_count` не является production API.
- Хэши Simulation изменились (ожидаемо).
- Новых динамических контейнеров/FP/RNG в hot path нет; Status errors могут
  аллоцировать `std::string` на exceptional путях.

## 9. Подтверждения

- Все незакоммиченные изменения Stage 02.1–02.6b сохранены.
- Git history operations (commit/push/reset/rebase/stash/amend) не выполнялись.
- Stage 02.6d не начат.
