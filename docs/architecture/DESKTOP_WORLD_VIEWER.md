# Desktop World Viewer (Stage 04.3-W / 04.3-W.1 / 04.4 / 04.5)

Desktop-просмотрщик мира, который показывает реальное состояние Core (мир,
организмы, лежащие и переносимые предметы, инвентарь, грузоподъёмность,
freshness/decay, fatigue, стоимость движения и физиологию выбранного организма)
и даёт управление симуляцией и камерой. С Stage 04.3-W.1 организмы реально
перемещаются через существующий Core pipeline Move; для наблюдаемости
используется временный детерминированный Desktop-источник команд. Stage 04.4
добавляет Pickup/Drop, реальную массу и остаток грузоподъёмности; Stage 04.5
добавляет отображение порчи Food, fatigue-dependent стоимости Move и ручной Rest.
Viewer не содержит биологических правил и не подменяет нейросеть.

## Постоянное правило проекта

Каждый завершённый этап и каждый завершённый субэтап NeuralWorld должен иметь
видимое представление в PC Viewer. Viewer показывает фактическое состояние Core,
не дублирует и не симулирует механику отдельно, честно показывает отсутствующие
возможности и не меняет исходы симуляции. Если этап не меняет состояние
симуляции, его результат представляется через информацию, диагностический
индикатор, состояние реализации или иной достоверный элемент Viewer; откладывать
визуализацию до Stage 10 из-за отсутствия новой биологической механики нельзя.
Фальшивая биология и фиктивные данные запрещены.

## Границы

- Desktop использует только публичный Core API и `SimulationSession`; прямой
  работы с `Simulation`/`NeuralController` в обход сессии нет.
- Core не зависит от SDL3, Dear ImGui, Desktop и файловой системы.
- Viewer не меняет координаты организмов напрямую, не ищет и не имитирует еду,
  не меняет состояние Core ради визуального эффекта. Временный источник команд
  проходит через реальный Core pipeline и отключаем.
- Snapshot binary/Save/Load Viewer не реализует и не изменяет. Viewer
  показывает read-only snapshot diagnostics (format version, measure
  size/status, error) через `snapshot_measure`; текущий диагностический формат
  — v3. Save/Load UI отсутствует.
  Restore contract (полная замена target, target unchanged при ошибке)
  относится к Core. Stage 04.4
  (Pickup/Drop, carry capacity, load costs) и Stage 04.5 (Food Decay,
  fatigue-dependent Move cost, Active Rest) уже реализованы; Viewer отражает их
  фактическое состояние и не реализует биологию сам.

## Компоненты

```
desktop/
  src/sim_runner.{h,cpp}     SimulationRunner: сцена, тики, Step, Reset,
                             скорость, тики/кадр, переключатель источника,
                             статистика и выбор организма
  src/wander_controller.{h,cpp} временный детерминированный Move-источник
  src/world_view.{h,cpp}     SDL-текстура рельефа + overlay организмов/предметов,
                             панорамирование, зум, выбор и подсветка
  src/desktop_main.cpp       SDL3 + Dear ImGui UI, ввод, capture mode
  tests/test_sim_runner.cpp  тесты runner без окна
```

`SimulationRunner` владеет `SimulationSession`, `Config`, `PhysiologyTuning`,
`WanderController` и списком `OrganismId`. Он аккумулирует реальное время и
выполняет фиксированные биологические тики (`kBaseTicksPerSecond = 30`).
Скорость и лимит тиков на кадр меняют только количество тиков за кадр, но не
размер биологического шага.

### Временный источник движения

Core получил минимальную перегрузку `SimulationSession::tick(Controller&)`:
контроллер передаётся на один тик, не сохраняется и не копируется, внутренний
`NeuralController` и его hash не затрагиваются. Обычный `tick()` продолжает
использовать `NeuralController`.

`WanderController` — Desktop-only, stateless и детерминированный (id организма,
`age_ticks` и read-only сенсоры; без RNG и floating point). Он выдаёт только
`ActionKind::Move`; выбор направления — минимальное блуждание с учётом probe-
сенсоров, а не поиск пищи или целенаправленная навигация. При включённом
источнике runner вызывает `session_.tick(wander_controller_)`, при выключенном —
`session_.tick()`. Заблокированные ходы остаются заблокированными; границы,
столкновения, занятость клеток и физиологические затраты применяет Core.

## Демонстрационная сцена

Сцена детерминирована для фиксированного seed (`123456789`) и не использует
случайность вне существующей генерации мира:

- мир `256 x 128`, стартовая пещера `16 x 8`;
- 8 организмов (`spawn_initial_group`, настоящие `NeuralController`);
- 12 пищевых предметов (`ItemCategory::Food`, `ItemKind::TestFood`,
  `quantity = 5`, `unit_nutrition = 4000`, `freshness = 900`);
- 6 материальных предметов (`ItemCategory::Material`,
  `ItemKind::TestMaterial`, `unit_mass = 300`).

Свободные клетки сканируются детерминированно: сначала стартовая пещера, затем
остальной мир; выбранные позиции равномерно распределяются по списку свободных
клеток. Предметы создаются через `SimulationSession::spawn_item`, то есть через
те же правила Core, что и биологические операции.

`Reset` заново создаёт ту же сцену при том же seed. Начальный `state_hash`
совпадает до и после `Reset` (это проверяется тестом
`test_reset_restores_identical_demo_scene` и фиксируется в capture-логе);
конкретное значение зависит от tuning — для текущего Stage 04.4 это
`5324D422AEF8C973`, для исторического коммита Stage 04.3-W.1 — `F580A5CBF3258E80`.

Временный источник движения включён по умолчанию, поэтому после `Start`/`Step`
организмы перемещаются по пещере. Один организм может оставаться заблокированным
другими телами/предметами/грунтом — это допустимо: движение никогда не обходит
проверки Core. `Reset` возвращает сцену и hash к начальному состоянию; состояние
переключателя при этом сохраняется.

## Ограничение текущей нейросети

Стандартная сеть (`build_default_network`) пока состоит только из входных и
выходных нейронов: у неё нет синапсов и ненулевых смещений, поэтому
`NeuralController` не генерирует действий. При выключенном временном источнике
организмы не двигаются; при включённом движется именно Core-механика Move, а не
скрипт, меняющий координаты.

Потребление пищи реализовано в Core (Stage 04.3), но временный источник выдаёт
только Move, а стандартная сеть не генерирует Eat. Поэтому еда не показывается
как активность и не подменяется скриптом; счётчик съеденной пищи в Desktop
отсутствует.

## Интерфейс

- **World View** занимает основную площадь: текстура рельефа, организмы
  (оранжевые), пища (зелёная), материал (синий), контур стартовой пещеры.
- **Камера**: колесо — зум к курсору, перетаскивание — панорамирование, кнопка
  `Reset Camera` — возврат к обзору всего мира. Пропорции сохраняются при
  изменении размера окна; зум ограничен (вплоть до 32 px/клетка), панорама не
  выходит за пределы мира. Клик по организму выбирает его; `Focus Selection`
  центрирует камеру на выбранном организме.
- **Управление**: `Start`, `Pause`, `Step` (ровно один биологический tick, только
  на паузе), `Reset`, слайдер скорости, слайдер максимального числа тиков на
  кадр, переключатель временного источника движения.
- **Выбранный организм**: ID (slot/generation), координаты, энергия, здоровье,
  усталость, возраст, последний intent, инвентарь, переносимая масса, текущая
  грузоподъёмность и остаток доступной массы; для каждого предмета — ItemId
  (slot/generation), категория, количество, масса, freshness/decay и вычисленная
  nutrition; расчётная стоимость Move (base + carry + fatigue) через Core helper;
  параметры Rest (recovery/energy/passive recovery и число Rest ticks до нуля);
  кнопки `Focus Selection`, `Clear`.
- **Ручное тестовое управление**: выбор Pickup/Drop/Rest и направления для
  выбранного организма; команда уходит через реальный Controller → Simulation
  tick pipeline. Rest игнорирует направление и при нулевой fatigue является
  no-op. Это явно помеченное тестовое управление, не интеллект; при включённом
  временном Move-источнике остальные организмы продолжают Wander. Неудачная
  команда — штатный no-op, видимый по неизменённому состоянию. Ручные действия
  доступны только на паузе: во время Run элементы управления отключены, а
  `queue_manual_command` отклоняет команду и ничего не оставляет в очереди,
  поэтому она не может выполниться на следующем автоматическом тике.
- **Нейросеть выбранного организма (read-only)**: schema-версии, число входных и
  выходных каналов, активные нейроны по типам (input/hidden/output), активные
  связи (ноль показывается явно) и компактная схема реальных нейронов/связей.
  При активном временном Move-источнике NeuralController не связывается, поэтому
  панель честно сообщает, что сеть не связана; после обычного NeuralController-
  тика показывается фактическая связанная сеть. Доступ только `const Network*`.
- **Выбранный организм**: ID, energy/health/fatigue/age, Uniform attempt count,
  intent, inventory и существующие параметры.
- **Выбранное растение**: ID, species, возраст в тиках, biomass/max biomass,
  сумма tissue, derived reserve (`biomass - tissue`), damage в milli и
  composition (Root/Stem/Leaf), плюс Compact-порядок сегментов с cell/tissue.
  Все значения читаются из фактического `Simulation::plant()`; новые сегменты
  появляются в World View после реального Core Growth.
- **Статистика**: tick, seed, живые/заспавненные организмы, предметы на земле,
  пища на земле, суммарные единицы пищи на земле, количество Food, min/avg
  freshness, число испорченных до нуля Food, переносимые предметы и суммарная
  переносимая масса, исполненные тики за кадр, `state_hash`. Все значения
  читаются из публичного Core API. Food на карте окрашивается по реальной
  freshness (зелёный → коричневый), без фиктивных анимаций.
- **PLANT SENSORS**: read-only таблица для выбранного организма при активной
  schema3: направления `kSensorDirections`, `plant_present`, `plant_edible`
  (0..255), encoded present/edible schema3 `NeuralInputs` (0..256). Для
  schema 1/2 честно показывается, что каналы 64–79 неактивны; значения не
  вычисляются Desktop-кодом.
- **ENVIRONMENT**: read-only секция после `SIMULATION`, показывает поля
  `Environment` из `Simulation::environment()` на текущем тике:
  `Day phase` (`0..999 / 1000`), `Temperature` (точное значение
  `temperature_milli`, отформатированное как `X.XXX °C`), `Humidity`
  (`humidity_milli / 1000`) и `Precipitation`
  (`precipitation_milli / 1000`). Desktop не вычисляет Environment
  самостоятельно, не кэширует его между кадрами и не использует погодную
  анимацию.
- Тёмный инженерный стиль, прямоугольные панели без скруглений.

## Сборка и запуск (Linux)

```sh
cmake --preset linux-native-desktop-deps
cmake --build --preset linux-native-desktop-deps
./build/linux-native-desktop-deps/desktop/neuralworld_desktop
```

Опции командной строки:

```text
--frames N         выйти после N отрисованных кадров
--capture D        серия снимков Stage 04.3-W.1 в каталог D
--capture-carry D  серия снимков Stage 04.4 (Pickup/Drop) в каталог D
--capture-physiology D серия снимков Stage 04.5 (decay/fatigue/rest) в каталог D
--capture-plants D Phase 1.2.1 static Plant capture into D
--capture-environment D Phase 1.2.2 Environment capture into D
--capture-flora D Phase 1.2.3.1 Growth capture into D
--capture-eat D   Phase 1.2.3.2 Plant Eat capture into D
--capture-sensors D Phase 1.2.3.3 Plant Sensors capture into D
--help             справка
```

Тесты:

```sh
ctest --test-dir build/linux-native-desktop-deps --output-on-failure
```

## Windows-сборка и запуск

Кросс-сборка MinGW и упаковка:

```sh
cmake --preset windows-x64-mingw-desktop-deps
cmake --build --preset windows-x64-mingw-desktop-deps
cmake --build build/windows-x64-mingw-desktop-deps --target package-windows
```

Результат: `dist/windows-x64/` с `NeuralWorld.exe`, `SDL3.dll`,
`libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll` и
`manifest.json`. Запуск — двойной клик по `dist/windows-x64/NeuralWorld.exe` или
запуск этого файла из проводника. Устанавливать среду разработки не нужно.
Сборка использует консольную подсистему, поэтому рядом с окном может появляться
консоль.

MinGW cross-build не является проверкой Windows runtime. Реальный запуск на
Windows проверен пользователем и подтверждён успешным; подробности — в отчёте
Stage 04.3-W.1.

## Снимки

Capture-режим запускает настоящее приложение, отрисовывает реальные кадры через
SDL3/ImGui и сохраняет содержимое framebuffer. Снимки Stage 04.3-W.1 лежат в
`evidence/stage-04.3-w.1/`:

- `01_initial_world.png` — мир при запуске (tick 0);
- `02_organisms_moving.png` — организмы в движении (tick 22, источник включён);
- `03_selected_organism.png` — выбранный организм с параметрами;
- `04_world_changed.png` — мир после нескольких тиков (tick 45);
- `05_movement_off.png` — источник движения выключен (тела не двигаются);
- `06_neural_network.png` — реальная схема и структура NeuralController;
- `07_reset_same_seed.png` — Reset (tick 0, тот же `state_hash`).

Команда воспроизведения W.1-серии:

```sh
SDL_VIDEODRIVER=offscreen ./build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture evidence/stage-04.3-w.1
```

Снимки Stage 04.4 лежат в `evidence/stage-04.4/`:

- `01_initial_world.png` — исходный мир и ground items;
- `02_selected_before_pickup.png` — выбранный организм до Pickup (масса 0);
- `03_pickup_success.png` — успешный Pickup: Inventory 1/4, масса 600,
  ground items уменьшились, energy 79985;
- `04_drop_success.png` — успешный Drop: Inventory пуст, тот же ItemId лежит
  на целевой клетке;
- `05_drop_blocked.png` — Drop в занятую клетку: предмет остался carried,
  Inventory не изменился;
- `06_mass_and_costs.png` — переносимый груз 600, остаток 1400, fatigue 6 и
  снижение энергии после loaded Move.

Команда воспроизведения Stage 04.4:

```sh
SDL_VIDEODRIVER=offscreen ./build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture-carry evidence/stage-04.4
```

Снимки Stage 04.5 лежат в `evidence/stage-04.5/`:

- `01_initial_world.png` — исходный мир, Food freshness 900 и decay 5;
- `02_food_decay.png` — после 40 ticks freshness 700;
- `03_food_spoiled.png` — после 180 ticks freshness 0 у всей Food;
- `04_fatigue_and_move_cost.png` — выбранный организм с fatigue и разложением
  Move cost (base/carry/fatigue);
- `05_rest_before_step.png` — ручной Rest выбран в UI до Step;
- `06_rest_after_step.png` — после Step fatigue уменьшилась, энергия списана;
- `07_food_in_inventory.png` — Food в Inventory выбранного организма с
  отображением freshness.

Команда воспроизведения Stage 04.5:

```sh
SDL_VIDEODRIVER=offscreen ./build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture-physiology evidence/stage-04.5
```

`state_hash` зависит от tuning; литеральные хеши в отчёте Stage 04.3-W.1
относятся к коммиту того этапа. После Stage 04.5 initial hash текущей сборки —
`06E082DD5805DD61` (demo Food имеет `decay_per_tick=5`, поэтому hash отличается
от Stage 04.4; evidence Stage 04.4 остаётся историческим).

Снимки Stage 05-B Phase 1.2.2.4 (Environment) лежат в
`evidence/stage-05-b/phase-1.2.2.4/`:

- `01_environment_tick0.bmp` — tick 0, Environment panel;
- `02_environment_tick3000.bmp` — tick 3000 после 3000 реальных Core ticks;
- `README.md` — команда, seed, ticks, значения Environment и checksums.

Команда воспроизведения Environment-серии:

```sh
./build/linux-native-desktop-deps/desktop/neuralworld_desktop   --capture-environment evidence/stage-05-b/phase-1.2.2.4
```

Снимки Stage 05-B Phase 1.2.3.1 (Flora Growth) лежат в
`evidence/stage-05-b/phase-1.2.3.1/`:

- `01_flora_tick0.bmp` — tick 0, Species A biomass/tissue/segments/age;
- `02_flora_tick1300.bmp` — tick 1300 после реальных Core ticks: новый Leaf,
  biomass/tissue и age обновлены;
- `README.md` — команда, seed, ticks, реальные значения и checksums.

Команда воспроизведения Flora-серии:

```sh
./build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture-flora evidence/stage-05-b/phase-1.2.3.1
```

Снимки Stage 05-B Phase 1.2.3.2 (Plant Eat/Uniform) лежат в
`evidence/stage-05-b/phase-1.2.3.2/`:

- `01_eat_initial.bmp` — tick 1, plant biomass/tissue до Eat;
- `02_eat_depleted.bmp` — tick 48, depleted Leaf удалён Flora Update, Stem
  остаётся;
- `03_eat_actor_counter.bmp` — tick 48, Selected Organism panel с Uniform
  attempts;
- `04_eat_regrown.bmp` — tick 2000, реальная Regeneration/Growth после
  подходящего Environment;
- `README.md` — команда, seed, ticks, реальные значения и checksums.

Команда воспроизведения Eat-серии:

```sh
./build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture-eat evidence/stage-05-b/phase-1.2.3.2
```

Снимки Stage 05-B Phase 1.2.3.3 (Plant Sensors) лежат в
`evidence/stage-05-b/phase-1.2.3.3/`:

- `01_sensors_no_plant.bmp` — все plant-каналы нулевые;
- `02_sensors_root.bmp` — живой Root: present=1, edible=0;
- `03_sensors_edible.bmp` — Stem/Leaf: present=1, edible=255;
- `README.md` — команда, seed, ticks, значения Sensors/NeuralInputs и checksums.

Команда воспроизведения Sensors-серии:

```sh
./build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture-sensors evidence/stage-05-b/phase-1.2.3.3
```
