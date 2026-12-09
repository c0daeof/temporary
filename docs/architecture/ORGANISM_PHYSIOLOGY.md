# NeuralWorld — Organism and Fixed-Point Physiology (Stage 02.2 + 02.6d + 04.2 + 04.4)

Версия: 1.3 (Stage 04.4 carry capacity/action costs).
Документ описывает биологическую сущность и физиологию; с Stage 02.6d они
интегрированы в полный `Simulation::tick`. Simulation/реестр/спавн, Sensors,
Controller и движение реализованы; RNG/шум/нейросети отсутствуют.

## 1. Границы и зависимости

- `Organism` и физиология находятся в Core и не зависят от World, UI, ОС, ФС,
  времени и ESP-IDF.
- `BodyId` вынесен в `core/include/neuralworld/body_id.h`, чтобы биологические
  заголовки могли хранить `BodyId` по значению, не включая `world.h`.
- `World` остаётся владельцем физического состояния и валидации `BodyId`.
  Организм хранит только значение `BodyId` и никогда его не разыменовывает.
- Нет динамических контейнеров, указателей на World/контроллер, исключений,
  RTTI и floating-point в физиологии.

Файлы:

- `core/include/neuralworld/body_id.h`
- `core/include/neuralworld/milli.h`
- `core/include/neuralworld/physiology_tuning.h`
- `core/include/neuralworld/organism.h`
- `core/src/organism.cpp`
- `tests/test_organism.cpp`

> Stage 04.2 extension: `Physiology` also contains `fatigue`/`max_fatigue`;
> `Organism` contains a fixed 4-slot `Inventory` of `ItemId` references.
> Stage 04.3 adds Eat; Stage 04.4 adds Pickup/Drop, `base_carry_mass` and
> pickup/drop action costs; see `STAGE_04_DESIGN.md` and `STAGE_04_4.md`.

## 2. Модель данных

```cpp
struct OrganismId { std::uint32_t slot; std::uint32_t generation; };

enum class MoveDir : std::uint8_t { None, N, NE, E, SE, S, SW, W, NW };

struct Physiology {
    Milli energy;
    Milli max_energy;
    Milli health;
    Milli max_health;
    std::uint64_t age_ticks;
    bool alive;
};

struct Organism {
    OrganismId id;
    BodyId body;
    Physiology phys;
    MoveDir intent; // последняя команда, обработанная Move-фазой
};
```

- `MoveDir`/`intent` — данные; `intent` обновляется Move-фазой (записывается до
  проверки успеха, blocked movement тоже обновляет, `None` сбрасывает).
  Move-фаза полного tick реализована и обновляет intent; при смерти death
  marking сбрасывает intent в `None`.
- Голод не хранится: `hunger_milli(phys)` возвращает `max_energy - energy`
  (0..max_energy).
- Организм не дублирует геометрию тела: только `BodyId`.

## 3. Fixed-point представление

```cpp
using Milli = std::int32_t;
kMilliPerUnit = 1000;          // 1.0 == 1000
kMaxPhysiologyMilli = 1000000; // 1000.0, provisional cap
```

- Единицы: тысячные доли; диапазон `[0, 1 000 000]`.
- Промежуточная арифметика — `int64_t`; результат клампится.
- Округление `milli_mul_div`: усечение к нулю; знаменатель `<= 0` даёт 0.
- `milli_from_whole`/`milli_to_whole` — насыщающее преобразование и усечение.
- `milli_add_sat`/`milli_sub_sat`/`clamp_milli` — насыщение/кламп.
- Floating-point в физиологии не используется.

## 4. PhysiologyTuning (provisional)

Единый агрегат `PhysiologyTuning` в `physiology_tuning.h`; значения по умолчанию
`kDefaultPhysiologyTuning`. Функции физиологии не содержат магических чисел.

| Поле | Единица | Диапазон | Назначение | Гипотеза |
|---|---|---|---|---|
| `default_max_energy` | milli | 1..1 000 000 | предел энергии | задаёт масштаб голодания |
| `default_max_health` | milli | 1..1 000 000 | предел здоровья | задаёт запас урона |
| `initial_energy` | milli | 0..max_energy | стартовая энергия | 80 000 ≈ 8 000 тиков при basal 10 |
| `initial_health` | milli | 1..max_health | стартовое здоровье | полное здоровье |
| `basal_cost_per_tick` | milli/tick | 0..1 000 000 | базовый расход | основной долгосрочный расход |
| `starvation_damage_per_tick` | milli/tick | 0..1 000 000 | урон при нуле энергии | 50/tick убивает полное здоровье за ~2 000 тиков |
| `regeneration_per_tick` | milli/tick | 0..1 000 000 | восстановление при энергии > 0 | медленнее урона голодом |
| `move_cost_per_tick` | milli/tick | 0..1 000 000 | стоимость успешного movement step | оплачивается только при moved=1; blocked/None — нет |

Значения по умолчанию: `100000, 100000, 80000, 100000, 10, 50, 10, 20`.
Extended-поля (Stage 04.2/04.4/04.5): `max_fatigue=100000`, `initial_fatigue=0`,
`fatigue_per_move=100`, `fatigue_per_carried_mass=10`,
`fatigue_recovery_per_tick=10`, `carry_cost_per_mass=10`,
`eat_action_cost=0`, `base_carry_mass=2000`, `pickup_action_cost=5`,
`drop_action_cost=5`, `fatigue_cost_at_max=100`,
`rest_energy_cost_per_tick=10`, `rest_recovery_per_tick=1000`.
Все значения **provisional** и не являются экспериментально подтверждёнными
биологическими константами. Валидация: неотрицательность, `max > 0`,
`max <= kMaxPhysiologyMilli`, `initial_* <= max_*`, `initial_health > 0`,
`base_carry_mass > 0`.

## 5. Физиология: формулы и порядок

`advance_physiology(phys, tuning, activity_cost_milli = 0,
carried_mass_milli = 0, moved = false, resting = false)` для живого организма:

1. `cost = basal_cost_per_tick + max(0, activity_cost_milli)`;
   при `moved` добавляется полный Move-component
   `movement_energy_cost(phys, tuning, carried_mass)`:
   `move_cost_per_tick + carry_cost_per_mass * carried_mass / 1000 +
   fatigue_cost_at_max * fatigue_before / max_fatigue` (integer truncation,
   fatigue_before — до прироста этого tick);
2. `energy = clamp(energy - cost, 0, max_energy)`;
3. `damage = (energy == 0) ? starvation_damage_per_tick : 0`;
   `regen = (energy > 0) ? regeneration_per_tick : 0`;
   `health = clamp(health - damage + regen, 0, max_health)`;
   (регенерация и starvation взаимоисключающие; если энергия стала нулём из-за
   расхода, starvation применяется в этом же тике);
4. fatigue:
   - `moved`: `fatigue += fatigue_per_move +
     milli_mul_div(carried_mass, fatigue_per_carried_mass, kMilliPerUnit)`
     (кламп по max_fatigue);
   - `resting`: `fatigue -= rest_recovery_per_tick` (кламп по 0), **заменяет**
     пассивное восстановление;
   - иначе: `fatigue -= fatigue_recovery_per_tick` (кламп по 0);
5. `age_ticks++` с насыщением на `UINT64_MAX`;
6. если `health == 0`: `alive = false`.

- `activity_cost_milli` — явный параметр action cost. Полный tick передаёт
  `eat_action_cost`/`pickup_action_cost`/`drop_action_cost`/
  `rest_energy_cost_per_tick` при успешном действии и 0 для Move/no-op; Move
  cost (base + carry + fatigue) считается внутри physiology. Неудачные действия
  не начисляют action cost; basal применяется всегда.
- Rest успешен только при `fatigue > 0`; при нулевой fatigue это no-op без
  `rest_energy_cost_per_tick`.
- Load energy/fatigue и fatigue-dependent cost начисляются только при успешном
  Move; Pickup/Drop/Rest не считаются перемещением.
- Отрицательное `activity_cost_milli` трактуется как 0.
- Basal cost списывается каждый living tick.
- Мёртвый организм не обновляется: энергия, здоровье и возраст не меняются.
- Дефолтный idle: `initial_energy=80000`, `basal=10/tick` → энергия 0 на тике
  8000; starvation 50/tick применяется уже на тике 8000. При
  `initial_health=100000` смерть наступает на тике 9999 (2000 применений урона,
  первое совпадает с тиком истощения).
- `apply_damage(phys, amount)` уменьшает здоровье с клампом; `amount <= 0`
  игнорируется; при нуле здоровья — логическая смерть.
- Полный tick выполняет Death marking и Removal после Physiology; физическое
  тело удаляется в Removal, intent мёртвого сбрасывается в `None`.

## 6. Жизненный цикл

- Смерть — логическое состояние (`alive = false`), не удаление тела.
- Инициализация: `initialize_organism` создаёт живого организма с `age=0`,
  заданными начальными значениями и валидной физиологией.
- Инвариант: живой организм имеет `health > 0`; мёртвый — `health == 0`.
- Мёртвый не чувствует, не движется и не тратит энергию (обновления
  прекращаются).
- Removal-фаза полного `Simulation::tick()` (Stage 02.6d) удаляет тело через
  World и освобождает слот организма.
- Stage 04 transitional death handling: carried items умершего возвращаются на
  землю до освобождения слота. Порядок детерминирован: тело освобождается без
  промежуточной стабилизации, затем каждый предмет (ascending inventory slot)
  кладётся в старый footprint row-major или в кольцо `N, NE, E, SE, S, SW, W,
  NW`; если свободной клетки нет, предмет удаляется по явному правилу Stage 04.
  Затем выполняется один `stabilize()`. Полноценное распределение inventory
  умершего — Stage 04.5.

## 7. Детерминизм и MCU

- Только целочисленные операции; no RNG, no environment, no sensors.
- Одинаковые входные данные и последовательность обновлений дают одинаковый
  результат (проверено GCC/Clang).
- Фиксированный размер структур, без аллокаций, указателей и исключений.
- `organism.o`: C6 — 4 132 B, S3 — 4 904 B (compile-only).

## 8. Тестовое покрытие

25 новых тестов (`tests/test_organism.cpp`), включая 4 регрессионных теста
после аудита формул:

- Milli: масштаб, преобразования, клампы, насыщение сложения/вычитания,
  усечение умножения/деления, int64-промежутки, невалидный знаменатель.
- Tuning: валидность значений по умолчанию и отказ при некорректных полях.
- Инициализация организма: поля, идентификаторы, BodyId, границы, отказ при
  невалидном tuning.
- Физиология: расход, activity cost, клампы, голодание/смерть, регенерация,
  мёртвое состояние, насыщение возраста, детерминизм, инварианты,
  неизменность идентификаторов, производный голод.
- Пост-аудит регрессии: regen не увеличивает энергию; положительная энергия не
  снижает здоровье; activity cost больше энергии вызывает starvation в том же
  тике; starvation_damage=0 не уменьшает здоровье.

## 9. Состояние после Stage 02.6d

Реализованы Simulation/реестр/спавн (02.3), Sensors (02.4a), Controller
interface (02.4b), movement helper (02.5b) и полный tick (02.6d):
Sense → Decide → Move → Physiology → Death marking → Removal → tick counter.
Движение оплачивается только при успешном `moved`; blocked/None — нет. Смерть
при health=0, intent сбрасывается, тело удаляется после всех physiology
обновлений. RNG/шум/нейросети/генетика/размножение/среда не реализованы.
`World` physics не изменялась.

## 10. Состояние после Stage 04.5

- Fatigue растёт только от успешного Move (`fatigue_per_move` + carried mass) и
  увеличивает стоимость следующего успешного Move через `fatigue_cost_at_max`.
- Active Rest (`ActionKind::Rest`) при `fatigue > 0` восстанавливает
  `rest_recovery_per_tick`, платит `rest_energy_cost_per_tick` сверх basal и
  заменяет пассивное `fatigue_recovery_per_tick`; при `fatigue == 0` — no-op.
- Food Decay (`freshness = max(0, freshness - decay_per_tick)`) выполняется в
  Simulation после interactions, до physiology; ground и carried Food
  обрабатываются одинаково.
- Starvation/regeneration/age/death и Death Inventory не изменены.
- Новые расчётные helper'ы (`carry_energy_cost`, `fatigue_energy_cost`,
  `movement_energy_cost`) используются и Core physiology, и PC Viewer.
