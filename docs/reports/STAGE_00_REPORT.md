# Stage 00 — Technical Foundation and Audit — Report

Дата выполнения: 2026-12-05.
Дата hardening-патча: 2026-12-05.
Статус этапа: **REVIEW** (владелец проекта устанавливает `ACCEPTED`).
Следующий этап не начат.

## 0. Hardening patch после ревью Stage 00

Применены минимальные исправления без изменения архитектуры, стандарта C++17,
алгоритма RNG, формата конфигурации и биологических принципов.

1. `Rng::set_state()` теперь возвращает `bool`, отклоняет полностью нулевое
   состояние (недопустимое для xoshiro256**), не изменяет текущее состояние при
   отказе и по-прежнему восстанавливает любое корректное ненулевое состояние.
2. `tests/smoke_repro.cmake` сравнивает и stdout, и stderr двух запусков;
   различие любого из потоков завершает тест ошибкой с выводом обоих значений.
3. Добавлен `tests/test_log.cpp` (6 тестов): уровень Info по умолчанию,
   фильтрация сообщений ниже уровня, передача разрешённых сообщений в sink,
   корректность уровня и текста, отключение через Off, безопасная работа без
   sink. После каждого теста глобальное состояние `Log` восстанавливается.
4. Существующие KAT и ожидаемые последовательности RNG не изменялись; значения
   для seed `42` совпадают с прежними.

Число модульных тестов: **22 → 31** (добавлено 3 теста RNG и 6 тестов
логирования).

## 1. Что реализовано

- Платформенно-независимое ядро `nw_core` (C++17): конфигурация, детерминированный
  RNG, минимальное логирование и возврат ошибок без исключений.
- Desktop smoke-программа без GUI: загрузка конфигурации или CLI-seed,
  инициализация RNG, детерминированный диагностический вывод, коды возврата.
- CMake-сборка с отдельными целями `nw_core`, `neuralworld_smoke`, `nw_tests`.
- Единая команда тестов через CTest, включая проверку воспроизводимости
  smoke-программы.
- Известные ответы RNG (KAT), независимые от компилятора.
- Проверены сборки хоста GCC и Clang, а также compile-only сборки Core для
  ESP32-C6 и ESP32-S3.
- Документация: `README.md`, `TECHNICAL_BASELINE.md`, данный отчёт, `.gitignore`.

Симуляция, организмы, физика, нейросети, генетика, растения, грибы и поведение
**не реализовывались**.

## 2. Исходное состояние репозитория (аудит)

- Git: **репозиторий отсутствовал** (`git` не был установлен; `git status`
  невозможен). Ветка, HEAD и working tree: **не применимо**.
- Исходные файлы: только документация `docs/*` и служебные каталоги
  `.opencode/*`, `.devcontainer/*`. Исходного кода не было.
- Язык и стандарт: ранее не заданы.
- Сборочная система: отсутствовала.
- Компиляторы/инструменты: изначально отсутствовали (ни gcc/g++, ни cmake, ни
  make/ninja, ни git, ни python3).
- Сторонние зависимости: отсутствовали.
- Тесты: отсутствовали.
- ESP-IDF/toolchain: отсутствовали (`/opt/esp` и `/root/.espressif` не было,
  `idf.py` не в PATH, кросс-компиляторов не найдено).
- Исходная сборка/тесты: невозможны (нет кода и toolchain).

Существующая документация не изменялась; удалённого кода нет.

## 3. Изменённые и созданные файлы

Создано:

- `README.md`
- `.gitignore`
- `CMakeLists.txt`
- `core/CMakeLists.txt`
- `core/include/neuralworld/config.h`
- `core/include/neuralworld/log.h`
- `core/include/neuralworld/rng.h`
- `core/include/neuralworld/status.h`
- `core/src/config.cpp`
- `core/src/log.cpp`
- `core/src/rng.cpp`
- `desktop/CMakeLists.txt`
- `desktop/src/main.cpp`
- `tests/CMakeLists.txt`
- `tests/smoke_repro.cmake`
- `tests/test_framework.h`
- `tests/test_main.cpp`
- `tests/test_config.cpp`
- `tests/test_log.cpp`
- `tests/test_rng.cpp`
- `configs/default.cfg`
- `docs/architecture/TECHNICAL_BASELINE.md`
- `docs/reports/STAGE_00_REPORT.md`

Hardening-патч изменил: `core/include/neuralworld/rng.h` (`set_state`
возвращает `bool` и отклоняет нулевое состояние), `tests/test_rng.cpp`
(3 новых теста), `tests/test_log.cpp` (новый), `tests/CMakeLists.txt`,
`tests/smoke_repro.cmake`, `docs/architecture/TECHNICAL_BASELINE.md` (уточнение
контракта `set_state`) и этот отчёт.

Не изменялись: `docs/PROJECT_SPECIFICATION.md`, `docs/PROJECT_ROADMAP.md`,
`docs/AGENT_RULES.md`, `docs/README.md`, `docs/stages/README.md`,
`.opencode/*`, `.devcontainer/*`.

Вне репозитория установлены инструменты: `build-base`, `cmake`, `ninja`, `git`,
`python3`, `clang`, ESP-IDF v5.4.1 и кросс-toolchain в `/opt/esp`, `/root/.espressif`.

## 4. Архитектурные решения

- Язык: C++17, без расширений компилятора.
- Сборка: CMake; Desktop не зависит от ESP-IDF; Core — отдельная цель.
- Тесты: собственный минимальный harness + CTest, без внешних зависимостей.
- Конфигурация: строгий `key=value`; `seed` обязателен; разбор в Core без ФС.
- RNG: `xoshiro256**` + `SplitMix64`, явное сохраняемое состояние из 4×uint64,
  без `std::uniform_*` и без системного времени.
- Логирование: уровни + сменный sink; Core не пишет в ОС напрямую.
- Ошибки: значениями (`Status`, `ConfigParseResult`), без исключений.
- Core собирается с `-fno-exceptions -fno-rtti` для ESP-профилей.

Подробно: `docs/architecture/TECHNICAL_BASELINE.md`.

## 5. Команды сборки и тестов

```sh
# установка инструментов (Alpine)
apk add --no-cache build-base gcc g++ cmake make ninja git python3 bash linux-headers

# чистая сборка GCC
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build

# тесты
ctest --test-dir build --output-on-failure

# smoke
./build/desktop/neuralworld_smoke --config configs/default.cfg
./build/desktop/neuralworld_smoke --seed 42

# сборка Clang
CC=clang CXX=clang++ cmake -S . -B build-clang -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-clang
ctest --test-dir build-clang --output-on-failure

# сборка и тесты под ASan+UBSan (GCC)
cmake -S . -B build-san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-san
ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-san --output-on-failure

# ESP-IDF (после провижининга)
source /opt/esp/esp-idf/activate.sh
riscv32-esp-elf-g++   -std=c++17 -Os -fno-exceptions -fno-rtti \
  -march=rv32imac_zicsr_zifencei -mabi=ilp32 -Icore/include \
  -c core/src/rng.cpp -o /tmp/rng_c6.o
xtensa-esp32s3-elf-g++ -std=c++17 -Os -fno-exceptions -fno-rtti -mlongcalls \
  -Icore/include -c core/src/rng.cpp -o /tmp/rng_s3.o
```

## 6. Фактические результаты

### Хост, GCC 15.2.0 (Alpine/musl)

- Конфигурация: успешно.
- Сборка: успешно, `11/11` шагов, `0` предупреждений, `0` ошибок.
- `ctest`: **2/2 passed** (`unit_tests`, `smoke_reproducibility`).
- Модульные тесты: **31 test(s) passed**, `0` failed (включая 3 новых теста RNG
  и 6 тестов логирования).
- Smoke с `configs/default.cfg`: код возврата `0`, детерминированный вывод.
- Smoke с `--seed 42`: код возврата `0`; первое значение `rng_u64` совпало с KAT
  `0x15780b2e0c2ec716` (= 1546998764402558742), KAT не изменились.
- `smoke_reproducibility` теперь сравнивает и stdout, и stderr двух запусков.
- Проверка ошибок: отсутствие аргументов → `2`; нечисловой seed → `2` с номером
  строки; отсутствующий `seed` → `2`; отсутствующий файл → `2`; `--help` → `0`.

### Хост, Clang 22.1.3 (Alpine/musl)

- Сборка: успешно, `11/11` шагов, `0` предупреждений, `0` ошибок.
- `ctest`: **2/2 passed**.
- Smoke stdout и stderr GCC и Clang **побайтно идентичны** (`diff` пуст).

### Санитайзеры (GCC, Debug)

- Конфигурация:
  `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all"`,
  `-DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"`.
- Сборка: успешно, `11/11` шагов, `0` предупреждений/ошибок; бинарники слинкованы
  с `libasan.so.8` и `libubsan.so.1`.
- `ctest` под
  `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`:
  **2/2 passed**; прямой запуск `nw_tests` — **31 test(s) passed**, exit `0`.
- AddressSanitizer и UndefinedBehaviorSanitizer ошибок не обнаружили.

### ESP32-C6 (RISC-V)

- ESP-IDF v5.4.1, `riscv32-esp-elf-g++` 14.2.0, target
  `rv32imac_zicsr_zifencei`/`ilp32`.
- Compile-only Core: `config.cpp`, `log.cpp`, `rng.cpp` — **3 OK, 0 fail,
  0 предупреждений**; создан `libnw_core_c6.a`.
- Повторно проверено после hardening-патча (обновлённый `rng.h`): **3 OK, 0 fail**.
- Объекты: ELF 32-bit LSB RISC-V.

### ESP32-S3 (Xtensa)

- `xtensa-esp32s3-elf-g++` 14.2.0 (musl-обёртки), флаг `-mlongcalls`.
- Compile-only Core: **3 OK, 0 fail, 0 предупреждений**; создан
  `libnw_core_s3.a`.
- Повторно проверено после hardening-патча (обновлённый `rng.h`): **3 OK, 0 fail**.
- Объекты: ELF 32-bit LSB Xtensa.

### Провижининг ESP-IDF

- Изначально toolchain отсутствовал — это был блокер для проверки ESP.
- Скрипт `.opencode/skills/esp-idf-build/scripts/setup-esp-idf-alpine.sh`
  содержит CRLF; прямой запуск через `sh` падает (`set: illegal option -`).
  Обход без изменения репозитория: `tr -d '\r' < script > /tmp/setup.sh`.
- После нормализации скрипт успешно установил ESP-IDF v5.4.1 и toolchain C6/S3.

## 7. Измерения

Хост: Alpine 3.24.1/musl, x86_64, Release, Ninja. Значения хостовые; к ESP не
применяются.

| Артефакт | Размер файла | text | data | bss |
|---|---:|---:|---:|---:|
| `neuralworld_smoke` | 30 472 B | 14 669 | 864 | 80 |
| `nw_tests` | 54 264 B | — | — | — |
| `libnw_core.a` | 18 238 B | 6 798 | 24 | 0 |

| ESP-артефакт | Размер архива | Объекты (config/log/rng) |
|---|---:|---|
| `libnw_core_c6.a` | 17 126 B | 10 636 / 2 568 / 2 616 B |
| `libnw_core_s3.a` | 20 822 B | 13 908 / 2 704 / 2 904 B |

- Запуск smoke: 100 прогонов, среднее **3.633 мс**, медиана **3.599 мс**,
  min **3.226 мс**, max **4.403 мс** (включая запуск процесса ОС).
- Чистая сборка хоста: configure **1.04 с**, build **0.62 с** (один замер,
  Ninja, Release).
- Зависимости smoke на хосте: `libstdc++`, `libgcc_s`, `libc.musl-x86_64`.
  Сторонних зависимостей нет.

**RAM/timestep ESP не измерялись**: нет линковки приложения, map-файла и запуска
на плате. Утверждения о доступной RAM не делаются.

## 8. Критерии приёмки

| № | Критерий | Статус | Объяснение |
|---|---|---|---|
| 1 | Исходное состояние Git зафиксировано | MET | Git-репозитория не было; состояние зафиксировано в отчёте |
| 2 | Существующий код сохранён / изменения обоснованы | MET | Исходного кода не было; документация не изменялась |
| 3 | Структура проекта документирована | MET | `README.md`, `TECHNICAL_BASELINE.md` |
| 4 | Core собирается отдельно | MET | Цель `nw_core` |
| 5 | Core не зависит от UI, ОС и ФС | MET | Core использует только stdlib и sink-интерфейс |
| 6 | Платформенные границы документированы | MET | `TECHNICAL_BASELINE.md`, раздел 7 |
| 7 | Нет ненужных пустых подсистем | MET | Только config/rng/log/status |
| 8 | Чистая сборка проходит | MET | GCC и Clang: 0 ошибок, 0 предупреждений |
| 9 | Smoke executable запускается | MET | `--config` и `--seed`, код 0 |
| 10 | Unit tests запускаются одной командой | MET | `ctest --test-dir build` |
| 11 | Новые предупреждения объяснены/устранены | MET | 0 предупреждений на хосте и ESP |
| 12 | Ошибки конфигурации обрабатываются корректно | MET | Проверены 6 классов ошибок + коды возврата |
| 13 | Seed задаётся явно | MET | Обязательный `seed` или `--seed` |
| 14 | RNG детерминирован | MET | KAT, повторяемость, GCC/Clang идентичны |
| 15 | Нет скрытого seed от системного времени | MET | В RNG нет обращения ко времени |
| 16 | Проверки воспроизводимости проходят | MET | `smoke_reproducibility` + KAT |
| 17 | Границы подтверждённого детерминизма задокументированы | MET | Baseline, раздел 5 |
| 18 | Desktop toolchain проверен | MET | GCC 15.2.0 и Clang 22.1.3 |
| 19 | ESP toolchain проверен на доступность | MET | Установлен и проверен для C6 и S3 |
| 20 | ESP поддержка не заявлена без реальной проверки | MET | Заявлена только compile-only сборка |
| 21 | Аппаратные ограничения перечислены | MET | Указано отсутствие RAM/map-измерений |
| 22 | README содержит точные команды | MET | `README.md` |
| 23 | Technical baseline отражает реальные решения | MET | `TECHNICAL_BASELINE.md` |
| 24 | Stage 00 report заполнен результатами | MET | Этот файл |

`NOT_MET`: нет.

`NOT_APPLICABLE` (вне рамок Stage 00): runtime-детерминизм на MCU и полная
межплатформенная детерминированность будущей симуляции; полная линковка
ESP-приложения и измерение RAM — это Stage 11. Эти ограничения не выдаются за
выполненные.

## 9. Ограничения

1. ESP — только compile-only; полная линковка, map-файл, RAM и запуск на плате
   не выполнялись.
2. Межплатформенный runtime-детерминизм RNG на MCU не исполнялся; проверены
   KAT и побайтная идентичность GCC/Clang на хосте.
3. Динамические аллокации при разборе конфигурации (`std::string`/`std::optional`)
   не измерены на MCU.
4. Репозиторий не является Git-репозиторием; коммит не создавался.
5. CRLF в скрипте провижининга ESP-IDF (обход — нормализация копии).
6. Нет CI; тесты запускаются локально.
7. Санитайзеры (ASan/UBSan) проверены только на хосте (GCC, Debug); на ESP
   они не запускались. `Rng::seed()` не отклоняет редчайшее полностью нулевое
   состояние SplitMix64-инициализации — требование патча касалось только
   `set_state()`, поэтому алгоритм seeding не менялся.

## 10. Что требует проверки владельцем проекта

1. Принять или отклонить Stage 00 (`ACCEPTED`/`REWORK`).
2. Подтвердить выбор C++17, CMake, собственного test harness и формата
   конфигурации.
3. Подтвердить, что compile-only проверки ESP достаточно для Stage 00, а
   линковка/измерения остаются на Stage 11.
4. Решить, инициализировать ли Git-репозиторий и выполнить предложенный коммит.
5. При необходимости одобрить исправление CRLF в скрипте провижининга.

## 11. Предлагаемый следующий шаг

Остановиться. После приёмки Stage 00 владельцем — подготовить и выполнить
Stage 01 (мир и физическая основа). Не начинать Stage 01 до приёмки.

## 12. Предлагаемый Git commit message

```
stage00: establish reproducible C++17/CMake foundation

- add platform-independent nw_core (config, deterministic RNG, logging)
- add desktop smoke executable and CTest unit/reproducibility tests
- verify GCC/Clang host builds and ESP32-C6/S3 compile-only core builds
- document technical baseline, README, and Stage 00 report
```
