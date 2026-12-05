# Stage 02.4b — Controller Interface — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: только `ActionCommand`, абстрактный `Controller`, test-only
`ScriptedController`, тесты и документация. Tick/движение/физиология/нейросети
не реализованы.

## 1. Файлы

Создано:
- `core/include/neuralworld/controller.h`
- `tests/scripted_controller.h` (test-only)
- `tests/test_controller.cpp`
- `docs/architecture/CONTROLLER.md`
- `docs/reports/STAGE_02_4B_REPORT.md`

Изменено:
- `tests/CMakeLists.txt` — `test_controller.cpp`.
- `docs/architecture/STAGE_02_ORGANISM_DESIGN.md` — статус 02.4b и intent
  semantics.
- `docs/architecture/SENSORS.md` — intent precision и pointer precision.
- `docs/architecture/ORGANISM_PHYSIOLOGY.md` — intent semantics.
- `docs/architecture/TECHNICAL_BASELINE.md` — раздел 9.5.
- `docs/reports/STAGE_02_4A_REPORT.md` — убрана устаревшая формулировка.
- `README.md` — статус/ссылки.

`core/CMakeLists.txt` не менялся: `controller.h` header-only. Production .cpp
(World/Organism/Simulation) не менялись.

## 2. Публичный API

```cpp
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

- `controller.h` включает только `organism.h` (для `MoveDir`/`Organism`) и
  forward-объявляет `Sensors`; `world.h`/`simulation.h` отсутствуют прямо и
  косвенно.
- `decide` const, принимает read-only ссылки, возвращает значение.
- Нет World/Simulation access; Simulation не хранит Controller; нет tick.

## 3. ScriptedController (test-only)

`tests/scripted_controller.h`: шаблон `nw::test::ScriptedController<N>`.
- Хранит `std::array<MoveDir,N>`; без динамической памяти, mutable cursor и
  глобального состояния.
- `decide` детерминированно возвращает `sequence[age_ticks % N]`.
- Не входит в `nw_core`/production headers; не pseudo-intelligence/обучение.

## 4. Тесты

9 новых тестов `tests/test_controller.cpp`; всего **143** теста.

Покрыто:
- `ActionCommand` default `None` и все 9 значений `MoveDir`.
- `static_assert`: `Controller` abstract; точная сигнатура
  `ActionCommand (const Sensors&, const Organism&) const`.
- вызов через `Controller&`; concrete derived controller.
- ScriptedController: ожидаемая последовательность и wrap по `age_ticks`.
- повторные идентичные входы → идентичные команды.
- `decide` не меняет Organism/Sensors (сравнение поле за полем).
- вызов с данными Simulation не меняет `Simulation::state_hash()` и
  `World::state_hash()`, Organism/Sensors неизменны.

## 5. Валидация (фактические результаты)

1. GCC 15.2.0 Release: 0 warnings/errors; CTest 2/2; **143 tests passed**.
2. Clang 22.1.3 Release: 0 warnings/errors; CTest 2/2; 143 tests passed.
3. ASan+UBSan Debug: 0 warnings/errors; CTest 2/2; 143 tests passed; без
   находок.
4. ESP32-C6 compile-only: 7/7 Core sources OK, 0 warnings; `controller.h`
   compile-only TU OK (836 B).
5. ESP32-S3 compile-only: 7/7 OK, 0 warnings; `controller.h` compile-only TU OK
   (724 B).
6. `controller.h` include graph: только `organism.h` (→ body_id/milli/
   physiology_tuning/status); `world.h`/`simulation.h` отсутствуют.

## 6. Документационные исправления

- Утверждена семантика `Organism::intent`: последняя команда Move-фазы;
  записывается до проверки успеха; blocked movement обновляет; `None`
  сбрасывает; Sense видит предыдущее значение; death marking сбрасывает `None`.
  Устаревшая формулировка «семантика не зафиксирована» удалена.
- `SENSORS.md`: уточнено, что `Sensors` не хранит указатели и не зависит от
  адресов; внутри `gather_sensors` временно используется `const Body*` из
  `World::body()`, но он не сохраняется. Поведение сенсоров не менялось.

## 7. Ограничения/отклонения

- Нет `Simulation::tick()`, Move-фазы, обновления `Organism::intent`,
  физиологии, смерти, RNG/шума.
- `controller.h` header-only; в `nw_core` нет отдельного .cpp. Для ESP
  проверен отдельный compile-only TU.
- `ScriptedController` — test-only header; не публичный API.
- Runtime MCU не проверялся (compile-only).
- Никаких Git history operations не выполнялось; Stage 02.1–02.4a
  незакоммиченные изменения сохранены.
