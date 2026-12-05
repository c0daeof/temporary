# Stage 02.3 — Simulation, Organism Registry and Spawning — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: владение World, fixed-capacity реестр организмов, cave-first спавн,
атомарная группа и state hashing. Движение/tick/сенсоры/контроллеры/смерть не
реализованы.

## 1. Файлы

Создано:
- `core/include/neuralworld/simulation.h`
- `core/src/simulation.cpp`
- `tests/test_simulation.cpp`
- `docs/architecture/SIMULATION.md`
- `docs/reports/STAGE_02_3_REPORT.md`

Изменено:
- `core/include/neuralworld/limits.h` — `kMaxOrganisms = 32` + static_assert.
- `core/include/neuralworld/status.h` — `PlacementFailed`.
- `core/include/neuralworld/world.h` — `CellRect`, `start_cave()`, private cave.
- `core/src/world.cpp` — сохранение/clamp cave; cave в `state_hash`.
- `core/CMakeLists.txt`, `tests/CMakeLists.txt` — новые source/test.
- `docs/architecture/TECHNICAL_BASELINE.md` — раздел 9.3.
- `docs/architecture/WORLD_PHYSICS.md` — `start_cave` и cave в hash.
- `docs/architecture/STAGE_02_ORGANISM_DESIGN.md` — статус 02.3.
- `README.md` — статус и ссылки.

`organism.h`/`organism.cpp`, `body_id.h`, физика и физиология не изменялись.

## 2. Публичный API

```cpp
class Simulation {
public:
    Simulation() = default; // invalid until create()
    static Status create(const Config&, Simulation& out);
    const World& world() const;
    std::size_t organism_count() const;
    const Organism* organism(OrganismId) const;
    Status spawn_in_cave(const Physiology&, OrganismId& out);
    Status spawn_initial_group(const Physiology&, std::uint32_t count,
                               OrganismId* out_ids, std::size_t out_capacity);
    Status remove_organism(OrganismId);
    std::uint64_t state_hash() const;
};

struct World::CellRect { int x, y, width, height; };
World::CellRect World::start_cave() const;
```

- `world()` — только `const World&`; mutable-доступа нет.
- `spawn_in_cave` пишет ID только при успехе; при ошибке `out = {0,0}`.
- `spawn_initial_group` пишет ID только после полного успеха; при ошибке буфер
  вызывающего не изменяется.
- `count == 0` на инициализированной Simulation — успех без изменений.

## 3. Реестр и спавн

- `std::array<OrganismSlot, 32>`, состояния `Free/Active/Retired`.
- first-fit по slot; generation с 1; reuse → generation+1; wrap → retire;
  removal → Free без изменения generation, payload очищается.
- Stale/invalid OrganismId → `InvalidArgument`; `organism()` → `nullptr`.
- Cave-first: только `start_cave()`; `x∈[C.x,C.x+C.w-3]`,
  `y∈[C.y,C.y+C.h-3]`, row-major; `can_place_body` + ручная проверка
  непересечения кандидатов; полный 3×3 footprint; без рандома/fallback.
- Состояние: `World state_hash` теперь включает cave (x/y/width/height).

## 4. Атомарность

Preflight без мутаций:
1. Simulation инициализирована.
2. Для `count>0`: `out_ids != nullptr`, `out_capacity >= count`.
3. `physiology_is_valid(initial) && initial.alive`.
4. `count <= kMaxOrganisms` и достаточно usable organism-слотов
   (`Free` с generation != UINT32_MAX), иначе `CapacityExhausted`.
5. Достаточно непересекающихся cave-позиций, иначе `PlacementFailed`.

После preflight — детерминированная регистрация тел и организмов. При ошибке
preflight: без изменений World, реестра, generation и без записи ID. ID
собираются во временный массив и копируются в буфер только после успеха.
Snapshot/rollback и динамическая память не используются.

Body capacity exhaustion не проверяется: она структурно недостижима
(`kMaxOrganisms=32 <= kMaxBodies=64`, Simulation — единственный создатель тел,
mutable World нет). API/тест-шва для неё не добавлялось.

## 5. Удаление

`remove_organism`: валидация ID → `World::remove_body(body)` → при успехе слот
`Free` и payload очищается; generation не меняется. Если World-удаление не
удалось, слот организма сохраняется. Stale/invalid ID ничего не меняют.

## 6. State hash

FNV-1a 64, явные поля, ascending slot:
- 8 байт `World::state_hash()` (размеры, cave, клетки, body registry);
- для каждого слота: state, generation;
- для Active: organism id (slot/generation), BodyId (slot/generation), Physiology
  (energy/max_energy/health/max_health/age/alive), intent.

Padding/указатели/raw memory не хэшируются. Free/Retired payload обнулён.
`active_organisms_` не хэшируется отдельно (выводится из states). Нет tick/RNG.

## 7. Тесты

12 новых тестов `tests/test_simulation.cpp`; всего **119** тестов.

Покрыто:
- init/невалидный Config; `start_cave` (default/clamped);
- успешный spawn и связь BodyId↔OrganismId;
- row-major cave-first позиции; занятые позиции; последовательный спавн;
- недостаток cave-места → `PlacementFailed`;
- отсутствие fallback вне пещеры (найдена свободная 3×3 вне cave, но spawn
  падает после заполнения cave);
- atomic failure: hash/World/hash, counts и generation неизменны; последующий
  spawn получает slot 0/gen 1 и ожидаемую позицию; буфер ID не изменён;
- organism capacity exhaustion (32) → `CapacityExhausted`;
- output buffer (`nullptr`/малый capacity), invalid/dead initial physiology,
  `count=0`;
- remove/reuse/stale OrganismId и stale BodyId;
- generation-wrap retirement (test-only friend seam);
- deterministic hashing и чувствительность к Physiology.

## 8. Валидация (фактические результаты)

1. GCC 15.2.0 Release: `cmake -S . -B build -G Ninja
   -DCMAKE_BUILD_TYPE=Release && cmake --build build` — 0 warnings/errors;
   `ctest --test-dir build` — 2/2; **119 tests passed**.
2. Clang 22.1.3 Release: 0 warnings/errors; CTest 2/2; 119 tests passed.
3. ASan+UBSan Debug: 0 warnings/errors; CTest 2/2; 119 tests passed; без
   находок.
4. ESP32-C6 compile-only: 6/6 Core sources OK, 0 warnings;
   `simulation.o` 11 428 B.
5. ESP32-S3 compile-only: 6/6 OK, 0 warnings; `simulation.o` 13 652 B.
6. Кросс-компиляторный детерминизм Simulation (GCC vs Clang), 8 организмов,
   remove(2), respawn:
   - group hash `12086275972262225346`;
   - remove hash `11863224365815726082`;
   - respawn slot 2/gen 2, hash `15618804845936909220`;
   - `diff` пуст.

## 9. Отклонения/ограничения

- `count==0` успешен только на инициализированной Simulation; на невалидной
  возвращается `InvalidArgument`.
- Body capacity путь не обрабатывается/не тестируется — по утверждённому
  решению (структурно недостижим).
- `World::state_hash()` изменился из-за включения cave (ожидаемо).
- `OrganismId` без sentinel/`is_valid`; `{0,0}` неактивен, т.к. generation
  активных слотов ≥1.
- Добавлен test-only `friend struct SimulationTestAccess` для проверки
  generation-wrap; не публичный API.
- Нет `tick()`, контроллеров, сенсоров, движения, физиология-апдейтов, смерти.
- Runtime MCU не проверялся (compile-only). Форматирование — 4-space.
- Коммит не создавался; push/reset/rebase не выполнялись.
