# NeuralWorld — Stage 02.7 Desktop Foundation — Architecture Audit & Design

Версия: 1.0 (audit/design, реализация не начата).
Исходная контрольная точка: `bb93a3d3e07a3500d5fa12460b08bb2d2e2b83c2`.
Ветка: `stage/01-world-physics`.
Статус: **на ревью**. Source-код не изменялся.

## 1. Фактическое состояние проекта

Проверено по рабочему дереву:

- CMake 3.16 minimum; C++17; цели `nw_core`, `neuralworld_smoke`, `nw_tests`;
  CTest включает `unit_tests` и `smoke_reproducibility`.
- `desktop/` сейчас содержит только smoke executable (`src/main.cpp`), без
  SDL/ImGui и без GUI.
- `CMakePresets.json`, toolchain-файлы, `vcpkg.json`/Conan отсутствуют.
- `.gitignore` закрывает `build/`, `build-*/`, объектные/бинарные файлы, CMake
  noise, `.opencode` node artifacts и архивы; `third_party`/deps-каталогов нет.
- `nw_core` не зависит от UI/ОС/ФС/времени; 227 тестов проходят (Stage 02.6d).
- Публично доступны: `Simulation::world() const`, `organism_count()`,
  `organism(OrganismId)`, `tick_count()`, `physiology_tuning()`,
  `spawn_*`, `remove_organism`, `tick(Controller&)`, `state_hash`;
  `World` — width/height/cell/is_*/body/body_at/start_cave; `Sensors`,
  `Controller`, `ActionCommand`.
- **Нет** публичной итерации активных организмов по слотам. GUI может получить
  count, но не список всех `OrganismId`.
- **Нет** `Simulation::reset()`; Desktop может пересоздать Simulation из Config
  и выполнить детерминированный spawn.
- Биологический timestep задан как «полный tick»; отдельного duration/dt в Core
  нет. Desktop не должен передавать dt в Core.
- Windows toolchain в текущем окружении **отсутствует**: нет `cl.exe`,
  MSBuild, mingw; `clang-cl` есть, но без MSVC SDK/заголовков и библиотек.
  SDL3/ImGui также не установлены. Windows-сборка здесь не выполнялась.
- В рабочем дереве уже есть незакоммиченные изменения roadmap/stages README от
  предыдущего этапа; они сохранены.

## 2. Предлагаемая архитектура

```
nw_core (Core, C++17, без Desktop)
  World, Simulation, Organism, Physiology, Sensors, Controller, RNG

desktop (Desktop)
  smoke executable        — существующий, без SDL/ImGui
  neuralworld_desktop     — SDL3 + Dear ImGui GUI (новый)
    app/main loop         — SDL3 window, renderer, ImGui backends
    SimulationRunner      — Simulation ownership, time accumulator, controls
    IdleController        — noexcept no-op Controller (Stage 02.7)
    WorldView             — read-only snapshot/render map + organisms
    UiPanels              — Start/Pause/Reset, speed, basic world state

tests
  Core tests (без SDL/ImGui)
  Desktop runner tests (без окна, fake clock)
```

- Desktop читает Core только через const-интерфейсы и передаёт `Controller&` в
  `Simulation::tick()`.
- Core не знает о SDL3/ImGui/Windows/timers; Desktop-библиотеки линкуются только
  в `neuralworld_desktop`.
- smoke и Core/tests должны собираться и запускаться без SDL3/ImGui.

## 3. Структура каталогов (минимальные изменения)

```
CMakeLists.txt
CMakePresets.json              (новый, Desktop presets; версии — после проверки)
cmake/Dependencies.cmake       (новый, только при GUI ON)
core/                          без изменений архитектуры
desktop/
  CMakeLists.txt               + conditional GUI target
  src/main.cpp                 smoke (без изменений)
  src/gui_main.cpp             SDL3/ImGui entry point
  src/sim_runner.h/.cpp        time model, Start/Pause/Reset, Speed
  src/idle_controller.h        noexcept no-op Controller
  src/world_view.h/.cpp        map/organism snapshot + rendering
  src/ui_panels.h/.cpp         controls/basic info
tests/
  test_desktop_runner.cpp      fake-clock determinism/pacing tests
third_party/                   только если выбран submodule-вариант
docs/architecture/DESKTOP.md   (будущий, при реализации)
```

`third_party` не обязателен: зависимости можно получать через FetchContent с
фиксацией SHA.

## 4. Windows x64 build strategy

- Компилятор: MSVC 19.4x (Visual Studio 2022) x64; альтернатива — `clang-cl`
  с тем же MSVC SDK. C++17.
- CMake: рекомендуемый 3.28+ для Windows presets; текущий project minimum 3.16
  менять не обязательно, но presets потребуют CMake ≥ 3.19. Решение о
  повышении minimum — отдельный пункт.
- Генератор: Ninja + «x64 Native Tools Command Prompt» (быстрее и проще для
  presets); допустим Visual Studio 17 2022 generator.
- SDL3/ImGui: рекомендую `FetchContent` с pinned commit SHA в
  `cmake/Dependencies.cmake`:
  - SDL3 — официальный CMake target (`SDL3::SDL3`), Windows x64.
  - Dear ImGui — собрать локальный static target из upstream-исходников +
    backend `imgui_impl_sdl3.cpp` и `imgui_impl_sdlrenderer3.cpp`.
  - `NW_USE_SYSTEM_SDL3`/`NW_IMGUI_DIR` — опциональный offline/system путь.
  - Версии не фиксируются в дизайне: сначала проверить совместимость текущего
    SDL3 stable с ImGui SDL3/SDLRenderer3 backend; затем записать tag/SHA.
- Отклонено: vcpkg manifest (лишний bootstrap и неочевидная упаковка backend’ов
  ImGui), git submodules (вес репозитория и submodule workflow) — могут быть
  запасным вариантом.
- CMake-опция `NEURALWORLD_BUILD_DESKTOP_GUI` (default OFF; Windows preset ON)
  гарантирует, что Core/tests собираются без SDL/ImGui. `NEURALWORLD_BUILD_SMOKE`
  остаётся ON.
- Presets (имена провизорные):
  - `windows-x64-gui` — MSVC/Ninja, Release, GUI ON;
  - `windows-x64-core` — GUI OFF, Core/tests only;
  - build/test presets для обоих.
- Команды:
  ```bat
  cmake --preset windows-x64-gui
  cmake --build --preset windows-x64-gui-release
  ctest --preset windows-x64-gui-release
  build\windows-x64-gui\desktop\neuralworld_desktop.exe
  ```
- Core tests на Windows: `windows-x64-core` или обычный `ctest`; они не линкуют
  GUI.
- Воспроизводимость: pinned dependency SHAs, фиксированный compiler/CMake,
  Release preset. Побитовая воспроизводимость PE/PDB не гарантируется; для неё
  потребуется `/Brepro` и toolchain pinning. Это отдельный критерий, не
  обязательный для Stage 02.7.

## 5. Модель времени и Controller

### 5.1. Инварианты

- Core оперирует полными `Simulation::tick()`; Desktop не передаёт dt/время в
  Core.
- Скорость GUI меняет только число полных ticks за кадр, но не timestep,
  порядок фаз или биологические правила.
- Start/Pause/Reset/speed — presentation policy Desktop.

### 5.2. SimulationRunner

```cpp
class SimulationRunner {
  Simulation sim_;
  IdleController controller_;
  Config config_;
  PhysiologyTuning tuning_;
  bool running_ = false;
  double speed_ = 1.0;
  double accumulator_ticks_ = 0.0;
  // base rate и caps — провизорные presentation-константы
};
```

- `base_ticks_per_second` (например, 30) — только темп показа, не биологическая
  константа.
- `update(wall_dt)`:
  - при `!running_` — 0 ticks;
  - clamp `wall_dt` (например, 0.25 s) для защиты от spiral of death;
  - `accumulator_ticks_ += wall_dt * base_rate * speed_`;
  - `ticks = min(floor(accumulator_ticks_), max_ticks_per_frame)`;
  - `accumulator_ticks_ -= ticks`;
  - clamp остаток (например, ≤ 1 s эквивалент), чтобы debt не рос бесконечно;
  - выполнить `ticks` полных `sim_.tick(controller_)`;
  - при `Status` error остановить run, показать ошибку, не выполнять следующие
    ticks.
- `max_ticks_per_frame` (например, 256/512) ограничивает задержку UI. Если
  симуляция не успевает, она замедляется; полные ticks не пропускаются и не
  сливаются.
- Start: `running_=true`, accumulator не догоняет паузу.
- Pause: `running_=false`.
- Reset: пересоздать Simulation из Config/tuning и выполнить тот же
  детерминированный начальный spawn; tick_count=0; accumulator=0; Controller
  пересоздать/сбросить.
- Speed: множитель 0.25×…8× (точный набор — UI-решение); влияет только на
  accumulator.

### 5.3. Controller

- Stage 02.7 использует Desktop-only `IdleController : Controller`, возвращает
  `ActionCommand{MoveDir::None}`; `noexcept`, stateless, не pseudo-intelligence.
- Controller передаётся в каждый `tick()`; не хранится в Simulation.
- При нескольких ticks за кадр Controller вызывается на каждый полный tick.
- Будущий нейросетевой Controller заменит IdleController без изменения Core.

### 5.4. Детерминизм

Одинаковые initial state, tuning, Controller и **число ticks** дают одинаковый
`state_hash`, независимо от FPS/speed/разбиения на кадры. Speed/FPS определяют
только то, сколько ticks произошло к данному wall-clock моменту.

## 6. Модель отображения мира

- Окно SDL3 + ImGui; renderer — SDL_Renderer3 backend ImGui.
- Карта: читать `World::width/height/cell` и строить RGBA texture (например,
  256×128), масштабировать в окно. Это избегает десятков тысяч draw-rect
  вызовов; буфер — Desktop-память, не Core.
- Организмы: отрисовать поверх карты прямоугольниками 3×3 по `Body` из
  `world().body(organism->body)`.
- Обновлять texture/overlay после завершения пачки ticks кадра; не рисовать
  промежуточные состояния. Если ticks=0 (пауза), показывать текущее состояние.
- Базовая панель: tick_count, organism_count, width×height, speed, running,
  state_hash (диагностика).
- Первая версия: весь мир в окне без камеры/зума; камера/инспекторы — Stage 10.

## 7. Необходимые изменения публичного API Core

1. **Read-only перечисление организмов (обязательно).**
   GUI знает только `organism_count()`, но не список ID. Нужен additive
   read-only метод, например:
   ```cpp
   const Organism* organism_at_slot(std::uint32_t slot) const;
   ```
   Возвращает `nullptr` для inactive/out-of-range; итерация
   `0..kMaxOrganisms-1`. Не раскрывает mutable-доступ. Альтернатива —
   `organism_id_at_slot`/`for_each` с function pointer; предпочтителен const
   pointer.
2. **Карта:** новый API не нужен: `World::cell` + width/height достаточны для
   256×128. Для больших миров/профилирования можно позже добавить read-only
   `copy_cells(CellType*)`/snapshot, но не преждевременно.
3. **Reset/initial population:** API Core не требуется. Desktop пересоздаёт
   `Simulation` и вызывает `spawn_initial_group` с фиксированной Physiology.
   Нужно утвердить demo-политику (например, 8 организмов, default tuning).
4. **Timestep duration:** отдельный API не нужен; Desktop считает ticks и не
   передаёт dt.

## 8. Стратегия тестирования

### Автоматизируемое

- Core: все 227 тестов на Windows (без GUI), GCC/Clang на текущей платформе
  остаются.
- Build: GUI target собирается на Windows; `windows-x64-core` собирается без
  SDL/ImGui.
- `test_desktop_runner` (Desktop, без окна, fake clock):
  - paused → 0 ticks;
  - Start/Pause/Reset semantics;
  - одинаковое число ticks при разных FPS/speed разбиениях → одинаковый
    `state_hash`;
  - speed не меняет результат после N ticks;
  - Reset → tick_count 0 и повторяемый initial hash;
  - cap ticks/frame и clamped accumulator не пропускают/не сливают ticks;
  - tick error останавливает runner.
- GUI smoke с `SDL_VIDEODRIVER=dummy` и `--headless-frames N`/`--exit-after N`:
  окно/backends инициализируются, приложение завершается с кодом 0.
- Dependency check: `nw_core`/`nw_tests` не линкуют SDL/ImGui; configure GUI OFF.
- Determinism: одинаковый total tick count при разных speed/кадрах → одинаковый
  hash.

### Требует визуального/ручного подтверждения

- Окно открывается, карта/почва/организмы видны и различимы.
- Start/Pause/Reset и speed работают визуально.
- Tick/live count обновляются.
- Нет артефактов текстуры/overlay на Windows.

### Критерии приёмки Stage 02.7

- Windows x64 Release build проходит; приложение запускается.
- Мир, почва и организмы отображаются.
- Start/Pause/Reset работают.
- Speed меняет темп ticks, не биологический timestep.
- FPS/speed не меняют `Simulation` state после одинакового числа ticks
  (hash-проверка).
- GUI OFF: Core/tests собираются и все тесты проходят без SDL/ImGui.
- Core не содержит Desktop-зависимостей.
- Windows Core tests проходят.
- Визуальные пункты подтверждены вручную/скриншотом.

## 9. Риски и открытые вопросы

1. **Windows toolchain недоступен в текущем окружении**: нет MSVC, MSBuild,
   mingw; `clang-cl` без MSVC SDK; SDL3/ImGui не установлены. Windows build
   здесь не выполнялся — нужен Windows host/CI. Это блокер проверки, не
   блокер дизайна.
2. **Версии SDL3/ImGui** не выбраны: нужно проверить совместимость stable SDL3
   с ImGui SDL3/SDLRenderer3 backend и зафиксировать SHA/tag.
3. **Read-only enumeration API** (`organism_at_slot`) нужно утвердить; без него
   GUI не может корректно рисовать всех организмов.
4. **Demo initial population**: 8 организмов default tuning/seed? Размер и
   reset-политика требуют подтверждения. Это Desktop-сценарий, не Core.
5. **Presentation constants**: base ticks/sec (30?), max ticks/frame (256/512?),
   max wall dt (0.25 s), speed presets, accumulator cap. Не биологические
   константы; выбрать после измерений/UX.
6. **CMake minimum/presets**: повышать ли project minimum с 3.16 до 3.19/3.24
   ради обязательных presets, или держать presets как dev-only.
7. **ImGui backend**: SDLRenderer3 vs OpenGL3; рекомендован SDLRenderer3 без
   дополнительных loader’ов, но требует проверки Windows.
8. **Tick error UX**: при invariant failure runner останавливается и показывает
   ошибку; допускается ли автоматический Reset? Рекомендую только ручной.
9. **Snapshot кадence**: обновлять texture каждый кадр или только при изменении
   tick_count/state_hash; рекомендую второй вариант.
10. **Автоматизация GUI**: dummy video driver + headless exit; визуальные
    проверки остаются ручными.
11. **Ветка/коммит**: работа идёт в `stage/01-world-physics`; integration commit
    Stage 02.1–02.6d уже есть. Ветка для Stage 02.7 — решение владельца.

## 10. Пошаговый план реализации Stage 02.7

1. **Core read-only API:** `Simulation::organism_at_slot` + unit tests; не
   менять tick/physics.
2. **Build foundation:** `cmake/Dependencies.cmake`, `CMakePresets.json`,
   `NEURALWORLD_BUILD_DESKTOP_GUI`; pinned SDL3/ImGui; Core/tests остаются
   dependency-free.
3. **SimulationRunner:** time accumulator, Start/Pause/Reset, speed, cap,
   `IdleController`; Desktop runner tests с fake clock.
4. **App shell:** SDL3 window/renderer, ImGui SDL3+SDLRenderer3 backends,
   основной цикл, корректный shutdown.
5. **WorldView:** карта → текстура, organism overlay, базовая панель.
6. **Controls:** Start/Pause/Reset, speed, tick/live count, world info.
7. **Windows validation:** MSVC x64 build, запуск, CTest Core, visual checks;
   фиксация версий зависимостей и документации.
8. **Docs/report:** `DESKTOP.md`, `STAGE_02_7_REPORT.md`.

Каждый шаг — с тестами; не смешивать с Stage 03.

## 11. Критерии приёмки

См. §8. Дополнительно:

- `third_party`/deps не попадают в Core.
- `nw_core`/`nw_tests` собираются при `NEURALWORLD_BUILD_DESKTOP_GUI=OFF`.
- Windows x64 build и Core tests воспроизводимы по зафиксированным
  source/deps/toolchain; bit-for-bit не заявляется.
- Нумерация Stage 03/10/11 не меняется; Stage 03 не заменяется GUI.
- GUI-скорость не меняет биологический timestep, порядок фаз или правила.
- Все существующие 227 Core-тестов остаются зелёными.

## 12. Ограничения этого аудита

- Исходный код, API Core, CMake, тесты и зависимости не изменялись.
- Создан только этот документ; `docs/stages/README.md` дополнен ссылкой.
- Windows-сборка не выполнялась из-за отсутствия toolchain/SDK/SDL3/ImGui.
- Stage 02.7 не начат; коммит не создавался.
