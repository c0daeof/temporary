# NeuralWorld — Stage 03.5b: Neural State Hash, Session Hash, Snapshot and Restore

Версия: 1.6 (design + Stage 03.5b.1–03.5b.5 implementation sync + Stage
03.5c documentation closure).
Базовая контрольная точка: `81b50e3db22ba35978f5f9775ab805b267f204fd`.
Ветка: `main`.

Статус: Stage 03.5b.1–03.5b.5 реализованы и проверены. Stage 03.5c
документально закрыт на основе этих тестов. Полноценный event log,
production checkpoint callbacks/fixed trace и отдельный replay API
по-прежнему не реализованы и не требуются.

## 1. Цель и границы

Stage 03.5b должен добавить к Stage 03.5a:

1. `NeuralController::state_hash()`.
2. Combined `SimulationSession::state_hash()`.
3. Portable snapshot format v1 с CRC-32/ISO-HDLC.
4. Snapshot measurement/write API без обязательного heap allocation.
5. Двухпроходную validation/restore в отдельную свежую session.
6. Regression-тесты hash/snapshot/restore.

Не входят:

- event log и полный replay команд;
- Desktop save/load UI;
- изменение `Network::evaluate`, sensor schema, action decoding,
  биологических правил, генетики и обучения;
- новые действия, mutation, learning;
- custom `NetworkFactory` в snapshot v1;
- изменение `Simulation::state_hash()` без отдельного обоснования.

## 2. Аудит фактического состояния после Stage 03.5a

### 2.1 SimulationSession

`SimulationSession` (`core/include/neuralworld/simulation_session.h`) хранит:

- `Config config_` — world seed/dimensions и log-level;
- `PhysiologyTuning tuning_`;
- `Simulation simulation_`;
- `NeuralController controller_`;
- `bool initialized_`.

Публичный `simulation()` — const-only. Публичного `controller()` нет.
`SimulationSession` non-copyable/non-movable. Создание/reset выполняются
in-place; `clear_state()` сбрасывает controller, Simulation, config/tuning и
`initialized_`.

`NeuralController::state_hash()` реализован в Stage 03.5b.1.
`SimulationSession::simulation_hash()`, `controller_hash()` и `state_hash()`
реализованы в Stage 03.5b.2. Snapshot API пока отсутствует.

`tuning_` существует в двух местах: `SimulationSession::tuning_` и
`Simulation::tuning_`. Это одно логическое состояние с обязательным
инвариантом:

```text
session.tuning_ == simulation_.tuning_
```

`SimulationSession::create` использует `session.tuning_` для
`Simulation::create`; `tick` использует `simulation_.tuning_`; `reset`
использует `session.tuning_`. Расхождение изменило бы смысл reset и snapshot.
Публичного mutator для tuning нет. Snapshot хранит одно значение tuning в
Simulation section; restore обязан записать его и в `session.tuning_`, и в
`simulation_.tuning_`. Session hash использует `simulation_hash` (активный
tuning); отдельного hash для `session.tuning_` нет, пока инвариант
соблюдается. `snapshot_measure`/`snapshot_write` возвращают `InvalidSession`,
если `session.tuning_ != simulation_.tuning_`; restore validation отвергает
такое состояние.

### 2.2 Simulation и World

`Simulation` хранит:

- `World world_`;
- `OrganismSlot organism_slots_[32]`;
- `active_organisms_` (derived);
- `PhysiologyTuning tuning_`;
- `tick_count_`.

`Simulation::state_hash()` уже покрывает:

- `World::state_hash()`;
- `tick_count_`;
- все 8 tuning-полей;
- для каждого organism slot: state и generation;
- Active organism: OrganismId, BodyId, Physiology, age, alive, intent.

`World` хранит:

- width/height;
- `std::vector<CellType> cells_`;
- `BodySlot body_slots_[64]` с Body, generation и state;
- `active_bodies_` (derived);
- `start_cave_`.

`World::state_hash()` покрывает dimensions, start cave, все cells и все body
slots (state/generation/active Body). Free/Retired Body payload в hash не
входит; фактический World очищает Body при remove, поэтому это не создаёт
скрытой семантики.

### 2.3 NeuralController и Network

`NeuralController` хранит:

- `NetworkFactory factory_` — function pointer + seed;
- `NetworkSlot slots_[32]`:
  - `Network network`;
  - `OrganismId organism`;
  - `SlotState state` Empty/Bound/Failed.

`Network` хранит:

- `Neuron neurons_[64]`, `Synapse synapses_[192]`;
- `active_neurons_`, `active_synapses_`;
- `topology_revision_`;
- `input_schema_version_`, `output_schema_version_`.

`Neuron` содержит ID slot/generation, bias, persistent `output_q8_8`, kind,
activation, channel и flags. `Synapse` содержит ID, from/to IDs, weight,
flags и reserved.

Generation history неактивных Neuron/Synapse slots является persistent
состоянием: snapshot и hash должны сохранять её, иначе старые ID могут
повторно стать валидными после restore.

`NetworkFactory::build` — function pointer, не переносимый идентификатор.
Snapshot v1 поддерживает только default factory (`build_default_network`);
custom factory должен отвергаться.

### 2.4 Организмы

`OrganismId` — slot u32 + generation u32. Simulation active slot всегда имеет
generation ≥ 1; generation 0 не является валидным активным ID. Free/Retired
organism slots сохраняют generation history и должны быть восстановлены.

`Organism` — plain data: id, BodyId, Physiology, intent. Physiology содержит
energy/max, health/max, age_ticks, alive. Все эти поля влияют на будущий tick
и должны входить в snapshot.

### 2.5 Отсутствующие API

- `NeuralController::state_hash()` реализован в Stage 03.5b.1.
- Combined SimulationSession hash реализован в Stage 03.5b.2.
- Нет snapshot types/serializer/restore.
- Нет публичного доступа к внутренним NetworkSlot для snapshot.
- `World`/`Simulation`/`Network` не имеют публичного mutable API и не имеют
  snapshot методов.

## 3. NeuralController state hash

### 3.1 API

```cpp
std::uint64_t NeuralController::state_hash() const noexcept;
```

Hash является диагностическим/регрессионным state hash, не checksum и не
snapshot. Он не возвращает ошибку и не валидирует структуру.

### 3.2 Hash algorithm

Используется FNV-1a 64:

```text
offset_basis = 14695981039346656037
prime        = 1099511628211
for each byte:
    hash ^= byte
    hash *= prime
```

Все integers кодируются в little-endian фиксированной ширины:

- `u8`: один байт;
- `u16`, `u32`, `u64`: little-endian bytes;
- signed `i16` (`bias`, `output`, `weight`) кодируется как
  `static_cast<std::uint16_t>(value)`, затем little-endian; это modulo
  conversion в u16 и two’s-complement byte representation; знак не
  расширяется, host endian не используется;
- `bool`: ровно один байт 0/1;
- pointers, padding, native structure layout и `sizeof(struct)` не
  используются.

FNV-1a 64 known vectors:

- empty: `0xCBF29CE484222325`;
- ASCII `"a"`: `0xAF63DC4C8601EC8C`;
- ASCII `"foobar"`: `0x85944171F73967E8`.

### 3.3 Точный порядок

Hash schema version: **1**. Domain tag — ASCII bytes `NCTR`
(`4E 43 54 52`), которые подаются в FNV в указанном порядке, не как
host-endian integer.

```text
mix_bytes("NCTR", 4)             // domain tag
mix_u16(1)                       // controller hash schema version
mix_u8(factory_kind)             // 0 = default, 1 = custom marker
mix_u64(factory_seed)

for slot = 0..31 ascending:
    mix_u8(slot_index)           // controller slot index
    mix_u8(slot.state)           // Empty=0, Bound=1, Failed=2
    mix_u32(slot.organism.slot)
    mix_u32(slot.organism.generation)

    mix_u16(network.active_neurons)
    mix_u16(network.active_synapses)
    mix_u64(network.topology_revision)
    mix_u32(network.input_schema_version)
    mix_u32(network.output_schema_version)

    for neuron_slot = 0..63 ascending:
        mix_u16(neuron.id.slot)
        mix_u16(neuron.id.generation)
        mix_i16(neuron.bias_q8_8)
        mix_i16(neuron.output_q8_8)
        mix_u8(neuron.kind)
        mix_u8(neuron.activation)
        mix_u8(neuron.channel)
        mix_u8(neuron.flags)

    for synapse_slot = 0..191 ascending:
        mix_u16(synapse.id.slot)
        mix_u16(synapse.id.generation)
        mix_u16(synapse.from.slot)
        mix_u16(synapse.from.generation)
        mix_u16(synapse.to.slot)
        mix_u16(synapse.to.generation)
        mix_i16(synapse.weight_q8_8)
        mix_u8(synapse.flags)
        mix_u8(synapse.reserved)
```

Включаются все 32 controller slots и все 64/192 network slots, включая
Empty/Free/Retired shells и generation history. Это намеренно: два controller
с разной историей ID не должны иметь одинаковый state hash.

`factory_kind` определяется без сериализации указателя:

- default, если `build` нормализован в `&build_default_network`;
- иначе custom marker.

Function pointer address не хэшируется. Для custom factory hash остаётся
диагностическим, но snapshot v1 его отвергает. Все custom factory имеют
kind `1`; разные custom functions не различаются по идентичности, если их
identity отсутствует в API. Это ограничение, а не гарантия уникального hash
для произвольных custom factory.

### 3.4 Пустой и некорректный controller

- Свежий default controller имеет все slots Empty и сети с generation 0;
  hash детерминирован.
- Hash не выполняет полную валидацию Network. Если внутреннее состояние
  повреждено через test access, hash отражает фактические поля; snapshot
  validation отвергнет структуру отдельно.
- Hash не использует временные буферы, heap, FP или RNG.

State hash реализован как `const noexcept`, не вызывает factory/evaluation,
не меняет controller/Network state и не нормализует данные. Inactive
generation history и recurrent `output_q8_8` входят в hash.

### 3.5 Stage 03.5b.1 implementation status

Реализовано и проверено:

- `core/include/neuralworld/hash.h` — `Fnv1a64` и LE-кодирование;
- `NeuralController::state_hash()`;
- `tests/test_hash.cpp` и расширения `tests/test_neural_controller.cpp`;
- `tests/CMakeLists.txt` регистрирует hash tests.

Проверки Stage 03.5b.1: full Core suite **342 passed**, Native CTest 2/2,
Desktop CTest 3/3, Windows x64 MinGW Core/Desktop builds successful.

На момент Stage 03.5b.1 snapshot reader, validation/restore и replay ещё
оставались следующими подэтапами; writer/measure и combined hash были
реализованы в 03.5b.2/03.5b.3.

## 4. Combined SimulationSession state hash

### 4.1 API

```cpp
std::uint64_t SimulationSession::simulation_hash() const noexcept;
std::uint64_t SimulationSession::controller_hash() const noexcept;
std::uint64_t SimulationSession::state_hash() const noexcept;
```

Реализовано в Stage 03.5b.2. `simulation_hash()` делегирует
`simulation_.state_hash()`; `controller_hash()` делегирует
`controller_.state_hash()`.

### 4.2 Combined hash

Hash schema version: **1**.

```text
mix_u16(1)                       // session hash schema version
mix_u8(initialized_ ? 1 : 0)
mix_u64(config_.seed)

mix_bytes("SIMU", 4)             // bytes 53 49 4D 55
mix_u64(simulation_.state_hash())

mix_bytes("NEUR", 4)             // bytes 4E 45 55 52
mix_u64(controller_.state_hash())
```

Domain tags are fed as the exact ASCII byte sequences, not as host-endian
integers:

| Tag | Serialized bytes |
|---|---|
| `SIMU` | `53 49 4D 55` |
| `NEUR` | `4E 45 55 52` |

`mix_bytes` feeds bytes in order into FNV; `mix_u32(0x53494D55)` would emit
little-endian `55 4D 49 53` and is therefore wrong for the documented tag.

`config_.log_level` не входит в state hash: он не влияет на tick или neural
evaluation. `config_.world_width/height` уже входят через World hash;
`tuning` входит через Simulation hash; factory seed/kind входят через
controller hash.

Неинициализированная session имеет определённый hash: `initialized_=0`,
default config/tuning/Simulation, empty default controller. `snapshot_write`
и `snapshot_measure` для неинициализированной session возвращают
`InvalidSession`; state hash остаётся диагностически доступным.

### 4.3 Hash noexcept contract

Stage 03.5b.2 реализовал единый no-throw контракт:

```cpp
std::uint64_t World::state_hash() const noexcept;
std::uint64_t Simulation::state_hash() const noexcept;
std::uint64_t NeuralController::state_hash() const noexcept;
std::uint64_t SimulationSession::simulation_hash() const noexcept;
std::uint64_t SimulationSession::controller_hash() const noexcept;
std::uint64_t SimulationSession::state_hash() const noexcept;
```

Hash loops выполняют только чтение, integer mixing и доступ к fixed
arrays/`std::vector`; allocation, FP и пользовательских callbacks нет.
Compile-time `noexcept` assertions добавлены в Core tests.

### 4.4 Stage 03.5b.2 implementation status

Реализовано и проверено:

- `SimulationSession::simulation_hash()`;
- `SimulationSession::controller_hash()`;
- `SimulationSession::state_hash()` с domain tags `SIMU`/`NEUR`;
- `World::state_hash()` и `Simulation::state_hash()` переведены в
  `const noexcept`;
- Session hash tests: determinism, uninitialized/initialized distinction,
  config seed/log-level behavior, simulation/world/controller sensitivity,
  spawn sensitivity, delegated methods and manual FNV expected sequence.

Проверки Stage 03.5b.2: full Core suite **351 passed** (342 baseline + 9 new),
Native CTest 2/2, Desktop CTest 3/3, Windows x64 MinGW Core/Desktop builds
successful.

На момент Stage 03.5b.2 snapshot reader, validation/restore и replay ещё
оставались следующими подэтапами; reader/validator/restore реализованы в
Stage 03.5b.4.

## 5. Snapshot format v1

### 5.1 Общие правила

- Все поля сериализуются explicit little-endian, без raw struct/padding.
- Формат не содержит pointers, function pointer addresses или host ABI
  layout.
- Snapshot является одним envelope с тремя секциями:
  1. World;
  2. Simulation/organisms;
  3. NeuralController.
- Сечение sizes дают возможность проверки границ и будущего расширения.
- Формат v1 не поддерживает custom factory; `factory_kind` только 0.
- `Network` schema versions должны быть 1.
- CRC-32/ISO-HDLC используется для обнаружения повреждения; FNV hash — для
  семантического сравнения состояния.
- Snapshot снимается только на tick boundary; caller не вызывает
  `snapshot_write` одновременно с `tick`.

### 5.2 Header v1

Header size: **108 bytes**.

| Offset | Size | Field | Value / notes |
|---:|---:|---|---|
| 0 | 4 | magic | ASCII `NWS5` (`0x3553574E` LE) |
| 4 | 2 | format_version | 1 |
| 6 | 2 | header_size | 108 |
| 8 | 4 | flags | 0 |
| 12 | 8 | total_size | header + 3 sections + footer |
| 20 | 4 | world_section_size | bytes |
| 24 | 4 | simulation_section_size | bytes |
| 28 | 4 | controller_section_size | bytes |
| 32 | 4 | world_width | u32 |
| 36 | 4 | world_height | u32 |
| 40 | 4 | cell_count | u32 |
| 44 | 4 | input_schema_version | 1 |
| 48 | 4 | output_schema_version | 1 |
| 52 | 2 | factory_kind | 0 = default |
| 54 | 2 | reserved | 0 |
| 56 | 8 | factory_seed | u64 |
| 64 | 8 | config_seed | u64 |
| 72 | 8 | tick_count | u64 |
| 80 | 8 | simulation_hash | FNV-1a 64 |
| 88 | 8 | controller_hash | FNV-1a 64 |
| 96 | 8 | state_hash | combined FNV-1a 64 |
| 104 | 4 | header_crc32 | CRC-32/ISO-HDLC |

`header_crc32` — последние 4 байта header. Header CRC вычисляется по
`[0, header_size - 4)`, то есть по первым 104 байтам, и не включает сам
checksum.

### 5.3 World section

Размер: `1364 + cell_count` bytes.

| Размер | Поле |
|---:|---|
| 16 | `start_cave.x/y/width/height` (4 × i32 LE) |
| `cell_count` | cells, по одному u8 `CellType` |
| 1344 | 64 body slots: state u8, generation u32, Body x/y/width/height i32 |
| 4 | `active_bodies` (u32) |

Body slots сериализуются для всех 64 slots в ascending order. Неактивные
slots тоже содержат Body bytes (текущее очищенное/default значение), чтобы
формат был фиксированным и не зависел от host layout. Порядок
`start_cave → cells → body slots → active_bodies` выбран так, чтобы
validation pass мог вычислять `World::state_hash()` потоком: width/height
берутся из header, затем start cave, cells и body slots; `active_bodies`
является производным и в FNV не входит.

### 5.4 Simulation section

Размер: **1548 bytes**.

| Размер | Поле |
|---:|---|
| 8 | `tick_count` (u64) |
| 32 | 8 × `PhysiologyTuning` Milli (i32 LE) |
| 4 | `active_organisms` (u32) |
| 1504 | 32 organism slots: state u8, generation u32, Organism payload |

Порядок `tick_count → tuning → active_organisms → organism slots` повторяет
hash order `Simulation::state_hash()`; `active_organisms` — derived и в FNV
не входит. Organism slots сериализуются в hash order: state, generation,
затем Active payload.

Organism payload в каждом слоте:

- OrganismId slot u32, generation u32 (8);
- BodyId slot u32, generation u32 (8);
- energy/max/health/max 4 × i32 (16);
- age_ticks u64 (8);
- alive u8, intent u8 (2).

Итого payload 42 bytes; slot 47 bytes; 32 slots = 1504 bytes.

Для Free/Retired slots payload тоже фиксированно сериализуется в текущем
default/cleared виде, чтобы snapshot был deterministic и не зависел от
неинициализированных bytes.

### 5.5 NeuralController section

Размер: **123,808 bytes**.

Для каждого из 32 controller slots в ascending order:

| Размер | Поле |
|---:|---|
| 1 | SlotState u8 |
| 8 | OrganismId slot/generation u32/u32 |
| 3860 | Network portable fields |
| **3869** | **на слот** |

Network portable fields (ровно как в текущем `Network` field sum):

| Размер | Поле |
|---:|---|
| 4 | active_neurons u16 + active_synapses u16 |
| 8 | topology_revision u64 |
| 4 | input_schema_version u32 |
| 4 | output_schema_version u32 |
| 768 | 64 neurons × 12 B |
| 3072 | 192 synapses × 16 B |
| **3860** | **итого** |

Neuron (12 B): id.slot u16, id.generation u16, bias i16, output_q8_8 i16,
kind u8, activation u8, channel u8, flags u8.

Synapse (16 B): id.slot/gen u16×2, from slot/gen u16×2, to slot/gen u16×2,
weight i16, flags u8, reserved u8.

Все Neuron/Synapse slots, включая неактивные и retired generation history,
сериализуются. Snapshot не сохраняет только активную топологию.

### 5.6 Footer and CRC

Footer — последние **4 bytes** snapshot: `footer_crc32` (u32 LE).

CRC-32/ISO-HDLC:

- polynomial `0x04C11DB7`;
- reflected polynomial `0xEDB88320`;
- init `0xFFFFFFFF`;
- xorout `0xFFFFFFFF`;
- refin/refout true;
- check value для ASCII `"123456789"` — `0xCBF43926`;
- bytes обрабатываются в serialized order, reflected/LSB-first;
- footer CRC вычисляется по всем байтам `[0, total_size - 4)`, включая
  header, header CRC и все три секции;
- CRC не является криптографической защитой.

`header_crc32`/`footer_crc32` не используются как state hash. FNV-1a 64
используется отдельно для `simulation_hash`, `controller_hash` и
`state_hash`.

### 5.7 Deterministic size

World section: `1364 + cell_count`.
Simulation section: `1548`.
Controller section: `123808`.
Header: `108`.
Footer: `4`.

Total v1:

```text
total_size = 108 + (1364 + cell_count) + 1548 + 123808 + 4
           = 126832 + cell_count
```

Для 256×128 (`cell_count = 32768`): **159,600 B**.
Для максимального мира (`cell_count = 1,048,576`): **1,175,408 B**
(примерно 1.12 MiB).

### 5.8 Streaming validation hash

Validation pass must reproduce the normal `state_hash()` byte stream directly
from serialized fields without building a temporary `SimulationSession` or
copying NetworkSlot arrays.

The section order is deliberately hash-compatible:

- **World:** header `width,height` → start cave → cells → body slots.
  `World::state_hash()` order is width, height, start cave, cells, body slots.
  `active_bodies` is read and validated but not mixed into FNV.
- **Simulation:** header has already supplied `world_hash`; then section
  `tick_count` → tuning → organism slots. `Simulation::state_hash()` order is
  world hash, tick count, tuning, organism slots. `active_organisms` is read
  and validated but not mixed into FNV.
- **NeuralController:** section order is exactly the controller hash order:
  slot state, OrganismId, Network counters/revision/schema, 64 neurons,
  192 synapses.

Validation keeps a 64-bit FNV accumulator, fixed-size bounded arrays (active
Body list and one Network validation scratch area) and one-at-a-time field
values. It does not store a full Simulation, a full 32-slot NetworkSlot array
or a full snapshot buffer.
The algorithm is:

1. Initialize `world_hash` with FNV-1a 64.
2. Mix header width/height as u32 LE, then World section fields in the order
   above. `active_bodies` skipped.
3. Finalize `world_hash`.
4. Initialize `simulation_hash` with FNV offset; mix `world_hash` as u64 LE,
   then Simulation section fields in hash order. `active_organisms` skipped.
5. Finalize `simulation_hash`.
6. Initialize `controller_hash` with FNV offset; mix header `factory_kind` and
   `factory_seed`, then controller section fields in exact hash order,
   including all 32 slots/64 neurons/192 synapses.
7. Finalize `controller_hash`.
8. Compute combined hash using the exact Session domain bytes and header
   `config_seed`; snapshot sessions are initialized, so initialized byte = 1.
9. Compare computed hashes with header `simulation_hash`, `controller_hash`,
   `state_hash`.

All integer byte encodings are the same explicit LE encodings used by the
normal hash methods: u8/u16/u32/u64 as LE; signed i16 as its two's-complement
u16 LE representation. The validation code must use the same `mix_u*`/
`mix_i16` helpers as the state hash to prevent drift. No host-endian or raw
struct bytes are used.

## 6. Serialization API

### 6.1 Types

```cpp
enum class SnapshotError : std::uint8_t {
    None = 0,
    InvalidArgument,
    InvalidSession,
    IoError,
    InvalidMagic,
    UnsupportedVersion,
    UnsupportedFactory,
    Truncated,
    BadChecksum,
    SchemaMismatch,
    InvalidWorld,
    InvalidOrganism,
    InvalidNetwork,
    InvalidBinding,
    TargetMismatch,
    SourceChanged,       // второй проход отличается
    HashMismatch,
    InvalidSource,
    SourceSizeMismatch,
    SourceNotSeekable,
};

struct SnapshotSink {
    void* context = nullptr;
    bool (*write)(void* context, const void* data,
                  std::size_t size) noexcept = nullptr;
};

enum class SnapshotReadResult : std::uint8_t {
    Ok = 0,
    EndOfStream = 1,
    IoError = 2,
};

struct SnapshotSource {
    void* context = nullptr;
    SnapshotReadResult (*read)(void* context, void* data,
                              std::size_t size) noexcept = nullptr;
    bool (*rewind)(void* context) noexcept = nullptr;
    bool (*size)(void* context, std::uint64_t& out_size) noexcept = nullptr;
};

struct SnapshotInfo {
    std::uint16_t format_version = 1;
    std::uint16_t factory_kind = 0;
    std::uint16_t reserved = 0;
    std::uint32_t input_schema_version = 1;
    std::uint32_t output_schema_version = 1;
    std::uint32_t world_width = 0;
    std::uint32_t world_height = 0;
    std::uint32_t cell_count = 0;
    std::uint64_t factory_seed = 0;
    std::uint64_t config_seed = 0;
    std::uint64_t tick_count = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
};
```

### 6.2 Functions

```cpp
SnapshotError snapshot_measure(const SimulationSession& session,
                              std::uint64_t& out_size) noexcept;

SnapshotError snapshot_write(const SimulationSession& session,
                            SnapshotSink& sink) noexcept;

SnapshotError snapshot_validate(SnapshotSource& source,
                               SnapshotInfo& out_info) noexcept;

SnapshotError snapshot_restore(SnapshotSource& source,
                              SimulationSession& out_session) noexcept;
```

Контракт:

- `snapshot_measure`: session должна быть initialized; custom factory
  возвращает `UnsupportedFactory`; нарушение tuning-инварианта возвращает
  `InvalidSession`; размер вычисляется без записи и без allocation.
- `snapshot_write`: read-only session, sequential sink; custom factory
  отвергается; sink error → `IoError`; частично записанный внешний snapshot
  не является валидным.
- `snapshot_validate`: требует `rewind`, проверяет весь snapshot, возвращает
  `SnapshotInfo`; на успехе снова делает `rewind` и оставляет source в
  начале; на ошибке позиция не определена.
- `snapshot_restore`: сам выполняет полную validation pass, требует target
  fresh session с matching world dimensions, делает apply pass, проверяет
  финальные hashes; не вызывает factory и не делает `Network::clear()`.
- Все функции `noexcept` при non-throwing callbacks и preallocated target.
- Snapshot module не аллоцирует и не использует dynamic containers.

### 6.2.1 Stage 03.5b.3 writer subset

Implemented in Stage 03.5b.3:

```cpp
SnapshotError snapshot_measure(const SimulationSession& session,
                               std::uint64_t& out_size) noexcept;
SnapshotError snapshot_write(const SimulationSession& session,
                             SnapshotSink& sink) noexcept;
```

`SnapshotSource`, `SnapshotInfo`, `snapshot_validate` и `snapshot_restore`
реализованы в Stage 03.5b.4. Writer uses a fixed 256-byte buffer, explicit LE
field encoding, header CRC over first 104 bytes and footer CRC over every
preceding byte. Snapshot module is read-only relative to session and has no
heap/OS/FP/RNG dependencies.

### 6.2.2 Exact callback semantics

`SnapshotSource` has three mandatory callbacks (`read`, `size`, `rewind`);
missing/null callback → `InvalidSource`.

`SnapshotSource::read`:

- `Ok` only when the complete requested byte count was filled;
- partial read must not return `Ok`; the callback must internally retry until
  full count, EOF, or I/O error;
- `EndOfStream` means fewer bytes than requested are available;
- `IoError` means source failure, not EOF;
- unknown enum values are treated as `IoError`, not as successful reads;
- signed i16/i32 fields are decoded explicitly as two's-complement LE values,
  without implementation-defined unsigned-to-signed `static_cast`;
- read does not guarantee source position on error except for normal
  sequential consumption.

`SnapshotSource::size`:

- returns the exact total snapshot byte size;
- must not change the read position;
- false result is an invalid source/I/O failure.

`SnapshotSource::rewind`:

- mandatory;
- `snapshot_validate` calls it before first read and again after successful
  validation;
- `snapshot_restore` calls it before validation and again before apply;
- caller does not need to pre-position the source.

`SnapshotSink::write`:

- `true` only when the complete requested byte count was accepted;
- `false` is an error even if the backend already wrote a prefix;
- `snapshot_write` does not claim rollback of partial sink output.

### 6.3 Internal access seam

Snapshot/hash implementation needs private fields, которые отсутствуют в
публичном API. Предлагается internal `SnapshotAccess` (один header в
`core/src`, не публичный include):

- friend в `World` — cells, body slots, active count, start cave;
- friend в `Simulation` — organism slots, active count, tuning, tick_count;
- friend в `Network` — neuron/synapse arrays, counters, revision, schema;
- friend в `NeuralController` — factory, network slots;
- friend в `SimulationSession` — config/tuning/controller/initialized target.

`SnapshotAccess` используется и state hash, и snapshot writer/validator/
restore. Он не даёт внешнему коду mutable-доступ, не является публичным API и
не вызывается из hot path. Альтернатива — добавлять публичные getters/setters
для каждого private поля — отклоняется как более широкий API и риск
нарушения инвариантов.

### 6.4 Stage 03.5b.3 implementation status

Реализовано и проверено:

- `core/include/neuralworld/snapshot.h` — public `SnapshotError`,
  `SnapshotSink`, `snapshot_measure`, `snapshot_write`;
- `core/include/neuralworld/crc32.h` — streaming CRC-32/ISO-HDLC;
- `core/src/snapshot.cpp` — measure/writer, internal `SnapshotAccess`;
- `tests/test_snapshot.cpp` — measure, header/section content, CRC, sink
  failure, deterministic output, read-only behavior, section sensitivity,
  exact body/organism/controller/neuron/synapse slot offsets and payloads,
  and precondition-before-sink ordering.

Проверки Stage 03.5b.3: full Core suite **365 passed** (351 baseline + 14 new),
Native CTest 2/2, Desktop CTest 3/3, Windows x64 MinGW Core/Desktop builds
successful. Snapshot writer/measure готовы; reader/validator/restore
реализованы в Stage 03.5b.4, replay regression — в Stage 03.5b.5.

### 6.5 Stage 03.5b.4 implementation status

Реализовано и проверено:

- `SnapshotReadResult`, `SnapshotSource`, `SnapshotInfo`;
- `snapshot_validate` — потоковая проверка header/World/Simulation/Controller
  секций, обеих CRC, всех структурных инвариантов и всех hash;
- `snapshot_restore` — двухпроходный restore в fresh target через
  `SnapshotAccess`, без вызова factory, `Network::clear()` или reset;
- `tests/test_snapshot_restore.cpp` — round-trip, source API, CRC/header,
  World/Simulation/Controller corruption, target compatibility, source
  mutation, apply failure и проверки фактической неизменности target/old
  session.

Проверки Stage 03.5b.4: full Core suite **410 passed**, Native CTest 2/2,
Clang и Sanitizer tests successful, Desktop CTest 3/3, Windows x64 MinGW
Core/Desktop builds successful. Snapshot reader/validator/restore не
аллоцируют память и не содержат FP/OS/filesystem dependencies.

### 6.6 Stage 03.5c replay diagnostics closure

Stage 03.5c считается документально закрытым Stage 03.5b.5. Отдельная
production-реализация не требуется.

Закрытые требования:

- hash после каждого tick снимается вызывающим кодом через существующий
  `SimulationSession::state_hash()`;
- snapshot на tick 0 и tick N;
- продолжение независимых сессий после restore;
- сравнение hash после каждого tick;
- replay одинаковых spawn/remove событий после restore;
- выявление расхождения при изменении порядка событий;
- выявление расхождения при изменении tick boundaries;
- диагностика первого divergent hash index.

Пять существующих тестов `tests/test_snapshot_replay.cpp`:

- `snapshot_replay_continue_after_tick_n`;
- `snapshot_replay_tick_zero`;
- `snapshot_replay_same_events_after_restore`;
- `snapshot_replay_event_order_diverges_with_diagnostic`;
- `snapshot_replay_event_boundary_diverges_with_diagnostic`.

Production checkpoint callbacks, fixed trace в Core, event log и отдельный
replay API не добавляются: публичного per-tick `state_hash()` достаточно для
caller-owned диагностики, а test-only сравнение уже покрывает first
divergence.

Reset semantics зафиксирована отдельно:

- `SimulationSession::reset()` пересоздаёт Simulation с исходными
  config/tuning;
- `NeuralController::reset()` очищает controller slots;
- `Network::clear()` сохраняет generation history;
- generation history является частью состояния и участвует в hash;
- поэтому полный `SimulationSession::state_hash()` после reset не обязан
  совпадать с hash совершенно новой сессии с теми же config/seed;
- это ожидаемое поведение, а не нарушение детерминизма;
- сравнение reset-сессии с fresh-сессией не является обязательным критерием
  replay; если reset replay понадобится, reference должен иметь идентичную
  предысторию generation history. В текущий этап такой тест не входит.

## 7. Restore semantics

### 7.1 Target

Target — отдельный `SimulationSession`, non-copyable/non-movable. Он должен
быть:

- initialized (создан `SimulationSession::create`);
- без активных организмов и без выполненных ticks;
- с controller slots во всех Empty;
- с world dimensions и `config_.world_width/height`, совпадающими с header;
- с default factory kind;
- Free body/organism slots допускаются с любой generation history;
- Retired body/organism slots допускаются только при
  `generation == UINT32_MAX` и каноническом payload;
- Active body/organism slots и неизвестные состояния запрещены;
- без активной Network topology и без активных organisms/bodies.

Target factory seed **не обязан** совпадать с snapshot: target создаётся с
default factory, а restore записывает точный `factory_seed` из header через
`SnapshotAccess` до применения NetworkSlot. Target controller slots на этот
момент все Empty, поэтому это не нарушает `configure()`-инвариант. Если
target содержит Bound/Failed slots, restore возвращает `TargetMismatch`.
Target `config_.seed` также не обязан совпадать; restore записывает
`config_seed` из header. World dimensions обязаны совпадать; tuning из
snapshot записывается в оба места (`session.tuning_` и
`simulation_.tuning_`).

`SnapshotAccess` проверяет private `initialized_`, config/tuning,
World dimensions, organism/tick state и controller slots. Старая рабочая
session никогда не передаётся в restore как target. Ошибка проверки target
возвращает `TargetMismatch`; target при этом не изменяется.

### 7.2 Validation pass

До мутации target:

1. Прочитать header; проверить magic, header_size, flags=0.
2. Проверить format_version=1, schema versions=1, factory_kind=0.
3. Проверить section sizes, total_size, отсутствие trailing bytes.
4. Проверить header CRC и footer CRC.
5. Проверить section boundaries; `simulation_section_size` v1 = 1548,
   `controller_section_size` v1 = 123808,
   `world_section_size` v1 = 1364 + cell_count.
6. Проверить World invariants: dimensions/cell_count, start cave, body slots,
   active bodies, body payload.
7. Проверить Simulation invariants: organism slot state/generation, Active
   organism id == {slot,generation}, body exists, body 3×3, physiology valid,
   body ownership.
8. Проверить NeuralController invariants: state ∈ {Empty,Bound,Failed},
   binding slot == index for non-Empty, full Network validation, IDs/
   generations, flags, weights/bias, channels, duplicate edges, no Input
   incoming, no dangling endpoints.
9. Сверить bindings/states с Simulation:
   - Active organism может иметь Empty controller slot (snapshot до первого
     decide);
   - Bound/Failed с exact id допустим;
   - stale binding другого generation допустим и будет пересоздан следующим
     decide;
   - все controller bindings structurally valid.
10. Проверить header hashes против вычисленных hash для target/serialized
    state после validation; при несовпадении `HashMismatch`.

Validation pass не меняет target.

### 7.2.1 Canonical inactive Network slots

`Network::clear()`, `remove_neuron()` and `remove_synapse()` preserve slot
generation but clear the payload by assigning `Neuron{}`/`Synapse{}` and then
restoring `id.generation`. `Network::validate()` skips inactive slots, so
snapshot validation must check them explicitly.

For every inactive Neuron slot:

- `id.slot == kInvalidNetworkSlot` (0xFFFF);
- `id.generation` is preserved exactly (including 0, intermediate and
  `kMaxGeneration`);
- `bias_q8_8 == 0`;
- `output_q8_8 == 0`;
- `kind == NeuronKind::Hidden`;
- `activation == Activation::Identity`;
- `channel == 0`;
- `flags == 0`.

For every inactive Synapse slot:

- `id.slot == kInvalidNetworkSlot`;
- `id.generation` is preserved exactly;
- `from` and `to` both equal default `NeuronId{}` (invalid slot, gen 0);
- `weight_q8_8 == 0`;
- `flags == 0`;
- `reserved == 0`.

Generation history must be restored exactly, including retired
`kMaxGeneration` slots. Snapshot validation rejects arbitrary payload values in
inactive slots, even if they do not affect current behavior.

### 7.2.2 Persistent neural outputs

`Neuron::output_q8_8` is persistent recurrent state. For active neurons,
snapshot validation requires normal `evaluate()`-compatible values:

- Input neuron: `output_q8_8 == 0`;
- Hidden/Output with `Activation::Identity`: `-256 <= output <= +256`;
- Hidden/Output with `Activation::Relu`: `0 <= output <= +256`.

Inactive neurons require output 0 as above. Bias, weight, channel, kind,
activation and flags must satisfy the normal Network validator; additional
persistent `topology_revision` is preserved as any u64 from the serialized
state, while Empty/Failed networks require revision 0.

### 7.2.3 NetworkSlot state invariants

For controller slot index `i`:

**Empty**

- `organism == OrganismId{}` (`slot=0`, `generation=0`);
- `network.active_neurons == 0`;
- `network.active_synapses == 0`;
- `network.topology_revision == 0`;
- input/output schema versions == 1;
- all inactive Neuron/Synapse payloads are canonical;
- generation history is preserved.

**Bound**

- `organism.slot == i`;
- `organism.generation != 0`;
- Network fully valid (`Network::validate() == ok`);
- active counters/revision/schema and persistent outputs satisfy the normal
  valid-network rules.

**Failed**

- `organism.slot == i`;
- `organism.generation != 0`;
- no active neurons/synapses;
- active counters == 0;
- `topology_revision == 0`;
- schema versions == 1;
- inactive payloads canonical and generation history preserved.

These rules match `NeuralController::reset()` (clear, Empty),
`NeuralController::decide()` (Bound), factory/validation failure (clear,
Failed), and slot reuse with a new generation (clear, then Bound/Failed).

### 7.2.4 Canonical inactive World/Simulation slots

`World::remove_body()` writes `body = Body{}` (x=0, y=0, width=1, height=1),
sets state Free, preserves generation. `World::add_body()` writes active body
and increments generation; generation max retires the slot and writes
`Body{}`. `Simulation::remove_organism()` writes `organism = Organism{}`,
sets state Free and preserves generation; `allocate_slot()` retires at max
generation with `Organism{}`.

Snapshot validation therefore requires:

- Free/Retired World body: canonical `Body{0,0,1,1}`; state Free/Retired;
  generation preserved exactly; Retired generation = `UINT32_MAX`;
  `active_bodies` equals active body count;
- Active World body: `width > 0`, `height > 0`, in-bounds, no cell/body
  overlap, cells under the body are Empty; generation nonzero; state Active;
- Free/Retired organism: canonical `Organism{}` (default id, invalid BodyId,
  zero physiology, intent None); generation preserved; Retired generation =
  `UINT32_MAX`;
- Active organism: `id.slot == slot index`, `id.generation == slot
  generation != 0`, valid BodyId, 3×3 body, `physiology_is_valid`,
  `alive == true`, and body ownership consistent with World;
- Active organisms and Active bodies are strictly one-to-one: no missing,
  duplicate or orphan ownership;
- `active_organisms` equals active organism count;
- `CellType` only Empty/Soil;
- slot states only Free/Active/Retired (World/Simulation) or
  Empty/Bound/Failed (Controller);
- `alive` serialized byte only 0 or 1;
- `MoveDir` only None/N/NE/E/SE/S/SW/W/NW;
- `NeuronKind`, `Activation`, channel and flags only valid values;
- active counters match active slots; inactive payloads are canonical.

`World::state_hash()` and `Simulation::state_hash()` intentionally skip
inactive payloads/derived counters; snapshot validation must do the stricter
canonical check separately.

### 7.3 Apply pass

1. `snapshot_restore` сам вызывает `rewind` перед apply; caller не обязан
   предварительно позиционировать source.
2. Прочитать header повторно, повторно проверить CRC, section sizes, границы
   и schema/version.
3. **Apply begins at the first write to target.** Before that point all target
   compatibility checks, header/section validation, CRC, invariants and
   source-size/rewind checks are complete. No target field is touched during
   validation.
4. Записать World/Simulation/Controller поля в target через `SnapshotAccess`.
   Никаких factory/clear; Network поля копируются точно, включая generations
   и persistent outputs.
5. При чтении каждой секции повторно проверять структурные ограничения и
   границы; любое отличие от validation pass → `SourceChanged`/`BadChecksum`/
   `HashMismatch`.
6. После apply вычислить `simulation_hash`, `controller_hash`,
   `state_hash`; сравнить с header.
7. При успехе оставить target `initialized_ = true`; caller переключает
   active handle/pointer на target.
8. При любой ошибке после начала apply: target `initialized_ = false`,
   target считается непригодным; caller не должен его использовать.
   Старая active session не изменяется.

Restore не предполагает неизменность источника: второй проход повторно
читает и проверяет header, source size, CRC и структуру, пересчитывает
world/simulation/controller/session hashes и сравнивает их с первым проходом
и header. Header сравнивается побайтно. Изменение, обнаруженное до первой
записи в target, оставляет target неизменным; изменение, обнаруженное после
первой записи, инвалидирует target. CRC/FNV не являются криптографической
гарантией; для строгой неизменности caller обязан синхронизировать storage.

### 7.4 Error behavior

Фактическое отображение ошибок:

| Ситуация | SnapshotError |
|---|---|
| Missing read/size callback | `InvalidSource` |
| Missing rewind / rewind failure | `SourceNotSeekable` |
| `size` callback failure | `InvalidSource` |
| Source size mismatch / trailing bytes | `SourceSizeMismatch` |
| EOF / short read | `Truncated` |
| Read callback I/O failure | `IoError` |
| Unknown `SnapshotReadResult` value | `IoError` |
| Bad magic | `InvalidMagic` |
| Bad format/header size/flags | `UnsupportedVersion` |
| Bad reserved/schema/section sizes/total formula | `SchemaMismatch` |
| Non-default factory kind | `UnsupportedFactory` |
| Bad header/footer CRC | `BadChecksum` |
| Invalid World/body/cells | `InvalidWorld` |
| Invalid organism/physiology | `InvalidOrganism` |
| Invalid Network | `InvalidNetwork` |
| Invalid controller slot/binding | `InvalidBinding` |
| Incompatible target | `TargetMismatch` |
| Header/payload changed between passes | `SourceChanged` |
| Recomputed hash mismatch | `HashMismatch` |

- Ошибки до первой записи в target оставляют target неизменным и пригодным
  для повторной попытки restore.
- Ошибки после первой записи выставляют target `initialized_ = false`;
  частично восстановленный target непригоден.
- В обоих случаях старая активная session не изменяется.
- Rollback/repair частично записанного target не выполняется.

### 7.5 Invalid target after apply failure

Если ошибка возникла после начала apply:

- `target.initialized_ = false`;
- Simulation/World могут содержать частично записанные данные;
- controller slots/factory могут содержать частично записанные данные;
- target нельзя использовать через `tick()`; `reset()` возвращает
  `invalid_session`; `snapshot_restore()` в него не допускается;
- target можно использовать только после полного
  `SimulationSession::create(...)`, который очищает/пересоздаёт все поля;
- `state_hash()` target после ошибки является диагностическим и не должен
  трактоваться как валидное состояние.

Старая активная session при этом не изменяется.

## 8. Determinism and replay boundaries

### 8.1 Snapshot + ticks

Если snapshot восстановлен в корректный target, то при:

- одинаковых последующих ticks;
- одинаковом initial spawn/removal event sequence до snapshot;
- одинаковых OrganismId/generation;
- одинаковых Sensors/commands;
- одинаковой factory/seed и platform arithmetic;

дальнейшие `SimulationSession::state_hash()` значения должны совпадать.

Snapshot format и state hash не включают wall-clock, Desktop speed,
file/OS state или указатели.

### 8.2 Cross-platform

Формат snapshot portable: explicit little-endian, fixed widths, no padding.
FNV-1a и Q8.8 arithmetic are integer-defined. Однако Stage 03.5b **не**
обещает bit-identical behavior на всех платформах без отдельной проверки:

- Windows x86-64;
- Linux x86-64;
- ARM MCU.

Snapshot compatibility — уровень формата; равенство поведения требует
одинаковых build/arithmetic/dependency assumptions. MCU measurements остаются
Stage 11.

### 8.3 Replay

Event log и полный replay команд не входят в 03.5b. Snapshot + subsequent
deterministic ticks — единственный заявленный replay primitive. Внешние
spawn/remove события должны быть воспроизведены caller-ом в том же порядке
и на тех же tick boundaries; seed/ticks сами по себе недостаточны.

Stage 03.5b.5 проверяет это test-only кодом: исходная и восстановленная
сессии продолжаются независимо, а после каждого tick сравнивается combined
`state_hash()`. Сценарии с одинаковыми событиями проверяют совпадение всей
последовательности, с разным порядком/границами — фиксируют первый
divergent tick. Это не event log и не новый replay API.

## 9. Memory and MCU

World limit audit:

- `kMaxWorldCells = 1ULL << 20 = 1,048,576` in `limits.h`;
- `World::dimensions_valid` computes `uint64_t(width) * height` and rejects
  results above `kMaxWorldCells`; width/height are `uint32_t`;
- therefore maximum `cell_count` is exactly **1,048,576**;
- v1 world_section_size maximum: `1364 + 1,048,576 = 1,049,940` (fits u32);
- v1 total_size maximum: `126,832 + 1,048,576 = 1,175,408` (fits u64 and
  comfortably fits a 32-bit `size_t`);
- section sizes are validated against these exact formulas before any
  `uint32_t`/`size_t` conversion; all arithmetic for totals uses u64.

Host sizes:

- `Network`: 3,864 B;
- `NeuralController`: 124,184 B;
- `World`: 1,592 B;
- `Simulation`: 3,688 B;
- `SimulationSession`: 127,936 B;
- `SimulationRunner`: 128,088 B.

Portable snapshot:

- Controller section: 123,808 B;
- Simulation section: 1,548 B;
- World section: 1,364 B + cell_count;
- Header + footer: 112 B;
- Total: 126,832 B + cell_count;
- 256×128: 159,600 B;
- max world: 1,175,408 B.

`World` cells remain `std::vector`; target World must be preallocated by
`SimulationSession::create`. Snapshot module itself does not allocate.
Restore into a separate target requires one target session and World cells.

Окончательное архитектурное решение для MCU:

- snapshot/restore — PC-механизм для сохранения и продолжения
  исследовательских экспериментов;
- MCU не обязан реализовывать или использовать snapshot/restore;
- после потери питания MCU запускает симуляцию заново с сохранённым либо
  новым seed;
- внешнее хранилище полного snapshot на MCU не требуется;
- держать две полные `SimulationSession` на MCU для restore не требуется;
- это не меняет общие требования к детерминизму Core.

Snapshot API остаётся в Core и не зависит от платформы. Full max snapshot
(1,175,408 B) не является целевым MCU-сценарием; MCU runtime measurements
остаются Stage 11.

CRC cost is O(snapshot bytes); FNV cost is O(controller fields + hashes).
Validate/apply each read the snapshot twice (two passes) from a seekable source.

Stage 03.5b.4 reader добавляет только fixed buffers: 108-byte header,
маленькие field buffers (1–8 bytes), массив активных Body (≤64), компактные
массивы validation для одной Network и `SnapshotInfo`. Полный snapshot в
памяти не строится;
reader/validator не делают heap allocation и не используют FP/OS/filesystem.
Проверка cells под телами выполняется bounded auxiliary re-read, без bitmap
на 128 KiB.

## 10. Test plan

### 10.1 Hash primitives

- FNV-1a 64 known vectors: empty = `0xCBF29CE484222325`,
  `"a"` = `0xAF63DC4C8601EC8C`, `"foobar"` = `0x85944171F73967E8`,
  `"123456789"` = `0x06D5573923C6CDFC`.
- CRC-32/ISO-HDLC known vector `"123456789"` = `0xCBF43926`.
- `update_u8`/byte, bool 0/1, i16 min/max/-1 and streaming byte sequence.
- `NeuralController::state_hash` compile-time `noexcept` check.
- Header CRC excludes its last 4 bytes; footer CRC covers all preceding
  bytes including header CRC.
- Mixing signed i16 encodes two's-complement, not sign-extended host value.

### 10.2 NeuralController hash

- Two fresh default controllers have equal hash.
- Hash changes when any of: NetworkSlot state, OrganismId, active counts,
  topology revision, schema version, neuron ID/generation, bias, output,
  kind, activation, channel, flags, synapse ID/endpoints, weight, flags,
  reserved, factory seed/kind changes.
- Inactive/retired slot generation history changes hash.
- Recurrent `output_q8_8` changes hash.
- Empty/Bound/Failed transitions change hash.
- `reset()` changes hash if generation history remains; deterministic repeat
  reset.
- Hash does not depend on object address or padding.
- Compile-time checks: `World::state_hash`, `Simulation::state_hash`,
  `NeuralController::state_hash` and `SimulationSession::state_hash` are
  `noexcept` after the Stage 03.5b signature change.

### 10.3 Session hash

- Fresh session and two independently created identical sessions have equal
  hash.
- Changing `config.seed`, tuning, tick_count, organism/World state, controller
  state, or initialized flag changes hash.
- `log_level` does not change hash.
- `Simulation::state_hash` remains compatible and equal for equal Simulation
  state.
- Combined hash domain separation: known altered simulation/controller hashes
  produce different combined values.
- Uninitialized session hash is deterministic and distinct from initialized
  empty session.
- Session/simulation tuning invariant holds after create/reset/restore; a
  deliberately divergent private tuning value causes validation/hash mismatch
  or is rejected by the restore target check.

### 10.4 Snapshot write/measure

- `snapshot_measure` equals exact v1 total size formula.
- Same session written twice yields byte-identical snapshot.
- No trailing bytes; header/footer CRC match.
- Custom factory → `UnsupportedFactory` from measure/write.
- Uninitialized session → `InvalidSession`.
- Sink failure → `IoError`; partial external output is not accepted as valid.
- Source/sink callbacks do not allocate; no dynamic containers.
- Maximum `cell_count = 1,048,576` passes size/overflow checks; max v1 total is
  1,175,408 B.

### 10.5 Snapshot restore

Реализовано в `tests/test_snapshot_restore.cpp` (Stage 03.5b.4, 410 Core
tests total).

- Round-trip at tick 0: simulation/controller/combined hashes equal.
- Round-trip mid-run with recurrent state; next N ticks/actions/hashes equal
  original continuation.
- Bindings Empty/Bound/Failed restored.
- Failed slot does not retry factory after restore.
- Inactive NeuronId/SynapseId generation history restored; stale IDs remain
  stale exactly.
- World cells/body slots, free/retired organism generations, tuning, tick_count
  restored.
- Restore into fresh target with matching dimensions succeeds.
- Repeated restore into another fresh target succeeds; previous restore does
  not affect source.
- Header corruption, payload corruption, footer corruption → `BadChecksum`.
- Wrong magic/version/schema → matching error.
- Wrong section sizes/total formula → `SchemaMismatch`; trailing bytes →
  `SourceSizeMismatch`.
- Too-small/different target dimensions → `TargetMismatch`.
- Source without rewind → `SourceNotSeekable`; missing size/read callbacks →
  `InvalidSource`.
- `source_size != header.total_size` (too short, too long, trailing bytes) →
  `SourceSizeMismatch`; EOF during read → `Truncated`; transport failure →
  `IoError`.
- Source changes between validation/apply → `SourceChanged`/`BadChecksum`/
  `HashMismatch`; target invalid.
- Target factory seed differs from snapshot but all controller slots Empty →
  restore succeeds and sets snapshot seed.
- Target with any Bound/Failed controller slot → `TargetMismatch`.
- Target with valid Retired body/organism slots (max generation, canonical
  payload) is accepted; Active or malformed Retired target slots →
  `TargetMismatch`.
- Target with different world dimensions → `TargetMismatch`.
- Restore failure after apply starts → target `initialized_=false`, unusable;
  a new `SimulationSession::create` recovers, while old active session is
  unchanged.
- Old live session unchanged after every restore failure.
- Target after failure cannot be ticked as a valid session (`initialized_`
  false or equivalent invalid state).
- Inactive Network slots with nonzero bias/output/kind/activation/channel/
  flags or nondefault Synapse endpoints/weight/flags/reserved are rejected
  even when `Network::validate()` would skip them.
- Generation history, including retired `kMaxGeneration`, round-trips exactly.
- Input neuron nonzero `output_q8_8` is rejected; Identity/ReLU outputs outside
  [-256,256]/[0,256] are rejected.
- Empty slot with nonzero organism or active topology is rejected; Failed
  slot with active topology/counters is rejected; Bound slot with slot-index/
  generation mismatch is rejected.
- Free/Retired World/Simulation payload deviations are rejected; active
  counters must match active slots.
- Unknown CellType/SlotState/NeuronKind/Activation/MoveDir values and alive
  bytes other than 0/1 are rejected.

### 10.6 Replay regression

Реализовано в `tests/test_snapshot_replay.cpp` (Stage 03.5b.5, 415 Core
tests total):

- продолжение после snapshot на tick N: сравнение combined hash после каждого
  последующего tick;
- snapshot на tick 0: восстановление во вторую сессию и сравнение каждого tick;
- одинаковые события после restore: одинаковые spawn/remove на одинаковых
  boundaries дают одинаковую последовательность hash;
- разный порядок spawn/remove даёт обнаруженное расхождение и диагностирует
  первый divergent tick;
- одинаковые события на разных tick boundaries дают обнаруженное расхождение
  и диагностирует первый divergent tick.

Полноценный event log, формат replay-команд и Desktop UI не реализованы.

### 10.7 Non-goals/regression

- No changes to Controller public interface beyond `state_hash`/snapshot friend
  seams.
- No sensor/decoding/biology changes.
- No public mutation access to private NetworkSlot.
- Native Core, Desktop and Windows cross builds; no MCU runtime claim.

## 11. Implementation split

To reduce risk:

1. **03.5b.1 — hash primitives and NeuralController hash (implemented/verified)**
   - shared explicit FNV mixers/access seam;
   - `NeuralController::state_hash`;
   - hash tests; 342 Core tests passed.
2. **03.5b.2 — combined session hash (implemented/verified)**
   - `simulation_hash`, `controller_hash`, `state_hash`;
   - domain/version tests; no snapshot; 351 Core tests passed.
3. **03.5b.3 — Snapshot writer/measure (implemented/verified)**
   - header/sections/CRC, sink APIs;
   - deterministic size/write tests; 365 Core tests passed.
4. **03.5b.4 — Snapshot validator/restore (implemented/verified)**
   - two-pass validation/apply into fresh target;
   - failure injection, source-mutation and old-session preservation tests;
   - 410 Core tests passed.
5. **03.5b.5 — Deterministic snapshot/replay regression (implemented/verified)**
   - post-restore tick comparisons; event-order and event-boundary tests;
   - first-divergent-tick diagnostics; 415 Core tests passed;
   - no event-log format/UI.
6. **03.5c — Replay diagnostics (documented/closed by 03.5b.5)**
   - per-tick hash через caller-owned `state_hash()`;
   - first-divergence diagnostics уже покрыты тестами b.5;
   - no production callbacks/fixed trace/event log/replay API.

No extra public API beyond necessary hash/snapshot functions; `SnapshotAccess`
and hash access helpers remain internal.

## 12. Open questions

1. **Target creation ergonomics.** Restore currently requires caller to create
   a fresh `SimulationSession` with matching dimensions before restore. Should
   a future `snapshot_prepare_target`/header-info helper be added, or is
   caller-created target sufficient?
2. **Snapshot storage.** File/stream location remains Desktop/Stage 10 work;
   MCU snapshot storage and seekable source support are explicitly out of
   scope.
3. **Cross-platform behavior.** Format portability is specified, but
   bit-identical behavior on Windows/Linux/ARM requires future authoritative
   tests.
4. **Custom factory/genome.** v1 supports only default factory; genetics will
   require stable multi-factory descriptor and snapshot v2.
5. **Event log.** Full replay command/event log format is deferred; only
   snapshot + deterministic ticks are in scope.
6. **MCU memory.** Full-session/World cell budget needs Stage 11 measurements;
   snapshot streaming and two full sessions on MCU are not required.

## 13. Non-goals

- No snapshot save/load UI.
- No replay command format.
- No learning, mutation, crossover or genetics.
- No sensor/action/biology changes.
- No replacement of `Simulation::state_hash` or raw memory snapshot.
- No MCU snapshot/restore implementation or external full-snapshot storage.
- No requirement to keep two full SimulationSession instances on MCU.
- MCU restart after power loss uses a saved or new seed; snapshot restore is a
  PC workflow.
- No MCU runtime claim without hardware measurement.
