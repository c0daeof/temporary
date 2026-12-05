# NeuralWorld — Stage 02.7 Desktop Foundation — Architecture Audit & Design

Версия: 2.0 (cross-compilation/package revision).
Исходная контрольная точка: `bb93a3d3e07a3500d5fa12460b08bb2d2e2b83c2`.
Ветка: `stage/01-world-physics`.
Статус: **на ревью**. Исходный код, CMake и тесты не изменялись; реализация не
начата.

Обязательное уточнение Stage 02.7: основной путь — сборка Windows x64 **из
Linux** через MinGW-w64, с получением полностью автономного каталога, из
которого `NeuralWorld.exe` запускается на чистой Windows x64 без установки
MinGW, SDL3 или Visual C++ Redistributable.

## 1. Фактическое состояние проекта

- Ветка `stage/01-world-physics`, HEAD `bb93a3d`; в рабочем дереве есть только
  незакоммиченные doc-изменения предыдущего roadmap/design-review (сохранены).
- CMake minimum 3.16; C++17; цели `nw_core`, `neuralworld_smoke`, `nw_tests`;
  CTest: `unit_tests`, `smoke_reproducibility`.
- `desktop/` содержит только smoke executable (`src/main.cpp`); SDL3/ImGui/GUI
  отсутствуют.
- `CMakePresets.json`, toolchain-файлы, `vcpkg.json`/Conan отсутствуют.
- `.gitignore` закрывает build-каталоги, бинарники, CMake noise, opencode
  artifacts и архивы; `dist/` пока не закрыт.
- `nw_core` не зависит от UI/ОС/ФС/времени; 227 Core-тестов проходят.
- Публично доступны: `Simulation::world() const`, `organism_count()`,
  `organism(OrganismId)`, `tick_count()`, `physiology_tuning()`, `spawn_*`,
  `remove_organism`, `tick(Controller&)`, `state_hash`; World — width/height/
  cell/is_*/body/body_at/start_cave.
- **Нет** публичной итерации активных организмов по слотам; GUI не может
  перечислить все организмы через существующий API.
- **Нет** `Simulation::reset()`; Desktop может пересоздать Simulation из
  Config/tuning и выполнить детерминированный spawn.
- Биологический timestep — это один полный `Simulation::tick()`; duration/dt в
  Core нет. Desktop не должен передавать время в Core.
- Windows toolchain **не установлен** и cross-build не выполнялся. `apk search`
  на audited Alpine repos показывает доступные пакеты: `mingw-w64-gcc 15.2.0`,
  `mingw-w64-binutils 2.45.1`, `mingw-w64-crt/headers/winpthreads 14.0.0`.
  SDL3/ImGui не установлены. Проверка сборки на Windows невозможна в текущем
  окружении без установки toolchain и Windows-среды.
- MSVC/Visual Studio в текущем окружении отсутствует; MSVC не является
  основным путём Stage 02.7.

## 2. Предлагаемая архитектура

```
nw_core (C++17, без Desktop)
  World, Simulation, Organism, Physiology, Sensors, Controller, RNG

desktop (Desktop)
  neuralworld_smoke     — существующий, без SDL/ImGui
  neuralworld_desktop   — SDL3 + Dear ImGui GUI (Windows target)
    app/main loop       — SDL3 window, renderer, ImGui backends
    SimulationRunner    — Simulation ownership, time accumulator, controls
    IdleController      — noexcept no-op Controller
    WorldView           — read-only map/organism rendering
    UiPanels            — Start/Pause/Reset, speed, basic world state

tests
  Core tests (host native; без SDL/ImGui)
  Desktop runner tests (fake clock; без окна/Windows)

cmake/
  toolchains/mingw-w64.cmake
  Dependencies.cmake
  PackageWindows.cmake
```

- Desktop читает Core только через const-интерфейсы и передаёт `Controller&` в
  `Simulation::tick()`.
- Core не знает о SDL3/ImGui/Windows/timers; GUI-библиотеки линкуются только в
  `neuralworld_desktop`.
- smoke и Core/tests должны собираться без SDL3/ImGui.

## 3. Структура каталогов (минимальные изменения)

```
CMakeLists.txt
CMakePresets.json                 (новый)
cmake/toolchains/mingw-w64.cmake  (новый)
cmake/Dependencies.cmake          (новый; только GUI ON)
cmake/PackageWindows.cmake        (новый)
core/                             без изменений архитектуры
desktop/
  CMakeLists.txt                  + conditional GUI target
  src/main.cpp                    smoke (без изменений)
  src/gui_main.cpp
  src/sim_runner.h/.cpp
  src/idle_controller.h
  src/world_view.h/.cpp
  src/ui_panels.h/.cpp
tests/
  test_desktop_runner.cpp         (host, fake clock)
dist/windows-x64/                 (генерируемый package; в .gitignore)
```

`dist/` будет добавлен в `.gitignore` при реализации. Исходники зависимостей в
репозиторий не коммитятся; FetchContent кэшируется в build-каталоге.

## 4. Windows x64: cross-compilation из Linux

### 4.1 Host и toolchain

- Host: Linux x86_64 (текущий Alpine/musl — audited; generic Linux также
  допустим).
- Target: `x86_64-w64-mingw32`, PE32+ x86-64, Windows 10/11 x64.
- Компилятор: `x86_64-w64-mingw32-g++` из MinGW-w64 GCC 15.2.0 (Alpine
  `mingw-w64-gcc`), C++17, исключения/RTTI соответствуют Core (Core собирается
  с `-fno-exceptions -fno-rtti`; Desktop может использовать исключения только
  в пределах Desktop, но не через Core API).
- Системные пакеты Linux (Alpine):
  ```sh
  apk add --no-cache build-base cmake ninja git python3 zip \
    mingw-w64-gcc mingw-w64-binutils mingw-w64-crt \
    mingw-w64-headers mingw-w64-winpthreads
  ```
  Фактические версии audited repos: GCC 15.2.0, binutils 2.45.1, CRT/headers/
  winpthreads 14.0.0. Установка и сборка здесь **не выполнялись**.
- Основной генератор: Ninja. MSVC/Visual Studio — только дополнительный
  путь при наличии самостоятельной необходимости, не основной.

### 4.2 CMake toolchain

`cmake/toolchains/mingw-w64.cmake`:

```cmake
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)

set(CMAKE_FIND_ROOT_PATH /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
```

- CMake 3.28+ рекомендуется для Windows presets; project minimum 3.16 можно
  сохранить, но presets требуют ≥3.19. Решение о повышении minimum — открытый
  вопрос.
- Windows target: `-O2 -DNDEBUG` (Release); Debug — `-O0 -g` локально, не
  упаковывается.
- Host Core/tests собираются отдельно нативным GCC/Clang без toolchain-файла.

### 4.3 Зависимости и фиксация версий

- **FetchContent** с pinned commit SHA для SDL3 и Dear ImGui; версии
  централизуются в `cmake/Dependencies.cmake` (`NW_SDL3_TAG`,
  `NW_IMGUI_TAG` как SHA, не плавающие ветки).
- SDL3: официальный CMake, Windows x64, **shared** (`SDL_SHARED=ON`,
  `SDL_STATIC=OFF`) для получения `SDL3.dll`; отключить SDL tests/examples.
- Dear ImGui: локальный static target из pinned upstream:
  `imgui.cpp`, `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp`,
  `backends/imgui_impl_sdl3.cpp`, `backends/imgui_impl_sdlrenderer3.cpp`.
- `NW_USE_SYSTEM_SDL3`/`NW_IMGUI_DIR` — опциональный offline/system путь.
- Версии пока не выбраны: сначала проверить совместимость stable SDL3 с ImGui
  SDL3/SDLRenderer3 backend, затем зафиксировать SHA в Dependencies.cmake и
  документации пакета.
- Отклонено как основной путь: vcpkg manifest (bootstrap/backend packaging),
  git submodules (вес/submodule workflow). Допустимы как fallback.
- CMake-опция `NEURALWORLD_BUILD_DESKTOP_GUI` (default OFF; Windows preset ON),
  `NEURALWORLD_BUILD_SMOKE` остаётся ON.

### 4.4 Host и Windows targets

- Native host: `nw_core`, `nw_tests`, `neuralworld_smoke`; все 227 Core-тестов
  запускаются на Linux.
- Windows cross: `nw_core`, `neuralworld_desktop`; `nw_tests.exe` может быть
  собран отдельно для запуска на чистой Windows (не входит в dist).
- GUI OFF preset собирает Core/tests без SDL/ImGui; это обязательная проверка
  независимости.
- Presets (провизорные имена):
  - `windows-x64-mingw-gui` — MinGW/Ninja, Release, GUI ON;
  - `windows-x64-mingw-core` — MinGW/Ninja, GUI OFF;
  - `linux-native` — host GCC/Clang, GUI OFF.
- Команды:
  ```sh
  cmake --preset windows-x64-mingw-gui
  cmake --build --preset windows-x64-mingw-gui-release
  ctest --preset windows-x64-mingw-gui-release   # host CTest where applicable
  cmake --build --preset windows-x64-mingw-gui-release --target package-windows
  ```
  Windows GUI EXE нельзя запустить на Linux без Wine; Clean Windows проверка —
  отдельный обязательный шаг.

### 4.5 Reproducibility

- Pinned dependency SHAs, фиксированный MinGW/CMake/Ninja, Release preset.
- `FETCHCONTENT_UPDATES_DISCONNECTED`/`FETCHCONTENT_SOURCE_DIR_*` для offline
  воспроизводимости.
- Bit-for-bit PE/ZIP не заявляется; проверяется воспроизводимость состава,
  версий и поведения. При необходимости — deterministic ZIP timestamp.

## 5. Self-contained Windows package

### 5.1 Требуемая структура

```
dist/windows-x64/
  NeuralWorld.exe
  SDL3.dll
  libstdc++-6.dll        # если импортируется (dynamic MinGW runtime)
  libgcc_s_seh-1.dll     # если импортируется
  libwinpthread-1.dll    # если импортируется (posix threads)
  config/
    default.cfg
  assets/                # если появятся ресурсы
```

- Точный набор DLL определяется фактическими импортами, а не предположениями.
- Windows system DLLs не копируются.
- Пользователь копирует весь каталог на Windows x64 и запускает
  `NeuralWorld.exe` двойным щелчком; никаких MinGW/SDL3/VC++ Redist установок
  вручную.
- MinGW runtime выбирается **dynamic** по умолчанию; SDL3 — shared. Допустим
  будущий static-вариант (`-static-libgcc -static-libstdc++`, static SDL3) как
  альтернатива, но Stage 02.7 фиксирует dynamic runtime + bundled DLLs.

### 5.2 Автоматическое комплектование DLL

Рекомендуемый механизм — CMake/custom target со скриптом
`cmake/PackageWindows.cmake`, а не только `install(RUNTIME_DEPENDENCIES)`:

1. Скопировать `NeuralWorld.exe` и `config/`/`assets/` в чистый
   `dist/windows-x64` (каталог предварительно очищается).
2. Запустить `x86_64-w64-mingw32-objdump -p NeuralWorld.exe` (и затем для
   каждого скопированного DLL) и собрать `DLL Name:`.
3. Разделить импорты:
   - Windows system DLLs (`KERNEL32.dll`, `USER32.dll`, `GDI32.dll`,
     `SHELL32.dll`, `OLE32.dll`, `OLEAUT32.dll`, `ADVAPI32.dll`, `WS2_32.dll`,
     `IMM32.dll`, `SETUPAPI.dll`, `VERSION.dll`, `WINMM.dll`, `DXGI.dll`,
     `D3D11.dll`, и т.п.) — не копировать;
   - `SDL3.dll` — из SDL3 build/install location;
   - MinGW runtime — через `x86_64-w64-mingw32-g++
     -print-file-name=libstdc++-6.dll` / `libgcc_s_seh-1.dll` /
     `libwinpthread-1.dll`;
   - любой другой не-system DLL — ошибка пакетирования (неизвестная
     зависимость).
4. Скопировать найденные DLL, проверить, что каждый импорт либо system, либо
   присутствует в dist.
5. Проверить PE32+ x86-64 (`objdump -f`/`file`), отсутствие Linux `.so`/
   ELF-зависимостей и отсутствие путей Linux host в dist.
6. Опционально: `cmake -E tar`/`cpack` для `NeuralWorld-windows-x64.zip`.

`install(RUNTIME_DEPENDENCIES)`/`file(GET_RUNTIME_DEPENDENCIES)` доступны в
CMake 4.2.3 (audited help), но разрешение PE-зависимостей при cross-build с
Linux и поиск MinGW/SDL3 DLL не проверены; поэтому не делать их единственным
механизмом. Их можно применить после отдельной проверки.

### 5.3 Конфигурация и пути

- Desktop определяет каталог EXE через `SDL_GetBasePath()` (или WinAPI
  `GetModuleFileNameW`); config — `<base>/config/default.cfg`, assets —
  `<base>/assets/`.
- Запуск из другой рабочей директории и через ярлык не должен ломать пути.
- `config/default.cfg` автоматически копируется в package.
- Поведение при отсутствии/повреждении config: явная ошибка запуска и
  ненулевой код возврата; не подменять seed/настройки скрытыми defaults.
  Сообщение показывается до/в GUI.
- Config в Core не добавляется; Core получает уже прочитанный текст/Config.

### 5.4 Target `package-windows`

- CMake custom target `package-windows` зависит от `neuralworld_desktop`.
- Собирает Windows Release, очищает **только** `dist/windows-x64`, копирует
  EXE/DLL/config/assets, проверяет состав, опционально создаёт ZIP.
- Повторный запуск не оставляет stale DLL/файлов; пользовательские данные вне
  `dist/windows-x64` не удаляются.
- Проверка каталога — часть target (fail при missing/unknown DLL).
- Debug не упаковывается; при необходимости отдельный `dist/windows-x64-debug`.

### 5.5 Проверка на чистой Windows x64

Обязательный acceptance-step:
- Windows 10/11 x64 VM/хост без MinGW, SDL3, Visual C++ Redistributable и без
  ручного копирования DLL.
- Скопировать `dist/windows-x64` целиком; запустить `NeuralWorld.exe`
  двойным щелчком и из другой рабочей директории.
- Проверить: окно открывается, config загружается, SDL3 инициализируется,
  карта/почва/организмы отображаются, нет missing DLL errors.
- Проверить отсутствие `libstdc++-6.dll`/`libgcc_s_seh-1.dll`/
  `libwinpthread-1.dll`/`SDL3.dll` в системе до запуска.
- Если clean Windows недоступен, Stage 02.7 не может быть принят по
  Windows-критерию; зафиксировать блокер, не заявлять успех.

## 6. Модель времени и Controller

### 6.1 Инварианты

- Core оперирует полными `Simulation::tick()`; Desktop не передаёт dt/время в
  Core.
- Speed GUI меняет только число полных ticks за кадр, но не timestep, порядок
  фаз или биологические правила.
- Start/Pause/Reset/speed — presentation policy Desktop.

### 6.2 SimulationRunner

```cpp
class SimulationRunner {
  Simulation sim_;
  IdleController controller_;
  Config config_;
  PhysiologyTuning tuning_;
  bool running_ = false;
  double speed_ = 1.0;
  double accumulator_ticks_ = 0.0;
};
```

- `base_ticks_per_second` (например, 30) — presentation, не биологическая
  константа.
- `update(wall_dt)`:
  - `!running_` → 0 ticks;
  - clamp `wall_dt` (например, 0.25 s);
  - `accumulator_ticks_ += wall_dt * base_rate * speed_`;
  - `ticks = min(floor(accumulator_ticks_), max_ticks_per_frame)`;
  - `accumulator_ticks_ -= ticks`;
  - clamp остаток (например, ≤1 s эквивалент);
  - выполнить `ticks` полных `sim_.tick(controller_)`;
  - `Status` error → остановить run, показать ошибку, не продолжать.
- `max_ticks_per_frame` (например, 256/512) ограничивает задержку UI; при
  отставании симуляция замедляется, полные ticks не пропускаются и не
  сливаются.
- Start: `running_=true`, без догоняния паузы.
- Pause: `running_=false`.
- Reset: пересоздать Simulation из Config/tuning, повторный детерминированный
  demo spawn; tick_count=0, accumulator=0, Controller reset.
- Speed presets (0.25×…8×) влияют только на accumulator.

### 6.3 Controller

- Desktop-only `IdleController : Controller`, `noexcept`, stateless,
  `ActionCommand{MoveDir::None}`; не pseudo-intelligence.
- Controller передаётся в каждый `tick`, не хранится в Simulation.
- При нескольких ticks за кадр вызывается на каждый полный tick.
- Будущий neural Controller заменит IdleController без изменения Core.

### 6.4 Детерминизм

Одинаковые initial state, tuning, Controller и **число ticks** → одинаковый
`state_hash`, независимо от FPS/speed/разбиения на кадры. Speed/FPS определяют
только число ticks к данному wall-clock моменту.

## 7. Модель отображения мира

- Окно SDL3 + ImGui, backend SDL3 + SDLRenderer3.
- Карта: читать `World::cell` и строить RGBA texture (256×128), масштабировать
  в окно; избегать десятков тысяч draw-rect. Буфер — Desktop-память.
- Организмы: overlay-прямоугольники 3×3 по `world().body(organism->body)`.
- Обновлять texture/overlay после завершения пачки ticks; при паузе показывать
  текущее состояние; промежуточные состояния не рисуются.
- Базовая панель: tick_count, organism_count, width×height, speed, running,
  state_hash.
- Первая версия — весь мир без камеры/зума; камера/инспекторы — Stage 10.

## 8. Необходимые изменения публичного API Core

1. **Read-only enumeration (обязательно):**
   ```cpp
   const Organism* organism_at_slot(std::uint32_t slot) const;
   ```
   `nullptr` для inactive/out-of-range; loop `0..kMaxOrganisms-1`. Не раскрывает
   mutable-доступ. Альтернатива — `organism_id_at_slot`/`for_each`; предпочтителен
   const pointer.
2. **Карта:** новый API не нужен; `World::cell` + width/height достаточно для
   256×128. Snapshot/copy_cells — только при профилировании.
3. **Reset/initial population:** Core API не требуется; Desktop пересоздаёт
   Simulation и вызывает `spawn_initial_group` с фиксированной Physiology.
   Demo-политика (например, 8 организмов, default tuning) требует утверждения.
4. **Timestep duration:** API не нужен; Desktop считает ticks и не передаёт dt.

## 9. Стратегия тестирования

### Автоматизируемое

- Host Core: все 227 тестов на Linux (GCC/Clang) остаются.
- Windows cross: `nw_core`/`nw_tests.exe` compile; запуск `nw_tests.exe` на
  чистой Windows — обязательный acceptance-step.
- GUI OFF: `windows-x64-mingw-core` собирается без SDL/ImGui; `nw_core`/
  `nw_tests` не линкуют Desktop.
- `test_desktop_runner` (host, fake clock, без окна): paused→0 ticks;
  Start/Pause/Reset; одинаковое число ticks при разных FPS/speed → одинаковый
  hash; Reset tick0/initial hash; cap/accumulator; tick error stop.
- GUI smoke с `SDL_VIDEODRIVER=dummy` и `--headless-frames N`/`--exit-after N`.
- Dependency check: SDL3/ImGui только в desktop target; `nw_core`/`nw_tests`
  не содержат Desktop include/link.
- Determinism: одинаковый total ticks при разных speed/кадрах → одинаковый hash.
- Package check: objdump imports, все non-system DLL в dist, PE32+ только,
  нет Linux ELF/`.so`, config/assets на месте.

### Визуально/вручную

- Clean Windows x64: запуск EXE без MinGW/SDL3/VC++ Redist.
- Окно, карта/почва/организмы, Start/Pause/Reset, speed, tick/live count.
- Запуск из другой рабочей директории/через ярлык, config найден.

### Критерии приёмки Stage 02.7

- Linux→Windows x64 cross-build (MinGW-w64) проходит.
- `dist/windows-x64` содержит EXE, все non-system DLL, config/assets.
- `package-windows` идемпотентен, не оставляет stale DLL, не удаляет данные вне
  dist.
- Clean Windows x64: EXE запускается двойным щелчком без MinGW/SDL3/VC++
  Redist; мир отображается; config загружается; DLL errors отсутствуют.
- Start/Pause/Reset и speed работают.
- Speed/FPS не меняют state после одинакового total ticks.
- Host/Windows Core tests проходят; GUI OFF build проходит без SDL/ImGui.
- Core не содержит Desktop-зависимостей; Stage 03/10/11 не изменены.
- Визуальные пункты подтверждены вручную/скриншотом.

## 10. Риски и открытые вопросы

1. **Cross-build не проверен**: MinGW-w64 и SDL3/ImGui не установлены; clean
   Windows отсутствует. Точный blocker: нет toolchain/SDK/Windows VM в текущем
   окружении. Не заявлять сборку до фактической проверки.
2. **Версии SDL3/ImGui** не выбраны; нужна проверка stable SDL3 с ImGui
   SDL3/SDLRenderer3 и фиксация SHA.
3. **Cross-PE dependency resolution**: надёжность `install(RUNTIME_DEPENDENCIES)`
   на Linux→PE не подтверждена; рекомендуется objdump+`-print-file-name`
   packager.
4. **MinGW runtime model**: dynamic vs static; выбран dynamic + bundled DLL;
   надо проверить фактические импорты и наличие `libwinpthread` (posix threads).
5. **Read-only enumeration API** (`organism_at_slot`) не утверждён.
6. **Demo initial population/reset** (8 организмов, default tuning) не утверждён.
7. **Presentation constants** base ticks/sec, max ticks/frame, clamps, speed
   presets — выбрать после UX/измерений; не биологические.
8. **CMake minimum/presets**: повышать ли project minimum до 3.19/3.24.
9. **Config missing/corrupt:** предложен явный fail; подтвердить UX.
10. **Clean Windows verification**: нужен Windows x64 VM с сетевым/offline
    доступом; иначе Stage 02.7 Windows-критерий BLOCKED.
11. **Ветка/коммит**: работа в `stage/01-world-physics`; integration commit
    Stage 02.1–02.6d уже есть; ветка Stage 02.7 — решение владельца.

## 11. Пошаговый план реализации Stage 02.7

1. **Core read-only API:** `Simulation::organism_at_slot` + tests; tick/physics
   не менять.
2. **Cross toolchain:** `cmake/toolchains/mingw-w64.cmake`, presets, MinGW
   packages; проверить `x86_64-w64-mingw32-g++` и PE target.
3. **Dependencies:** `cmake/Dependencies.cmake`, pinned SDL3/ImGui; SDL3 shared;
   ImGui static + backends; Core/tests остаются dependency-free.
4. **SimulationRunner + IdleController:** time model, Start/Pause/Reset/speed,
   caps; Desktop runner tests (fake clock).
5. **GUI shell:** SDL3 window/renderer, ImGui SDL3+SDLRenderer3, main loop.
6. **WorldView/UI:** texture map, organism overlay, basic panel, controls.
7. **Packaging:** `cmake/PackageWindows.cmake`, `package-windows`, DLL audit,
   config/assets, optional ZIP.
8. **Windows validation:** clean Windows x64 run, DLL/config checks, Core tests,
   visual checks; зафиксировать версии/ограничения.
9. **Docs/report:** `DESKTOP.md`, `STAGE_02_7_REPORT.md`.

## 12. Ограничения этого аудита

- Исходный код, API Core, CMake, тесты и зависимости не изменялись.
- Создан/обновлён только этот документ; `docs/stages/README.md` уже ссылается
  на него.
- Windows cross-build/SDL3/ImGui/clean Windows не выполнялись; toolchain не
  установлен. Это зафиксировано как blocker проверки, не скрывается.
- Stage 02.7 не начат; коммит не создавался.
