# Stage 02.5b — Movement Phase — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: private `Simulation::move_phase`. Публичный tick, Sense/Decide,
Controller invocation, физиология, смерть/removal, RNG/шум и нейросети не
реализованы.

## 1. Файлы

Создано:
- `tests/simulation_test_access.h`
- `tests/test_movement.cpp`
- `docs/architecture/MOVEMENT.md`
- `docs/reports/STAGE_02_5B_REPORT.md`

Изменено:
- `core/include/neuralworld/simulation.h` — `controller.h`, private `move_phase`.
- `core/src/simulation.cpp` — validation/apply pass, direction mapping.
- `tests/test_simulation.cpp` — общий `SimulationTestAccess`.
- `tests/CMakeLists.txt` — `test_movement.cpp`.
- `docs/architecture/STAGE_02_ORGANISM_DESIGN.md` — статус 02.5b.
- `docs/architecture/SIMULATION.md` — movement helper, актуальный scope.
- `docs/architecture/TECHNICAL_BASELINE.md` — раздел 9.6.
- `README.md` — статус/ссылки.

`World`, `Organism`, `Controller` production-поведение не менялись. Публичный
`Simulation::tick()` не добавлялся.

## 2. Private API и staging

```cpp
// simulation.h, private
Status move_phase(
    const std::array<ActionCommand, nw::kMaxOrganisms>& commands,
    const std::array<std::uint8_t, nw::kMaxOrganisms>& present);
```

- Индекс — organism slot; 32 fixed arrays, без динамики.
- `present` глобально проверяется на 0/1.
- Active living обязан иметь `present == 1`; отсутствие — `InvalidArgument`.
- Inactive/dead игнорируются полностью (command/BodyId не валидируются).
- Controller не вызывается и не хранится.

## 3. Validation/apply

Validation (без мутаций): initialized Simulation; present 0/1; для active
living — decision present, MoveDir через explicit switch, `OrganismId`
соответствует slot/generation, `World::body` валиден, тело 3×3. Любая ошибка,
включая поздний слот, → `InvalidArgument` до первого intent/move.

Apply (ascending slot): `intent = command` до попытки; None без движения;
candidate по направлению; `can_place_body`; blocked — штатный исход; иначе
`World::move_body` (с stabilization). Неожиданный Status после preflight —
invariant violation, без rollback.

Никаких energy cost/возраста/physiology/death/removal.

## 4. Конфликты (фактические результаты)

- **Пересекающиеся destinations:** A slot0 `(5,5)` S → `(5,6)`; B slot1
  `(5,9)` N заблокирован A (target y8..10 пересекает A y6..8). A двигается,
  B остаётся; intents S/N.
- **Blocked не резервирует:** A `(5,5)` N заблокирован Soil `(5,4)`; B `(6,1)`
  S успешно идёт в `(6,2)`, хотя его target пересекает предложенный A
  destination. Intents N/S.
- **Swap:** A `(5,5)` E и B `(8,5)` W — оба blocked; позиции неизменны,
  intents E/W.
- **Following vacated edge:** A slot0 `(8,5)` E → `(9,5)`; B slot1 `(5,5)` E →
  `(6,5)` использует освобождённую колонку 8, не пересекая A new.
- **Moved-footprint overlap:** target, пересекающий новое положение A,
  блокируется (B остаётся `(5,9)`, intent N).
- **Soil/bounds/body:** blocked; intent обновлён; позиция неизменна.
- **Diagonal:** final footprint valid → успех даже при блокирующей клетке на
  «swept» E-пути; final invalid → blocked.
- **None:** intent None; позиция/World hash неизменны.
- **Invalid MoveDir / missing decision / stale BodyId / invalid present:**
  `InvalidArgument`, без мутаций; invalid в позднем слоте не даёт раннему
  измениться.
- **Dead:** с invalid command и stale BodyId полностью пропускается; intent,
  body и hashes неизменны.

## 5. Soil stabilization integration

Fixture `(16×16, seed 1)`:
- A slot0 `(5,5)`, B slot1 `(2,5)`, Soil `(5,4)`, стабильная Soil-колонка
  `(5,8)..(5,15)`.
- A E → `(6,5)`; после stabilization Soil падает: `(5,4)` Empty, `(5,7)` Soil.
- B E → `(3,5)` должен включать `(5,7)` и блокируется Soil.
- Проверено: A `(6,5)`, B `(2,5)`, intents E/E, `(5,4)` Empty, `(5,7)` Soil;
  два идентичных прогона дают одинаковые World/Simulation hashes.
- Тест прошёл без изменения production physics.

## 6. Hashes/determinism

- Успешный move меняет World+Simulation hash.
- Blocked меняет только Simulation hash (intent), World hash неизменен.
- None при ненулевом intent меняет только Simulation hash.
- Invalid/stale/missing/presence — оба hash неизменны.
- Идентичные sim/commands дают одинаковые positions/intents/hashes; порядок
  assignment команд не влияет (обработка по slot).
- GCC/Clang movement determinism: identical output:
  ```
  ok=1
  slot0 pos=5,6 intent=5
  slot1 pos=5,9 intent=1
  world_hash=6482068740745434523 sim_hash=17699421182769528270
  ```

## 7. Валидация (фактические результаты)

- GCC 15.2.0 Release: 0 warnings/errors; CTest 2/2; **163 tests passed**
  (20 новых movement tests).
- Clang 22.1.3 Release: 0 warnings/errors; CTest 2/2; 163 tests passed.
- ASan+UBSan Debug: 0 warnings/errors; CTest 2/2; 163 tests passed; без находок.
- ESP32-C6 compile-only: 7/7 Core sources OK, 0 warnings;
  `simulation.o` 14 164 B.
- ESP32-S3 compile-only: 7/7 OK, 0 warnings; `simulation.o` 15 328 B.
- GCC/Clang movement determinism: `diff` пуст.

## 8. Allocation/MCU

- `commands`/`present` — fixed `std::array` по 32; движение не использует
  динамические контейнеры/FP/RNG/timestamps/unordered/pointer-order.
- Normal success/blocked путь не аллоцирует. `Status::error` использует
  `std::string` и может аллоцировать только на invalid/invariant путях.
- Runtime allocation counter не добавлялся; проверка структурная.
- Full-map `stabilize` после каждого успешного move (до 32 за фазу);
  детерминированно, стоимость не оптимизировалась. Runtime MCU/RAM не измерялся.

## 9. Отклонения/ограничения

- Литеральный тест «занять точный старый footprint тела, сдвинувшегося на одну
  клетку» геометрически невозможен для валидных непересекающихся 3×3 тел: любая
  стартовая позиция второго тела у старого footprint перекрывает первое до/после
  move. Реализован ближайший валидный сценарий: target, пересекающий новое
  положение, блокируется. Это задокументировано в `MOVEMENT.md`.
- Нет публичного tick/Sense/Decide/Controller invocation/physiology/death/removal.
- Нет движения-энергозатрат, возраста, RNG/шума.
- Test-only `SimulationTestAccess` вынесен в общий header; friend существовал,
  production API не менялся.
- MCU validation compile-only.

## 10–11. Подтверждения

- Stage 02.1–02.4b незакоммиченные изменения сохранены.
- Git history operations (commit/push/reset/rebase/stash/amend) не выполнялись.
- Stage 02.5b завершён; tick и физиология не начаты.
