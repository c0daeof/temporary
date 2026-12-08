# NeuralWorld — Stage 03.5: Simulation Integration and Snapshot/Replay Design

> Historical/superseded note: актуальная реализация и уточнения описаны в
> более поздних документах Stage 03.5a/03.5b (`STAGE_03_5B_DESIGN.md`).
> Пункты этого design, помеченные ниже как superseded, сохранены для истории
> и не отражают текущее состояние репозитория.

Версия: 1.1 (design-only, review corrections).
Базовая контрольная точка: `21216e169adeb4e80499517c17c2a70e403bb9b5`.
Ветка: `main`.

Статус: **design proposal на повторное ревью**. Учтены замечания по
checksum, two-pass restore, factory compatibility, replay events и lifecycle.
Исходный код, тесты, CMake и Desktop не изменялись. Stage 03.5 не реализован.

> Historical status note: утверждение «Stage 03.5 не реализован» относится к
> моменту создания этого design document. На текущий момент Stage 03.5a/03.5b
> реализованы; актуальная архитектура описана в `STAGE_03_5B_DESIGN.md`.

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

### 2.6 Desktop SimulationRunner (historical/superseded)

> Superseded: текущий Desktop `SimulationRunner` использует
> `SimulationSession`; описание ниже сохранено как исторический аудит.

`SimulationRunner` сейчас владеет `Simulation` и `IdleController`:

- `create_world` вызывает `Simulation::create`;
- spawn демонстрирует 8 организмов;
- `update` вызывает `simulation_.tick(controller_)`;
- `reset` пересоздаёт Simulation, но не вызывает `controller_.reset()`, так
  как IdleController stateless.

После интеграции NeuralController `reset` обязан очищать и сеть, иначе
`OrganismId` generation может совпасть с прежним run.

### 2.7 Что отсутствует (historical/superseded)

> Superseded: перечисленные ниже API и механизмы реализованы в Stage 03.5a/03.5b.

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
    SimulationSession() = default;
    SimulationSession(const SimulationSession&) = delete;
    SimulationSession& operator=(const SimulationSession&) = delete;
    SimulationSession(SimulationSession&&) = delete;
    SimulationSession& operator=(SimulationSession&&) = delete;

    static Status create(const SimulationSessionConfig& config,
                         SimulationSession& out);

    Status reset();
    Status tick();

    Status spawn_in_cave(const Physiology& initial, OrganismId& out);
    Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                               OrganismId* out_ids,
                               std::size_t out_capacity);
    Status remove_organism(OrganismId id);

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

- `create`: нормализует null factory в default, проверяет, что factory —
  default (v1), валидирует config/tuning через `Simulation::create` и
  настраивает уже существующий default `NeuralController` через
  `configure(factory)`. Custom factory отклоняется с
  `ErrorCode::InvalidArgument` до создания Simulation/Controller. При любой
  ошибке/исключении create выполняет cleanup: `controller_.reset()`,
  `simulation_` invalid/empty, `initialized_ = false`; `out` остаётся
  неинициализированным/непригодным, без смешанного состояния.
- `tick`: вызывает `simulation_.tick(controller_)`. Simulation по-прежнему
  видит только `Controller&`; NeuralController не получает World.
- `spawn_*`/`remove_organism`: делегируют Simulation; Controller не получает
  отдельных callbacks. Lazy binding остаётся ответственным за новые
  generation.
- `reset`: сначала проверяются сохранённые config/tuning. Затем
  `Simulation::create(config_, tuning_, simulation_)` создаёт мир заново и
  очищает реестр; после успеха вызывается `controller_.reset()`. При ошибке
  session переводится в безопасное неинициализированное состояние:
  `simulation_` очищается, `controller_.reset()`, `initialized_ = false`.
  Смешанное состояние «старая Simulation + сброшенный Controller» или
  «новая Simulation + старый recurrent state» запрещено.
  `Simulation::create` фактически очищает `out` в начале; поэтому reset не
  обещает сохранить старый run при ошибке. Если caller нужен old-run
  preservation, он должен снять snapshot/использовать отдельную staged
  session; Stage 03.5 не требует двух полных `SimulationSession`
  одновременно.
- `simulation_hash`: `simulation_.state_hash()`.
- `controller_hash`: новый `NeuralController::state_hash()`.
- `state_hash`: combined hash с domain separator; существующий
  `Simulation::state_hash` не меняется.
- `SimulationSession` non-copyable и non-movable; скрытое копирование 124+ KB
  сетей и World vector запрещено. `create(config, out)` инициализирует уже
  существующий `out` in place, без return-by-value и больших временных
  объектов. `out` должен быть default-constructed; создание поверх живой
  session не поддерживается.
- `SimulationSession` создаётся один раз (member/static), а не в hot path.
- Внешний owner хранит session-объекты в стабильных storage locations и
  использует active pointer/handle; restore target — отдельный объект, а
  переключение — смена handle, не копирование/move/swap (см. §5.5).
- Desktop может держать два объекта при достаточной RAM; MCU не должен
  предполагать две полные session одновременно.

### 3.2.1 Factory compatibility and seed semantics

`Config.seed` и `NetworkFactory.seed` имеют независимые назначения:

- `Config.seed` управляет только созданием физического мира (World) и не
  используется для neural initialization;
- `NetworkFactory.seed` передаётся в `NetworkBuildContext` и управляет только
  инициализацией сети; в `SimulationSessionConfig` источником является
  `config.factory.seed`;
- v1 не выводит один seed из другого автоматически; `snapshot` сохраняет оба
  значения, а factory seed участвует в controller/combined hash;
- reset/session recreation сохраняют factory seed, если caller не изменил
  `SimulationSessionConfig` явно.

- `SimulationSession::create` принимает только default factory. Null
  `NetworkFactory::build` нормализуется в `build_default_network`; любой
  явный custom function pointer отклоняется с
  `ErrorCode::InvalidArgument` до создания session.
- `NeuralController` как отдельный класс может использовать custom factory
  вне `SimulationSession`; snapshot/session policy v1 на него не
  распространяется.
- Snapshot format v1 имеет `factory_kind = 0` (default) как единственное
  допустимое значение. `factory_seed` сохраняется и входит в controller и
  combined session hash, даже если default factory его пока игнорирует.
- Адрес function pointer не хэшируется и не сериализуется.
- `snapshot_measure`/`snapshot_write` не должны молча трактовать custom
  factory как default: при обнаружении non-default factory возвращается
  `UnsupportedFactory`.
- Текущая value-структура `NetworkFactory` позволяет определить default через
  нормализованный `build == &build_default_network`. Если в будущем появятся
  несколько встроенных factory, минимальным изменением будет добавить
  `NetworkFactoryKind`/descriptor в `NetworkFactory` и новый snapshot value;
  в v1 такого изменения не требуется.

### 3.2.2 Exception and allocation contract

Фактическая проверка проекта:

- в root CMake, пресетах, `cmake/`, Desktop/Core CMake нет
  `-fno-exceptions`/`-fno-rtti`; `CMAKE_CXX_FLAGS` в build-кэшах пусты по
  exception-флагам; compiler default — exceptions enabled;
- `Simulation::create()` не `noexcept` и не ловит исключения;
- `World::create()` использует `std::vector` и локальный `World`, поэтому
  `std::bad_alloc` может выйти из создания мира;
- `Status` содержит `std::string`; error path тоже теоретически может
  потребовать allocation.

Поэтому `SimulationSession::create/reset/tick/spawn_*/remove_organism` **не**
объявляются `noexcept`. Контракт:

- `Status` возвращается для проверяемых ошибок (invalid config/tuning,
  capacity/placement, invalid IDs, world API errors), но **не** является
  гарантией перехвата `std::bad_alloc`;
- при нехватке памяти `std::bad_alloc` может распространяться наружу; проект
  сейчас не предоставляет non-allocating Status для OOM;
- `SimulationSession::create` при исключении выполняет cleanup и оставляет
  `out` неинициализированным/непригодным; live session не существует.
  После cleanup исключение распространяется наружу; `std::bad_alloc` не
  превращается в `Status`;
- `SimulationSession::reset` обязан выполнить cleanup в catch/guard:
  `controller_.reset()`, `simulation_` invalid, `initialized_ = false`, затем
  либо вернуть Status для обычной ошибки, либо пробросить `std::bad_alloc`
  после cleanup. Смешанное состояние запрещено;
- `tick` не `noexcept`, потому что вызывает не-noexcept `Simulation::tick`;
  ошибки tick возвращаются `Status`, allocation exception не маскируется;
- accessors (`simulation`, `controller`) и `state_hash` могут быть
  `noexcept`, так как не аллоцируют;
- `NeuralController::decide` остаётся `noexcept`; `SimulationSession` не
  добавляет allocation в hot path;
- snapshot APIs остаются `noexcept` при выполнении контракта: target
  preallocated, callbacks `noexcept`, snapshot module не аллоцирует. Нарушение
  callback-контракта (исключение из callback) не поддерживается.

Если в будущем Core перейдёт на `-fno-exceptions`, это будет отдельное
архитектурное изменение: тогда OOM-политика и `noexcept` должны быть
пересмотрены; Stage 03.5 не меняет compile options.

### 3.2.3 In-place конфигурация NeuralController

`SimulationSession` содержит default-constructed `NeuralController`. Чтобы
передать factory/seed без временного NeuralController и без копирования
массива из 32 NetworkSlot, предлагается минимальный in-place метод:

```cpp
bool NeuralController::configure(NetworkFactory factory) noexcept;
```

Семантика:

- принимает `NetworkFactory` по значению; null `build` нормализуется в
  `build_default_network` так же, как в конструкторе;
- устанавливает только `factory`/`seed`; сети, слоты, generation history и
  recurrent state не трогаются;
- разрешён только когда все 32 `NetworkSlot` находятся в `Empty` (свежий
  controller или состояние сразу после `reset()`); иначе возвращает `false`
  и не меняет контроллер;
- повторная конфигурация при всех Empty разрешена и заменяет factory/seed;
  при Bound/Failed — запрещена;
- `reset()` очищает все сети, сохраняет factory/seed; после него configure
  снова разрешён;
- `SimulationSession::create` создаёт default `controller_`, сразу вызывает
  `configure(factory)`, и при `false` переводит session в invalid state;
- custom factory standalone `NeuralController` разрешён, но
  `SimulationSession` отклоняет его до configure/create;
- метод `noexcept`, не аллоцирует и не меняет сеть;
- snapshot restore target может использовать configure для default
  factory/seed до применения SnapshotAccess либо применять exact factory
  через internal access; никакого копирования/перемещения Controller не
  требуется.

Это минимальное изменение Stage 03.4 API: конструктор остаётся, configure
добавляется только для in-place инициализации. `SimulationSession` не
создаёт временный `NeuralController` и не выполняет `controller_ = ...`.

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
    std::uint16_t factory_kind = 0; // 0 = default factory
    std::uint16_t reserved = 0;
    std::uint32_t input_schema_version = 1;
    std::uint32_t output_schema_version = 1;
    std::uint32_t world_width = 0;
    std::uint32_t world_height = 0;
    std::uint64_t tick_count = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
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
- `snapshot_write` только читает session; custom factory отвергается
  `UnsupportedFactory`.
- `snapshot_validate` требует `rewind`, проверяет весь snapshot и
  восстанавливает source в начало на успехе.
- `snapshot_restore` требует уже созданный целевой `SimulationSession` с
  matching world dimensions; snapshot-модуль не выделяет память и не меняет
  живой session.
- `NetworkFactory` function pointer не сериализуется. Snapshot хранит
  `factory_kind` (v1: только 0 = default) и `factory_seed`; non-default
  factory в Stage 03.5 отвергается `UnsupportedFactory`.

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
header_crc32          u32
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
3. Footer: `footer_crc32` (`u32`).

`total_size` включает header, payload и footer. Секции имеют длины, чтобы
валидатор мог проверить отсутствие trailing bytes и не выходить за границы.
Format version и schema versions проверяются до мутаций.

### 5.3.1 Checksum algorithm

Для повреждения/ошибок передачи используется **CRC-32/ISO-HDLC**
(называемый также CRC-32; полином `0x04C11DB7`, reflected polynomial
`0xEDB88320`, `init = 0xFFFFFFFF`, refin/refout = true,
`xorout = 0xFFFFFFFF`). Проверочное значение для ASCII `"123456789"` —
`0xCBF43926`.

Правила v1:

- байты обрабатываются в порядке их появления в snapshot (serialized order),
  LSB-first внутри байта (reflected update);
- `header_crc32` — последние 4 байта header; вычисляется по всем байтам
  header `[0, header_size - 4)` и **не включает сами 4 байта checksum**;
- `footer_crc32` — последние 4 байта snapshot; вычисляется по всем байтам
  `[0, total_size - 4)`, то есть включает header (включая `header_crc32`) и
  оба payload section;
- оба CRC хранятся как little-endian `u32`; используются только явные
  serialized bytes, без raw struct/ABI padding/host-endian;
- CRC не является криптографической защитой. Его задача — обнаружение
  случайного повреждения и ошибок передачи. Для сравнения семантического
  состояния используется отдельный FNV-1a 64 state hash (см. §7), а не CRC.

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
   (и default factory) до restore. Целевой target fresh: без активных
   организмов и tick history.
2. Caller гарантирует, что содержимое `SnapshotSource` не изменяется на
   протяжении всей операции `snapshot_restore` (между validation и apply
   проходами). Storage-контракт — ответственность caller-а; Core не может
   обеспечить неизменность произвольного внешнего хранилища.
3. `snapshot_restore` **сам** выполняет полную validation pass и не полагается
   на предыдущий вызов `snapshot_validate`. До первой мутации target
   проверяются magic/version/header size/section sizes, header и footer CRC,
   schema versions, все структурные ограничения, World/body/organism
   invariants, networks, bindings и bounds.
4. Restore требует seekable source (`rewind`) и делает второй (apply) проход.
   Второй проход **повторно** проверяет header/footer CRC, section sizes,
   границы полей, структурные ограничения по мере загрузки и итоговые
   `simulation_hash`, `controller_hash`, `state_hash`.
5. Если второй проход обнаруживает отличие/повреждение данных, target
   помечается неинициализированным/непригодным для использования, возвращается
   `BadChecksum`, `Truncated`, `Invalid*` или `HashMismatch`. Частично
   заполненный target нельзя использовать и нельзя считать восстановленным.
6. Apply не вызывает factory и не делает `Network::clear()`: поля Network
   копируются точно, включая generations и persistent outputs. Factory target
   — default; `config_seed`/factory seed восстанавливаются через
   `SnapshotAccess`.
7. Живой/старый `SimulationSession` никогда не модифицируется. Внешний
   владелец хранит session-объекты в стабильных storage locations и
   переключает активный указатель/handle только после успешного restore.
   Объект **не** перемещается, не копируется и не swap-ается; old object
   остаётся как есть до переключения, failed restore оставляет активный
   handle неизменным. Это даёт атомарность на уровне session boundary для
   корректного неизменного источника; это **не** обещает атомарность
   произвольного внешнего хранилища, которое может измениться между проходами.

`snapshot_validate` — самостоятельная операция:

- требует `rewind`; при отсутствии — `SourceNotSeekable`;
- начинает с `rewind`, проверяет полный snapshot и возвращает `SnapshotInfo`;
- при успехе снова делает `rewind` и оставляет source в начале;
- при ошибке позиция source не определена; caller должен вызвать `rewind`
  перед повторным использованием.

Целевой `SimulationSession` должен быть создан с теми же world dimensions.
Snapshot-модуль не создаёт World vector и не выделяет память; `World` vector
выделяется обычным `Simulation::create` до restore. Если target dimensions не
совпадают — `TargetMismatch`.

Platform split:

- **Desktop:** внешний owner может держать два стабильных session-объекта,
  если RAM достаточно; active handle переключается указателем/индексом.
  Двойная буферизация не гарантируется.
- **MCU:** нельзя предполагать две полные `SimulationSession` в RAM.
  Startup restore разрешён в ещё не активную session; runtime restore, где
  старая сессия должна оставаться рабочей до полного успеха, требует
  отдельной стратегии (вторая session/внешний staging/явный stop) и **не**
  считается решённым Stage 03.5 v1.
- Core не владеет session manager-ом и не выделяет память под second session.

### 5.6 Валидация snapshot

До мутаций проверяется:

- magic, format version, header size, section sizes/trailing bytes;
- header/footer CRC-32/ISO-HDLC по §5.3.1;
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

Проверки выполняются в validation pass и повторно в apply pass; target не
считается валидным до успешного apply pass и совпадения итоговых hashes.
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

### 6.2 Внешние события run

Seed, config, factory и число ticks **недостаточны** для replay: caller обязан
воспроизвести все внешние события, изменяющие Simulation, в том же порядке и
на тех же tick boundaries:

- создание начальной группы организмов:
  `spawn_initial_group(initial, count, order)` с точной `Physiology`, count и
  порядком; либо эквивалентная последовательность `spawn_in_cave`;
- последующие `spawn_in_cave`/`spawn_initial_group` с точными аргументами;
- `remove_organism` с точным `OrganismId`;
- события применяются между ticks, не внутри tick; для каждого события
  фиксируется `tick_count`, перед которым оно произошло, и его ordinal среди
  событий этого boundary;
- события после snapshot restore воспроизводятся только для tick-ов после
  восстановленного `tick_count`;
- изменение порядка событий может изменить slot allocation/generation и
  дальнейший run даже при одинаковом seed.

Формат event log, его файловое представление и API записи остаются за
пределами Stage 03.5; документ фиксирует требование к replay caller-у.
Snapshot v1 сохраняет состояние после событий, но не сам event log.

### 6.3 Команды

Current `Simulation` не принимает внешние ActionCommand: команды приходят
только от injected `Controller`. Поэтому для neural run отдельный command
stream не нужен: действия являются детерминированной функцией Sensors +
NeuralController state.

Existing `Simulation::tick(Controller&)` остаётся пригодным для тестового
`ReplayController`/`ScriptedController`: если в будущем появятся внешние
команды, их можно записывать как `ActionCommand[32]` per tick и replay-ить
через этот интерфейс. В Stage 03.5 такие команды не входят в snapshot format;
это отдельное диагностическое расширение.

### 6.4 Обнаружение расхождения (historical design; superseded in part)

> Current implementation: `SimulationSession::state_hash()` после каждого tick
> достаточно для caller-owned диагностики. Production `RunCheckpoint`
> callback/fixed trace не добавлялся. First-divergence detection реализован
> test-only в Stage 03.5b.5.

Весь оставшийся текст этого раздела, включая `RunCheckpoint`, fixed-size
buffer и callback, описывает первоначальное проектное предложение. Эти
механизмы не реализованы и не являются требованиями актуальной архитектуры.
Актуальная диагностика описана в `STAGE_03_5B_DESIGN.md`, §6.6.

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

### 6.5 Порядок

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

Two full `SimulationSession` objects (Desktop double buffering) require roughly
2 × (~128 KB + World cells) and are optional; MCU v1 cannot rely on that and
must use startup restore into an inactive session or an explicit external
staging strategy.

## 9. Error handling

- `SimulationSession::create` returns `Status` for invalid config/tuning or
  checked world creation errors; output invalid. `std::bad_alloc` from World
  vector/local World is not converted to `Status` and may propagate (see
  §3.2.2).
- `NeuralController` factory/validation/evaluation failures remain safe
  `None` actions and `Failed`/`Bound` latching as in Stage 03.4; they do not
  fail Simulation tick.
- `snapshot_measure/write` return `SnapshotError`; write does not mutate
  session.
- `snapshot_validate` returns `SnapshotError`; source is left rewinded on
  success.
- `snapshot_restore` requires matching target; source must remain unchanged
  between passes. Failure (including changed source data, bad second-pass CRC,
  truncation or hash mismatch) leaves old session untouched and target
  uninitialized/unusable.
- `snapshot_validate` on success leaves source at start; on failure source
  position is unspecified and caller must `rewind` before reuse.
- `Simulation::tick` failure сохраняет существующую частичную/неатомарную
  семантику; `SimulationSession::tick` возвращает `Status`, а replay обязан
  остановиться на этом tick и сообщить ошибку. Rollback нет. `tick` не
  `noexcept`; allocation exception не маскируется.
- `SnapshotSource` without `rewind` → `SourceNotSeekable`.
- unknown format/schema → `UnsupportedVersion`/`SchemaMismatch`.
- structural corruption → `InvalidWorld`/`InvalidOrganism`/`InvalidNetwork`/
  `InvalidBinding`.
- checksum/hash mismatch → `BadChecksum`/`HashMismatch`.
- `snapshot_measure`, `snapshot_write`, `snapshot_validate` и
  `snapshot_restore` остаются `noexcept` при preallocated target,
  отсутствии internal allocations и non-throwing callbacks. Исключение из
  callback нарушает контракт и не поддерживается.
- `SimulationSession::create/reset/tick/spawn_*/remove_organism` не
  `noexcept`; их исключения не преобразуются автоматически в `Status`, если
  нет отдельной обработки. OOM не маскируется фиктивным `Status`.
- Если исключение распространяется из `SimulationSession::tick()`:
  - нельзя считать, что tick не изменил состояние;
  - нельзя считать, что Simulation и NeuralController остались на
    предыдущем tick;
  - caller обязан остановить run и не продолжать его как обычный
    детерминированный replay;
  - восстановление возможно только через ранее сохранённый snapshot или
    полную переинициализацию session;
  - автоматический rollback/poisoned-state в Stage 03.5 v1 не обещается.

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
7. `SimulationSession::create` rejects custom factory with a clear
   `InvalidArgument` before any session work; standalone `NeuralController`
   still accepts custom factory.
8. Non-copyable/non-movable `SimulationSession` compile-time checks; reset
   success resets both Simulation and Controller; reset failure leaves no
   mixed old-Simulation/new-controller state.
9. `NeuralController::configure` in-place replaces factory/seed only while all
   slots Empty; returns false unchanged when Bound/Failed; allowed again after
   `reset()`; no temporary controller/copy.
10. Desktop runner integration test (implementation stage): runner uses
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
11. CRC-32/ISO-HDLC known check value for `"123456789"`; header CRC excludes
    its own last 4 bytes; footer CRC covers header and both payload sections.
12. Corrupt only header / only footer / one payload byte → `BadChecksum`;
    corrupt structural data with valid CRC → corresponding `Invalid*`/hash
    error.
13. A test `SnapshotSource` returns different bytes on the second pass →
    target invalid, old live session unchanged; no partial recovery accepted.

### 10.3 Replay and hash

1. Two sessions with same config/factory/seed/spawn order produce identical
   per-tick hashes and actions.
2. Hash differs when a weight, bias, persistent output, binding state,
   inactive generation, or organism physiology changes.
3. Restore hash before/after: snapshot hash equals recomputed hash.
4. Replay from snapshot at tick N matches reference tick N+1...; first
   mismatch reports exact tick.
5. Replay after session reset from initial config matches reference. Historical
   clarification: `reset()` preserves controller generation history via
   `Network::clear()`, so full `state_hash()` need not match a fresh session;
   a reset replay reference must have identical prior generation history.
   Comparing reset to fresh is not an acceptance requirement.
6. Replay with exact external events (initial group, later spawn, remove,
   exact order/tick boundaries) matches; same seed/ticks with different spawn
   or removal order diverges and is reported at first divergent tick.
7. ScriptedController command replay remains a separate diagnostic path; no
   external ActionCommand stream is needed for NeuralController replay.
8. Fixed timestep: Desktop speed/wall time does not affect tick sequence.
9. No heap/FP/RNG symbols in new Core snapshot/session hot paths; snapshot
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
   - in-place `NeuralController::configure` API;
   - Desktop `SimulationRunner` uses session;
   - reset coordination, exception contract and basic neural integration
     tests;
   - no snapshot yet.

2. **03.5b — Hash and snapshot**
   - `NeuralController::state_hash`;
   - combined session hash;
   - internal `SnapshotAccess` for World/Simulation/Network/Controller;
   - portable v1 writer/validator/restore;
   - roundtrip/invalid/atomicity tests.

3. **03.5c — Replay/diagnostics (superseded/closed by Stage 03.5b.5)**
   - per-tick hash via caller-owned `SimulationSession::state_hash()`;
   - first-divergence detection and snapshot resume tests already implemented;
   - production checkpoint callbacks/fixed trace, event log and replay API are
     not required;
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
- Snapshot v1 uses CRC-32/ISO-HDLC with the exact byte coverage in §5.3.1;
  CRC is damage detection, not cryptographic protection.
- `SimulationSession` v1 accepts only default factory; custom factory is
  rejected before session creation.
- `SimulationSession` is non-copyable/non-movable; reset either fully succeeds
  or leaves a safe uninitialized session, never a mixed old/new state.
- Snapshot never serializes raw structs/padding/pointers.
- Restore validates before applying, requires immutable source between passes,
  rechecks CRC/sizes/invariants/hashes on the second pass, and never mutates a
  live session on failure.
- Restore target is a separate stable session object; switching active session
  is a handle/pointer change, never copy/move/swap of `SimulationSession`.
- Desktop may use two sessions if RAM permits; MCU runtime restore while
  keeping the old session live is explicitly not promised by v1.
- `Simulation::state_hash` remains compatible; controller/session hashes are
  explicit and include inactive generation history.
- `Config.seed` and `NetworkFactory.seed` have independent documented roles;
  factory seed participates in controller/session hash, function pointer does
  not.
- `NeuralController::configure` is in-place, allowed only with all slots
  Empty, does not allocate/copy Networks, and is used by session create before
  first use.
- Non-noexcept `SimulationSession` methods document that `std::bad_alloc` may
  propagate; OOM is not masked by a fake `Status`.
- An exception escaping `SimulationSession::tick()` is not an atomic
  success/failure tick; caller must stop the run and not continue it as normal
  replay. Recovery requires an earlier snapshot or full session
  reinitialization.
- Snapshot APIs retain their separate `noexcept` contract under preallocated
  target and non-throwing callbacks.
- Replay from config/seed and from snapshot is deterministic and detects the
  first divergent tick.
- Core builds without SDL/ImGui/OS; snapshot code is callback-based and not
  dependent on dynamic containers.
- Host sizes documented; MCU numbers measured later.

## 13. Открытые вопросы и отложенные решения

Stage 03.5 v1 decisions are closed for:

- Core `SimulationSession` ownership;
- default-only factory policy for session/snapshot v1;
- seekable `SnapshotSource` and two-pass restore semantics;
- `Simulation::state_hash` compatibility plus combined session hash;
- atomic restore contract and invalid-target behavior;
- factory seed/kind representation without storing function pointers;
- non-copyable/non-movable session, external handle switch, and safe reset
  state;
- in-place `NeuralController::configure` for factory/seed.

Real remaining questions are deferred beyond Stage 03.5 v1:

1. **Runtime restore on MCU with limited RAM.** Startup restore into a fresh
   inactive session is defined. Restoring while an old active session must
   remain usable until success requires a second full session or an explicit
   stop/rollback strategy; Stage 03.5 v1 does not claim this is solved.
2. **External event log format/storage.** Replay caller requirements are
   defined, but event-log encoding, persistence and Desktop hooks are outside
   Stage 03.5 v1.
3. **Future factory/genome descriptor and snapshot v2.** v1 supports only the
   default factory. Genetics will require a stable multi-factory descriptor
   and a new snapshot version.
4. **Desktop save/load UI and storage policy.** Snapshot format is Core-only;
   file location, UI and long-term storage policy remain Stage 10 work.
5. **MCU snapshot/profile measurement.** Actual RAM, flash and stack numbers
   for the full session/snapshot path, and possible capacity reduction, remain
   Stage 11 measurements.
