# NeuralWorld — Simulation, Organism Registry and Spawning (Stage 02.3)

Версия: 1.0 (реализовано).
Документ описывает `nw::Simulation`: владение World, fixed-capacity реестр
организмов, cave-first spawning, атомарность группы и state hashing.
Публичный tick, Sense/Decide integration, Controller invocation, физиология-
апдейты и смерть не реализованы. Sensors (02.4a), Controller interface (02.4b)
и private movement helper (02.5b) реализованы отдельно.

## 1. Владение и слои

- `Simulation` владеет `World` по значению и реестром организмов
  фиксированной ёмкости.
- Наружу доступен только `const World&`; mutable-доступа нет, поэтому внешний
  код не может обойти инварианты.
- `Organism` не владеет и не вызывает World; он хранит только `BodyId` по
  значению.
- Simulation — единственный мост между физическим и биологическим состоянием.

```cpp
class Simulation {
public:
    Simulation() = default; // невалидна до create()
    static Status create(const Config& config, Simulation& out);

    const World& world() const;
    std::size_t organism_count() const;
    const Organism* organism(OrganismId id) const;

    Status spawn_in_cave(const Physiology& initial, OrganismId& out);
    Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                               OrganismId* out_ids, std::size_t out_capacity);
    Status remove_organism(OrganismId id);

    std::uint64_t state_hash() const;
};
```

`create` создаёт World из `Config`; при ошибке `out` остаётся невалидным
(`world().width() == 0`, 0 организмов). Биологический tuning не хранится:
`spawn_*` принимает готовую `Physiology` от вызывающего кода.

## 2. Ёмкости

- `kMaxOrganisms = 32` — биологический реестр (`limits.h`).
- `kMaxBodies = 64` — физический реестр World.
- `static_assert(kMaxOrganisms <= kMaxBodies)`.
- Реестр организмов — `std::array<OrganismSlot, kMaxOrganisms>`; аллокаций в
  spawn/remove/hash нет.
- World по-прежнему владеет 64 body-слотами; клетки World аллоцируются при
  создании (Stage 01), это не относится к registry-операциям Simulation.

## 3. Реестр организмов

Состояния слота: `Free`, `Active`, `Retired`.

- generation начинается с 0; активный слот получает generation ≥ 1.
- выдача — first-fit по возрастанию slot.
- при reuse generation увеличивается; старый `OrganismId` становится stale.
- `generation == UINT32_MAX` при следующей выдаче переводит слот в `Retired`
  навсегда; retired-слоты не используются.
- `remove_organism` переводит слот в `Free`, не меняя generation; payload
  (`Organism`) обнуляется.
- Любая операция с `OrganismId` проверяет slot и generation. Stale/invalid ID
  отклоняется без изменения состояния.
- Итерация и хэширование — по возрастанию slot.
- Исчерпание ёмкости — `CapacityExhausted`.
- `OrganismId` пока без `is_valid`; неактивный ID в тестах — нулевые поля.

Инварианты:
1. Активный слот: `organism.id == {slot, generation}`.
2. `organism.body` указывает на активное тело World.
3. Тело, созданное Simulation, принадлежит ровно одному организму.
4. Нет orphan-тел и утечек слотов.

## 4. Cave-first спавн

- `World::CellRect` и `World::start_cave()` добавлены как additive API.
  `start_cave_` сохраняется при генерации и клампится к границам мира; генерация
  и физика не изменены.
- `World::state_hash()` теперь включает `start_cave_` (x, y, width, height).
  Значения World-хэшей изменились — ожидаемо.
- Поиск только внутри cave: `x ∈ [C.x, C.x+C.width-3]`,
  `y ∈ [C.y, C.y+C.height-3]`, row-major (y↑, x↑).
- Для каждого кандидата: `World::can_place_body({x,y,3,3})` + проверка
  непересечения с уже принятыми кандидатами (int64).
- Полный footprint 3×3; без рандома; без fallback вне пещеры.
- Если мест меньше `count` — `PlacementFailed`.
- Начальная Physiology валидируется: `physiology_is_valid(initial)` и
  `initial.alive == true`.

## 5. Атомарное создание группы

Preflight (без мутаций):
1. Simulation инициализирована.
2. Для `count > 0`: `out_ids != nullptr` и `out_capacity >= count`.
3. `physiology_is_valid(initial) && initial.alive`.
4. `count <= kMaxOrganisms`; число usable Free-слотов (generation != UINT32_MAX)
   ≥ count. Иначе `CapacityExhausted`.
5. Набрать `count` непересекающихся cave-позиций. Иначе `PlacementFailed`.

После успешного preflight тела и организмы регистрируются в детерминированном
порядке. Мутации после preflight не могут отказать при текущей архитектуре:
позиции проверены, organism capacity проверена, body capacity структурно
достаточна (`kMaxOrganisms ≤ kMaxBodies`, Simulation — единственный создатель
тел, mutable World нет).

- При ошибке preflight: без изменений World, реестра, generation и без записи
  ID в буфер.
- ID пишутся во временный `std::array<OrganismId, kMaxOrganisms>` и копируются в
  `out_ids` только после полного успеха → частичные ID не выставляются.
- `count == 0` на инициализированной Simulation — успех без изменений.
- Буфер вызывающего; динамической памяти нет. Preflight-массив позиций —
  32×`Body` на стеке.
- Body capacity exhaustion не обрабатывается отдельно: она недостижима
  (см. выше); API/тест-шва для неё нет.

## 6. Удаление

`remove_organism(id)`:
1. Валидировать `OrganismId`; stale/invalid → `InvalidArgument`, без изменений.
2. `World::remove_body(organism.body)` (запускает стабилизацию грунта).
3. Если World-удаление не удалось — слот организма **не** освобождается.
4. Иначе слот → `Free`, payload очищается, generation не меняется.

## 7. State hash

`Simulation::state_hash()` — FNV-1a 64, явные поля, ascending slot:
1. 8 байт `World::state_hash()` (включает cave, клетки, body registry).
2. Для каждого слота: `state` (u8), `generation` (u32).
3. Для Active: `organism.id.slot`, `id.generation`, `body.slot`,
   `body.generation`, `phys.energy/max_energy/health/max_health`, `age_ticks`
   (u64), `alive` (u8), `intent` (u8).
4. Free/Retired: payload не хэшируется; payload обнулён при освобождении/retire.

Нет padding, указателей, raw memory. Нет tick/RNG. Связь `BodyId` встречается и
в World-хэше (физическое тело), и в organism-хэше (ассоциация) — это намеренно.
`active_organisms_` не хэшируется отдельно: он выводится из состояний слотов.

## 8. Что не реализовано

Публичный `tick()`, Sense/Decide integration, вызов Controller из Simulation,
физиология-апдейты, смерть/удаление по здоровью, среда, нейросети. Sensors,
Controller interface и private `move_phase` реализованы отдельно; `move_phase`
применяет уже подготовленные команды и не является tick. Детали движения —
[`MOVEMENT.md`](MOVEMENT.md). `spawn` создаёт организмы с заданной вызывающим
кодом Physiology.

## 9. Ошибки и MCU

- `CapacityExhausted` — organism capacity.
- `PlacementFailed` — недостаточно cave-позиций.
- `InvalidArgument` — неинициализированная Simulation, невалидный/мёртвый
  initial, stale `OrganismId`, слишком маленький output buffer.
- Fixed-size структуры, отсутствие исключений/RTTI/FP/ОС-зависимостей,
  детерминированный slot order.
- `simulation.o` compile-only (after Stage 02.5b): C6 — 14 164 B, S3 — 15 328 B.
