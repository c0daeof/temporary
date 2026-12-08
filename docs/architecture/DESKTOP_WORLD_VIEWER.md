# Desktop World Viewer (Stage 04.3-W)

Первый визуально работающий Desktop-просмотрщик мира. Он показывает реальное
состояние Core (мир, организмы, лежащие предметы), даёт управление симуляцией и
камерой, но не содержит биологических правил и не подменяет нейросеть.

## Границы

- Desktop использует только публичный Core API и `SimulationSession`; прямой
  работы с `Simulation`/`NeuralController` в обход сессии нет.
- Core не зависит от SDL3, Dear ImGui, Desktop и файловой системы.
- Viewer не двигает организмы, не ищет и не имитирует еду, не меняет состояние
  Core ради визуального эффекта.
- Snapshot v2, Save/Load, Stage 04.4/04.5 и изменения neural schema не
  затрагиваются.

## Компоненты

```
desktop/
  src/sim_runner.{h,cpp}   SimulationRunner: детерминированная сцена, тики,
                           Step, Reset, скорость, лимит тиков на кадр, статистика
  src/world_view.{h,cpp}   SDL-текстура рельефа + overlay организмов/предметов,
                           панорамирование и зум камеры
  src/desktop_main.cpp     SDL3 + Dear ImGui UI, обработка ввода, capture mode
  tests/test_sim_runner.cpp тесты runner без окна
```

`SimulationRunner` владеет `SimulationSession`, `Config`, `PhysiologyTuning` и
списком `OrganismId`. Он аккумулирует реальное время и выполняет фиксированные
биологические тики (`kBaseTicksPerSecond = 30`). Скорость и лимит тиков на кадр
меняют только количество тиков за кадр, но не размер биологического шага.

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
(`F580A5CBF3258E80` при tick 0) совпадает до и после `Reset`; это проверяется
тестом `test_reset_restores_identical_demo_scene` и фиксируется в capture-логе.

## Ограничение текущей нейросети

Стандартная сеть (`build_default_network`) пока состоит только из входных и
выходных нейронов: у неё нет синапсов и ненулевых смещений. Поэтому реальный
`NeuralController` не генерирует действий, и организмы остаются неподвижными.
Это честно показано в интерфейсе и в этом документе. Движение и питание появятся
только когда Core начнёт выдавать действия; скриптовых контроллеров и фиктивных
метрик активности/съеденной пищи в Desktop нет.

Именно поэтому в статистике нет счётчика съеденной пищи: достоверного источника
такого показателя в текущем Core нет.

## Интерфейс

- **World View** занимает основную площадь: текстура рельефа, организмы
  (оранжевые), пища (зелёная), материал (синий), контур стартовой пещеры.
- **Камера**: колесо — зум к курсору, перетаскивание — панорамирование, кнопка
  `Reset Camera` — возврат к обзору всего мира. Пропорции сохраняются при
  изменении размера окна; зум ограничен (вплоть до 32 px/клетка), панорама не
  выходит за пределы мира.
- **Управление**: `Start`, `Pause`, `Step` (ровно один биологический tick, только
  на паузе), `Reset`, слайдер скорости, слайдер максимального числа тиков на
  кадр.
- **Статистика**: tick, seed, живые/заспавненные организмы, предметы на земле,
  пища на земле, суммарные единицы пищи на земле, исполненные тики за кадр,
  `state_hash`. Все значения читаются из публичного Core API.
- Тёмный инженерный стиль, прямоугольные панели без скруглений.

## Сборка и запуск (Linux)

```sh
cmake --preset linux-native-desktop-deps
cmake --build --preset linux-native-desktop-deps
./build/linux-native-desktop-deps/desktop/neuralworld_desktop
```

Опции командной строки:

```text
--frames N   выйти после N отрисованных кадров
--capture D  детерминированная серия снимков в каталог D
--help       справка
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
Windows в этом окружении не выполнялся (см. отчёт Stage 04.3-W).

## Снимки

Capture-режим запускает настоящее приложение, отрисовывает реальные кадры через
SDL3/ImGui и сохраняет содержимое framebuffer. Снимки Stage 04.3-W лежат в
`evidence/stage-04.3-w/`:

- `01_initial_world.png` — начальный мир (tick 0);
- `02_running.png` — после `Start` и 0.25 c при 1x (tick 7);
- `03_after_steps.png` — после пяти `Step` (tick 12);
- `04_reset_same_seed.png` — после `Reset` (tick 0, тот же `state_hash`).

Команда воспроизведения:

```sh
SDL_VIDEODRIVER=offscreen ./build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture evidence/stage-04.3-w
```
