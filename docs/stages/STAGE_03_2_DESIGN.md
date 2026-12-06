# NeuralWorld — Stage 03.2: Neural Network Evaluation Design

Версия: 1.0 (design-only).
Базовая контрольная точка: `9cb8fc3880b15d34436e29ea55a5cc1e75db7299`.
Ветка: `main`.

Статус: **design proposal на ревью**. Вычислительный механизм, API, Core,
CMake, Desktop и тесты в Stage 03.2 ещё не изменялись.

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
- `Neuron::output_q8_8` уже существует и инициализируется нулём — это
  естественное persistent-состояние recurrent evaluation.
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

    // Обнуляет только persistent outputs нейронов; topology, weights,
    // counters, revisions, generations и schema versions сохраняются.
    void reset_state() noexcept;
};
```

Добавить `NetworkError::InvalidInputValue`; при ошибке `NetworkResult.slot`
содержит индекс входного канала `0..39`.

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

Шаги:

1. Проверить все 40 входных значений.
2. Для всех активных Input neurons установить
   `output_q8_8 = inputs.values[channel]`.
   Input-каналы, для которых нет Input neuron, игнорируются.
3. Для каждого активного Hidden/Output neuron:
   `accum[slot] = bias_q8_8`.
4. Обойти активные synapses в ascending slot order:
   - disabled synapse пропустить;
   - source value:
     - Input neuron — текущий вход этого tick;
     - Hidden/Output — `output_q8_8` из предыдущего состояния;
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

- все Hidden/Output neurons используют `output_q8_8` предыдущего evaluation;
- входные нейроны используют текущий вход;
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
- `reset_state()` обнуляет outputs всех активных нейронов, сохраняя topology,
  weights, IDs, counters, revision, schema и generation history;
- разные `Network` полностью независимы: нет global/static state.

Пример self-loop:
Input → Output(slot0) с весом 256 и Output(0) → Output(0) с весом 128.
При входе 128: eval1 output=128; eval2 при входе 0 output=64; eval3=32.
Это детерминированная рекуррентная последовательность, а не скрытое состояние
вне сети.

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
| Input0→Output0 Identity, w=256, input=128 | output[0]=128 |
| Цепочка Input→Hidden ReLU w=256 →Output Identity w=128, input=128 | hidden=128, output=64 |
| Два Input→Output, значения 128 и −64, w=256 | output=64 |
| Input на два входа, w=1, оба входа 128 | output=2 (per-edge rounding) |
| Identity, bias=512, без входа | output=256 |
| ReLU, bias=−128 | output=0 |
| Weight positive/negative: input=256, w=256 и w=−128 | output=128 |
| Weight=1024, input=256 | q8_mul=1024, output clamp=256 |
| Hidden ReLU bias=512 | output=256 |
| Max reachable fan-in: 64×w=1024, input=256, bias=1024 | accum=66560, activation clamp=256 |
| Disabled synapse | edge ignored; output as if absent |
| Self-loop Input→Output w=256, self w=128 | outputs 128,64,32... deterministic |
| Cycle Output↔Hidden | no recursion; previous-output sequence deterministic |
| Repeated identical evaluation without state feedback | identical outputs |
| Two independent Networks same inputs | equal outputs; evaluating one does not change other |
| Input value 257 or −257 | `InvalidInputValue`, outputs/state unchanged |
| Input channel without Input neuron | ignored, no effect |
| Output channel without Output neuron | outputs value 0 |
| Reset state | outputs 0; topology/weights/IDs/counters/revision/generations unchanged |
| Invalid graph evaluation | documented precondition: `validate()` first; not evaluated in hot path |

Saturation of `q8_add_sat` is tested as arithmetic reference separate from valid
network bounds:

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

1. Оставлять ли `NeuralInputs`/`NeuralOutputs` в `neural_network.h` или выделить
   отдельный заголовок.
2. Нужно ли `evaluate` проверять `validate()` при каждом вызове или только
   документировать precondition (текущая рекомендация — precondition, O(N+E)).
3. Нужно ли `reset_state` обнулять outputs Input-нейронов или только
   Hidden/Output; рекомендация — все outputs.
4. Точная политика для отсутствующих Output channels (рекомендация — 0).
5. Нужно ли публиковать `q8_mul`/`q8_add_sat` для unit-тестов или держать их
   internal с test seam.
6. Когда добавлять `NeuralInputs`/`NeuralOutputs` schema version отдельно от
   Network schema versions.
7. Нужно ли учитывать disabled neuron (сейчас neurons не имеют disable flag;
   только synapses).
8. Порядок и формат будущего snapshot/output state hash (не Stage 03.2).
9. Точная стоимость evaluation на C6/S3 должна быть измерена в Stage 11.
