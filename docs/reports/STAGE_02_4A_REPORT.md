# Stage 02.4a — Sensors — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: только `Sensors` и `gather_sensors`. Контроллер (Stage 02.4b),
tick, движение, физиология-апдейты, смерть, RNG/шум не реализованы.

## 1. Файлы

Создано:
- `core/include/neuralworld/sensors.h`
- `core/src/sensors.cpp`
- `tests/test_sensors.cpp`
- `tests/world_test_access.h`
- `docs/architecture/SENSORS.md`
- `docs/reports/STAGE_02_4A_REPORT.md`

Изменено:
- `core/CMakeLists.txt` — `src/sensors.cpp`.
- `tests/CMakeLists.txt` — `test_sensors.cpp`.
- `tests/test_world.cpp` — использует общий `world_test_access.h`.
- `docs/architecture/TECHNICAL_BASELINE.md` — раздел 9.4.
- `docs/architecture/STAGE_02_ORGANISM_DESIGN.md` — статус 02.4a.
- `README.md` — статус/ссылки.

`world.h/.cpp`, `organism.h/.cpp`, `simulation.h/.cpp`, `body_id.h` не
изменялись в этом этапе. Незакоммиченные изменения Stage 02.1–02.3 сохранены.

## 2. Публичный API

```cpp
inline constexpr std::array<MoveDir, 8> kSensorDirections = {
    MoveDir::N, MoveDir::NE, MoveDir::E, MoveDir::SE,
    MoveDir::S, MoveDir::SW, MoveDir::W, MoveDir::NW,
};

struct Sensors {
    std::array<std::int8_t, 8> terrain{};
    std::array<std::uint8_t, 8> neighbour_body{};
    std::int32_t body_x = 0;
    std::int32_t body_y = 0;
    std::uint8_t supported = 0;
    MoveDir last_intent = MoveDir::None;
    Milli energy = 0, max_energy = 0;
    Milli health = 0, max_health = 0;
    std::uint64_t age_ticks = 0;
    std::uint8_t alive = 0;
};

bool gather_sensors(const World& world, const Organism& self, Sensors& out);
```

`sensors.h` forward-объявляет `World` и включает только `organism.h`;
`world.h` включается только в `sensors.cpp`.

## 3. Семантика

- 8 направлений в фиксированном порядке; числовые значения `MoveDir` как
  индексы не используются.
- Тело 3×3, top-left `(bx,by)`, центр `(bx+1,by+1)`, `probe=center+2*d`.
- `terrain`: OOB `-1`; `Soil` `1`; иначе `0` (тело оставляет клетку `Empty`).
- `neighbour_body`: `body_at(px,py)` с отличием `BodyId` по slot+generation;
  1 для чужого тела, 0 для self/OOB/пусто.
- `supported`: все три клетки `(bx,by+3)`,`(bx+1,by+3)`,`(bx+2,by+3)`
  `is_solid` (Soil/OOB); тела опорой не считаются.
- Внутренние поля: body_x/y, last_intent, energy/max, health/max, age, alive
  (0/1). Мёртвый организм допустим, `alive=0`.
- Ошибка: stale/invalid `BodyId` или тело не 3×3 → `false`, `out=Sensors{}`.
- Read-only: const World/Organism, без аллокаций, FP, RNG и мутаций.

## 4. Тесты

15 новых тестов `tests/test_sensors.cpp`; всего **134** теста.

- соответствие индексов и координат всем 8 направлениям (разные значения);
- диагональные пробы вне footprint;
- Soil/Empty/OOB;
- тело в пробе: terrain 0 + neighbour 1;
- чужое тело обнаруживается в каждом из 8 индексов;
- self не обнаруживается;
- support при трёх solid; при одной Empty — false;
- тело под организмом не даёт support;
- OOB под телом даёт support;
- внутренние показания (body/energy/max/health/max/age/alive/intent), включая
  мёртвого;
- stale BodyId и не-3×3 тело → false + Sensors{};
- неизменность `World::state_hash()` и `Simulation::state_hash()`;
- повторные вызовы идентичны; разный порядок организмов не влияет;
- две соседние spawned особи (seed 1, body (120,60)/(123,60)) видят друг друга.

Сравнение Sensors — поле за полем, без `memcmp`.

## 5. Валидация (фактические результаты)

1. GCC 15.2.0 Release: `cmake -S . -B build -G Ninja
   -DCMAKE_BUILD_TYPE=Release && cmake --build build` — 0 warnings/errors;
   `ctest --test-dir build` — 2/2; **134 tests passed**.
2. Clang 22.1.3 Release: 0 warnings/errors; CTest 2/2; 134 tests passed.
3. ASan+UBSan Debug: 0 warnings/errors; CTest 2/2; 134 tests passed; без
   находок.
4. ESP32-C6 compile-only: 7/7 Core sources OK, 0 warnings;
   `sensors.o` 2 400 B.
5. ESP32-S3 compile-only: 7/7 OK, 0 warnings; `sensors.o` 2 680 B.
6. GCC/Clang sensor determinism: одинаковый вывод для 3 spawned организмов,
   включая terrain/neighbour/supported/intent/phys и `Simulation::state_hash`
   `17778559600217850512`; `diff` пуст.

## 6. Ограничения и отклонения

- Жёсткая предпосылка 3×3; другие размеры отклоняются.
- `neighbour_body` — точечная проба, без идентичности/площади.
- Нет ambient environment, шума сенсоров и RNG; sensing строго noise-free.
- `body_at` сканирует до 64 body-слотов на каждую из 8 проб; детерминированно,
  без аллокаций; оптимизация не выполнялась.
- `last_intent` читает `Organism::intent`. Семантика утверждена в Stage 02.4b:
  intent — последняя команда, обработанная Move-фазой; Sense видит значение
  предыдущей Move-фазы (см. `CONTROLLER.md`).
- `gather_sensors` не интегрирован в Simulation/tick; Controller реализован
  отдельно в Stage 02.4b (без tick/движения).
- Общий test-only `WorldTestAccess` (`set_cell`/`set_generation`) вынесен в
  `tests/world_test_access.h`; production-код не менялся.
- Runtime MCU не проверялся (compile-only).

## 7. Подтверждения

- Stage 02.1–02.3 незакоммиченные изменения сохранены.
- Git history operations (commit/push/reset/rebase/stash/amend) не выполнялись.
- Stage 02.4b не начат.
