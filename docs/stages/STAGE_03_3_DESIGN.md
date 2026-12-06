# NeuralWorld — Stage 03.3: Sensor/Action Interface Design

Версия: 1.0 (design-only).
Базовая контрольная точка: `05ee0efffd6d80508ca3676e6cc12148a5b574fb`.
Ветка: `main`.

Статус: **design proposal на ревью**. Sensor encoding, action decoding и
NeuralController в Stage 03.3 ещё не реализованы.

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

- `terrain`: только `-1`, `0`, `1` являются контрактом `gather_sensors`.
  Неизвестное значение трактуется как Empty (`is_oob=0`, `is_soil=0`), без
  ошибки/недетерминизма.
- `neighbour_body`/`supported`: `!=0` → 256, иначе 0.
- Last intent: explicit switch; неизвестное enum-значение → None (безопасный
  fallback, но такой value не должен появляться из `Sensors`).
- Energy/health ratio:
  ```text
  if (max <= 0 || value <= 0) 0
  else if (value >= max) 256
  else min(256, (value*256 + max/2) / max)
  ```
  Вычисления через `int64_t`; результат в `[0,256]`. Ratios не являются
  биологическими константами.
- `body_x/body_y`, `age_ticks`, `alive` не кодируются в v1:
  - Controller не получает world dimensions для нормализации позиции;
  - возрастная нормализация не утверждена;
  - `decide` вызывается только для живых.
- Reserved channels 36–39 всегда 0. Будущие изменения требуют новой
  `input_schema_version`; нельзя переинтерпретировать старые сети.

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

1. Scan all 9 channels in ascending index.
2. Select strictly larger value; on equality keep the **lower channel index**.
   Thus tie between direction and None favors the lower-index direction.
3. If winner channel is 8 (None), or best value is below
   `kActionThresholdQ8_8 = 64`, return `MoveDir::None`.
4. Otherwise return the corresponding direction.
5. Negative/zero best value always gives None.
6. Missing Output neuron leaves channel 0; a network with no Output neurons
   therefore yields None.
7. Decoder does not mutate inputs, Network or Simulation; no error return.

`decode_action` uses only `NeuralOutputs` and fixed mapping; no heap/FP/RNG.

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

1. Empty/default Sensors → all 40 channels 0.
2. Terrain OOB per direction → `is_oob=256`, `is_soil=0`.
3. Terrain Soil per direction → `is_oob=0`, `is_soil=256`.
4. Terrain Empty → both 0.
5. Each neighbour_body direction → corresponding channel 256.
6. supported 0/1.
7. Last intent None and all 8 directions → exactly one correct channel 256.
8. Energy ratio 0, 50%, 100%, max0.
9. Health ratio boundaries.
10. Reserved channels 36–39 always 0.
11. Output pre-filled with nonzero → all 40 overwritten/defined.
12. Determinism: same Sensors twice → identical NeuralInputs.

### Action decoding tests

1. All channels 0 → None.
2. Each channel 0–7 at 256 → exact MoveDir.
3. Channel 8 at 256 → None.
4. Equal values → lower channel index.
5. Direction/None tie → lower-index direction.
6. Best value below threshold 64 → None.
7. Negative/zero outputs → None.
8. Multiple outputs, deterministic winner.
9. Repeated decode → identical ActionCommand.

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
4. 9-channel decoder is deterministic, thresholded and tie-defined.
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
