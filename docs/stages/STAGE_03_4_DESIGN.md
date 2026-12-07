# NeuralWorld — Stage 03.4: NetworkFactory and NeuralController Design

Версия: 1.2 (design + Stage 03.4 implementation).
Базовая контрольная точка: `312b1054c3ca4d0745c207e00f3012b569aadd15`.
Ветка: `main`.

Статус: design принят; `NetworkFactory`, `NeuralController` и Core-only
тесты реализованы. Реализация ожидает review. Simulation/Desktop integration,
snapshot/replay, genetics/learning в этот этап не входят.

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
- `Simulation::OrganismSlot.generation` начинается с 0 только как неактивное
  начальное значение слота. Первый успешный `allocate_slot` увеличивает
  generation до 1 и создаёт `OrganismId{slot,1}`; generation 0 никогда не
  публикуется как активный `OrganismId`.
- `find_slot` принимает только `state == Active` и точное совпадение
  `slot.generation == id.generation`. Поэтому generation 0 не является
  валидным идентификатором живого организма.
- Test-only `SimulationTestAccess::install_organism` также отвергает
  `generation == 0`, подтверждая это как тестовый инвариант.
- Отдельные Core-тесты могут передавать `OrganismId{}` как dummy-value в
  `initialize_organism`, не регистрируя его в Simulation. Это не делает
  generation 0 валидным активным ID; `NeuralController` его отвергает.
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
- Baseline перед Stage 03.4: 290 Core tests. После реализации Stage 03.4:
  312 tests (290 prior + 22 new).
- В проекте уже используется test-only access seam
  (`NetworkTestAccess`, `SimulationTestAccess`, `WorldTestAccess`); это
  допустимый способ проверять приватное состояние в тестах, не расширяя
  production API.
- `STAGE_03_3_DESIGN.md` уже определил границу: 03.4 — factory/controller,
  03.5 — Simulation integration и snapshot policy.
- `STAGE_03_DESIGN.md` является историческим architecture baseline. В нём
  были устаревшие threshold/tie-break, `Input < 32` и раннее разделение
  03.4/03.5; в рамках этой задачи они минимально исправлены, а документ
  явно помечен как historical. Приоритет имеют фактические API и
  Stage 03.2–03.4 документы.

### 2.7 Выявленные расхождения

Найдены только документальные расхождения, не требующие изменения кода
предыдущих этапов:

1. `STAGE_03_DESIGN.md` описывал `kActionThresholdQ8_8 = 64` и tie-break по
   меньшему channel index; фактический Stage 03.3 использует no-threshold и
   ties → `None`. Формулировка исправлена, legacy constant помечена как
   неиспользуемая.
2. В одном фрагменте `STAGE_03_DESIGN.md` было указано `Input < 32`;
   фактическая константа и validator используют `kNeuralInputChannels = 40`.
   Формулировка исправлена.
3. В `STAGE_03_DESIGN.md` roadmap Stage 03.4 был назван только factory, а
   controller integration отнесена к 03.5. Текущее задание и
   `STAGE_03_3_DESIGN.md` определяют 03.4 как factory + controller, а 03.5
   как интеграцию в Simulation. Roadmap уточнён.

Эти расхождения фиксируются здесь и минимально исправлены в
`STAGE_03_DESIGN.md` без изменения исходного кода, тестов или CMake.

### 2.8 Network ID ownership и замена объекта

Проверка публичного API:

- `Network::add_neuron`/`add_synapse` возвращают `NeuronId`/`SynapseId`
  вызывающему; `neuron`, `synapse`, `remove_neuron`, `remove_synapse`,
  `set_synapse_enabled` принимают эти ID.
- ID имеют смысл только для конкретного экземпляра `Network`; глобального
  ID или реестра Network нет.
- `NeuralController` не публикует `Network` слотов и не возвращает
  `NeuronId`/`SynapseId`. Factory получает `Network&`, но не должна
  сохранять ID после возврата.
- В текущем коде нет сценария, где старый ID покидает Controller и затем
  используется после смены `OrganismId`. Однако будущие diagnostics,
  genome/learning, test access или внутренний кэш фабрики могут хранить ID.
- `Network::clear()` сохраняет generation history, поэтому старые ID
  остаются недействительными внутри того же объекта.
- Присваивание `network = Network{}` создаёт новый объект с generation 0;
  при повторном добавлении те же ID (`slot, generation 1`) могут снова
  стать валидными. Если внешний потребитель сохранил старый ID, возникнет
  alias. Controller сегодня таких ссылок не выдаёт, но вариант B требует
  дополнительного формального ограничения на всё будущее API.
- Поэтому выбран **Вариант A**: тот же объект `Network`, `clear()` и
  сохранение generation history. Это не даёт выигрыша по памяти или
  скорости, но сохраняет инвариант Stage 03.1 и безопасен для будущих
  internal consumers.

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

1. Factory не заменяет объект `Network` целиком и не выполняет
   `out = Network{}`: это сбросило бы generation history, которую Stage 03.1
   сохраняет намеренно. Factory строит topology в уже очищенном `out`.
2. Controller перед вызовом factory выполняет `out.clear()`. Default factory
   также вызывает `out.clear()` в начале, поэтому одинаково безопасна при
   прямом вызове. `clear()` удаляет topology/state, но сохраняет generation
   history.
3. При успехе `out` — валидная сеть (`Network::validate() == ok`).
4. При ошибке factory возвращает non-ok `NetworkResult`; Controller
   игнорирует содержимое `out`, очищает его через `clear()` и помечает
   binding как `Failed`.
5. Одинаковые `NetworkFactory` (включая seed), `context` и одинаковая
   generation history должны давать одинаковую логическую топологию и
   одинаковое поведение. Численные `NeuronId`/`SynapseId` после повторного
   использования slot могут иметь большие generation; они не являются
   внешним стабильным API.
6. Factory не знает о Simulation, World, Sensors, Desktop или ОС.
   Controller вызывает её только для валидного `OrganismId`:
   `slot < kMaxOrganisms` и `generation != 0`.
7. Factory не должна сохранять или публиковать `NeuronId`/`SynapseId` за
   пределами переданного `Network`; Controller не экспортирует эти ID.
8. Default factory сохраняет generation history, а не начинает её заново.
   На свежем Controller первый binding всё равно даёт generation 1 для всех
   49 neurons, потому что слоты созданы значением по умолчанию.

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

При повторном bind после смены `OrganismId` или `NeuralController::reset()`
`Network::clear()` сохраняет generation history, поэтому численные ID будут
иметь большие generation. Логическая топология, weights и поведение
детерминированы; ID являются локальными для экземпляра `Network` и не
попадают во внешний API Controller.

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
    out.clear();

    for (std::uint8_t channel = 0; channel < kNeuralInputChannels;
         ++channel) {
        NeuronId id{};
        const NetworkResult result = out.add_neuron(
            NeuronKind::Input, Activation::Identity, channel, 0, id);
        if (!result.ok()) {
            out.clear();
            return result;
        }
    }

    for (std::uint8_t channel = 0; channel < kNeuralOutputChannels;
         ++channel) {
        NeuronId id{};
        const NetworkResult result = out.add_neuron(
            NeuronKind::Output, Activation::Identity, channel, 0, id);
        if (!result.ok()) {
            out.clear();
            return result;
        }
    }

    const NetworkResult validation = out.validate();
    if (!validation.ok()) {
        out.clear();
    }
    return validation;
}
```

Factory не бросает исключений и не выделяет память. `Network::clear()`
удаляет topology и state, но сохраняет generation history; поэтому factory
не должна выполнять присваивание `out = Network{}`.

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
- При смене generation topology, state, weights и recurrent outputs старого
  организма сбрасываются; generation history внутри `Network` сохраняется и
  продолжает защищать от повторного использования старых ID.
- `Network` остаётся внутри Controller и не попадает в `Organism` или
  `Simulation`.

### 4.3 Алгоритм `decide`

Псевдокод:

```cpp
ActionCommand decide(const Sensors& sensors, const Organism& self) const noexcept {
    if (self.id.slot >= kMaxOrganisms) {
        return ActionCommand{};
    }
    if (self.id.generation == 0) {
        return ActionCommand{};
    }
    if (!self.phys.alive) {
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

    slot.network.clear();
    slot.organism = self.id;
    slot.state = SlotState::Failed;

    NetworkBuildContext context{factory_.seed, self.id};
    const NetworkResult build_result = factory_.build(slot.network, context);
    if (!build_result.ok()) {
        slot.network.clear();
        return ActionCommand{};
    }

    const NetworkResult validation = slot.network.validate();
    if (!validation.ok()) {
        slot.network.clear();
        return ActionCommand{};
    }

    slot.state = SlotState::Bound;
    return evaluate(slot.network, sensors);
}
```

Проверки `slot`, `generation == 0` и `self.phys.alive` выполняются до
получения `NetworkSlot&` и до любых операций с binding; они не меняют
состояние Controller.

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

Валидный живой `OrganismId` означает: `slot` в диапазоне `[0,31]`,
`generation != 0`, `self.phys.alive == true`.

1. `self.id.slot` в диапазоне `[0,31]`.
2. `self.id.generation != 0` и `self.phys.alive == true`.
3. Слот `Empty` или относится к другому `OrganismId`.
4. Сеть очищается через `Network::clear()`; generation history
   сохраняется.
5. Создаётся новый binding на `self.id`.
6. Вызывается factory с `context = {factory_.seed, self.id}`.
7. При успехе и успешной validation state становится `Bound`.
8. Сразу выполняется `encode_sensors` → `evaluate` → `decode_action`.
9. При default factory Outputs равны 0, поэтому первый результат — `None`.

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
- `self.id.generation == 0` → `None`; это недействительный `OrganismId`.
  Проверка выполняется до любых операций со слотом/binding: сеть не
  создаётся, не очищается и не вызывает factory;
- `!self.phys.alive` → `None` без создания/обновления сети;
- после этих проверок любой `slot < 32` с `generation != 0` является
  допустимым ключом binding. Controller не имеет доступа к registry
  Simulation и не проверяет, что организм реально существует; generation
  сравнивается точно и не изобретается Controller-ом.

### 5.2 Конструкция Controller

- Все слоты `Empty`; ни одна сеть не создана.
- `factory_` сохраняется по значению; seed сохраняется внутри factory.
- Если `factory_.build == nullptr`, конструктор подставляет
  `build_default_network`. Это выбранное поведение: null pointer не
  приводит к разыменованию и не создаёт неявный Failed; явная ошибка
  factory моделируется через non-ok `NetworkResult`.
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
  сброс topology/state через `Network::clear()`; generation history при этом
  сохраняется.

### 5.5 Повторное использование slot

- Новый организм получает `OrganismId{slot, generation+1}`.
- `Bound`/`Failed` binding относится к старому generation; при несовпадении
  Controller выполняет `slot.network.clear()`, создаёт новый binding и
  вызывает factory.
- `clear()` сохраняет generation history сети. Старые weights, topology,
  recurrent outputs и failed status не переносятся; старые `NeuronId`/
  `SynapseId` остаются недействительными.
- Если factory снова терпит ошибку, новый binding получает `Failed` для
  нового generation; следующий `decide` с тем же id вернёт `None` без
  повторных попыток.
- Generation wrap и `Retired` обрабатываются Simulation; Controller не
  получает такой id в штатном tick. Если такой id передан напрямую, он
  трактуется как обычный `uint32_t` binding; это не нарушает память, но не
  является поддерживаемым Simulation lifecycle.
- Внутри одного слота `Network::clear()` сохраняет generation history.
  После `kMaxGeneration` (0xFFFF) neuron/synapse slots становятся retired и
  больше не переиспользуются; default factory вернёт `CapacityExhausted`,
  binding станет `Failed`. `reset()` не восстанавливает generation history.
  Это сознательная цена варианта A; на практике требуется более 65 тысяч
  rebind одного и того же Network, но поведение должно быть явно
  детерминированным.

### 5.6 `reset()` и пересоздание Simulation

`NeuralController::reset()`:

- переводит все слоты в `Empty`;
- очищает `Network` каждого слота через `Network::clear()`; удаляются
  topology/weights/recurrent outputs, но generation history сохраняется;
- очищает `organism`;
- не меняет `factory_`/seed;
- не трогает Simulation, World и Organism.

Выбран **Вариант A**: `clear()` сохраняет generation history. Все
`NeuronId`/`SynapseId` локальны для конкретного экземпляра `Network`;
публичный API Controller не возвращает их и не позволяет получить доступ к
сетям слотов. Поэтому сброс generation history не дал бы видимой выгоды, но
ослабил бы защиту на случай будущих internal consumers, диагностики,
genome/learning или test access. Цена — generation numbers растут при
rebind/reset; это допустимо, пока не появится доказанная потребность в
точном восстановлении ID.

После `reset()` первый `decide` снова создаёт сети лениво. Логическая
топология и действия детерминированы, но numeric ID/generation могут быть
больше, чем у нового Controller: generation history намеренно не
сбрасывается. Если в будущем понадобится побитовая идентичность свежему
Controller, это потребует отдельного lifecycle-решения.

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

### 6.2 Factory/network failure и cleanup

Точная последовательность создания/пересоздания binding:

1. Controller выполняет `slot.network.clear()`; topology/state удаляются,
   generation history сохраняется.
2. Controller записывает новый `OrganismId` в slot и временно устанавливает
   `slot.state = Failed`.
3. Controller вызывает factory.
4. Если factory возвращает ошибку: Controller повторно выполняет
   `slot.network.clear()`; binding остаётся `Failed`; `decide()` возвращает
   `None`.
5. Если factory вернула успех: Controller вызывает
   `Network::validate()`.
6. Если validation возвращает ошибку: Controller выполняет
   `slot.network.clear()`; binding остаётся `Failed`; `decide()` возвращает
   `None`.
7. Только после успешной validation state становится `Bound`, после чего
   выполняется evaluation.
8. При `Failed` для точного `OrganismId` повторные `decide` не вызывают
   factory; это защищает hot path от повторных детерминированных ошибок.
9. Новый generation в том же slot или `reset()` сбрасывает `Failed` и даёт
   новую попытку.
10. `Network::evaluate` unexpected error → `None`; binding не сбрасывается,
    persistent state не меняется (atomic evaluate).
11. Ошибки не логируются в hot path и не превращаются в исключения.

`Network::clear()` в шагах 1, 4 и 6 совместим с actual Network API: он
удаляет topology/state, сохраняет generation history и не выделяет память.
Factory не должна заменять объект через `Network{}`.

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
- После `reset()` используется `Network::clear()`, поэтому логическая
  топология и поведение детерминированы, а generation history сохраняется;
  numeric ID могут отличаться от нового Controller.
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
  стеке не требуется. При `reset()`/rebind используется `Network::clear()`
  для уже находящейся в слоте сети.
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
4. `out` с предварительно заполненной сетью очищается: старые
   neurons/synapses не остаются, counts соответствуют 49/0.
5. `Network::clear()` сохраняет generation history: после предварительного
   использования ID новых neurons имеют увеличенную generation; старые ID
   остаются недействительными.
6. Повторный вызов на свежей сети с тем же контекстом даёт одинаковые
   counts/channels/IDs; логическая топология детерминирована.
7. Default factory игнорирует seed/`OrganismId`; topology остаётся
   одинаковой.
8. Default network с произвольными валидными Sensors даёт все Output 0 и
   `decode_action` → `None`.
9. Factory error propagation: custom factory с non-ok result/повреждённой
   сетью → Controller не публикует binding и возвращает `None`.
10. Error path очищает `out`; после ошибки `active_neuron_count`/
    `active_synapse_count` не оставляют частичную топологию, generation
    history сохраняется.

### 9.2 NeuralController lifecycle

1. Invalid slot `>= kMaxOrganisms` → `None`; слоты не меняются.
2. Generation zero → `None`; factory не вызывается, существующий слот,
   Network и state не изменяются, новая сеть не создаётся.
3. Dead organism → `None`; сеть не создаётся.
4. First decide создаёт binding и возвращает `None` на default network.
5. Повторный decide того же OrganismId использует ту же сеть.
6. Два разных slot имеют независимые сети и recurrent state.
7. Slot reuse с новым generation сбрасывает topology/outputs; generation
   history Network сохраняется, а старые `NeuronId`/`SynapseId` остаются
   недействительными.
8. `Failed` binding не повторяет factory для того же id; новый generation
   или `reset()` повторяет попытку.
9. `reset()` очищает все bindings и recurrent state; после него тот же id
   снова создаёт сеть с сохранённой generation history.
10. Все 32 валидных slot доступны; slot 31 работает, slot 32 → `None`.
11. Controller можно вызвать через `Controller&`; сигнатура и
    `noexcept` не изменились.
12. Controller не меняет Sensors/Organism; Simulation/World hashes не
    затрагиваются.
13. Детерминизм: два одинаковых Controller с одинаковой
    factory/seed/input sequence дают одинаковые действия.
14. Recurrent test с custom factory: self-loop/Input→Output сохраняет
    состояние между decide и сбрасывается при новом generation/reset.
15. No heap/FP/RNG/OS symbols в новых object files; cross-build.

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

## 11. Файлы реализации

- `core/include/neuralworld/neural_factory.h` (new)
- `core/src/neural_factory.cpp` (new)
- `core/include/neuralworld/neural_controller.h` (new)
- `core/src/neural_controller.cpp` (new)
- `tests/test_neural_factory.cpp` (new)
- `tests/test_neural_controller.cpp` (new)
- `tests/neural_network_test_access.h` (new shared test access)
- `tests/neural_controller_test_access.h` (new shared test access)
- `tests/test_neural_network.cpp` (uses shared NetworkTestAccess)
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
6. Generation zero отвергается до любых операций со слотом/binding:
   factory не вызывается, Network не создаётся и не очищается.
7. Capacity и `Failed` behavior покрыты тестами.
8. Native Core и Desktop-enabled builds/tests проходят; Windows x64
   MinGW cross-build проходит.
9. `git diff --check` проходит.
10. Simulation integration, snapshot/replay, genetics/learning и Desktop
    изменения отсутствуют и явно отложены.

## 13. Закрытые вопросы и отложенные решения

Решения Stage 03.4 зафиксированы:

1. **Начальная топология:** 40 Input + 9 Output, 0 Hidden, 0 synapses,
   все bias 0, Identity. Это neutral baseline.
2. **Reserved channels 36–39:** Input neurons создаются для всех 40
   каналов schema v1.
3. **Failed latching:** ошибка не повторяется для того же полного
   `OrganismId`; повторная попытка — только при новом generation или
   `reset()`.
4. **Alive check:** `decide` проверяет `self.phys.alive`; мёртвый организм
   получает `None` без изменения слота.
5. **Generation zero:** `OrganismId.generation == 0` недействителен;
   `decide` возвращает `None` до любых операций с binding и не вызывает
   factory.
6. **Network lifecycle:** выбран Вариант A — `Network::clear()` с
   сохранением generation history.
7. **State hash, snapshot и replay:** в Stage 03.4 не реализуются. Они
   переносятся в проектирование Stage 03.5 вместе с интеграцией
   `NeuralController` в Simulation. Stage 03.4 сохраняет фиксированные
   slots, полный `OrganismId` binding и доступ к сетям внутри Controller,
   чтобы такая интеграция оставалась возможной.

Открытых вопросов, блокирующих Stage 03.4, не осталось.

## 14. Stage 03.4 implementation status

Реализация выполнена в Core без интеграции в Simulation и Desktop.

### 14.1 Files

- `core/include/neuralworld/neural_factory.h`
- `core/src/neural_factory.cpp`
- `core/include/neuralworld/neural_controller.h`
- `core/src/neural_controller.cpp`
- `tests/test_neural_factory.cpp`
- `tests/test_neural_controller.cpp`
- `tests/neural_network_test_access.h` — shared test-only access seam.
- `tests/neural_controller_test_access.h` — shared test-only slot access seam.
- `tests/test_neural_network.cpp` — использует shared `NetworkTestAccess`.
- `core/CMakeLists.txt`, `tests/CMakeLists.txt` — регистрация sources/tests.

### 14.2 Implemented API and behavior

- `NetworkBuildContext { seed, organism }`.
- `NetworkFactoryFn` — function pointer с `noexcept`.
- `NetworkFactory { build, seed }`; null `build` нормализуется в
  `build_default_network` конструктором `NeuralController`.
- `build_default_network`:
  - вызывает `Network::clear()`;
  - создаёт 40 Input neurons channels 0–39;
  - создаёт 9 Output neurons channels 0–8;
  - не создаёт Hidden/synapses;
  - использует Identity и bias 0;
  - проверяет `Network::validate()` и очищает сеть при ошибке.
- `NeuralController final : public Controller`:
  - 32 fixed slots, indexed by `OrganismId.slot`;
  - states `Empty`, `Bound`, `Failed`;
  - exact `slot + generation` binding;
  - generation zero, invalid slot и dead organism проверяются до доступа к
    binding;
  - lazy factory invocation;
  - `Network::clear()` перед bind и после factory/validation errors;
  - `Failed` latching для точного `OrganismId`;
  - `reset()` очищает все сети через `clear()`, сохраняя generation history;
  - `decide` остаётся `const noexcept`, `slots_` — `mutable`;
  - `encode_sensors` → `Network::evaluate` → `decode_action`;
  - evaluation error возвращает `None`, binding остаётся `Bound`.

### 14.3 Verification

- Native Core build: successful.
- Native Core CTest: **2/2 passed**.
- Full unit suite: **312 tests passed** (290 baseline + 22 new).
- New tests: 5 factory + 17 controller.
- Desktop-enabled build: successful.
- Desktop CTest: **3/3 passed**.
- Windows x64 MinGW cross-build: successful.
- `git diff --check`: successful.
- Simulation/Desktop source files unchanged.
- No `operator new`, `malloc`, FP or RNG symbols in the new Core object
  files. The virtual deleting destructor emits an undefined
  `operator delete(void*, unsigned long)` reference; it is part of the
  existing `Controller` polymorphic destruction and is not called by
  `decide`, `reset` or factory paths.

### 14.4 Memory measurements

Host x86_64 measurements match the design:

- `sizeof(Network) = 3,864 B`;
- `sizeof(OrganismId) = 8 B`;
- `sizeof(NetworkSlot) = 3,880 B`;
- `sizeof(std::array<NetworkSlot, 32>) = 124,160 B`;
- `sizeof(NetworkFactory) = 16 B`;
- `sizeof(NeuralController) = 124,184 B`.

These remain host ABI measurements, not ARM/MCU guarantees.

### 14.5 Limitations

- `NeuralController` is not called from `Simulation` or Desktop.
- No controller state hash/snapshot/replay.
- No genetics, mutation, learning or memory.
- `Network::clear()` preserves generation history; numeric IDs can advance
  across reset/rebind. Behavioral determinism is covered by tests.
- Invalid sensor values are not reachable through `NeuralController` because
  `encode_sensors` always produces valid Q8.8 inputs; evaluation-error behavior
  is tested by a test-only corrupted network after binding.
