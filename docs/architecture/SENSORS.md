# NeuralWorld — Sensors (Stage 02.4a + Stage 04.3 extension)

Версия: 1.1 (Stage 04.3 schema v2 extension).
Документ описывает сенсорную подсистему: `Sensors`, `gather_sensors`,
геометрию проб, семантику и ограничения. Controller и полный tick
реализованы в последующих этапах; Sensors используется в Sense-фазе tick.

## 1. Область и зависимости

- `core/include/neuralworld/sensors.h` — `Sensors`, `kSensorDirections`,
  `gather_sensors`.
- `core/src/sensors.cpp` — реализация (включает `world.h`).
- `sensors.h` forward-объявляет `World` и включает только `organism.h`
  (типы `MoveDir`, `Organism`, `Milli`). Production-API World/Organism не
  менялся.
- `gather_sensors` — чистая read-only функция: без аллокаций, без FP, без RNG,
  без шума и без мутаций World/Organism/Simulation.

```cpp
bool gather_sensors(
    const World& world, const Organism& self, Sensors& out,
    const PhysiologyTuning& tuning = kDefaultPhysiologyTuning);
```

При ошибке `out = Sensors{}` и возвращается `false`. `tuning` используется
только для `max_carry_mass`; Simulation передаёт свой актуальный tuning.

## 1.1 Stage 04.3/04.4 extension

`Sensors` дополнен фиксированными item/fatigue/load полями:

```cpp
std::array<std::uint8_t, 8> item_present;
std::array<std::uint8_t, 8> item_is_food;
std::array<std::uint8_t, 8> item_freshness; // normalized 0..255
Milli fatigue;
Milli max_fatigue;
Milli carried_mass;
Milli max_carry_mass; // Stage 04.4: tuning.base_carry_mass
std::uint8_t carried_items;
```

- item probes use the unchanged 8-direction geometry;
- only ground items are visible; carried items are not in directional probes;
- `item_is_food` uses `ItemCategory::Food`;
- freshness normalization uses integer math;
- carried mass is computed from `Organism.inventory` ItemId references and
  World item values with an overflow-safe `quantity * unit_mass` check;
- `carried_mass` and `max_carry_mass` feed neural input 37 as a real load
  ratio (previously `max_carry_mass` was 0 before Stage 04.4);
- `gather_sensors` remains read-only, allocation-free and RNG/FP-free.

Input channels v2 mapping is documented in `STAGE_04_DESIGN.md` §4.2.

## 2. Sensors

```cpp
struct Sensors {
    std::array<std::int8_t, 8> terrain{};         // -1 OOB, 0 Empty, 1 Soil
    std::array<std::uint8_t, 8> neighbour_body{}; // 1 если чужое тело в пробе
    std::int32_t body_x = 0;
    std::int32_t body_y = 0;
    std::uint8_t supported = 0;
    MoveDir last_intent = MoveDir::None;
    Milli energy = 0, max_energy = 0;
    Milli health = 0, max_health = 0;
    std::uint64_t age_ticks = 0;
    std::uint8_t alive = 0;
};
```

Порядок индексов задан явно:

```cpp
inline constexpr std::array<MoveDir, 8> kSensorDirections = {
    MoveDir::N, MoveDir::NE, MoveDir::E, MoveDir::SE,
    MoveDir::S, MoveDir::SW, MoveDir::W, MoveDir::NW,
};
```

Числовые значения `MoveDir` не используются как индексы.

## 3. Геометрия проб

Тело обязано быть ровно 3×3; top-left `(bx, by)`, центр `(bx+1, by+1)`.
Проба: `center + 2 * direction`.

| Dir | (dx,dy) | probe |
|---|---|---|
| N  | (0,-1) | `(bx+1, by-1)` |
| NE | (1,-1) | `(bx+3, by-1)` |
| E  | (1,0)  | `(bx+3, by+1)` |
| SE | (1,1)  | `(bx+3, by+3)` |
| S  | (0,1)  | `(bx+1, by+3)` |
| SW | (-1,1) | `(bx-1, by+3)` |
| W  | (-1,0) | `(bx-1, by+1)` |
| NW | (-1,-1)| `(bx-1, by-1)` |

Все четыре диагональные пробы лежат вне footprint; кардинальные берут
центральную клетку соответствующей стороны.

## 4. Семантика

- `terrain`: вне мира → `-1`; иначе `Soil → 1`, `Empty → 0`. Клетка, занятая
  телом, остаётся `Empty` (тела хранятся отдельно), поэтому terrain = 0.
- `neighbour_body`: в пределах мира `body_at(px,py)`; `1`, если найдено тело с
  отличающимся `BodyId` (сравниваются slot и generation). Иначе `0`; для OOB
  всегда `0`. Собственное тело не считается соседом.
- `supported`: все три клетки `(bx,by+3)`, `(bx+1,by+3)`, `(bx+2,by+3)`
  удовлетворяют `World::is_solid` (Soil или OOB). Тела опорой **не** являются.
- `body_x/body_y`: top-left из `World::body(self.body)`.
- `last_intent`: `Organism::intent` от предыдущей Move-фазы (Sense выполняется
  до Decide/Move); при spawn — `None`.
- Интероцепция: energy/max_energy/health/max_health/age_ticks/alive; `alive`
  ровно 0/1.
- Мёртвые организмы допустимы, пока BodyId зарегистрирован; возвращается
  `alive = 0`.

## 5. Ошибки

`gather_sensors` возвращает `false` и обнуляет `out`, если:

- `self.body` недействителен/устарел в переданном World (`World::body` →
  `nullptr`);
- тело не ровно 3×3.

`self.id` не валидируется — функция работает с переданным `Organism` и
проверяет только `BodyId`.

## 6. Читаемость и детерминизм

- Все используемые методы World — `const`; функция не меняет World/Organism/
  Simulation и не потребляет RNG (RNG в текущей Simulation отсутствует).
- `Sensors` не хранит указатели и не зависит от адресов памяти. Внутри
  `gather_sensors` временно используется `const Body*` из `World::body()`, но он
  не сохраняется в результате и не влияет на значения. Нет `unordered`-
  контейнеров и адресной зависимости.
- Порядок направлений фиксирован; повторные вызовы дают идентичные значения.
- Порядок вычислений по организмам задаёт вызывающий код; на уровне отдельного
  организма sensing независим.
- `World::state_hash()` и `Simulation::state_hash()` после sensing неизменны.

## 7. Ограничения

- Жёсткая предпосылка тела 3×3; другие размеры отклоняются.
- `neighbour_body` — точечная проба, не площадь и не идентичность.
- Ambient temperature/humidity отсутствуют (Stage 05).
- Шум сенсоров не реализован; sensing строго noise-free.
- `body_at` сканирует до `kMaxBodies` слотов на пробу (8 проб на организм);
  детерминированно, без аллокаций. Оптимизация не выполнялась.
- `supported` не учитывает тела как опору.

## 8. Тестовая инфраструктура

`tests/world_test_access.h` — общий test-only `WorldTestAccess`:
- `set_cell(World&,x,y,CellType)` — в границах, без production-API;
- `set_generation(...)` — для generation-wrap тестов.
Заголовок включён в `test_world.cpp` и `test_sensors.cpp`; дублирования класса
нет. Production-код не менялся.
