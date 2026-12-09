# Stage 04.6 — Snapshot v2 Design Freeze

**Статус:** DESIGN FROZEN. Реализация не начата. Commit не создавался.
Snapshot v2 становится единственным актуальным форматом; v1 reader/writer,
миграция, конвертер и диагностическое чтение v1 не реализуются.

Документ основан на аудите реальных исходников commit
`f1a223a5d101d38f67746bbb64aa0663ab5c4a15` (Stage 04.5).

## 1. Аудит текущего состояния

### 1.1 Контрольная точка

- branch `main`, HEAD `f1a223a5d101d38f67746bbb64aa0663ab5c4a15`, рабочее дерево
  чистое до начала design-работы; код и тесты не менялись.
- Stage 04.5 принят; Stage 04.6 не начат.

### 1.2 Текущий публичный API (`core/include/neuralworld/snapshot.h`)

```text
SnapshotError snapshot_measure(const SimulationSession&, uint64_t& size) noexcept;
SnapshotError snapshot_write(const SimulationSession&, SnapshotSink&) noexcept;
SnapshotError snapshot_validate(SnapshotSource&, SnapshotInfo&) noexcept;
SnapshotError snapshot_restore(SnapshotSource&, SimulationSession&) noexcept;
```

`SnapshotSink`/`SnapshotSource` — callback-интерфейсы без OS/filesystem.
`SnapshotInfo` содержит `format_version`, `factory_kind`, `reserved`, schema
versions, world dims/cell_count, factory_seed, config_seed, tick_count,
simulation/controller/state hashes. API-сигнатуры в v2 не меняются.

### 1.3 Текущий формат v1 (фактические размеры)

| Часть | Размер |
|---|---:|
| Header | 108 B |
| World section | 1364 B + `cell_count` |
| Simulation section | 1548 B |
| Controller section | 123808 B |
| Footer CRC32 | 4 B |
| **Total** | **126832 B + `cell_count`** |

v1 header fields (`parse_header`): magic `0x3553574E` ("NWS5"), version u16=1,
header_size u16=108, flags u32, total_size u64, world/simulation/controller
section sizes u32, width/height/cell_count u32, input/output schema u32=1,
factory_kind u16, reserved u16, factory_seed u64, config_seed u64, tick u64,
simulation_hash u64, controller_hash u64, state_hash u64, header CRC32 u32.

v1 world: cave 4×i32, cells `u8[cell_count]`, 64 body slots ×21 B
(state u8, generation u32, body 4×i32), active_bodies u32.

v1 simulation: tick u64, 8 base tuning i32, active_organisms u32, 32 organism
slots ×47 B (state u8, generation u32, id 2×u32, body 2×u32, energy/max/health/
max 4×i32, age u64, alive u8, intent u8). Нет fatigue, inventory, extended tuning.

v1 controller: 32 slots ×3869 B = state u8 + organism 2×u32 + active_neurons u16
+ active_synapses u16 + topology_revision u64 + schema 2×u32 + **64** neurons
×12 B + 192 synapses ×16 B.

v1 footer: CRC32/ISO-HDLC над header+секциями; в header есть отдельный CRC32
над первыми 104 байтами header.

### 1.4 Полный перечень состояния, обязанного пережить Snapshot/Restore

Источники: `SimulationSession`, `Simulation`, `World`, `Organism`, `Item`,
`NeuralController`, `Network`.

Точное бинарное представление, offsets и размеры каждого поля — в §2; правила
валидации — в §4. Ниже перечислен полный набор состояния и его связь с hash.

**Session / Config**

| Поле | Источник | Тип | Обязательность | Hash/Restore |
|---|---|---|---|---|
| `config_.seed` | `Config` | u64 | да | входит в session hash; восстанавливается |
| `config_.log_level` | `Config` | enum u8 (0..4) | да | не входит в hash; восстанавливается для полноты |
| `config_.world_width/height` | `Config` | u32×2 | да | world hash (dims); target должен совпадать |
| `tuning_` | `SimulationSession` | `PhysiologyTuning` 21×i32 | да | входит в sim hash через `Simulation::tuning_`; при restore копируется в session |
| `initialized_` | `SimulationSession` | bool u8 | да | входит в session hash (u8=1) |

**World**

| Поле | Источник | Тип | Hash |
|---|---|---|---|
| `width_`, `height_` | `World` | u32×2 | да |
| `start_cave_` | `World` | 4×i32 | да |
| `cells_` | `World` | `CellType[cell_count]` u8 | да |
| `body_slots_[64].state/generation` | `World` | u8/u32 | да |
| `body_slots_[64].body` | `World` | 4×i32 | только Active |
| `active_bodies_` | `World` | u32 | нет; восстанавливается и валидируется |
| `item_slots_[128].state/generation` | `World` | u8/u32 | да (если registry non-pristine) |
| `item_slots_[128].item` | `World` | `Item` (id, value, x, y) | да (id не входит, value/x/y/carried входят) |
| `item_slots_[128].carried` | `World` | bool u8 | да (если non-pristine) |
| `active_items_` | `World` | u32 | нет; восстанавливается и валидируется |

**Simulation / Organism**

| Поле | Источник | Тип | Hash |
|---|---|---|---|
| `tick_count_` | `Simulation` | u64 | да |
| `tuning_` | `Simulation` | 21×i32 (см. §2.5) | да |
| `organism_slots_[32].state/generation` | `Simulation` | u8/u32 | да |
| `organism.id` | `Organism` | 2×u32 | да (Active) |
| `organism.body` | `Organism` | 2×u32 | да (Active) |
| `phys.energy/max_energy/health/max_health` | `Physiology` | 4×i32 | да |
| `phys.fatigue/max_fatigue` | `Physiology` | 2×i32 | да |
| `phys.age_ticks` | `Physiology` | u64 | да |
| `phys.alive` | `Physiology` | bool u8 | да |
| `organism.intent` | `Organism` | enum u8 | да |
| `inventory.slots()[4]` | `Inventory` | 4×ItemId (2×u32) | да |
| `active_organisms_` | `Simulation` | u32 | нет; восстанавливается и валидируется |

**NeuralController / Network**

| Поле | Источник | Тип | Hash |
|---|---|---|---|
| `factory_.seed` | `NeuralController` | u64 | да |
| `factory_.build` | `NeuralController` | function pointer | нет; только default factory (`factory_kind=0`) |
| `slots_[32].state` | `NeuralController` | enum u8 | да |
| `slots_[32].organism` | `NeuralController` | 2×u32 | да |
| `network.neurons_[96]` | `Network` | 96×(u16,u16,i16,i16,u8,u8,u8,u8) | да |
| `network.synapses_[192]` | `Network` | 192×(u16×6,i16,u8,u8) | да |
| `active_neurons_`, `active_synapses_` | `Network` | u16×2 | да |
| `topology_revision_` | `Network` | u64 | да |
| `input_schema_version_`, `output_schema_version_` | `Network` | u32×2 | да |

### 1.5 Чего не хватает в v1 и чем v1 это компенсировал

Отсутствуют: полный item registry (`ItemId`, generation, state, `ItemValue`,
x/y, carried, `active_items`), Inventory (4 `ItemId` на организм), fatigue и
max_fatigue, все 13 extended tuning-полей, нейроны слотов 64..95 (v1 пишет
только 64), schema 2, `log_level`, non-default factory, item ownership.

Временные компенсации v1 (должны быть удалены в v2):
`stage04_2_snapshot_compatible` отклоняет non-default extended tuning, любую
fatigue, непустой Inventory, schema≠1, занятые neuron slots 64..95 и
non-default factory; `item_registry_is_pristine()` отклоняет любую item history.
Поэтому v1 пригоден только для «legacy pristine» сессии и не может сохранить
реальную Stage 04.5 сессию.

### 1.6 Текущая atomicity-проблема

Текущий `snapshot_restore` пишет прямо в `out_session` во время parse и при
ошибке делает `initialized_ = false`, уничтожая прежнее состояние. Тесты
`snapshot_source_footer_change_between_passes_invalidates_target` и подобные
фиксируют это поведение. Требование Stage 04.6 — при любой ошибке `out_session`
остаётся ровно в исходном состоянии; это требует staging-стратегии (§3).

## 2. Бинарный формат v2

### 2.1 Константы

```text
kSnapshotMagicV2             = 0x3253574E   // bytes 'N','W','S','2', LE u32
kSnapshotMagicV1             = 0x3553574E   // bytes 'N','W','S','5'
kSnapshotFormatVersion       = 2
kSnapshotHeaderSize          = 128
kSnapshotWorldFixedSize      = 1364
kSnapshotItemSlotSize        = 38
kSnapshotItemSectionSize     = 4868        // 128*38 + 4
kSnapshotOrganismSlotSize    = 87
kSnapshotSimulationSectionSize = 2880
kSnapshotNeuronSize          = 12
kSnapshotSynapseSize         = 16
kSnapshotControllerSlotSize  = 4253        // 29 + 96*12 + 192*16
kSnapshotControllerSectionSize = 136096    // 32 * 4253
kSnapshotFooterSize          = 4
kSnapshotFixedSize           = 145340      // без cells
```

`kMaxBodies=64`, `kMaxItems=128`, `kMaxOrganisms=32`,
`kMaxNeuronsPerNetwork=96`, `kMaxSynapsesPerNetwork=192`.

Порядок секций фиксированный, section IDs не используются:
`Header → World → Items → Simulation → Controller → Footer`.

### 2.2 Header (128 байт)

| Offset | Size | Field | Encoding | Validation |
|---:|---:|---|---|---|
| 0 | 4 | magic | u32 LE `0x3253574E` | иначе `InvalidMagic`; `0x3553574E` → `UnsupportedVersion` |
| 4 | 2 | format_version | u16 | ровно 2, иначе `UnsupportedVersion` |
| 6 | 2 | header_size | u16 | ровно 128, иначе `UnsupportedVersion` |
| 8 | 4 | flags | u32 | 0 |
| 12 | 8 | total_size | u64 | равно `145340 + cell_count` |
| 20 | 4 | world_section_size | u32 | `1364 + cell_count` |
| 24 | 4 | item_section_size | u32 | 4868 |
| 28 | 4 | simulation_section_size | u32 | 2880 |
| 32 | 4 | controller_section_size | u32 | 136096 |
| 36 | 4 | world_width | u32 | >0, `width*height == cell_count` |
| 40 | 4 | world_height | u32 | >0 |
| 44 | 4 | cell_count | u32 | `<= kMaxWorldCells`, `== width*height` |
| 48 | 4 | input_schema_version | u32 | ровно 2 |
| 52 | 4 | output_schema_version | u32 | ровно 2 |
| 56 | 2 | factory_kind | u16 | ровно 0 (default factory) |
| 58 | 1 | log_level | u8 | 0..4 |
| 59 | 1 | reserved0 | u8 | 0 |
| 60 | 8 | factory_seed | u64 | любое; входит в controller hash |
| 68 | 8 | config_seed | u64 | любое; входит в session hash |
| 76 | 8 | tick_count | u64 | равно tick в Simulation section |
| 84 | 8 | simulation_hash | u64 | равно вычисленному |
| 92 | 8 | controller_hash | u64 | равно вычисленному |
| 100 | 8 | state_hash | u64 | равно session hash |
| 108 | 16 | reserved1 | bytes | всё 0 |
| 124 | 4 | header_crc32 | u32 | CRC32/ISO-HDLC над header[0..124) |

### 2.3 World section

База `W = 128`; размер `1364 + cell_count`.

| Offset от W | Size | Field | Encoding |
|---:|---:|---|---|
| 0 | 4 | cave.x | i32 |
| 4 | 4 | cave.y | i32 |
| 8 | 4 | cave.width | i32 |
| 12 | 4 | cave.height | i32 |
| 16 | `cell_count` | cells | u8 (`0=Empty`, `1=Soil`) |
| `16+cell_count` | 64×21 | body slots | см. ниже |
| `16+cell_count+1344` | 4 | active_bodies | u32 |

Body slot (21 B, `B = W+16+cell_count+slot*21`): state u8, generation u32,
body.x i32, body.y i32, body.width i32, body.height i32.

### 2.4 Item section

База `I = 128 + 1364 + cell_count`; размер 4868.

Item slot (38 B, `J = I+slot*38`):

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | state u8 (`0 Free,1 Active,2 Retired`) |
| 1 | 4 | generation u32 |
| 5 | 4 | item.id.slot u32 |
| 9 | 4 | item.id.generation u32 |
| 13 | 1 | value.category u8 |
| 14 | 1 | value.kind u8 |
| 15 | 2 | value.quantity u16 |
| 17 | 4 | value.unit_mass i32 |
| 21 | 4 | value.unit_nutrition i32 |
| 25 | 2 | value.freshness u16 |
| 27 | 2 | value.decay_per_tick u16 |
| 29 | 4 | item.x i32 |
| 33 | 4 | item.y i32 |
| 37 | 1 | carried u8 (0/1) |

`active_items` u32 лежит в `I+4864`.

### 2.5 Simulation section

База `S = I + 4868`; размер 2880.

| Offset от S | Size | Field |
|---:|---:|---|
| 0 | 8 | tick_count u64 |
| 8 | 84 | tuning[21] i32 |
| 92 | 4 | active_organisms u32 |
| 96 | 32×87 | organism slots |

Порядок `tuning[21]` (по порядку полей `PhysiologyTuning`):
`default_max_energy, default_max_health, initial_energy, initial_health,
basal_cost_per_tick, starvation_damage_per_tick, regeneration_per_tick,
move_cost_per_tick, max_fatigue, initial_fatigue, fatigue_per_move,
fatigue_per_carried_mass, fatigue_recovery_per_tick, carry_cost_per_mass,
eat_action_cost, base_carry_mass, pickup_action_cost, drop_action_cost,
fatigue_cost_at_max, rest_energy_cost_per_tick, rest_recovery_per_tick`.

Organism slot (87 B, `O = S+96+slot*87`): state u8, generation u32,
id.slot u32, id.generation u32, body.slot u32, body.generation u32,
energy i32, max_energy i32, health i32, max_health i32, fatigue i32,
max_fatigue i32, age_ticks u64, alive u8, intent u8,
inventory[4] × (id.slot u32, id.generation u32).

### 2.6 Controller section

База `C = S + 2880`; размер 136096.

Controller slot (4253 B, `K = C+slot*4253`):

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | state u8 (`0 Empty,1 Bound,2 Failed`) |
| 1 | 4 | organism.slot u32 |
| 5 | 4 | organism.generation u32 |
| 9 | 2 | active_neurons u16 |
| 11 | 2 | active_synapses u16 |
| 13 | 8 | topology_revision u64 |
| 21 | 4 | input_schema u32 |
| 25 | 4 | output_schema u32 |
| 29 | 96×12 | neurons |
| 1181 | 192×16 | synapses |

Neuron (12 B): id.slot u16, id.generation u16, bias_q8_8 i16, output_q8_8 i16,
kind u8, activation u8, channel u8, flags u8.

Synapse (16 B): id.slot u16, id.generation u16, from.slot u16,
from.generation u16, to.slot u16, to.generation u16, weight_q8_8 i16,
flags u8, reserved u8.

### 2.7 Footer и CRC

- `footer` (4 B, offset `F = C+136096`) = CRC32/ISO-HDLC над всеми байтами
  `[0, F)` (header + все секции).
- `header_crc32` в header покрывает `[0,124)`.
- Используется существующий `Crc32IsoHdlc` (poly `0xEDB88320`, init
  `0xFFFFFFFF`, final xor `0xFFFFFFFF`).
- Per-section CRC не вводятся: единственный footer CRC покрывает всё; тесты
  коррупции каждого участка проверяют `BadChecksum`.

### 2.8 Total size и offsets

```text
world_offset      = 128
items_offset      = 128 + 1364 + cell_count          = 1492 + cell_count
simulation_offset = items_offset + 4868              = 6360 + cell_count
controller_offset = simulation_offset + 2880         = 9240 + cell_count
footer_offset     = controller_offset + 136096       = 145336 + cell_count
total_size        = footer_offset + 4                = 145340 + cell_count
```

`cell_count = width*height` (u64), `>0`, `<= kMaxWorldCells (1048576)`.
Максимальный total = `145340 + 1048576 = 1193916` байт (< 2^32). Все
section offsets/sizes считаются в u64 и проверяются на границы; в header
section sizes хранятся u32 и проверяются на точное равенство.

Примеры: 256×128 (`cell_count=32768`): offsets 128 / 34260 / 39128 / 42008 /
178104, total 178108. 16×16 (`256`): 128 / 1748 / 6616 / 9496 / 145592, total
145596. 1024×1024 (`1048576`): total 1193916.

### 2.9 Каноническое представление слотов

- **Body Free**: state=0, generation `< 0xFFFFFFFF`, body `{0,0,1,1}`.
  **Retired**: state=2, generation=`0xFFFFFFFF`, body `{0,0,1,1}`.
  **Active**: state=1, generation `1..0xFFFFFFFE`, body `width,height>0`,
  in bounds, cells Empty, без overlap, ровно один Active organism-владелец,
  тело 3×3.
- **Item Free**: state=0, generation `< 0xFFFFFFFF`, канонический `Item{}`
  (id slot=`0xFFFFFFFF`, gen=0; value zeros: category Food=0, kind TestFood=0;
  x=y=0; carried=0). **Retired**: state=2, generation=`0xFFFFFFFF`, тот же
  канонический `Item{}`. **Active**: state=1, generation `1..0xFFFFFFFE`,
  `item.id.slot==slot`, `item.id.generation==generation`,
  `item_value_is_valid`, x/y in bounds, carried∈{0,1}; ground item — cell Empty,
  без body и другого ground item в этой клетке.
- **Organism Free**: state=0, generation `< 0xFFFFFFFF`, канонический
  `Organism{}` (id {0,0}; body {`0xFFFFFFFF`,0}; phys zeros, `max_fatigue=100000`;
  alive=0; intent=None; inventory 4×invalid). **Retired**: state=2,
  generation=`0xFFFFFFFF`, тот же canonical. **Active**: state=1, generation
  `1..0xFFFFFFFE`, id совпадает со slot/generation, body Active 3×3,
  `physiology_is_valid`, alive=1, intent valid, inventory canonical/valid.
- **Controller Empty**: state=0, organism {0,0}, active_neurons=0,
  active_synapses=0, revision=0, schema=(1,1), `network.validate()` ok.
  **Failed**: state=2, organism.slot==slot, generation≥1, те же нулевые counters,
  schema=(1,1). **Bound**: state=1, organism.slot==slot, generation≥1,
  schema=(2,2), counters/revision как в данных, `network.validate()` ok.
  Для empty neuron/synapse slots `id.generation` может быть любым (история
  сохраняется `Network::clear()`); payload обязан быть каноническим. Bound/
  Failed/Empty slots могут ссылаться на уже удалённый организм — это валидное
  stale-состояние, cross-check с Active organism не требуется.

### 2.10 Кодирование

- Все целые — little-endian, two's complement для signed; signed пишется как
  соответствующий unsigned bit pattern.
- Enum/bool — u8; bool строго 0/1.
- Padding отсутствует: поля пишутся по одному в фиксированном порядке.
- Reserved bytes: header reserved0/reserved1 = 0; synapse `reserved` = 0;
  neuron `flags` = 0 для активных; неиспользуемые neuron/synapse slots должны
  иметь канонический payload.

## 3. Restore и atomicity

### 3.1 Target readiness (read-only предусловие)

`out_session` должен быть инициализированной pristine-сессией:

- `initialized_ == true`, default factory;
- session tuning == simulation tuning;
- world width/height/cell_count совпадают с header (World cells уже нужного
  размера);
- `tick_count == 0`, нет Active organism/body/item, `item_registry_is_pristine`,
  все controller slots Empty (active/syn/rev = 0);
- Retired/Free slots с generation history допускаются.

Tuning, `config.seed`, `log_level`, `factory.seed` target могут отличаться — они
перезаписываются из snapshot. При несоответствии — `TargetMismatch`, target не
меняется.

### 3.2 Atomicity: staging session + swap

`SimulationSession` non-copyable/non-movable; его размер 146728 B
(`sizeof(SimulationSession)`), поэтому staging нельзя держать на стеке MCU.
Стратегия:

1. Выделить staging `SimulationSession` через `new (std::nothrow)` (PC-only
   snapshot path). При неудаче — `IoError`, target не меняется.
2. Полностью распарсить и провалидировать snapshot в staging, включая
   `World::cells_` (resize `cell_count`), body/item/organism/controller,
   все cross-reference проверки и финальные hashes.
3. Только после полного успеха атомарно заменить содержимое `out_session`
   через новый private `SnapshotAccess::swap_sessions(a,b) noexcept`
   (поэлементный `std::swap` членов `config_`, `tuning_`, `simulation_`,
   `controller_`, `initialized_`). `std::vector` move/swap с
   `std::allocator` — noexcept; это проверяется `static_assert`.
4. Удалить staging.

Реализация добавляет в `SnapshotAccess` private read-only item accessors
(state/generation/Item/carried/active_items), mutable staging accessors
(width/height/cells/item slots/active_items) и
`swap_sessions(SimulationSession&, SimulationSession&) noexcept`. Публичный
Snapshot API при этом не меняется.

Любая ошибка на шагах 1–2 → staging удаляется, `out_session` не тронут. Это
гарантирует атомарность при truncation, CRC/hash ошибках, invalid данных,
source mutation и I/O ошибке. Game-сессия в target остаётся рабочей.

### 3.3 Порядок чтения/валидации (restore)

1. `target_is_ready_v2(out_session)` (без записи).
2. Проверить source callbacks (`read`, `size`, `rewind`), получить size,
   `rewind`.
3. Прочитать header (128 B), проверить magic/version/header_size/flags/
   reserved/factory_kind/log_level/schemas/log_level, dims/cell_count,
   section sizes, total_size==source_size, header CRC.
4. Вычислить offsets; проверить границы в u64; выделить staging.
5. Установить staging config (seed, log_level, width, height), world dims,
   resize cells (bad_alloc → `IoError`).
6. Parse World → validate body slots/cells/cave/active_bodies → partial world hash.
7. Parse Items → validate item slots/values/positions/active_items → завершить
   world hash (учесть pristine special case) → сравнить.
8. Parse Simulation → validate tuning/organisms/physiology/inventory → проверить
   body ownership и глобальный item/inventory ownership → вычислить sim hash.
9. Parse Controller → validate slots/networks/counters/generations → вычислить
   controller hash.
10. Прочитать footer; проверить `offset==total_size` и footer CRC над `[0,F)`.
11. Сравнить header simulation/controller/state hashes с вычисленными; вычислить
    session hash с `initialized=1`, `config.seed`; проверить
    `staging.state_hash() == header.state_hash`.
12. `swap_sessions(out_session, *staging)`; удалить staging; `None`.

`snapshot_validate` использует тот же parser в staging и возвращает
`SnapshotInfo`, затем staging удаляется; target отсутствует. Публичный
`snapshot_restore` не доверяет предыдущему `snapshot_validate` и валидирует
источник заново.

### 3.4 Source mutation

Чтение в staging single-pass: если source меняется во время restore, CRC/hash
или структурная проверка падают; staging отбрасывается, target не меняется.
Отдельного «validation pass, затем apply pass» больше нет, поэтому окно
TOCTOU между validate и apply отсутствует. `snapshot_validate` и
`snapshot_restore` — независимые операции; restore всегда re-валидирует.

### 3.5 Ошибки и mapping

| Ситуация | SnapshotError |
|---|---|
| magic NWS5/v1 | `UnsupportedVersion` |
| неизвестный magic | `InvalidMagic` |
| version != 2 / header_size != 128 | `UnsupportedVersion` |
| flags/reserved/log_level invalid | `SchemaMismatch` |
| factory_kind != 0 | `UnsupportedFactory` |
| dims/cell_count/section sizes/total size | `InvalidWorld` / `SchemaMismatch` |
| source size mismatch | `SourceSizeMismatch` |
| truncation | `Truncated` |
| header/footer CRC | `BadChecksum` |
| extra bytes after footer | `BadChecksum` / `SchemaMismatch` |
| invalid item registry | `InvalidWorld` |
| invalid item/inventory ownership | `InvalidOrganism` |
| invalid organism/body/physiology | `InvalidOrganism` / `InvalidWorld` |
| invalid controller binding | `InvalidBinding` |
| invalid network/neuron/synapse | `InvalidNetwork` |
| computed hash mismatch | `HashMismatch` |
| target not pristine/dims mismatch | `TargetMismatch` |
| allocation/I/O | `IoError` |
| uninitialized session for measure/write | `InvalidSession` |

### 3.6 Overflow / memory

- `width*height` считается в u64; `cell_count` u32; `cell_count <= kMaxWorldCells`.
- `total_size = 145340 + cell_count` в u64, проверяется; максимум 1193916.
- Section sizes u32; world size `1364+cell_count` проверяется `<= UINT32_MAX`
  (гарантировано max).
- Staging: 146728 B + `cells_` (<= 1 MiB). Snapshot — PC-only; Core не получает
  OS/filesystem зависимостей. В hot path симуляции и в measure/write
  динамической памяти не добавляется; allocation возможен только в restore/
  validate (staging) и в существующем `World::cells_`.

## 4. Правила валидации (сводка)

- Header: magic/version/header_size/flags/reserved/factory_kind/log_level/
  schemas; dims*height==cell_count; section sizes/total size; header CRC.
- World: cave bounds; cells enum; body slot state enum; Active gen≥1, body
  in-bounds/non-overlap/on-Empty cells, 3×3, owned; Free/Retired canonical;
  active_bodies==count.
- Items: state enum; Active gen 1..MAX-1, id matches, `item_value_is_valid`,
  x/y in-bounds, carried 0/1; ground cell Empty и без body/другого item;
  Free/Retired canonical `Item{}`; active_items==count.
- Simulation: tick==header; tuning valid (21 fields), tuning==session tuning;
  organism state enum; Active gen≥1, id matches, body Active 3×3, physiology
  valid+alive, intent valid; inventory entries canonical/valid; Free/Retired
  canonical `Organism{}`; active_organisms==count; каждый Active body принадлежит
  ровно одному Active organism; каждый Active organism body принадлежит ему.
- Ownership: каждый carried Active item принадлежит ровно одному Inventory slot;
  каждый valid Inventory ItemId ссылается на Active carried item; ground item не
  в Inventory; нет дублей; нет orphan carried/ground mismatch.
- Controller: state enum; Empty organism {0,0}, counters/rev 0, schema (1,1);
  Failed organism.slot==slot/gen≥1, counters/rev 0, schema (1,1); Bound
  organism.slot==slot/gen≥1, schema (2,2), `network.validate()`, counters match;
  empty neuron/synapse payload canonical (id.generation unrestricted); active
  neuron flags 0, synapse reserved 0; factory_kind 0.
- Hash: computed world/simulation/controller/session hashes must equal header.
- SnapshotInfo: format_version=2, schema versions 2, dims/seeds/tick/hashes из
  header.

## 5. Тестовая матрица

| # | Категория | Сценарий | Ожидание |
|---:|---|---|---|
| 1 | Roundtrip | empty/pristine session | bytes identical, hash match |
| 2 | Roundtrip | populated world (bodies, tick) | identical bytes/hash |
| 3 | Items | ground items разных категорий | ItemId/value/pos/hash preserved |
| 4 | Items | carried items + Inventory | ownership, Inventory preserved |
| 5 | Items | Food freshness/decay | freshness/decay preserved |
| 6 | Items | death inventory drop scenario | ground items + inventory consistent |
| 7 | Tuning | все 21 поля, включая Stage 04.5 | exact tuning + hash |
| 8 | Fatigue/Rest | fatigue, intent, max_fatigue | preserved; продолжение Rest |
| 9 | Controller | все 32 slots, Bound/Failed/Empty | preserved |
| 10 | Controller | полная schema2 сеть (96 neurons, 192 synapses) | preserved; hash |
| 11 | Controller | stale Bound на удалённый организм | допускается |
| 12 | Max | max organisms/bodies/items + max world | roundtrip, size 1193916 |
| 13 | Hash | state hash after restore | точное совпадение |
| 14 | Replay | source и restored на N ticks | per-tick hashes равны |
| 15 | Determinism | повторная запись | байт-в-байт одинаково |
| 16 | v1 | v1 magic/version/header | `UnsupportedVersion` |
| 17 | Magic | неизвестный magic | `InvalidMagic` |
| 18 | Header | flags/reserved/log_level/schema | соответствующие ошибки |
| 19 | Size | section sizes/total/source size | `SchemaMismatch`/`SourceSizeMismatch` |
| 20 | Truncation | на границах header/world/items/sim/controller/footer | `Truncated` |
| 21 | Extra | байты после footer | `BadChecksum`/`SchemaMismatch` |
| 22 | CRC | header/footer corruption | `BadChecksum` |
| 23 | Hash | sim/controller/state mismatch | `HashMismatch` |
| 24 | World | cave/cell/body enum/bounds/overlap | `InvalidWorld` |
| 25 | Body | body on soil/overlap/duplicate owner | `InvalidWorld`/`InvalidOrganism` |
| 26 | Item | invalid value/freshness/quantity/mass | `InvalidWorld` |
| 27 | Item | duplicate ground cell / item in body | `InvalidWorld` |
| 28 | Ownership | orphan carried / ground in inventory | `InvalidOrganism` |
| 29 | Ownership | duplicate ItemId в одном/разных Inventory | `InvalidOrganism` |
| 30 | Organism | stale body/id, dead Active, invalid phys | `InvalidOrganism` |
| 31 | Controller | invalid state/organism/binding | `InvalidBinding` |
| 32 | Controller | invalid neuron/synapse/counter/schema | `InvalidNetwork` |
| 33 | Atomicity | любая ошибка restore | target bytes/hash не изменились |
| 34 | Atomicity | source mutation во время restore | ошибка, target не изменён |
| 35 | Atomicity | allocation/IO error | target не изменён |
| 36 | Target | non-pristine/dims mismatch | `TargetMismatch`, target unchanged |
| 37 | Fallback | после failed restore target снова принимает good snapshot | успех |
| 38 | API | empty/overflow sizing | корректные ошибки |
| 39 | Viewer | snapshot_measure/status read-only | state hash не меняется |
| 40 | Viewer | measure на реальной Stage 04.5 сцене | v2 size, no error |

Существующие тесты, требующие обновления (не ослабления):
`snapshot_measure_sizes_and_errors`, `snapshot_write_header_crc_and_footer`,
`snapshot_write_sections_contain_state`, `snapshot_write_body_slots_exact`,
`snapshot_write_organism_slots_exact`, `snapshot_write_controller_empty_slot_exact`,
`snapshot_write_neuron_slots_exact`, `snapshot_write_synapse_slots_exact`,
все `snapshot_v1_*` (заменить на явный v1 rejection),
`snapshot_source_change_*`/`snapshot_source_footer_change_between_passes_*`
(теперь target остаётся usable), а также offset/size константы в
`test_snapshot_restore.cpp`. Остальные существующие validation/replay тесты
сохранить и расширить под item/inventory.

## 6. PC Viewer (минимальный diff для реализации)

Save/Load UI в Stage 04.6 не добавляется. Минимально:

- В `SimulationRunner` добавить read-only `SnapshotDiagnostics`:
  `format_version` (Core-константа = 2), `measure_ok`, `size`, `error`.
  Реализация вызывает только `nw::snapshot_measure(session_, size)`.
- В control panel добавить секцию `SNAPSHOT`: `Format: v2`, `Size: N bytes`
  либо `unavailable: <error>`; статический текст, что Save/Load UI не входит в
  этап и restore требует pristine target.
- Никаких фиктивных данных и дублирования Core-логики; вызов read-only,
  `state_hash` не меняется (тест).
- `snapshot.h` добавить `inline constexpr std::uint16_t
  kCurrentSnapshotFormatVersion = 2;` для отображения без магии в Desktop.

## 7. Документы к обновлению при реализации

- новый `docs/stages/STAGE_04_6_DESIGN.md` (этот файл);
- `docs/PROJECT_ROADMAP.md` — статус 04.6 (design frozen / implementation
  pending → accepted только после аудита);
- `docs/stages/README.md` — запись Stage 04.6;
- `docs/stages/STAGE_04_DESIGN.md` §6.3/6.4 — ссылка на frozen design,
  подтверждение v1 rejection и отсутствия миграции;
- `docs/architecture/SIMULATION_SESSION.md` — уточнить, что v2 спроектирован,
  но ещё не реализован (пока сессия не сериализуется);
- `docs/architecture/SIMULATION.md`/`DESKTOP_WORLD_VIEWER.md` — только если
  появятся расхождения (Viewer snapshot panel).
- Stage 04.6 не помечать принятым до независимого аудита и Windows Runtime.

## 8. Риски и открытые решения

1. **Atomicity vs non-movable session.** Staging `SimulationSession` (146728 B)
   + heap allocation — единственный чистый способ атомарного restore. Требуется
   private `swap_sessions` и `static_assert` на noexcept member swaps. Это
   осознанное исключение для PC-only snapshot path; hot path не затрагивается.
2. **Large snapshot size.** Max 1.14 MiB (cells доминируют) плюс staging.
   Snapshot намеренно не для MCU; Core не получает OS/filesystem зависимостей.
3. **Динамическая память.** `new`/`std::vector` в restore/validate. Это
   необходимо для atomicity; альтернатива (запись в target + rollback) не
   гарантирует атомарность. Решение требует явного подтверждения владельцем.
4. **Тесты, фиксирующие старую atomicity-ошибку.** Ряд v1-тестов ожидает
   `initialized_=false` после ошибки; их нужно обновить под новое требование
   «target unchanged». Это не ослабление, а изменение контракта.
5. **v1 rejection detection.** Нужно отличать v1 magic (NWS5) от мусора;
   v1 → `UnsupportedVersion`, мусор → `InvalidMagic`.
6. **Empty controller slot generations.** `Network::clear()` сохраняет
   generation; нельзя требовать нулевые generation у empty neurons/synapses,
   иначе реальные сессии не пройдут restore.
7. **Stale controller bindings.** Bound slots могут ссылаться на удалённый
   организм; cross-check с Active organism запрещён.
8. **Item ownership cross-section.** Требует staged items+organisms до коммита;
   реализуется в staging.
9. **`log_level` не входит в hash.** Восстанавливается для полноты; тесты hash
   не зависят от него.
10. **Future schema 3+.** Header жёстко требует schema 2; при появлении новой
    схемы потребуется v3, а не расширение v2. Это осознанно.
11. **SnapshotInfo default.** Предлагается поднять `format_version` default до 2;
    API-сигнатуры не меняются.
12. **Windows Runtime.** v2 должен быть проверен владельцем на Windows; MinGW
    cross-build не является runtime-проверкой.

## 9. Критерии приёмки Stage 04.6

1. Writer пишет только v2; reader принимает только v2.
2. v1 отклоняется с `UnsupportedVersion`; v1 reader/writer/converter/migration
   отсутствуют.
3. Полный item registry, Inventory, fatigue, все 21 tuning-поля, schema2
   controller (96/192) сохраняются и восстанавливаются.
4. `SimulationSession::state_hash()` после restore совпадает с исходным.
5. Исходная и восстановленная сессии дают одинаковые per-tick hashes.
6. Повторная запись одного состояния даёт байт-в-байт одинаковый файл.
7. Любая ошибка restore оставляет `out_session` неизменной и рабочей.
8. Truncation/corruption/extra data/hash mismatch/source mutation корректно
   отклоняются.
9. Snapshot v1 binary format не менялся; v2 использует новый magic/version.
10. Core/Desktop hot path не получает dynamic allocation/OS deps; snapshot
    остаётся PC-only.
11. Viewer показывает format version v2 и read-only measure size/status без
    изменения state hash.
12. Core tests, Desktop tests, Clang, ASan/UBSan, MinGW, Windows package и
    `git diff --check` проходят; Windows Runtime проверен владельцем.
13. Документация обновлена; Stage 04.6 не помечен принятым до аудита.
