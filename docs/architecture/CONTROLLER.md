# NeuralWorld — Controller Interface (Stage 02.4b)

Версия: 1.0 (реализовано).
Документ описывает `ActionCommand`, абстрактный `Controller` и
test-only `ScriptedController`. Полный `Simulation::tick` реализован и
вызывает Controller; физиология/death/removal интегрированы. RNG/шум/нейросети
отсутствуют.

## 1. API

```cpp
// core/include/neuralworld/controller.h
struct ActionCommand {
    MoveDir move = MoveDir::None;
};

class Controller {
public:
    virtual ~Controller() = default;
    virtual ActionCommand decide(const Sensors& sensors,
                                 const Organism& self) const noexcept = 0;
};
```

- `ActionCommand` содержит только `MoveDir move`; по умолчанию `None`.
- `Controller` — абстрактный интерфейс; `decide` const `noexcept`, принимает
  read-only ссылки и возвращает `ActionCommand` по значению.
- `controller.h` не включает `world.h`/`simulation.h` (ни прямо, ни косвенно).
  Он включает `organism.h` (для `MoveDir`/`Organism`) и forward-объявляет
  `Sensors`.
- Контроллер не получает World/Simulation и не владеет сущностями.
  Simulation не хранит Controller; `tick(Controller&)` инъектирует его на
  каждый tick. Controller не входит в `state_hash`.
- Никаких аллокаций, FP, RNG, шума, глобального mutable-состояния.

## 2. Контракт

- Controller читает `Sensors` и `const Organism`, не менять их.
- Controller не меняет World/Simulation; возвращает только команду.
- `decide` не имеет доступа к mutable-состоянию симуляции.
- Все Sensors собираются до первого `decide`; все решения собираются до Move.
- Controller обязан быть детерминированным и не иметь скрытого состояния,
  влияющего на решения. Для replay нужны одинаковые Simulation/tuning,
  последовательность вызовов и одинаковый Controller.
- `noexcept`: исключения не пересекают границу tick; Simulation не ловит их.

## 3. Организм и intent (утверждённая семантика)

- `Organism::intent` — последняя movement-команда, обработанная Move-фазой.
- Move-фаза записывает команду **до** проверки успешности перемещения; даже
  заблокированное движение обновляет intent запрошенным направлением.
- `MoveDir::None` сбрасывает intent в `None`.
- Порядок тика: Sense → Decide → Move → Physiology → Death marking. Sense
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
- RNG/шум/нейросети не реализованы.
- Controller state не хэшируется и не откатывается Simulation; replay
  гарантируется только для детерминированного Controller.
- Controller хранит своё состояние (если нужно) независимо от Simulation;
  `ScriptedController` использует только `age_ticks`, без mutable cursor.
