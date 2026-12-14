# NeuralWorld — Stage 05-B / Phase 1.2.4.2
# WORLD + ITEMS Implementation Planning & Core Audit

Дата аудита: 2026-12-14  
Режим: implementation / hardening / evidence (awaiting owner acceptance)  
Owner decisions C1–C6: **APPROVED** (см. §14)  
Реализация: **завершена (1.2.4.2.1–1.2.4.2.4), ожидает приёмки владельцем**  
Snapshot binary contract: **не изменялся**  
Git commit: **не создавался**

---

## 1. Git baseline

### 1.1 Branch и HEAD

```text
branch: main
HEAD:   227927de51aed733c321db2489b7c497c473273f
```

### 1.2 Исходный `git status --short`

```text
 M core/CMakeLists.txt
 M core/include/neuralworld/environment_tuning.h
 M core/include/neuralworld/organism.h
 M core/include/neuralworld/sensors.h
 M core/include/neuralworld/simulation.h
 M core/include/neuralworld/simulation_session.h
 M core/include/neuralworld/snapshot.h
 M core/include/neuralworld/world.h
 M core/src/neural_io.cpp
 M core/src/sensors.cpp
 M core/src/simulation.cpp
 M core/src/simulation_session.cpp
 M core/src/snapshot.cpp
 M core/src/world.cpp
 M desktop/src/desktop_main.cpp
 M desktop/src/sim_runner.cpp
 M desktop/src/sim_runner.h
 M desktop/src/world_view.cpp
 M desktop/src/world_view.h
 M desktop/tests/test_sim_runner.cpp
 M docs/PROJECT_ROADMAP.md
 M docs/architecture/DESKTOP_WORLD_VIEWER.md
 M docs/stages/README.md
 M docs/stages/STAGE_05_DESIGN.md
 M tests/CMakeLists.txt
 M tests/simulation_test_access.h
 M tests/snapshot_v2_layout.h
 M tests/test_snapshot.cpp
 M tests/test_snapshot_replay.cpp
 M tests/test_snapshot_restore.cpp
 M tests/world_test_access.h
?? core/src/environment.cpp
?? evidence/stage-05-b/
?? tests/test_environment.cpp
?? tests/test_plant_eat.cpp
?? tests/test_plant_growth.cpp
?? tests/test_plant_registry.cpp
?? tests/test_plant_sensors.cpp
?? tests/test_snapshot_v3.cpp
```

Эти изменения существовали до аудита и не перезаписывались.  
Единственный созданный в рамках аудита файл — этот документ.

### 1.3 Текущая тестовая база

```text
605 Core tests passed
Phase 1.2.4.1 container tests: 6
Historical NWS2 tests: сохраняются
```

Phase 1.2.4.1 разрешена и принята владельцем. Phase 1.2.4.2 реализована
через 1.2.4.2.1–1.2.4.2.4 и находится на рассмотрении владельца
(implementation complete / awaiting owner acceptance).

---

## 2. Границы задачи и зафиксированные ограничения

В рамках этого документа:

- не реализуются WORLD/ITEMS serializer, parser или restore;
- не добавляются публичные v3 writer/restore API;
- не изменяются `World`, `Item`, `ItemRegistry`, `CellType`, `ItemValue`
  или их семантика;
- не изменяются NWS3 header/directory/footer, section IDs, sizes, order,
  offsets, CRC algorithm или flags;
- не реализуются PLANTS, SIMULATION, CONTROLLER и FUNGI;
- не изменяется `state_hash_v3`;
- не изменяется Desktop UI;
- не выполняется commit.

Ранее обнаруженные противоречия C1–C6 зафиксированы и утверждены владельцем
(owner decisions sync); точные решения — в §14. Реализация Phase 1.2.4.2
(1.2.4.2.1–1.2.4.2.4) завершена и ожидает приёмки владельцем; этот документ
сохраняет исходный план и дополняется фактическими статусами в §13.

### 2.1 Owner decisions status

```text
C1 ItemKind            APPROVED
C2 Cave                APPROVED
C3 Cross-section       APPROVED
C4 Heap/staging        APPROVED
C5 Error mapping       APPROVED
C6 Future Item design  APPROVED
```

---

## 3. Текущая архитектура WORLD

### 3.1 Фактические типы

Файлы: `core/include/neuralworld/world.h`,
`core/include/neuralworld/body_id.h`, `core/src/world.cpp`.

```cpp
enum class CellType : std::uint8_t {
    Empty = 0,
    Soil = 1,
};

struct Body {
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
};
```

`World::BodyId` — `nw::BodyId`:

```cpp
struct BodyId {
    static constexpr std::uint32_t kInvalidSlot = 0xFFFFFFFFu;
    std::uint32_t slot = kInvalidSlot;
    std::uint32_t generation = 0;
};
```

`World::CellRect`:

```cpp
struct CellRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};
```

Внутренний slot state:

```cpp
enum class SlotState : std::uint8_t {
    Free = 0,
    Active = 1,
    Retired = 2,
};
```

### 3.2 Фактическое хранение World

| Member | Actual type | Persistent state | Serialize | Derived / notes |
|---|---|---:|---:|---|
| `width_` | `std::uint32_t` | да | нет; в NWS3 Header | Восстанавливается из Header |
| `height_` | `std::uint32_t` | да | нет; в NWS3 Header | Восстанавливается из Header |
| `cells_` | `std::vector<CellType>` | да | да, WORLD | Ровно `cell_count` байт |
| `overlay_` | `std::vector<std::uint16_t>` | нет | нет | Derived plant occupancy cache; rebuild из PLANTS |
| `overlay_scratch_` | `std::vector<std::uint16_t>` | нет | нет | Runtime-only staging/rebuild scratch |
| `body_slots_` | `std::array<BodySlot, kMaxBodies>` | да | да, WORLD | 64 slots |
| `item_slots_` | `std::array<ItemSlot, kMaxItems>` | да | да, ITEMS | 256 slots |
| `active_bodies_` | `std::uint32_t` | да | да, WORLD | Должен совпадать с числом Active body slots |
| `active_items_` | `std::uint32_t` | да | да, ITEMS | Должен совпадать с числом Active item slots |
| `start_cave_` | `CellRect` | да | да, WORLD | Используется spawn logic; не является overlay |

`BodySlot`:

```cpp
struct BodySlot {
    Body body{};
    std::uint32_t generation = 0;
    SlotState state = SlotState::Free;
};
```

`ItemSlot`:

```cpp
struct ItemSlot {
    Item item{};
    std::uint32_t generation = 0;
    SlotState state = SlotState::Free;
    bool carried = false;
};
```

### 3.3 Инициализация и очистка

`World` default constructor обнуляет размеры, count-поля и cave.  
`World::create`:

1. проверяет `width > 0`, `height > 0`, `(u64)width * height <= kMaxWorldCells`;
2. выставляет `width_`, `height_`;
3. выделяет `overlay_` и `overlay_scratch_` размером `cell_count` со
   значением `0xFFFF`;
4. `generate()` заполняет базовый мир Soil, вырезает start cave и pockets;
5. выполняет начальный `stabilize()`;
6. перемещает готовый `World` в `out`.

`Simulation::create` создаёт World через `World::create` и затем хранит
`seed_` и `tick_count_`. Snapshot restore не должен вызывать `generate()`:
восстановленное состояние берётся из секций.

`World` не имеет отдельного “clear” метода. Замена состояния выполняется:
- target session swap в Snapshot v2;
- для будущего NWS3 — staging session + atomic swap.

`overlay_` и `overlay_scratch_` — derived/runtime-only. В v3 они не
сериализуются. После PLANTS overlay обязан быть пересобран.

### 3.4 Occupancy, stabilization и World call sites

| Операция | Что проверяет | Влияние на WORLD payload |
|---|---|---|
| `cell/is_empty/is_solid` | только `CellType` | читает `cells_` |
| `body_at/body` | Active body slots, rectangle coverage | читает `body_slots_` |
| `item_at/item` | Active item slots; carried исключён из ground lookup | читает `item_slots_` |
| `can_place_item` | Empty cell, no body, no ground item, overlay empty | precondition для Items |
| `item_at` | скан всех Active slots | не является индексом |
| `add_item` | value valid, in bounds, Empty, no body/item/overlay | мутирует item slot + count |
| `update_item` | active id + valid value | мутирует value |
| `set_item_carried` | active ground item | `carried = true` |
| `place_item` | active carried item + `can_place_item` | обновляет x/y, `carried = false` |
| `remove_item` | active id | Free, canonical, decrement count |
| `can_place_body` | body rectangle in bounds; base Empty; no item/overlay; no overlap | precondition для Bodies |
| `add_body` | `can_place_body` | мутирует body slot + count |
| `move_body` | adjacent, `can_place_body(ignore)` | обновляет body, stabilize |
| `remove_body` | active id | Free, canonical body, decrement count |
| `blocks_soil` | Empty + no item + overlay empty + no body | physics |
| `unstable/stabilize` | Soil support, body/item/overlay blocking | мутирует только `cells_` |
| `start_cave` | spawn metadata | читается spawn logic |

`stabilize()` выполняет bottom-up проходы по базовым клеткам. Plant overlay
блокирует падение Soil; будущая Fungus overlay не должна блокировать Soil и
не должна быть опорой. Восстановление WORLD/ITEMS не должно запускать
`stabilize()`: сохранённое состояние принимается как есть, иначе restore мог
бы скрыть повреждение или изменить байты снимка.

### 3.5 Инварианты World

Для восстановления/валидации важны:

1. `world_width > 0`, `world_height > 0`;
2. `cell_count == (u64)world_width * world_height`;
3. `cell_count > 0`, `cell_count <= kMaxWorldCells`;
4. `cells_.size() == cell_count`;
5. каждая `CellType` — только `Empty` или `Soil`;
6. cave: `x/y/width/height >= 0`, `x + cave.width <= world_width`,
   `y + cave.height <= world_height` (арифметика в `int64`);
7. body slot state — только 0/1/2;
8. Active body: generation 1..0xFFFFFFFE; `width/height > 0`; прямоугольник
   внутри World; тела не пересекаются; базовые клетки под телом `Empty`;
9. Free body: generation 0..0xFFFFFFFE; canonical body `{0,0,1,1}`;
10. Retired body: generation == 0xFFFFFFFF; canonical body `{0,0,1,1}`;
11. `active_bodies_` == числу Active body slots;
12. Item slots описаны в §4; `active_items_` == число Active item slots;
13. Active body ownership организмом и Active item ownership инвентарём —
    cross-section invariants, не WORLD/ITEMS-only проверки;
14. базовые клетки под Active Plant — `Empty`; Plant/Item/Body cross-check
    выполняется после разбора PLANTS;
15. overlay не является источником истины и не сохраняется.

### 3.6 Derived/runtime-only World state

Не должны попадать в NWS3:

- `overlay_`;
- `overlay_scratch_`;
- любые lookup-результаты/итераторы/указатели;
- `item_count()`/`body_count()` как отдельные данные: они derived из counts,
  хотя counters `active_*` сериализуются;
- `plant_overlay_is_empty()` и прочие predicates;
- `state_hash`/`state_hash_v3`.

`start_cave_` — persistent: это не derived cache, а сохранённая spawn
metainformation.

---

## 4. Текущая архитектура ITEMS

### 4.1 Фактические типы

Файлы: `core/include/neuralworld/item.h`,
`core/include/neuralworld/item_id.h`,
`core/include/neuralworld/milli.h`, `core/src/item.cpp`.

Текущий runtime:

```cpp
enum class ItemCategory : std::uint8_t {
    Food = 0,
    Material = 1,
};

enum class ItemKind : std::uint8_t {
    TestFood = 0,
    TestMaterial = 1,
};

struct ItemValue {
    ItemCategory category = ItemCategory::Food;
    ItemKind kind = ItemKind::TestFood;
    std::uint16_t quantity = 0;
    Milli unit_mass = 0;
    Milli unit_nutrition = 0;
    std::uint16_t freshness = 0;
    std::uint16_t decay_per_tick = 0;
};

struct Item {
    ItemId id{};
    ItemValue value{};
    int x = 0;
    int y = 0;
};
```

В Phase 1.2.4.2 поддерживаются только текущие runtime kinds:
`TestFood=0` и `TestMaterial=1`. Значения `Fruit=2`, `Seed=3`, `Spore=4`,
`Mushroom=5` из frozen design являются **зарезервированными будущими
значениями** и не принимаются текущим runtime validator, пока их семантика не
реализована. Новые ItemKind и Item-семантика в 1.2.4.2 не добавляются.

`Milli` = `std::int32_t`; допустимый физиологический диапазон:

```text
0..kMaxPhysiologyMilli
kMaxPhysiologyMilli = 1,000,000
```

`ItemId`:

```cpp
struct ItemId {
    static constexpr std::uint32_t kInvalidSlot = 0xFFFFFFFFu;
    std::uint32_t slot = kInvalidSlot;
    std::uint32_t generation = 0;
};
```

`Inventory` хранит `std::array<ItemId, 4>`. Он не копирует ItemValue; Item
остаётся в World. Inventory принимает только valid и не дублирующийся ID.

### 4.2 Registry и lifecycle

Item registry — это `World::item_slots_` фиксированной ёмкости
`kMaxItems = 256`.

| Slot state | Generation | Payload | carried |
|---|---|---|---|
| Free | 0..0xFFFFFFFE | canonical `Item{}` | false |
| Active | 1..0xFFFFFFFE | valid Item/ItemValue + coordinates | 0/1 |
| Retired | 0xFFFFFFFF | canonical `Item{}` | false |

Lifecycle из фактического кода:

- `add_item` ищет первый Free slot;
- если generation == UINT32_MAX, slot становится Retired и loop продолжается;
- иначе generation++, state = Active, item.id = `{slot, generation}`,
  value/coords/carried устанавливаются, `active_items_++`;
- `remove_item` активного слота: state = Free, canonical Item, carried=false,
  `active_items_--`; generation **не** сбрасывается;
- `set_item_carried` не меняет x/y;
- `place_item` проверяет `can_place_item`, записывает новые x/y, carried=false;
- `update_item` меняет только value Active item;
- `item_registry_is_pristine()` требует **все** слоты Free с generation 0; это
  predicate для hash, не общий snapshot invariant.

### 4.3 Полная таблица полей Item/Registry

#### `ItemValue` (in-memory; portable field sum 16 B)

| Field | C++ type | Width | Допустимые значения (current runtime) |
|---|---:|---:|---|
| `category` | `ItemCategory` (u8) | 1 | Food=0, Material=1 |
| `kind` | `ItemKind` (u8) | 1 | TestFood=0, TestMaterial=1 (runtime); Fruit=2/Seed=3/Spore=4/Mushroom=5 reserved future design |
| `quantity` | `std::uint16_t` | 2 | > 0 |
| `unit_mass` | `Milli` i32 | 4 | 1..1,000,000 |
| `unit_nutrition` | `Milli` i32 | 4 | 0..1,000,000; Food > 0; Material = 0 |
| `freshness` | `std::uint16_t` | 2 | 0..1000 |
| `decay_per_tick` | `std::uint16_t` | 2 | 0..1000 |

Current `item_value_is_valid` дополнительно требует:

- Food: `unit_nutrition > 0`;
- Material: `unit_nutrition == 0`;
- TestFood только с Food;
- TestMaterial только с Material;
- TestMaterial: `freshness == 1000` и `decay_per_tick == 0`;
- `quantity * unit_mass > 0` и не переполняет `int64`.

#### `Item` (in-memory; host sizeof 32 B, portable fields 8+16+8 = 32 B)

| Field | Type | Width | Persistent | Derived/validation |
|---|---:|---:|---:|---|
| `id.slot` | u32 | 4 | да | Active = slot registry; Free/Retired = 0xFFFFFFFF |
| `id.generation` | u32 | 4 | да | Active = registry generation; Free/Retired = 0 |
| `value` | `ItemValue` | 16 | да | current `item_value_is_valid` для Active |
| `x` | int (i32 serialized) | 4 | да | Active: in-bounds; ground/carried coords |
| `y` | int (i32 serialized) | 4 | да | Active: in-bounds; ground/carried coords |

#### `ItemSlot` (in-memory; host layout has padding; serialized size 38 B)

| Field | Type | Width | Persistent | Derived/validation |
|---|---:|---:|---:|---|
| `state` | `SlotState` (u8) | 1 | да | 0/1/2 |
| `generation` | u32 | 4 | да | Free <MAX, Active 1..MAX-1, Retired =MAX |
| `item` | `Item` | 32 in-memory; 32 serialized (offsets 5..36) | да | Active valid; Free/Retired canonical |
| `carried` | bool (u8 serialized) | 1 | да | 0/1; Free/Retired строго 0 |

Serialized `ItemSlot` не включает C++ padding; точные offsets — в §7.

### 4.4 Registry validation/preflight правила

Для Active item:

1. `generation != 0 && generation != 0xFFFFFFFF`;
2. `item.id.slot == registry slot`;
3. `item.id.generation == generation`;
4. `item_value_is_valid(item.value)`;
5. `x/y` в пределах Header dimensions;
6. `carried` 0/1;
7. для ground: базовые клетки `Empty`, нет Active body, нет Active Plant
   overlay, нет другого ground Item на клетке;
8. для carried: physical occupancy не проверяется как ground; ownership
   проверяется в SIMULATION (inventory);
9. `active_items_` == число Active slots;
10. Free/Retired: canonical Item, carried=0, state/generation по таблице.

Текущий `World::add_item`, `place_item`, `can_place_item` является source of
truth для placement semantics. Snapshot validation обязан повторять эти
правила, а не вводить новые.

### 4.5 Связи Items с другими Core-структурами

| Связь | Владелец | Когда проверяется |
|---|---|---|
| Item position ↔ World cell/body | World | WORLD+ITEMS |
| Item ↔ Plant overlay/cell | Simulation/Plants | после PLANTS |
| `carried` ↔ inventory claim | Simulation/Organism | после SIMULATION |
| Active body ↔ owning Organism | Simulation | после SIMULATION |
| item count ↔ active slots | World | ITEMS |
| Active item ID ↔ slot/generation | World | ITEMS |
| ItemId references in inventories | Organism/Inventory | SIMULATION |

ITEMS section не содержит inventory. Следовательно, 1.2.4.2 не может
самостоятельно доказать ownership carried items или body ownership.

### 4.6 Derived/runtime-only Item state

- `item_count()` — derived из `active_items_`;
- `item_registry_is_pristine()` — predicate;
- `item_at()` — lookup;
- `inventory_mass`/`inventory_is_consistent`/`inventory_ownership_is_consistent`
  — derived Simulation checks;
- `is_food` — derived из category и quantity;
- `item_total_mass` — derived; не сериализуется отдельно.

Все реальные поля `ItemValue`, `Item`, slot state, generation и carried
являются persistent и должны быть представлены явно.

---

## 5. Сверка с frozen NWS3 contract

### 5.1 Frozen constants

| Параметр | Frozen value | Фактическая проверка |
|---|---:|---|
| Header | 128 B | `kV3HeaderSize` |
| Directory entry | 28 B | `kV3DirectoryEntrySize` |
| Footer | 8 B | `kV3FooterSize` |
| WORLD ID | 0x4F57 | `kV3WorldId` |
| ITEMS ID | 0x5449 | `kV3ItemsId` |
| WORLD payload | 1364 + C | `16 + 64*21 + 4 + C` |
| ITEMS payload | 9732 | `4 + 256*38` |
| Item slots | 256 | `kMaxItems` |
| Item record | 38 B | explicit fields |
| Section order | WORLD, ITEMS, PLANTS, SIMULATION, CONTROLLER, [FUNGI] | current directory validator |
| WORLD offset | 268 (no FUNGI) | 128 + 140 |
| ITEMS offset | 1632 + C | 268 + 1364 + C |
| PLANTS offset | 11364 + C | ITEMS + 9732 |
| SIMULATION offset | 14056 + C | PLANTS + 2692 |
| CONTROLLER offset | 17160 + C | SIMULATION + 3104 |
| Footer | 165544 + C | CONTROLLER + 148384 |
| Total no FUNGI | 165552 + C | footer + 8 |
| Total with FUNGI | 170192 + C | +4612 |
| CRC32 | ISO-HDLC | `Crc32IsoHdlc` |
| Directory flags/reserved | 0 | existing validator |
| Unknown sections | rejected | existing validator |
| Required sections | WORLD, ITEMS, PLANTS, SIMULATION, CONTROLLER | existing validator |
| FUNGI | known optional, absent in 1.2.4 | existing validator |

### 5.2 Arithmetic checks

```text
WORLD fixed = 4*4 + 64*21 + 4 = 16 + 1344 + 4 = 1364
WORLD(C)    = 1364 + C
ITEMS       = 4 + 256*38 = 4 + 9728 = 9732
Total(C)    = 128 + 140 + (1364+C) + 9732 + 2692 + 3104 + 148384 + 8
            = 165552 + C
```

Максимум `C = kMaxWorldCells = 1,048,576`:

```text
WORLD max = 1,049,940 B
ITEMS     = 9,732 B
total max = 1,214,128 B
```

С FUNGI максимум был бы `1,218,768 B`, но FUNGI не реализуется в этой фазе.

### 5.3 Соответствие фактическим структурам

- WORLD 1364 B fixed **совпадает** с `cave 16 + 64 body slots*21 + 4`.
- ITEMS 9732 B **совпадает** с `active_items 4 + 256*38`.
- `CellType` u8 и `ItemCategory`/`ItemKind` u8 укладываются в frozen widths.
- `unit_mass`/`unit_nutrition` i32 и `x/y` i32 укладываются в frozen widths.
- Body slot 21 B совпадает с explicit `state u8 + generation u32 + 4*i32`.
- Никакого ABI padding/`sizeof` в контракте нет.

Размеры и offsets **не требуют изменения**. Семантические противоречия
описаны в §14.

---

## 6. Точный WORLD binary layout

Пусть `C = Header.cell_count`, `0 < C <= 1,048,576`.  
Section payload начинается с offset 0. Все поля little-endian, packed, без
padding.

### 6.1 Верхний уровень

| Offset | Size | Field | Encoding | Validation |
|---:|---:|---|---|---|
| 0 | 4 | `cave.x` | i32 LE | `>= 0`; `cave.x + cave.width <= world_width` (int64) |
| 4 | 4 | `cave.y` | i32 LE | `>= 0`; `cave.y + cave.height <= world_height` (int64) |
| 8 | 4 | `cave.width` | i32 LE | `>= 0`; cave rect inside world |
| 12 | 4 | `cave.height` | i32 LE | `>= 0`; cave rect inside world |
| 16 | C | `cells[0..C-1]` | u8 each | `0=Empty`, `1=Soil`; ровно C байт |
| 16+C | 1344 | `body_slots[0..63]` | 64 × 21 B | см. §6.2 |
| 1360+C | 4 | `active_bodies` | u32 LE | `==` счетчику Active body slots; `<= 64` |
| **Итого** | **1364+C** | | | |

### 6.2 Body slot (base = `16 + C + slot*21`, slot 0..63)

| Offset в slot | Size | Field | Encoding | Validation |
|---:|---:|---|---|---|
| 0 | 1 | `state` | u8 | `0=Free`, `1=Active`, `2=Retired`; иное reject |
| 1 | 4 | `generation` | u32 LE | Free `< 0xFFFFFFFF`; Active `1..0xFFFFFFFE`; Retired `0xFFFFFFFF` |
| 5 | 4 | `body.x` | i32 LE | Active: in-bounds with `body.width`; Free/Retired: 0 |
| 9 | 4 | `body.y` | i32 LE | Active: in-bounds with `body.height`; Free/Retired: 0 |
| 13 | 4 | `body.width` | i32 LE | Active: `> 0`; Free/Retired: 1 |
| 17 | 4 | `body.height` | i32 LE | Active: `> 0`; Free/Retired: 1 |

Body slot validation:

- Active:
  - generation `1..0xFFFFFFFE`;
  - `body.width > 0`, `body.height > 0`;
  - rectangle inside `world_width/height` с `int64` арифметикой;
  - body rectangles Active slots не пересекаются;
  - все базовые клетки прямоугольника — `CellType::Empty`;
  - ownership Organism проверяется позже (SIMULATION).
- Free:
  - generation `< 0xFFFFFFFF`;
  - canonical body `{x=0,y=0,width=1,height=1}`.
- Retired:
  - generation `== 0xFFFFFFFF`;
  - canonical body `{x=0,y=0,width=1,height=1}`.

### 6.3 Примеры WORLD offsets

Для `C = 1`:

```text
cave       = 0..15
cells      = 16
body base  = 17
active     = 1361
size       = 1365
```

Для `C = 32*32 = 1024`:

```text
cells      = 16..1039
body base  = 1040
active     = 2384
size       = 2388
```

Для `C = 1024*1024 = 1048576`:

```text
cells      = 16..1048591
body base  = 1048592
active     = 1049936
size       = 1049940
```

### 6.4 Замечание по cave

Owner decision C2: сохраняется текущая v2 validation semantics. Нулевые
`cave.width` и/или `cave.height` допустимы. Координаты и прямоугольник должны
оставаться в пределах World; проверки границ выполняются безопасной
арифметикой без signed overflow. Более строгая nonempty cave validation не
вводится.

---

## 7. Точный ITEMS binary layout

### 7.1 Верхний уровень

`C` не входит в ITEMS payload.

| Offset | Size | Field | Encoding | Validation |
|---:|---:|---|---|---|
| 0 | 4 | `active_items` | u32 LE | `==` счетчику Active item slots; `<= 256` |
| 4 | 9728 | `item_slots[0..255]` | 256 × 38 B | см. §7.2 |
| **Итого** | **9732** | | | |

### 7.2 Item slot (base = `4 + slot*38`, slot 0..255)

| Offset в slot | Size | Field | Encoding | Validation |
|---:|---:|---|---|---|
| 0 | 1 | `state` | u8 | `0=Free`, `1=Active`, `2=Retired`; иное reject |
| 1 | 4 | `generation` | u32 LE | Free `< 0xFFFFFFFF`; Active `1..0xFFFFFFFE`; Retired `0xFFFFFFFF` |
| 5 | 4 | `item.id.slot` | u32 LE | Active `== slot`; Free/Retired `0xFFFFFFFF` |
| 9 | 4 | `item.id.generation` | u32 LE | Active `== generation`; Free/Retired `0` |
| 13 | 1 | `item.value.category` | u8 | Active `0=Food`, `1=Material`; Free/Retired canonical Food=0 |
| 14 | 1 | `item.value.kind` | u8 | Active current `0=TestFood`/`1=TestMaterial` only; `2..5` reserved and rejected; Free/Retired canonical TestFood=0 |
| 15 | 2 | `item.value.quantity` | u16 LE | Active `> 0`; Free/Retired 0 |
| 17 | 4 | `item.value.unit_mass` | i32 LE | Active `1..1,000,000`; Free/Retired 0 |
| 21 | 4 | `item.value.unit_nutrition` | i32 LE | Active valid milli; Food >0, Material =0; Free/Retired 0 |
| 25 | 2 | `item.value.freshness` | u16 LE | Active 0..1000; Material current requires 1000; Free/Retired 0 |
| 27 | 2 | `item.value.decay_per_tick` | u16 LE | Active 0..1000; Material current requires 0; Free/Retired 0 |
| 29 | 4 | `item.x` | i32 LE | Active in-bounds; Free/Retired 0 |
| 33 | 4 | `item.y` | i32 LE | Active in-bounds; Free/Retired 0 |
| 37 | 1 | `carried` | u8 | Active 0/1; Free/Retired 0 |
| **Итого** | **38** | | | |

Serialized `item` body занимает 32 B (offsets 5..36); `carried` — отдельный
байт 37. Вместе с state и generation весь slot — 38 B. Это не C++
`sizeof(ItemSlot)`; padding in-memory не сериализуется.

В WORLD и ITEMS payload нет reserved-полей: все байты входят в перечисленные
поля. Reserved-поля есть только в Header/Directory/Footer, где они уже
проверяются Phase 1.2.4.1 и должны оставаться нулевыми.

### 7.3 Допустимые комбинации

| State | Generation | ID | Value/coords | Carried | Дополнительно |
|---|---|---|---|---|---|
| Free | 0..MAX-1 | invalid slot, generation 0 | canonical zeros | 0 | generation history сохраняется |
| Active | 1..MAX-1 | slot == registry slot; gen == slot gen | valid current ItemValue; x/y in bounds | 0/1 | ground/carried checks |
| Retired | MAX | invalid slot, generation 0 | canonical zeros | 0 | generation history tombstone |

`MAX = 0xFFFFFFFF`. Free/Retired canonical payload:

```text
category = Food (0)
kind     = TestFood (0)
quantity = 0
unit_mass = 0
unit_nutrition = 0
freshness = 0
decay_per_tick = 0
x = 0
y = 0
carried = 0
item.id.slot = 0xFFFFFFFF
item.id.generation = 0
```

### 7.4 Active Item validation

Помимо полей:

- `item_value_is_valid(item.value)` — точная текущая семантика;
- ground (`carried=0`):
  - базовая клетка `Empty`;
  - нет Active body;
  - нет Plant overlay (после PLANTS);
  - нет другого ground Item на клетке;
- carried (`carried=1`):
  - x/y только in-bounds;
  - ground occupancy не проверяется;
  - ровно один inventory claim проверяется после SIMULATION;
- `active_items` == число Active slots;
- carried/free/retired не могут иметь `carried=1`;
- active item count не выводится из `item.x/y` или других полей.

### 7.5 Примеры ITEMS offsets

Slot 0: `state 0`, `generation 1`, `id.slot 5`, `id.generation 9`,
`category 13`, `kind 14`, `quantity 15`, `unit_mass 17`,
`unit_nutrition 21`, `freshness 25`, `decay 27`, `x 29`, `y 33`,
`carried 37`.

Slot 255: `base = 4 + 255*38 = 9694`; последний байт slot = 9731.
`active_items` находится в offset 0, **не** после slots (отличие от v2
writer, где counter писался последним).

---

## 8. Restore architecture

### 8.1 Принципы, которые сохраняются из Snapshot v2

Snapshot v2 (`snapshot_restore_v2`) использует:

1. отдельную staging `SimulationSession`;
2. полный независимый parse от Header до Footer;
3. проверку всех cross-references и hashes;
4. atomic `SnapshotAccess::swap_sessions(target, staging)`;
5. target не изменяется ни при какой ошибке;
6. при ошибке staging уничтожается, target продолжает работать;
7. source читается дважды: validation + apply (seekable source).

Для NWS3 эти принципы сохраняются. NWS3 container validation уже реализован
в Phase 1.2.4.1; payload parser ещё отсутствует.

### 8.2 Последовательность полного NWS3 restore

Полный restore должен выполняться в таком порядке:

1. **Container validation**: Header, directory, section order/IDs/sizes,
   flags/reserved, header CRC, section CRC, footer magic/CRC.
2. **Required sections check**: WORLD, ITEMS, PLANTS, SIMULATION, CONTROLLER
   присутствуют; FUNGI optional policy; неизвестные отклоняются.
3. **WORLD parse**: cave, cells, body slots, active_bodies.
4. **ITEMS parse**: active_items, 256 slots, state/generation/ID/value/coords,
   ground occupancy; carried ownership пока не проверяется.
5. **PLANTS parse**: registry, segments, duplicate/in-bounds/base-Empty/
   no-body/no-ground-item checks; **после этого rebuild overlay**.
6. **WORLD/ITEMS/PLANTS cross-check**: ground Items не на Plant; Plant
   segments не на Body/Item; overlay rebuild + compare.
7. **SIMULATION parse**: tick, seed, tuning, organisms, inventory,
   Uniform counter; cross-check body ownership и item carried ownership.
8. **CONTROLLER parse**: slots, bindings, networks, counters, schema.
9. **Header/hash checks**: tick/config/seed/schema/hashes, footer.
10. **Atomic commit**: только после полной успешной проверки заменить target
    через staging swap.

### 8.3 Границы Phase 1.2.4.2

В 1.2.4.2 реализуются/тестируются только WORLD и ITEMS sections.

Owner decision C3: 1.2.4.2 проверяет только инварианты WORLD и ITEMS. Plant
occupancy и Plant/Item compatibility проверяются после реализации PLANTS в
Phase 1.2.4.3. Carried Item ownership и Body/Organism ownership проверяются
после SIMULATION в Phase 1.2.4.4. WORLD+ITEMS не считаются полностью
восстановленной SimulationSession.

В этой фазе **не должно быть публичного partial restore**, который оставил бы
target с частично заменённым миром. WORLD+ITEMS без PLANTS/SIMULATION/
CONTROLLER не образуют полное состояние:

- body ownership неизвестен без SIMULATION;
- carried Item ownership неизвестен без SIMULATION;
- Plant occupancy неизвестна без PLANTS;
- Controller binding/hash неизвестны без CONTROLLER;
- полный state hash не проверяется.

Поэтому допустимы только:

- внутренние section writer/parser helpers;
- staging parse world/items в тестах через test-only seam;
- накопление проверок для будущего полного restore.

Публичные `snapshot_write_v3`/`snapshot_restore_v3` остаются на 1.2.4.5.
`snapshot_write_v2`, `snapshot_measure_v3`, `snapshot_validate_v3` не
переименовываются и не получают generic-синонимов.

### 8.4 Будущая интеграция с 1.2.4.3–1.2.4.5

| Этап | Что добавляется | Что откладывается |
|---|---|---|
| 1.2.4.2 | WORLD/ITEMS write+parse, section-local checks | ownership, overlay cross-check, full restore |
| 1.2.4.3 | PLANTS write+parse, overlay rebuild | organism/inventory/controller |
| 1.2.4.4 | SIMULATION write+parse, tuning, counter | controller/hash/full API |
| 1.2.4.5 | CONTROLLER, full writer, full transactional restore, hashes | evidence |
| 1.2.4.6 | evidence, docs, no-consumer baselines, Windows Runtime | — |

Парсер WORLD/ITEMS должен быть устроен так, чтобы 1.2.4.3 могла добавить
`parse_plants_section` без переписывания уже разобранных Items. Для этого:

- WORLD/ITEMS parser не вызывает `stabilize()`;
- overlay инициализируется sentinel `0xFFFF` и не считается окончательным;
- section parser не коммитит target;
- cross-section проверки выполняет общий orchestrator, а не отдельный
  WORLD/ITEMS parser;
- ошибки section parser возвращают `SnapshotError` без частичного target
  commit.

### 8.5 Transactional staging и memory

Для полного restore сохраняется модель v2.

Owner decision C4:

- внутренние WORLD/ITEMS parser helpers не требуют временных heap-буферов
  размера секции;
- полный transactional restore реализуется позднее через staging session;
- для PC-only Snapshot restore допускается allocation, необходимая для
  staging;
- это разрешение не переносится на Core hot path или MCU runtime;
- ESP32-C6 не обязан выполнять полный Snapshot restore.

- staging `SimulationSession` создаётся в cold path (как в v2) или
  предоставляется caller-owned workspace (см. §9);
- source и sink являются абстрактными callbacks, без filesystem/OS;
- target не читается и не изменяется до успешного commit;
- на любой ошибке staging уничтожается;
- commit — `SnapshotAccess::swap_sessions` (noexcept).

`SimulationSession` non-copyable/non-movable; его host `sizeof` в текущем
build — 167,232 B. Полный staging не должен находиться на стеке MCU.
Snapshot/restore остаётся PC-механизмом; MCU после потери питания
перезапускает симуляцию с seed, как зафиксировано в Stage 03.5b. Увеличение
лимитов или требование двух сессий на MCU не предлагается.

### 8.6 Как не допустить unbounded temporary buffer

- Header читается в `std::array<uint8_t,128>`.
- Directory читается в `std::array<uint8_t, 6*28>` (168 B).
- CRC — chunk `std::array<uint8_t,256>`; полный файл в RAM не нужен.
- Section parser читает поля по 1/2/4/8 байт; cells читаются по одному байту
  или небольшими chunks, но не копируются в полный section buffer.
- Не использовать `std::vector` для временной копии секции.
- Duplicate ground Items проверять через уже заполненные Active slots
  staging (bounded loop 256), без `array<Item,256>`.
- Body overlap проверять по уже заполненным Active body slots (bounded loop
  64) или по `std::array<Body,64>` (1 KiB); не держать второй полный World.
- `snapshot_measure_v3` не аллоцирует и не пишет.
- Любая `std::bad_alloc` из существующих `std::vector` cells/overlay при
  staging создании должна приводить к `IoError`/`InvalidSession` и не менять
  target; v2 уже ловит resize-исключение, v3 должен сохранить эту границу.

---

## 9. Snapshot API proposal

### 9.1 Текущий принятый API

```cpp
SnapshotError snapshot_measure_v3(const SimulationSession&, std::uint64_t&) noexcept;
SnapshotError snapshot_validate_v3(SnapshotSource&, SnapshotInfo&) noexcept;
SnapshotError snapshot_write_v2(const SimulationSession&, SnapshotSink&) noexcept;
```

Текущий контракт:

- `snapshot_measure_v3` — размер полного NWS3;
- `snapshot_validate_v3` — **container-only** validation;
- `snapshot_write_v2` — historical NWS2 writer;
- generic API отсутствует;
- NWS3 writer/restore отсутствуют.

В 1.2.4.2 production header **не меняется**.

### 9.2 Предложение для 1.2.4.5 (не объявлять сейчас)

Предлагаемые явные имена:

```cpp
SnapshotError snapshot_write_v3(const SimulationSession& session,
                                SnapshotSink& sink) noexcept;

SnapshotError snapshot_restore_v3(SnapshotSource& source,
                                  SimulationSession& target) noexcept;
```

Семантика:

- `snapshot_write_v3` пишет полный NWS3 (все required sections, FUNGI
  отсутствует в 05-B);
- `snapshot_restore_v3` выполняет полный parse/validate/staging/swap;
- при ошибке target полностью неизменен;
- generic `snapshot_write`/`snapshot_restore` не возвращаются.

Открытый вопрос для owner: сохранять ли `snapshot_validate_v3` как
container-only API или добавить отдельный payload-validating вариант.
Нельзя молча менять смысл уже принятого `snapshot_validate_v3`.

### 9.3 Возможный no-heap workspace (только предложение)

Для embedded/no-heap сценария можно рассмотреть будущий overload:

```cpp
struct SnapshotRestoreWorkspace; // future, not declared now

SnapshotError snapshot_restore_v3(SnapshotSource& source,
                                  SimulationSession& target,
                                  SnapshotRestoreWorkspace& workspace) noexcept;
```

Workspace должен владеть staging storage и не аллоцировать в Core. Это
потребует отдельного owner approval и не входит в 1.2.4.2. Текущая
World/Simulation реализация использует `std::vector` cells/overlay, поэтому
полностью allocation-free restore невозможен без архитектурного изменения.
Для Section parser 1.2.4.2 никакой workspace не нужен: parser не аллоцирует
temp-контейнеры.

---

## 10. Test matrix

Ниже — будущие тесты. Имена предложены; они не добавляются в этой фазе.

### 10.1 WORLD

| ID | Proposed test | Проверяемый инвариант |
|---|---|---|
| W1 | `snapshot_v3_world_minimal_1x1` | C=1; WORLD=1365; cave/cells/body/count offsets; round-trip |
| W2 | `snapshot_v3_world_typical_32x32_exact_offsets` | C=1024; body base, active offset, total; no padding |
| W3 | `snapshot_v3_world_max_1m_cells` | C=1,048,576; WORLD=1,049,940; no overflow |
| W4 | `snapshot_v3_world_measure_formula` | WORLD = 1364+C; section sizes/dir offset formulas |
| W5 | `snapshot_v3_world_cave_round_trip` | cave x/y/w/h exact; negative and out-of-range reject |
| W6 | `snapshot_v3_world_cells_all_values` | Empty/Soil bytes exact; value 2 reject; count exact |
| W7 | `snapshot_v3_world_body_active_round_trip` | all Active body x/y/w/h, generation, state; exact LE |
| W8 | `snapshot_v3_world_body_free_retired_canonical` | Free gen<MAX; Retired gen=MAX; canonical `{0,0,1,1}` |
| W9 | `snapshot_v3_world_body_invalid_state_generation` | state 3, active gen 0/MAX, free gen MAX, retired gen !=MAX reject |
| W10 | `snapshot_v3_world_body_bounds_overlap` | out-of-world, zero/negative size, overlap reject |
| W11 | `snapshot_v3_world_body_on_nonempty_cell` | Active body base cell Soil reject |
| W12 | `snapshot_v3_world_active_bodies_count` | count mismatch reject |
| W13 | `snapshot_v3_world_truncated_section` | cuts in cave/cells/body/count → Truncated |
| W14 | `snapshot_v3_world_extra_section_bytes` | size/dir mismatch, extra bytes reject; CRC |
| W15 | `snapshot_v3_world_round_trip_full` | parse(write(world)) equals saved persistent fields |

### 10.2 ITEMS

| ID | Proposed test | Проверяемый инвариант |
|---|---|---|
| I1 | `snapshot_v3_items_empty_registry` | active=0; all 256 Free canonical; size 9732 |
| I2 | `snapshot_v3_items_single_ground` | all 38 fields exact; id matches slot/gen; carried=0 |
| I3 | `snapshot_v3_items_multiple_ground` | several Active slots; active count; order/bytes |
| I4 | `snapshot_v3_items_free_generation_history` | Free gen 1..MAX-1 preserved; canonical payload |
| I5 | `snapshot_v3_items_retired_generation` | Retired gen=MAX; canonical; not reused |
| I6 | `snapshot_v3_items_generation_wrap` | generation MAX tombstone accepted; no wrap corruption |
| I7 | `snapshot_v3_items_capacity_256` | all 256 Active slots accepted; active=256; exact size |
| I8 | `snapshot_v3_items_invalid_state` | state 3 reject |
| I9 | `snapshot_v3_items_invalid_generation_id` | gen 0/MAX, id slot/gen mismatch reject |
| I10 | `snapshot_v3_items_invalid_category_kind` | invalid category/kind and category-kind mismatch reject |
| I11 | `snapshot_v3_items_invalid_value_ranges` | quantity 0; mass 0/negative/>max; nutrition ranges; freshness/decay >1000 reject |
| I12 | `snapshot_v3_items_material_rules` | Material nutrition=0; TestMaterial freshness=1000/decay=0 |
| I13 | `snapshot_v3_items_invalid_coordinates` | negative/out-of-bounds x/y reject |
| I14 | `snapshot_v3_items_ground_on_soil_body` | ground Item on Soil or Active body reject; Plant check deferred to 1.2.4.3 |
| I15 | `snapshot_v3_items_duplicate_ground` | two Active ground items same cell reject |
| I16 | `snapshot_v3_items_carried_rules` | carried 0/1; Free/Retired carried reject; carried coords in-bounds |
| I17 | `snapshot_v3_items_canonical_free_retired` | noncanonical payload/id/x/y/carried reject |
| I18 | `snapshot_v3_items_active_count` | active count mismatch reject |
| I19 | `snapshot_v3_items_truncated_section` | cuts inside slot/header/counter → Truncated |
| I20 | `snapshot_v3_items_round_trip_full` | parse(write(items)) exact all states and fields |
| I21 | `snapshot_v3_items_future_kind_policy` | C1 approved: values 2..5 are reserved and rejected; current runtime accepts only TestFood/TestMaterial |

### 10.3 WORLD + ITEMS cross-checks

| ID | Proposed test | Проверяемый инвариант |
|---|---|---|
| X1 | `snapshot_v3_world_items_joint_round_trip` | joint world/items bytes and fields |
| X2 | `snapshot_v3_world_items_body_item_occupancy` | ground Item on Active body reject |
| X3 | `snapshot_v3_world_items_cell_overlap` | ground Item on Soil reject; duplicate cell reject |
| X4 | `snapshot_v3_world_items_counts` | active body/item counts independently checked |
| X5 | `snapshot_v3_world_items_staging_errors` | section error leaves target untouched (staging only) |
| X6 | `snapshot_v3_world_items_plant_cross_check_deferred` | no Plant check in 1.2.4.2; enforced in 1.2.4.3 |
| X7 | `snapshot_v3_world_items_ownership_deferred` | no inventory/body-owner check in 1.2.4.2 |
| X8 | `snapshot_v3_world_items_determinism` | two writes byte-identical; no raw memory |

### 10.4 Transactional restore

Полные тесты относятся к 1.2.4.5, когда существует полный restore. Для
1.2.4.2 допускаются staging/section-error тесты.

| ID | Proposed test | Проверяемый инвариант |
|---|---|---|
| T1 | `snapshot_v3_restore_world_items_valid` | full valid container restore target matches source |
| T2 | `snapshot_v3_restore_bad_world_atomic` | bad WORLD → target hash/bytes unchanged |
| T3 | `snapshot_v3_restore_bad_items_atomic` | bad ITEMS → target unchanged |
| T4 | `snapshot_v3_restore_cross_invariant_atomic` | bad WORLD/ITEMS relation → target unchanged |
| T5 | `snapshot_v3_restore_bad_crc_atomic` | header/section/footer CRC error → target unchanged |
| T6 | `snapshot_v3_restore_bad_size_atomic` | section/total/source size mismatch → unchanged |
| T7 | `snapshot_v3_restore_truncated_atomic` | truncated source → unchanged |
| T8 | `snapshot_v3_restore_io_error_atomic` | source I/O error after partial parse → unchanged |
| T9 | `snapshot_v3_restore_repeated_targets` | same snapshot into two targets equal |
| T10 | `snapshot_v3_restore_continue_after_error` | target remains usable and tickable after failure |

### 10.5 Regression

| ID | Existing group | Проверяемый инвариант |
|---|---|---|
| R1 | `tests/test_snapshot*.cpp` NWS2 | все historical v2 layout/restore/replay tests проходят |
| R2 | `tests/test_snapshot_v3.cpp` | все 6 container tests проходят без изменения NWS3 layout |
| R3 | Core tests | 605+ Core tests проходят; no behavior changes |
| R4 | Desktop tests | `snapshot_measure_v3` diagnostics unchanged; no Save/Load UI |
| R5 | NWS2 regression | v2 writer/parser uses 128 slots/96 neurons, not v3 constants |
| R6 | dependency/allocation scan | section code has no new heap/FP/RNG/OS/filesystem dependency |

### 10.6 Acceptance for section-level tests

- W1–W15 and I1–I21 must pass before 1.2.4.2 implementation can be accepted.
- X1–X8 must pass with staging/helper tests.
- T1–T10 are gated by 1.2.4.5 and are not claimed in 1.2.4.2.
- Existing NWS2 and NWS3 container tests remain mandatory regressions.

---

## 11. Embedded-first audit

### 11.1 Serialized sizes

| Object | Formula | Max/worst value |
|---|---|---:|
| WORLD payload | `1364 + C` | 1,049,940 B |
| ITEMS payload | `4 + 256*38` | 9,732 B |
| Full NWS3 no FUNGI | `165552 + C` | 1,214,128 B |
| FUNGI (not in 1.2.4) | `4612` | 1,218,768 B total if present |
| Typical 256×128 | `198,320` no FUNGI | 202,960 B with FUNGI |

`C` max = `kMaxWorldCells` = 1,048,576. No limit increase is proposed.

### 11.2 Temporary memory and stack

Design targets for section parser:

- Header: 128 B.
- Directory: max 168 B.
- CRC chunk: 256 B.
- No section-sized temporary buffer.
- No `std::array<Item,256>` local copy.
- Body overlap helper may use at most `std::array<Body,64>` (~1 KiB) or scan
  staging; item duplicate check scans staging slots.
- Parser stack target: a few KiB, not a full section.

These are design constraints, not measured C6 watermarks.

### 11.3 Existing session memory (host estimate, not MCU guarantee)

Measured on the current host build:

```text
sizeof(World)             = 11,880 B
sizeof(Simulation)        = 18,352 B
sizeof(SimulationSession) = 167,232 B
sizeof(ItemValue)         = 16 B
sizeof(Item)              = 32 B
sizeof(Body)              = 16 B
```

World cells allocation is separate:

```text
cells_             = C bytes
overlay_           = 2*C bytes
overlay_scratch_   = 2*C bytes
total world vectors at C=1,048,576 = 5,242,880 B
```

A full staging session at max world (host estimate):

```text
167,232 (session object) + 5,242,880 (vectors) = 5,410,112 B
```

Two full sessions would be about 10.8 MB plus allocator overhead. This is
**not** an ESP32-C6 target. Existing policy remains: Snapshot/restore is PC-only;
MCU restarts from seed and does not keep two full sessions.

### 11.4 No-heap boundary

- WORLD/ITEMS parser helpers use scalar reads and fixed arrays; no temporary
  heap buffer of section size is required (C4).
- `snapshot_measure_v3` is allocation-free.
- Full PC-only restore may allocate a staging `SimulationSession`; allocation is
  permitted there, but not in Core hot path or MCU runtime (C4).
- Snapshot/restore remains PC-only; ESP32-C6 is not required to perform full
  restore.
- A future MCU/no-heap restore workspace (§9.3) is optional and not part of
  1.2.4.2.
- No filesystem, OS, Desktop, SDL or floating-point dependency is introduced.
- Integer-only serialization; all offsets/sizes use `u64`/fixed constants.

### 11.5 Overflow/safety rules

- `world_width * world_height` in `u64`; verify `<= kMaxWorldCells` before u32
  `cell_count`.
- `C > 0`; max `C = 1,048,576`.
- `16 + C + slot*21` and `1360 + C`: max < 1,050,000; checked in `u64`/size_t.
- `4 + slot*38`: slot <= 255; max 9,731; constant and safe.
- Section offsets: `u64`; `offset + size` checked without overflow before
  compare against footer offset.
- Coordinates: parse i32, validate with `int64`; no signed overflow when adding
  width/height.
- Item mass: current `quantity * unit_mass` max 65,535,000,000 < INT64_MAX;
  still validate via `item_value_is_valid`.
- `active_items`/`active_bodies` u32; compare against fixed slot counts before
  use.
- No narrowing without checked range.

---

## 12. Technical risks

1. **ItemKind forward compatibility** — C1 is resolved for this phase: only
   TestFood/TestMaterial are accepted; values 2..5 are reserved and rejected.
   Future ItemKinds require a separate approved implementation.
2. **Partial cross-section validation** — resolved boundary C3: World/Items
   alone do not prove body or inventory ownership; those checks belong to
   1.2.4.3/1.2.4.4.
3. **Plant overlay timing** — ground Items and Plants can only be fully
   cross-checked after PLANTS and overlay rebuild (C3).
4. **Cave validation ambiguity** — resolved by C2: keep v2 semantics, zero
   width/height permitted, rectangle in bounds with overflow-safe arithmetic.
5. **Staging heap** — resolved by C4: section parser is heap-temp-free; PC-only
   full restore may allocate staging; no hot-path/MCU permission.
6. **Max-world memory** — max NWS3 is ~1.16 MiB; full staging session plus
   target is far beyond C6; only streaming/section tests are realistic there.
7. **V2/v3 constant confusion** — v2 uses 128 items/4868 B; v3 uses 256/9732 B.
   Reusing v2 helpers is forbidden.
8. **Item counter offset differs from v2** — v3 `active_items` is at offset 0,
   not at the end of slots.
9. **Free/Retired canonical mistakes** — generation MAX semantics and
   canonical item bytes are easy to regress.
10. **Carried coordinates** — carried items retain last x/y; in-bounds check is
    required, but ground occupancy must not be applied.
11. **Error classification** — resolved by C5: WORLD/ITEMS payload validation
    returns existing `SnapshotError::InvalidWorld`; no new error code.
12. **Header/hash finalization** — full restore hash/state contract remains
    pending until 1.2.4.4/1.2.4.5; 1.2.4.2 must not invent it.
13. **No full snapshot buffer** — code must stream; tests must not normalize a
    design where a full section vector is required.
14. **Documentation drift** — C1/C6 resolve the scope: Fruit/Seed/Spore/
    Mushroom are future reserved design semantics, not implemented runtime kinds.

---

## 13. Предлагаемая последовательность implementation subphases

Subphases 1.2.4.2.1–1.2.4.2.4 were implemented after owner approval. Each
subsection below retains its original acceptance criteria and now records the
actual implementation status. Overall Phase 1.2.4.2 remains **awaiting owner
acceptance**; acceptance is not declared here.

### 13.1 `1.2.4.2.1` — WORLD section internal helpers

Состав:

- v3-specific constants for WORLD/item record sizes;
- `write_world_section_v3`;
- `parse_world_section_v3`;
- no public API; no writer/restore v3;
- no change to v2 helpers.

Acceptance:

- WORLD size formula and offsets exact;
- all W1–W15 tests pass;
- invalid cave/cell/body/count/truncation/extra cases reject;
- all existing 605+ tests and v3 container tests pass;
- no `sizeof(struct)`/memcpy serialization;
- GCC, Clang, ASan/UBSan builds pass.

Status (1.2.4.2.1): IMPLEMENTATION COMPLETE — awaiting owner acceptance.

- `write_world_section_v3` / `parse_world_section_v3` implemented in
  `core/src/snapshot.cpp`.
- W1–W15 and the WORLD writer tests pass; H3/H4/H5 WORLD hardening tests added.
- No public API or binary-contract change.

### 13.2 `1.2.4.2.2` — ITEMS section internal helpers

Состав:

- `write_items_section_v3`;
- `parse_items_section_v3` with 256 slots;
- active/free/retired state table;
- active count at offset 0.

Acceptance:

- ITEMS size always 9732;
- all I1–I21 tests pass;
- generation wrap, canonical Free/Retired, all ItemValue ranges;
- C1 policy: only TestFood=0/TestMaterial=1 accepted; values 2..5 rejected;
- no v2 `kMaxItemsV2` reuse for v3;
- no ownership/Plant cross-checks inside ITEMS parser;
- all regressions pass.

Status (1.2.4.2.2): IMPLEMENTATION COMPLETE — awaiting owner acceptance.

- `write_items_section_v3` / `parse_items_section_v3` implemented with 256 slots.
- I1–I21 and boundary tests pass; H3/H4/H5/H6 ITEMS hardening tests added.
- No ownership/Plant cross-checks inside the ITEMS parser.

### 13.2-T `1.2.4.2.2-T` — ITEMS test coverage

Status: COMPLETE — awaiting owner acceptance.

- ITEMS coverage spans I1–I21 plus value/generation/canonical boundary tests.
- New hardening: source-error classification, writer sink failure,
  deterministic repeated round trips, and dense/sparse generation-registry
  stress.
- Tests only; no production code change.

### 13.3 `1.2.4.2.3` — WORLD+ITEMS cross-validation and staging seam

Состав:

- joint staging parse for WORLD then ITEMS;
- duplicate ground item, body/item, cell/count checks;
- internal validation flags/context for deferred Plant/ownership checks;
- test-only section parser seam;
- still no public v3 restore.

Acceptance:

- X1–X8 pass;
- any section error leaves target/staging API contract unchanged (no target
  mutation);
- overlay remains sentinel/derived; no rebuild in this subphase;
- all existing NWS2/NWS3 tests pass;
- no PLANTS/SIMULATION/CONTROLLER code added.

Status (1.2.4.2.3): IMPLEMENTATION COMPLETE — awaiting owner acceptance.

- `parse_world_items_sections_v3` stages into a local World and publishes only
  on full success.
- X1–X8 pass; H2/H3/H4/H5/H7 joint hardening tests added.
- Overlay remains sentinel/derived; Plant and Inventory ownership stay deferred.

### 13.4 `1.2.4.2.4` — Hardening, evidence, handoff

Состав:

- max-world and truncation stress;
- source I/O error simulation;
- allocation/dependency scan;
- exact writer determinism;
- update implementation evidence/report only (no new phase scope).

Acceptance:

- all builds: GCC, Clang, ASan/UBSan, Desktop CTest, MinGW compile/package as
  applicable;
- `git diff --check` clean;
- no new heap/FP/RNG/OS/filesystem in section parser;
- all new tests pass;
- no public v3 writer/restore; no PLANTS/SIMULATION/CONTROLLER;
- owner review sign-off before 1.2.4.3.

Status (1.2.4.2.4): COMPLETE — awaiting owner acceptance.

- 13 new hardening tests pass (670/670 total under GCC, Clang, ASan/UBSan).
- Evidence recorded under `evidence/stage-05-b/phase-1.2.4.2/`.
- Desktop CTest 3/3, MinGW cross build and Windows package succeed.
- `git diff --check` clean; no commit created; Phase 1.2.4.3 not started.

### 13.5 Dependencies for later subphases

- `1.2.4.3`: parse PLANTS, rebuild overlay, enforce Plant/Item/Body cross
  checks.
- `1.2.4.4`: parse SIMULATION, ownership, tuning, seed, Uniform counter.
- `1.2.4.5`: parse CONTROLLER, full writer, full transactional restore and
  hashes.
- `1.2.4.6`: evidence, docs, no-consumer baselines, Windows Runtime.

### 13.6 Phase 1.2.4.3 status — PLANTS + overlay

Status: IMPLEMENTATION COMPLETE — awaiting owner acceptance.

- PLANTS writer/parser implemented in `core/src/snapshot.cpp` with the frozen
  2692-byte layout (`active_plants` + 32×84 slots).
- Derived overlay is rebuilt from the validated Plant Registry only, using the
  existing Core scratch-build logic; overlay is never serialized.
- Joint staging pipeline extended with a `Simulation` staging unit:
  WORLD → ITEMS → WORLD/ITEMS cross-check → PLANTS → placement validation →
  overlay rebuild → atomic output assignment.
- New tests: 21 P/O + 11 J (702/702 total under GCC, Clang, ASan/UBSan).
- Evidence recorded under `evidence/stage-05-b/phase-1.2.4.3/`.
- Desktop CTest 3/3, MinGW cross build and Windows package succeed.
- Scope held: no SIMULATION/CONTROLLER/FUNGI, no public v3 restore API, no
  WORLD/ITEMS/container/`state_hash_v3` changes. Phase 1.2.4.4 not started.

### 13.7 Phase 1.2.4.4 status — SIMULATION, tuning, seed, Uniform counter

Status: IMPLEMENTATION COMPLETE — awaiting owner acceptance.

- SIMULATION writer/parser implemented in `core/src/snapshot.cpp` with the
  3104-byte frozen layout (`tick`, `seed`, Physiology/Flora/Environment tuning,
  `active_organisms`, 32×91 organism slots), Uniform counter at `+87`.
- Free/Retired counters require `0`; Active counters restore exactly, including
  `0xFFFFFFFF`. Eat semantics and wrapping unchanged.
- Cross-section ownership added: Body↔Organism and Item↔Inventory, reusing the
  Core inventory-ownership validator; noncanonical empty Inventory entries are
  rejected. Deferred boundary of the 1.2.4.3 prefix is preserved.
- Full-prefix pipeline: WORLD → ITEMS → cross-check → PLANTS (deferred) →
  SIMULATION (restores tuning) → ownership → full Plant/tuning validation →
  overlay rebuild → atomic output assignment. Non-default valid tuning is not
  rejected; Plant/tuning mismatches return `InvalidFlora`.
- New tests: S 15 + U 12 + T 5 + R 9 (743/743 total under GCC, Clang,
  ASan/UBSan).
- Evidence recorded under `evidence/stage-05-b/phase-1.2.4.4/`.
- Desktop CTest 3/3, MinGW cross build and Windows package succeed.
- Scope held: no CONTROLLER/FUNGI, no public v3 restore API, no changes to
  WORLD/ITEMS/PLANTS/container layout, public Snapshot API or `state_hash_v3`.
  Phase 1.2.4.5 not started.

### 13.8 Phase 1.2.4.4-T status — Uniform counter continuation

Status: TEST COMPLETE — awaiting owner acceptance.

- Added test-only behavioral regression
  `snapshot_v3_uniform_counter_continuation` in
  `tests/test_snapshot_v3_full_prefix.cpp`.
- Continuous reference vs. restored-from-prefix branches process one identical
  Eat attempt; both select the same Plant segment (verified by
  `index = (counter_before + slot) % edible_count`), lose the same 250 tissue,
  lose the same biomass and spend the same energy.
- Counter increments exactly once, including `0xFFFFFFFF → 0`.
- Full suite: 744/744 under GCC, Clang, ASan/UBSan; GCC CTest 2/2, Clang 2/2,
  ASan 2/2, Desktop 3/3; MinGW cross build and Windows package succeed.
- No production code, layout, formula, tuning, Eat behavior or `state_hash_v3`
  changed. Evidence under `evidence/stage-05-b/phase-1.2.4.4-t/`. Phase
  1.2.4.5 not started.

### 13.9 Phase 1.2.4.5 status — CONTROLLER + transactional full restore + v3 hash

Status: IMPLEMENTATION COMPLETE — awaiting owner acceptance.

- CONTROLLER section (148384 bytes, 32×4637 slots, 128 neurons, 192 synapses)
  writer/parser implemented with explicit little-endian field serialization.
- Factory identity: 0 = schema-3 default, 1 = schema-2 historical default;
  other build identities → `UnsupportedFactory`. Bound schema is `(2,2)` or
  `(3,3)`; Empty/Failed are `(1,1)`; schema-1 Bound is rejected.
- Internal transactional full restore: WORLD → ITEMS → cross-check → PLANTS
  structural → SIMULATION → CONTROLLER → ownership → Plant/tuning → overlay →
  header/hash consistency → `SnapshotAccess::swap_sessions`. FUNGI present is
  rejected with `SchemaMismatch`. Target unchanged on every failure.
- Derived Plant overlay is excluded from `state_hash_v3`. The final ordered
  contract is recorded in `evidence/stage-05-b/phase-1.2.4.5/STATE_HASH_V3.md`
  (Simulation sub-hash, controller sub-hash with all capacity slots, combined
  session hash version 3; FNV-1a64 LE).
- New tests: 16 CONTROLLER + 6 hash + 2 behavioral. Total 768/768 under GCC,
  Clang, ASan/UBSan; GCC CTest 2/2, Clang 2/2, ASan 2/2, Desktop 3/3; MinGW
  cross build and Windows package succeed.
- Public `Simulation::state_hash`, `SimulationSession::state_hash` and
  `NeuralController::state_hash` semantics unchanged; no public partial restore
  API added; `snapshot.h` unchanged. WORLD/ITEMS/PLANTS/SIMULATION layouts
  unchanged. No FUNGI implementation or Viewer Save/Load UI. Phase 1.2.4.6 not
  started.

Final ordered `state_hash_v3` contract (FNV-1a64, little-endian):

- Combined session hash: `u16 3`, `u8 initialized`, `u64 config.seed`,
  `"SIMU"`, `u64 simulation_state_hash_v3`, `"NEUR"`,
  `u64 controller_state_hash_v3`.
- Simulation sub-hash: `Simulation::state_hash()` (world/tick/21 physiology
  tuning/organism slots) then Active Uniform counters in slot order, `u64
  seed`, FloraTuning fields, EnvironmentTuning fields, Plant slots
  (state/generation + Active payload/segments). Derived overlay excluded.
- Controller sub-hash: `"NCTR"`, `u16 3`, `u8 factory_kind` (0 schema3,
  1 schema2, 0xFF other), `u64 factory.seed`, then 32 slots each with
  state/organism/counts/revision/schemas, all 128 neurons and all 192 synapses.
- Full detail and known vectors: `evidence/stage-05-b/phase-1.2.4.5/STATE_HASH_V3.md`.

### 13.10 Phase 1.2.4.6 status — Finalization, evidence, no-consumer baselines

Status: FINALIZATION/AUDIT COMPLETE — awaiting owner acceptance.

- Audited NWS3 container, WORLD/ITEMS/PLANTS/SIMULATION/CONTROLLER layouts,
  transactional restore, atomic `swap_sessions`, and `state_hash_v3` against the
  frozen contract; no production defect or format/layout/hash mismatch found.
- No-consumer baselines recorded in
  `evidence/stage-05-b/phase-1.2.4.6/NO_CONSUMER_BASELINES.md`: Plant
  suitability feeds Flora growth/regen; plant sensors encode schema3 channels
  but the default schema-3 network has no synapses so default neural actions are
  no-ops; Plant Eat and Growth/Regeneration are implemented consumers; Fungi,
  Viewer Save/Load and public v3 restore are absent/deferred.
- Traceability matrix, documentation audit, final audit and final report created
  under `evidence/stage-05-b/phase-1.2.4.6/`.
- Regression re-run: 768/768 Core tests (GCC, Clang, ASan/UBSan); GCC/Clang/ASan
  CTest 2/2; Desktop CTest 3/3; MinGW cross build and Windows package succeeded.
- Documentation statuses reconciled in roadmap, stages README, Stage 05 design
  §23/§17 and architecture docs. Owner-accepted phases recorded: 1.2.4.1,
  1.2.4.2, 1.2.4.3, 1.2.4.5 (Windows Runtime 1.2.4.5 owner-checked); 1.2.4.4 and
  1.2.4.4-T evidence present. Stage 05-B acceptance not declared; Phase 1.2.4.6
  awaits owner review.

---

## 14. Owner decisions C1–C6 — APPROVED

Настоящий раздел фиксирует утверждённые владельцем решения. Он заменяет
прежние формулировки «owner decision required» и «blocking conflict» в этом
документе.

### C1 — ItemKind — APPROVED

- В Phase 1.2.4.2 поддерживаются только существующие runtime kinds:
  - `TestFood = 0`;
  - `TestMaterial = 1`.
- `Fruit`, `Seed`, `Spore`, `Mushroom` остаются **зарезервированными
  значениями будущего frozen design**.
- Текущий runtime validator не должен принимать значения `2..5`, пока
  соответствующая семантика не реализована.
- Новые ItemKind не добавляются и Item semantics в этой фазе не меняются.
- Следствие: v3 ITEMS parser в 1.2.4.2 принимает Active `kind` только 0/1;
  значения `2..5` возвращают `InvalidWorld`.

### C2 — Cave — APPROVED

- Сохраняется текущая v2 validation semantics.
- Нулевые `cave.width` и/или `cave.height` допустимы.
- Координаты и прямоугольник должны оставаться в пределах World.
- Проверки границ выполняются безопасной арифметикой без signed overflow.
- Дополнительная nonempty-cave validation не вводится.

### C3 — Cross-section validation — APPROVED

- Phase 1.2.4.2 проверяет только инварианты WORLD и ITEMS.
- Plant occupancy и Plant/Item compatibility проверяются после реализации
  PLANTS в Phase 1.2.4.3.
- Carried Item ownership и Body/Organism ownership проверяются после
  реализации SIMULATION в Phase 1.2.4.4.
- Публичный partial restore не вводится.
- WORLD+ITEMS не считаются самостоятельно полностью восстановленной
  `SimulationSession`.

### C4 — Heap and staging — APPROVED

- Внутренние WORLD/ITEMS parser helpers не должны требовать временных
  heap-буферов размера секции.
- Полный transactional restore реализуется позднее через staging session.
- Для PC-only Snapshot restore допускается allocation, необходимая для
  staging.
- Это разрешение не переносится на Core hot path или MCU runtime.
- ESP32-C6 не обязан выполнять полный Snapshot restore.

### C5 — Error mapping — APPROVED

- Ошибки валидации WORLD и ITEMS возвращают существующий
  `SnapshotError::InvalidWorld`.
- `InvalidItem` и другие новые `SnapshotError` в Phase 1.2.4.2 не добавляются.
- Различение ошибок контейнера и ошибок payload сохраняется там, где это уже
  предусмотрено API.

### C6 — Future Item semantics — APPROVED

- Описания `Fruit`/`Seed`/`Spore`/`Mushroom` в frozen design являются будущей
  семантикой.
- Они не означают, что соответствующие runtime kinds уже реализованы.
- Документация Phase 1.2.4.2 явно разделяет текущие поддерживаемые значения
  (`TestFood`, `TestMaterial`) и будущие зарезервированные значения
  (`Fruit`, `Seed`, `Spore`, `Mushroom`).
- Биологическая функциональность ради Snapshot не добавляется.

### 14.1 Влияние на план

Все C1–C6 считаются закрытыми для целей Phase 1.2.4.2 planning. Открытым
остаётся только будущий `state_hash_v3` contract (1.2.4.4/1.2.4.5), который
не входит в 1.2.4.2. Реализация Phase 1.2.4.2 (1.2.4.2.1–1.2.4.2.4) завершена
и ожидает приёмки владельцем.

---

## 15. Итоговые выводы аудита

1. WORLD payload 1364+C полностью соответствует фактическим persistent
   полям World: cave, cells, 64 body slots, active_bodies.
2. ITEMS payload 9732 полностью соответствует `active_items + 256*38`.
3. Overlay/overlay_scratch derived; Items/World counts persistent; ownership
   является cross-section, а не ITEMS-local.
4. NWS3 frozen layout не требует изменения размеров, offsets, IDs, порядка,
   CRC или flags.
5. WORLD+ITEMS parser helpers могут работать без temp heap-буферов размера
   секции; для PC-only полного restore допускается staging allocation, но не
   в Core hot path/MCU (C4).
6. Phase 1.2.4.2 не даёт публичный partial restore; полный restore — 1.2.4.5
   (C3).
7. ItemKind policy зафиксирована: текущий runtime принимает только
   `TestFood=0`/`TestMaterial=1`; `2..5` зарезервированы и отвергаются (C1/C6).
8. Cave validation сохраняет v2 semantics, включая нулевые width/height, с
   безопасными границами (C2).
9. WORLD/ITEMS ошибки возвращают `SnapshotError::InvalidWorld`; новый
   `InvalidItem` не добавляется (C5).
10. C1–C6 APPROVED; открытым для будущих фаз остаётся только `state_hash_v3`.

Phase 1.2.4.2 (1.2.4.2.1–1.2.4.2.4) реализована и ожидает приёмки владельцем.
WORLD/ITEMS helpers и joint staging seam реализованы в `core/src/snapshot.cpp`;
hardening evidence сохранён в `evidence/stage-05-b/phase-1.2.4.2/`. NWS3 binary
contract не изменялся; Phase 1.2.4.3 не начиналась.
