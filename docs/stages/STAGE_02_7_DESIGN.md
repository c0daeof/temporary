# NeuralWorld — Stage 02.7 Desktop Foundation — Architecture, Desktop Shell & Distribution

Версия: 2.4 (Stage 02.7.4 Windows distribution).
Базовая контрольная точка: `56fe8158fac9d3546e89402cbd433349bff01ec1`
(Stage 02.7.3 принят). Ветка: `stage/01-world-physics`.
Статус: **готово к визуальной приёмке**. Stage 02.7.1–02.7.3 (MinGW toolchain,
SDL3/ImGui dependency proof, Desktop Shell) приняты. Stage 02.7.4 формирует
production distribution `dist/windows-x64/NeuralWorld.exe` с замыканием DLL;
результаты в §13–§16. Windows runtime execution не выполнялся: первый запуск
должен выполнить пользователь. Полноценная Desktop Laboratory Stage 10 и
Windows runtime acceptance остаются впереди. Core, публичный API,
биологические правила, timestep и Core-тесты не изменялись.

Обязательное уточнение Stage 02.7: основной путь — сборка Windows x64 **из
Linux** через MinGW-w64, с получением полностью автономного каталога, из
которого `NeuralWorld.exe` запускается на чистой Windows x64 без установки
MinGW, SDL3 или Visual C++ Redistributable.

## 1. Фактическое состояние проекта

- Ветка `stage/01-world-physics`, базовая точка `56fe815` (принятый Stage
  02.7.3). Stage 02.7.4 пока не закоммичен; commit не создавался.
  Незакоммиченные изменения Stage 02.7.4: `desktop/CMakeLists.txt`,
  `tools/windows_dll_resolver.py`, `cmake/windows_system_dlls.txt`,
  `docs/PROJECT_ROADMAP.md` и обновлённый этот документ.
  `dist/windows-x64/` — сгенерированный production package, в git не
  добавляется.
- Текущий CMake minimum 3.16 (сохраняется для native); C++17; цели `nw_core`,
  `neuralworld_smoke`, `nw_tests`; CTest: `unit_tests`,
  `smoke_reproducibility`. Windows cross-build требует CMake ≥3.21 (4.2.3 в
  audited окружении), см. 4.2.
- `desktop/` содержит smoke executable и реализованный
  `neuralworld_desktop` (Stage 02.7.3). SDL3 и Dear ImGui подключаются только
  при opt-in `NEURALWORLD_BUILD_DESKTOP_DEPS` и не входят в Core/smoke.
- На момент первоначального аудита `CMakePresets.json`, toolchain-файлы,
  `vcpkg.json`/Conan отсутствовали. В Stage 02.7.1 добавлены
  `CMakePresets.json` и `cmake/toolchains/mingw-w64.cmake` (см. §13).
- `.gitignore` закрывает build-каталоги, бинарники, CMake noise, opencode
  artifacts и архивы; в Stage 02.7.1 также добавлен `dist/`.
- `nw_core` не зависит от UI/ОС/ФС/времени; 227 Core-тестов проходят.
- Публично доступны: `Simulation::world() const`, `organism_count()`,
  `organism(OrganismId)`, `tick_count()`, `physiology_tuning()`, `spawn_*`,
  `remove_organism`, `tick(Controller&)`, `state_hash`; World — width/height/
  cell/is_*/body/body_at/start_cave.
- **Нет** публичной итерации активных организмов по слотам. Desktop хранит
  собственные `OrganismId`, полученные при spawn, и читает их через
  `organism()`/`World::body()`; общий enumeration API не добавлялся.
- **Нет** `Simulation::reset()`; Desktop может пересоздать Simulation из
  Config/tuning и выполнить детерминированный spawn.
- Биологический timestep — это один полный `Simulation::tick()`; duration/dt в
  Core нет. Desktop не должен передавать время в Core.
- На момент первоначального аудита Windows toolchain не был установлен и
  cross-build не выполнялся. В Stage 02.7.1 установлен MinGW-w64 GCC 15.2.0
  (binutils 2.45.1, CRT/headers/winpthreads 14.0.0), cross-build Core/probe
  выполнен успешно (см. §13). В Stage 02.7.2 SDL3/ImGui подключены opt-in и
  собраны/слинкованы native и Windows x64 (§14). В Stage 02.7.3 реализован
  Desktop Shell с реальным окном и управлением (§15); запуск Windows PE
  по-прежнему не проверялся.
- MSVC/Visual Studio в текущем окружении отсутствует; MSVC не является
  основным путём Stage 02.7.

## 2. Предлагаемая архитектура

```
nw_core (C++17, без Desktop)
  World, Simulation, Organism, Physiology, Sensors, Controller, RNG

desktop (Desktop)
  neuralworld_smoke     — существующий, без SDL/ImGui
  neuralworld_desktop   — реализованный SDL3 + Dear ImGui Desktop Shell
    main loop           — SDL3 window/renderer, events, ImGui backends
    SimulationRunner    — Simulation ownership, fixed ticks, accumulator
    IdleController      — noexcept no-op Controller
    WorldView           — SDL texture мира + organism overlay
    control panel       — Start/Pause/Reset, speed, state/tick/organisms

tests
  Core tests (host native; без SDL/ImGui)
  Desktop runner tests (SimulationRunner без окна/Windows)

cmake/
  toolchains/mingw-w64.cmake
  Dependencies.cmake
  WindowsSystemDlls.cmake

desktop_deps_probe/
  CMakeLists.txt
  src/main.cpp
```

- Desktop читает Core только через const-интерфейсы и передаёт `Controller&` в
  `Simulation::tick()`.
- Core не знает о SDL3/ImGui/Windows/timers; SDL3/ImGui линкуются только в
  `neuralworld_desktop` (и dependency probe).
- Desktop хранит `OrganismId`, полученные при собственном spawn, и читает
  организмы через `Simulation::organism()`/`World::body()`. Новый публичный API
  для перечисления организмов не добавлялся.
- smoke и Core/tests собираются без SDL3/ImGui; opt-in default OFF.

## 3. Структура каталогов (минимальные изменения)

```
CMakeLists.txt
CMakePresets.json                 (новый)
cmake/toolchains/mingw-w64.cmake  (новый)
cmake/Dependencies.cmake          (opt-in SDL3/ImGui; probe + desktop)
cmake/WindowsSystemDlls.cmake     (временный allowlist Stage 02.7.1)
tools/windows_dll_resolver.py     (production packaging)
core/                             без изменений архитектуры
desktop/
  CMakeLists.txt                  + opt-in neuralworld_desktop/runner
  src/main.cpp                    smoke (без изменений)
  src/desktop_main.cpp            SDL3/ImGui lifecycle, event loop, UI
  src/sim_runner.h/.cpp           fixed ticks + accumulator
  src/idle_controller.h           no-op Controller
  src/world_view.h/.cpp           world texture + organism overlay
  tests/test_sim_runner.cpp       host runner tests
desktop_deps_probe/               dependency probe only
tests/                            Core tests без SDL/ImGui
dist/windows-x64/                 (генерируемый package; в .gitignore)
```

`dist/` уже добавлен в `.gitignore` в рамках Stage 02.7.1; сам
`dist/windows-x64/` остаётся генерируемым и не коммитится. Исходники
зависимостей в репозиторий не коммитятся; FetchContent кэшируется в
build-каталоге.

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
  apk add --no-cache build-base cmake ninja git python3 \
    mingw-w64-gcc mingw-w64-binutils mingw-w64-crt \
    mingw-w64-headers mingw-w64-winpthreads
  ```
  Фактические версии audited repos: GCC 15.2.0, binutils 2.45.1, CRT/headers/
  winpthreads 14.0.0. На момент первоначального дизайн-аудита установка и
  сборка не выполнялись; в Stage 02.7.1 они выполнены (см. §13).
- Основной генератор: Ninja. MSVC/Visual Studio — только дополнительный
  путь при наличии самостоятельной необходимости, не основной.

### 4.2 CMake toolchain

`cmake/toolchains/mingw-w64.cmake`:

```cmake
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)

# Sysroot не хардкодится: явный cache path, иначе автоопределение у компилятора.
set(NW_MINGW_SYSROOT "" CACHE PATH "MinGW-w64 sysroot; auto-detect if empty")
if(NOT NW_MINGW_SYSROOT)
  execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-sysroot
                  OUTPUT_VARIABLE _nw_sysroot
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(_nw_sysroot)
    set(NW_MINGW_SYSROOT "${_nw_sysroot}" CACHE PATH "" FORCE)
  endif()
endif()
if(NOT NW_MINGW_SYSROOT)
  message(FATAL_ERROR
    "MinGW-w64 sysroot не определён. Укажите NW_MINGW_SYSROOT по фактическому "
    "toolchain (например, из -print-search-dirs/каталога установки).")
endif()
foreach(_nw_dir include lib)
  if(NOT EXISTS "${NW_MINGW_SYSROOT}/${_nw_dir}")
    message(FATAL_ERROR "Некорректный MinGW-w64 sysroot: ${NW_MINGW_SYSROOT}")
  endif()
endforeach()

set(CMAKE_FIND_ROOT_PATH "${NW_MINGW_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
```

- Проверять при конфигурации: `-dumpmachine` даёт
  `x86_64-w64-mingw32`; `-print-sysroot` может быть пустым на части
  дистрибутивов. Тогда sysroot берётся из `NW_MINGW_SYSROOT` или
  выводится/проверяется по фактическому `-print-search-dirs` и установленному
  каталогу компилятора. Жёстко зашитый `/usr/x86_64-w64-mingw32` запрещён; при
  неоднозначности конфигурация завершается ошибкой с требованием указать путь.
- Версии CMake: native Linux конфигурации сохраняют project minimum 3.16 и
  собираются без presets. Windows cross-build Stage 02.7 использует presets
  со schema version 3: configure/build/test presets и поле `toolchainFile`.
  Минимально необходимое сочетание — **CMake 3.21** (version 2 presets с
  build/test появились в 3.20, а `toolchainFile` — в 3.21). В audited
  окружении используется и фиксируется **CMake 4.2.3**; более новые
  возможности (workflow/package presets v6, `$schema` v8, `include`) не
  используются и минимум не повышают. В Windows toolchain/preset добавляется
  проверка `CMAKE_VERSION VERSION_LESS 3.21` → `FATAL_ERROR`. Таким образом,
  3.16 — минимум только для native, а Windows workflow требует ≥3.21.
- Windows target: `-O2 -DNDEBUG` (Release); Debug — `-O0 -g` локально, не
  упаковывается.
- Host Core/tests собираются отдельно нативным GCC/Clang без toolchain-файла.

### 4.3 Зависимости и фиксация версий

- **FetchContent** с pinned commit SHA для SDL3 и Dear ImGui; версии
  централизуются в `cmake/Dependencies.cmake` (`NW_SDL3_GIT_TAG`,
  `NW_IMGUI_GIT_TAG` как SHA, не плавающие ветки).
- SDL3: upstream `https://github.com/libsdl-org/SDL.git`, release
  **3.4.22**, commit **`4efb4a0d95e8187a77f2574d197e6843e483c5bf`**.
  Официальный CMake, **shared** (`SDL_SHARED=ON`, `SDL_STATIC=OFF`,
  `SDL_TEST_LIBRARY=OFF`, `SDL_TESTS=OFF`, `SDL_EXAMPLES=OFF`,
  `SDL_INSTALL=OFF`) для получения `SDL3.dll`/`libSDL3.so`.
- Dear ImGui: upstream `https://github.com/ocornut/imgui.git`, release
  **v1.93.1**, commit **`1ddd7ee13d12cf2663ca175141e38398fab39711`**.
  Локальный static target `nw_imgui`: `imgui.cpp`, `imgui_draw.cpp`,
  `imgui_tables.cpp`, `imgui_widgets.cpp`,
  `backends/imgui_impl_sdl3.cpp`, `backends/imgui_impl_sdlrenderer3.cpp`.
- В 02.7.2 используются только FetchContent-источники; system/offline override
  (`NW_USE_SYSTEM_SDL3`/`NW_IMGUI_DIR`) не реализованы.
- Native Linux сборка SDL3 требует X11/Wayland development headers
  (`libx11-dev`, `libxext-dev`, `libxrandr-dev`, `libxcursor-dev`,
  `libxi-dev`, `libxfixes-dev`, `libxscrnsaver-dev`, `libxtst-dev`,
  `libxkbcommon-dev`, `wayland-dev`, `wayland-protocols`, `libdecor-dev`,
  `libdrm-dev`, `mesa-dev` в audited Alpine). Windows cross-build использует
  только MinGW-w64 sysroot.
- Opt-in: `NEURALWORLD_BUILD_DESKTOP_DEPS` (default **OFF**). При OFF CMake не
  загружает SDL3/ImGui и не включает Desktop targets; при ON подключаются
  `cmake/Dependencies.cmake`, `neuralworld_desktop` и
  `desktop_deps_probe`. Отдельная `NEURALWORLD_BUILD_DESKTOP_GUI` не
  вводилась.
- Отклонено как основной путь: vcpkg manifest (bootstrap/backend packaging),
  git submodules (вес/submodule workflow). Допустимы как fallback.

### 4.4 Host и Windows targets

- Native host: `nw_core`, `nw_tests`, `neuralworld_smoke`; все 227 Core-тестов
  запускаются на Linux.
- Windows cross: `nw_core` и `neuralworld_desktop` собираются для Windows x64.
  Текущая реально проверенная Desktop-зависимостная цель —
  `neuralworld_desktop_deps_probe`; Desktop executable проверен cross-build и
  PE import audit.
- `nw_tests.exe` может быть собран отдельно для запуска на чистой Windows (не
  входит в dist).
- Opt-in targets: `neuralworld_desktop`, `neuralworld_desktop_deps_probe`,
  `nw_desktop_runner_tests`; при выключенной опции они отсутствуют.
- GUI/dependency presets по умолчанию выключены; Core/tests не получают
  SDL3/ImGui. Это обязательная проверка независимости.
- Фактические presets Stage 02.7.1–02.7.3:
  - `linux-native` — host GCC/Clang, Release, Desktop deps OFF;
  - `windows-x64-mingw-core` — MinGW/Ninja, Release, Desktop deps OFF;
  - `linux-native-desktop-deps` — host GCC/Clang, Release, SDL3/ImGui ON;
  - `windows-x64-mingw-desktop-deps` — MinGW/Ninja, Release, SDL3/ImGui ON.
- Команды dependency proof:
  ```sh
  cmake --preset linux-native
  cmake --build --preset linux-native -j 4
  ctest --preset linux-native

  cmake --preset linux-native-desktop-deps
  cmake --build --preset linux-native-desktop-deps -j 4

  cmake --preset windows-x64-mingw-desktop-deps
  cmake --build --preset windows-x64-mingw-desktop-deps -j 4
  ```
  Windows GUI/probe EXE нельзя запустить на Linux без Wine; Clean Windows
  проверка — отдельный обязательный шаг.

### 4.5 Reproducibility

- Pinned dependency SHAs, фиксированные MinGW-w64, CMake 4.2.3 (Windows
  workflow, minimum 3.21) и Ninja, Release preset.
- `FETCHCONTENT_UPDATES_DISCONNECTED`/`FETCHCONTENT_SOURCE_DIR_*` для offline
  воспроизводимости.
- Bit-for-bit PE и содержимого каталога пакета не заявляется; проверяется
  воспроизводимость состава, версий и поведения.

## 5. Self-contained Windows package

### 5.1 Требуемая структура

```
dist/windows-x64/
  NeuralWorld.exe
  SDL3.dll
  libstdc++-6.dll        # если импортируется (dynamic MinGW runtime)
  libgcc_s_seh-1.dll     # если импортируется
  libwinpthread-1.dll    # если импортируется (posix threads)
  manifest.json
```

- Точный набор DLL определяется фактическими импортами, а не предположениями.
- Текущий Desktop Shell не использует config/assets; они не добавляются в
  пакет. Если приложение начнёт их читать, validator должен требовать их
  наличие.
- Windows system DLLs не копируются.
- Пользователь копирует весь каталог на Windows x64 и запускает
  `NeuralWorld.exe` двойным щелчком; никаких MinGW/SDL3/VC++ Redist установок
  вручную.
- MinGW runtime выбирается **dynamic** по умолчанию; SDL3 — shared. Допустим
  будущий static-вариант (`-static-libgcc -static-libstdc++`, static SDL3) как
  альтернатива, но Stage 02.7 фиксирует dynamic runtime + bundled DLLs.

### 5.2 Рекурсивное комплектование DLL

Пакетирование считается корректным только при замыкании **всех транзитивных
PE-импортов**. Проверки только непосредственных импортов `NeuralWorld.exe`
недостаточно. Реализованный механизм — CMake target `package-windows` +
`tools/windows_dll_resolver.py`, а не только `install(RUNTIME_DEPENDENCIES)`:

1. Собрать staging-каталог пакета и скопировать туда `NeuralWorld.exe`
   (а также `config/`/`assets/`, если они входят в контракт приложения; текущий
   Desktop Shell их не использует).
2. Построить граф зависимостей из **обычных и delay-load** импортов
   `NeuralWorld.exe`. Обычные импорты извлекаются через
   `x86_64-w64-mingw32-objdump -p` (`DLL Name:`); delay-load — через
   PE-парсер (5.2.1), а не по неинтерпретированному data directory.
3. Каждую зависимость отнести ровно к одной категории:
   - **Windows system DLL** — только точное совпадение имени (case-insensitive,
     без wildcard) с конечным версионируемым allowlist в
     `cmake/WindowsSystemDlls.cmake`.
     Начальный набор: `KERNEL32.dll`, `USER32.dll`, `GDI32.dll`,
     `SHELL32.dll`, `OLE32.dll`, `OLEAUT32.dll`, `ADVAPI32.dll`,
     `WS2_32.dll`, `IMM32.dll`, `SETUPAPI.dll`, `VERSION.dll`, `WINMM.dll`,
     `DXGI.dll`, `D3D11.dll`, `MSVCRT.dll`. Не копировать; любое расширение
     allowlist — только после проверки фактических импортов и review.
   - **API-set DLL** — только `api-ms-win-*.dll` и `ext-ms-win-*.dll`.
     Отдельная категория Windows-provided контрактов; не копировать и явно
     фиксировать в отчёте как API-set.
   - **Обычная DLL** — всё остальное. Разрешать только из явно заданных
     каталогов: SDL3 build/install location и Windows cross-toolchain
     (sysroot/compiler libexec, полученные из фактического toolchain).
     Запрещены CWD, `PATH`, `/usr/lib`, `/lib` и прочие Linux host-каталоги.
     Уже присутствующая в staging DLL используется только для дедупликации
     после того, как её источник разрешён по этим каталогам; отдельного поиска
     по staging нет.
4. Неизвестная DLL **никогда** не считается системной автоматически. Если она
   не входит в system allowlist, не соответствует API-set и не найдена в
   разрешённых каталогах — packaging останавливается.
5. Каждую найденную и скопированную DLL поставить в очередь и **рекурсивно**
   проверить её обычные и delay-load импорты тем же алгоритмом.
   Дедуплицировать по каноническому имени/пути и корректно обрабатывать циклы.
6. До копирования проверять архитектуру PE: `PE32+`, machine `0x8664`
   (x86-64). Отклонять PE32/i386, ARM64 и любые ELF-файлы. Зависимость должна
   быть совместима по архитектуре с EXE.
7. Не записывать в пакет абсолютные Linux-пути; использовать только имена DLL
   и относительные пути пакета.
8. После обхода всего графа проверить замыкание: каждый обычный и delay-load
   импорт каждого PE в пакете либо Windows system/API-set, либо присутствует
   в пакете с той же архитектурой. Неизвестная, неразрешённая или
   несовместимая DLL **останавливает packaging** с диагностикой: имя
   зависимости, тип (`import`/`delay-load`), полная цепочка
   (`EXE -> SDL3.dll -> ...`), где искали и почему не разрешена. Ненулевой код
   возврата; итоговый пакет и признак успеха не создаются.
9. MinGW runtime DLL (`libstdc++-6.dll`, `libgcc_s_seh-1.dll`,
   `libwinpthread-1.dll`) копируются **только на основании фактических
   обычных или delay-load импортов**, а не безусловно. Если runtime
   статически слинкован или импорта нет, DLL в пакет не попадает. Список в
   5.1 — иллюстративный, а не обязательный.
10. Результатом packaging является только проверенный каталог
    `dist/windows-x64`, готовый к непосредственному запуску на Windows x64;
    архив/ZIP не формируется.

#### 5.2.1 Delay-load imports и возможности binutils

- Проверено на host: GNU objdump (GNU Binutils) 2.45.1 поддерживает PE
  (`pei-x86-64`) и в `-p` печатает строку `Entry d ... Delay Import
  Directory`, но не гарантирует интерпретацию имён delay-load зависимостей.
  Отдельного надёжного флага `--delay-import` у audited objdump нет.
- Поэтому resolver и validator обязаны дополнительно читать PE Data Directory
  entry 13 (`IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT`). Если entry 13 ненулевой,
  используется небольшой PE-парсер на Python 3 stdlib (python3 уже входит в
  bootstrap): разбор DOS/PE headers, optional header, data directories,
  секций RVA→file offset, descriptor-ов delay-load, RVA/VA-атрибутов и имён
  DLL. Без `pefile` и без новых зависимостей.
- Парсер обязан обрабатывать все descriptors до нулевого, проверять границы
  RVA/файла и падать fail-closed при любой неоднозначности. Ненулевой entry
  13 при невозможности надёжно извлечь имена — ошибка packaging, а не
  предположение об отсутствии зависимостей.
- Если entry 13 равен нулю, delay-load импортов нет; это фиксируется в
  диагностике. Обычные импорты при этом всё равно проверяются через objdump.
- Альтернатива при недоступности Python-парсера — не пропускать проверку, а
  остановить packaging с требованием ручного аудита/обновления инструмента;
  молчаливое принятие delay-load зависимостей запрещено.

`install(RUNTIME_DEPENDENCIES)`/`file(GET_RUNTIME_DEPENDENCIES)` доступны в
CMake 4.2.3 (audited help), но разрешение PE-зависимостей при cross-build с
Linux и поиск MinGW/SDL3 DLL не проверены; поэтому не делать их единственным
механизмом. Их можно применить после отдельной проверки.

### 5.3 Автоматический package validator

Автоматический validator, вызываемый внутри `package-windows` до публикации,
получает staging-каталог и manifest ожидаемого состава текущей сборки.
Проверка независима от шага копирования и завершается ненулевым кодом при
любом нарушении:

- `NeuralWorld.exe` существует, является обычным непустым файлом.
- Обязательная конфигурация присутствует, если приложение её использует
  (`config/default.cfg` и обязательные `assets/`); текущий Desktop Shell не
  использует config/assets, поэтому они не требуются.
- Все PE-файлы (`.exe`, `.dll`) имеют архитектуру x86-64 (`PE32+`, machine
  `0x8664`); отсутствуют PE другой архитектуры.
- Рекурсивно разрешены все внешние DLL-зависимости, включая **delay-load
  imports**: для каждого PE каждый обычный и delay-load импорт либо Windows
  system/API-set, либо присутствует в пакете; список неразрешённых пуст.
- Для каждого PE независимо проверяется entry 13
  (`IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT`): при ненулевом значении delay-load
  descriptors разбираются тем же fail-closed PE-парсером (5.2.1), даже если
  обычные импорты уже разрешены. Ненулевой entry при ошибке разбора —
  ошибка validator.
- Отсутствуют Linux ELF-файлы и библиотеки: проверяются ELF magic, имена
  `*.so`, `*.so.*` и отсутствие Linux host-путей.
- Отсутствуют устаревшие файлы предыдущей сборки: фактический набор файлов
  сверяется с manifest текущей сборки; лишний, неожиданный или отсутствующий
  обязательный файл — ошибка. Это исключает stale DLL и старые артефакты.
- Диагностика перечисляет все нарушения; при ошибке пакет не считается
  успешным, новый `dist/windows-x64` не публикуется, а существующий
  published-пакет не заменяется.

### 5.4 Конфигурация и пути

- Desktop определяет каталог EXE через `SDL_GetBasePath()` (или WinAPI
  `GetModuleFileNameW`); config — `<base>/config/default.cfg`, assets —
  `<base>/assets/`.
- Запуск из другой рабочей директории и через ярлык не должен ломать пути.
- `config/default.cfg` автоматически копируется в package.
- Поведение при отсутствии/повреждении config: явная ошибка запуска и
  ненулевой код возврата; не подменять seed/настройки скрытыми defaults.
  Сообщение показывается до/в GUI.
- Config в Core не добавляется; Core получает уже прочитанный текст/Config.

### 5.5 Target `package-windows` и безопасная публикация

- CMake custom target `package-windows` зависит от `neuralworld_desktop` и
  вызывает `tools/windows_dll_resolver.py` для production staging, проверки и
  публикации `dist/windows-x64`.
- Все генерируемые пути находятся только внутри `dist/`:
  `dist/windows-x64` (published), `dist/.windows-x64-staging-<id>` (новая
  сборка), `dist/.windows-x64-backup-<id>` (предыдущий рабочий пакет).
  Исходники, конфигурации проекта, кэш сборки и пользовательские данные вне
  `dist/` не затрагиваются.
- Каждый staging и backup содержит manifest сгенерированного пакета; его
  отсутствие или несовпадение делает состояние неоднозначным (5.5.1).
- Перед операциями проверить канонические пути (realpath) и запретить
  symlink/junction для published/staging/backup. Если путь физически выходит
  за `dist/` или является ссылкой — packaging завершается ошибкой, ничего не
  удаляя.
- Запуски packaging сериализуются lock-файлом внутри `dist/`; lock берётся
  **до** recovery и любых изменений, при занятом lock новый запуск
  завершается ошибкой, не трогая staging/published/backup. Детали — 5.5.1.
- Recovery выполняется только владельцем lock и только по однозначным
  состояниям; при неоднозначности — ошибка без удаления потенциально чужих
  данных (5.5.1).
- **Staging:** Windows Release собирается и копируется в новый staging;
  существующий `dist/windows-x64` не изменяется и не удаляется на этом этапе.
- **Проверка:** staging проходит полный validator из 5.3. При ошибке staging
  удаляется, а существующий `dist/windows-x64` остаётся нетронутым.
- **Резервирование:** только после успешной проверки staging предыдущий
  `dist/windows-x64` переименовывается в backup внутри `dist/`.
- **Публикация:** staging переименовывается в `dist/windows-x64`.
- **Восстановление:** если переименование staging→published не удалось,
  удаляется только возможный частичный published-путь, затем backup
  переименовывается обратно в `dist/windows-x64`. Если восстановление тоже
  не удалось, backup и staging сохраняются, возвращается ошибка с точными
  путями; backup не удаляется.
- **Очистка backup:** только после успешной публикации. Если удаление backup
  не удалось, пакет уже опубликован и валиден; выводится предупреждение, а
  backup остаётся для ручной очистки.
- **Атомарность:** staging и backup находятся на том же filesystem под
  `dist/`, поэтому каждый `rename` в пределах `dist/` атомарен на уровне
  namespace (POSIX). Пара `published→backup` + `staging→published` не является
  одной атомарной транзакцией. На POSIX переименование в непустой каталог не
  заменяет его, поэтому backup-шаг обязателен. На Windows-host семантика
  rename может отличаться; при ошибке действует восстановление выше.
- **Аварийное завершение процесса:**
  - до backup-переименования — published не изменён, staging можно удалить при
    следующем запуске;
  - между backup и публикацией — published отсутствует, backup существует;
    следующий запуск восстанавливает backup в published;
  - после публикации, но до удаления backup — published существует, backup
    существует; следующий запуск валидирует published и, если он валиден,
    удаляет backup; если published невалиден, ничего не удаляет и требует
    ручного разбора;
  - при нескольких/неоднозначных backup/staging — fail с диагностикой, без
    угадывания и без удаления.
- Повторный запуск идемпотентен: published-набор строго соответствует
  manifest текущей успешной сборки, stale DLL/файлов нет. Если публикация не
  удалась и остался предыдущий пакет, отчёт явно помечает его как предыдущую
  успешную сборку, а не как результат текущего запуска.
- ZIP/архив не формируется: результат packaging — проверенный каталог
  `dist/windows-x64`, готовый к непосредственному запуску.
- Debug не упаковывается; при необходимости отдельный `dist/windows-x64-debug`.

#### 5.5.1 Lock-файл и recovery после аварийного завершения

- Lock — обычный файл `dist/.package-windows.lock`; открывается с
  `O_CREAT|O_RDWR|O_NOFOLLOW`, права `0600`, затем берётся
  `flock(fd, LOCK_EX|LOCK_NB)`. Если lock уже удерживается активным
  процессом (`EWOULDBLOCK`), packaging завершается ошибкой с диагностикой
  владельца и **не изменяет/не удаляет** staging, published или backup.
- Lock-файл **никогда не удаляется** packaging-ом. Активное удержание
  определяется ядром через `flock`, а не PID/временем; освобождение —
  `flock(LOCK_UN)` + `close`. При аварийном завершении процесса/reboot ядро
  снимает блокировку автоматически, поэтому оставшийся файл не считается
  stale-lock и не требует удаления.
- Перед взятием lock проверяются canonical path внутри `dist/`, отсутствие
  symlink и обычный тип файла. Если ФС не поддерживает надёжный advisory
  lock (например, сетевой mount), packaging завершается ошибкой; fallback на
  удаление lock по PID/возрасту запрещён. `dist/` предполагается локальным.
- После успешного `flock` в файл пишутся диагностические поля (PID, время
  старта процесса, boot id, hostname, token). Они нужны только для
  сообщения об ошибке и никогда не используются для принудительного
  снятия чужого lock.
- Начальное состояние первой упаковки: `dist/` существует и содержит только
  постоянный `.package-windows.lock`, а published/staging/backup отсутствуют.
  Это допустимое состояние, а не неоднозначность: recovery — no-op, после
  чего создаётся новый staging.
- Только владелец lock выполняет recovery и любые изменения в `dist/`.
  Recovery не удаляет и не переименовывает данные, если состояние
  неоднозначно. Допустимые однозначные состояния:
  - только published — нормальное состояние, ничего не делать;
  - только staging (published/backup отсутствуют) — прерывание до
    резервирования; удалить staging и продолжить;
  - published + staging, backup отсутствует — прерывание до резервирования;
    удалить staging, published сохранить;
  - только backup (published/staging отсутствуют) — восстановить backup в
    published;
  - backup + staging, published отсутствует — прерывание между backup и
    публикацией; восстановить backup в published; staging не публиковать и
    удалить только после успешного восстановления;
  - published + backup, staging отсутствует — прерывание после публикации до
    очистки backup; прогнать validator по published; если published валиден —
    удалить backup, иначе ошибка без удаления;
  - published + backup + staging, несколько staging/backup, неизвестные
    элементы с зарезервированными именами, symlink/junction или отсутствие
    ожидаемого manifest в staging/backup — **неоднозначность**: ошибка,
    ничего не удалять и не переименовывать.
- Удаление staging/backup разрешено только при наличии ожидаемого manifest;
  иначе state неоднозначен и ничего не удаляется.
- Восстановление выполняется только `rename` внутри `dist/`. Если целевой
  published уже существует или `rename` не удался, возвращается ошибка;
  backup и staging сохраняются.
- Ошибка recovery не должна маскироваться продолжением сборки: target
  завершается ненулевым кодом, а отчёт содержит состояние путей и путь к
  lock-файлу.

### 5.6 Проверка на чистой Windows x64

Обязательный acceptance-step. Использовать отдельную копию пакета для
негативных проверок, не изменяя исходный `dist/windows-x64`:

- **Clean environment:** Windows 10/11 x64 VM/хост без MinGW, SDL3, Visual C++
  Redistributable и без ручного копирования DLL. До запуска убедиться, что
  `libstdc++-6.dll`/`libgcc_s_seh-1.dll`/`libwinpthread-1.dll`/`SDL3.dll`
  отсутствуют в системе/PATH.
- **Запуск из каталога пакета:** перейти в каталог с `NeuralWorld.exe` и
  запустить его; окно открывается, config загружается, SDL3 инициализируется,
  карта/почва/организмы отображаются, missing DLL errors отсутствуют.
- **Запуск из другой рабочей директории:** запустить EXE по полному пути из
  другого каталога (например, `C:\` или домашнего каталога) и через ярлык;
  config/assets находятся относительно EXE, поведение совпадает.
- **Отсутствующий config:** во временной копии пакета убрать
  `config/default.cfg`; ожидается явное сообщение об ошибке и ненулевой код
  возврата, без скрытых defaults и без падения с невнятной ошибкой.
- **Повреждённый config:** во временной копии заменить config на
  синтаксически некорректный/усечённый; ожидается явная диагностика и
  ненулевой код возврата; приложение не запускает симуляцию с частично
  прочитанными настройками.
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
  - clamp одного `wall_dt` (например, 0.25 s), чтобы кадровый сбой не
    превращался в лавину ticks;
  - `accumulator_ticks_ += wall_dt * base_rate * speed_`;
  - `budget_ticks = floor(accumulator_ticks_)`;
  - `ticks = min(budget_ticks, max_ticks_per_frame)`;
  - `accumulator_ticks_ -= ticks`;
  - если `accumulator_ticks_ > max_accumulated_ticks` (например, 1 s
    эквивалент), ограничить его этим значением и зафиксировать отброшенный
    избыток как presentation-диагностику;
  - выполнить ровно `ticks` полных `sim_.tick(controller_)`;
  - `Status` error → остановить run, показать ошибку, не продолжать.
- Политика accumulator:
  - каждый **выполняемый** биологический tick — полный; внутри пачки ticks
    не пропускаются и не объединяются, частичных ticks нет;
  - `max_ticks_per_frame` (например, 256/512) ограничивает задержку UI. Если
    budget больше лимита, симуляция **отстаёт от wall-clock**, а не догоняет
    его скачком;
  - `max_accumulated_ticks` ограничивает backlog. При переполнении
    отбрасывается только избыточное накопленное wall-time (ещё не начатые
    ticks), а не выполняется частичный tick. Это явно документированная
    Desktop-политика; Core не меняется и о ней не знает;
  - детерминизм: при одинаковых initial state, tuning, Controller и
    **одинаковом числе фактически выполненных ticks** `state_hash` одинаков,
    независимо от FPS/speed/разбиения на кадры. Разное число ticks может
    возникнуть из-за ограничений accumulator; это не нарушение Core-
    детерминизма.
- Start: `running_=true`, accumulator=0, без догоняния паузы.
- Pause: `running_=false`, accumulator=0.
- Reset: пересоздать Simulation из Config/tuning, повторный детерминированный
  demo spawn; tick_count=0, accumulator=0, Controller reset.
- Speed presets (0.25×…8×) влияют только на accumulator.
- Реализация Stage 02.7.3: `desktop/src/sim_runner.h/.cpp`; константы
  `kBaseTicksPerSecond=30`, `kMaxTicksPerFrame=256`, Demo-population=8,
  `desktop/tests/test_sim_runner.cpp`. Reset оставляет runner paused.

### 6.3 Controller

- Desktop-only `IdleController : Controller`, `noexcept`, stateless,
  `ActionCommand{MoveDir::None}`; не pseudo-intelligence.
- Controller передаётся в каждый `tick`, не хранится в Simulation.
- При нескольких ticks за кадр вызывается на каждый полный tick.
- Будущий neural Controller заменит IdleController без изменения Core.

### 6.4 Детерминизм

Одинаковые initial state, tuning, Controller и **фактически выполненное число
ticks** → одинаковый `state_hash`, независимо от FPS/speed/разбиения на
кадры. Speed/FPS и политика ограничения accumulator определяют только число
выполненных ticks к данному wall-clock моменту; при отставании число ticks
меньше, но каждый выполненный tick остаётся полным.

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
- `desktop_runner_tests` (host, без окна): paused→0 ticks; Start/Pause/Reset;
  одинаковое число ticks при разных FPS/speed → одинаковый hash; Reset
  tick0/initial hash; cap/accumulator; при превышении лимита выполняется только
  допустимое число полных ticks, backlog ограничивается, частичных/объединённых
  ticks нет; tick error stop.
- GUI smoke: `neuralworld_desktop --frames N` завершает приложение после N
  кадров; реальный X11 запуск проверен. Dummy video driver не считается
  визуальной проверкой.
- Dependency check: SDL3/ImGui только в opt-in `neuralworld_desktop`,
  `neuralworld_desktop_deps_probe`; `nw_core`/`nw_tests` не содержат Desktop
  include/link; default presets не загружают SDL3/ImGui.
- Determinism: одинаковый total ticks при разных speed/кадрах → одинаковый hash.
- Package check: рекурсивный objdump-аудит всех PE и транзитивных импортов,
  включая delay-load (PE data directory 13), все non-system DLL в dist,
  PE32+ x86-64 только, нет Linux ELF/`.so`, config/assets на месте;
  отсутствие stale-файлов по manifest; при ошибке новый пакет не публикуется,
  предыдущий рабочий пакет сохраняется/восстанавливается.
- Packaging recovery: имитация сбоя после backup-переименования и после
  публикации; проверка восстановления предыдущего пакета и удаления backup
  только после успешной публикации.
- `test_packaging_lock_recovery` (host, temp `dist/`, без реальной Windows
  сборки):
  - конкурентный процесс не получает занятый lock и не изменяет `dist/`;
  - оставшийся lock-файл после завершения владельца не препятствует новому
    запуску (`flock` снимается ядром);
  - symlink вместо lock-файла приводит к безопасному отказу без удаления
    цели symlink;
  - неоднозначные состояния recovery (несколько staging/backup, неизвестные
    элементы, отсутствие manifest) не изменяют данные;
  - crash-состояния восстанавливаются по правилам §5.5.1: до резервирования,
    между backup и публикацией, после публикации до очистки backup; backup
    удаляется только после успешной публикации.
- `test_pe_delay_parser` (host, Python 3 stdlib, без Windows/MinGW): CTest
  прогоняет PE delay-load parser по checked-in fixtures
  `tests/fixtures/pe_delay/` и сверяет результат с ожидаемым JSON. Fixtures
  проверяют только разбор PE, без графа зависимостей:
  - entry 13 равен нулю — delay-load импортов нет;
  - корректный RVA-based descriptor с одним DLL;
  - корректный VA-based descriptor (проверка преобразования VA/RVA);
  - несколько descriptors и повторяющиеся DLL в них;
  - descriptor/name RVA на границе секции и переход RVA→file offset между
    секциями;
  - повреждённые PE: усечённые DOS/PE/optional headers, неверный data
    directory, RVA descriptor вне файла, name RVA вне файла, незавершённая
    строка имени, отсутствие нулевого terminator у таблицы descriptors,
    неверные attributes, 32-bit overflow/усечение VA, entry 13 ненулевой при
    усечённой таблице.
  Валидные fixtures должны давать точный список DLL; повреждённые — fail
  closed с диагностикой и без падения/зависания. Fixtures генерируются
  воспроизводимо, без сети и без Windows toolchain.
- `test_dependency_resolver` (host, синтетический граф без реальных PE):
  - циклическая зависимость `A.dll → B.dll → A.dll`: обход завершается,
    каждая DLL обрабатывается один раз, цикл не приводит к бесконечности;
  - общая транзитивная DLL: `EXE → A.dll`, `EXE → B.dll`, `A.dll → Shared.dll`,
    `B.dll → Shared.dll`; `Shared.dll` копируется/учитывается ровно один раз,
    цепочки диагностики сохраняются;
  - смешанные ordinary и delay-load рёбра используют один и тот же resolver
    и одну и ту же дедупликацию.
- Package validator fixtures: delay-only зависимость, отсутствующая в
  staging → fail; та же зависимость с совпадающим x86-64 DLL → pass;
  повреждённая delay-load таблица → fail.

### Визуально/вручную

- Clean Windows x64: запуск EXE без MinGW/SDL3/VC++ Redist.
- Окно, карта/почва/организмы, Start/Pause/Reset, speed, tick/live count.
- Запуск из каталога пакета, из другой рабочей директории и через ярлык;
  config найден относительно EXE.
- Негативные проверки на копии пакета: отсутствующий config и повреждённый
  config дают явную ошибку и ненулевой код возврата.

### Критерии приёмки Stage 02.7

- Linux→Windows x64 cross-build (MinGW-w64) проходит.
- `dist/windows-x64` содержит EXE, все non-system DLL, config/assets;
  package validator подтверждает x86-64 PE, полное замыкание обычных и
  delay-load зависимостей, отсутствие ELF/`.so` и stale-файлов.
- `package-windows` идемпотентен, не оставляет stale DLL, при ошибке не
  публикует новый пакет, сохраняет или восстанавливает предыдущий рабочий
  пакет и не удаляет данные вне выделенных путей `dist`; backup удаляется
  только после успешной публикации.
- Clean Windows x64: EXE запускается из каталога пакета и из другой рабочей
  директории, без MinGW/SDL3/VC++ Redist; мир отображается; config
  загружается; DLL errors отсутствуют.
- Отсутствующий и повреждённый config дают явную ошибку и ненулевой код
  возврата без скрытых defaults.
- Start/Pause/Reset и speed работают.
- Speed/FPS не меняют state после одинакового total ticks.
- Host/Windows Core tests проходят; GUI OFF build проходит без SDL/ImGui.
- `test_pe_delay_parser` проходит на всех валидных и повреждённых fixtures;
  `test_dependency_resolver` проходит циклы и общие транзитивные DLL;
  `test_packaging_lock_recovery` подтверждает lock/recovery-сценарии;
  package validator корректно отклоняет неразрешённую delay-load зависимость.
- Core не содержит Desktop-зависимостей; Stage 03/10/11 не изменены.
- Визуальные пункты подтверждены вручную/скриншотом.

## 10. Риски и открытые вопросы

1. **Cross-build проверен для Core/probe/deps-probe**: MinGW-w64 установлен,
   Windows x64 cross-build успешен (§13, §14). Clean Windows отсутствует;
   выполнение PE на Windows не проверено. Это остаётся blocker для
   runtime-критериев Stage 02.7.
2. **Версии SDL3/ImGui — зафиксированы**: SDL3 3.4.22 и ImGui v1.93.1 с
   полными SHA; compile/link обоих backends проверен native и MinGW. GUI пока
   не реализован.
3. **Cross-PE dependency resolution**: надёжность `install(RUNTIME_DEPENDENCIES)`
   на Linux→PE не подтверждена; рекомендуется рекурсивный
   objdump+`-print-file-name` packager с отдельным validator, явной
   классификацией system/API-set/ordinary DLL и fail-closed разбором
   delay-load imports (objdump 2.45.1 не даёт надёжного готового вывода имён).
4. **MinGW runtime model**: dynamic vs static; выбран dynamic + bundled DLL.
   В Stage 02.7.1 фактические импорты probe подтвердили цепочку
   `B.dll -> libstdc++-6.dll -> libgcc_s_seh-1.dll -> libwinpthread-1.dll`;
   для будущего Desktop-приложения импорты всё ещё нужно проверять заново.
5. **Read-only enumeration API** (`organism_at_slot`) не утверждён.
6. **Demo initial population/reset** (8 организмов, default tuning) не утверждён.
7. **Presentation constants** base ticks/sec, max ticks/frame, clamps, speed
   presets — выбрать после UX/измерений; не биологические.
8. **CMake minimum/presets — решено:** native сохраняет 3.16 без presets;
   Windows Stage 02.7 использует presets schema v3 (`toolchainFile`,
   configure/build/test) и требует 3.21+ (pinned 4.2.3). Проверка версии
   выполняется в Windows toolchain/preset.
9. **Config missing/corrupt:** предложен явный fail; подтвердить UX.
10. **Clean Windows verification**: нужен Windows x64 VM с сетевым/offline
    доступом; иначе Stage 02.7 Windows-критерий BLOCKED.
11. **Ветка/коммит**: работа в `stage/01-world-physics`; integration commit
    Stage 02.1–02.6d уже есть; ветка Stage 02.7 — решение владельца.

## 11. Пошаговый план реализации Stage 02.7

1. **Core read-only API:** `Simulation::organism_at_slot` + tests; tick/physics
   не менять.
2. **Cross toolchain:** `cmake/toolchains/mingw-w64.cmake`, presets, MinGW
   packages; проверить `x86_64-w64-mingw32-g++` и PE target; CMake ≥3.21 gate;
   определить/проверить фактический sysroot без хардкода пути.
3. **Dependencies:** `cmake/Dependencies.cmake`, pinned SDL3/ImGui; SDL3 shared;
   ImGui static + backends; Core/tests остаются dependency-free. Opt-in
   интеграция и compile/link proof выполнены в Stage 02.7.2; GUI target
   реализован в 02.7.3.
4. **SimulationRunner + IdleController:** time model, Start/Pause/Reset/speed,
   caps; Desktop runner tests (fake clock). Выполнено в 02.7.3.
5. **GUI shell:** SDL3 window/renderer, ImGui SDL3+SDLRenderer3, main loop.
   Выполнено в 02.7.3 (Desktop Shell).
6. **WorldView/UI:** texture map, organism overlay, basic panel, controls.
   Базовый вариант выполнен в 02.7.3; расширения — Stage 10.
7. **Packaging:** `tools/windows_dll_resolver.py`, `package-windows`,
   `cmake/windows_system_dlls.txt`, рекурсивный обычный+delay-load DLL audit,
   `test_pe_delay_parser` + fixtures, `test_dependency_resolver`,
   `test_packaging_lock_recovery`, staging + validate + backup/restore
   публикация, lock/recovery, config/assets; ZIP не создаётся.
8. **Windows validation:** clean Windows x64 run, DLL/config checks, Core tests,
   visual checks; зафиксировать версии/ограничения.
9. **Docs/report:** `DESKTOP.md`, `STAGE_02_7_REPORT.md`.

## 12. Ограничения этого аудита

- Core, публичный API, биологические правила, timestep, детерминизм и
  Core-тесты не изменялись; resolver-тесты (`tools/test_windows_dll_resolver.py`)
  дополнялись. Фактические изменения Stage 02.7.1: `.gitignore`,
  `CMakeLists.txt`; добавлены `CMakePresets.json`,
  `cmake/toolchains/mingw-w64.cmake`, `cmake/windows_system_dlls.txt`,
  `probe/` (probe executable, A/B/C и cycle fixtures),
  `tools/windows_dll_resolver.py`, `tools/test_windows_dll_resolver.py`;
  обновлён этот документ.
- Stage 02.7.2 дополнительно: opt-in `NEURALWORLD_BUILD_DESKTOP_DEPS`,
  `cmake/Dependencies.cmake`, `desktop_deps_probe/`, два dependency presets;
  Core, биология и Core-тесты не менялись.
- Stage 02.7.3 дополнительно: `neuralworld_desktop`, `SimulationRunner`,
  `WorldView`, SDL3/ImGui lifecycle и runner tests; real GUI/window проверены
  native на X11. Windows x64 cross-build и PE imports проверены, Windows runtime
  не проверялся.
- Production packaging, delay-load parser, lock/recovery и production validator
  не реализованы. `dist/windows-x64/` — только proof-пакет Stage 02.7.1,
  созданный временным resolver-ом.
- На момент первоначального дизайн-аудита Windows cross-build/SDL3/ImGui/
  clean Windows не выполнялись. В Stage 02.7.1 выполнен Windows x64 cross-build
  Core/probe; в Stage 02.7.2 выполнены opt-in SDL3/ImGui compile/link native и
  MinGW. Windows runtime execution по-прежнему не проверялся.
- Delay-load parser относится к Stage 02.7 и в 02.7.1 не реализован.
  Фактический разбор delay-load на Desktop-артефактах ещё не выполнялся.
- Stage 02.7 не завершён; коммит не создавался.

## 13. Результаты Stage 02.7.1 — Toolchain Proof

Это результаты технического proof-of-concept **Stage 02.7.1**, а не завершение
Stage 02.7. SDL3/ImGui/GUI, production packaging, delay-load parser,
lock/recovery и Windows runtime-проверка остаются за пределами этого этапа.

### 13.1 Инструменты и окружение

- MinGW-w64 GCC **15.2.0**, target `x86_64-w64-mingw32`.
- MinGW-w64 binutils **2.45.1**, `objdump` поддерживает `pei-x86-64`.
- CRT/headers/winpthreads **14.0.0**.
- CMake **4.2.3**, Ninja **1.9**.
- `-print-sysroot` на Alpine пуст; sysroot автоматически определён как
  `/usr/x86_64-w64-mingw32` через данные компилятора и проверку `include/` и
  `lib/`. Runtime DLL находятся в `/usr/x86_64-w64-mingw32/bin`.

### 13.2 Сборка и тесты

- Native Linux configure/build: успешно.
- Native CTest: `unit_tests` и `smoke_reproducibility` — 100% passed.
- Core tests: **227 test(s) passed**.
- Windows x64 cross configure/build: успешно.
- `nw_core` собран как x86-64 COFF static archive.
- `nw_tests.exe`, `neuralworld_smoke.exe`, `NeuralWorldProbe.exe` и probe DLL
  собраны как Windows PE32+ x86-64.
- `nw_tests.exe` не запускался: Windows VM/Wine/QEMU в окружении отсутствуют.

### 13.3 PE audit

- Probe: `pei-x86-64`, machine **0x8664**, magic **0x20b** (PE32+).
- Импорты probe: system/API-set DLL, `A.dll`, `C.dll`.
- `A.dll` и `C.dll` импортируют `B.dll`; `B.dll` импортирует
  `libstdc++-6.dll`/`libgcc_s_seh-1.dll`.
- `libstdc++-6.dll` импортирует `libgcc_s_seh-1.dll` и
  `libwinpthread-1.dll`.
- В proof-пакете нет ELF-файлов.

### 13.4 Рекурсивный resolver

Временно реализован независимый proof-resolver обычных DLL-импортов:

- рекурсивный обход импортов от probe executable;
- разрешение только в явно переданных каталогах probe/runtime, без CWD, PATH,
  `/usr/lib` и `/lib`;
- дедупликация по имени и каноническому пути; общая `B.dll` скопирована один
  раз для A и C;
- проверка PE32+/x86-64 до копирования;
- отказ при отсутствующей и несовместимой DLL;
- staging внутри `dist/`, публикация только после проверки;
- проверка цикла `CycleA.dll -> CycleB.dll -> CycleA.dll`.

### 13.5 Proof-пакет

`dist/windows-x64/`:

```text
NeuralWorldProbe.exe
A.dll
B.dll
C.dll
libgcc_s_seh-1.dll
libstdc++-6.dll
libwinpthread-1.dll
manifest.json
```

ZIP/архив не создавался.

### 13.6 Негативные тесты

Пройдены:

- отсутствующая `B.dll` → ошибка, неполный пакет не публикуется, предыдущий
  пакет сохраняется;
- DLL в CWD/PATH, но не в разрешённых каталогах, не находится;
- несовместимая PE32/i386 DLL отклоняется;
- повторная упаковка удаляет stale-файл;
- cycle-граф завершается;
- symlink на существующий каталог в позиции published отклоняется;
- dangling symlink в позиции published отклоняется;
- в обоих symlink-случаях ссылка и её цель не изменяются;
- staging/temp не остаются внутри `dist/`.

### 13.7 Ограничения Stage 02.7.1

- Windows runtime не проверялся: нет Windows VM, Wine или QEMU.
- System DLL allowlist временный, не окончательный.
- Resolver временный: нет production lock/recovery, production validator и
  окончательной политики system/API-set DLL.
- Delay-load parser не реализован и относится к Stage 02.7.
- SDL3, Dear ImGui и GUI не подключались.
- Минимум CMake 3.21 следует из preset schema v3, но фактически проверен
  только CMake 4.2.3.

## 14. Результаты Stage 02.7.2 — SDL3 + Dear ImGui Dependency Proof

Это результаты dependency proof **Stage 02.7.2**, а не реализация GUI и не
завершение Stage 02.7. SimulationRunner, WorldView, окно, пользовательский
интерфейс и production packaging не реализованы.

### 14.1 Зафиксированные зависимости

| Зависимость | Upstream | Release | Commit SHA | Модель |
|---|---|---|---|---|
| SDL3 | `libsdl-org/SDL` | 3.4.22 | `4efb4a0d95e8187a77f2574d197e6843e483c5bf` | shared |
| Dear ImGui | `ocornut/imgui` | v1.93.1 | `1ddd7ee13d12cf2663ca175141e38398fab39711` | static |

SDL3 CMake options: `SDL_SHARED=ON`, `SDL_STATIC=OFF`,
`SDL_TEST_LIBRARY=OFF`, `SDL_TESTS=OFF`, `SDL_EXAMPLES=OFF`,
`SDL_INSTALL=OFF`. ImGui собирается как `nw_imgui` с
`imgui_impl_sdl3.cpp` и `imgui_impl_sdlrenderer3.cpp`.

Native Linux SDL3 потребовал X11/Wayland development headers; в audited
Alpine установлены `libx11-dev`, `libxext-dev`, `libxrandr-dev`,
`libxcursor-dev`, `libxi-dev`, `libxfixes-dev`, `libxscrnsaver-dev`,
`libxtst-dev`, `libxkbcommon-dev`, `wayland-dev`, `wayland-protocols`,
`libdecor-dev`, `libdrm-dev`, `mesa-dev`.

### 14.2 Opt-in интеграция

- `NEURALWORLD_BUILD_DESKTOP_DEPS` — default **OFF**.
- При OFF `cmake/Dependencies.cmake` не включается, SDL3/ImGui не загружаются,
  Core и Core-тесты собираются без Desktop-зависимостей.
- При ON добавляются `nw_imgui`, SDL3 shared и target
  `neuralworld_desktop_deps_probe`.
- Существующие presets `linux-native`/`windows-x64-mingw-core` не менялись;
  добавлены `linux-native-desktop-deps` и `windows-x64-mingw-desktop-deps`.

### 14.3 Native проверки

- Без зависимостей: Core configure/build успешен; `unit_tests` и
  `smoke_reproducibility` — 100% passed; 227 Core-тестов.
- С зависимостями: SDL3, `nw_imgui`, оба backend и probe собраны и слинкованы.
- Probe запущен headless (без окна) и вывел:
  ```text
  SDL3 3.4.22, Dear ImGui 1.93.1
  ```
- `ldd` probe подтвердил динамическую зависимость от `libSDL3.so.0` из
  build-дерева FetchContent; ImGui слинкован статически.

### 14.4 Windows x64 cross-build

- Через `cmake/toolchains/mingw-w64.cmake` собраны:
  - `SDL3.dll` — PE32+ x86-64;
  - `libnw_imgui.a` — static;
  - `neuralworld_desktop_deps_probe.exe` — PE32+ x86-64.
- Probe imports:
  ```text
  SDL3.dll
  libstdc++-6.dll
  libgcc_s_seh-1.dll
  system/API-set DLL
  ```
- `SDL3.dll` imports только Windows system/API-set DLL.
- Реальная runtime-цепочка обычных DLL:
  ```text
  neuralworld_desktop_deps_probe.exe
    -> SDL3.dll
    -> libstdc++-6.dll
    -> libgcc_s_seh-1.dll
    -> libwinpthread-1.dll
  ```
- Временная проверка существующим resolver подтвердила замыкание:
  `SDL3.dll`, `libstdc++-6.dll`, `libgcc_s_seh-1.dll`,
  `libwinpthread-1.dll`. В production package ничего не копировалось.

### 14.5 Ограничения Stage 02.7.2

- Windows runtime не проверялся: нет Windows VM/Wine/QEMU.
- Native probe не создаёт окно и не проверяет реальный rendering/event loop.
- SDL3/ImGui подключены только в opt-in dependency proof; GUI не реализован.
- System DLL allowlist и resolver остаются временными из Stage 02.7.1.
- Production packaging, delay-load parser, lock/recovery и production validator
  не реализованы.
- Commit Stage 02.7.2 не создавался.

## 15. Результаты Stage 02.7.3 — первый Desktop Shell

Stage 02.7.3 реализует ранний Desktop Client, а не полноценную Desktop
Laboratory Stage 10. Реализовано: SDL3 window/renderer, Dear ImGui context и
оба backend, event loop, SimulationRunner, WorldView и базовые controls.

### 15.1 Target и lifecycle

- Target `neuralworld_desktop` создаётся только при
  `NEURALWORLD_BUILD_DESKTOP_DEPS=ON`; default build остаётся Core/smoke.
- Инициализация: `SDL_Init` → window → renderer → ImGui context → SDL3 backend
  → SDLRenderer3 backend; ошибка на любом шаге завершает приложение с
  диагностикой.
- Завершение обратное: SDLRenderer3 shutdown → SDL3 shutdown → ImGui context →
  renderer/window → `SDL_Quit`.
- `--frames N` позволяет завершить приложение после N кадров для smoke-проверки;
  обычный запуск работает до window-close/quit event или Escape.
- SDL3/ImGui не добавлены в Core, smoke, `nw_core` или `nw_tests`.

### 15.2 SimulationRunner

Реализация: `desktop/src/sim_runner.h/.cpp`, Controller —
`desktop/src/idle_controller.h`.

- Base rate: 30 полных Core ticks/s; максимальная скорость 8×.
- `wall_dt` ограничивается 0.25 s; максимум 256 ticks за кадр; backlog
  ограничивается 30 ticks (1 s при base rate).
- Start/Pause/Reset:
  - Start: running, accumulator=0;
  - Pause: paused, accumulator=0;
  - Reset: пересоздание Simulation, demo spawn 8 организмов, tick=0, paused.
- Desktop хранит только `OrganismId`, полученные при spawn; организмы читаются
  через `Simulation::organism()` и `World::body()`. Новый Core API не
  добавлялся.
- Ошибка Core tick останавливает runner и показывается в UI.

### 15.3 UI и WorldView

- Тёмный инженерный интерфейс без скруглений; окно 1440×900, resizable.
- Панель: NeuralWorld, Running/Paused, tick, organism count, ticks/frame,
  state hash, Start/Pause/Reset, speed 0.25×–8×, legend.
- WorldView: `SDL_Texture` из реальных `World::cell()`; Empty/Soil colors;
  overlay организмов из реальных `World::body()`; клетки и организмы не
  подменяются демонстрационными данными.
- Рендер world texture обновляется после ticks и после Reset.

### 15.4 Фактические проверки

- Native Linux configure/build с dependencies ON: успешно.
- `desktop_runner_tests`: passed; CTest dependency build: 3/3 passed.
- Core без dependencies: configure/build успешно; `unit_tests` и
  `smoke_reproducibility` 2/2 passed; **227 Core tests passed**.
- GUI запущен в доступном X11-окружении:
  - окно создаётся и закрывается;
  - Start изменяет Tick с 0 до ненулевого значения, State=Running;
  - Pause останавливает изменение Tick;
  - Reset возвращает Tick=0, State=Paused, Organisms=8;
  - speed slider изменяет отображаемую скорость (проверено 1.00× → 6.48×).
- Локально сняты screenshots запущенного окна; в репозиторий они не добавлены.
- Windows x64 MinGW cross-build `neuralworld_desktop.exe`: успешно.
- PE: executable и `SDL3.dll` — PE32+ x86-64, machine 0x8664.
- Desktop imports: `SDL3.dll`, `libstdc++-6.dll`, `libgcc_s_seh-1.dll`,
  system/API-set DLL.
- Runtime closure через временный resolver:
  `SDL3.dll`, `libstdc++-6.dll`, `libgcc_s_seh-1.dll`,
  `libwinpthread-1.dll`. Production package не изменялся.

### 15.5 Не выполнено / ограничения

- Windows runtime execution не проверялся: нет Windows VM/Wine/QEMU.
- Не проверены native GUI на других window systems, HiDPI, resize-layout
  beyond базового X11 run.
- Полноценная Desktop Laboratory Stage 10, инспекторы, графики, сохранения и
  production packaging не реализованы.
- Screenshot-файлы являются временными артефактами проверки и не входят в
  репозиторий.

### 15.6 Исправления по ревью Stage 02.7.3

- `WorldView` создаётся во внутренней области видимости и уничтожается до
  `shutdown()`, поэтому `SDL_Texture` освобождается до `SDL_DestroyRenderer`.
  Обратный порядок cleanup для ImGui backends/context/renderer/window/SDL
  сохранён.
- WorldView масштабирует мир только по `min(available/world)`, допускает
  масштаб меньше 1, центрирует изображение и не делит на ноль при отсутствии
  доступной области.
- `desktop_runner_tests` расширены: clamp скорости, NaN/Infinity, отрицательный/
  нулевой/non-finite `wall_dt`, clamp большого кадра, backlog cap, Reset во
  время Running и восстановление paused/tick=0/population=8.
- `NEURALWORLD_BUILD_DESKTOP_DEPS` и displayName/presets явно описывают сборку
  Desktop application + dependencies, а не только dependency probe.
- Повторная native-проверка GUI: Start Tick 0→32, Pause Tick 47 без изменений,
  Reset Tick 0/Paused, окно 640×420 корректно fit-масштабирует мир; Escape
  закрывает приложение. Windows runtime всё ещё не проверялся.

## 16. Результаты Stage 02.7.4 — production Windows distribution

Stage 02.7.4 формирует единственный пользовательский артефакт:

```text
dist/windows-x64/NeuralWorld.exe
```

### 16.1 Packaging implementation

- `package-windows` собирает `neuralworld_desktop` и вызывает
  `tools/windows_dll_resolver.py` с `--output-name NeuralWorld.exe`.
- Resolver выполняет рекурсивный обычный и delay-load import audit, PE32+
  x86-64 проверку, дедупликацию, system/API-set классификацию, staging,
  validator, backup/restore публикацию и lock через `flock`.
- Lock-файл `dist/.package-windows.lock` постоянный; staging/backup находятся
  только внутри `dist/`.
- ZIP/архив не создаётся. Production package не содержит CMake/object/static
  libs/tests.

Команда:

```sh
cmake --preset windows-x64-mingw-desktop-deps
cmake --build --preset windows-x64-mingw-desktop-deps --target package-windows
```

### 16.2 Проверенный package

```text
dist/windows-x64/
  NeuralWorld.exe
  SDL3.dll
  libstdc++-6.dll
  libgcc_s_seh-1.dll
  libwinpthread-1.dll
  manifest.json
```

- `NeuralWorld.exe` совпадает с `neuralworld_desktop.exe` из Windows cross-build.
- Все PE — PE32+ x86-64, machine `0x8664`.
- Imports executable: `SDL3.dll`, `libstdc++-6.dll`,
  `libgcc_s_seh-1.dll`, Windows system/API-set DLL.
- Runtime closure: `SDL3.dll` → `libstdc++-6.dll` → `libgcc_s_seh-1.dll` →
  `libwinpthread-1.dll`.
- Повторная упаковка удаляет stale-файлы; старый probe package заменён.
- Delay-import directory у всех файлов пакета равна нулю; parser проверен.
- Lock/recovery и validator используют approved staging/backup model.

### 16.3 Ограничения

- Windows runtime execution **не выполнялся**: нет Windows VM/Wine/QEMU.
  Пользователь должен выполнить первый запуск `dist/windows-x64/NeuralWorld.exe`
  на Windows x64.
- Production package пока не содержит config/assets, потому что текущий
  Desktop Shell их не использует.
- Stage 10 (полноценная Desktop Laboratory) не начат.

### 16.4 Visual fix — sharp cave/cell boundaries

Причина размытия: `SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST)`
недостаточен для пути `ImGui::Image` → `imgui_impl_sdlrenderer3`. Backend по
умолчанию применяет `SDL_SCALEMODE_LINEAR` к текстуре на время
`RenderDrawData`, перезаписывая режим текстуры.

Исправление:

- `WorldView::draw` добавляет ImGui sampler callback
  `platform_io.DrawCallback_SetSamplerNearest` непосредственно перед
  `ImGui::Image`;
- после `ImGui::Image` добавляется
  `platform_io.DrawCallback_SetSamplerFromTex`, возвращая режим из текстуры;
- SDL_Texture остаётся `SDL_SCALEMODE_NEAREST`.

Масштаб по-прежнему `min(available/world)` с сохранением пропорций и
центрирования; он может быть меньше 1. Это даёт crisp nearest-neighbor
sampling без размытия и без gaps между клетками. Симуляция/Core не менялись.

После исправления native GUI пересобран и визуально проверен; Windows
distribution пересобран через `package-windows`. Новый
`dist/windows-x64/NeuralWorld.exe` побайтно совпадает с обновлённым Desktop
build; runtime DLL closure не изменился.
