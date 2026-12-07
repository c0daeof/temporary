# NeuralWorld — Stage 03.5: Simulation Integration and Snapshot/Replay Design

Версия: 1.0 (design-only).
Базовая контрольная точка: `21216e169adeb4e80499517c17c2a70e403bb9b5`.
Ветка: `main`.

Статус: **design proposal на ревью**. Исходный код, тесты, CMake и Desktop
в рамках этой задачи не изменялись. Stage 03.5 не реализован.

## 1. Цель и границы Stage 03.5

Stage 03.5 должен связать существующий `NeuralController` с Simulation и
определить переносимую политику snapshot/restore/replay для полного состояния
нейронной симуляции.

В Stage 03.5 предлагается реализовать:

1. Core-координатор `SimulationSession`, владеющий одной `Simulation` и одним
   `NeuralController`.
2. Интеграцию `SimulationSession` в Desktop `SimulationRunner` вместо
   `IdleController`.
3. `NeuralController::state_hash()` и combined state hash.
4. Переносимый snapshot/restore Simulation + NeuralController.
5. Детерминированный replay и per-tick проверку state hash.
6. Core-only тесты интеграции, snapshot, restore и replay.

В Stage 03.5 не входят:

- мутации, crossover, генетика, обучение и память;
- sensor schema v2, action schema v2 и новые действия;
- полноценный Desktop save/load UI (Stage 10);
- универсальная система сериализации произвольных типов;
- динамическое выделение памяти в Core hot path;
- изменения `Organism`, `Sensors`, `ActionCommand` или `Network::evaluate`
  без отдельного согласования.

## 2. Аудит фактического состояния

### 2.1 Simulation

`Simulation` владеет `World` по значению и массивом
`std::array<OrganismSlot, kMaxOrganisms>`. Контроллер не хранится.

`Simulation::tick(Controller&)` выполняет:

1. Preflight validation всех Active organisms, включая мёртвых.
2. Sense: `gather_sensors` для всех Active living до первого `decide`.
3. Decide: `controller.decide(sensors[i], organism)` для всех Active living
   в возрастающем slot order; команды сохраняются в локальный массив.
4. Move: валидированный `move_phase` в возрастающем slot order.
5. Physiology: для всех Active living, `move_cost` только при успешном шаге.
6. Death marking: мёртвым ставится `intent = None`, удаления пока нет.
7. Removal: мёртвые Active удаляются в возрастающем slot order.
8. `tick_count_` увеличивается на 1 при успехе, saturating на `UINT64_MAX`.

Локальные массивы: `Sensors[32]`, `ActionCommand[32]`, `present[32]`,
`moved[32]` — около 2144 B. В tick нет RNG, FP, dynamic allocation и вызовов
Desktop/OS. Controller state не хэшируется и не откатывается.

`Simulation::state_hash()` включает:

- `World::state_hash()` (dimensions, cave, cells, body slots);
- `tick_count_`;
- восемь полей `PhysiologyTuning`;
- для каждого из 32 organism slots: state u8 и generation u32;
- для Active organisms: OrganismId, BodyId, physiology, age, alive и intent.

`active_organisms_` отдельно не хэшируется: он выводится из slot states.
`Config` (seed, log level) и Controller state в Simulation hash не входят.
RNG в Simulation отсутствует во время tick; `Rng` используется только при
создании World и не сохраняется в Simulation/World.

### 2.2 World

`World` хранит `std::vector<CellType> cells_`, `std::array<BodySlot, 64>`,
`active_bodies_` и `start_cave_`. Публичный API предоставляет только
read-only доступ к клеткам/телам; mutable-доступа нет.

`World::state_hash()` явно хэширует:

- width, height, start cave;
- все клетки в фиксированном порядке;
- все 64 body slots: state, generation, а для Active — Body.

`World` использует `std::vector` для клеток; это существующая память мира, а
не часть снапшот-алгоритма. Публичного snapshot/copy/restore API у World нет.
Implicit copy World возможен, но копирует `std::vector` и не является
поддерживаемым snapshot-механизмом.

### 2.3 Organism и OrganismId

`Organism` — plain data: `OrganismId`, `BodyId`, `Physiology`, `MoveDir
intent`. `OrganismId` содержит `uint32_t slot` и `uint32_t generation`.

Simulation generation слота начинается с 0 только как неактивное значение.
Первый Active получает generation 1. Повторное использование slot выдаёт
generation + 1; при `UINT32_MAX` слот переходит в `Retired` навсегда.
Generation 0 не является валидным активным ID.

Simulation не отправляет Controller события spawn/death/remove. Controller
видит только `Organism` в очередном `decide`.

### 2.4 NeuralController

`NeuralController` — `Controller`, реализованный в Stage 03.4:

- 32 fixed `NetworkSlot` по `OrganismId.slot`;
- состояния `Empty`, `Bound`, `Failed`;
- полный binding по slot + generation;
- lazy создание сети при первом `decide` живого организма;
- `Network::clear()` перед bind, factory, затем `Network::validate()`;
- `Failed` latching для точного `OrganismId`;
- `reset()` очищает сети через `Network::clear()`, сохраняя generation
  history;
- `decide` — `const noexcept`, `slots_` — `mutable`;
- `NetworkSlot`, Network state и `Neuron::output_q8_8` persistent между
  вызовами;
- нет публичного доступа к сетям, нет `state_hash`, нет snapshot API.

`NeuralController` ключуется только `OrganismId`. Он не содержит Simulation
identity/epoch. Один Controller нельзя безопасно использовать с разными
Simulation, в которых могут совпасть `OrganismId`.

### 2.5 NetworkFactory и Network

`NetworkFactory` — value-структура `{function pointer, seed}`. Default factory
создаёт 40 Input + 9 Output neurons, без Hidden/synapses, Identity, bias 0.
Seed default factory сейчас игнорируется; factory seed всё равно должен быть
частью будущего snapshot/replay, чтобы не потерять параметр инициализации.

`Network` хранит 64 Neuron и 192 Synapse slots с generation history. `clear()`
сохраняет generation history, `reset_state()` обнуляет только persistent
outputs. Валидная сеть может содержать произвольную разрешённую топологию.

Snapshot не может сохранять только активную топологию: для защиты от stale
`NeuronId`/`SynapseId` необходимо сохранять и generation history неактивных
слотов.

### 2.6 Desktop SimulationRunner

`SimulationRunner` сейчас владеет `Simulation` и `IdleController`:

- `create_world` вызывает `Simulation::create`;
- spawn демонстрирует 8 организмов;
- `update` вызывает `simulation_.tick(controller_)`;
- `reset` пересоздаёт Simulation, но не вызывает `controller_.reset()`, так
  как IdleController stateless.

После интеграции NeuralController `reset` обязан очищать и сеть, иначе
`OrganismId` generation может совпасть с прежним run.

### 2.7 Что отсутствует

- Нет Core-класса, который одновременно владеет Simulation и NeuralController.
- Нет snapshot/restore ни для World, ни для Simulation, ни для Controller.
- Нет `NeuralController::state_hash`.
- Нет per-tick replay trace и combined hash.
- Нет API для записи клеток World в snapshot или восстановления приватных
  network slots без расширения доступа.

## 3. Предлагаемая архитектура интеграции

### 3.1 Решение по владению

`Simulation` остаётся нейтральным к Controller и сохраняет существующий
`tick(Controller&)`. Владельцем пары «Simulation + NeuralController» становится
новый Core-класс `SimulationSession`.

Почему не добавлять NeuralController внутрь Simulation:

- `Simulation` не должен знать о нейросетевой топологии и snapshot-политике;
- существующий `Controller` interface и `Simulation::tick(Controller&)`
  остаются пригодными для тестовых/скриптовых контроллеров;
- `SimulationSession` можно использовать на MCU без Desktop;
- reset/state hash/snapshot обоих компонентов координируются в одном месте;
- исключается случайное использование одного NeuralController с разными
  Simulation.

Почему не ограничиваться `SimulationRunner`:

- `SimulationRunner` находится в Desktop и не должен становиться обязательным
  владельцем Core state;
- Core replay/snapshot должны работать без SDL/ImGui;
- MCU-прошивка не обязана тянуть Desktop runner.

### 3.2 `SimulationSession`

Предлагаемый API:

```cpp
struct SimulationSessionConfig {
    Config config{};
    PhysiologyTuning tuning = kDefaultPhysiologyTuning;
    NetworkFactory factory{};
};

class SimulationSession {
public:
    static Status create(const SimulationSessionConfig& config,
                         SimulationSession& out) noexcept;

    Status reset() noexcept;
    Status tick() noexcept;

    Status spawn_in_cave(const Physiology& initial, OrganismId& out) noexcept;
    Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                               OrganismId* out_ids,
                               std::size_t out_capacity) noexcept;
    Status remove_organism(OrganismId id) noexcept;

    const Simulation& simulation() const noexcept;
    const NeuralController& controller() const noexcept;

    std::uint64_t simulation_hash() const noexcept;
    std::uint64_t controller_hash() const noexcept;
    std::uint64_t state_hash() const noexcept;

private:
    Config config_{};
    PhysiologyTuning tuning_{};
    Simulation simulation_{};
    NeuralController controller_{};
    bool initialized_ = false;
};
```

Семантика:

- `create`: валидирует config/tuning через `Simulation::create`, создаёт
  NeuralController с переданным factory. При ошибке `out` остаётся
  неинициализированным.
- `tick`: вызывает `simulation_.tick(controller_)`. Simulation по-прежнему
  видит только `Controller&`; NeuralController не получает World.
- `spawn_*`/`remove_organism`: делегируют Simulation; Controller не получает
  отдельных callbacks. Lazy binding остаётся ответственным за новые
  generation.
- `reset`: `Simulation::create(config_, tuning_, simulation_)` создаёт мир
  заново и очищает реестр; затем `controller_.reset()`. Порядок до первого
  tick; старые Networks не должны пережить reset.
- `simulation_hash`: `simulation_.state_hash()`.
- `controller_hash`: новый `NeuralController::state_hash()`.
- `state_hash`: combined hash с domain separator; существующий
  `Simulation::state_hash` не меняется.
- `SimulationSession` не копируется неявно: копирование 124+ KB сетей и
  World vector не должно быть скрытой операцией. Реализация должна явно
  решить copy/move policy; рекомендуется non-copyable.
- `SimulationSession` создаётся один раз (member/static), а не в hot path.

### 3.3 Интеграция в Desktop SimulationRunner

Будущая реализация заменяет:

```cpp
Simulation simulation_;
IdleController controller_;
```

на:

```cpp
SimulationSession session_;
```

- `create_world` вызывает `session_.reset()` или `create` с теми же config,
  tuning и `NetworkFactory`.
- `spawn_demo_organisms` вызывает `session_.spawn_initial_group`.
- `update` вызывает `session_.tick()`.
- `simulation()` getter возвращает `session_.simulation()`.
- `reset` вызывает `session_.reset()`; UI-состояние Start/Pause/accumulator
  остаётся в Desktop.
- `IdleController` остаётся test-only/legacy и не используется нейронным
  запуском.

Default factory нейтральна, поэтому первый запуск после интеграции не даст
нового движения: организмы будут получать `None`. Это ожидаемо для Stage
03.5; реальное поведение появится после эволюции/генетики.

### 3.4 Последовательность одного tick

1. `SimulationSession::tick` вызывает `Simulation::tick(controller_)`.
2. Simulation собирает Sensors для всех живых Active.
3. Simulation вызывает `NeuralController::decide` в возрастающем slot order.
4. Controller при необходимости лениво создаёт/пересоздаёт Network по полному
   `OrganismId`; затем делает encode/evaluate/decode.
5. Simulation применяет команды, физиологию, death marking и removal.
6. Session hash доступен после завершения tick.

## 4. Жизненный цикл NetworkSlot

### 4.1 Таблица событий

| Событие | Simulation | NeuralController |
|---|---|---|
| spawn organism | new slot/generation, Active | ничего; слот может оставаться Empty или старым stale |
| первый decide после spawn | вызывает decide | создаёт новый Network, binding Bound |
| последующие tick живого | вызывает decide | использует Network; recurrent state сохраняется |
| смерть в текущем tick | decide был вызван, затем death/removal | Network остаётся Bound до reuse/reset |
| remove_organism | слот Free, generation сохраняется | ничего; binding stale |
| повторное использование slot | generation+1 | следующий decide видит mismatch, `clear`, новый binding |
| session reset | новый World/organism IDs | `reset()` очищает все Networks, generation history сохраняется |
| snapshot restore | восстанавливается exact state | восстанавливаются exact slots/bindings/Networks |
| factory/validation error | tick продолжается | Failed latching, action None |

### 4.2 Важные следствия

- Binding не создаётся при spawn; первый tick может быть после snapshot.
- Мёртвый организм не получает `decide`; его сеть не удаляется, но и не
  развивается.
- Старый `NeuronId`/`SynapseId` не должен переходить новому организму:
  `Network::clear()` сохраняет generation history.
- Пустой/неинициализированный Controller slot допустим для Active organism,
  если snapshot сделан между spawn и первым tick.
- Failed state также является частью состояния и должен сохраняться.
- Использовать один `NeuralController` с двумя разными Simulation нельзя:
  generation совпадут. `SimulationSession` фиксирует пару один-к-одному.

## 5. Snapshot/restore policy

### 5.1 Выбранная модель: единый snapshot

Один snapshot содержит оба раздела:

1. Simulation/World.
2. NeuralController.

Единый snapshot выбран вместо двух независимых, потому что состояние
Controller связано с `OrganismId`/generation, а World/организмы должны
восстанавливаться вместе с сетями. Раздельные snapshots допускали бы
восстановление несовместимых половин.

Владелец консистентности — `SimulationSession`; нижнеуровневые функции
snapshot работают с ним как с единым объектом. Snapshot снимается только на
tick boundary: caller обязан остановить tick loop (Desktop — Pause) и не
вызывать одновременно `tick()` и `snapshot_write()`.

### 5.2 API

Предлагается `core/include/neuralworld/snapshot.h`:

```cpp
enum class SnapshotError : std::uint8_t {
    None = 0,
    InvalidArgument,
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
    HashMismatch,
    SourceNotSeekable,
};

struct SnapshotSink {
    void* context = nullptr;
    bool (*write)(void* context, const void* data,
                  std::size_t size) noexcept = nullptr;
};

struct SnapshotSource {
    void* context = nullptr;
    bool (*read)(void* context, void* data,
                 std::size_t size) noexcept = nullptr;
    bool (*rewind)(void* context) noexcept = nullptr;
};

struct SnapshotInfo {
    std::uint16_t format_version = 1;
    std::uint32_t world_width = 0;
    std::uint32_t world_height = 0;
    std::uint64_t tick_count = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
    std::uint32_t factory_kind = 0; // 0 = default factory
    std::uint64_t factory_seed = 0;
    std::uint64_t config_seed = 0;
};

SnapshotError snapshot_measure(const SimulationSession& session,
                              std::uint64_t& out_size) noexcept;
SnapshotError snapshot_write(const SimulationSession& session,
                            SnapshotSink& sink) noexcept;
SnapshotError snapshot_validate(SnapshotSource& source,
                               SnapshotInfo& out_info) noexcept;
SnapshotError snapshot_restore(SnapshotSource& source,
                              SimulationSession& out_session) noexcept;
```

- `SnapshotSink`/`SnapshotSource` — единственный I/O boundary; Core не знает о
  файлах, ОС, SDL или ImGui.
- `snapshot_measure` не пишет и не выделяет память.
- `snapshot_write` только читает session.
- `snapshot_validate` требует `rewind`, проверяет весь snapshot и
  восстанавливает source в начало.
- `snapshot_restore` требует уже созданный целевой `SimulationSession` с
  matching world dimensions; snapshot-модуль не выделяет память и не меняет
  живой session.
- `NetworkFactory` function pointer не сериализуется. Snapshot хранит
  `factory_kind` (0 = default) и `factory_seed`; non-default factory в
  Stage 03.5 отвергается `UnsupportedFactory`.

### 5.2.1 Доступ к приватному состоянию

`World`, `Simulation`, `Network` и `NeuralController` намеренно не
публикуют mutable-доступ к внутренним массивам. Snapshot-модулю нужен
internal access seam, а не новый публичный API.

Предлагается один Core-internal `SnapshotAccess`, объявленный как `friend`
в этих классах и определённый в `core/src/snapshot.cpp`/`snapshot_access.h`:

```cpp
struct SnapshotAccess {
    // explicit getters/setters or field views for serialization only
};
```

`SnapshotAccess` не входит в публичный API, не используется в hot path и не
позволяет внешнему коду обходить инварианты. Snapshot-модуль использует
только explicit field serialization; raw memory, padding и указатели не
копируются.

### 5.3 Формат

Формат v1 — explicit little-endian, без raw struct bytes, padding и указателей.
Все поля фиксированной ширины; строки/динамические контейнеры отсутствуют.

Header (логическая схема):

```text
magic                 u32   "NWS5"
format_version        u16   1
header_size           u16
flags                 u32   0
total_size            u64
simulation_section_size u32
controller_section_size u32
world_width           u32
world_height          u32
cell_count            u32
input_schema_version  u32
output_schema_version u32
factory_kind          u16
reserved              u16
factory_seed          u64
config_seed           u64
tick_count            u64
simulation_hash       u64
controller_hash       u64
state_hash            u64
header_checksum       u64
```

После header:

1. **Simulation section**
   - World dimensions, start cave, cell count, cells (`u8` each), body
     capacity/active count, all 64 body slots (state u8, generation u32,
     active Body fields), start cave.
   - Organism slots: state u8, generation u32; Active organism fields:
     `OrganismId`, `BodyId`, physiology fields, age, alive, intent.
   - `active_organisms`, `tuning` (8 × u32), `tick_count`, `config_seed`
  (provenance/reset; не влияет на уже сгенерированные cells).
2. **Controller section**
   - all 32 `NetworkSlot`: state u8, full `OrganismId`, full Network.
   - Network: active counts, topology revision, schema versions, all 64 neuron
     slots (id slot/generation, bias, output, kind, activation, channel,
     flags), all 192 synapse slots (id, from, to, weight, flags, reserved).
3. Footer checksum (`u64`) over header+payload.

Секции имеют длины, чтобы валидатор мог проверить отсутствие trailing bytes и
не выходить за границы. Format version и schema versions проверяются до
мутаций.

### 5.4 Что именно сохраняется

Simulation section:

- World width/height, start cave, cell count and every cell;
- World body slots, including Free/Retired states and generation history;
- simulation organism slots, including Free/Retired generations;
- Active organism IDs, body IDs, physiology, age, alive, intent;
- `active_organisms_`, `active_bodies_`, `tick_count_`, tuning.

Neural section:

- controller factory kind/seed;
- slot state (Empty/Bound/Failed);
- full `OrganismId` binding;
- Network active counts, topology revision, input/output schema versions;
- all Neuron slots including inactive IDs/generations, bias, persistent
  `output_q8_8`, kind, activation, channel, flags;
- all Synapse slots including inactive IDs/generations, endpoints, weight,
  flags, reserved.

Не сохраняются:

- function pointer factory (только kind/seed);
- host pointers/ABI padding;
- Desktop speed/accumulator/wall-clock;
- `Log` state;
- `Config.log_level` (не влияет на tick; `config_seed` хранится как
  provenance для будущего reset/диагностики).

RNG state сейчас не нужен: `Rng` не хранится в Simulation/World и не
используется в tick. Если runtime RNG появится, snapshot format должен
получить отдельное поле/версию.

### 5.5 Restore и атомарность

Политика:

1. Caller создаёт **отдельный** `SimulationSession` с matching world dimensions
   (и default factory) до restore.
2. `snapshot_validate` полностью читает и проверяет header, section sizes,
   checksum, schema versions, hashes, World/body/organism invariants, all
   networks, bindings и bounds. Никакой target state не меняется.
3. `snapshot_restore` требует seekable source (`rewind`), делает validation
   pass, затем apply pass в новый target.
4. Apply не вызывает factory и не делает `Network::clear()`: поля Network
   копируются точно, включая generations и persistent outputs.
5. Target должен быть freshly created, без активных организмов и tick
   history; restore полностью перезаписывает его состояние. World dimensions
   должны совпадать с header; иначе `TargetMismatch`. Factory target —
   default (snapshot v1 не поддерживает custom factory). Stored
   `config_seed`/factory seed восстанавливаются через `SnapshotAccess`.
6. После apply вычисляются `simulation_hash`, `controller_hash`,
   `state_hash`; при несовпадении с header target считается invalid
   (`HashMismatch`), а caller не должен его использовать.
7. Живой/старый session не модифицируется. Caller заменяет старую session
   только при успешном restore. Это даёт атомарность на уровне session и
   сохраняет старый run при ошибке.

Целевой `SimulationSession` должен быть создан с теми же world dimensions.
Snapshot-модуль не создаёт World vector и не выделяет память; `World` vector
выделяется обычным `Simulation::create` до restore. Если target dimensions не
совпадают — `TargetMismatch`. Для MCU restore выполняется на старте, когда
старая session не нужна; double-buffer память не обязательна.

### 5.6 Валидация snapshot

До мутаций проверяется:

- magic, format version, header size, section sizes/trailing bytes;
- header/footer checksum;
- `input_schema_version`/`output_schema_version` и schema versions всех
  Network;
- dimensions/cell_count и точный размер cells;
- body slots: state/generation/active body fields;
- organism slots: state/generation, id == {slot,generation}, body exists,
  body 3×3, physiology valid;
- World/organism consistency: active body slots и organism body IDs;
- Network: active counters, NeuronId/SynapseId/generations, channel/kind/
  activation, flags, weights/bias, duplicate edges, Input incoming, no
  dangling endpoints;
- controller: state in {Empty,Bound,Failed}, slot organism.slot == index,
  valid `OrganismId`, Failed/Bound binding semantics;
- cross-check: для Active organisms допустимы Empty, Bound/Failed с exact
  `OrganismId`, либо stale binding другого generation (он будет пересоздан
  следующим decide); все binding IDs должны быть structurally valid;
- hashes after restore.

Invalid snapshot не должен давать частично валидный session.

## 6. Replay policy

### 6.1 Канонический replay

Основной replay Stage 03.5 — детерминированный neural run:

- те же `Config` (seed, world dimensions), `PhysiologyTuning`;
- тот же `NetworkFactory` kind/seed;
- та же последовательность spawn/removal;
- тот же `tick_count`/fixed timestep;
- те же `SimulationSession` и `NeuralController` состояния.

Для начального replay создаётся session, спавнятся организмы в том же порядке,
затем выполняются tick-и. Для resume replay восстанавливается snapshot на
tick N, после чего продолжаются tick-и. Wall-clock/Desktop speed не входят в
replay: биология шагает по tick, а не по времени кадра.

### 6.2 Команды

Current `Simulation` не принимает внешние ActionCommand: команды приходят
только от injected `Controller`. Поэтому для neural run отдельный command
stream не нужен: действия являются детерминированной функцией Sensors +
NeuralController state.

Existing `Simulation::tick(Controller&)` остаётся пригодным для тестового
`ReplayController`/`ScriptedController`: если в будущем появятся внешние
команды, их можно записывать как `ActionCommand[32]` per tick и replay-ить
через этот интерфейс. В Stage 03.5 такие команды не входят в snapshot format;
это отдельное диагностическое расширение.

### 6.3 Обнаружение расхождения

Checkpoint — caller-owned fixed data, без динамического контейнера в Core:

```cpp
struct RunCheckpoint {
    std::uint64_t tick = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
};
```

- После каждого tick caller может получить `session.state_hash()` (и
  отдельные simulation/controller hashes).
- Reference run пишет checkpoint для tick `t`: `tick_count`, simulation_hash,
  controller_hash, combined hash. Формат checkpoint — caller-owned fixed-size
  buffer/callback; Core не требует heap.
- При replay сравнивается первый несовпавший tick; выполнение
  останавливается и сообщается `first_divergent_tick`, а не только итоговый
  хеш.
- Snapshot restore сразу проверяет hashes на восстановленном tick; затем
  продолжение сравнивается per-tick.

### 6.4 Порядок

Детерминизм обеспечивается существующим порядком:

- spawn first-fit по slot order;
- Sense всех живых до Decide;
- Decide по возрастающему slot;
- Move/Physiology/Death/Removal по возрастающему slot;
- повторное использование slot — generation + 1;
- Controller создаётся/восстанавливается до первого tick;
- после snapshot restore Controller не вызывается с `reset()`, иначе
  восстановленные сети будут потеряны.

## 7. State hash policy

### 7.1 Существующий Simulation hash

`Simulation::state_hash()` остаётся без изменения для совместимости с
Stage 02–03 тестами. Он по-прежнему покрывает World, tick count, tuning,
organism slots and organisms, но не NeuralController.

### 7.2 `NeuralController::state_hash()`

Добавить public:

```cpp
std::uint64_t state_hash() const noexcept;
```

Hash должен включать:

- factory kind/seed;
- для всех 32 slots: state (Empty/Bound/Failed), полный `OrganismId`;
- для Network: active neuron/synapse counts, topology revision,
  input/output schema versions;
- all 64 Neuron slots: `NeuronId`, bias, `output_q8_8`, kind, activation,
  channel, flags;
- all 192 Synapse slots: `SynapseId`, from, to, weight, flags, reserved;
- inactive slots and generation history, чтобы stale-ID state влиял на hash.

Функция должна использовать явный little-endian FNV-1a порядок, как World/
Simulation, и не хэшировать raw memory/pointers/padding. Custom factory
function pointer не хэшируется; snapshot поддерживает только default factory.

### 7.3 `SimulationSession::state_hash()`

Combined hash:

```text
mix_u64(domain_simulation, simulation_.state_hash())
mix_u64(domain_controller, controller_.state_hash())
```

Доменные константы исключают совпадение с простым concatenation. Отдельные
`simulation_hash()` и `controller_hash()` остаются доступны для диагностики.
Snapshot header хранит все три; restore проверяет их после apply.

## 8. Память и snapshot budget

Host x86_64, C++17, измеренные структуры (не MCU guarantee):

| Объект | Host size |
|---|---:|
| `Network` | 3,864 B |
| `NetworkSlot` | 3,880 B |
| `std::array<NetworkSlot,32>` | 124,160 B |
| `NeuralController` | 124,184 B |
| `World` | 1,592 B |
| `Simulation` | 3,688 B |
| `SimulationSession` (estimated layout) | ~127.9 KB + World cells |

Portable field sums:

- `Network`: 3,860 B;
- `NetworkSlot`: 3,860 + 8 (OrganismId) + 1 (state) = 3,869 B;
- 32 slots: 123,808 B.

Snapshot v1 upper bound (uncompressed, explicit fields):

- Network section: ~123,808 B + section header;
- World section: cells up to 1,048,576 B + ~1,376 B metadata/slots;
- Organism/tuning/tick section: up to ~1,548 B;
- Header/footer/checksums: <200 B.

Итого:

- max world (1,048,576 cells): ~1.18 MB;
- typical 256×128 world (32,768 cells): ~160 KB;
- controller portable section: ~123.8 KB.

Это snapshot size, не host object size. Host `NeuralController` object is
124,184 B due ABI padding; portable serialization excludes padding. A full
snapshot buffer in RAM plus a live session exceeds typical ESP32 RAM; use a
streaming `SnapshotSink`/`SnapshotSource` external storage on MCU. `World`
cells remain an existing `std::vector` allocation; snapshot code itself does
not allocate or use dynamic containers.

## 9. Error handling

- `SimulationSession::create` returns `Status` for invalid config/tuning or
  world creation failure; output invalid.
- `NeuralController` factory/validation/evaluation failures remain safe
  `None` actions and `Failed`/`Bound` latching as in Stage 03.4; they do not
  fail Simulation tick.
- `snapshot_measure/write` return `SnapshotError`; write does not mutate
  session.
- `snapshot_validate` returns `SnapshotError`; source is left rewinded on
  success.
- `snapshot_restore` requires matching target; failure leaves old session
  untouched and target invalid.
- `Simulation::tick` failure сохраняет существующую частичную/неатомарную
  семантику; `SimulationSession::tick` возвращает `Status`, а replay обязан
  остановиться на этом tick и сообщить ошибку. Rollback нет.
- `SnapshotSource` without `rewind` → `SourceNotSeekable`.
- unknown format/schema → `UnsupportedVersion`/`SchemaMismatch`.
- structural corruption → `InvalidWorld`/`InvalidOrganism`/`InvalidNetwork`/
  `InvalidBinding`.
- checksum/hash mismatch → `BadChecksum`/`HashMismatch`.
- No exceptions cross Core snapshot/restore/tick boundaries.

## 10. Test plan (Core-only)

### 10.1 Session integration

1. Create session, spawn group, tick with default NeuralController: actions
   `None`; Simulation hash changes by tick.
2. First decide binds slot; repeated decide reuses recurrent state.
3. Two organisms independent slots; death/removal leaves stale binding; new
   generation rebinds after `Network::clear`.
4. Session `reset` clears Simulation and Controller; same OrganismId can be
   reused without stale network.
5. One session uses one Controller; invalid/stale IDs and dead organisms
   produce `None` without network mutation.
6. Factory error/evaluation error behavior under tick: safe `None`, tick
   continues.
7. Desktop runner integration test (implementation stage): runner uses
   session, reset resets both, Start/Pause/Reset remains deterministic.

### 10.2 Snapshot

1. Snapshot at tick 0, restore into fresh session, compare simulation/
   controller/combined hashes.
2. Snapshot mid-run with recurrent network state; restore; next N actions and
   hashes match the original continuation.
3. Snapshot includes Empty, Bound and Failed slots; Failed does not retry
   factory after restore.
4. Snapshot preserves inactive NeuronId/SynapseId generation history; stale
   IDs remain invalid/valid exactly as before.
5. Snapshot preserves World cells/body slots, organism free/retired
   generations, tuning, tick count.
6. Snapshot size matches `snapshot_measure`; no trailing bytes.
7. Invalid magic/version/schema/truncation/checksum/hash/target dimension →
   correct error; old live session unchanged.
8. Restore into fresh target with matching dimensions succeeds; failed restore
   leaves target unsafe/uninitialized and never partially valid.
9. Source without rewind → `SourceNotSeekable`; write sink error → `IoError`.
10. Snapshot default factory only; custom factory → `UnsupportedFactory`.

### 10.3 Replay and hash

1. Two sessions with same config/factory/seed/spawn order produce identical
   per-tick hashes and actions.
2. Hash differs when a weight, bias, persistent output, binding state,
   inactive generation, or organism physiology changes.
3. Restore hash before/after: snapshot hash equals recomputed hash.
4. Replay from snapshot at tick N matches reference tick N+1...; first
   mismatch reports exact tick.
5. Replay after session reset from initial config matches reference.
6. Fixed timestep: Desktop speed/wall time does not affect tick sequence.
7. No heap/FP/RNG symbols in new Core snapshot/session hot paths; snapshot
   callbacks are caller-owned.

### 10.4 MCU / portability

- Compile-only C6/S3 build once implementation is approved.
- Static size assertions for fixed arrays; no `std::vector` in snapshot module.
- Snapshot source/sink interface has no OS/Desktop dependency.
- Measure actual session/snapshot RAM and stack in Stage 11; host sizes are
  not MCU guarantees.

## 11. Разделение реализации

1. **03.5a — Session integration**
   - `SimulationSession` Core class;
   - Desktop `SimulationRunner` uses session;
   - reset coordination and basic neural integration tests;
   - no snapshot yet.

2. **03.5b — Hash and snapshot**
   - `NeuralController::state_hash`;
   - combined session hash;
   - internal `SnapshotAccess` for World/Simulation/Network/Controller;
   - portable v1 writer/validator/restore;
   - roundtrip/invalid/atomicity tests.

3. **03.5c — Replay/diagnostics**
   - per-tick checkpoint callbacks/fixed trace;
   - first-divergence detection;
   - snapshot resume tests;
   - no new file/UI format.

4. **03.5d — Desktop integration polish**
   - reset/Start/Pause interaction with session;
   - pause-before-snapshot contract;
   - no full save/load UI (Stage 10).

## 12. Критерии приёмки

- `SimulationSession` is the only owner of the paired simulation/controller.
- `Simulation::tick(Controller&)` remains unchanged and no Desktop/Core
  dependency is introduced.
- New generation, death, removal and reset cannot leak recurrent state.
- Snapshot includes full World, organisms, Network topology, IDs/generations,
  weights, activations, flags, persistent outputs, bindings and factory
  parameters.
- Snapshot never serializes raw structs/padding/pointers.
- Restore validates before applying and never mutates a live session on
  failure.
- `Simulation::state_hash` remains compatible; controller/session hashes are
  explicit and include inactive generation history.
- Replay from config/seed and from snapshot is deterministic and detects the
  first divergent tick.
- Core builds without SDL/ImGui/OS; snapshot code is callback-based and not
  dependent on dynamic containers.
- Host sizes documented; MCU numbers measured later.

## 13. Открытые вопросы

1. **Session ownership.** Предлагается Core `SimulationSession`; нужно
   подтвердить, что это предпочтительнее владения только в Desktop
   `SimulationRunner`.
2. **Factory seed source.** Default factory сейчас игнорирует seed. Нужно
   решить, будет ли seed браться из `Config.seed`, отдельного session config
   или будущего genome; snapshot должен сохранять фактическое значение.
3. **Snapshot source/sink and seekability.** Предлагается callback API с
   обязательным `rewind` для двухфазного restore. Нужно подтвердить, что
   ReadOnly/stream интерфейс с seek приемлем для MCU/Desktop.
4. **Atomic restore memory.** Предлагается restore в отдельный fresh
   `SimulationSession`, чтобы не портить live run. На MCU это может требовать
   освобождения старой session; нужно подтвердить стратегию памяти.
5. **Custom factory persistence.** Stage 03.5 поддерживает только default
   factory; custom function pointer не сериализуется. Будущая генетика
   потребует `factory_kind`/genome descriptor и новый snapshot version.
6. **State hash scope.** Оставлять ли `Simulation::state_hash` без
   Controller (для обратной совместимости) и использовать
   `SimulationSession::state_hash` для combined replay; предлагается именно
   так.
7. **External command replay.** Для neural run отдельный command stream не
   нужен; для будущих внешних действий потребуется `ReplayController`/
   command log отдельного формата, не часть snapshot v1.
8. **Snapshot UI/save location.** Полноценный Desktop save/load UI
   откладывается до Stage 10; Stage 03.5 определяет только Core format.
