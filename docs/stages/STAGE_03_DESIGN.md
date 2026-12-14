# NeuralWorld — Stage 03.0: Neural Network Architecture and Design

Версия: 1.2 (historical Stage 03.0 architecture; synchronized with Stage
03.1–03.4 implementation).
Базовая контрольная точка: `259ca047502cf2261fdb1db401a9fda02e6417f3`
(historical).
Ветка: `stage/01-world-physics` (historical).

Статус: **historical architecture baseline**. Stage 03.1–03.2 реализовали
data model/evaluation, Stage 03.3 — sensor encoding/action decoding, Stage
03.4 factory/controller implementation описаны в `STAGE_03_4_DESIGN.md`.
При конфликте приоритет
имеют фактические API и более поздние stage-документы. Устаревшие места про
action threshold/tie-break и число Input channels ниже исправлены; roadmap и
remaining questions помечены как исторические/уточнённые последующими
этапами.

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
    // Reserved future values; rejected by Stage 03 validator until implemented.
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
использовании слота и для будущего crossover. Размер ID фиксирован
(`slot + generation`, 4 байта). В первой реализации допустимы только
`Identity` и `Relu`; `TanhApprox`/`SigmoidApprox` зарезервированы и не
принимаются validator-ом до отдельной реализации и KAT-тестов.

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
    std::uint32_t input_schema_version = 1;
    std::uint32_t output_schema_version = 1;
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
- `input_schema_version`/`output_schema_version` фиксируют протокол каналов.
  Validator отклоняет неизвестную версию; изменение Sensors/действий обязано
  повышать версию, а не переинтерпретировать старую сеть.

### 3.5 Input channels

Предлагается фиксированный входной протокол Stage 03:

| Индексы | Сигнал | Кодирование Q8.8 |
|---|---|---|
| 0–7 | terrain is_out_of_bounds N..NW | 0 / +256 |
| 8–15 | terrain is_soil N..NW | 0 / +256 |
| 16–23 | neighbour_body N..NW | 0 / +256 |
| 24 | supported | 0 / +256 |
| 25 | last_intent = None | 256 / 0 |
| 26–33 | last_intent N..NW | one-hot 256 |
| 34 | energy / max_energy | 0..+256 |
| 35 | health / max_health | 0..+256 |
| 36–37 | body_x/body_y normalized | reserved, не используется |
| 38 | age normalized | reserved, не используется |
| 39 | future/proprioception | reserved |

Всего 40 каналов; обязательные в первой сети — 0–35, каналы 36–39 обязаны
быть нулевыми в schema v1.

Категориальные значения не кодируются произвольным ordinal-числом:

- terrain разбит на два бинарных канала на направление:
  - Empty: `is_oob=0, is_soil=0`;
  - Soil: `is_oob=0, is_soil=+256`;
  - OOB: `is_oob=+256, is_soil=0`;
  - комбинация `(+256,+256)` невалидна и не генерируется.
- neighbour_body — бинарный 0/+256 для каждого направления;
- last_intent — one-hot 9 каналов; None и 8 направлений не смешиваются.

`body_x/body_y` не кодируются, потому что Controller не получает размеры мира;
`age_ticks` не кодируется, пока нет утверждённой нормализации/биологического
горизонта. `alive` не кодируется, потому что `decide` вызывается только для
живых. `max_energy/max_health` используются только как знаменатели ratio, а не
отдельные каналы.

Точная кодировка:

- terrain: два бинарных канала на направление, как выше;
- neighbour_body/supported: `0` или `+256`;
- last_intent: ровно один канал `+256`, остальные `0`;
- energy/health ratio: `clamp((value * 256 + max/2) / max, 0, 256)`, `value` и
  `max` неотрицательны, вычисление в `int64_t`; при `max == 0` — `0`.

### 3.6 Output channels

Для Stage 03 достаточно 9 каналов `MoveDir`:

| Индекс | Выход |
|---|---|
| 0–7 | N, NE, E, SE, S, SW, W, NW |
| 8 | None/rest |

Decoder (actual Stage 03.3 semantics):

1. Выбрать максимальный `output_q8_8` среди активных output-нейронов;
   отсутствующий channel даёт 0.
2. Если максимум ≤ 0, вернуть `MoveDir::None`.
3. Если максимальное значение разделено двумя или более каналами, вернуть
   `MoveDir::None`.
4. Если единственный максимум — channel 8 (None/rest), вернуть `MoveDir::None`.
5. Если единственный положительный максимум — channel 0–7, вернуть
   соответствующее направление.

Threshold отсутствует: unique positive value 1 уже выбирает направление.
`kActionThresholdQ8_8 = 64` остаётся неиспользуемой legacy-константой и
decoder-ом не применяется. Tie-break по меньшему channel index **не**
используется; любые ties дают `None`. Будущая форма `ActionCommand` для
других действий — отдельное расширение output schema v2.

### 3.7 Capacity

Предварительные пределы (не финальные, подлежат MCU-измерению):

```cpp
inline constexpr std::uint16_t kMaxNeuronsPerNetwork = 64;
inline constexpr std::uint16_t kMaxSynapsesPerNetwork = 192;
inline constexpr std::uint8_t  kNeuralInputChannels = 40;
inline constexpr std::uint8_t  kNeuralOutputChannels = 9;
inline constexpr std::int16_t  kMaxWeightQ8_8 = 1024;  // 4.0
inline constexpr std::int16_t  kMaxBiasQ8_8 = 1024;    // 4.0
```

64/192 оставляют 40 input + 9 output нейронов и до 15 hidden. Более жёсткое
уменьшение без измерений не делается.

### 3.8 Memory budget (estimated, not measured)

Измерено на host C++17 через `sizeof`/`offsetof` для предлагаемых структур:

| Объект | Размер | Комментарий |
|---|---:|---|
| `NeuronId` | 4 B | `slot u16 + generation u16` |
| `Neuron` | 12 B | offsets: id 0, bias 4, output 6, kind 8, activation 9, channel 10, flags 11; align 2 |
| `SynapseId` | 4 B | `slot + generation` |
| `Synapse` | 16 B | id 0, from 4, to 8, weight 12, flags 14, reserved 15; align 2 |
| `Network` | 3,864 B | arrays 768 + 3,072 B, counts/version/revision, align 8 |
| `NetworkSlot` | 3,880 B | host layout; portable field sum 3,869 B |
| 32×NetworkSlot | 124,160 B | host layout, worst-case |
| Evaluation temp | 384 B | int32 accum[64] (256 B) + int16 next[64] (128 B) |

Host ABI значения выше измерены на x86_64 C++17 через `sizeof`/`offsetof`.
Они **не гарантируют** ARM/MCU ABI: padding и alignment могут отличаться.
Portable field-size sums below intentionally contain **no ABI padding**:

**Network field sum:**

| Поле | Portable size |
|---|---:|
| `neurons[64]` | 64 × 12 = 768 B |
| `synapses[192]` | 192 × 16 = 3,072 B |
| `active_neurons` | 2 B |
| `active_synapses` | 2 B |
| `topology_revision` | 8 B |
| `input_schema_version` | 4 B |
| `output_schema_version` | 4 B |
| **Network field sum** | **3,860 B** |

Host `sizeof(Network) = 3,864 B`: 4 bytes alignment/padding; host alignment 8.
The field sum does not include those 4 bytes.

**NetworkSlot field sum:**

| Поле | Portable size | Purpose |
|---|---:|---|
| `Network network` | 3,860 B | neural topology/weights/state |
| `OrganismId.slot` (`uint32_t`) | 4 B | registry slot key |
| `OrganismId.generation` (`uint32_t`) | 4 B | rejects stale slot reuse |
| `bool bound` | 1 B | whether this slot has an initialized network |
| **NetworkSlot field sum** | **3,869 B** | no ABI padding included |

The earlier shorthand “OrganismId 4 B” is incomplete: `OrganismId` here is the
existing NeuralWorld type with **two** `uint32_t` fields. The second 4 B
(`generation`) is an explicit field, not padding. Therefore:

`3,860 (Network) + 4 (slot) + 4 (generation) + 1 (bound) = 3,869 B`.

Host `sizeof(NetworkSlot) = 3,880 B`. Difference from the corrected portable
sum is **11 B**:

- 4 B internal padding inside `Network` (3,860 → host 3,864);
- 7 B tail padding so `NetworkSlot` is aligned to 8 B (3,873 → 3,880).
These are ABI layout bytes, not fields and not included in the portable sum.

Host `sizeof(std::array<NetworkSlot,32>) = 124,160 B`; this is the host
controller worst-case. The corresponding portable field-sum arithmetic is
`32 × 3,869 = 123,808 B`. Host padding beyond that portable sum is
**124,160 - 123,808 = 352 B**, exactly `32 × 11 B`. Array stride/alignment is
ABI-specific, so this host total is not used as an MCU measurement.

Итог: **≈124.2 KB host controller storage** при 32 организмах и полной
ёмкости, плюс **384 B** temporary на один evaluation (не на организм
одновременно; входные значения пишутся непосредственно в input-нейроны,
отдельный input buffer не нужен). Это host structure estimate, не измерение
heap/stack/MCU. Snapshot/serialization overhead в этот бюджет не входит и
будет оцениваться отдельно. Capacity должна проверяться в Stage 11; если
C6/S3 бюджет не проходит, лимиты уменьшаются без изменения формата
evaluation.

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
   - `accum[to] = q8_add_sat(accum[to], q8_mul(weight, source))`;
   - `q8_mul` использует round-half-away-from-zero из §4.2, не `>> 8`;
5. Для каждого не-input нейрона в порядке slot:
   - `a = clamp_accum(accum[slot])`;
   - `next_output = activation(a)`;
   - сохранить только в next-buffer.
6. Атомарно скопировать next-buffer в persistent outputs.
7. Декодировать действия из output-нейронов.

Source из Input использует текущий tick, source из Hidden/Output — previous
tick. Это обеспечивает порядконезависимость и детерминированный recurrent
update.

Arithmetic order is fixed:

- bias is loaded into the accumulator **before** any synapse;
- synapses are visited in ascending slot order;
- each multiplication is rounded to Q8.8 by `q8_mul` **before** accumulation;
  products are **not** accumulated at Q16.16 and scaled only once at the end;
- each addition uses `q8_add_sat` with the bound from §4.2;
- after all edges, the accumulator is clamped and passed to activation.

`q8_mul` reference: `q8_mul(1, 128) = 1`, while two such edges give `2` under
per-edge rounding; accumulating the raw products first and scaling once would
give `1`. This reference vector distinguishes the chosen algorithm.

### 4.2 Fixed-point arithmetic (exact)

Representation: **signed Q8.8** in `int16_t`; 256 == 1.0.

| Величина | Тип | Допустимый диапазон |
|---|---|---|
| Input value | int16 Q8.8 | `[-256, +256]` = `[-1, 1]` |
| Neuron output | int16 Q8.8 | `[-256, +256]` |
| Weight | int16 Q8.8 | `[-1024, +1024]` = `[-4, 4]` |
| Bias | int16 Q8.8 | `[-1024, +1024]` |
| Accumulator | int32 | intermediates, saturating |
| Fan-in | ≤ 192 | `kMaxSynapsesPerNetwork` |

Multiplication uses an explicit round-half-away-from-zero rule, without
implementation-defined signed shifts:

```cpp
std::int32_t q8_mul(std::int16_t a, std::int16_t b) {
    const std::int32_t product =
        static_cast<std::int32_t>(a) * static_cast<std::int32_t>(b);
    return product >= 0 ? (product + 128) / 256
                        : (product - 128) / 256;
}
```

- Product bound: `1024 * 256 = 262,144`, fits int32.
- Per-edge Q8.8 bound: `q8_mul` ≤ 1024.
- Valid accumulator bound: `bias 1024 + 192 * 1024 = 197,632`, fits int32.
- Fail-safe accumulator clamp: `±1,048,576` (`kAccumulatorClamp`), not the
  int16/neuron-output range. Valid inputs never reach it.
- `q8_add_sat` uses an `int64_t` intermediate and clamps to the fail-safe:
  ```cpp
  std::int32_t q8_add_sat(std::int32_t accum, std::int32_t addend) {
      const std::int64_t sum =
          static_cast<std::int64_t>(accum) + static_cast<std::int64_t>(addend);
      if (sum > 1048576) return 1048576;
      if (sum < -1048576) return -1048576;
      return static_cast<std::int32_t>(sum);
  }
  ```
- The accumulator is never saturated to `[-256, 256]` and never stored in
  `int16_t`. It remains `int32_t` throughout accumulation.
- After accumulation, `clamp_accum(x)` applies the same fail-safe `±1048576`
  clamp. Activation then separately clamps the neuron output to
  `Identity: [-256,256]` or `Relu: [0,256]`.
- No signed overflow is possible: product is bounded by 262,144; valid
  accumulated sum is 197,632; `q8_add_sat` uses int64 before clamping.
- Weight/bias outside `[-1024,1024]` are invalid and rejected by validator.
- Input encoding ratio is nonnegative int64:
  `clamp((value * 256 + max/2) / max, 0, 256)`, `max > 0`; `max == 0 → 0`.
- Bias is added first, then synapses in ascending slot order. No other order is
  permitted.
- No floating point, `expf`, `tanhf`, `pow`, `std::random`, or implementation-
  dependent signed right shift in evaluation. All arithmetic uses fixed-width
  `int16_t`/`int32_t`/`int64_t`.

Reference vectors:

| Expression | Expected |
|---|---|
| `q8_mul(256, 256)` | `256` |
| `q8_mul(128, 128)` | `64` |
| `q8_mul(1, 128)` | `1` |
| `q8_mul(-1, 128)` | `-1` |
| `q8_mul(-128, 128)` | `-64` |
| `q8_mul(-129, 128)` | `-65` |
| `Identity(300)` | `256` |
| `Identity(-300)` | `-256` |
| `Relu(-1)` | `0` |
| `Relu(300)` | `256` |
| ratio `80000/100000` | `205` |
| `q8_add_sat(197632, 1024)` | `198656` |
| `q8_add_sat(1048000, 1024)` | `1048576` |
| `q8_add_sat(-1048000, -1024)` | `-1048576` |

### 4.3 Activation functions

Initial Stage 03 set is deliberately limited to:

```cpp
Identity(x) = clamp(x, -256, 256);
Relu(x)     = clamp(x, 0, 256);
```

- Input neurons use Identity.
- Hidden neurons may use Identity or Relu.
- Output neurons may use Identity or Relu; decoder does not apply a threshold.

`TanhApprox` and `SigmoidApprox` remain reserved enum values but are **not
accepted by the Stage 03 validator** and are not implemented. They are not
needed for initial propagation, determinism, recurrence or action decoding.
Adding them later requires exact integer formulas, KAT and MCU cost tests.
No `expf`/`tanhf` is permitted in Core.

## 5. Organism integration

### 5.1 Controller state ownership

Один `NeuralController` владеет независимыми сетями для всех организмов:

```cpp
struct NetworkSlot {
    Network network;
    OrganismId organism{}; // slot + generation
    bool bound = false;
};

class NeuralController final : public Controller {
public:
    explicit NeuralController(std::uint64_t network_seed);
    void reset(); // full controller state reset
    ActionCommand decide(const Sensors&, const Organism&) const noexcept override;
    bool state_hash(std::uint64_t& out) const;
private:
    std::uint64_t network_seed_;
    mutable std::array<NetworkSlot, kMaxOrganisms> slots_{};
};
```

- Index — `OrganismId.slot`; валидность — точное совпадение `generation`.
- Один слот — одна сеть; организмы не делят сети и state.
- `Network` не является частью `Organism`; Controller state внешний.
- `decide` остаётся `const`; сеть обновляется через `mutable slots_`.
  Это принятое на Stage 03 решение. Оно не меняет публичный `Controller`, но
  означает, что `decide` логически обновляет recurrent state. Future explicit
  stateful interface (`begin_tick`/non-const decide) предпочтителен для
  snapshot/learning, но не вводится в Stage 03.

### 5.2 Concrete lifecycle

1. **Controller construction**
   - `network_seed` задаёт deterministic factory seed.
   - все `bound=false`, networks пусты; никакого глобального RNG.

2. **Organism creation / first decision**
   - `Simulation` спавнит организм с `OrganismId{slot,generation}`.
   - Controller не получает отдельного spawn callback.
   - При первом `decide`:
     - если `slot >= kMaxOrganisms` → `None` (защитная проверка);
     - если `!bound` или `generation` не совпадает → очистить слот, создать
       новую сеть через factory(`network_seed`, slot, generation), установить
       `bound=true`, `organism=id`;
     - если generation совпадает → использовать существующую сеть.

3. **Decision**
   - Controller проверяет/создаёт сеть;
   - кодирует Sensors в schema v1;
   - выполняет один synchronous network step;
   - декодирует `ActionCommand`;
   - не меняет World/Organism/Simulation.

4. **Organism death/removal**
   - Simulation не сообщает Controller об удалении.
   - Сеть остаётся в слоте, но `decide` для мёртвого/удалённого организма не
     вызывается.
   - Слот считается stale по `OrganismId`; повторное использование слота с
     новым generation приведёт к полному reset сети при следующем `decide`.
   - Если generation становится `UINT32_MAX` и слот retired, контроллер просто
     никогда не получит этот id; память остаётся занятой в fixed array.

5. **Slot reuse**
   - Новый организм получает тот же slot с generation+1.
   - `decide` видит `generation != slot.organism.generation` → полный
     `Network::clear` + factory, без переноса старых выходов/весов.

6. **Simulation reset**
   - `Simulation` сейчас не имеет `reset()`; Desktop/experiment пересоздаёт
     `Simulation`.
   - **Обязательный контракт:** при пересоздании Simulation вызывающий обязан
     вызвать `NeuralController::reset()` до первого tick. Это ответственность
     caller-а в текущем API, **не автоматическая гарантия Core/Simulation**.
   - Без этого возможна коллизия `OrganismId` (например, снова generation 1),
     и Controller может переиспользовать stale network. Simulation не содержит
     instance-token, поэтому Controller не может обнаружить это надёжно.
   - `reset()` очищает все slots, networks, bindings и factory state; порядок:
     stop run → destroy/recreate Simulation → controller.reset() → start.
   - Будущий `Simulation::reset()` (если появится) должен координировать
     Controller reset или предоставлять epoch token; это unresolved integration.

7. **Controller reset**
   - `reset()` не трогает Simulation; он только очищает mutable network state.
   - После reset первый `decide` создаёт сети заново.

### 5.3 Initial construction

Для Stage 03 нужен deterministic `NetworkFactory`/`NetworkSeed`:

- входные/выходные нейроны создаются по фиксированному протоколу каналов;
- hidden-нейроны и связи создаются из seed/будущего генома;
- пустая/минимальная сеть допустима;
- топология инициализируется без скрытого глобального RNG;
- factory принимает `(network_seed, OrganismId slot, OrganismId generation)`;
- factory возвращает `Status`/bool и не аллоцирует.

Для Stage 03 допустим provisional sparse seeded graph, но не скриптовый
контроллер и не жёстко зашитые слои. Точная схема initial topology/seed —
открытое решение (§10). В Stage 07 (Genetics and Reproduction; ранее Stage 06)
seed/топология заменяются геномом без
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

### 6.2 State ownership and snapshot boundary

State is split explicitly:

**Simulation-owned (already existing):**
- World cells, bodies/registries;
- organism registry, identities/generations;
- physiology, intent, tick_count;
- World/Simulation diagnostic hash.

**Controller-owned (new Stage 03):**
- `NetworkSlot` bindings (`OrganismId` slot/generation);
- neuron slots, synapse slots, weights, biases, outputs;
- topology revision and input/output schema versions;
- controller network seed/factory state needed for reconstruction.

Current `Simulation::state_hash()` does **not** include controller state; this
is not changed in Stage 03.0. Consequences:

- same Simulation state with different controller state may produce different
  actions;
- complete deterministic replay requires both Simulation and Controller state;
- a future snapshot must serialize the controller's `NetworkSlot` array,
  including bindings and all network fields;
- future `NeuralController::state_hash()` must use explicit field ordering and
  fixed-width integers, never raw object bytes/padding/pointers;
- future save/load must validate restored `OrganismId` bindings against the
  restored Simulation and reject stale/missing networks;
- reset order is explicit: stop → recreate/reset Simulation → controller.reset()
  → first tick. A future `Simulation::reset()` must coordinate this or provide
  an epoch token.

Snapshot overhead is not included in §3.8 and is future work. No serialization
format or Simulation hash change is implemented in Stage 03.0.

### 6.3 MCU

- Fixed arrays, отсутствие heap в evaluation.
- `int32` accumulator, `int16` weights/values, Q8.8.
- Проверка размеров структур и stack usage на C6/S3 в Stage 11.
- Activation formulas без `expf`/`tanhf`.
- Оценка ~124.2 KB controller worst-case может быть слишком большой для
  некоторых профилей; capacity должна быть конфигурируемой на compile-time
  до утверждения лимитов.

## 7. Graph validity and validation

### 7.1 Decided graph rules

- **Input neurons:** may have outgoing synapses; incoming synapses are invalid.
- **Hidden neurons:** may have incoming and outgoing synapses.
- **Output neurons:** may have incoming and outgoing synapses (feedback is
  allowed).
- **Duplicate ordered pairs:** forbidden. One `(from,to)` pair may exist at most
  once, even if one copy is disabled. Parallel edges are not supported.
- **Disconnected neurons/components:** valid; they produce zero/default output
  and do not fail validation.
- **Empty network:** valid; decoder returns `None`.
- **Neuron removal:** atomically removes all incident synapses (including
  disabled ones), clears payload, increments generation, and never leaves
  dangling references.
- **Stale neuron IDs:** detected by slot range, state `Active`, and exact
  generation equality.
- **Generation wrap:** if generation is `UINT16_MAX`, slot is retired and never
  reused; connections to it are invalid. This mirrors existing Core registry
  policy.
- **Disabled synapses:** endpoints, IDs, generation and weight are still
  validated; disabled edges are skipped only during evaluation. Removal of a
  neuron removes disabled incident edges too.

### 7.2 Deterministic validation procedure

`Network::validate()` checks in this fixed order and returns the first error:

1. active neuron/synapse counts ≤ fixed capacities;
2. active synapse count ≤ capacity; active neuron count ≤ capacity;
3. for each neuron slot ascending:
   - slot is `Active`; idle slot payload is ignored;
   - `NeuronId.slot == index`, `generation` matches;
   - kind is one of Input/Hidden/Output;
   - activation is Identity/ReLU for Stage 03;
   - flags only contain known bits;
   - channel is valid for kind:
     Input < `kNeuralInputChannels` (40), Output < 9, Hidden ignored;
4. channel uniqueness: at most one active Input per input channel and at most
   one active Output per output channel;
5. for each synapse slot ascending:
   - slot is `Active`; `SynapseId` slot/generation match;
   - `from` and `to` resolve to active neurons with exact generation;
   - `to.kind != Input` (no incoming to input); outgoing from Input is allowed;
   - `from` and `to` may be equal (self-connection allowed);
   - weight magnitude ≤ `kMaxWeightQ8_8`;
   - duplicate `(from.slot,to.slot)` does not exist, including disabled edges;
   - flags only contain known bits;
6. `input_schema_version == 1`, `output_schema_version == 1`;
7. network-level invariants (counts, no dangling references).

Invalid network is rejected at construction/mutation. Evaluation assumes a
validated network; if a controller detects a violation, it returns `None` and
does not mutate Simulation. Errors are not repaired silently.

## 8. Test plan (Core-only)

Тесты должны жить в `tests/` и не зависеть от Desktop/SDL/ImGui.

1. **Data model/capacity**
   - add/remove neuron и synapse; slot reuse/generation;
   - max и max+1;
   - duplicate edge rejection (including disabled duplicate);
   - invalid IDs/generation/kind/channel/weights/bias;
   - input incoming rejection; output outgoing acceptance;
   - neuron/synapse removal and incident-edge cleanup;
   - generation wrap retirement and dangling-ID rejection;
   - disconnected/empty valid network.

2. **Signal propagation**
   - один input → один output с Identity;
   - bias-only;
   - несколько входов и порядок;
   - disabled synapse;
   - disconnected neuron;
   - saturation/overflow boundaries.

3. **Activation**
   - KAT для Identity и ReLU;
   - reference vectors из §4.2;
   - TanhApprox/SigmoidApprox должны быть отклонены validator-ом в Stage 03;
   - quantization boundaries и absence of FP dependency.

4. **Recurrence**
   - self-loop и cycle сохраняют состояние между ticks;
   - source previous output, не current;
   - стабильность при повторных ticks.

5. **Input/output mapping**
   - terrain/neighbour/supported/last_intent/energy/health → каналы;
   - OOB/ratio clamping;
   - output ties → None;
   - unique positive maximum → direction, without threshold;
   - invalid/missing output;
   - schema v1 mandatory/zero reserved channels;
   - unknown schema version rejection.

6. **Determinism**
   - одинаковый network seed/inputs → одинаковый output/hash;
   - повторный reset;
   - одинаковый Controller run при одинаковом tick order;
   - сравнение GCC/Clang.

7. **Controller lifecycle/capacity**
   - full network;
   - lazy bind on first decide;
   - slot reuse with new generation creates a fresh network;
   - dead/removed organism leaves network idle without evaluation;
   - repeated construction of a new Simulation with potentially colliding
     OrganismIds requires `NeuralController::reset()` before first tick; this
     is a caller responsibility, not an automatic Core guarantee;
   - test both correct reset and the documented invalid/unreset path;
   - controller reset clears all bindings/networks/state;
   - full capacity and capacity+1 failures.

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

### 03.3 Sensor input encoder and action decoder (implemented)
Input channel mapping, normalization/clamping, MoveDir output. Actual decoder
has no threshold; ties/None maxima return `None`.

### 03.4 NetworkFactory and NeuralController (implemented)
Deterministic neutral default topology (40 Input + 9 Output, no Hidden/synapses),
per-slot binding, generation reset, `decide`/`reset`, Core-only tests. No
Simulation integration. Implementation/design: `STAGE_03_4_DESIGN.md`.

### 03.5 Simulation/Desktop integration and reproducibility
Explicit NeuralController integration into Simulation/Desktop, controller state
hash/snapshot policy, combined replay/reset coordination.

### 03.6 Reproducibility and snapshot extension
Network hash, state snapshot hooks, future learning/mutation records. No
serialization format unless approved.

### 03.7 MCU compile/memory validation
Compile-only C6/S3, static sizes, stack budget; adjust capacity if required.

## 10. Decisions and remaining questions

### 10.1 Decisions made for Stage 03

- Network state is owned by `NeuralController`, per `OrganismId.slot` and
  generation; it is not inserted into `Organism`.
- Current const `Controller::decide` is retained; recurrent state is updated via
  `mutable` NetworkSlots. A future explicit stateful interface remains an
  extension, not a Stage 03 API change.
- Lifecycle/reset contract is explicit: network initializes lazily on first
  decide; generation change resets; Simulation recreation requires
  `NeuralController::reset()` before the first tick.
- Q8.8 with int16 inputs/outputs/weights/bias, int32 accumulator; exact
  round-half-away-from-zero multiplication and saturation are specified.
- Initial activations are Identity and ReLU only; Tanh/Sigmoid are reserved and
  rejected by Stage 03 validation.
- Graph rules are explicit: no incoming to Input; Output may be recurrent;
  duplicate ordered pairs forbidden; disconnected/empty valid; neuron removal
  removes incident edges; disabled edges are validated but not evaluated;
  generation wrap retires slots.
- Input schema v1 has 40 channels, of which 0–35 are mandatory and 36–39 are
  reserved; terrain is categorical (is_oob/is_soil bits), body position/age are
  intentionally not encoded yet.
- Output schema v1 is 9 MoveDir channels. Actual Stage 03.3 decoder uses no
  threshold and returns `None` for ties; the old threshold/lower-index rule was
  superseded.
- Capacity starts at 64 neurons/192 synapses/32 organisms, with actual
  estimated controller storage ~124.2 KB; not an MCU measurement.

### 10.2 Remaining unresolved questions

Historical note: items 1 and 9 below were resolved by Stage 03.4 with the
neutral 40+9 factory and zero initial weights. The list is retained as a
historical record; current design/implementation is in `STAGE_03_4_DESIGN.md`.

1. **Initial topology/seed (resolved Stage 03.4):** neutral 40 Input + 9
   Output factory; seed reserved for future genome/PRNG, not used now.
2. **Future stateful interface:** when to replace/ supplement const `decide`
   with explicit begin/end tick or non-const evaluation for snapshot/learning.
3. **Sensor schema v2:** normalized body position, proprioception and age
   normalization; timing and version migration.
4. **Action schema v2:** additional Stage 04 actions, intensities, thresholds
   and `ActionCommand` widening.
5. **Capacity:** verify ~124.2 KB on C6/S3; decide whether limits are
   compile-time profile-specific.
6. **Learning/plasticity:** weight update API, eligibility traces, cost and
   separation from evaluation.
7. **Genetics/crossover:** stable-ID alignment, neuron/synapse gene encoding,
   mutation ordering, disabled-edge semantics.
8. **Snapshot/hash:** format/versioning, controller state hashing, Simulation +
   Controller combined replay, save/load validation.
9. **Initial weights (resolved Stage 03.4):** zero weights/no synapses; neutral
   baseline, not a hidden script.
10. **Performance:** actual network step cost per organism/tick on C6/S3 and
    whether per-neuron adjacency lists are needed beyond scanning 192 synapses.

## 11. Risks

- Network state outside Simulation makes current replay incomplete until
  snapshot integration.
- Fixed ~124.2 KB controller worst-case may be too high for some MCU profiles.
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

## 13. Stage 03.1 implementation status

Stage 03.1 implements the foundational data model and validation only. Signal
propagation, activations, sensor encoding, action decoding, controller
integration, mutations, genetics and learning remain unimplemented.

### 13.1 Implemented files

- `core/include/neuralworld/neural_network.h`
- `core/src/neural_network.cpp`
- `tests/test_neural_network.cpp`
- `core/CMakeLists.txt` includes the new source.
- `tests/CMakeLists.txt` includes the new test translation unit.

No Simulation or Controller API was changed. No Desktop behavior was changed.

### 13.2 Implemented public data/API

- `NeuronId`, `SynapseId` with `slot + generation` and invalid slot sentinel.
- `NeuronKind` Input/Hidden/Output.
- `Activation` Identity/Relu, with Tanh/Sigmoid reserved but rejected.
- `Neuron`, `Synapse` with the approved field types and order.
- `Network` with private fixed-capacity arrays and const accessors
  `neuron(NeuronId)`, `synapse(SynapseId)`, counts, `clear()` and
  `validate()`.
- Operations: `add_neuron`, `remove_neuron`, `add_synapse`, `remove_synapse`,
  `set_synapse_enabled`.
- `NetworkResult`/`NetworkError` return lightweight, allocation-free errors with
  relevant IDs/slots.
- Constants: 64 neurons, 192 synapses, 40 input channels, 9 output channels,
  ±1024 Q8.8 weight/bias bound.

### 13.3 Slot/ID behavior

- Slots are allocated first-fit; IDs are `{slot, generation}`.
- Add increments generation.
- Remove preserves generation, invalidates the ID, and clears payload.
- Reuse produces a new generation.
- Slots at `UINT16_MAX` generation are retired and never reused.
- Removing a neuron atomically removes all incident synapses, including
  disabled ones.
- Invalid/stale IDs return deterministic errors and do not mutate state.
- `clear()` resets payloads, counters, schema versions and topology revision to
  0, but **preserves every slot generation**. This prevents an old ID from
  becoming valid again after clear + reuse. Active slots become free while
  keeping their generation; generation `UINT16_MAX` remains retired and is not
  reused.

### 13.4 Validation

Implemented in ascending slot order with fail-fast `NetworkResult`:

- active counters and capacity;
- active slot/index/generation consistency;
- kind/activation/channel and channel uniqueness;
- input neurons cannot receive incoming synapses;
- output neurons may receive and send;
- duplicate `(from,to)` including disabled edges;
- endpoint existence/generation;
- weight/bias limits;
- known neuron/synapse flags;
- schema version 1;
- deterministic counter consistency.

### 13.5 Implemented tests and sizes

- New Core test file contains 26 Stage 03.1 tests:
  empty network, add/remove, slot reuse/stale IDs, generation retirement,
  duplicate/disabled edges, input/output rules, capacity, counter mismatch,
  schema validation, invalid structures, clear generation preservation,
  repeated clear/reuse, clear-at-final-generation retirement, clear at final
  synapse generation, inactive-slot generation preservation, reset counters
  and deterministic validation.
- Host x86_64 measured sizes: `Neuron=12 B`, `Synapse=16 B`,
  `Network=3,864 B`.
- No heap allocation, no exceptions/RTTI, no floating point, no RNG.
- Full native test suite passed with **253 tests** (227 prior + 26 new).

### 13.6 Verification

- Native Linux Core build and CTest: passed.
- Desktop-enabled Linux build and tests: passed.
- Windows x64 MinGW cross-build: passed.
- No new distribution package was created for this non-visual stage.
