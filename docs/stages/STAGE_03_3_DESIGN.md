# NeuralWorld — Stage 03.3: Sensor/Action Interface Design

Версия: 1.1 (design + Stage 03.3 implementation).
Базовая контрольная точка: `05ee0efffd6d80508ca3676e6cc12148a5b574fb`.
Ветка: `main`.

Статус: design утверждён; encoder/decoder реализованы в Core и ожидают review.
NeuralController и Simulation integration остаются будущими этапами.

## 1. Цель и предлагаемая граница этапа

Stage 03.3 должен связать готовый `Network::evaluate()` с уже существующими
Core-интерфейсами `Sensors` и `ActionCommand`, не включая сеть в Simulation.

Предлагаемый объём Stage 03.3:

1. Детерминированный `encode_sensors()`:
   `Sensors` → `NeuralInputs` (40 Q8.8 каналов).
2. Детерминированный `decode_action()`:
   `NeuralOutputs` (9 Q8.8 каналов) → `ActionCommand`.
3. Core-only тесты этих двух преобразований.

Намеренно **не входит**:

- `NeuralController`;
- начальная топология/seed сети;
- `NetworkFactory`/геном;
- вызовы из `Simulation`;
- изменение `Simulation::tick`, `Controller` или `ActionCommand`;
- snapshot/replay Controller state;
- обучение, память, мутации, генетика.

Причина разделения: encoder/decoder можно полностью протестировать без
genome/factory и без lifecycle Controller. `NeuralController` требует
утверждения initial topology/seed, а Simulation integration требует решения о
snapshot/state hash. Если объединить всё в 03.3, этап перестанет быть
независимо проверяемым и потребует преждевременных решений.

Предлагаемое продолжение:

- **03.4** — `NetworkFactory` (детерминированная начальная сеть) и
  `NeuralController` с fixed slots/generation/reset.
- **03.5** — явная интеграция `NeuralController` в Simulation/Desktop,
  snapshot/replay policy и первое реальное поведение организмов.

## 2. Аудит фактического состояния

### 2.1 Sensors

`Sensors` (`core/include/neuralworld/sensors.h`) содержит:

- `terrain[8]` (`-1` OOB, `0` Empty, `1` Soil) в порядке N,NE,E,SE,S,SW,W,NW;
- `neighbour_body[8]` (`0/1`) в том же порядке;
- `supported` (`0/1`);
- `last_intent` (`MoveDir` от предыдущей Move-фазы);
- `energy`, `max_energy`, `health`, `max_health` (`Milli`);
- `age_ticks`, `alive`, `body_x`, `body_y`.

`gather_sensors` уже чистый, read-only, без heap/FP/RNG; это подходящий
источник encoder-а.

### 2.2 ActionCommand и Controller

- `ActionCommand` содержит только `MoveDir move`.
- `Controller::decide(const Sensors&, const Organism&) const noexcept` —
  существующий интерфейс.
- `Simulation::tick(Controller&)` вызывает `decide` для каждого живого
  организма в ascending slot order.
- Simulation не хранит Controller и не включает его state в state hash.

### 2.3 Network evaluation

- `Network::evaluate(const NeuralInputs&, NeuralOutputs&) noexcept`
  реализован в Stage 03.2.
- Входы читаются из 40 каналов; выходы — 9 каналов.
- Input source не persistent; Hidden/Output source previous output.
- Ошибки входов атомарны; invalid input не меняет state/outputs.
- `reset_state()` обнуляет Hidden/Output outputs.
- Network size не меняется; evaluation temp 384 B.

Stage 03.3 должен использовать эти API, не дублировать evaluation.

## 3. Sensor encoding

### 3.1 API

```cpp
// core/include/neuralworld/neural_io.h
void encode_sensors(const Sensors& sensors, NeuralInputs& out) noexcept;
```

- `out` сначала полностью обнуляется.
- Все 40 каналов получают определённое значение; reserved — 0.
- Функция не использует heap, FP, RNG или глобальное состояние.
- `Sensors` уже валиден после `gather_sensors`; функция не делает I/O.

### 3.2 Channel schema v1 (40 channels)

| Индекс | Источник | Кодирование Q8.8 |
|---:|---|---|
| 0–7 | `terrain[d] == -1` | 256, иначе 0 |
| 8–15 | `terrain[d] == 1` | 256, иначе 0 |
| 16–23 | `neighbour_body[d] != 0` | 256, иначе 0 |
| 24 | `supported != 0` | 256, иначе 0 |
| 25 | `last_intent == None` | 256, иначе 0 |
| 26–33 | `last_intent == N..NW` | one-hot 256 |
| 34 | `energy / max_energy` | 0..256 |
| 35 | `health / max_health` | 0..256 |
| 36–37 | body position | reserved, 0 |
| 38 | age | reserved, 0 |
| 39 | future/proprioception | reserved, 0 |

Направления 0–7 соответствуют `kSensorDirections` N,NE,E,SE,S,SW,W,NW.
Для последнего intent one-hot каналы:

| Значение | Канал |
|---|---:|
| None | 25 |
| N | 26 |
| NE | 27 |
| E | 28 |
| SE | 29 |
| S | 30 |
| SW | 31 |
| W | 32 |
| NW | 33 |

Categorical encoding не использует ordinal-значения: terrain представлен
двумя бинарными каналами `is_oob`/`is_soil`; neighbour_body — бинарным;
last_intent — one-hot.

### 3.3 Exact normalization

`encode_sensors` имеет публичный API, поэтому обязан безопасно и
детерминированно обрабатывать любой объект `Sensors`, а не только результат
`gather_sensors`:

- `terrain`: `-1` → OOB; `0` → Empty; `1` → Soil; любое другое значение →
  Empty (`is_oob=0`, `is_soil=0`).
- `neighbour_body`: `0` → 0; любое ненулевое (включая отрицательное/больше 1)
  → 256.
- `supported`: `0` → 0; любое ненулевое → 256.
- `last_intent`: None и N..NW — one-hot; неизвестное enum-значение → None.
- Energy/health ratio для неотрицательных `value`/`max`:
  ```text
  if (max <= 0 || value <= 0) result = 0
  else if (value >= max) result = 256
  else result = min(256, (value * 256 + max / 2) / max)
  ```
  Все промежуточные значения — `int64_t`; деление целочисленное; дробная
  половина округляется вверх; итог ограничен `[0,256]`. При `Milli` максимум
  `value*256 = 256,000,000`, поэтому int64 безопасен с большим запасом.

  Reference vectors (max = 1000):

  | value | результат |
  |---:|---:|
  | 0 | 0 |
  | 250 | 64 |
  | 500 | 128 |
  | 750 | 192 |
  | 1000 | 256 |
  | 2 (чуть выше половины 0/1) | 1 |
  | value > max (1200) | 256 |
  | max = 0 | 0 |
  | value = 0 | 0 |
  | value < 0 или max < 0 | 0 |
- Неотрицательность проверяется до формулы; отрицательные `value`/`max`
  дают 0.
- `body_x/body_y`, `age_ticks`, `alive` не кодируются в v1:
  - Controller не получает world dimensions для нормализации позиции;
  - возрастная нормализация не утверждена;
  - `decide` вызывается только для живых.
- Reserved channels 36–39 всегда 0. Будущие изменения требуют новой
  `input_schema_version`; нельзя переинтерпретировать старые сети.
- `out` полностью перезаписывается: сначала `out = NeuralInputs{}`, затем
  заполняются все 40 каналов. Все итоговые значения гарантированно находятся
  в `[0,256]`; error return не вводится.

### 3.4 Determinism/resource requirements

- `NeuralInputs` заполняется нулями, затем все обязательные каналы.
- Нет uninitialized полей; reserved явно 0.
- Нет heap/FP/RNG.
- Complexity O(40), stack O(1) кроме caller-owned `NeuralInputs`.
- `SensorEncoder` не меняет `Sensors`, Network, Simulation.

## 4. Action decoding

### 4.1 API

```cpp
// core/include/neuralworld/neural_io.h
ActionCommand decode_action(const NeuralOutputs& outputs) noexcept;
```

`ActionCommand` пока содержит только `MoveDir move`; новых действий не
вводится.

### 4.2 Output channels

| Channel | Действие |
|---:|---|
| 0 | N |
| 1 | NE |
| 2 | E |
| 3 | SE |
| 4 | S |
| 5 | SW |
| 6 | W |
| 7 | NW |
| 8 | None/rest |

### 4.3 Exact decoder

No activity threshold is introduced in the first Stage 03.3 design. A weak but
positive signal remains meaningful.

1. Scan all 9 channels and find the maximum value.
2. Count how many channels have exactly that maximum.
3. If maximum ≤ 0, return `MoveDir::None`.
4. If the maximum is shared by two or more channels, return `MoveDir::None`.
5. If the unique maximum is channel 8 (None/rest), return `MoveDir::None`.
6. If the unique maximum is channel 0–7, return the corresponding direction.
7. Missing Output neuron leaves channel 0; a network with no Output neurons
   therefore yields None.
8. Decoder does not mutate inputs, Network or Simulation; no error return.

Consequences:

- a unique positive value of 1 still selects its direction;
- a unique value of 63 still selects its direction;
- direction/direction ties return None;
- direction/None ties return None;
- a unique maximum on None returns None;
- all-zero and all-negative outputs return None;
- equal inputs always produce equal actions; no RNG or hidden state.

`decode_action` uses only `NeuralOutputs` and fixed mapping; no heap/FP/RNG.

Pseudo-code:

```cpp
NeuralValue best = outputs.values[0];
std::uint8_t best_channel = 0;
std::uint8_t best_count = 1;
for (std::uint8_t channel = 1; channel < 9; ++channel) {
    if (outputs.values[channel] > best) {
        best = outputs.values[channel];
        best_channel = channel;
        best_count = 1;
    } else if (outputs.values[channel] == best) {
        ++best_count;
    }
}
if (best <= 0 || best_count != 1 || best_channel == 8) {
    return ActionCommand{MoveDir::None};
}
return ActionCommand{move_for_channel(best_channel)};
```

## 5. NeuralController — design only, deferred

Stage 03.3 only defines the interface that 03.4 will implement. No code changes
in this stage.

Proposed shape:

```cpp
struct NetworkSlot {
    Network network;
    OrganismId organism{}; // slot + generation
    bool bound = false;
};

class NeuralController final : public Controller {
public:
    NeuralController(NetworkFactory factory, std::uint64_t seed);
    void reset();
    ActionCommand decide(const Sensors&, const Organism&) const noexcept override;
    bool state_hash(std::uint64_t& out) const; // future
private:
    std::uint64_t seed_;
    NetworkFactory factory_;
    mutable std::array<NetworkSlot, kMaxOrganisms> slots_{};
};
```

Lifecycle:

- one NetworkSlot per organism slot; key includes generation;
- first decide creates/binds network via factory;
- generation mismatch recreates network;
- dead/removed organism leaves idle slot;
- `reset()` clears all bindings and network state;
- `decide` is const, state updates through `mutable slots_`; no Simulation
  mutation;
- Controller state is not currently part of `Simulation::state_hash()`;
- `NetworkFactory`/initial topology, genome seed and snapshot policy are
  explicitly deferred to 03.4/03.5.

`decode_action` and `encode_sensors` will be called inside `NeuralController`
in 03.4, not in Stage 03.3.

## 6. Simulation integration — deferred

No Simulation changes in Stage 03.3.

Future integration (03.5):

1. `Simulation` continues to gather Sensors in Sense phase.
2. An injected `NeuralController` receives them through `decide`.
3. `decode_action` returns only `ActionCommand`.
4. Existing Move/Physiology logic remains the sole source of physical effects.
5. Controller remains external to Simulation; no new Simulation API.
6. Simulation state hash stays unchanged until a separate snapshot/hash
   decision includes Controller state.
7. Replay/snapshot must coordinate Simulation and Controller reset/state;
   caller reset contract remains.

No physics or biology changes are allowed; only the source of the decision can
change when integration is approved.

## 7. Memory and complexity

Encoder:

- caller-owned `NeuralInputs` = 80 B;
- stack scalar temporaries only;
- O(40).

Decoder:

- reads 9×2 = 18 B `NeuralOutputs`;
- returns `ActionCommand` (MoveDir byte plus padding);
- O(9).

Neither path uses heap, dynamic containers, floating point, RNG, OS, SDL or
ImGui. Network evaluation remains the Stage 03.2 384 B temp path.

## 8. Test plan

### Sensor encoding tests

1. Default Sensors (`last_intent=None`) → only channel 25 is 256; all other
   channels are 0.
2. Terrain OOB per direction → `is_oob=256`, `is_soil=0`.
3. Terrain Soil per direction → `is_oob=0`, `is_soil=256`.
4. Terrain Empty → both 0.
5. Each neighbour_body direction → corresponding channel 256.
6. supported 0/1.
7. Last intent None and all 8 directions → exactly one correct channel 256.
8. Energy ratio vectors: 0%, 25%, 50%, 75%, 100%, value just above a half
   between integer results, max0, value0, value>max, negative value/max.
9. Exact ratio formula `(value*256 + max/2)/max` with int64 and half-up
   rounding; clamped to 256.
10. Health ratio same vectors/boundaries.
11. Terrain unknown value → Empty; neighbour/supported nonzero → 256; unknown
    last_intent → None.
12. Reserved channels 36–39 always 0; all 40 outputs in `[0,256]`.
13. Output pre-filled with nonzero → all 40 overwritten/defined.
14. Determinism: same Sensors twice → identical NeuralInputs.

### Action decoding tests

1. All channels 0 → None.
2. All channels negative → None.
3. Each channel 0–7 at 256 → exact MoveDir.
4. Unique positive value 1 on a direction → that direction.
5. Unique positive value 63 on a direction → that direction.
6. Channel 8 unique maximum 256 → None.
7. Two directions share maximum → None.
8. Direction and None share maximum → None.
9. Three channels share maximum → None.
10. Unique maximum direction → corresponding direction.
11. Multiple outputs with unique winner → deterministic winner.
12. Repeated decode → identical ActionCommand.

### Integration boundary tests

- No new action types.
- Encoder/decoder do not mutate Sensors/Network.
- No heap/FP symbols in new object.
- All Core tests and Desktop-enabled tests still pass.

## 9. Files planned for implementation

- `core/include/neuralworld/neural_io.h` (new)
- `core/src/neural_io.cpp` (new)
- `tests/test_neural_io.cpp` (new)
- `tests/CMakeLists.txt` (register test file)
- `core/CMakeLists.txt` (new source)
- `docs/stages/STAGE_03_3_DESIGN.md` (this document)

No Simulation, Controller, organism, Desktop or dependency changes in 03.3.

## 10. Acceptance criteria

Stage 03.3 accepted when:

1. 40-channel encoder exactly matches schema v1.
2. All reserved channels deterministic zero.
3. Ratios use integer arithmetic and bounded Q8.8.
4. 9-channel decoder is deterministic, has no activity threshold, and rejects
   all ties/None maxima.
5. No new action types.
6. Encoder/decoder have no heap/FP/RNG/OS/Desktop dependency.
7. Core and Desktop-enabled tests pass.
8. `git diff --check` passes.
9. NeuralController/Simulation integration remains untouched and explicitly
   deferred.

## 11. Deferred decisions

- Initial network topology, seed and `NetworkFactory` (03.4).
- NeuralController slot lifecycle implementation (03.4).
- Simulation injection and actual organism behaviour (03.5).
- Controller state hash, snapshot/replay and reset coordination (03.4/03.5).
- Body position/age/proprioception channels and schema v2.
- Sensor noise and future sensory expansion.
- Learning, memory, genetic mutations and crossover.

## 12. Stage 03.3 implementation status

Реализация выполнена в Core, без Simulation/Controller/Desktop integration.

### 12.1 Files

- `core/include/neuralworld/neural_io.h` — публичные `encode_sensors` и
  `decode_action`.
- `core/src/neural_io.cpp` — 40-канальный encoder, Q8.8 ratio и 9-канальный
  decoder.
- `tests/test_neural_io.cpp` — 14 Core-only tests.
- `core/CMakeLists.txt` — `src/neural_io.cpp` добавлен в `nw_core`.
- `tests/CMakeLists.txt` — `test_neural_io.cpp` добавлен в `nw_tests`.

### 12.2 Implemented semantics

- `encode_sensors` сначала полностью перезаписывает `out = NeuralInputs{}`.
- Terrain `-1`/`1` кодируются раздельными каналами `is_oob`/`is_soil`;
  неизвестные значения дают оба нуля.
- `neighbour_body != 0` и `supported != 0` дают 256.
- `last_intent` кодируется one-hot; None и неизвестное enum-значение дают
  канал 25.
- Energy/health ratio использует int64 формулу
  `(value * 256 + max / 2) / max` с half-up rounding и clamp `[0,256]`.
- Reserved каналы 36–39 всегда 0.
- `decode_action` выбирает единственный строгий положительный максимум;
  all-zero/all-negative, любые ties и уникальный максимум на канале 8 дают
  `MoveDir::None`. Threshold не используется.
- Обе функции `noexcept`, не мутируют входы и не используют heap/FP/RNG.

### 12.3 Verification

- Native Core CTest: 2/2 passed.
- Full unit suite: **290 tests passed** (276 prior + 14 neural_io).
- Desktop-enabled CTest: 3/3 passed.
- Windows x64 MinGW cross-build: successful.
- No heap/FP/OS/SDL/ImGui symbols in `neural_io.cpp.o`.
- `git diff --check` passed.
- No distribution package was created.

### 12.4 Remaining limitations

- `NeuralController`, `NetworkFactory` и initial topology не реализованы.
- Simulation/Desktop integration и Controller state hash/snapshot отложены.
- Body position, age и proprioception остаются reserved (schema v1).
