# Stage 02.2 — Organism and Fixed-Point Physiology — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: модель организма и базовая физиология. Simulation, реестр, движение,
контроллеры, сенсоры, спавн, удаление тела и нейросети не реализовывались.

## 1. Итог

- Добавлен plain-data `nw::Organism` без зависимости от World:
  `OrganismId`, `BodyId`, `Physiology`, `MoveDir intent` (только данные).
- `BodyId` вынесен в `core/include/neuralworld/body_id.h`, чтобы
  биологические заголовки не включали `world.h`; семантика Stage 02.1 не
  изменена.
- Реализован fixed-point `Milli` (`int32`, 1000 = 1.0, `[0, 1000000]`) с
  `int64`-промежутками, насыщением и явным усечением.
- Централизован `PhysiologyTuning` с provisional-значениями и документированными
  гипотезами.
- Реализованы инициализация организма, урон, смерть, расход энергии,
  голодание, регенерация, старение и производный голод.
- Нет RNG, среды, сенсоров, движения, реестра и Simulation.

## 2. Изменённые/созданные файлы

Создано:

- `core/include/neuralworld/body_id.h`
- `core/include/neuralworld/milli.h`
- `core/include/neuralworld/physiology_tuning.h`
- `core/include/neuralworld/organism.h`
- `core/src/organism.cpp`
- `tests/test_organism.cpp`
- `docs/architecture/ORGANISM_PHYSIOLOGY.md`
- `docs/reports/STAGE_02_2_REPORT.md`

Изменено:

- `core/include/neuralworld/world.h` — использует `body_id.h`.
- `core/CMakeLists.txt` — добавлен `src/organism.cpp`.
- `tests/CMakeLists.txt` — добавлен `test_organism.cpp`.
- `docs/architecture/TECHNICAL_BASELINE.md` — раздел 9.2.
- `docs/architecture/WORLD_PHYSICS.md` — уточнение про `body_id.h`.
- `docs/architecture/STAGE_02_ORGANISM_DESIGN.md` — статус 02.1/02.2.
- `README.md` — статус и ссылки Stage 02.

## 3. Публичный API

```cpp
struct OrganismId { std::uint32_t slot; std::uint32_t generation; };
enum class MoveDir : std::uint8_t { None, N, NE, E, SE, S, SW, W, NW };

struct Physiology {
    Milli energy, max_energy;
    Milli health, max_health;
    std::uint64_t age_ticks;
    bool alive;
};

struct Organism {
    OrganismId id;
    BodyId body;
    Physiology phys;
    MoveDir intent;
};

bool physiology_is_valid(const Physiology&);
Status initialize_organism(Organism&, OrganismId, BodyId,
                           const PhysiologyTuning&);
Milli hunger_milli(const Physiology&);
void apply_damage(Physiology&, Milli amount);
void advance_physiology(Physiology&, const PhysiologyTuning&,
                        Milli activity_cost_milli = 0);
```

Fixed-point helpers (`milli.h`): `Milli`, `kMilliPerUnit`,
`kMaxPhysiologyMilli`, `clamp_milli`, `is_valid_milli`, `milli_add_sat`,
`milli_sub_sat`, `milli_mul_div`, `milli_from_whole`, `milli_to_whole`.
`PhysiologyTuning`, `physiology_tuning_is_valid`, `kDefaultPhysiologyTuning` —
в `physiology_tuning.h`.

## 4. Provisional tuning и гипотезы

| Поле | Значение | Единица | Гипотеза |
|---|---:|---|---|
| `default_max_energy` | 100000 | milli | 100.0 единиц — масштаб голодания |
| `default_max_health` | 100000 | milli | 100.0 единиц — запас урона |
| `initial_energy` | 80000 | milli | ~8000 тиков при basal 10/tick |
| `initial_health` | 100000 | milli | старт с полным здоровьем |
| `basal_cost_per_tick` | 10 | milli/tick | медленный базовый расход |
| `starvation_damage_per_tick` | 50 | milli/tick | смерть за ~2000 тиков после истощения |
| `regeneration_per_tick` | 10 | milli/tick | восстановление медленнее урона |
| `move_cost_per_tick` | 20 | milli/tick | зарезервировано; 2× basal |

Все значения provisional и не являются подтверждёнными биологическими
константами. Валидация проверяет диапазоны и согласованность initial/max.

## 5. Физиология

- Расход: `cost = basal + max(0, activity_cost)`; энергия клампится в
  `[0, max_energy]`.
- При нуле энергии: урон голодом, без регенерации. Иначе: регенерация.
- Здоровье клампится в `[0, max_health]`; при нуле — `alive = false`.
- Возраст инкрементируется с насыщением на `UINT64_MAX`.
- Мёртвый организм не обновляется; урон мёртвому игнорируется.
- Голод — `max_energy - energy`, не хранится.
- Округление `milli_mul_div` — усечение к нулю; невалидный знаменатель → 0.

## 6. Тесты

25 новых тестов (`tests/test_organism.cpp`); всего **107** тестов.

Покрыто: Milli (масштаб, клампы, насыщение, умножение/деление, int64,
невалидные входы), tuning (default/невалидные значения), инициализация
(поля, границы, отказ), физиология (расход, activity cost, регенерация,
голод/смерть, мёртвое состояние, насыщение возраста, инварианты,
детерминизм, неизменность identity/body, производный голод).

## 7. Валидация (фактические результаты)

1. GCC 15.2.0 Release: `cmake -S . -B build -G Ninja
   -DCMAKE_BUILD_TYPE=Release && cmake --build build` — 0 warnings/errors.
   `ctest --test-dir build` — 2/2 passed, 107 unit tests.
2. Clang 22.1.3 Release: 0 warnings/errors; CTest 2/2; 107 tests.
3. ASan+UBSan Debug: 0 warnings/errors; CTest 2/2; 107 tests; без находок.
4. ESP32-C6 compile-only (`riscv32-esp-elf-g++` 14.2.0): 5/5 Core sources
   OK, 0 warnings; `organism.o` 4 132 B.
5. ESP32-S3 compile-only (`xtensa-esp32s3-elf-g++` 14.2.0): 5/5 OK,
   0 warnings; `organism.o` 4 904 B.
6. Детерминизм: одинаковый 500-тиковый сценарий физиологии дал идентичный
   вывод GCC/Clang (`energy=72500 health=90145 age=500 alive=1 hunger=27500`);
   `diff` пуст. World-детерминизм не затронут.

### 7.1. Пост-аудит consistency correction

- Документация приведена к фактической семантике: regen только здоровье и только
  при энергии > 0; starvation только при энергии == 0; взаимоисключающие;
  activity cost явный; `move_cost_per_tick` зарезервирован.
- Диапазоны в design-документе приведены к реализации:
  `default_max_energy`/`default_max_health` — `[1, 1 000 000]`,
  `starvation_damage_per_tick` — `[0, 1 000 000]`.
- Добавлены 4 независимых регрессионных теста (итого 25 тестов организма,
  107 тестов проекта). Production-код и tuning не изменялись.

## 8. Ограничения

- Физиология — упрощённая provisional-модель, не биологическая валидация.
- `move_cost_per_tick` зарезервирован и пока не применяется автоматически;
  `activity_cost_milli` передаётся явно.
- Нет Simulation/реестра/движения/сенсоров/удаления тела/среды/нейросетей.
- `OrganismId` пока не используется реестром; управление — будущий этап.
- Runtime MCU не проверялся (compile-only).
- Отступы — существующий 4-space стиль репозитория.

## 9. Подтверждения

- Stage 02.1 BodyId behavior не изменён; вынесен только заголовок `body_id.h`.
- World-физика не изменялась; все World-тесты зелёные.
- Stage 02.3+ не реализован; коммит не создавался.
