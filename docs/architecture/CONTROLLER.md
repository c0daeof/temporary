# NeuralWorld — Controller Interface (Stage 02.4b)

Версия: 1.0 (реализовано).
Документ описывает `ActionCommand`, абстрактный `Controller` и
test-only `ScriptedController`. Tick, движение, физиология и нейросети не
реализованы.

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
                                 const Organism& self) const = 0;
};
```

- `ActionCommand` содержит только `MoveDir move`; по умолчанию `None`.
- `Controller` — абстрактный интерфейс; `decide` const, принимает read-only
  ссылки и возвращает `ActionCommand` по значению.
- `controller.h` не включает `world.h`/`simulation.h` (ни прямо, ни косвенно).
  Он включает `organism.h` (для `MoveDir`/`Organism`) и forward-объявляет
  `Sensors`.
- Контроллер не получает World/Simulation и не владеет сущностями.
  Simulation не хранит Controller; будущий `tick(Controller&)` инъектирует его.
- Никаких аллокаций, FP, RNG, шума, глобального mutable-состояния.

## 2. Контракт

- Controller читает `Sensors` и `const Organism`, не менять их.
- Controller не меняет World/Simulation; возвращает только команду.
- `decide` не имеет доступа к mutable-состоянию симуляции.
- В Stage 02.4b нет `tick`, движения и применения команд.

## 3. Организм и intent (утверждённая семантика)

- `Organism::intent` — последняя movement-команда, обработанная Move-фазой.
- Move-фаза записывает команду **до** проверки успешности перемещения; даже
  заблокированное движение обновляет intent запрошенным направлением.
- `MoveDir::None` сбрасывает intent в `None`.
- Порядок тика: Sense → Decide → Move → Physiology → Death marking. Sense
  выполняется до Decide/Move, поэтому `Sensors::last_intent` видит значение от
  предыдущей обработанной Move-фазы (при spawn — `None`).
- Death marking сбрасывает intent в `None` (согласно lifecycle design).

Stage 02.4b только читает `Organism::intent` в `gather_sensors`; движение и
обновление intent не реализованы.

## 4. ScriptedController (test-only)

`tests/scripted_controller.h`:

```cpp
template <std::size_t N>
class ScriptedController final : public Controller {
public:
    explicit constexpr ScriptedController(const std::array<MoveDir, N>& sequence);
    ActionCommand decide(const Sensors&, const Organism& self) const override;
};
```

- Не входит в `nw_core` и не является публичным production-заголовком.
- Нет динамической памяти, mutable-курсора и глобального состояния.
- Детерминированно выбирает `sequence[age_ticks % N]`.
- Не pseudo-intelligence/обучение; только воспроизведение заданной
  последовательности.

## 5. Ограничения

- Нет `Simulation::tick()`, Move-фазы, обновления `Organism::intent`,
  физиологии, смерти, RNG/шума.
- Контроллер не может быть протестирован в полном tick pipeline, пока он не
  реализован; проверяется контракт и read-only поведение.
- Controller хранит своё состояние (если нужно) независимо от Simulation;
  `ScriptedController` использует только `age_ticks`, без mutable cursor.
