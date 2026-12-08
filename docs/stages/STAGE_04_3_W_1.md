# Stage 04.3-W.1 — Live Simulation Visualization

**Статус:** реализован, проверен и принят владельцем проекта, включая успешную
проверку Windows Runtime.

## Цель

Сделать принятый Desktop World Viewer живым: организмы реально перемещаются по
миру через существующий Core pipeline Move, а Viewer показывает фактическое
состояние реализованных механизмов.

## Постоянное правило проекта

С этого этапа действует постоянное архитектурное и процессное требование:

> Каждый завершённый этап и каждый завершённый субэтап NeuralWorld должен иметь
> видимое представление в PC Viewer. Если этап не меняет состояние симуляции,
> его результат представляется через информацию, диагностический индикатор,
> состояние реализации или иной достоверный элемент Viewer. Нельзя откладывать
> визуализацию до Stage 10 из-за отсутствия новой биологической механики.

Viewer показывает реальное состояние Core, не дублирует и не симулирует
механику отдельно, честно показывает отсутствующие возможности и не меняет
исходы симуляции.

## Аудит механизмов → API → визуализация

| Механизм | Публичный API | Отражение в Viewer |
|---|---|---|
| Мир и рельеф (Stage 01) | `Simulation::world()`, `World::cell/width/height/start_cave` | текстура рельефа, контур пещеры, камера |
| Тела и перемещение (Stage 02/03.4) | `World::body`, `Organism::body`, `Simulation::organism` | организмы по актуальным координатам; реальное движение |
| Предметы (Stage 04.1) | `World::item_id_at_slot/item`, `Simulation::item/item_at` | пища и материал, счётчики на земле |
| Инвентарь и усталость (Stage 04.2) | `Organism::inventory`, `Simulation::inventory_mass` | панель выбранного организма |
| Schema v2 / действия / еда (Stage 04.3) | `Organism::intent`, Controller/Sensors | последний intent, реальные Move-команды через Core; еда не изображается |
| Session и управление (Stage 03.5/04.3-W) | `SimulationSession` | Start/Pause/Step/Reset, seed, tick, hash |

Потребление пищи реализовано в Core, но текущий временный источник выдаёт только
Move, а стандартная сеть не генерирует Eat. Поэтому еда не показывается как
активность и не подменяется скриптом.

## Временный источник движения

Минимальное расширение публичного Core API:

```cpp
Status SimulationSession::tick(Controller& controller);
```

Перегрузка выполняет ровно один биологический тик с явно переданным
`Controller`; она не сохраняет и не копирует контроллер и не трогает внутренний
`NeuralController` и его hash. Существующий `tick()` продолжает использовать
`NeuralController`.

Desktop-источник — `desktop/src/wander_controller.{h,cpp}`:

- реализует `Controller::decide`, выдаёт только `ActionKind::Move`;
- детерминирован: использует `Organism::id`, `phys.age_ticks` и read-only
  `Sensors`, без RNG, floating point и собственного изменяемого состояния;
- не обращается к `World`/`Organism` напрямую и не меняет координаты;
- выбирает первое явно свободное направление из probe-сенсоров, иначе
  вращающееся направление; заблокированные ходы остаются заблокированными.

`SimulationRunner` владеет `WanderController` и флагом
`demo_movement_enabled_` (по умолчанию включён). При включённом источнике тик
вызывает `session_.tick(wander_controller_)`, при выключенном — обычный
`session_.tick()` (NeuralController). Переключатель не изменяет состояние
NeuralController; тот связывается лениво при первом обычном тике, как и раньше.

Команда проходит через реальный Core pipeline: `Controller::decide` → валидация
`ActionCommand` в `Simulation::tick` → `move_phase` → `World::move_body` с
проверкой границ, столкновений и занятости. Физиология (стоимость Move,
усталость, энергия) применяется Core; движение отражается в состоянии и hash.

## Что теперь видно в Viewer

- реальный рельеф и границы, организмы с актуальными координатами и видимым
  перемещением;
- пища и материалы, изменение количества предметов;
- выбранный мышью организм: ID, координаты, энергия, здоровье, усталость,
  возраст, последний intent, инвентарь, переносимая масса; кнопки Focus/Clear;
- общая статистика: tick, seed, живые организмы, предметы на земле, пища и
  единицы пищи, предметы в инвентарях, ticks/frame, state hash;
- переключатель временного источника движения и честная пометка, что это не
  биологическое поведение.

## Нейросеть в Viewer (read-only)

Добавлено минимальное публичное read-only API без изменяющего доступа и без
изменения вычисления сети:

- `Network::neuron_at_slot` / `synapse_at_slot` — перебор активных элементов;
- `Network::neuron_capacity` / `synapse_capacity`;
- `Network::input_channel_count()` / `output_channel_count()` из schema;
- `NeuralController::network(OrganismId)` — `const Network*` только для
  связанного организма, без ленивого связывания/вычисления;
- `SimulationSession::network(OrganismId)` и passthrough в `SimulationRunner`.

Панель выбранного организма показывает schema-версии, количество входных и
выходных каналов, активные нейроны по типам (input/hidden/output), активные связи
(ноль выводится явно) и компактную схему реальных нейронов/связей. Фиктивных
связей и значений нет. При включённом временном Move-источнике NeuralController
не связывается, поэтому панель честно показывает «not bound»; после обычного
NeuralController-тика отображается фактическая связанная сеть. Тесты проверяют
read-only характер доступа и неизменность `state_hash`.

## Проверки

| Проверка | Команда | Результат |
|---|---|---|
| Core tests | `./build/linux-native/tests/nw_tests` | **478 test(s) passed** |
| Linux native | `ctest --test-dir build/linux-native` | 2/2 passed |
| Desktop | `ctest --test-dir build/linux-native-desktop-deps` | 3/3 passed |
| Clang | `ctest --test-dir build-clang` | 2/2 passed |
| ASan/UBSan | `ctest --test-dir build-san` | 2/2 passed |
| MinGW Core cross-build | `cmake --build build/windows-x64-mingw-core` | OK |
| MinGW Desktop cross-build | `cmake --build build/windows-x64-mingw-desktop-deps` | OK |
| Windows package | `--target package-windows` | OK |

Новые Core-тесты: явный контроллер двигает организм через Core, не трогает
NeuralController; детерминизм; соблюдение границ/коллизий; возврат к обычному
`tick()`; неинициализированная сессия; read-only доступ к сети (schema, каналы,
нейроны, нулевые связи) и неизменность hash. Новые Desktop-тесты: движение
включено и воспроизводимо; выключение останавливает тела; Step/Reset; выбор
организма и read-only статистика не меняют state hash; сеть не связывается при
временном источнике и доступна только как read-only.

### Windows runtime

Реальный запуск на Windows проверен пользователем и подтверждён успешным
(Windows Runtime принят). MinGW cross-build дополнительно подтверждает сборку,
но сам по себе не заменяет runtime-проверку.

## Windows package

`dist/windows-x64/NeuralWorld.exe` с `SDL3.dll`, `libgcc_s_seh-1.dll`,
`libstdc++-6.dll`, `libwinpthread-1.dll`, `manifest.json`.

## Скриншоты

`evidence/stage-04.3-w.1/` (реальный framebuffer capture-режима):

- `01_initial_world.png` — мир при запуске (tick 0, hash `F580A5CBF3258E80`);
- `02_organisms_moving.png` — организмы в движении (tick 22);
- `03_selected_organism.png` — выбранный организм с параметрами (tick 22);
- `04_world_changed.png` — мир после нескольких тиков (tick 45);
- `05_movement_off.png` — источник движения выключен (tick 67, тела не
  изменились);
- `06_neural_network.png` — реальная schema и структура NeuralController;
- `07_reset_same_seed.png` — Reset (tick 0, hash совпадает с начальным).

Capture-лог:

```text
initial tick=0 hash=F580A5CBF3258E80 alive=8 food=12 units=60 inv=0 demo_move=1
moving tick=22 hash=160B2145FB1DCD92 alive=8 food=12 units=60 inv=0 demo_move=1
selected tick=22 hash=160B2145FB1DCD92 alive=8 food=12 units=60 inv=0 demo_move=1
changed tick=45 hash=03B67067932980D3 alive=8 food=12 units=60 inv=0 demo_move=1
movement_off changed_bodies=0 tick=67
movement_off tick=67 hash=9839F2444EAAF49F alive=8 food=12 units=60 inv=0 demo_move=0
neural_network tick=67 hash=9839F2444EAAF49F alive=8 food=12 units=60 inv=0 demo_move=0
reset tick=0 hash=F580A5CBF3258E80 alive=8 food=12 units=60 inv=0 demo_move=1
```

## Ограничения

- Временный источник — не поведение, не интеллект и не биологическая
  способность; он будет заменён/дополнен настоящим управлением организмов.
- NeuralController остаётся штатным источником при выключенном переключателе, но
  стандартная сеть пока без синапсов, поэтому действий не выдаёт.
- Поиск пищи, обучение, память, генетика и Stage 04.4 не реализуются.
- Snapshot v2 и Save/Load не добавлялись.

## Границы

Работа только в `main`; Stage 04.4 не начат. Этап принят после независимой
проверки и успешного Windows Runtime теста.
