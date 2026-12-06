# NeuralWorld — Stage 03.4: NetworkFactory and NeuralController Design

Версия: 1.0 (design proposal).
Базовая контрольная точка: `312b1054c3ca4d0745c207e00f3012b569aadd15`.
Ветка: `main`.

Статус: **design proposal на ревью**. Реализация Stage 03.4 не начата.
`NetworkFactory`, `NeuralController`, CMake, исходный код и тесты в рамках
этой задачи не изменялись.

## 1. Цель и границы этапа

Stage 03.4 должен добавить два независимых от Simulation компонента Core:

1. `NetworkFactory` — детерминированное создание начальной сети без heap,
   FP, RNG, OS и Desktop зависимостей.
2. `NeuralController` — реализация существующего `Controller`, которая
   лениво создаёт независимую сеть для каждого организма, кодирует `Sensors`
   через `encode_sensors`, выполняет `Network::evaluate` и декодирует
   результат через `decode_action`.

Stage 03.4 **не интегрирует** `NeuralController` в `Simulation`. Это задача
Stage 03.5. В этом этапе Controller тестируется напрямую как Core-объект и
подключается только к CMake/тестам, но не к `Simulation::tick`.

В Stage 03.4 не входят:

- изменения `Simulation`, `Organism`, `Sensors`, `Controller`,
  `ActionCommand`, `NeuralInputs`/`NeuralOutputs` или `Network::evaluate`;
- вызов `NeuralController` из `Simulation::tick` или Desktop;
- мутации, crossover, генетика, обучение, память;
- snapshot/replay и controller state hash;
- изменения Desktop/SDL3/ImGui;
- динамическое выделение памяти.

## 2. Аудит фактического состояния

### 2.1 Network

- `Network` хранит фиксированные `Neuron[64]` и `Synapse[192]`.
- `Network::add_neuron` проверяет kind, activation, channel, bias и
  дублирование Input/Output channel. Свободный слот выбирается первым
  подходящим по возрастанию slot.
- `Network::add_synapse` проверяет endpoints, запрещает входящие связи в
  Input, дубликаты `(from,to)` и bounds веса.
- `Network::validate` проверяет активные slots, IDs/generations, channels,
  Input incoming, duplicate edges, flags, weight/bias bounds и schema
  versions.
- `Network::clear` удаляет topology и обнуляет counters/revision, но
  сохраняет generation history слотов.
- `Network::reset_state` обнуляет persistent outputs Hidden/Output, не меняя
  topology/weights/IDs/generations.
- `Network::evaluate` принимает 40 Q8.8 входов, проверяет диапазон
  `[-256,256]`, выполняет synchronous step и атомарно обновляет состояние.
  Отсутствующий Output channel даёт 0.
- Публичные `NeuralInputs` и `NeuralOutputs` не требуют изменений.

Валидная сеть capacity 64/192 может содержать 40 Input, 9 Output и до 15
Hidden. Начальная сеть Stage 03.4 должна укладываться в эту ёмкость.

### 2.2 Sensor и action interface

- `encode_sensors` заполняет все 40 каналов schema v1 и не возвращает
  ошибку; `NeuralInputs` всегда находится в допустимом диапазоне.
- `decode_action` в фактически реализованном Stage 03.3 **не использует
  threshold**. Он выбирает единственный строгий положительный максимум;
  all-zero, all-negative, любые ties и уникальный максимум на канале 8
  дают `MoveDir::None`.
- `kActionThresholdQ8_8 = 64` и описание threshold/lower-index tie-break в
  `STAGE_03_DESIGN.md` являются более ранним, устаревшим проектным
  решением. Stage 03.4 обязан следовать фактической семантике Stage 03.3:
  threshold отсутствует, ties дают `None`.
- `NeuralController` должен использовать ровно `encode_sensors` и
  `decode_action`, не дублируя их логику.

### 2.3 Controller

- `Controller::decide(const Sensors&, const Organism&) const noexcept` —
  существующий неизменяемый публичный интерфейс.
- `ActionCommand` содержит только `MoveDir move`; по умолчанию `None`.
- `Simulation` не хранит Controller, а принимает его по ссылке в
  `tick(Controller&)`.
- `decide` не должен менять `Sensors`, `Organism`, World или Simulation.
- Рекуррентное состояние `Network` требует изменения внутреннего состояния
  Controller во время `decide`. Поэтому `NeuralController` использует
  `mutable` слоты, не меняя сигнатуру `Controller`. Это уже было принято в
  Stage 03.0 и остаётся решением Stage 03.4.

### 2.4 Sensors и Organism

- `Sensors` содержит все данные, необходимые encoder-у; `alive` в Sensors
  равен 0/1, но `decide` в штатном tick вызывается только для живых.
- `Organism` — plain data: `id`, `body`, `phys`, `intent`.
- `OrganismId` — `uint32_t slot` + `uint32_t generation` (8 B). Это не
  `NeuronId` и не `NetworkSlot`; типы не смешиваются.

### 2.5 Simulation lifecycle и OrganismId

- `kMaxOrganisms = 32`.
- `Simulation::OrganismSlot.generation` начинается с 0; первый успешный
  `allocate_slot` увеличивает generation до 1 и создаёт `OrganismId{slot,1}`.
- `find_slot` принимает только `state == Active` и точное совпадение
  `slot.generation == id.generation`.
- При освобождении slot generation не сбрасывается. Повторное использование
  выдаёт generation + 1; при `UINT32_MAX` slot переводится в `Retired` и
  больше не выдаётся.
- В `Simulation::tick` сначала выполняется Sense для всех живых, затем
  Decide для всех живых в возрастающем slot order, затем Move/Physiology/
  Death/Removal. Controller не получает отдельных spawn/death callbacks.
- Удаление организма и повторное использование slot не уведомляют
  Controller; обнаружить смену организма можно только по точному
  `OrganismId` при следующем `decide`.
- `Simulation::state_hash` не включает Controller state. В Stage 03.4 это
  не меняется; snapshot/replay остаются будущей задачей.

### 2.6 Существующие тесты и документация

- Core-тесты используют собственный `TEST`/`CHECK` framework и
  регистрируются через `tests/CMakeLists.txt`.
- Текущий полный набор: 290 Core tests.
- В проекте уже используется test-only access seam
  (`NetworkTestAccess`, `SimulationTestAccess`, `WorldTestAccess`); это
  допустимый способ проверять приватное состояние в тестах, не расширяя
  production API.
- `STAGE_03_3_DESIGN.md` уже определил границу: 03.4 — factory/controller,
  03.5 — Simulation integration и snapshot policy.
- `STAGE_03_DESIGN.md` в одном месте всё ещё описывает threshold и более
  раннее разделение 03.4/03.5; для Stage 03.4 приоритет имеет фактический
  API и задание текущего этапа.

### 2.7 Выявленные расхождения

Найдены только документальные расхождения, не требующие изменения
предыдущих этапов:

1. `STAGE_03_DESIGN.md` описывает `kActionThresholdQ8_8 = 64` и tie-break по
   меньшему channel index; фактический Stage 03.3 использует no-threshold и
   ties → `None`. Stage 03.4 следует фактическому коду.
2. В одном фрагменте `STAGE_03_DESIGN.md` указано `Input < 32`; фактическая
   константа и validator используют `kNeuralInputChannels = 40`.
3. В `STAGE_03_DESIGN.md` roadmap Stage 03.4 назван только factory, а
   controller integration отнесена к 03.5. Текущее задание и
   `STAGE_03_3_DESIGN.md` определяют 03.4 как factory + controller, а 03.5
   как интеграцию в Simulation.

Эти расхождения фиксируются здесь; ранее принятые документы не
переписываются без отдельного согласования.

## 3. NetworkFactory

### 3.1 Публичный API

Предлагается отдельный заголовок
`core/include/neuralworld/neural_factory.h`:

```cpp
struct NetworkBuildContext {
    std::uint64_t seed = 0;
    OrganismId organism{};
};

using NetworkFactoryFn =
    NetworkResult (*)(Network& out,
                      const NetworkBuildContext& context) noexcept;

NetworkResult build_default_network(
    Network& out, const NetworkBuildContext& context) noexcept;

struct NetworkFactory {
    NetworkFactoryFn build = &build_default_network;
    std::uint64_t seed = 0;
};
```

- `NetworkResult` используется вместо `Status`, чтобы не создавать
  `std::string` и не зависеть от heap на error path.
- `NetworkFactory` — маленькая value-структура без виртуальных функций и
  без владения памятью: function pointer + seed. Это уточняет эскиз
  Stage 03.3: seed хранится внутри factory, поэтому Controller принимает
  один value-параметр `NetworkFactory`.
- `NetworkResult` выбран вместо `Status`/bool из раннего эскиза, чтобы
  сохранить структурированную ошибку и не использовать `std::string`.
- `context.organism` позволяет будущему genome/factory учитывать
  `OrganismId`, не меняя `NeuralController`.
- `seed` сейчас не влияет на default factory; он является явной точкой
  расширения для будущей детерминированной seed/PRNG инициализации. RNG в
  Stage 03.4 не реализуется.
- Factory обязана быть `noexcept`, не использовать heap, FP, глобальный RNG,
  время, указатели/адреса или порядок unordered-контейнеров.

### 3.2 Контракт factory

1. `out` полностью заменяется результатом; частичная старая сеть не
   сохраняется.
2. При успехе `out` — валидная сеть (`Network::validate() == ok`).
3. При ошибке factory возвращает non-ok `NetworkResult`; Controller
   игнорирует содержимое `out`, очищает его и помечает binding как failed.
4. Одинаковые `NetworkFactory` (включая seed), `context` и одинаковое
   начальное состояние должны давать одинаковую сеть.
5. Factory не знает о Simulation, World, Sensors, Desktop или ОС.
6. Factory не должна оставлять внешних ссылок на `NeuronId`/`SynapseId`.
7. Default factory детерминированно обнуляет `out` присваиванием
   `out = Network{}`. Это важно, чтобы IDs начинались с generation 1, а не
   зависели от generation history прежней сети. Controller также передаёт
   factory свежий `Network`, поэтому контракт одинаков для default и
   custom factory.

### 3.3 Предлагаемая начальная топология

Default factory создаёт **нейтральную сеть без начального поведения**:

| Параметр | Значение |
|---|---|
| Input neurons | 40, channels 0–39, `Activation::Identity`, bias 0 |
| Output neurons | 9, channels 0–8, `Activation::Identity`, bias 0 |
| Hidden neurons | 0 |
| Synapses | 0 |
| Active neurons | 49 из 64 |
| Active synapses | 0 из 192 |
| Свободно | 15 neurons, 192 synapses |

Порядок создания фиксирован:

1. `Input` channel 0, 1, ..., 39;
2. `Output` channel 0, 1, ..., 8.

На свежей сети это даёт детерминированные ID:

- Input channel `c`: slot `c`, generation 1;
- Output channel `c`: slot `40 + c`, generation 1.

`Network` с 49 neurons и 0 synapses валиден. При любых валидных `Sensors`
все Output остаются 0, поэтому `decode_action` возвращает
`MoveDir::None`. Это осознанный neutral baseline:

- нет скрытой скриптовой реакции на сенсоры;
- все 9 выходных действий присутствуют как каналы, но ни одно не
  активировано;
- все входные каналы schema v1 (включая reserved 36–39) имеют
  соответствующего Input neuron; reserved-каналы всегда получают 0 от
  encoder-а;
- будущая эволюция может добавлять Hidden/synapses/weights в свободные
  ёмкости без изменения формата evaluation;
- отсутствие начальных весов не является скриптовым контроллером и не
  создаёт искусственного поведения.

Альтернатива — создавать Hidden или начальные связи — в Stage 03.4 не
выбирается: для неё нет утверждённой биологической модели или genome seed.
Такая сложность была бы произвольной.

### 3.4 Пример реализации default factory

```cpp
NetworkResult build_default_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    (void)context;
    out = Network{};

    for (std::uint8_t channel = 0; channel < kNeuralInputChannels;
         ++channel) {
        NeuronId id{};
        const NetworkResult result = out.add_neuron(
            NeuronKind::Input, Activation::Identity, channel, 0, id);
        if (!result.ok()) {
            out = Network{};
            return result;
        }
    }

    for (std::uint8_t channel = 0; channel < kNeuralOutputChannels;
         ++channel) {
        NeuronId id{};
        const NetworkResult result = out.add_neuron(
            NeuronKind::Output, Activation::Identity, channel, 0, id);
        if (!result.ok()) {
            out = Network{};
            return result;
        }
    }

    const NetworkResult validation = out.validate();
    if (!validation.ok()) {
        out = Network{};
    }
    return validation;
}
```

Factory не бросает исключений и не выделяет память. `out = Network{}` и
`Network` assignment используют только fixed arrays.

### 3.5 Ошибки factory

- `add_neuron` может вернуть `CapacityExhausted`, `InvalidChannel`,
  `DuplicateInputChannel` или `DuplicateOutputChannel`; default factory
  возвращает первую ошибку и очищает `out`.
- `Network::validate()` может вернуть структурную ошибку; factory очищает
  `out` и возвращает её.
- Controller не пытается «починить» сеть. Non-ok result или invalid network
  означает failed binding и `ActionCommand{MoveDir::None}`.
- Default factory при корректной capacity не должен падать; error path
  существует для будущих custom factory и для защиты от ошибок реализации.

## 4. NeuralController

### 4.1 Публичный API

Предлагается отдельный заголовок
`core/include/neuralworld/neural_controller.h`:

```cpp
class NeuralController final : public Controller {
public:
    explicit NeuralController(
        NetworkFactory factory = NetworkFactory{}) noexcept;

    void reset() noexcept;

    ActionCommand decide(const Sensors& sensors,
                         const Organism& self) const noexcept override;

private:
    enum class SlotState : std::uint8_t {
        Empty = 0,
        Bound = 1,
        Failed = 2,
    };

    struct NetworkSlot {
        Network network{};
        OrganismId organism{};
        SlotState state = SlotState::Empty;
    };

    NetworkFactory factory_{};
    mutable std::array<NetworkSlot, kMaxOrganisms> slots_{};
};
```

- `NeuralController` наследует существующий `Controller`, не меняя его.
- `decide` остаётся `const noexcept`, состояние слотов обновляется через
  `mutable`.
- `reset()` не является частью интерфейса `Controller`; это публичный
  lifecycle-метод конкретного контроллера.
- `state_hash()`/snapshot в Stage 03.4 не добавляются. Это отдельное
  решение Stage 03.5/03.6.
- `Sensors` в заголовке достаточно forward-declare через `controller.h`;
  `neural_controller.cpp` включает `neural_io.h`.
- Заголовок не включает `simulation.h`, `world.h`, SDL/ImGui/OS.

### 4.2 NetworkSlot

Каждый `OrganismId.slot` от 0 до `kMaxOrganisms - 1` имеет ровно один
`NetworkSlot`. Controller не содержит отдельного free-list: `slot` — это
индекс, а не выделяемый ресурс.

- `bound` заменён на явный `SlotState`:
  - `Empty` — сеть ещё не создавалась;
  - `Bound` — сеть создана и соответствует `organism`;
  - `Failed` — factory/validation завершились ошибкой для этого `organism`.
- `organism` хранит полный `OrganismId`, включая generation.
- Валидность binding определяется точным совпадением и `slot`, и
  `generation`; одного generation недостаточно.
- При смене generation слот полностью сбрасывается; state, weights и
  recurrent outputs старого организма не переносятся.
- `Network` остаётся внутри Controller и не попадает в `Organism` или
  `Simulation`.

### 4.3 Алгоритм `decide`

Псевдокод:

```cpp
ActionCommand decide(const Sensors& sensors, const Organism& self) const noexcept {
    if (!self.phys.alive || self.id.slot >= kMaxOrganisms) {
        return ActionCommand{};
    }

    NetworkSlot& slot = slots_[self.id.slot];

    if (slot.state == SlotState::Bound &&
        slot.organism.slot == self.id.slot &&
        slot.organism.generation == self.id.generation) {
        return evaluate(slot.network, sensors);
    }

    if (slot.state == SlotState::Failed &&
        slot.organism.slot == self.id.slot &&
        slot.organism.generation == self.id.generation) {
        return ActionCommand{};
    }

    slot.network = Network{};
    slot.organism = self.id;
    slot.state = SlotState::Failed;

    NetworkBuildContext context{factory_.seed, self.id};
    const NetworkResult build_result = factory_.build(slot.network, context);
    if (!build_result.ok()) {
        slot.network = Network{};
        return ActionCommand{};
    }

    const NetworkResult validation = slot.network.validate();
    if (!validation.ok()) {
        slot.network = Network{};
        return ActionCommand{};
    }

    slot.state = SlotState::Bound;
    return evaluate(slot.network, sensors);
}
```

`evaluate` — приватный helper:

```cpp
ActionCommand evaluate(Network& network, const Sensors& sensors) const noexcept {
    NeuralInputs inputs{};
    NeuralOutputs outputs{};
    encode_sensors(sensors, inputs);
    if (!network.evaluate(inputs, outputs).ok()) {
        return ActionCommand{};
    }
    return decode_action(outputs);
}
```

`evaluate` не меняет `Sensors` и `self`. `Network::evaluate` атомарен при
input error; при неожиданной error возвращается `None`, а binding остаётся
`Bound` без «ремонта». Штатно encoder всегда даёт валидные входы.

Default factory уже выполняет `validate()` как часть своего контракта;
Controller повторно вызывает `validate()` после любой factory, чтобы не
доверять custom factory. Двойная validation происходит только при создании
binding, не в hot path каждого tick.

### 4.4 `const`-семантика

- `decide` логически обновляет recurrent state и выполняется в одном
  биологическом tick.
- `slots_` объявлен `mutable`; это единственное mutable-состояние
  Controller.
- `Sensors` и `Organism` не мутируются.
- Controller не является потокобезопасным; Simulation однопоточный.
- `mutable` state не входит в `Simulation::state_hash`; это известный
  риск и часть будущего snapshot/replay решения.

### 4.5 Поведение при первом `decide`

Для валидного живого `OrganismId`:

1. `self.id.slot` в диапазоне `[0,31]`.
2. Слот `Empty` или относится к другому `OrganismId`.
3. Сеть полностью заменяется на `Network{}`.
4. Создаётся новый binding на `self.id`.
5. Вызывается factory с `context = {factory_.seed, self.id}`.
6. При успехе и успешной validation state становится `Bound`.
7. Сразу выполняется `encode_sensors` → `evaluate` → `decode_action`.
8. При default factory Outputs равны 0, поэтому первый результат — `None`.

Первый `decide` создаёт topology лениво; никаких сетей при конструкции
Controller не создаётся.

## 5. Жизненный цикл и generation

### 5.1 Таблица состояний

| Состояние слота | `OrganismId` совпадает | Действие |
|---|---|---|
| `Empty` | — | создать сеть и binding |
| `Bound` | да | использовать существующую сеть |
| `Bound` | нет | сбросить сеть, создать новую, новый binding |
| `Failed` | да | вернуть `None`, не повторять factory |
| `Failed` | нет | сбросить ошибку, попробовать новый binding |

Дополнительно:

- `self.id.slot >= kMaxOrganisms` → `None` без изменения слотов;
- `!self.phys.alive` → `None` без создания/обновления сети;
- invalid/unknown generation трактуется как обычное значение `uint32_t` и
  сравнивается точно; Controller не изобретает generation и не проверяет
  registry.

### 5.2 Конструкция Controller

- Все слоты `Empty`; ни одна сеть не создана.
- `factory_` сохраняется по значению; seed сохраняется внутри factory.
- Если `factory_.build == nullptr`, конструктор подставляет
  `build_default_network` (safe default), либо design review может выбрать
  failed state; рекомендуется safe default.
- Никаких вызовов Simulation, World, Sensors при конструкции нет.

### 5.3 Повторный `decide` того же организма

- Binding совпадает — сеть не пересоздаётся.
- Recurrent `Neuron::output_q8_8` сохраняется между вызовами.
- Sensors кодируются заново; evaluation выполняется один раз.
- Одинаковый id и одинаковая последовательность Sensors дают одинаковую
  последовательность действий.

### 5.4 Смерть и удаление организма

- Simulation не уведомляет Controller о смерти/removal.
- Для мёртвого организма Simulation не вызывает `decide`; если `decide`
  вызван напрямую с `!self.phys.alive`, Controller возвращает `None` и не
  трогает сеть.
- Сеть остаётся в слоте до повторного использования slot или `reset()`.
  Память фиксирована и не освобождается.
- Состояние мёртвого организма не должно переходить новому организму:
  новый organism в том же slot получает другой generation, что вызывает
  полный сброс.

### 5.5 Повторное использование slot

- Новый организм получает `OrganismId{slot, generation+1}`.
- `Bound`/`Failed` binding относится к старому generation; при несовпадении
  Controller делает `slot.network = Network{}`, создаёт новый binding и
  вызывает factory.
- Старые weights, topology, recurrent outputs и failed status не
  переносятся.
- Если factory снова терпит ошибку, новый binding получает `Failed` для
  нового generation; следующий `decide` с тем же id вернёт `None` без
  повторных попыток.
- Generation wrap и `Retired` обрабатываются Simulation; Controller не
  получает такой id в штатном tick. Если такой id передан напрямую, он
  трактуется как обычный `uint32_t` binding; это не нарушает память, но не
  является поддерживаемым Simulation lifecycle.

### 5.6 `reset()` и пересоздание Simulation

`NeuralController::reset()`:

- переводит все слоты в `Empty`;
- очищает `Network` каждого слота через `Network{}` (полный сброс
  generations/topology/state, а не только recurrent outputs);
- очищает `organism`;
- не меняет `factory_`/seed;
- не трогает Simulation, World и Organism.

Используется assignment `Network{}`, а не `Network::clear()`: `clear`
сохраняет generation history, что полезно при внешних `NeuronId`, но эти ID
не покидают Controller. Свежие generation делают результат `reset()` и
rebind эквивалентным новому Controller с тем же factory/seed.

После `reset()` первый `decide` снова создаёт сети лениво и детерминированно.

При пересоздании `Simulation` вызывающий обязан вызвать
`NeuralController::reset()` до первого tick, если `OrganismId` могут
повториться. Simulation не имеет epoch token, поэтому Controller не может
надёжно обнаружить коллизию. Это ответственность caller-а, уже
зафиксированная в Stage 03.0. Stage 03.4 не добавляет автоматический reset
и не меняет Simulation.

## 6. Ошибки и capacity

### 6.1 Controller capacity

- Ёмкость Controller равна `kMaxOrganisms = 32`; отдельного controller
  free-list нет.
- Валидный `id.slot` всегда имеет слот; `id.slot >= 32` → `None`.
- Нет динамического выделения, поэтому нет ошибки allocation.
- Если все 32 слота заняты, новые организмы с валидным slot не появятся:
  Simulation не выдаёт slot вне диапазона.
- Все 32 `Network` выделены статически в объекте Controller независимо от
  числа живых организмов.

### 6.2 Factory/network failure

- Factory возвращает `NetworkResult`; non-ok → binding `Failed`, `None`.
- Factory вернула ok, но `Network::validate()` не ok → binding `Failed`,
  `None`.
- При `Failed` для точного `OrganismId` повторные `decide` не вызывают
  factory; это защищает hot path от повторных детерминированных ошибок.
- Новый generation в том же slot или `reset()` сбрасывает `Failed` и даёт
  новую попытку.
- `Network::evaluate` unexpected error → `None`; binding не сбрасывается,
  persistent state не меняется (atomic evaluate).
- Ошибки не логируются в hot path и не превращаются в исключения.

### 6.3 Ошибки входа/декодера

- `encode_sensors` не имеет error return; все 40 значений валидны.
- `decode_action` не имеет error return; отсутствующий/нулевой Output даёт
  `None`.
- Контроллер не использует threshold и не меняет tie semantics Stage 03.3.

## 7. Детерминизм

- Default factory создаёт сеть в фиксированном порядке каналов.
- Нет RNG, времени, FP, unordered-контейнеров, адресной зависимости или
  глобального mutable состояния.
- Factory получает seed и `OrganismId` по значению; default factory их
  игнорирует, custom factory обязан быть детерминированной функцией этих
  параметров.
- Controller ищет слот по `id.slot` (O(1)), не обходит контейнеры с
  неопределённым порядком.
- Одинаковые factory+seed+`OrganismId` на свежем Controller дают одинаковую
  топологию и IDs.
- После `reset()` используется `Network{}`, поэтому generation history
  сетей не сохраняется и результат совпадает с новым Controller.
- Одинаковый `OrganismId` и одинаковая последовательность `Sensors` дают
  одинаковую последовательность действий при одинаковом factory/seed и
  отсутствии ошибок.
- Будущая seed/PRNG инициализация должна быть локальной и
  детерминированной; точка расширения — `NetworkFactoryFn` +
  `NetworkBuildContext.seed`. RNG в Stage 03.4 не реализуется.
- Thread-safety не гарантируется: Simulation однопоточный; `mutable` слоты
  не защищены мьютексом.

## 8. Память и переносимость

Измерения host x86_64, C++17, текущие структуры (не гарантия ARM/MCU):

| Тип | `sizeof` | `alignof` |
|---|---:|---:|
| `Network` | 3,864 B | 8 |
| `OrganismId` | 8 B | 4 |
| `NetworkSlot` | 3,880 B | 8 |
| `std::array<NetworkSlot, 32>` | 124,160 B | 8 |
| `NetworkFactory` | 16 B | 8 |
| `NeuralController` | 124,184 B | 8 |

Host layout `NeuralController`:

`8 B vptr + 16 B factory + 124,160 B slots = 124,184 B`.

Portable field sums без ABI padding:

- `Network`: 3,860 B (из Stage 03.0/03.2);
- `NetworkSlot`: `3,860 + 8 (OrganismId) + 1 (SlotState) = 3,869 B`;
- 32 slots: `32 × 3,869 = 123,808 B`;
- factory: 8 B seed + function pointer (размер зависит от ABI; host 8 B);
- base `Controller` vptr — ABI-specific.

Host `NeuralController` добавляет 352 B ABI padding поверх `32 × 3,869 +
16 + 8`; это не portable field sum и не используется как MCU-гарантия.

Stack per `decide` (ориентировочно, без call frame и локальных выравниваний):

| Временный объект | Размер |
|---|---:|
| `NetworkBuildContext` | 16 B |
| `NeuralInputs` | 80 B |
| `NeuralOutputs` | 18 B |
| `Network::evaluate` temp | 384 B |
| Итого данных | ~498 B |

- `Network` строится непосредственно в слоте; отдельная копия 3,864 B на
  стеке не требуется. При `reset()`/rebind используется assignment
  `Network{}` в слот.
- Нет heap, динамических контейнеров, FP, OS, SDL/ImGui.
- `NeuralController` большой (≈124 KB host); его следует создавать один раз
  (member/static), а не на маленьком стеке MCU.
- Host `sizeof` не является гарантией для ARM/MCU: vptr, function pointer,
  alignment и padding отличаются. Реальные измерения — Stage 11.
- Возможное превышение MCU-бюджета — известный риск; capacity/профили
  можно уменьшать на compile-time без изменения evaluation, но не в этом
  этапе.

## 9. План unit tests (Core-only)

### 9.1 NetworkFactory

1. Default factory создаёт 49 neurons, 0 synapses, `validate().ok()`.
2. Input channels 0–39 и Output channels 0–8 присутствуют ровно по одному;
   все `Activation::Identity`, bias 0; Hidden отсутствуют.
3. Детерминированные ID на свежей сети: Input slot 0–39/generation 1,
   Output slot 40–48/generation 1.
4. `out` с предварительно заполненной сетью полностью заменяется; старые
   neurons/synapses не остаются.
5. Повторный вызов с тем же контекстом даёт одинаковые counts/channels/IDs.
6. Default factory игнорирует seed/`OrganismId`; topology остаётся
   одинаковой.
7. Default network с произвольными валидными Sensors даёт все Output 0 и
   `decode_action` → `None`.
8. Factory error propagation: custom factory с non-ok result/повреждённой
   сетью → Controller не публикует binding и возвращает `None`.
9. Error path очищает `out`; после ошибки `active_neuron_count`/
   `active_synapse_count` не оставляют частичную топологию.

### 9.2 NeuralController lifecycle

1. Invalid slot `>= kMaxOrganisms` → `None`; слоты не меняются.
2. Dead organism → `None`; сеть не создаётся.
3. First decide создаёт binding и возвращает `None` на default network.
4. Повторный decide того же OrganismId использует ту же сеть.
5. Два разных slot имеют независимые сети и recurrent state.
6. Slot reuse с новым generation сбрасывает сеть; старые outputs не
   переносятся.
7. `Failed` binding не повторяет factory для того же id; новый generation
   или `reset()` повторяет попытку.
8. `reset()` очищает все bindings; после него тот же id снова создаёт
   свежую сеть.
9. Все 32 валидных slot доступны; slot 31 работает, slot 32 → `None`.
10. Controller можно вызвать через `Controller&`; сигнатура и
    `noexcept` не изменились.
11. Controller не меняет Sensors/Organism; Simulation/World hashes не
    затрагиваются.
12. Детерминизм: два одинаковых Controller с одинаковой
    factory/seed/input sequence дают одинаковые действия.
13. Recurrent test с custom factory: self-loop/Input→Output сохраняет
    состояние между decide и сбрасывается при новом generation/reset.
14. No heap/FP/RNG/OS symbols в новых object files; cross-build.

### 9.3 Тестовые factory

Для тестов используются дополнительные function-pointer factory, не
входящие в production default behavior:

- `build_echo_network`: Input channel 0 → Output channel 0, weight 256;
- `build_recurrent_network`: предыдущая связь + Output self-loop weight 128;
- `build_failing_network`: возвращает non-ok `NetworkResult`;
- при необходимости test-only access seam для проверки `SlotState`/Network.
  Это не production API; он следует существующей практике
  `NetworkTestAccess`/`SimulationTestAccess`.

Тесты не зависят от Desktop/SDL/ImGui, не используют heap в hot path и
проверяют, что Controller не вызывает `Simulation`.

## 10. Границы Stage 03.4 и Stage 03.5

### Stage 03.4 (этот этап)

- `NetworkFactory` + default neutral topology.
- `NeuralController` + fixed slots/generation/reset/error policy.
- Core-only tests и CMake registration.
- Документация и README link.
- Никакой Simulation/Desktop integration.

### Stage 03.5 (следующий этап)

- явное подключение `NeuralController` к Simulation/Desktop runner;
- проверка поведения организмов под нейронным управлением;
- координация reset при пересоздании Simulation;
- решение о snapshot/replay и controller state hash;
- при необходимости — уточнение policy для смерти/удаления.

До Stage 03.5 `Simulation` продолжает работать с `ScriptedController`/
`FixedController` в тестах; production tick не меняется.

## 11. Планируемые файлы реализации

Только после согласования дизайна:

- `core/include/neuralworld/neural_factory.h` (new)
- `core/src/neural_factory.cpp` (new)
- `core/include/neuralworld/neural_controller.h` (new)
- `core/src/neural_controller.cpp` (new)
- `tests/test_neural_factory.cpp` (new)
- `tests/test_neural_controller.cpp` (new)
- `core/CMakeLists.txt` (register sources)
- `tests/CMakeLists.txt` (register tests)
- `docs/stages/STAGE_03_4_DESIGN.md` (this document)
- `docs/stages/README.md` (link)

Не изменяются: `Simulation`, `Organism`, `Sensors`, `Controller`,
`ActionCommand`, `NeuralInputs`/`NeuralOutputs`, `Network::evaluate`,
Desktop, зависимости и формат сохранений.

## 12. Критерии приёмки

Stage 03.4 может быть принят, если:

1. Factory создаёт только валидную сеть в рамках 64/192 и не использует
   heap/FP/RNG/OS/Desktop.
2. Default topology детерминирована, нейтральна и полностью описана.
3. Controller лениво создаёт независимые сети по `OrganismId.slot` и
   сбрасывает их при смене generation.
4. `decide` использует существующие `encode_sensors`, `evaluate` и
   `decode_action` без threshold и без изменения их semantics.
5. Ошибки factory/validation/evaluation дают безопасный `None`, не
   повреждая Simulation/World/Sensors/Organism.
6. Capacity и `Failed` behavior покрыты тестами.
7. Native Core и Desktop-enabled builds/tests проходят; Windows x64
   MinGW cross-build проходит.
8. `git diff --check` проходит.
9. Simulation integration, snapshot/replay, genetics/learning и Desktop
   изменения отсутствуют и явно отложены.

## 13. Открытые вопросы

1. **Начальная топология.** Предлагается 40 Input + 9 Output, 0 Hidden,
   0 synapses, все веса/bias 0. Нужно подтвердить, что этот neutral
   baseline предпочтительнее минимальной seeded/sparse сети с ненулевыми
   весами.
2. **Reserved channels 36–39.** Предлагается создавать для них Input
   neurons, чтобы все 40 каналов были представлены единообразно. Нужно
   подтвердить, что это предпочтительнее создавать только обязательные
   0–35.
3. **Failed latching.** Предлагается не повторять factory для того же
   `OrganismId` после ошибки; повторная попытка — только при смене
   generation или `reset()`. Нужно подтвердить.
4. **Alive check.** Предлагается возвращать `None` при
   `!self.phys.alive` без изменения слота, даже если Controller вызван
   напрямую вне Simulation. Нужно подтвердить.
5. **Snapshot/hash.** Controller state hash и snapshot/replay в Stage 03.4
   не реализуются; остаётся ли это в Stage 03.5/03.6?
