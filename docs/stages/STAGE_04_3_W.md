# Stage 04.3-W — Desktop World Viewer

**Статус:** реализован, ожидает проверки владельцем проекта. Агент не объявляет
этап принятым.

## Цель

Дать первый визуально работающий Desktop-просмотрщик мира поверх реального Core:
рельеф, организмы и лежащие предметы, управление симуляцией, камера, честная
статистика, воспроизводимая демонстрационная сцена и запускаемый Windows-пакет.

## Что реализовано

### 1. Публичный API `SimulationSession`

Добавлены тонкие passthrough-методы (без новой бизнес-логики):

```cpp
Status SimulationSession::spawn_item(const ItemValue& value, int x, int y,
                                     ItemId& out);
Status SimulationSession::remove_item(ItemId id);
```

Они делегируют `Simulation::spawn_item`/`remove_item`, сохраняют существующие
типы и семантику ошибок, на неинициализированной сессии возвращают
`InvalidArgument`. Добавлены Core-тесты успешных операций, ошибок аргументов,
детерминизма, эквивалентности прямому `Simulation` и неинициализированной сессии
(`tests/test_simulation_session.cpp`).

Документация API: `docs/architecture/SIMULATION_SESSION.md`.

### 2. Desktop World Viewer

- `SimulationRunner` (`desktop/src/sim_runner.*`):
  - владеет `SimulationSession` (прямой работы с `Simulation`/`NeuralController`
    нет);
  - фиксированный биологический tick, аккумулятор реального времени;
  - `Start`, `Pause`, `Step` (ровно один tick на паузе), `Reset`;
  - скорость и отдельный лимит тиков на кадр; оба меняют только число тиков за
    кадр, не размер шага;
  - детерминированная демонстрационная сцена;
  - честная статистика из публичного Core API.
- `WorldView` (`desktop/src/world_view.*`):
  - SDL-текстура рельефа (пусто/грунт) с nearest sampling;
  - overlay организмов и предметов с различением `Food`/`Material`;
  - камера: зум колесом к курсору, панорамирование перетаскиванием, сброс
    камеры, ограничение зума и панорамы, сохранение пропорций.
- `desktop_main.cpp`:
  - тёмный инженерный стиль, прямоугольные панели;
  - панель управления, статистика, легенда, честная пометка о статичной сцене;
  - capture-режим для реальных снимков framebuffer.

### 3. Демонстрационный мир

Seed `123456789`, мир `256 x 128`, пещера `16 x 8`.

- 8 организмов через `spawn_initial_group` (реальные `NeuralController`);
- 12 пищевых предметов (`TestFood`, 5 единиц, nutrition 4000, freshness 900);
- 6 материальных предметов (`TestMaterial`, масса 300);
- позиции выбираются детерминированным сканированием свободных клеток (сначала
  пещера, затем остальной мир) без случайности вне генерации мира;
- предметы создаются через `SimulationSession::spawn_item`;
- `Reset` восстанавливает то же начальное состояние (совпадает `state_hash`).

Ограничение: стандартная нейросеть пока без синапсов и смещений, поэтому
организмы не двигаются и не едят. Скриптовых контроллеров, перемещения
организмов из Desktop, имитации еды и фиктивных счётчиков нет. Счётчик съеденной
пищи не отображается, так как достоверного источника в текущем Core нет.

## Выполненные проверки

| Проверка | Команда | Результат |
|---|---|---|
| Core + smoke (Linux native) | `ctest --test-dir build/linux-native --output-on-failure` | 2/2 passed |
| Core unit tests | `./build/linux-native/tests/nw_tests` | 471 test(s) passed |
| Desktop (Linux) | `ctest --test-dir build/linux-native-desktop-deps --output-on-failure` | 3/3 passed (runner, unit, smoke) |
| Clang Core | `ctest --test-dir build-clang --output-on-failure` | 2/2 passed |
| ASan/UBSan Core | `ctest --test-dir build-san --output-on-failure` | 2/2 passed |
| MinGW Core cross-build | `cmake --build build/windows-x64-mingw-core` | OK |
| MinGW Desktop cross-build | `cmake --build build/windows-x64-mingw-desktop-deps` | OK |
| Windows package | `cmake --build build/windows-x64-mingw-desktop-deps --target package-windows` | OK, `dist/windows-x64` |

Desktop runner tests покрывают: Step ровно на один tick, запрет Step во время
работы, Pause без изменения tick, Reset с восстановлением `state_hash` и сцены,
демонстрационную сцену и статистику, влияние скорости на число тиков без
изменения шага, лимит тиков на кадр.

### Windows runtime

Реальный запуск на Windows **не выполнялся**: в окружении нет Windows runtime и
нет Wine. MinGW cross-build не считается проверкой Windows runtime. Пакет
собран и проверен упаковщиком (PE32+ x86-64, полный DLL-набор, manifest).

## Снимки

`evidence/stage-04.3-w/` (реальный framebuffer, не синтетические изображения):

- `01_initial_world.png` — tick 0, hash `F580A5CBF3258E80`;
- `02_running.png` — tick 7 после `Start` и 0.25 c при 1x;
- `03_after_steps.png` — tick 12 после пяти `Step`;
- `04_reset_same_seed.png` — tick 0, hash `F580A5CBF3258E80` (совпадает с
  начальным).

Лог capture-режима:

```text
initial tick=0 hash=F580A5CBF3258E80 alive=8 food=12 units=60
running tick=7 hash=7936DE1AF56F3927 alive=8 food=12 units=60
after_steps tick=12 hash=1B716BAB9100D51C alive=8 food=12 units=60
reset tick=0 hash=F580A5CBF3258E80 alive=8 food=12 units=60
```

## Windows-пакет

`dist/windows-x64/`:

- `NeuralWorld.exe`;
- `SDL3.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll`;
- `manifest.json`.

Запуск: `dist/windows-x64/NeuralWorld.exe`. Среда разработки не требуется.
Сборка использует консольную подсистему, поэтому рядом с окном может появляться
консоль.

## Границы этапа

- Музыка/поведение не добавлялись; нейросеть и biология не менялись.
- Snapshot v2, Save/Load и Stage 04.4/04.5 не входили в этот этап; они
  реализованы в последующих Stage 04.4–04.6.
- Несвязанного рефакторинга нет; commit не создавался.

## Предлагаемое сообщение коммита

```text
stage 04.3-w: add desktop world viewer and item scene
```
