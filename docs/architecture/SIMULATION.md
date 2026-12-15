# NeuralWorld — Simulation, Registry, Spawning and Full Tick (Stage 02.3 + 02.6d + 04.3)

Версия: 1.3 (Stage 04.3 interaction subset).
Документ описывает `nw::Simulation`: владение World, fixed-capacity реестр
организмов, cave-first spawning, атомарность группы, state hashing и полный
публичный `tick(Controller&)`. Sensors/Controller/movement реализованы ранее;
RNG, шум, нейросети и среда отсутствуют.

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
    static Status create(const Config& config, const PhysiologyTuning& tuning,
                         Simulation& out);

    const World& world() const;
    const PhysiologyTuning& physiology_tuning() const;
    std::uint64_t tick_count() const;
    std::size_t organism_count() const;
    const Organism* organism(OrganismId id) const;

    Status spawn_in_cave(const Physiology& initial, OrganismId& out);
    Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                               OrganismId* out_ids, std::size_t out_capacity);
    Status remove_organism(OrganismId id);
    Status tick(Controller& controller);

    std::uint64_t state_hash() const;
};
```

`create(config,out)` использует `kDefaultPhysiologyTuning`; overload с
`PhysiologyTuning` валидирует tuning и сохраняет точную копию. При ошибке `out`
остаётся невалидным (`world().width() == 0`, 0 организмов, `tick_count()==0`).
`spawn_*` по-прежнему принимает готовую `Physiology` и не перезаписывает её
параметрами tuning. `tick_count_` увеличивается на 1 после каждого успешного
полного tick (saturating на `UINT64_MAX`); failed tick не увеличивает.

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

`remove_organism(id)` (public и tick removal используют один путь):
1. Валидировать `OrganismId`; stale/invalid → `InvalidArgument`, без изменений.
2. Проверить `organism.body`; stale body → `InvalidArgument`, без изменений.
3. `World::remove_body_deferred(organism.body)` — тело освобождается **без**
   промежуточной стабилизации, чтобы старый footprint оставался доступен для
   раскладки предметов.
4. Обработать carried Inventory (Stage 04 transitional death handling, см.
   `STAGE_04_DESIGN.md` §5.1): обход ascending inventory slot; для каждого
   `ItemId` поиск клетки в фиксированном порядке — старый 3×3 footprint
   row-major, затем кольцо `N, NE, E, SE, S, SW, W, NW`. Клетка должна быть
   `Empty`, без Soil, тела и другого ground item. `World::place_item` возвращает
   тот же `ItemId`/`ItemValue` на землю. Если свободной клетки нет — предмет
   удаляется из item registry; это явное документированное правило Stage 04, а не
   скрытая потеря.
5. Один `World::stabilize()` после удаления тела и раскладки предметов.
6. Слот → `Free`, payload очищается, generation не меняется.

Публичный `Simulation::remove_item(id)` **не** удаляет carried item: это
нарушило бы global ownership invariant (stale ссылка в Inventory). Такой вызов
возвращает `InvalidArgument` без изменения состояния; удалять carried item можно
только через Drop/Eat (Inventory) путь. Ground item удаляется как раньше.

## 6.1. Полный tick

```cpp
Status tick(Controller& controller);
```

> Stage 04.5 extension: after all interactions and deferred stabilization the
> Food Decay phase runs once, then physiology applies fatigue-dependent Move
> cost and Active Rest recovery. Rest is a full `ActionKind::Rest` action, not a
> no-op. See `STAGE_04_5.md`.

Controller инъектируется на каждый tick, не хранится в Simulation, не получает
World/Simulation и должен быть детерминированным и `noexcept`. Все Sensors и
все решения собираются до первого Move.

Точный порядок:
1. **Preflight validation** (read-only, все Active, включая мёртвых): id
   slot/generation, `physiology_is_valid`, существующее тело, тело 3×3.
2. **Sense**: `gather_sensors` для всех Active living до первого Controller.
3. **Decide**: `controller.decide(sensors[slot], organism)` для всех Active
   living, ascending slot; `present[slot]=1`.
4. **ActionCommand validation** после Decide и до первой мутации.
5. **Move**: `move_phase(commands, present, moved)` с полной validation.
6. **Interaction**: Eat/Pickup/Drop/Rest ascending slot; первый успешный
   организм получает предмет/клетку, последующие видят изменённое состояние и
   no-op. Pickup: ground → carried в существующий Inventory. Drop: первый
   занятый Inventory slot → соседняя клетка. Rest не трогает мир и при
   `fatigue > 0` помечает успешный Rest; при `fatigue == 0` — no-op.
   Deferred removal + один `stabilize` при изменении ground occupancy.
7. **Food Decay**: ровно один шаг для каждого активного Food — ground ascending
   world item slot, затем carried ascending organism slot и inventory order.
   `freshness = max(0, freshness - decay_per_tick)`; Material не меняется;
   полностью съеденные предметы уже удалены и пропускаются.
8. **Gravity** (Stage 06.2-F2): после Flora Update и её stabilization, до
   Physiology. Для всех Active living организмов; фиксированный stack-массив
   ≤ `kMaxOrganisms`, порядок — `body.y` по убыванию, при равенстве persistent
   slot по возрастанию (insertion sort, без heap). Позиции для сортировки
   фиксируются на старте фазы; для каждого организма по актуальной occupancy
   проверяется `Body{x, y+1, 3, 3}` через `World::can_place_body(..., self)`.
   Если размещение разрешено — `World::move_body` ровно на одну клетку вниз
   (включая штатный `World::stabilize()`), иначе организм остаётся на месте.
   Максимум 1 клетка за tick; Soil/другое тело/Item/Plant overlay/границы мира
   блокируют; нет удаления/перемещения объектов гравитацией, скольжения,
   частичного спуска, velocity/acceleration, FP, RNG или wall-clock. Гравитация
   не меняет энергию, fatigue, physiology, intent, `ActionCommand` и
   `ActionExecutionDiagnostics`. Мёртвые на старте tick пропускаются;
   организм, умирающий в Physiology, может упасть на 1 клетку до Removal.
9. **Physiology**: для Active living ascending slot:
   basal + (`move_energy_cost` при moved: move + carry + fatigue) +
   (`eat/pickup/drop_action_cost` или `rest_energy_cost_per_tick` при успешном
   действии); fatigue: moved → increase, successful Rest → decrease на
   `rest_recovery_per_tick`, иначе passive `fatigue_recovery_per_tick`;
   `advance_physiology(phys, tuning_, activity_cost, carried_mass, moved,
   resting)`.
10. **Death marking**: для Active `!alive` → `intent = None`; удаления нет.
11. **Removal**: для Active `!alive` ascending slot — `remove_organism(id)`.
   Carried items умершего возвращаются на землю детерминированно (см. §6) до
   освобождения слота; предметы без свободной клетки удаляются по явному правилу
   Stage 04. После Removal global ownership invariant снова выполняется, поэтому
   следующий tick проходит.
12. **Tick counter**: increment с насыщением на `UINT64_MAX`.

- Basal cost списывается каждый living tick. Movement cost — только за
  фактический успешный шаг (`moved[slot]=1`); blocked и None не оплачиваются.
  Movement cost включает move base, carried-mass cost и fatigue-dependent
  component, рассчитанный по fatigue до прироста этого tick.
- Action cost Pickup/Drop/Eat/Rest — только за успешное действие; no-op не
  оплачивается. Load energy/fatigue — только за успешный Move.
- Dead-at-start валидируются preflight, но не Sense/Decide/Move/Physiology;
  удаляются в Removal. Их carried Food всё равно один раз портится в Decay-фазе
  (пока organism slot Active), затем возвращается на землю с уменьшенной
  freshness.
- Все живые завершают Physiology до первого Removal; несколько смертей
  удаляются ascending slot.
- Staging (локальные fixed arrays): `Sensors[32]` 2048 B, `ActionCommand[32]`
  32 B, `present[32]` 32 B, `moved[32]` 32 B, `ate/picked/dropped[32]` 96 B,
  Gravity entries ≤32 — ~2240 B (плюс fixed Gravity array). Динамики/FP/RNG/
  unordered/pointer-order нет.
- Gravity не сериализуется и не добавляет persistent state; позиции тел уже
  входят в World/organism hash. Read-only результат последней Gravity phase
  доступен через non-serialized `Simulation::last_gravity_diagnostics(OrganismId)`
  и не является `ActionCommand`/`ActionExecutionDiagnostics`; в Snapshot v3 и
  hash он не входит. Формула `supported` не изменена (только Soil/OOB).
- Failure/atomicity: preflight/Sense — без мутаций, Controller не вызван;
  invalid MoveDir — Controller уже вызван, но Simulation не изменена; Move
  unexpected failure — возможны частичные moves/intents; Removal failure —
  возможны частичные removals; rollback нет. Failed tick не инкрементирует
  counter. После частичного invariant failure caller должен остановить run.
- Blocked — не ошибка.
- Controller state не хэшируется/не откатывается; replay требует одинаковой
  Simulation, tuning, последовательности и детерминированного Controller.

## 7. State hash

`Simulation::state_hash()` — FNV-1a 64, явные поля, фиксированный порядок:
1. 8 байт `World::state_hash()` (cave, клетки, body registry).
2. `tick_count_` (u64, little-endian).
3. Восемь базовых полей tuning по порядку: `default_max_energy`,
   `default_max_health`, `initial_energy`, `initial_health`,
   `basal_cost_per_tick`, `starvation_damage_per_tick`,
   `regeneration_per_tick`, `move_cost_per_tick` (каждое как u32); затем
   extended-поля `max_fatigue`, `initial_fatigue`, `fatigue_per_move`,
   `fatigue_per_carried_mass`, `fatigue_recovery_per_tick`,
   `carry_cost_per_mass`, `eat_action_cost`, `base_carry_mass`,
   `pickup_action_cost`, `drop_action_cost`, `fatigue_cost_at_max`,
   `rest_energy_cost_per_tick`, `rest_recovery_per_tick`.
4. Для каждого слота ascending: `state` (u8), `generation` (u32).
   (Gravity не имеет отдельных полей состояния; новые координаты тела и
   `World::state_hash()` уже хэшируются через World/организм.)
5. Для Active: `organism.id.slot`, `id.generation`, `body.slot`,
   `body.generation`, `phys.energy/max_energy/health/max_health`, `age_ticks`
   (u64), `alive` (u8), `intent` (u8).
6. Free/Retired: payload не хэшируется; payload обнулён при освобождении/retire.

Нет padding, указателей, raw memory. RNG в Simulation пока отсутствует и не
хэшируется. Связь `BodyId` встречается и в World-хэше, и в organism-хэше —
намеренно. `active_organisms_` не хэшируется отдельно.

## 8. Что не реализовано

Eat, Pickup, Drop, Rest, fixed Inventory, грузоподъёмность, load costs, Food
Decay, fatigue-dependent Move cost и Gravity организмов (Stage 06.2-F2)
реализованы. Death handling возвращает carried items умершего на землю
(transitional Stage 04).
Не реализованы: RNG/шум сенсоров, обучение, генетика, размножение, среда,
полноценное распределение inventory умершего (Stage 04.5) и Snapshot v2 (Stage
04.6). Полный tick, Sense/Decide, физиология, death marking и removal
реализованы; Controller не хранится. Детали движения —
[`MOVEMENT.md`](MOVEMENT.md), контроллера — [`CONTROLLER.md`](CONTROLLER.md),
физиологии — [`ORGANISM_PHYSIOLOGY.md`](ORGANISM_PHYSIOLOGY.md), предметов и
переноски — [`STAGE_04_4.md`](../stages/STAGE_04_4.md), порчи/fatigue/Rest —
[`STAGE_04_5.md`](../stages/STAGE_04_5.md). RNG state не хэшируется
(поля RNG нет).

## 9. Ошибки и MCU

- `CapacityExhausted` — organism capacity.
- `PlacementFailed` — недостаточно cave-позиций.
- `InvalidArgument` — неинициализированная Simulation, невалидный/мёртвый
  initial, stale `OrganismId`, слишком маленький output buffer.
- Fixed-size структуры, отсутствие исключений/RTTI/FP/ОС-зависимостей,
  детерминированный slot order.
- `simulation.o` compile-only (after Stage 02.6d): C6 — 20 928 B, S3 — 25 204 B.
- Staging RAM (локальные arrays): ~2144 B; это оценка, не stack watermark MCU.
