# NeuralWorld — Controller Interface (Stage 02.4b + Stage 04.3/04.4 extension)

Версия: 1.2 (Stage 04.4 Pickup/Drop semantics).
Документ описывает `ActionCommand`, абстрактный `Controller`, test-only
`ScriptedController`, а также фактический runtime `NeuralController`/`Network`.
Полный `Simulation::tick` вызывает Controller; физиология/death/removal
интегрированы. RNG/шум отсутствуют.

## 0.1 Stage 04.3 extension

```cpp
enum class ActionKind : std::uint8_t {
    Move = 0, Eat = 1, Pickup = 2, Drop = 3, Rest = 4,
};

struct ActionCommand {
    MoveDir move = MoveDir::None;
    ActionKind action = ActionKind::Move;
};
```

Stage 04.4 executes Move, Eat, Pickup and Drop. Rest remains a valid decoded
command but a safe no-op. All ActionKind/MoveDir values are validated after
Decide and before the first mutation. Pickup/Drop target semantics:

- Pickup: ground item at the direction probe cell; requires a free Inventory
  slot and enough `base_carry_mass`; the same ItemId/ItemValue becomes carried.
- Drop: first occupied Inventory slot (ascending index) is placed into the
  direction probe cell if it is in bounds, Empty, and free of Soil, bodies and
  other ground items; the same ItemId/ItemValue becomes ground.
- Failed/invalid target, missing item, full inventory or overload are normal
  no-ops and do not incur action cost.

See `STAGE_04_DESIGN.md` §4.3/§4.5/§5 and `STAGE_04_4.md`.

## 1. API

```cpp
// core/include/neuralworld/controller.h
struct ActionCommand {
    MoveDir move = MoveDir::None;
    ActionKind action = ActionKind::Move;
};

class Controller {
public:
    virtual ~Controller() = default;
    virtual ActionCommand decide(const Sensors& sensors,
                                 const Organism& self) const noexcept = 0;
};
```

- `ActionCommand` содержит `MoveDir move` (по умолчанию `None`) и
  `ActionKind action` (по умолчанию `Move`).
- `Controller` — абстрактный интерфейс; `decide` const `noexcept`, принимает
  read-only ссылки и возвращает `ActionCommand` по значению.
- `controller.h` не включает `world.h`/`simulation.h` (ни прямо, ни косвенно).
  Он включает `organism.h` (для `MoveDir`/`Organism`) и forward-объявляет
  `Sensors`.
- Базовый Controller не получает World/Simulation и не владеет сущностями.
  Simulation не хранит Controller; `tick(Controller&)` инъектирует его на
  каждый tick. Состояние базового Controller не входит в
  `Simulation::state_hash` и не управляется Simulation.
- `NeuralController` — конкретный Controller с собственным persistent
  состоянием сетей. Его сети сохраняются между ticks и входят в
  `NeuralController::state_hash()`, `SimulationSession::controller_hash()` и
  `SimulationSession::state_hash()`.
- Никаких динамических аллокаций, FP, RNG, шума или глобального mutable
  состояния; конкретный Controller может иметь собственное детерминированное
  внутреннее состояние.

## 2. Контракт

- Controller читает `Sensors` и `const Organism`, не менять их.
- Controller не меняет World/Simulation; возвращает только команду.
- `decide` не имеет доступа к mutable-состоянию симуляции.
- Все Sensors собираются до первого `decide`; все решения собираются до Move.
- Конкретный Controller может иметь внутреннее состояние. Его поведение
  должно быть детерминированным при одинаковом начальном состоянии Controller
  и одинаковой последовательности вызовов; wall-clock, host randomness и
  адресная зависимость запрещены.
- Состояние `NeuralController` (сети, bindings, recurrent outputs)
  сохраняется между ticks и учитывается в hash. Состояние произвольного
  базового Controller не входит в Simulation state_hash, поэтому replay
  требует эквивалентного начального состояния этого Controller.
- Для replay нужны одинаковые Simulation/tuning, последовательность вызовов и
  одинаковый Controller.
- `noexcept`: исключения не пересекают границу tick; Simulation не ловит их.

## 3. Организм и intent (утверждённая семантика)

- `Organism::intent` — последняя movement-команда, обработанная Move-фазой.
- Move-фаза применяет intent только для `ActionKind::Move` и записывает
  команду **до** проверки успешности перемещения; даже заблокированное
  движение обновляет intent запрошенным направлением. Eat/Pickup/Drop/Rest
  не двигают организм и не обновляют intent.
- `MoveDir::None` сбрасывает intent в `None`.
- Порядок тика: Sense → Decide → ActionCommand validation → Move (только
  ActionKind::Move) → Interaction → Physiology → Death marking. Sense
  выполняется до Decide/Move, поэтому `Sensors::last_intent` видит значение от
  предыдущей обработанной Move-фазы (при spawn — `None`).
- Death marking сбрасывает intent в `None` (согласно lifecycle design).

`gather_sensors` читает `Organism::intent`; Move-фаза полного
`Simulation::tick()` (Stage 02.6d) обновляет intent, включая blocked moves, а
death marking сбрасывает его в `None`.

## 4. ScriptedController (test-only)

`tests/scripted_controller.h`:

```cpp
template <std::size_t N>
class ScriptedController final : public Controller {
public:
    explicit constexpr ScriptedController(const std::array<MoveDir, N>& sequence);
    ActionCommand decide(const Sensors&, const Organism& self) const
        noexcept override;
};
```

- Не входит в `nw_core` и не является публичным production-заголовком.
- Нет динамической памяти, mutable-курсора и глобального состояния.
- Детерминированно выбирает `sequence[age_ticks % N]`.
- Не pseudo-intelligence/обучение; только воспроизведение заданной
  последовательности.
- Реализация `noexcept`.

## 5. Ограничения

- Полный tick и Move-фаза реализованы; Controller вызывается из Tick.
- `NeuralController`/`Network` runtime реализованы; текущий default factory
  создаёт schema 3 (80 input / 14 output / 94 neurons, без synapses).
  Historical schema 2 default (64/14/78, также без synapses) сохранён.
- `Network::validate` принимает schema 1 (legacy 40/9), schema 2 (64/14) и
  schema 3 (80/14). `NeuralController` исполняет schema 2 и schema 3; schema 1
  допустима только как legacy/canonical empty/test fixture и не является
  активным Bound controller в runtime.
- Default factory не добавляет synapses, поэтому без custom/test network
  стандартный neural path не производит действий; это ограничение, а не
  inference-driven behavior.
- Snapshot v3 CONTROLLER section (148384 B) и `state_hash_v3` реализованы в
  Phase 1.2.4.5; см. `docs/stages/STAGE_05_DESIGN.md` §8.3.5/§23 и
  `evidence/stage-05-b/phase-1.2.4.5/`.
- RNG/шум не реализованы.
- Generic Controller state не хэшируется и не откатывается Simulation;
  `NeuralController` state входит в session/controller hash. Replay
  гарантируется только для детерминированного Controller.
- Controller хранит своё состояние (если нужно) независимо от Simulation;
  `ScriptedController` использует только `age_ticks`, без mutable cursor.
