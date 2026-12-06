# NeuralWorld — Stage 03.0: Neural Network Architecture and Design

Версия: 1.0 (design-only, без реализации).
Базовая контрольная точка: `259ca047502cf2261fdb1db401a9fda02e6417f3`.
Ветка: `stage/01-world-physics`.

Статус: **design proposal на ревью**. Neural network code, Core API, CMake,
Desktop и тесты в рамках Stage 03.0 не изменялись.

## 1. Repository audit

### 1.1 Проверенное состояние

- Core собирается как `nw_core` без SDL3/ImGui/Desktop/OS зависимостей.
- `Simulation` владеет `World`, fixed-capacity реестром `kMaxOrganisms=32` и
  выполняет полный `tick(Controller&)`.
- `kMaxBodies=64`, `kMaxWorldCells=1<<20`.
- `Organism` — plain data: `OrganismId`, `BodyId`, `Physiology`,
  `MoveDir intent`; сети, памяти и генома в нём нет.
- `Sensors` содержит 8 terrain-проб, 8 neighbour_body-проб, `supported`,
  `last_intent`, energy/max, health/max, age, alive и body_x/y.
- `ActionCommand` сейчас содержит только `MoveDir move`.
- `Controller::decide(const Sensors&, const Organism&) const noexcept` —
  единственный интерфейс принятия решения. Controller не хранится в
  Simulation и не входит в `Simulation::state_hash()`.
- Tick-порядок: Preflight → Sense → Decide → Move → Physiology →
  Death marking → Removal → `tick_count`.
- `World`/`Simulation` детерминированы, без FP в физиологии, без RNG в tick,
  без динамических контейнеров в hot path. Ошибки на exceptional path могут
  использовать `std::string`.
- `Rng` — xoshiro256**, с явным saveable state; сейчас используется для
  генерации мира, не для решений организмов.
- Сериализации/снимков мира нет. Есть только диагностические `state_hash()`
  (World/Simulation). Controller state не хэшируется.
- 227 Core-тестов; Desktop и Core тесты отделены. Нейросети, обучение,
  генетика и среда отсутствуют.

### 1.2 Что именно должен заменить neural network

Нейросеть должна стать реализацией `Controller`, которая:

1. получает `Sensors`;
2. кодирует их в ограниченный входной вектор;
3. вычисляет состояние сети;
4. декодирует выход в `ActionCommand`;
5. возвращает только намерение; Move/Physiology/World остаются за Core.

Текущий `Controller` позволяет сделать это без изменения Core API, если
состояние сети хранится вне `Organism` (например, в specialized controller).
Однако `decide` объявлен `const`, а рекуррентная сеть обязана обновлять
состояние. Это осознанное ограничение/открытое решение (§10).

### 1.3 Ограничения, которые нельзя обходить

- Network evaluation не может напрямую менять World, Body, Physiology или
  `intent`.
- Один биологический tick — одно фиксированное вычисление сети; FPS/Desktop
  speed не влияют на число нейронных шагов.
- Core не получает SDL3/ImGui/Desktop/OS API.
- В hot path нет динамической памяти, исключений, RTTI и недетерминированных
  источников.
- Одинаковые seed/config/timestep/command order и одинаковое состояние сети
  должны давать одинаковый результат.

## 2. Scope

### 2.1 Входит в Stage 03

- Data model нейронов/связей/сети.
- Произвольная направленная топология без жёстко зашитых слоёв.
- Fixed-point propagation и активации.
- Входное/выходное кодирование для текущих Sensors/MoveDir.
- Рекуррентное состояние между ticks.
- Ограничения ёмкости и валидация структур.
- Интеграция через Controller и план тестов.
- Extension points для генетики, мутаций, обучения, snapshot и Desktop
  inspection.

### 2.2 Не входит

- Реализация кода.
- Изменение `Organism`, `Simulation`, `Controller`, `ActionCommand` или
  других публичных API.
- Генетика, crossover, мутации, обучение, память, среда, питание.
- GUI-инспектор сети.
- Финальные биологические константы.
- Production распределение/новые зависимости.

## 3. Выбранная архитектура

### 3.1 Общая модель

Предлагается **rate-coded directed graph network**:

- нейроны — узлы произвольного ориентированного графа;
- связи — взвешенные направленные рёбра;
- допустимы циклы и self-connections;
- нет обязательных слоёв и нет жёстко заданного числа hidden-слоёв;
- входы и выходы — специальные типы узлов;
- вычисление синхронное: все новые выходы считаются из предыдущего снимка
  выходов и текущих сенсорных входов, затем коммитятся атомарно.

Такая модель допускает будущие structural mutations: добавить/удалить узел,
добавить/удалить/отключить связь, изменить вес, не меняя формат вычисления.

### 3.2 Neuron

Design-модель (имена и точные размеры подлежат утверждению при реализации):

```cpp
using NeuralWeight = std::int16_t; // Q8.8, ограниченный диапазон
using NeuralValue  = std::int16_t; // Q8.8 activation

struct NeuronId {
    std::uint16_t slot = 0xFFFFu;
    std::uint16_t generation = 0;
};

enum class NeuronKind : std::uint8_t {
    Input = 0,
    Hidden = 1,
    Output = 2,
};

enum class Activation : std::uint8_t {
    Identity = 0,
    Relu = 1,
    TanhApprox = 2,
    SigmoidApprox = 3,
};

struct Neuron {
    NeuronId id{};                 // stable handle
    NeuralWeight bias_q8_8 = 0;
    NeuralValue output_q8_8 = 0;   // state from previous evaluation
    NeuronKind kind = NeuronKind::Hidden;
    Activation activation = Activation::Identity;
    std::uint8_t channel = 0;      // input/output channel; 0 for hidden
    std::uint8_t flags = 0;        // enabled/reserved
};
```

`output_q8_8` — единственное persistent-состояние нейрона между ticks.
Рекуррентность возникает из связей, использующих предыдущий output. Отдельная
membrane/leaky-переменная не вводится в первой версии; это extension point, а
не скрытая семантика.

`NeuronId` с generation нужен для стабильных ссылок при удалении/повторном
использовании слота и для будущего crossover. Точный размер ID — открытый
вопрос; допустим компактный slot+generation.

### 3.3 Synapse

```cpp
struct SynapseId {
    std::uint16_t slot = 0xFFFFu;
    std::uint16_t generation = 0;
};

struct Synapse {
    SynapseId id{};
    NeuronId from{};
    NeuronId to{};
    NeuralWeight weight_q8_8 = 0;
    std::uint8_t flags = 0;        // enabled, future plastic marker
    std::uint8_t reserved = 0;
};
```

Один synapse — одно направленное ребро `from -> to`. Дубликаты пары
`(from, to)` в валидной сети запрещены. `flags` позволяет disable без удаления
(полезно для мутаций и crossover); disabled edges не участвуют в propagation.

### 3.4 Network

```cpp
struct Network {
    std::array<Neuron, kMaxNeuronsPerNetwork> neurons{};
    std::array<Synapse, kMaxSynapsesPerNetwork> synapses{};
    std::uint16_t active_neurons = 0;
    std::uint16_t active_synapses = 0;
    std::uint64_t topology_revision = 0; // mutation/version marker
};
```

- Слоты нейронов/связей выдаются через fixed-capacity free-list/retirement
  аналогично существующим реестрам.
- `topology_revision` не влияет на вычисление; это extension point для
  snapshot/telemetry/инспектора.
- Input/output nodes имеют фиксированные каналы; hidden-узлы могут быть
  добавлены/удалены.
- Сеть без hidden-узлов, без связей или с disconnected components валидна;
  отсутствие сигнала не является runtime-ошибкой.

### 3.5 Input channels

Предлагается фиксированный входной протокол Stage 03:

| Индексы | Сигнал | Кодирование Q8.8 |
|---|---|---|
| 0–7 | terrain N..NW | OOB = -256, Empty = 0, Soil = +256 |
| 8–15 | neighbour_body N..NW | 0 / +256 |
| 16 | supported | 0 / +256 |
| 17–25 | last_intent one-hot | None + 8 направлений |
| 26 | energy / max_energy | 0..+256 |
| 27 | health / max_health | 0..+256 |
| 28–31 | reserved | 0 |

Это 32 канала. Точный набор может быть изменён до реализации; особенно
открыты position/proprioception и age (см. §10). Входные значения обязаны быть
ограничены диапазоном, чтобы не переполнять propagation.

### 3.6 Output channels

Для Stage 03 достаточно 9 каналов `MoveDir`:

| Индекс | Выход |
|---|---|
| 0–7 | N, NE, E, SE, S, SW, W, NW |
| 8 | None/rest |

Decoder:

1. Выбрать максимальный `output_q8_8` среди активных output-нейронов.
2. При равенстве выбрать меньший channel index (детерминированный tie-break).
3. Если победитель — None или значение ниже provisional threshold, вернуть
   `MoveDir::None`.
4. Иначе вернуть соответствующее направление.

Threshold, допустимость отрицательных выходов и форма `ActionCommand` для
будущих действий — открытые решения. Stage 03 не добавляет новых действий.

### 3.7 Capacity

Предварительные пределы (не финальные):

```cpp
inline constexpr std::uint16_t kMaxNeuronsPerNetwork = 64;
inline constexpr std::uint16_t kMaxSynapsesPerNetwork = 192;
inline constexpr std::uint8_t  kNeuralInputChannels = 32;
inline constexpr std::uint8_t  kNeuralOutputChannels = 9;
```

Сеть на организм имеет собственные fixed arrays. `NeuralController` хранит
`std::array<Network, kMaxOrganisms>`; сети для неактивных слотов могут быть
пустыми.

### 3.8 Memory budget (provisional)

Оценка на один network:

- `Neuron`: около 12 B; 64 = 768 B.
- `Synapse`: около 16 B; 192 = 3072 B.
- counts/revision: около 32 B.
- Итого: около **3.9 KB/network**.

На `kMaxOrganisms=32`: около **123 KB** для сетей worst-case, плюс
`std::array<int32_t, 64>` accumulator (~256 B) и `int16_t` next outputs
(~128 B) на время одного evaluation. Это предварительная upper-bound оценка,
а не измерение; placement (статический объект/стек) и фактический C6/S3 budget
должны быть проверены в Stage 11. Если бюджет не проходит, capacity может быть
уменьшена без изменения архитектуры.

## 4. Signal propagation

### 4.1 Один network step

Для каждого организма, у которого Controller вызван в текущем tick:

1. Сформировать предыдущий снимок `output_q8_8` активных нейронов.
2. Записать текущие значения во входные нейроны; входные нейроны не имеют
   входящих связей.
3. Инициализировать `int32_t accum[kMaxNeuronsPerNetwork]` значением `bias`
   для не-input нейронов; для input — 0.
4. Пройти synapses в порядке slot:
   - disabled/невалидные пропустить (валидность должна быть проверена заранее);
   - source value: для Input — текущий вход, для Hidden/Output — предыдущий
     `output_q8_8`;
   - `product = weight_q8_8 * source_q8_8` в `int32_t`;
   - `accum[to] += product / 256` с saturating clamp;
   - clamp/overflow policy фиксируется тестами.
5. Для каждого не-input нейрона в порядке slot:
   - `a = clamp_accum(accum[slot])`;
   - `next_output = activation(a)`;
   - сохранить только в next-buffer.
6. Атомарно скопировать next-buffer в persistent outputs.
7. Декодировать действия из output-нейронов.

Source из Input использует текущий tick, source из Hidden/Output — previous
tick. Это обеспечивает порядконезависимость и детерминированный recurrent
update.

### 4.2 Fixed-point

- Q8.8: 256 = 1.0. Weight/bias/output — `int16_t`.
- Accumulator — `int32_t`; operations с насыщением; никакого UB signed
  overflow.
- Умножение: `int32_t product = static_cast<int32_t>(weight) * value;`
  затем деление на 256. Округление (truncation vs round-to-nearest) должно
  быть зафиксировано и покрыто KAT-тестами.
- Валидируемый диапазон весов должен быть уже полного `int16`, например
  `[-8, 8]` в Q8.8, чтобы сумма 192 произведений оставалась в `int32`.
  Точный диапазон — открытое решение.
- Входы/активации ограничиваются `[-1, 1]` (Q8.8 -256..+256) для
  предсказуемости. Identity/ReLU/TanhApprox/SigmoidApprox должны сохранять
  этот инвариант.
- Никакого FP в Core hot path. FP допустим только в Desktop visualization
  (позиции экрана), не в network evaluation.
- `Rng::next_double` не используется сетью.

### 4.3 Activation

Начальный набор:

- `Identity`: clamp в допустимый Q8.8 диапазон;
- `ReLU`: clamp `max(0, x)`;
- `TanhApprox`: целочисленная saturating аппроксимация, точная формула
  фиксируется в 03.2 и тестируется KAT;
- `SigmoidApprox`: производная от tanh-аппроксимации или отдельная таблица.

Для MCU предпочтительны piecewise-linear/LUT или целочисленная рациональная
аппроксимация; `expf`/`tanhf` запрещены. Точные формулы и стоимость пока
открыты; они не должны менять архитектуру.

## 5. Organism integration

### 5.1 Controller

Предпочтительный минимальный путь:

```cpp
class NeuralController final : public Controller {
public:
    explicit NeuralController(std::uint64_t network_seed);
    bool reset();
    ActionCommand decide(const Sensors&, const Organism&) const noexcept override;
    bool state_hash(std::uint64_t& out) const;
private:
    // fixed-capacity per-organism networks, keyed by OrganismId.slot
};
```

- `NeuralController` реализует существующий `Controller`; публичный Core API
  не меняется.
- Внутри — `std::array<Network, kMaxOrganisms>` и slot/generation binding.
- При первом `decide` для нового `OrganismId` сеть инициализируется/сбрасывается
  для generation; при reuse ID generation различается.
- `decide` `const`, но network state обновляется через `mutable` state. Это
  технический компромисс текущего interface; альтернатива — future lifecycle
  hook/non-const phase (§10).
- Controller не получает World/Simulation и не меняет их.
- `reset()` нужен для Desktop Reset и тестов; Simulation пока не вызывает его
  сам.
- `state_hash()` нужен для replay/снимков и не является частью
  `Simulation::state_hash()` без отдельного решения.

### 5.2 Evaluation и lifecycle

1. `Simulation` выполняет `gather_sensors` для всех living.
2. Для каждого living в ascending slot вызывает `decide`.
3. `NeuralController`:
   - проверяет slot/generation;
   - сбрасывает/создаёт сеть для нового организма;
   - кодирует Sensors в input channels;
   - выполняет один synchronous network step;
   - декодирует `ActionCommand`.
4. `Simulation` применяет Move/Physiology.
5. Network не меняет позицию, здоровье, энергию и intent напрямую.

При смерти организма сеть остаётся в слоте до повторного использования; при
новом generation она должна быть полностью пересоздана/сброшена.

### 5.3 Initial construction

Для Stage 03 нужен deterministic `NetworkFactory`/`NetworkSeed`:

- входные/выходные нейроны создаются по фиксированному протоколу каналов;
- hidden-нейроны и связи создаются из seed/будущего генома;
- пустая/минимальная сеть допустима;
- топология инициализируется без скрытого глобального RNG;
- factory возвращает `Status`/bool и не аллоцирует.

Для Stage 03 допустим provisional sparse seeded graph, но не скриптовый
контроллер и не жёстко зашитые слои. Точная схема initial topology/seed —
открытое решение (§10). В Stage 06 seed/топология заменяются геномом без
изменения evaluation.

## 6. Determinism and embedded constraints

### 6.1 Determinism requirements

- Evaluation строго по slot order.
- Synapses обходятся по slot order; duplicate target pairs запрещены.
- Все источники previous/current разделены.
- Нет `unordered_map`, pointer-order, времени, floating-point, `std::random`.
- RNG допускается только при детерминированной инициализации/мутации с явным
  seed/state; не в evaluation.
- Все ошибки в `noexcept` controller: invalid state → безопасный `None`/
  контролируемый флаг, без исключений.

### 6.2 Reproducibility

Для одинаковых:

- seed/config/tuning,
- initial Organism/Sensors,
- Controller network seed и initial network state,
- tick order и command sequence

`state_hash`, outputs и controller network hash должны совпадать. Network state
обязательно должен быть частью будущего replay/snapshot; текущий
`Simulation::state_hash()` его не содержит.

### 6.3 MCU

- Fixed arrays, отсутствие heap в evaluation.
- `int32` accumulator, `int16` weights/values, Q8.8.
- Проверка размеров структур и stack usage на C6/S3 в Stage 11.
- Activation formulas без `expf`/`tanhf`.
- Оценка 123 KB worst-case может быть слишком большой для некоторых профилей;
  capacity должна быть конфигурируемой на compile-time до утверждения лимитов.

## 7. Validation and invalid structures

`Network::validate()` (design) проверяет:

- active slot counts ≤ limits;
- каждый active NeuronId валиден и generation совпадает;
- kind ∈ {Input,Hidden,Output};
- Input channel ∈ [0, kNeuralInputChannels), Output channel ∈
  [0, kNeuralOutputChannels);
- input-нейрон не имеет входящих связей;
- synapses refer to active, valid neurons;
- duplicate `(from,to)` отсутствует;
- weight/bias в допустимом Q8.8 диапазоне;
- activation/flags валидны;
- capacity не превышена.

Disconnected/isolated neurons и отсутствие hidden не являются ошибкой.
Invalid network rejects at construction/mutation. В runtime evaluation
предполагает валидную сеть; если controller обнаруживает нарушение, он
возвращает `None` и не портит Simulation.

## 8. Test plan (Core-only)

Тесты должны жить в `tests/` и не зависеть от Desktop/SDL/ImGui.

1. **Data model/capacity**
   - add/remove neuron и synapse; slot reuse/generation;
   - max и max+1;
   - duplicate edge rejection;
   - invalid IDs/kind/channel/weights.

2. **Signal propagation**
   - один input → один output с Identity;
   - bias-only;
   - несколько входов и порядок;
   - disabled synapse;
   - disconnected neuron;
   - saturation/overflow boundaries.

3. **Activation**
   - KAT для Identity/ReLU/TanhApprox/SigmoidApprox;
   - quantization boundaries;
   - no FP dependency.

4. **Recurrence**
   - self-loop и cycle сохраняют состояние между ticks;
   - source previous output, не current;
   - стабильность при повторных ticks.

5. **Input/output mapping**
   - terrain/neighbour/supported/last_intent/energy/health → каналы;
   - OOB/ratio clamping;
   - output tie-break;
   - threshold → None;
   - invalid/missing output.

6. **Determinism**
   - одинаковый network seed/inputs → одинаковый output/hash;
   - повторный reset;
   - одинаковый Controller run при одинаковом tick order;
   - сравнение GCC/Clang.

7. **Capacity/Reset**
   - full network;
   - reset after active evaluation;
   - generation reuse;
   - controller reset clears state.

8. **Snapshot/reproducibility (extension)**
   - encode/decode state hash;
   - restore network output/state;
   - future snapshot versioning.

9. **MCU compile**
   - compile-only C6/S3 with fixed arrays;
   - static size assertions;
   - no heap symbols in evaluation path.

## 9. Staged implementation roadmap

### 03.1 Data model and validation
Нейроны/связи/ids, fixed arrays, free-list/retirement, `validate`, capacity
tests. Без evaluation.

### 03.2 Fixed-point propagation and activations
Q8.8 helpers, synchronous step, activation KAT, overflow/saturation tests.

### 03.3 Sensor input encoder and action decoder
Input channel mapping, normalization/clamping, MoveDir output/tie/threshold.

### 03.4 Initial network factory
Deterministic sparse topology from seed, input/output protocol, reset. Explicit
decision on initial topology; no genome yet.

### 03.5 NeuralController integration
Per-slot binding, generation reset, `decide`, `reset`, controller state hash;
tests with Scripted/controlled networks.

### 03.6 Reproducibility and snapshot extension
Network hash, state snapshot hooks, future learning/mutation records. No
serialization format unless approved.

### 03.7 MCU compile/memory validation
Compile-only C6/S3, static sizes, stack budget; adjust capacity if required.

## 10. Unresolved decisions

1. **State ownership:** `NeuralController` holding networks vs network state in
   `Organism`/`Simulation`. Recommendation: Controller first; snapshot requires
   explicit inclusion later.
2. **Controller constness/lifecycle:** current `decide` is `const` and has no
   spawn/remove/reset hook. Use mutable Controller state for Stage 03, or extend
   the interface in a future approved API change.
3. **Initial topology/seed:** exact factory scheme and whether it is derived from
   `OrganismId`, config seed, or a new per-organism seed.
4. **Q format/ranges:** Q8.8 vs Q1.15, weight range, rounding policy, accumulator
   saturation.
5. **Activation formulas:** exact integer Tanh/Sigmoid approximations and LUT vs
   rational piecewise implementation.
6. **Input channels:** include position/proprioception/age? current 32-channel
   proposal reserves 28–31.
7. **Output semantics:** threshold, negative outputs, None channel, future
   action expansion and intensities.
8. **Capacity:** 64 neurons/192 synapses/32 organisms is provisional and not
   measured on C6/S3.
9. **Learning/plasticity:** weight update API, eligibility traces, cost, and
   whether learning state is per-synapse or separate.
10. **Genetics/mutations:** stable IDs, crossover alignment, structural mutation
    ordering and disabled-edge semantics.
11. **Snapshot/hash:** controller network state not in `Simulation::state_hash`;
    format/versioning deferred.
12. **Runtime invalid network policy:** reject at construction vs safe None at
    evaluation; recommendation is reject at construction, None only as last
    resort.

## 11. Risks

- Network state outside Simulation makes current replay incomplete until
  snapshot integration.
- Fixed 123 KB worst-case may be too high for some MCU profiles.
- `mutable` controller state can hide state from the tick hash.
- Structural mutation without stable IDs/crossover policy can fragment future
  genetics.
- Integer activation approximations may create weak behavior or unintended
  saturation if not tested.
- Adding future actions may require widening `ActionCommand` and input/output
  channels; design must version these protocols.
- A network inspector may tempt mutable access; Desktop must use read-only
  snapshots.

## 12. Non-goals for Stage 03.0

No implementation, no Core/API/CMake/Desktop changes, no neural genome, no
learning, no GUI, no serialization format, no production packaging changes.
