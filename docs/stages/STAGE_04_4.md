# Stage 04.4 — Pickup/Drop, Carry Capacity and Load Costs

**Статус:** реализован с корректирующим проходом после независимого аудита,
прошёл проверку Windows Runtime, принят; commit
`a6abbc169be3bde19e5d0a8751d1b2fa6ca6dd78`.

## Цель

Добавить в Core действия Pickup/Drop, ограничение переносимой массы и стоимость
переноски, используя существующие fixed Inventory и item registry, и отразить
фактический результат в PC Viewer.

## Утверждённые provisional defaults

Согласованы владельцем перед реализацией:

| Параметр | Значение | Смысл |
|---|---|---|
| `base_carry_mass` | `2000` milli | грузоподъёмность |
| `pickup_action_cost` | `5` milli energy | стоимость успешного Pickup |
| `drop_action_cost` | `5` milli energy | стоимость успешного Drop |
| `carry_cost_per_mass` | `10` milli energy / 1000 mass | доп. стоимость успешного Move |
| `fatigue_per_carried_mass` | `10` (без изменений) | доп. fatigue за успешный Move |
| `fatigue_per_move`, `eat_action_cost` | `0` (без изменений) | вне объёма этапа |

Демо-пища имеет массу `5 × 120 = 600`, материал — `300`. При capacity 2000 три
пищевых предмета (1800) помещаются, четвёртый (2400) отклоняется. Все значения —
provisional-гипотезы, не доказанные биологические константы.

## Pickup semantics

Target — ground item в probe-клетке направления `ActionCommand.move`. Успех:

1. ground item существует и активен (`World::item_at`, не carried);
2. в Inventory есть свободный слот;
3. `current_mass + item_mass <= base_carry_mass` (overflow-safe `int64`);
4. тот же `ItemId` добавляется в Inventory, `World::set_item_carried` помечает
   его carried;
5. `ItemValue` не копируется и не пересоздаётся.

Food и Material допустимы. Нет предмета/слота/места/направления или перегруз →
штатный no-op без action cost.

## Drop semantics

Target — probe-клетка направления. Выбирается первый занятый Inventory slot по
возрастанию индекса. Успех:

1. клетка в границах, Empty, без Soil, тела и другого ground item
   (`World::can_place_item`);
2. `World::place_item` использует тот же `ItemId`, задаёт новые координаты и
   снимает carried;
3. `ItemId` удаляется из Inventory;
4. `ItemValue` сохраняется без изменений.

`MoveDir::None`, пустой Inventory и недоступная клетка → no-op без action cost.

## Минимальные изменения Core API

- `item_total_mass(value, out)` — overflow-safe `quantity * unit_mass`.
- `World::can_place_item(x, y)`;
- `World::set_item_carried(ItemId)` — ground → carried;
- `World::place_item(ItemId, x, y)` — carried → ground с координатами;
- `Sensors::max_carry_mass` теперь `tuning.base_carry_mass`;
- `gather_sensors(..., tuning = kDefaultPhysiologyTuning)`.

Существующие `ActionKind::Pickup/Drop`, schema 2 и 64/14 каналов сохранены.
Новой neural schema нет.

## Tick и инварианты

- Sensors → Decide → validation всех ActionCommand → Move → Interaction
  (Eat/Pickup/Drop ascending slot) → deferred stabilize → Physiology → death →
  removal → tick counter.
- Move и interaction взаимоисключающие; один организм делает не более одного
  действия за tick.
- При конфликте первый успешный организм ascending slot получает предмет или
  клетку; последующие видят изменённое состояние и получают no-op.
- Ownership invariants сохраняются: ground item не в Inventory, carried item
  принадлежит ровно одному организму, нет дублей/stale/ orphan references.
- Успешные Pickup/Drop платят action cost; неуспешные — только basal.
- Load energy/fatigue начисляются только за успешный Move.
- Всё allocation-free, integer-only и deterministic.

## Snapshot v1

Snapshot v2 не реализован. Бинарный формат v1 не менялся. Новые tuning-поля
входят в `Simulation::state_hash`, `same_tuning`, v1 compatibility guard и
restore-hash. Non-default `base_carry_mass`/`pickup_action_cost`/
`drop_action_cost` и любые item/inventory состояния отклоняются v1 политикой.

## PC Viewer

- Статистика: ground items, ground food, food units, carried items, carried
  mass, state hash.
- Выбранный организм: масса, capacity, остаток, ItemId/категория/количество/
  масса каждого предмета, fatigue/energy.
- Ground item исчезает с земли при Pickup и появляется на новой клетке при
  Drop (реальный World overlay).
- Ручное тестовое управление: Pickup/Drop + направление для выбранного
  организма; команда идёт через `Controller → Simulation::tick`, не меняет Core
  напрямую. Явно помечено как test control, не интеллект; остальные организмы
  продолжают WanderController.
- `--capture-carry DIR` создаёт реальные снимки через framebuffer.
- Постоянное требование PC Viewer сохранено без оговорок.

## Корректирующий проход после независимого аудита

Аудит выявил три дефекта; исправления минимальны и не меняют уже принятую
механику Pickup/Drop/carry.

### Death и carried items

Причина: `Simulation::remove_organism()` удалял тело и слот, но не обрабатывал
Inventory, оставляя carried items без владельца; следующий `tick()` отклонялся
по ownership invariant.

Решение (transitional Stage 04, совместимо с Stage 04.5): тело освобождается
через новый `World::remove_body_deferred` (без промежуточной стабилизации), затем
каждый carried item по возрастанию inventory slot возвращается на землю тем же
`ItemId`/`ItemValue` — сначала старый 3×3 footprint row-major, затем кольцо
`N, NE, E, SE, S, SW, W, NW`; после раскладки выполняется один `stabilize()`.
Если свободной клетки нет, предмет удаляется по явному документированному
правилу Stage 04 (не скрытая потеря). Полное распределение inventory умершего
остаётся за Stage 04.5. Public `remove_organism` использует тот же путь; tick
removal — ascending slot, как раньше.

### Удаление carried item

Причина: `Simulation::remove_item()` вызывал `World::remove_item` без проверки
carried, удаляя предмет, на который ещё ссылается Inventory.

Решение: public `Simulation::remove_item` отклоняет carried item с
`InvalidArgument` до любой мутации; ground item удаляется как раньше. Состояние и
state hash при отказе не меняются.

### Ручное управление во время Run

Причина: `queue_manual_command()` принимал команду при `running_ == true`, но
`step()` её не исполнял; команда оставалась в очереди и могла выполниться на
следующем автоматическом тике.

Решение: `queue_manual_command` отклоняет команду при running и ничего не
оставляет в очереди; `start()` очищает pending-команду; UI отключает ручные
элементы во время Run и явно сообщает, что нужна пауза. WanderController и
автоматические тики не изменены.

## Проверки

| Проверка | Результат |
|---|---|
| `./build/linux-native/tests/nw_tests` | **501 test(s) passed** |
| `ctest --test-dir build/linux-native` | 2/2 passed |
| `ctest --test-dir build/linux-native-desktop-deps` | 3/3 passed (включая `desktop_runner_tests`) |
| `ctest --test-dir build-clang` | 2/2 passed (501 tests) |
| `ctest --test-dir build-san` | 2/2 passed (ASan+UBSan, 501 tests) |
| MinGW Core cross-build | OK |
| MinGW Desktop cross-build | OK |
| `package-windows` | OK |
| `git diff --check` | OK |

Core-тесты покрывают: Pickup Food/Material, отсутствие предмета, None-направление,
полный Inventory, перегруз и точную границу, Drop success, Drop в Soil/границу/
тело/предмет, пустой Inventory, первый занятый slot, сохранение ItemId/ItemValue,
конфликты Pickup и Drop, ownership, success/no-op costs, load energy/fatigue,
overflow-safe mass, Sensors/neural input 37, детерминизм/state hash,
отсутствие мутаций при invalid commands, World transfer API. Корректирующий
проход добавляет: death с пустым и непустым Inventory, раскладку предметов на
ground с сохранением ItemId, последующий tick и ownership invariant,
детерминизм death-drop, public `remove_organism` с Inventory, отказ
`remove_item` для carried item с неизменным state hash, успешное удаление ground
item.
Desktop-тесты: ручной Pickup и Drop через Core, изменение Inventory/ItemId,
запрет ручных команд при выключенном временном источнике, read-only статистика и
отсутствие изменения state hash при визуализации/инспекции. Корректирующий
проход добавляет: отказ ручной команды во время Run, пустую очередь после
отказа, отсутствие ручного действия на автоматическом тике, успешный ручной
Pickup после Pause, очистку pending-команды при Start.

### Windows runtime

Реальный запуск на Windows в этом окружении **не выполнялся** (нет Windows
runtime и Wine). MinGW cross-build не считается Windows runtime. Пользователь
проверит пакет самостоятельно.

## Windows package

`dist/windows-x64/NeuralWorld.exe` + `SDL3.dll`, `libgcc_s_seh-1.dll`,
`libstdc++-6.dll`, `libwinpthread-1.dll`, `manifest.json`.

## Скриншоты

`evidence/stage-04.4/` (реальный framebuffer):

- `01_initial_world.png` — исходный мир и ground items;
- `02_selected_before_pickup.png` — выбранный организм до Pickup;
- `03_pickup_success.png` — успешный Pickup, Inventory 1/4, масса 600;
- `04_drop_success.png` — Drop, тот же ItemId на новой клетке;
- `05_drop_blocked.png` — Drop в занятую клетку: carried остался, Inventory
  не изменился;
- `06_mass_and_costs.png` — масса 600, остаток 1400, fatigue 6, energy
  `79945 → 79909` после loaded Move.

Capture-лог:

```text
initial tick=0 hash=5324D422AEF8C973 alive=8 food=12 units=60 inv=0 demo_move=1
before_pickup tick=0 hash=5324D422AEF8C973 alive=8 food=12 units=60 inv=0 demo_move=1
before_pickup mass=0 energy=80000 fatigue=0 inv=0
pickup_success tick=1 hash=A3F9B07FAF299F32 alive=8 food=11 units=55 inv=1 demo_move=1
pickup_success mass=600 energy=79985 fatigue=0 inv=1
drop_blocked tick=2 hash=BBCEEB3307363798 alive=8 food=11 units=55 inv=1 demo_move=1
drop_blocked dir=N cell=124,62 inv=1 carried=1
drop_success tick=3 hash=A92FEDD3A53A5ED6 alive=8 food=12 units=60 inv=0 demo_move=1
drop_success dir=SE cell=126,66 inv=0
mass_and_costs tick=5 hash=0AD7396ED67D430E alive=8 food=11 units=55 inv=1 demo_move=1
mass_and_costs dir=S mass=600 energy=79945->79909 fatigue=0->6
```

## Ограничения

- Rest, порча пищи, полноценное распределение inventory умершего (Stage 04.5),
  охота, генетика, размножение, обучение и Snapshot v2 не реализованы
  (Stage 04.5/04.6 и позже). Death handling возвращает carried items на землю
  как transitional правило Stage 04 (см. корректирующий проход выше).
- Стандартная сеть всё ещё без синапсов; Pickup/Drop в Viewer — ручное test
  control, не автономное поведение.
- Новые neural channels/schema не добавлялись.
- Hash изменился из-за новых tuning defaults; литеральные хеши Stage 04.3-W.1
  относятся к коммиту того этапа (`444f2a6`).

## Изменённые файлы

Core: `core/include/neuralworld/{item.h,physiology_tuning.h,sensors.h,world.h}`,
`core/src/{item.cpp,sensors.cpp,world.cpp,simulation.cpp,snapshot.cpp}`.
Tests: `tests/CMakeLists.txt`, новый `tests/test_carry.cpp`,
`tests/test_simulation.cpp`, `tests/test_sensors.cpp`. Desktop:
`desktop/src/{sim_runner.h,sim_runner.cpp,desktop_main.cpp}`,
`desktop/tests/test_sim_runner.cpp`. Docs/evidence:
`README.md`, `docs/PROJECT_ROADMAP.md`, `docs/stages/README.md`,
`docs/stages/STAGE_04_DESIGN.md`, `docs/stages/STAGE_04_4.md`,
`docs/architecture/{SIMULATION.md,SENSORS.md,ORGANISM_PHYSIOLOGY.md,
CONTROLLER.md,DESKTOP_WORLD_VIEWER.md}`, `evidence/stage-04.4/`.

## Предлагаемое сообщение коммита

```text
stage 04.4: implement pickup drop and carrying costs
```
