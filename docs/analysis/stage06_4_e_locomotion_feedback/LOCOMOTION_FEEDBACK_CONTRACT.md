# Stage 06.4-E — Locomotion Perception and Execution Feedback Contract

**Статус:** DESIGN + SOURCE AUDIT ONLY. Реализация не выполнялась.
**Baseline:** branch `main`, HEAD `8501debd7c1ed1c3336169028b54204286178a40`.
**Область:** контракт для Directional Clearance и Previous Move Result без изменения
Neural authority, Core Move/Gravity semantics, physiology, tick order, decoder и
Factory ID0/ID1. Документ не является разрешением на реализацию: каждый пункт
implementation plan требует отдельного решения владельца.

---

## 1. Executive conclusion

Stage 06.4-D подтвердил два структурных ограничения Production Factory ID0:

1. **Неполное восприятие геометрии.** Восемь сенсорных пробников
   (`center + 2*vector`, `core/src/sensors.cpp:87-121`) не покрывают полный
   `3×3` destination footprint. Obstacle может находиться в cells назначения,
   не попадая ни в один probe; тогда neural outputs остаются положительными,
   а Core Move отклоняется геометрией.
2. **Отсутствие результата предыдущего Move.** `last_intent` — это направление
   последней Move-команды, записанное до проверки геометрии
   (`core/src/simulation.cpp:1125`), а не результат исполнения.
   `ActionExecutionDiagnostics.moved` и `GravityExecutionDiagnostics.fell`
   являются временными host-диагностиками (`core/include/neuralworld/simulation.h:19-37`),
   не входят в `Sensors` и не различают `MoveBlocked` и `Move/None`.

Минимальный контракт:

- **Contract A (Directional Clearance):** в Sense для каждого живого организма
  вычислять 8 булевых результатов `World::can_place_body({bx+dx, by+dy, 3, 3},
  self.body)` по направлениям `N,NE,E,SE,S,SW,W,NW`. Это чисто сенсорная,
  read-only информация; Core не выбирает направление и ничего не резервирует.
- **Contract B (Previous Move Result):** хранить на организме компактное
  перечисление `PreviousMoveResult { NoMoveIntent, MoveSucceeded, MoveBlocked }`,
  сформированное непосредственно в Move phase предыдущего успешного тика,
  передавать его в Sense следующего тика и не смешивать с Gravity/итоговой
  координатой.
- **Новая схема:** **schema4**, 91 Input channel = 80 существующих schema3 +
  8 Directional Clearance + 3 Previous Move Result one-hot; Output остаётся
  14. Новая **Factory ID2** имеет 105 нейронов (91 Input + 14 Output, 0 Hidden,
  +11 к текущим 94), что укладывается в лимит 128.
- **Snapshot:** оба контракта **нельзя** реализовать без изменения Snapshot.
  Clearance транзиентен, но Previous Move Result является persistent состоянием,
  а schema4/Factory ID2 не представимы в NWS3: v3 header допускает только
  schema3 и factory kind ≤ 1 (`core/src/snapshot.cpp:2207-2212`), а v3
  organism slot (91 B) не содержит поля результата Move. Требуется **NWS4 /
  Snapshot v4** с минимальным расширением Simulation section на 32 байта.
- **Runtime/limits:** предложение укладывается в `kMaxNeuronsPerNetwork = 128`
  и `kMaxSynapsesPerNetwork = 192` (`core/include/neuralworld/neural_network.h:12-13`),
  не требует heap/FP/RNG в hot path, не меняет tick order и physiology.

---

## 2. Текущая реализация и точные source references

| Подсистема | Текущее поведение | Source references |
|---|---|---|
| Schema и capacity | schema1 = 40/9, schema2 = 64/14, schema3 = 80/14; `kMaxNeurons=128`, `kMaxSynapses=192`; `NeuralInputs` содержит 80 значений | `core/include/neuralworld/neural_network.h:12-33`; `core/src/neural_network.cpp:88-118`; `core/src/neural_network.cpp:510-555` |
| Factory ID0 / ID1 | ID0 — schema3, 80 Input + 14 Output = 94 neuron, 80 enabled synapses, 0 Hidden, Identity, bias 0; ID1 — schema2, 78 neuron, 0 synapses; factory kind mapping 0/1 | `core/src/neural_factory.cpp:44-130`; `core/src/neural_controller.cpp:28-37`; `core/src/simulation_session.cpp:51-56` |
| Direction vectors | `N {0,-1}`, `NE {1,-1}`, `E {1,0}`, `SE {1,1}`, `S {0,1}`, `SW {-1,1}`, `W {-1,0}`, `NW {-1,-1}` | `core/src/sensors.cpp:18-28` |
| Sensor gathering | `gather_sensors(world,self)` проверяет body 3×3, читает body x/y, `last_intent=self.intent`, physiology; probes `center+2*vector`; `supported` — три клетки `(bx..bx+2, by+3)` solid; flora overload заполняет Plant fields | `core/src/sensors.cpp:36-129`; `core/src/sensors.cpp:132-199`; `core/include/neuralworld/sensors.h:29-74` |
| Encoding | 80 channels: OOB0..7, Soil8..15, neighbour_body16..23, supported24, last_intent25..33 one-hot, ratios34..38, reserved39=0, item_present40..47, item_is_food48..55, freshness56..63, plant_present64..71, plant_edible72..79; Q8.8 `256` | `core/src/neural_io.cpp:42-125` |
| Decoding | Movement channels 0..8 (`N..NW,None`), strict positive unique max; action channels 9..13 (`Move,Eat,Pickup,Drop,Rest`), strict positive unique max, default `ActionCommand{}` = `Move/None`; tie/absence → None/default | `core/src/neural_io.cpp:28-38`; `core/src/neural_io.cpp:127-164` |
| Network evaluation | `Network::evaluate` validates inputs, accumulates bias + enabled synapses from current Input values or stored `output_q8_8`; writes `output_q8_8`; outputs are direct function of current inputs for Factory ID0 (no Hidden/recurrent path); 768 B stack temp arrays | `core/src/neural_network.cpp:387-488` |
| NeuralController | `evaluate`: `encode_sensors` → `network.evaluate` → `decode_action`; `decide`: lazily builds/validates/binds schema2/3 factory network, then evaluates; rejects unsupported schema | `core/src/neural_controller.cpp:145-204`; `core/src/neural_controller.cpp:19-26` |
| Tick order | Preflight → Environment → **Sense** → **Decide** → validate commands → **Move** → **Interaction** → Food Decay → Flora Update → **Gravity** → **Physiology** → Death marking → Removal → diagnostics → tick_count++ | `core/src/simulation.cpp:1492-1973`; Sense `:1555-1565`; Decide `:1567-1575`; validate `:1577-1593`; Move `:1595-1599`; Interaction `:1601-1878`; Decay `:1880-1885`; Flora `:1887-1893`; Gravity `:1895-1900`; Physiology `:1902-1926`; Death `:1928-1934`; Removal `:1936-1948`; diagnostics `:1950-1967` |
| Move execution | Apply pass ascending slot: action != Move skip; `organism.intent = command.move` **before** geometry; direction None skip; `can_place_body(candidate, own body)` false → `continue` blocked; success → `move_body` and `moved[i]=1` | `core/src/simulation.cpp:1111-1149`; intent `:1125`; blocked `:1139-1140`; success `:1142-1147` |
| Geometry | `can_place_body` checks valid size/ignore body, world bounds, all 3×3 cells Empty (not Soil), no ground item at any cell, no flora overlay, no other active body overlap; own body ignored | `core/src/world.cpp:541-575`; `move_body` rejects non-adjacent, repeats `can_place_body`, calls `stabilize()` `core/src/world.cpp:626-649` |
| Interaction | Target `(body.x+1+2*dx, body.y+1+2*dy)`; Eat/Pickup/Drop/Rest; action != Move already skipped in Move phase; `moved` controls Physiology action-cost branch; no simultaneous Move+Eat | `core/src/simulation.cpp:1601-1878`; target `:1634-1639`; Eat `:1641-1806`; physiology `:1902-1926` |
| Gravity | Independent phase after Interaction/Flora; candidate `(x,y+1)`; falls iff `can_place_body(candidate, own body)`; diagnostic `valid/fell`; no dependence on `supported`; no Move cost | `core/src/simulation.cpp:1422-1489`; order `:1895-1900` |
| Physiology | Basal every living tick; activity action cost only if `moved==0` (Eat/Pickup/Drop/Rest); Move cost/fatigue only if `moved`; Gravity displacement has no neural Move cost | `core/src/simulation.cpp:1902-1926`; `core/src/organism.cpp:103-179` |
| Diagnostics | `ActionExecutionDiagnostics{valid,command,moved,ate,picked,dropped,rested}`; `GravityExecutionDiagnostics{valid,fell}`; populated after Removal; transient, non-serialized, excluded from state hash; getters | `core/include/neuralworld/simulation.h:19-37`; `core/src/simulation.cpp:1950-2001` |
| Organization / slot lifecycle | `allocate_slot` clears `slot.organism = Organism{}`, increments generation, sets Active; `remove_organism` clears slot to `Organism{}` and frees; `initialize_organism` sets initial physiology/fields | `core/src/simulation.cpp:251-272`; `core/src/simulation.cpp:867-922`; `core/src/organism.cpp:37-56` |
| Snapshot v3 | NWS3/v3 fixed sections: world fixed1364+cells, items9732, plants2692, simulation3104, controller148384, header128, directory28, footer8; organism slot91 B; controller slot4637 B (29+128*12+192*16); no-fungi fixed165552 (with fungi170192); validates schema3/factory≤1/schema2-3 per slot; restore staging + atomic swap | `core/src/snapshot.cpp:431-465`; sizes formula `:512-515`; header validation `:2190-2213`; factory/schema/controller validation `:3874-3951`; simulation write/parse `:3471-3868`; controller write/parse `:3953-4155`; restore header/hash/swap `:4274-4586` |
| Hashes | `Simulation::state_hash()` mixes world, tuning, active organism fields incl. intent and inventory (not feedback); `state_hash_v3` adds counter, flora/env/plants; controller hash covers factory kind/slots/network neuron+synapse records; session hash combines simulation/controller hashes | `core/src/simulation.cpp:2003-2121`; `core/src/neural_controller.cpp:61-122`; `core/src/simulation_session.cpp:121-140` |
| Viewer | Panel displays Neural Intent/outputs, Core command/result, `Command moved`, Gravity `fell`, and `Position changed = execution.moved || gravity.fell`; selected panel shows Position/Supported but not clearance/previous result/actual delta | `desktop/src/desktop_main.cpp:407-466`; `:730-755`; `desktop/src/sim_runner.cpp:478-518` |

### 2.1. Наблюдаемое ограничение 50 vs 80 synapses

Старый утверждённый дизайн описывал 50 synapses: 3 support-синапса (N/E/W),
8 Food movement, 8 Plant movement, 15 blocker-синапсов (3 направления × 5) и
16 Eat = `3+8+8+15+16=50` (`docs/analysis/stage06_2_a_network_design/PRODUCTION_NETWORK_DESIGN.md:286-361`).
Текущий рабочий Factory ID0 — это расширение Stage 06.4-A на все 8 направлений:
8 support + 8 Food + 8 Plant + 40 blockers + 16 Eat = **80**
(`core/src/neural_factory.cpp:69-105`), +30 синапсов = +5 support +25 blockers;
тесты явно требуют 80 (`tests/test_neural_factory.cpp:94-105,152`). Это не
дублирование и не ошибка счёта. В `HEAD` factory ещё не содержит schema3
synapses; 50 и 80 относятся к разным состояниям рабочего дерева. Текущий
исходник и runtime-сеть соответствуют сценарию Stage 06.4-C.

---

## 3. Directional Clearance contract

### 3.1. Семантика

Ввести в `Sensors` read-only поле:

```cpp
std::array<std::uint8_t, 8> move_clearance{}; // N,NE,E,SE,S,SW,W,NW; 1=clear,0=blocked
```

`move_clearance[d] = 1` iff для направления `d` с вектором `(dx,dy)` из
`kDirectionVectors` (`core/src/sensors.cpp:18-28`):

```cpp
Body candidate{body->x + dx, body->y + dy, 3, 3};
world.can_place_body(candidate, self.body)
```

`World::can_place_body` (`core/src/world.cpp:541-575`) проверяет ровно:

- границы World для всего прямоугольника `3×3`;
- каждую из 9 клеток назначения: `CellType::Empty` (Soil блокирует);
- отсутствие ground item в каждой клетке (`item_at`; carried items не видны);
- отсутствие flora overlay (Plant segments / overlay != 0xFFFF);
- отсутствие перекрытия с другим Active body (`bodies_overlap`);
- собственное тело исключается через `ignore = self.body` (проверка `find_slot(ignore)` и body ignore в `bodies_overlap`).

То есть clearance — это **точный результат существующей Core geometry**, а не
комбинация terrain/neighbour/item/plant probe-сигналов. Он бинарный: несколько
препятствий в одной destination-области всё равно дают `0`; причина/тип
препятствия не передаётся.

### 3.2. Где и когда вычисляется

- В Sense phase до любого `NeuralController::decide`, для каждого живого
  организма: `gather_sensors(*this, slot.organism, sensors[i], tuning_)`
  (`core/src/simulation.cpp:1555-1565`). Внутри `gather_sensors` доступен
  `const World&` и проверенный `3×3` `Body`; вызов `world.can_place_body`
  read-only, без allocation/mutation.
- Clearance вычисляется из текущего положения тела и текущего World **до**
  Decision/Move. Собственное тело в текущей позиции не учитывается; candidate
  сдвинут на один cell по направлению.
- Clearance является только сенсорной информацией. Core не выбирает
  направление, не резервирует cells, не перемещает тело и не запрещает
  команду: он лишь сообщает сети результат geometry check.
- Clearance не зависит от `supported`: он возвращает геометрическую
  возможность даже при `supported == 0` (например, тело в воздухе). `supported`
  остаётся отдельным входом и не является разрешением на движение; gating
  `supported` — обязанность neural policy/Factory, а не Core автоматического
  разрешения или запрета.

### 3.3. Supported / Gravity / несколько препятствий

| Ситуация | Clearance | Пояснение |
|---|---|---|
| `supported == 1` | Независимо `1/0` по каждому direction | support проверяет только 3 клетки под телом; clearance проверяет 9 клеток destination |
| `supported == 0` | Независимо `1/0` | тело в воздухе может иметь свободное destination; Core не превращает `supported==0` в автоматическое разрешение движения |
| Gravity displacement предыдущего тика | На следующем тике вычисляется от нового body x/y и нового World | Gravity уже завершил предыдущий тик; Move Result предыдущего тика при этом не меняется (см. Contract B) |
| Partial footprint overlap | `0` для затронутого направления | `can_place_body` проверяет все 9 клеток, даже если старый probe пуст |
| Несколько препятствий/body/item/Plant | `0` (бинарно) | причина не ранжируется; network выбирает открытое направление самостоятельно |
| Невалидный/устаревший body id | `gather_sensors` возвращает false, Sense завершает тик ошибкой | Нормальный tick не вызывает `decide` |

### 3.4. Расхождение Sense-time clearance и реального Move

Текущий порядок: все Sense и Decide выполняются до первого Move
(`core/src/simulation.cpp:1555-1593`), затем Move phase применяет команды в
возрастающем порядке slot (`:1111-1149`). Между Sense и применением Move:

- более ранний по slot организм может переместиться и занять destination-cell;
- `World::move_body` вызывает `stabilize()` (`core/src/world.cpp:626-649`),
  который может изменить Soil;
- clearance не резервирует клетки и не блокирует других.

В Move phase авторитетной остаётся повторная проверка
`world_.can_place_body(candidate, organism.body)` (`simulation.cpp:1138-1140`):
если clearance устарел, Core не выбирает альтернативное направление, а
отклоняет Move и формирует `MoveBlocked` для следующего решения. Следующий
Sense пересчитает clearance уже от нового World. Гарантия «clearance ==
последующий Move» без reservation/изменения порядка не предоставляется;
контракт сознательно фиксирует clearance как advisory snapshot Sense-time и
запрещает Core alternative direction/fallback.

---

## 4. Previous Move Result contract

### 4.1. Тип и хранение

```cpp
enum class PreviousMoveResult : std::uint8_t {
    NoMoveIntent = 0,
    MoveSucceeded = 1,
    MoveBlocked = 2,
};
```

Минимальное persistent место — поле в `Organism`:
`PreviousMoveResult previous_move_result = PreviousMoveResult::NoMoveIntent;`
рядом с `Organism::intent` (`core/include/neuralworld/organism.h:46-59`).
Это фиксированный 1-байтовый enum без строк/динамических структур. Хранение
в `Organism` естественно привязано к `OrganismId`/generation, сбрасывается
`Organism{}` при `allocate_slot`/`remove_organism` и уже сериализуется в
organism record Snapshot. `last_intent` не перегружается: он сохраняет
прежнюю семантику направления последней Move-команды (`sensors.cpp:51`;
set before geometry `simulation.cpp:1125`).

### 4.2. Точные значения

| Значение | Условие формирования в Move phase | Не является |
|---|---|---|
| `NoMoveIntent` | `command.action != ActionKind::Move` **или** `command.move == MoveDir::None` | Не равно «организм не двигался из-за Gravity»; Eat/Pickup/Drop/Rest с direction operand тоже дают `NoMoveIntent` |
| `MoveBlocked` | `action == Move`, `move != None`, но `world_.can_place_body(candidate, own_body) == false` | Не зависит от итоговой позиции/Gravity; Core не подменяет направление |
| `MoveSucceeded` | `action == Move`, `move != None`, `can_place_body == true`, `World::move_body` успешно выполнен | Не означает ненулевой итоговый delta: Gravity позже может компенсировать Movement |

Результат формируется непосредственно из ветвей `move_phase`
(`core/src/simulation.cpp:1121-1147`), а не выводится из `ActionExecutionDiagnostics.moved`,
`GravityExecutionDiagnostics.fell` или разности координат.

### 4.3. Специальные случаи

| Ситуация | Previous Move Result | Gravity / позиция |
|---|---|---|
| Move успешен, Gravity компенсирует (`N`, затем fall) | `MoveSucceeded` | Gravity `fell=true`, итоговый delta `(0,0)`; Move cost уже применён по существующей physiology |
| Move успешен, затем организм падает | `MoveSucceeded` | Gravity отдельно; поддержка/координаты на следующем Sense — после падения |
| Move не предпринимался, Gravity переместил | `NoMoveIntent` | Gravity отдельно; не смешивается с результатом Move |
| Move заблокирован, Gravity переместил | `MoveBlocked` | Gravity `fell=true`/final delta от Gravity; Move cost не начисляется |
| Move/None | `NoMoveIntent` | `organism.intent` = None; physiology как при отсутствии успешного Move |
| Eat/Pickup/Drop/Rest с direction | `NoMoveIntent` | Interaction direction не является Move; Interaction/Physiology не меняются |
| Stale clearance (world изменился между Sense и Move) | `MoveBlocked` | Core отклонил Move; следующий Sense видит новую геометрию |
| Command validation error до Move | тик failed; feedback не коммитится | Диагностики невалидны; сохраняется прежнее persistent значение |

### 4.4. Жизненный цикл, failed tick, death, slot reuse

- **Первый тик после create/reset:** все `Organism` создаются с
  `previous_move_result = NoMoveIntent`; Sense первого тика видит
  `NoMoveIntent` (encoded channel 88 = 256).
- **Формирование/передача:** Move phase тика `T` записывает результат в
  локальный fixed array `std::array<PreviousMoveResult, nw::kMaxOrganisms>`
  (32 байта stack). Persistent поле обновляется только после успешного
  завершения тика (после Removal, перед/вместе с diagnostics/tick_count++).
  Decide тика `T+1` читает его через Sense `Sensors`; второй evaluation сети
  в тике нет.
- **Failed tick:** локальные pending results отбрасываются; persistent
  `previous_move_result` остаётся от последнего успешно завершённого тика.
  Diagnostics failed tick невалидны. Текущий `Simulation::tick` не делает
  полного rollback мутаций World после поздних фаз; preflight failure
  сохраняет hashes (`tests/test_tick.cpp:302-314`,
  `tests/test_simulation_session.cpp:1483-1506`), а failed tick после Move не
  является откатом — это существующее ограничение, которое контракт не
  расширяет.
- **Death/removal:** организм, умерший в Physiology, удаляется в Removal
  (`simulation.cpp:1928-1948`); его pending result не коммитится. `remove_organism`
  очищает `slot.organism = Organism{}` (`:919-920`), поэтому Free/Retired slot
  каноничен с `NoMoveIntent`.
- **Slot reuse:** `allocate_slot` использует `Organism{}` и увеличивает
  generation (`simulation.cpp:251-272`); новый организм видит
  `NoMoveIntent`, старый результат не переносится. NeuralController binding
  дополнительно проверяет `(slot,generation)` (`neural_controller.cpp:133-143`).
- **Snapshot:** v4 сохраняет поле точно; restore валидирует значение enum и
  каноничность inactive slots; v3 restore инициализирует `NoMoveIntent` для
  старых schema2/3 контроллеров, которые не читают новые каналы.

---

## 5. Точная временная семантика

Модель — **Previous-tick feedback**; порядок фаз не меняется.

Для успешного тика `T`:

1. **Preflight** (read-only) — `simulation.cpp:1504-1547`.
2. **Environment derivation** — `:1548`.
3. **Sense:** для каждого Active living организма `gather_sensors` заполняет
   существующие probes/physiology/state, `previous_move_result` из persistent
   поля (результат тика `T-1`), вычисляет `move_clearance[8]` через
   `World::can_place_body`; Supported остаётся текущим derived значением.
   Никаких мутаций World/организмов.
4. **Decide:** для каждого living организма вызывается
   `controller.decide(sensors[i],organism)` (`:1567-1575`); внутри
   `NeuralController::evaluate` (`neural_controller.cpp:145-154`) выполняется
   `encode_sensors` (91 канал для schema4; старые schema2/3 читают только
   свои каналы) → `network.evaluate` → `decode_action`. Второй оценки нет.
5. **Validate commands** (`simulation.cpp:1577-1593`): action kind и direction
   vector; ошибка валидации завершает тик без Move и без commit feedback.
6. **Move phase** (`:1595-1599`, `move_phase` `:1111-1149`): apply pass в
   возрастающем slot; `can_place_body` — авторитетная проверка; локально
   заполняется pending result (`NoMoveIntent/MoveBlocked/MoveSucceeded`).
   Persistent feedback пока не изменяется. `organism.intent`, `moved[i]`,
   `move_body` semantics сохраняются.
7. **Interaction** (`:1601-1878`): Eat/Pickup/Drop/Rest без изменений; не
   влияет на pending Move result.
8. **Food Decay** → **Flora Update** → **Gravity** (`:1880-1900`): Gravity
   независимо исполняется, может изменить позицию; pending Move result не
   меняется.
9. **Physiology** (`:1902-1926`): использует существующий `moved[i]`/action
   flags; новые поля не меняют стоимость и не участвуют в формуле.
10. **Death marking** → **Removal** (`:1928-1948`): умершие удаляются, их
    pending result отбрасывается; inactive slots canonical `NoMoveIntent`.
11. **Commit и diagnostics:** только для Active living организмов,
    переживших тик, persistent `previous_move_result` получает pending
    значение; существующие `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics`
    остаются read-only host data; `tick_count++` (`:1969-1971`).

Итоговая схема: `Previous Tick Result (stored) → Current Sensors/Clearance →
Neural Decision → Core Validation → Move Execution → Pending Result → Successful
Tick Commit → Next Tick Result`. При failed tick commit не происходит;
предыдущее значение сохраняется. Никакой второй Decide/evaluation в одном
тике не вводится.

---

## 6. Neural schema и Factory compatibility

### 6.1. Почему новая schema

Текущая schema3 имеет фиксированные 80 Input и 14 Output
(`neural_network.h:19-27`), а `NeuralController` допускает только schema2/3
(`neural_controller.cpp:19-26`); Snapshot v3 header допускает только schema3
и factory kind≤1, контроллер — schema2/3 на слот
(`snapshot.cpp:2207-2212,3874-3931,4026-4032`). Переиспользовать/расширить
семантику существующих 80 каналов нельзя: это сломало бы старые Bound
Controllers и смысл terrain/blocker/item/Plant channels. Поэтому вводится
**новая schema4**; schema2 и schema3 сохраняют старый layout и поведение.

### 6.2. Точная раскладка schema4

| Input channels | Кол-во | Семантика | Q8.8 значение |
|---|---:|---|---|
| `0..79` | 80 | Точно существующие schema3 каналы и семантика без изменений | как сейчас (`neural_io.cpp:42-125`) |
| `80..87` | 8 | `DirectionalClearance` в порядке `N,NE,E,SE,S,SW,W,NW` | `256` если `can_place_body` true (clear), `0` если blocked |
| `88` | 1 | `PreviousMoveResult = NoMoveIntent` | `256` если true, иначе `0` |
| `89` | 1 | `PreviousMoveResult = MoveSucceeded` | `256` если true, иначе `0` |
| `90` | 1 | `PreviousMoveResult = MoveBlocked` | `256` если true, иначе `0` |
| **Итого** | **91** | | ровно один из `88..90` равен `256` при валидном Sensors |

Output channels остаются `0..13` (14 каналов), decoder (`neural_io.cpp:127-164`)
и `ActionCommand` не меняются. `NeuralInputs` должен иметь capacity 91
(например, `kSchema4InputChannels=91`, `kNeuralInputChannels` = max schema
или отдельный `kMaxNeuralInputChannels=91`; `Network::evaluate` проверяет
range для 91 значения; schema2/3 сети просто не имеют синапсов из каналов
≥64/80 и игнорируют хвост, но encoder заполняет полный 91-канальный вектор).
Для `Sensors` добавляются 8+1 байт (`move_clearance[8]` +
`previous_move_result`).

### 6.3. Factory ID2 (новая версия; ID0/ID1 не меняются)

- **Factory ID0 (текущая schema3):** 94 neuron (80+14), 80 synapses — без
  изменений; все старые Bound Controllers продолжают получать только свои
  80 входов и старое поведение.
- **Factory ID1 (schema2):** 78 neuron (64+14), 0 synapses — без изменений.
- **Factory ID2 (schema4):** новый builder, schema4, **91 Input + 14 Output
  = 105 neurons, 0 Hidden**, Identity, bias по правилам новой factory.
  Дополнительно к текущим 94 требуется **11 Input neurons** (8 clearance +
  3 feedback); `105 <= 128`, остаётся 23 свободных neuron slots.
- **Synapse budget/минимальная reference-конфигурация:** текущий ID0
  использует 80; для демонстрации обоих контрактов без Hidden достаточно
  reference-конфигурации **89 enabled synapses**: 80 существующих ID0
  synapses + 8 новых `clearance[d] → direction_d` + 1 `MoveBlocked → output8
  (None)`; при этом output biases направлений могут быть установлены в
  `-kExplorationWeights[d]`, чтобы `supported & clearance` давали
  положительный exploration только при обоих true, а `MoveBlocked` формировал
  `Move/None` pause. Это reference wiring, а не обязательная политика:
  конкретные weights/topology Factory ID2 — отдельное решение владельца
  (OD-2); лимит synapses остаётся 192, 105 neurons/89 synapses укладываются.
  Никаких новых Output channels, Hidden neurons или рекуррентных связей
  контракт не требует.

### 6.4. Совместимость и coexistence

| Контроллер/сеть | Schema | Input/Output | Neurons | Bound restore / поведение |
|---|---|---:|---:|---|
| Factory ID1 | 2 | 64/14 | 78 | Без изменений; v3 и v4 restore сохраняют старые веса; каналы80..90 игнорируются |
| Factory ID0 | 3 | 80/14 | 94 | Без изменений; v3/v4 restore не перепривязывает на ID2; новые inputs не читаются |
| Factory ID2 | 4 | 91/14 | 105 | Новая schema; restore через v4 сохраняет schema4/сеть; v3 её отвергает (`UnsupportedFactory`/`SchemaMismatch`) |

- `NeuralController::supported_runtime_network` расширяется до принятия
  schema4 наряду с 2/3; каждый слот хранит свою `Network` со своим
  `input_schema_version`, поэтому старые schema2/3 и новые schema4 контроллеры
  могут одновременно существовать в одном процессе и в одном
  `NeuralController` (per-slot factory binding проверяет generation).
- `encode_sensors` заполняет 91 канал для всех; schema2/3 просто не имеют
  синапсов из новых каналов; decoder остаётся общим 14-output.
- `SimulationSession::create` должен разрешить новый ID2 только после
  решения владельца; старые ID0/ID1 остаются допустимыми. Переключение
  default factory для новых сессий/Desktop — OD-1; автоматической миграции
  старых Bound Controllers нет.
- Старые v3 Snapshot с schema2/3 Bound Controllers должны читаться и
  восстанавливаться как раньше, без автоматической перепривязки к ID2.

---

## 7. Snapshot и state hash consequences

### 7.1. Обязательность нового Snapshot

**Да, для обоих контрактов требуется изменение Snapshot.** Directional
Clearance транзиентен и хранению не подлежит, но Previous Move Result —
persistent per organism, используемый следующим `NeuralController::decide`.
Его нельзя вывести из существующих v3 полей:

- `Organism.intent` хранит только направление последней Move-команды
  (`simulation.cpp:1125`), а не результат;
- `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` не
  сериализуются и не входят в hash (`simulation.h:19-37`, `simulation.cpp:1950-1967`);
- итоговая позиция/`supported`/body state неоднозначны для Move vs Gravity
  (`MoveSucceeded` + Gravity cancel = net0; `NoMoveIntent` + Gravity fall =
  координаты изменились; `MoveBlocked` + Gravity fall также изменились).

Кроме того, NWS3 v3 header допускает только `factory_kind <= 1` и
`input_schema=3` (`snapshot.cpp:2207-2212`), v3 `parse_controller_section`
отвергает factory kind>1 (`:4026-4032`), а v3 validation контроллера — только
schema2/3 (`:3926-3931`). v3 organism slot 91 B не имеет поля feedback
(`snapshot.cpp:453,3471-3868`). Поэтому schema4/Factory ID2 и persistent
feedback требуют **NWS4 / Snapshot v4**; нельзя оставлять v3 неизменным.

### 7.2. Минимальное расширение v4

- **Формат:** новый magic/footer `NWS4`/`NWF4`, `format_version=4`, header
  size 128 B и directory entry 28 B сохраняются; sections те же World,
  Items, Plants, Simulation, Controller (+ optional Fungi); схема CRC/atomic
  staging/swap сохраняется.
- **Persistent feedback:** `Organism::previous_move_result` u8. В simulation
  section v4 organism slot расширяется 91→92 B (поле добавляется после
  `uniform_attempt_counter`; текущий формат полей — `snapshot.cpp:3552-3586`).
  Поля до него сохраняют offset/семантику.
- **Размеры v4:**
  - `kV4OrganismSlotSize = 92`; `kV4SimulationSectionSize = 3104 + 32 = 3136`;
  - `kV4NoFungiFixedSize = 165552 + 32 = 165584`;
  - `kV4WithFungiFixedSize = 170192 + 32 = 170224`;
  - controller section остаётся **148384 B** (`32 × 4637 B`), т.к. caps
    neurons/synapses не меняются; extra active neurons/synapses помещаются в
    существующие fixed arrays;
  - world/items/plants sections размеры не меняются.
- **Header/validation v4:** `input_schema_version=4`, `output_schema_version=3`
  для Factory ID2; `factory_kind=2` (ID2); v4 принимает factory kind0/1/2 и
  schema2/3/4 на слот с проверкой endpoint/channel valid по schema4=91.
  v4 header/controller validation проверяет enum feedback в
  `{0,1,2}` для Active slots и canonical `0` для Free/Retired; restore
  сохраняет organism id/generation/feedback; CRC/hash/atomic swap как v3.
- **Hashes:** ввести `Simulation::state_hash_v4()` = v3 mix + для каждого
  Active slot byte `previous_move_result` (порядок slot ascending
  deterministic); `NeuralController::state_hash_v4()` с factory kind2;
  `Session::state_hash_v4()` = session domain/seed + simulation_v4 +
  controller_v4. Старые `state_hash()`, `state_hash_v3()`,
  `controller_hash_v3()`, `session_hash_v3()` и frozen Snapshot v3 vectors
  не менять. v4 header сохраняет v4 simulation/controller/session hashes;
  изменение только feedback меняет v4 hash; старые v3 snapshot-байты
  остаются совместимыми.
- **Переход/совместимость:**
  - v3 reader/writer остаётся для исторических schema2/3 сессий/тестов;
    v3 reader по-прежнему отвергает schema4/factory2.
  - Новые schema4/Factory ID2 сессии сохраняются только v4 (v3 возвращает
    `UnsupportedVersion`/`SchemaMismatch`); при restore v3 старых schema2/3
    контроллеров feedback инициализируется `NoMoveIntent` (старые сети его
    не читают), Bound controllers сохраняются без rebind.
  - v4 restore может содержать mixed schema2/3/4 slots; каждый network
    сохраняет свою schema/weights; старые контроллеры не перепривязываются.
  - v4 atomic restore: parse в staging, validate ownership/aggregate
    limits/hash/CRC, только затем `swap_sessions`; failed restore не меняет
    live session. Все существующие ошибки v3 сохраняют семантику.

Не разрешается сохранять feedback в reserved header bytes, в свободные
Neuron/Synapse поля или в `output_q8_8`: это либо не per-organism, либо
ломает canonical validation/сеть/восстановление старых контроллеров. Хранение
в `Organism` + один u8 в v4 organism slot — минимальное и однозначное.

---

## 8. Embedded resource impact

| Ресурс | Изменение | Оценка/источник |
|---|---|---|
| Heap / FP / RNG | 0 | Clearance вызывает существующий `can_place_body` с fixed arrays; deterministic integer; нет allocation/FP/RNG (`world.cpp:541-575`) |
| Clearance compute | До 8 вызовов `can_place_body` на каждого живого организма в Sense | Каждый вызов: bounds + до 9 cells `cell/item/overlay` checks + `bodies_overlap` по `kMaxBodies=64` (`limits.h:14`, `world.cpp:541-575`); fixed deterministic cost, худший случай 8×(9+64) проверок; на MCU подлежит измерению |
| Sensors | +8 B clearance +1 B enum (логически +9 B; alignment compiler-dependent) | `Sensors` поля `sensors.h:29-56` |
| Pending tick results | +32 B stack (`32 × 1 B`) | `kMaxOrganisms=32` (`limits.h:18`) |
| NeuralInputs | 80→91 значений × 2 B: +22 B (160→182 B) | `NeuralValue=int16` (`neural_network.h:35-36`); `Network::evaluate` temp accum/next_output 512+256 B не растёт |
| Encode/validate | +11 каналов циклов; decoder 14 без изменений | `neural_io.cpp:42-164`; `neural_network.cpp:387-488` |
| Network/Controller memory | Fixed arrays 128 neurons/192 synapses уже выделены; controller slot/снимок размер не растёт | `neural_network.h:12-13`; snapshot controller slot4637 B `snapshot.cpp:454-460` |
| Factory ID2 active size | 105 neurons (91+14) vs94; reference89 synapses vs80; 23 neuron slots spare, 103 synapse slots spare | `kMaxNeurons=128`, `kMaxSynapses=192` |
| Snapshot v4 | +32 B fixed (Simulation section +1 B ×32 organisms); controller/world/items/plants без роста | v3 fixed sizes `snapshot.cpp:431-465`; v4 no-fungi165584 B |
| Physiology/Interaction | 0 изменений стоимости/порядка | `simulation.cpp:1601-1878,1902-1926,1422-1489` |

Новых heap-структур, строк, dynamic dispatch или второго evaluation нет.
Performance on ESP32-C6 не заявляется без отдельного измерения согласно ADR-08;
reference cost — bounded fixed integer loops, но 8× `can_place_body` требует
benchmark перед production approval.

---

## 9. Acceptance scenarios

Обозначения: `clear[8]` в порядке `N,NE,E,SE,S,SW,W,NW` (`1` = clear,
`0` = blocked; encoded `256/0`); `prev` = `(NoMoveIntent, MoveSucceeded,
MoveBlocked)` encoded channels `88/89/90`; `NoMove=(256,0,0)`,
`Success=(0,256,0)`, `Blocked=(0,0,256)`. Для Core-only fixtures geometry
проверяется с детерминированной тестовой командой/сетью; policy fixtures
используют production `SimulationSession::tick()` / `SimulationRunner::step()`.

| # | Сценарий / начальное состояние | Ожидаемый clearance | Ожидаемый previous result | Ожидаемый Core result | Snapshot/restore |
|---:|---|---|---|---|---|
| 1 | Свободная поверхность, тело 3×3, все 8 destination свободны; 100 тиков/один Sense | `clear=11111111` | первый тик `NoMove=(1,0,0)`; далее по команде | Move в выбранном направлении `MoveSucceeded`; Gravity отдельно; `supported=1` | v4 сохраняет feedback и identity; v3 legacy без feedback |
| 2 | Полное препятствие в destination, не попавшее в старый probe (например, Material в `(x+3,y)` при теле `(x,y)`, E/NE probes свободны) | для E/NE `0`; остальные по геометрии; probe item/terrain может быть 0 | `NoMove` до команды; при движении в E — `Blocked` | Команда Move/E: `can_place=false` → `MoveBlocked`, позиция не меняется, Move cost 0; сеть не получает альтернативное направление от Core | v4 сохраняет `Blocked` |
| 3 | Partial overlap destination footprint (часть 3×3 клеток занята) | затронутые направления `0` (бинарно, без partial count), остальные `1` | `NoMove`/по предыдущему тику | Если выбрано затронутое направление → `MoveBlocked`; никакой частичный Move | v4 сохраняет |
| 4 | Все 8 destination физически заблокированы (тело 3×3, supported1) | `clear=00000000` | `NoMove=(1,0,0)` | При команде Move в любом направлении → `MoveBlocked`; при Move/None → `NoMoveIntent`; Core не выбирает альтернативу и не двигает | v4 сохраняет `Blocked/NoMove` |
| 5 | Move успешен: свободный E, команда Move/E, одинаковый seed/scene | `clear[E]=1`; encoded `(80+2)=256` | первый тик `NoMove=(1,0,0)` | `MoveSucceeded`; тело `(x+1,y)`; `moved=true`; Move cost по существующей physiology | v4 exact restore; следующий tick input `Success` |
| 6 | Move заблокирован: E destination blocked (включая stale world между Sense и Move); команда Move/E | E `0` (или `1` для stale clearance) | `NoMove` | `MoveBlocked`; позиция не меняется; `moved=false`; Move cost 0 | v4 сохраняет `Blocked`; следующий tick input `Blocked` |
| 7 | Move успешен + Gravity компенсирует: верхняя терраса, Move/N успешен, затем Gravity возвращает на ту же y | для N до Move `1`; после Gravity geometry пересчитывается | `NoMove` | `MoveSucceeded`, `moved=true`, `fell=true`, итоговый delta `(0,0)`; Move cost применяется один раз; результат не зависит от net delta | v4 сохраняет `Success` и фактическую позицию |
| 8 | Move заблокирован + Gravity перемещает: тело в воздухе, E destination blocked, downward candidate свободен; deterministic fixture command E | E `0`; clearance остальных по geometry; `supported=0` | `NoMove` | `MoveBlocked`, `moved=false`, Gravity `fell=true`, фактическая y+1; Move cost 0; никакого horizontal во время fall | v4 сохраняет `Blocked` и post-fall позицию |
| 9 | После успешного Move сеть получает `MoveSucceeded` на следующем тике | Sense следующего тика: clearance пересчитан от post-Move/post-Gravity тела | input89=256; 88=90=0 | `NeuralIntent`/`Command` используют новый input; Core результат соответствует новой команде | restore между тиками даёт тот же следующий input/decision/result |
| 10 | После blocked Move сеть получает `MoveBlocked` на следующем тике | Sense следующего тика от неизменённой позиции/World | input90=256; 88=89=0 | Следующая команда сети обрабатывается обычно; повторный blocked возможен только если снова выбран blocked direction (Core не выбирает альтернативу) | restore сохраняет input90=256 |
| 11 | Первый тик после reset/create | все clearance по геометрии; `supported` текущий | input88=256; 89=90=0 | Первый Decide видит `NoMoveIntent`; после успешного тика формируется новый result; reset очищает controller/simulation | Первый tick после fresh restore v3/v4 соответствует версии |
| 12 | Snapshot restore сохраняет feedback и identity | Восстановленные clearance/geometry и organism id/generation | feedback byte/one-hot совпадает с исходным | Непрерывный run и restored run дают одинаковые следующую команду, Core result, позиции, v4 hashes; v3 legacy old schema2/3 feedback=`NoMoveIntent` | v4 обязателен для schema4/feedback; v3 rejected для Factory ID2 |
| 13 | Slot reuse: organism с `MoveSucceeded`/`MoveBlocked` удалён, новый organism создан в том же slot с generation+1 | clearance нового организма по его новой позиции | новый organism `NoMove=(1,0,0)` | Старый feedback/controller generation не переносится; Core использует только нового organism | v4 validation rejected canonical/noncanonical mismatch; restore нового slot canonical NoMove |
| 14 | Детерминированное повторение одинакового сценария/seed/команд/тиков | одинаковые 8 clearance values каждый тик | одинаковая последовательность one-hot results | одинаковые Neural Intent, Core results, позиции, physiology, Gravity; одинаковые v4 hashes/snapshot bytes | Побитовое совпадение v4 snapshot восстановленных прогонов |

Дополнительно обязательны regression checks: v3 snapshots старых schema2/3
Bound Controllers восстанавливаются без rebind/с изменением поведения; Factory
ID0/ID1 топология/веса/80 synapses не меняются; `supported==0` не создаёт
автоматического движения; нет новой стоимости Move/Eat/Interaction; все 8
направлений partial obstacles проверяются отдельно (Clearance false для
каждого, даже если старый probe пуст).

---

## 10. Viewer acceptance

Минимальное отображение только реальных Core данных (read-only accessors;
Viewer не вычисляет правило поддержки/clearance/результат):

1. **Directional Clearance (Core):** `N=%u NE=%u E=%u SE=%u S=%u SW=%u W=%u NW=%u`
   или компактная 8-битная строка `Clear: N...NW`; значения из Core
   `Sensors.move_clearance`/read-only getter. Нельзя вычислять в Desktop.
2. **Previous Move Result (Core):** `Previous Move Result: NoMoveIntent |
   MoveSucceeded | MoveBlocked` из persistent `Organism` поля/read-only getter
   (результат предыдущего успешного тика, не текущей команды).
3. **Neural Intent:** существующие `action`/`direction` и outputs
   (`desktop_main.cpp:407-442`) без изменений.
4. **Текущий Core Move Result:** явно `NoMoveIntent | MoveSucceeded |
   MoveBlocked` (из текущей Core-диагностики/нового read-only поля; не
   `moved || fell`).
5. **Gravity Result:** `valid/no-fall` или `fell 1 cell` и отдельное фактическое
   Gravity displacement `Δg=(0,0/1)`; не смешивать с Move.
6. **Фактическое изменение координат:** `Actual delta: (dx,dy)` из разности
   фактических before/after `Body` координат; показывать `Position` отдельно.
   Текущий `Position changed = execution.moved || (gravity.valid &&
   gravity.fell)` (`desktop_main.cpp:464-466`) не использовать как
   доказательство net progress/cancellation; он может ложно показывать yes при
   Move+Gravity cancellation. Замена/дополнение UI — отдельное решение (OD-7).
7. Для unavailable/invalid diagnostics показывать `N/A`, не подставлять
   производные значения; никакой fallback/поведенческой логики Viewer.

---

## 11. Минимальный implementation plan (не выполнен)

1. **`core/include/neuralworld/organism.h`:** добавить
   `PreviousMoveResult` enum и поле `Organism::previous_move_result` со
   значением по умолчанию `NoMoveIntent`; добавить helper валидации значения;
   `initialize_organism`/`Organism{}` обеспечивают сброс.
2. **`core/include/neuralworld/sensors.h`, `core/src/sensors.cpp`:**
   добавить `move_clearance[8]`, `previous_move_result`; в `gather_sensors`
   вычислить clearance через `world.can_place_body` с ignore own body по
   восьми direction vectors, заполнить previous result из `self`.
3. **`core/include/neuralworld/neural_network.h`, `core/src/neural_network.cpp`:**
   ввести `kSchema4InputChannels=91`, `kSchema4OutputChannels=14`; расширить
   capacity `NeuralInputs` до max 91; добавить schema4 в
   `input_channel_count`, `validate`, `Network::evaluate` validation; schema2/3
   семантика/размеры сохраняются.
4. **`core/src/neural_io.cpp`:** encoder заполняет 80..87 clearance и 88..90
   one-hot PreviousMoveResult; decoder не менять; старые schema2/3 сети
   игнорируют новые каналы.
5. **`core/src/simulation.cpp` + `simulation.h`:** расширить `move_phase`
   локальным массивом `PreviousMoveResult` (NoMoveIntent/MoveBlocked/
   MoveSucceeded), commit только в успешном тике после Removal для Active
   living; failed tick не коммитит; death/removal/reuse canonical; добавить
   read-only getter previous result/clearance diagnostics для host; порядок
   фаз, Move/Gravity/Physiology/Interaction не менять.
6. **`core/include/neuralworld/neural_factory.h`, `core/src/neural_factory.cpp`:**
   добавить Factory ID2 builder `build_default_network_schema4` с 91 Input +
   14 Output =105 neurons; reference topology/weights (89 synapses) и
   factory identity kind2; Factory ID0/ID1 не трогать.
7. **`core/src/neural_controller.cpp`, `core/src/simulation_session.cpp`:**
   расширить `supported_runtime_network` и factory identity на schema4/ID2
   (v4 context), разрешить ID2 в `SimulationSession::create` согласно OD-1;
   сохранить mixed schema2/3/4 slots в одном контроллере; никакой автоматической
   перепривязки старых Bound controllers.
8. **Snapshot v4:** добавить NWS4/v4 header/magic/version, v4 функции
   write/measure/validate/restore; simulation section organism slot92 /
   section3136; feedback byte/validation; factory kind2 и schema4 acceptance;
   v4 hashes (`state_hash_v4`/controller/session v4); сохранить v3 reader/writer
   и старые schema2/3 restore; atomic staging swap; не реализовывать v4 без
   отдельного approval.
9. **Viewer (после решения OD-7):** read-only getters для clearance, previous
   result, текущего Move Result, Gravity displacement и actual delta; убрать
   зависимость от `moved || fell` в attribution; без вычисления clearance в
   Desktop.
10. **Tests/evidence:** добавить 14 acceptance scenarios, v3 legacy restore,
    v4 roundtrip/mixed slot, slot reuse, determinism, embedded performance
    measurement; сохранить все существующие schema2/3/Factory ID0/ID1/v3
    golden tests. Документация и реализация — следующие отдельные этапы,
    сейчас не изменяются.

---

## 12. Open owner decisions

1. **OD-1 — Default Factory:** оставить default новых сессий/Desktop на
   Factory ID0 (schema3) и сделать ID2 opt-in или переключить новые сессии на
   Factory ID2? Нужны решение о golden behavior/Desktop/known hashes и
   обратной совместимости.
2. **OD-2 — Policy/weights Factory ID2:** утвердить topology/weights schema4
   (reference 89 synapses + biases или иную), wiring Feedback, gating
   `supported`/clearance, Food/Plant interaction; контракт фиксирует только
   раскладку/размеры, не конкретную поведенческую политику.
3. **OD-3 — Snapshot versioning:** подтвердить NWS4/v4 как единственный формат
   для schema4/Factory ID2/feedback, сохранить v3 reader/writer для старых
   schema2/3 и правило записи v3 vs v4; подтвердить v4 hash functions/known
   vectors; понять, допускается ли v4 только для новых сессий или для всех
   будущих сохранений.
4. **OD-4 — Encoding/API:** подтвердить polarity clearance (`256=clear`,
   `0=blocked`) и one-hot 3 channels для feedback; расширение
   `kNeuralInputChannels`/`NeuralInputs` до max91; новые read-only APIs
   `Sensors`/`Simulation` для Viewer.
5. **OD-5 — Stale clearance:** принять advisory Sense-time clearance без
   reservation/перестановки фаз (MoveBlocked feedback на следующем тике) или
   требовать более сильную consistency, что потребует reservation/изменения
   Core semantics (в контракте не предложено).
6. **OD-6 — Failed tick / atomicity:** контракт фиксирует «failed tick не
   коммитит feedback, сохраняется последний успешный»; нужно подтвердить, что
   существующее отсутствие rollback поздних фаз при failed tick приемлемо, или
   инициировать отдельный этап atomic tick recovery.
7. **OD-7 — Viewer cutover:** утвердить отображение и замену/дополнение
   `Position changed = moved || fell`; без отдельного решения Viewer не
   меняется.
8. **OD-8 — Embedded budget:** выделить измерение/бюджет 8×`can_place_body` на
   ESP32-C6 и подтвердить 105 neurons/89 reference synapses; при иной
   Factory ID2 topology проверить ≤192 synapses.

---

## Итоговый однозначный вывод

- **Можно ли реализовать оба контракта без изменения Snapshot?** **Нет.**
  Directional Clearance транзиентен, но Previous Move Result — persistent
  per-organism feedback, необходимый следующему Neural Decision, и не может
  быть восстановлен из полей Snapshot v3; кроме того, NWS3 v3 отвергает
  schema4 и factory kind2. Требуется **NWS4 / Snapshot v4**.
- **Какая новая schema необходима?** **schema4:** 91 Input channel (80
  существующих schema3 + 8 Directional Clearance + 3 one-hot Previous Move
  Result), 14 Output channels без изменений. schema2 и schema3 сохраняются
  без изменения семантики.
- **Какое минимальное число дополнительных нейронов потребуется?** **11
  Input neurons** (8 clearance + 3 feedback); новая Factory ID2 — **105
  neurons** = 91 Input + 14 Output, 0 Hidden (+11 к 94). Output neurons не
  добавляются.
- **Укладывается ли предложение в текущие лимиты?** **Да:** 105 ≤ 128
  neurons (23 свободных), reference 89 ≤ 192 synapses (при иной политике
  Factory ID2 лимит 192 сохраняется), controller section Snapshot остаётся
  148384 B, v4 fixed size растёт лишь на 32 B (165552→165584 без Fungi;
  170192→170224 с Fungi); новых heap allocation/FP/RNG нет.
- **Какие решения требуют утверждения владельца?** OD-1 (default Factory
  ID0 vs ID2), OD-2 (weights/topology/reference wiring ID2), OD-3 (NWS4/v4
  переход и legacy v3), OD-4 (encoding/API, polarity clearance), OD-5
  (advisory stale clearance), OD-6 (failed-tick feedback/rollback), OD-7
  (Viewer cutover), OD-8 (ESP32-C6 performance/capacity budget).

**Реализация не начиналась. Остановиться и ждать решения владельца.**
