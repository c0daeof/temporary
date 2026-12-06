# NeuralWorld — Stage 03.2: Neural Network Evaluation Design

Версия: 1.1 (design + Stage 03.2 evaluation implementation).
Базовая контрольная точка: `9cb8fc3880b15d34436e29ea55a5cc1e75db7299`.
Ветка: `main`.

Статус: design утверждён; evaluation/Q8.8 runtime реализованы. Sensor encoding,
action decoding, Controller/Simulation integration, mutations, genetics and
learning остаются будущими этапами.

## 1. Цель и границы

Stage 03.2 добавляет самостоятельный детерминированный механизм вычисления
сигналов уже построенного `Network`:

- принимает 40 сырых входных Q8.8 каналов;
- выполняет один synchronous network step;
- обновляет persistent `Neuron::output_q8_8`;
- возвращает 9 сырых выходных Q8.8 каналов;
- не знает о Simulation, `Sensors`, `ActionCommand`, `organism`, генетике,
  обучении, Desktop или ОС.

Stage 03.2 **не** реализует:

- Sensor encoding;
- action decoding;
- Controller integration;
- изменения Simulation/Controller API;
- мутации, генетику, обучение и память;
- визуализацию сети;
- файловые снимки.

## 2. Аудит текущего состояния

Проверено фактическое состояние после Stage 03.1:

- `Network` хранит fixed arrays `Neuron[64]` и `Synapse[192]`.
- `Neuron::output_q8_8` уже существует и инициализируется нулём. Для
  Hidden/Output это persistent recurrent state; для Input это поле не
  используется как хранилище входа.
- Input neurons не могут иметь входящие связи; Output/Hidden могут иметь
  входящие и исходящие, поэтому граф с циклами допустим.
- `Network::validate()` проверяет структуру, ID, generations, channels,
  duplicate edges, weight/bias bounds, Input incoming и schema versions.
- `Network::clear()` удаляет topology, обнуляет payloads/counters/revision, но
  сохраняет generation history.
- Публичного метода evaluation сейчас нет.
- Публичного метода сброса только recurrent state (без удаления topology)
  сейчас нет.
- `NetworkError` не содержит ошибки для входного значения вне диапазона.
- `q8_mul`/`q8_add_sat` описаны в Stage 03.0, но в Stage 03.1 не реализованы.

Существующая структура позволяет добавить evaluation без изменения capacities,
ID-модели или Controller/Simulation API.

## 3. Предлагаемый публичный API

Добавить в `neural_network.h` (или отдельный `neural_evaluation.h` при
реализации, без дублирования типов):

```cpp
struct NeuralInputs {
    std::array<NeuralValue, kNeuralInputChannels> values{};
};

struct NeuralOutputs {
    std::array<NeuralValue, kNeuralOutputChannels> values{};
};

class Network {
public:
    // ... существующие методы Stage 03.1 ...

    // Один synchronous step. Граф должен быть заранее validated.
    // При ошибке входных значений состояние сети и outputs не меняются.
    NetworkResult evaluate(const NeuralInputs& inputs,
                           NeuralOutputs& outputs) noexcept;

    // Обнуляет persistent outputs Hidden/Output; topology, weights,
    // counters, revisions, generations и schema versions сохраняются.
    void reset_state() noexcept;
};
```

Добавить `NetworkError::InvalidInputValue` и отдельное поле в результат:

```cpp
struct NetworkResult {
    // ... existing fields ...
    std::uint8_t input_channel = 0xFF; // только для InvalidInputValue
};
```

Не использовать `slot` для индекса входного канала: `slot` уже означает
neuron/synapse slot в существующих ошибках. При `InvalidInputValue`
`input_channel` содержит `0..39`, остальные идентификаторы не используются.

`evaluate` не вызывает полный `validate()` каждый tick: это сохраняет
O(N + E) стоимость и оставляет проверку структуры на этапе
construction/mutation. Контракт: перед evaluation граф должен быть валиден.
Stage 03.2 реализует это как документированное предусловие; при необходимости
проверка может выполняться один раз после построения/изменения сети.

## 4. Алгоритм одного evaluation

Входные данные:

- `inputs.values[0..39]` — Q8.8, каждый обязан быть в `[-256, +256]`;
- все 40 значений проверяются до мутации состояния;
- если хотя бы одно вне диапазона — `InvalidInputValue`, без изменений
  `outputs` и persistent state.


### 4.1 Единое правило источников

Для **каждой** входящей связи действует одно правило, независимо от того,
является ли target Hidden или Output:

1. Если `from.kind == Input`, значение берётся непосредственно из
   `inputs.values[from.channel]` текущего evaluation.
2. `output_q8_8` Input-нейрона не используется как источник и не обновляется
   входным значением.
3. Если `from.kind == Hidden` или `from.kind == Output`, значение берётся из
   `from.output_q8_8`, сохранённого **до начала** текущего evaluation.
4. Это правило применяется одинаково для target Hidden и target Output.
5. Все результаты сначала вычисляются в локальном `next_output`; persistent
   `output_q8_8` Hidden/Output обновляются только после завершения вычисления
   всех нейронов.
6. Поэтому прямое соединение `Input → Output` передаёт актуальный вход уже в
   текущем evaluation. Задержка в один evaluation применяется только к
   источникам Hidden/Output.

Шаги:

1. Проверить все 40 входных значений.
2. Input neurons **не записывают** вход в persistent `output_q8_8`.
   Значение `inputs.values[input.channel]` используется непосредственно как
   source value для исходящих Input-связей в текущем evaluation.
   Input-каналы, для которых нет Input neuron, игнорируются.
3. Для каждого активного Hidden/Output neuron:
   `accum[slot] = bias_q8_8`.
4. Обойти активные synapses в ascending slot order:
   - disabled synapse пропустить;
   - source value:
     - Input neuron — `inputs.values[channel]` текущего tick (не persistent);
     - Hidden/Output — `output_q8_8` из предыдущего evaluation (persistent);
   - `accum[to] = q8_add_sat(accum[to], q8_mul(weight, source))`.
5. Для каждого активного Hidden/Output neuron в ascending slot order:
   - `a = clamp_accum(accum[slot])`;
   - `next_output[slot] = activation(a)`:
     - Identity: `clamp(a, -256, 256)`;
     - ReLU: `clamp(a, 0, 256)`;
   - inactive slots остаются вне результата.
6. Атомарно записать `next_output` в persistent `output_q8_8` Hidden/Output
   neurons.
7. Сформировать `outputs.values[0..8] = 0`; для каждого активного Output neuron
   записать `output_q8_8` в `outputs.values[channel]`.
8. Вернуть success.

Особенности:

- Input neurons не получают bias и не участвуют в accum.
- Output neurons без входного сигнала возвращают `bias`-активацию (если bias
  ненулевой); отсутствующий Output channel возвращает 0.
- Пустая сеть успешно вычисляется и возвращает все outputs = 0.
- `next_output` — локальный fixed buffer; никакой динамики.
- Persistent `output_q8_8` других Network не затрагивается.

## 5. Семантика рекуррентных связей

Выбран **synchronous previous-output** semantics, соответствующая Stage 03.0:

- Источники Hidden/Output используют `output_q8_8` предыдущего evaluation;
- Источники Input используют текущий вход;
- target Hidden/Output может получать текущий Input уже в этом evaluation;
- все новые outputs сначала вычисляются в fixed next-buffer и только затем
  атомарно коммитятся;
- порядок slot не влияет на результат внутри одного evaluation;
- self-connections и произвольные циклы допустимы;
- cycles не требуют topological sort и не могут вызвать бесконечный обход;
- начальное recurrent state — все outputs = 0;
- новый neuron после добавления имеет output = 0;
- disabled synapse не участвует в accumulation и не сбрасывает состояние;
- удаление neuron удаляет incident synapses (Stage 03.1) и его output больше
  не читается;
- `reset_state()` обнуляет persistent outputs Hidden/Output, сохраняя
  topology, weights, IDs, counters, revision, schema и generation history.
  Input neurons не имеют persistent входа; их `output_q8_8` остаётся
  неиспользуемым нулём.
- разные `Network` полностью независимы: нет global/static state.


### 5.1 Propagation latency: Input → Hidden → Output

Источник Input использует текущее значение; источники Hidden/Output используют
persistent outputs предыдущего evaluation. Target Hidden/Output может получать
текущий Input уже в этом evaluation. Поэтому первый evaluation обновляет
Hidden, но Output ещё видит старое (нулевое) состояние Hidden.

Конкретный пример:

- Input → Hidden: weight = 256 (1.0), bias = 0, activation Identity;
- Hidden → Output: weight = 128 (0.5), bias = 32 (0.125), activation Identity;
- Input value = 128 (0.5) на всех трёх evaluation;
- начальные Hidden/Output outputs = 0;
- Output channel не имеет других входов.

| Evaluation | Hidden accum | Hidden output | Output accum | Output value |
|---|---:|---:|---:|---:|
| 1 | `q8_mul(256,128)=128` | **128** | `bias32 + q8_mul(128,0)=32` | **32** |
| 2 | `q8_mul(256,128)=128` | **128** | `32 + q8_mul(128,128)=96` | **96** |
| 3 | `q8_mul(256,128)=128` | **128** | `32 + q8_mul(128,128)=96` | **96** |

На первом evaluation Input уже влияет на Hidden, но Hidden→Output имеет
задержку один evaluation. На втором evaluation Output получает Hidden от
первого. На третьем при постоянном входе значения стабилизируются. Это
доказывает synchronous previous-output latency и отсутствие зависимости от
порядка нейронов/synapses.

### 5.2 Self-loop

Input → Output(slot0) с весом 256 и Output(0) → Output(0) с весом 128.
Вход: 128 на eval1, 0 на eval2/eval3. Начальный Output = 0.

| Evaluation | Output accum | Output value |
|---|---:|---:|
| 1 | `q8_mul(256,128) + q8_mul(128,0)=128` | **128** |
| 2 | `q8_mul(256,0) + q8_mul(128,128)=64` | **64** |
| 3 | `q8_mul(256,0) + q8_mul(128,64)=32` | **32** |

Само-связь читает предыдущий output и не вызывает рекурсию в вычислении.

### 5.3 Two-neuron cycle

Input → A (weight 256); A → B (weight 256); B → A (weight 128). A и B —
Output-нейроны с каналами 0 и 1, bias = 0, начальные outputs = 0. Вход: 128
на eval1, 0 далее.

| Evaluation | A accum/output | B accum/output |
|---|---|---|
| 1 | `q8_mul(256,128) + q8_mul(128,0)=128` → **128** | `q8_mul(256,0)=0` → **0** |
| 2 | `q8_mul(256,0) + q8_mul(128,0)=0` → **0** | `q8_mul(256,128)=128` → **128** |
| 3 | `q8_mul(256,0) + q8_mul(128,128)=64` → **64** | `q8_mul(256,0)=0` → **0** |
| 4 | `q8_mul(256,0) + q8_mul(128,0)=0` → **0** | `q8_mul(256,64)=64` → **64** |

На каждом шаге используются outputs предыдущего evaluation; поэтому обход
synapses/neurons в другом порядке не меняет результат. После commit все
нейроны одновременно видят новый snapshot на следующем evaluation.

## 6. Q8.8 арифметика

Правила Stage 03.0 сохраняются без изменений:

- `NeuralValue`/`NeuralWeight` = `int16_t` Q8.8, 256 = 1.0;
- input/output/activation: `[-256, +256]`;
- weight/bias: `[-1024, +1024]`;
- accumulator: `int32_t`;
- per-neuron fan-in: **≤ 64**, не 192. 192 — общая ёмкость synapses
  (Stage 03.0's 197,632 bound is a conservative over-estimate based on 192
  synapses); due unique `(from,to)` and 64 neurons, a hidden/output neuron can
  have at most 64 incoming edges. The tighter reachable bound is
  `1024 (bias) + 64*1024 = 66,560`; fail-safe `±1,048,576` remains separate.

  Mathematical reachability of 66,560:
  - target is Hidden/Output (Input cannot receive);
  - at most 64 active neurons; a target may receive from all 64 including itself;
  - no duplicate `(from,to)` and self-connections allowed;
  - every source value ≤256 and every weight ≤1024, so each edge contributes
    at most `q8_mul(1024,256)=1024`;
  - bias ≤1024;
  - therefore `bias + 64*1024 = 66,560` is achievable with 64 self/all-to-target
    edges, all weights 1024 and all source values 256.

  Stage 03.0's `197,632 = 1024 + 192*1024` is a conservative bound based on
  total synapse capacity; it is safe but not reachable for one target because
  duplicate endpoints and 64-neuron capacity limit incoming edges to 64.
- `q8_mul`:

```cpp
std::int32_t q8_mul(std::int16_t a, std::int16_t b) {
    const std::int32_t product =
        static_cast<std::int32_t>(a) * static_cast<std::int32_t>(b);
    return product >= 0 ? (product + 128) / 256
                        : (product - 128) / 256;
}
```

- rounding: half away from zero, **per edge before accumulation**;
- bias загружается первым; synapses обходятся ascending slot;
- `q8_add_sat` использует int64 intermediate, clamp `±1,048,576`;
- valid accumulator bound for Stage 03.2 = `1024 + 64*1024 = 66,560`;
- Stage 03.0's `197,632` is retained as a safe conservative documentation
  bound, not an exact per-neuron fan-in bound; neither reaches the fail-safe
  clamp;
- fail-safe saturation не путать с activation/output clamp;
- Identity/ReLU separately clamp output to `[-256,256]`/`[0,256]`;
- никакого FP, signed shifts с отрицательными, `expf`/`tanhf`;
- вход проверяется в `[-256,256]`; invalid input не мутирует сеть.

## 7. Память и сложность

Existing `Network` storage (Stage 03.1): 3,864 B host worst-case (3,860 portable
fields + ABI alignment). Evaluation добавляет только stack-local:

| Временный буфер | Размер |
|---|---:|
| `int32_t accum[64]` | 256 B |
| `int16_t next_output[64]` | 128 B |
| **Итого network-step temp** | **384 B** |

`NeuralInputs` = 40×2 = 80 B и `NeuralOutputs` = 9×2 = 18 B, если вызывающий
хранит их на стеке; они не входят в persistent Network storage.

Стоимость одного evaluation:

- O(40) input copy/validation;
- O(N_active) bias/activation;
- O(E_active) synapse scan and q8 multiplication;
- max 64 neurons, 192 synapses;
- no heap, no dynamic containers, no recursion.

Полный `validate()` не выполняется внутри evaluation; если вызывающий код
хочет проверить структуру, он вызывает `validate()` отдельно. Это сохраняет
предсказуемую стоимость hot path.

## 8. Тестовая стратегия

Тесты добавляются в Core-only тестовый файл; Desktop не требуется.

| Сценарий | Ожидаемый результат |
|---|---|
| Пустая сеть, input=0 | success, outputs все 0 |
| Direct Input→Output Identity, w=256, bias=0: eval1 input=128; eval2 input=0 | eval1 output[0]=128; eval2 output[0]=0 |
| Latency Input→Hidden (w256,bias0)→Output (w128,bias32), input128 | eval1 H=128,O=32; eval2 H=128,O=96; eval3 O=96 |
| Два Input→Output, значения 128 и −64, w=256 | output=64 |
| Input на два входа, w=1, оба входа 128 | output=2 (per-edge rounding) |
| One source → two Output channels, w=256 и w=128 | out0=128, out1=64 |
| Identity, bias=512, без входа | output=256 |
| ReLU, bias=−128 | output=0 |
| Weight positive/negative: input=256, w=256 и w=−128 | output=128 |
| Weight=1024, input=256 | q8_mul=1024, output clamp=256 |
| Hidden ReLU bias=512 | output=256 |
| Max reachable fan-in: 64×w=1024, input=256, bias=1024 | accum=66560, activation clamp=256 |
| Disabled synapse | edge ignored; output as if absent |
| Self-loop Input→Output w=256, self w=128 | outputs 128,64,32... deterministic |
| Two-neuron cycle from §5.3 | exact A/B sequence 128/0, 0/128, 64/0, 0/64 |
| Cycle Output↔Hidden | no recursion; previous-output sequence deterministic |
| Self-loop from §5.2 | exact outputs 128,64,32 |
| Repeated identical evaluation without state feedback | identical outputs |
| Two independent Networks same inputs | equal outputs; evaluating one does not change other |
| Input value 257 or −257 | `InvalidInputValue`, `input_channel` set, outputs/state unchanged |
| Input output_q8_8 after evaluate | remains 0/unused; current input is not persisted |
| Input channel without Input neuron | ignored, no effect |
| Output channel without Output neuron | outputs value 0 |
| All 40 inputs invalid check atomicity | no outputs/persistent outputs/topology/weights/counters/revision change |
| Reset state | outputs 0; topology/weights/IDs/counters/revision/generations unchanged |
| Invalid graph evaluation | documented precondition: `validate()` first; not evaluated in hot path |

Saturation of `q8_add_sat` is tested as arithmetic reference separate from valid
network bounds, through a test-only accessor/seam (the helper remains internal
and is not a new public API):

```text
q8_add_sat(197632, 1024)   = 198656
q8_add_sat(1048000, 1024)  = 1048576
q8_add_sat(-1048000,-1024) = -1048576
```

## 9. Предполагаемые файлы Stage 03.2

При последующей реализации:

- `core/include/neuralworld/neural_network.h` — `evaluate`, `reset_state`,
  `NeuralInputs`, `NeuralOutputs`, `InvalidInputValue`.
- `core/src/neural_network.cpp` — synchronous evaluation, q8 helpers, reset.
- `tests/test_neural_network.cpp` или новый
  `tests/test_neural_evaluation.cpp` — evaluation tests.
- `tests/CMakeLists.txt` — только при добавлении нового test translation unit.
- `docs/stages/STAGE_03_2_DESIGN.md` — этот документ, при необходимости
  обновление после реализации.

Core API Simulation/Controller не меняется. Desktop и CMake dependencies не
меняются.

## 10. Критерии приёмки

Stage 03.2 может быть принят, если:

1. `Network::evaluate` реализован без heap/FP/OS/Desktop зависимостей.
2. Identity/ReLU работают по утверждённым формулам.
3. Recurrent previous-output semantics работает на self-loop и циклах.
4. Q8.8 rounding, accumulator bounds и fail-safe saturation соответствуют
   reference vectors.
5. Invalid input не изменяет outputs/persistent state.
6. Empty/partial networks возвращают определённые нули.
7. `reset_state` не меняет topology/IDs/counters/revision/generations.
8. Все существующие и новые Core tests проходят.
9. Native, Desktop-enabled build и Windows MinGW cross-build проходят.
10. `git diff --check` проходит.

## 11. Открытые вопросы

1. Нужно ли `evaluate` проверять `validate()` при каждом вызове или только
   документировать precondition (текущая реализация — precondition, O(N+E)).
2. Нужно ли учитывать disabled neuron (сейчас neurons не имеют disable flag;
   только synapses).
3. Порядок и формат будущего snapshot/output state hash (не Stage 03.2).
4. Точная стоимость evaluation на C6/S3 должна быть измерена в Stage 11.

## 12. Stage 03.2 implementation status

Реализация выполнена в Core, без Simulation/Controller/Desktop integration.

### 12.1 Files

- `core/include/neuralworld/neural_network.h` — `NeuralInputs`,
  `NeuralOutputs`, `Network::evaluate`, `Network::reset_state`,
  `NetworkError::InvalidInputValue`, `NetworkResult::input_channel`.
- `core/src/neural_network.cpp` — Q8 helpers, synchronous evaluation,
  input validation, atomic commit and state reset.
- `tests/test_neural_network.cpp` — 49 neural-network tests total
  (26 Stage 03.1 + 23 Stage 03.2 evaluation tests).

No CMake changes were required: evaluation is in the existing `nw_core` source
and tests are in the existing neural-network test translation unit.

### 12.2 Implemented semantics

- Input source reads `NeuralInputs.values[channel]` directly; input output is
  not persistent.
- Hidden/Output sources read previous persistent `output_q8_8`.
- Direct Input→Output has no additional delay.
- `Input→Hidden→Output` has one-evaluation Hidden→Output delay.
- Synchronous `next_output` commit after all neurons are computed.
- Disabled synapses skipped; self-loops and multi-neuron cycles supported.
- `reset_state` zeros Hidden/Output outputs only; topology, IDs, generations,
  parameters, counters, revision and schema are unchanged.
- All 40 input channels are validated before mutation; invalid input leaves
  `NeuralOutputs` and persistent state unchanged.
- All Output channels are validated before committing `next_output`; an invalid
  Output channel returns `InvalidChannel` without changing persistent state or
  `NeuralOutputs`. Regression test covers this atomicity.
- Q8.8 multiplication uses per-edge round-half-away-from-zero; accumulator
  uses int64 saturation with `±1,048,576` fail-safe.
- Recurrent state is per-Network; no global/static state.

### 12.3 Verification

- Native Core CTest: 2/2 passed.
- Full unit suite: **276 tests passed** (227 prior + 49 neural-network).
- Desktop-enabled CTest: 3/3 passed.
- Windows x64 MinGW cross-build: successful.
- No new distribution package was created.
- Temporary evaluation storage: 384 B (`int32 accum[64]` + `int16 next[64]`).
- No heap, FP, OS, SDL/ImGui or new dependencies in evaluation.

### 12.4 Remaining limitations

- No Sensor encoding/action decoding or organism/Controller integration.
- No full `validate()` inside each `evaluate`; graph must be validated by the
  caller after structural mutation.
- No network state hash/snapshot or mutation/genetics/learning yet.
- MCU runtime/cost not measured; Stage 11 is required.
