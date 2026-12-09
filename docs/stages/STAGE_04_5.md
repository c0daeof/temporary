# Stage 04.5 — Food Decay, Fatigue and Active Rest

**Статус:** реализован, прошёл независимый аудит и проверку Windows Runtime,
принят; commit `f1a223a5d101d38f67746bbb64aa0663ab5c4a15`. Stage 04.6
реализован и принят отдельно; Stage 05 — дизайн подготовлен.

## Цель

Завершить физиологию Stage 04 тремя механиками и показать их в PC Viewer:

1. Food Decay — постепенная порча Food за biological ticks;
2. Fatigue — накопление усталости при успешном Move и дополнительная
   энергетическая стоимость движения;
3. Active Rest — восстановление fatigue с расходом энергии через
   `ActionKind::Rest`.

Death Inventory (возврат Inventory умершего) уже реализован в Stage 04.4 и не
переписывался; добавлены только регрессии взаимодействия с decay.

## Утверждённые параметры

| Параметр | Значение |
|---|---:|
| `fatigue_per_move` | 100 |
| `fatigue_cost_at_max` | 100 |
| `rest_energy_cost_per_tick` | 10 |
| `rest_recovery_per_tick` | 1000 |
| `fatigue_recovery_per_tick` | 10 |
| `fatigue_per_carried_mass` | 10 |

`max_fatigue=100000`, `initial_fatigue=0`, `carry_cost_per_mass=10`,
`base_carry_mass=2000`, `move_cost_per_tick=20`, `basal_cost_per_tick=10`,
`initial_energy=80000`, `default_max_energy=100000` не менялись.

Валидация: `fatigue_cost_at_max <= default_max_energy`;
`rest_energy_cost_per_tick <= kMaxPhysiologyMilli`;
`rest_recovery_per_tick <= max_fatigue`.

## Food Decay

Формула (ровно один раз за biological tick):

```text
freshness = max(0, freshness - decay_per_tick)
```

- только `ItemCategory::Food`; Material не портится;
- `decay_per_tick == 0` — без порчи; freshness 0 остаётся 0;
- не меняются ItemId, quantity, unit_mass, позиция, категория и carried;
- предметы не создаются/удаляются/перемещаются;
- ground и carried Food портятся одинаково;
- фаза выполняется после всех Eat/Pickup/Drop/Rest и deferred stabilize, до
  physiology;
- обход: ground ascending World item slot, затем carried ascending organism
  slot и inventory order; carried не обрабатывается повторно в ground-проходе;
- Eat использует freshness до decay; полностью съеденный Food удалён и decay не
  получает; частично съеденный — портится после Eat;
- предмет, подобранный/оставленный в этом tick, получает ровно один decay;
- Food в Inventory ещё Active организма портится независимо от дальнейшей
  смерти; возвращённый после смерти Food сохраняет уменьшенную freshness и
  второй раз в этом tick не портится.

Demo Food: `decay_per_tick = 5`, начальная freshness 900 → полная порча за 180
ticks. Историческое evidence Stage 04.4 не изменялось.

## Fatigue и Move cost

Успешный Move:

```text
fatigue_after = clamp(fatigue_before
                      + fatigue_per_move
                      + fatigue_per_carried_mass * carried_mass / 1000,
                      0, max_fatigue)
```

Стоимость успешного Move (Core helper `movement_energy_cost`, до прироста
fatigue):

```text
move_energy_cost = move_cost_per_tick
                 + carry_cost_per_mass * carried_mass / 1000
                 + fatigue_cost_at_max * fatigue_before / max_fatigue
```

- integer-only, `milli_mul_div`, truncation toward zero, int64-промежутки;
- blocked/None Move не получают move/carry/fatigue cost;
- basal и action costs добавляются отдельно.

Примеры (без груза): fatigue 0 → move 20, total tick 30; fatigue 50000 →
move 70, total 80; fatigue 100000 → move 120, total 130.

## Active Rest

`ActionKind::Rest` теперь полноценное действие:

- не двигает организм, игнорирует MoveDir, не трогает items;
- успешен при `fatigue > 0`; при `fatigue == 0` — no-op без action cost;
- успешный Rest: `energy_cost = rest_energy_cost_per_tick` сверх basal;
  `fatigue -= rest_recovery_per_tick` (clamp 0);
- Rest **заменяет** пассивное `fatigue_recovery_per_tick`, а не суммируется;
- idle/blocked Move/Eat/Pickup/Drop сохраняют пассивное восстановление;
- starvation/regeneration/age/death — существующая логика; Rest не защищает от
  голодания;
- один action на организм, Move и interaction взаимоисключающи.

## Tick order

1. Preflight + global ownership invariants.
2. Sense всех living.
3. Decide всех living.
4. Validation всех ActionCommand до первой мутации.
5. Move.
6. Interaction: Eat/Pickup/Drop/Rest.
7. Deferred stabilize при необходимости.
8. Food Decay.
9. Physiology (moved/rest/action costs, basal, starvation/regen/age/death).
10. Death marking.
11. Removal + существующий возврат Inventory умершего.
12. Tick counter.

Порядок ascending-slot сохранён; Controller не видит промежуточного мира.

## PC Viewer

- статистика: количество Food, min/avg freshness, число испорченных до 0;
- Food на карте окрашивается по реальной freshness (зелёный → коричневый);
- выбранный организм: freshness/decay/nutrition каждого предмета, fatigue,
  Move cost breakdown (base/carry/fatigue/total) через Core helper, параметры
  Rest и число Rest ticks до нуля;
- ручной Rest через `ManualOverrideController → SimulationSession → Simulation`;
  доступен только на паузе, во время Run отклоняется; UI явно сообщает паузу;
- `WanderController` остаётся Move-only; автономных Eat/Rest нет;
- все запросы read-only и не меняют state hash.

## Evidence

`evidence/stage-04.5/` (реальный framebuffer, BMP→PNG):

- `01_initial_world.png` — freshness 900, decay 5;
- `02_food_decay.png` — tick 40, freshness 700;
- `03_food_spoiled.png` — tick 180, freshness 0 у всей Food;
- `04_fatigue_and_move_cost.png` — fatigue 9660, predicted move 29;
- `05_rest_before_step.png` — ручной Rest выбран до Step;
- `06_rest_after_step.png` — fatigue 9660→8660, energy 75655→75635;
- `07_food_in_inventory.png` — Food в Inventory, freshness 895.

Capture deterministic (два прогона дают идентичные BMP и лог).

Capture-лог:

```text
initial tick=0 hash=06E082DD5805DD61 alive=8 food=12 units=60 inv=0 demo_move=1
freshness_initial count=12 min=900 avg=900 spoiled=0
food_decayed tick=40 hash=FD8692E76B2376A3 alive=8 food=12 units=60 inv=0 demo_move=1
freshness_decayed tick=40 count=12 min=700 avg=700 spoiled=0
food_spoiled tick=180 hash=0E4D40E3F7F6B7A4 alive=8 food=12 units=60 inv=0 demo_move=1
freshness_spoiled tick=180 count=12 min=0 avg=0 spoiled=12
fatigue_move_cost tick=180 hash=0E4D40E3F7F6B7A4 alive=8 food=12 units=60 inv=0 demo_move=1
selected fatigue=9660 predicted_move=29
rest_pending tick=180 hash=0E4D40E3F7F6B7A4 alive=8 food=12 units=60 inv=0 demo_move=1
rest_before fatigue=9660 energy=75655
rest_result tick=181 hash=1444C2BD6E20DD92 alive=8 food=12 units=60 inv=0 demo_move=1
rest_after fatigue=8660 energy=75635
food_in_inventory tick=1 hash=A3453DB6A2683CB3 alive=8 food=11 units=55 inv=1 demo_move=1
inventory_food item=3/1 fresh=895
```

## Snapshot v1 и hash

- `World::state_hash` уже включает freshness/decay; decay меняет World hash.
- Новые tuning-поля добавлены в `Simulation::state_hash`, `same_tuning`,
  `stage04_2_snapshot_compatible` и validation-hash `parse_simulation` в том же
  порядке.
- Бинарная структура Snapshot v1 не менялась.
- Extended tuning-поля не входят в v1 payload и при чтении получают текущие
  значения по умолчанию (default-member-initializers).
- Так как `fatigue_per_move` изменился с 0 на 100, совместимость с файлами
  Snapshot v1, созданными до Stage 04.5, **не гарантируется**.
- Миграция, конвертер и поддержка старых файлов не реализуются — согласно
  решению владельца проекта; бинарный формат и Snapshot implementation не
  менялись. Snapshot v2 — Stage 04.6.

## Проверки

См. итоговый отчёт Stage 04.5. Core tests: **527** (было 501), добавлен
`tests/test_decay_rest.cpp`. Desktop tests включают ручной Rest, read-only
freshness/move-cost, decay в demo и отсутствие автономных Eat/Rest.

## Ограничения

- Snapshot v2, MCU runtime snapshot/restore, растения, грибы, environment,
  температура, wall-clock и Stage 05 не реализованы.
- Demo Food использует ускоренную provisional-порчу (5/tick) для
  наблюдаемости.
- Windows Runtime проверяется владельцем; MinGW cross-build не является
  runtime-проверкой.

## Изменённые файлы

Core: `core/include/neuralworld/{physiology_tuning.h,organism.h,simulation.h}`,
`core/src/{organism.cpp,simulation.cpp,snapshot.cpp}`.
Tests: `tests/CMakeLists.txt`, новый `tests/test_decay_rest.cpp`,
`tests/test_organism.cpp`, `tests/test_tuning_tick.cpp`,
`tests/test_carry.cpp`, `tests/test_snapshot.cpp`.
Desktop: `desktop/src/{sim_runner.h,sim_runner.cpp,desktop_main.cpp,world_view.cpp}`,
`desktop/tests/test_sim_runner.cpp`.
Docs/evidence: `README.md`, `docs/PROJECT_ROADMAP.md`, `docs/stages/README.md`,
`docs/stages/STAGE_04_DESIGN.md`, `docs/stages/STAGE_04_5.md`,
`docs/architecture/{SIMULATION.md,ORGANISM_PHYSIOLOGY.md,
DESKTOP_WORLD_VIEWER.md}`, `evidence/stage-04.5/`.

## Предлагаемое сообщение коммита

```text
stage 04.5: implement food decay fatigue and rest
```
