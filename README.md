# NeuralWorld

NeuralWorld — автономная эволюционирующая экосистема, в которой организмы
воспринимают среду, принимают решения на основе наследуемых нейросетей,
приобретают индивидуальный опыт, размножаются и эволюционируют. Сложное
поведение должно возникать из взаимодействия генетики, физиологии, обучения,
памяти, физического мира и естественного отбора, а не из заранее написанных
сценариев.

Единый источник требований — [`docs/PROJECT_SPECIFICATION.md`](docs/PROJECT_SPECIFICATION.md).
План этапов — [`docs/PROJECT_ROADMAP.md`](docs/PROJECT_ROADMAP.md).
Правила работы агента — [`docs/AGENT_RULES.md`](docs/AGENT_RULES.md).

**Текущий статус: Stage 04.1–04.6, 04.3-W и 04.3-W.1 приняты (Stage 04.6 —
commit `c39caee069882e0f6847419a4316281f23c627e3`); Stage 05 (Plants, Fungi and
Environment) — подготовлен архитектурный дизайн, реализация не начата.**
Реализованы платформенно-независимое ядро, конфигурация, детерминированный RNG,
тесты, клеточный мир, stable `BodyId`, организм и fixed-point физиология,
`Simulation` с реестром организмов, cave-first спавном и state hashing,
read-only сенсоры, Controller interface, movement helper, нейросеть с
`NeuralController` и `SimulationSession` (Stage 03), предметы, инвентарь,
усталость, нейронные действия и поедание (Stage 04.1–04.3), Pickup/Drop,
грузоподъёмность и стоимость переноски (Stage 04.4), порча Food,
fatigue-dependent стоимость движения и Active Rest (Stage 04.5), а также
Snapshot v2 как единственный формат сохранения (Stage 04.6). Корректирующий
проход Stage 04.4 после аудита возвращает carried items умершего организма на
землю, запрещает удаление carried item через `remove_item` и разрешает ручные
команды только на паузе. Stage 04.3-W
добавляет Desktop World Viewer на SDL3 + Dear ImGui; Stage 04.3-W.1 делает мир
живым через временный детерминированный Move-источник, проходящий через реальный
Core. Core остаётся независимым от Desktop; Desktop использует
`SimulationSession`.

Стандартная нейросеть пока не имеет синапсов и не генерирует действий. Видимое
движение обеспечивает временный Desktop-источник команд, который отключается
переключателем и не является биологическим поведением. Генетика, растения,
размножение, обучение и полноценное поведение ещё не реализованы.

## Структура

```
CMakeLists.txt          Корневая сборка (Core + Desktop + tests)
core/                   Платформенно-независимое ядро (C++17)
  include/neuralworld/  Публичные заголовки
  src/                  Реализация: config, rng, log, world
desktop/                Host-приложение: smoke и Desktop World Viewer (SDL3 + Dear ImGui, opt-in)
tests/                  Модульные тесты и проверка воспроизводимости
configs/                Примеры конфигурации
docs/                   Спецификация, дорожная карта, архитектура, отчёты
```

Существующая документация и файлы `.opencode/` сохранены. Платформенное
разделение описано в
[`docs/architecture/TECHNICAL_BASELINE.md`](docs/architecture/TECHNICAL_BASELINE.md).

## Требования к сборке

- CMake >= 3.16
- Компилятор C++17 (проверено: GCC 15.2.0 и Clang 22.1.3)
- Ninja или Make (проверено: Ninja 1.9)

На чистом Alpine Linux:

```sh
apk add --no-cache build-base gcc g++ cmake make ninja git python3 bash linux-headers
```

Сторонние библиотеки не требуются: Core использует только стандартную
библиотеку C++17.

## Точные команды

Чистая конфигурация и сборка:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Запуск smoke-программы:

```sh
./build/desktop/neuralworld_smoke --config configs/default.cfg
./build/desktop/neuralworld_smoke --seed 42
```

Коды возврата smoke-программы: `0` — успех, `2` — ошибка аргументов,
конфигурации или ввода-вывода.

Desktop World Viewer (Stage 04.3-W) — опциональная сборка с SDL3 и Dear ImGui:

```sh
cmake --preset linux-native-desktop-deps
cmake --build --preset linux-native-desktop-deps
./build/linux-native-desktop-deps/desktop/neuralworld_desktop
```

Windows x64: кросс-сборка MinGW и упаковка в `dist/windows-x64/NeuralWorld.exe`:

```sh
cmake --preset windows-x64-mingw-desktop-deps
cmake --build --preset windows-x64-mingw-desktop-deps
cmake --build build/windows-x64-mingw-desktop-deps --target package-windows
```

Подробности, управление и ограничения — в
[`docs/architecture/DESKTOP_WORLD_VIEWER.md`](docs/architecture/DESKTOP_WORLD_VIEWER.md).

Запуск всех тестов одной командой:

```sh
ctest --test-dir build --output-on-failure
```

Сборка только Core:

```sh
cmake --build build --target nw_core
```

## Конфигурация

Минимальный формат (только технические параметры, без биологии):

```ini
# key=value, '#' начинает комментарий
seed=123456789          # обязательно, десятичный uint64
log_level=info          # необязательно: debug|info|warning|error|off
world_width=256         # необязательно, 1..65536
world_height=128        # необязательно, 1..65536
```

Неизвестные и повторяющиеся ключи, отсутствие `seed`, нечисловые значения и
переполнение `uint64` считаются ошибкой. Разбор выполняет Core и не обращается
к файловой системе: Desktop читает файл и передаёт текст в Core, а на ESP
конфигурацию можно задать статически.

## Детерминизм

- Seed задаётся явно; системное время не используется.
- RNG — `xoshiro256**`, инициализируемый `SplitMix64`; состояние из четырёх
  `uint64` пригодно для сохранения в состоянии мира.
- Распределения не используют `std::uniform_*_distribution`; равномерные
  целые строятся явным отбором (rejection sampling).
- Тесты содержат известные ответы (KAT), не зависящие от компилятора.
- Проверено: повторяемость в одной сборке, идентичность вывода сборок GCC 15.2
  и Clang 22.1 на одной платформе, compile-only сборка Core для ESP32-C6 и
  ESP32-S3. Запуск на реальном MCU и полная межплатформенная детерминированность
  будущей симуляции пока не доказаны.

## ESP32

Core компилируется для обоих целевых профилей (compile-only, без линковки
приложения и без запуска на плате):

```sh
source /opt/esp/esp-idf/activate.sh
riscv32-esp-elf-g++   -std=c++17 -Os -fno-exceptions -fno-rtti \
  -march=rv32imac_zicsr_zifencei -mabi=ilp32 -Icore/include \
  -c core/src/rng.cpp -o /tmp/rng_c6.o

xtensa-esp32s3-elf-g++ -std=c++17 -Os -fno-exceptions -fno-rtti -mlongcalls \
  -Icore/include -c core/src/rng.cpp -o /tmp/rng_s3.o
```

Провижининг toolchain на Alpine/musl выполняет
`.opencode/skills/esp-idf-build/scripts/setup-esp-idf-alpine.sh`. Замечание:
файл содержит CRLF-переводы строк; запускать его нужно через копию без `\r`
(подробности и ограничения — в отчёте Stage 00).

## Документы

- [`docs/architecture/TECHNICAL_BASELINE.md`](docs/architecture/TECHNICAL_BASELINE.md) — технические решения Stage 00–01.
- [`docs/architecture/WORLD_PHYSICS.md`](docs/architecture/WORLD_PHYSICS.md) — модель мира и физики Stage 01.
- [`docs/architecture/STAGE_02_ORGANISM_DESIGN.md`](docs/architecture/STAGE_02_ORGANISM_DESIGN.md) — утверждённая архитектура Stage 02.
- [`docs/architecture/ORGANISM_PHYSIOLOGY.md`](docs/architecture/ORGANISM_PHYSIOLOGY.md) — организм и fixed-point физиология.
- [`docs/architecture/SIMULATION.md`](docs/architecture/SIMULATION.md) — Simulation, реестр, спавн, атомарность.
- [`docs/architecture/SENSORS.md`](docs/architecture/SENSORS.md) — сенсорные пробы и семантика.
- [`docs/architecture/CONTROLLER.md`](docs/architecture/CONTROLLER.md) — Controller, ActionCommand, intent semantics.
- [`docs/architecture/SIMULATION_SESSION.md`](docs/architecture/SIMULATION_SESSION.md) — публичный API `SimulationSession`, включая `spawn_item`/`remove_item`.
- [`docs/architecture/DESKTOP_WORLD_VIEWER.md`](docs/architecture/DESKTOP_WORLD_VIEWER.md) — Desktop World Viewer Stage 04.3-W.
- [`docs/architecture/MOVEMENT.md`](docs/architecture/MOVEMENT.md) — private movement helper, конфликты, stabilization.
- [`docs/reports/STAGE_00_REPORT.md`](docs/reports/STAGE_00_REPORT.md) — фактические результаты Stage 00.
- [`docs/reports/STAGE_01_REPORT.md`](docs/reports/STAGE_01_REPORT.md) — фактические результаты Stage 01.
- [`docs/reports/STAGE_02_1_REPORT.md`](docs/reports/STAGE_02_1_REPORT.md) — Stage 02.1 BodyId.
- [`docs/reports/STAGE_02_2_REPORT.md`](docs/reports/STAGE_02_2_REPORT.md) — Stage 02.2 организм/физиология.
- [`docs/reports/STAGE_02_3_REPORT.md`](docs/reports/STAGE_02_3_REPORT.md) — Stage 02.3 Simulation/спавн.
- [`docs/reports/STAGE_02_4A_REPORT.md`](docs/reports/STAGE_02_4A_REPORT.md) — Stage 02.4a сенсоры.
- [`docs/reports/STAGE_02_4B_REPORT.md`](docs/reports/STAGE_02_4B_REPORT.md) — Stage 02.4b Controller.
- [`docs/reports/STAGE_02_5B_REPORT.md`](docs/reports/STAGE_02_5B_REPORT.md) — Stage 02.5b movement helper.
- [`docs/PROJECT_SPECIFICATION.md`](docs/PROJECT_SPECIFICATION.md) — спецификация.
- [`docs/PROJECT_ROADMAP.md`](docs/PROJECT_ROADMAP.md) — дорожная карта.
- [`docs/AGENT_RULES.md`](docs/AGENT_RULES.md) — правила работы агента.
