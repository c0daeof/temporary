# NeuralWorld — Stage 04: Питание и физиология

Версия: 1.0 (architecture audit and design; implementation not started).

Базовая контрольная точка: `6d623d8dd46d5986619fb943c6f131eb68a42949`.

Ветка: `main`.

Статус: **design proposal**. Исходный код, тесты, CMake и Desktop в рамках
этого этапа не изменяются. Stage 04 не реализован.

## 1. Исходное состояние и аудит

### 1.1 Репозиторий и проверки

На момент аудита:

- ветка `main`;
- HEAD `6d623d8dd46d5986619fb943c6f131eb68a42949`;
- рабочее дерево чистое;
- Native Core tests: **415 passed**;
- Native CTest: **2/2**;
- доступны существующие build-каталоги Native, Clang, Sanitizer, Desktop и
  MinGW Core/Desktop.

Ниже описано фактическое состояние кода, а не только намерения документации.

### 1.2 Слои и владение

Сейчас Core устроен так:

```text
Simulation
 ├── World                    — клетки Empty/Soil, тела Body, BodyId, физика
 ├── OrganismSlot[32]         — организмы, Physiology, intent
 ├── PhysiologyTuning
 ├── tick_count
 └── state_hash

SimulationSession
 ├── Config
 ├── PhysiologyTuning
 ├── Simulation
 ├── NeuralController
 └── initialized

NeuralController
 ├── NetworkSlot[32]          — Network + OrganismId + Empty/Bound/Failed
 └── NetworkFactory

Controller (инъектируется в tick, не хранится)
 └── ActionCommand
```

Ключевые ограничения уже реализованы:

- `World` владеет клетками и реестром тел `BodyId` (64 слота);
- `Simulation` владеет реестром организмов (32 слота), `tick(Controller&)`,
  sensors staging, movement, physiology, death/removal;
- `Organism` не разыменовывает World и хранит только `BodyId`;
- `Controller` не хранится в Simulation и не имеет mutable-доступа к миру;
- `NeuralController` использует fixed `Network` и generation history;
- snapshot/restore работает только с Core-состоянием через внутренний
  `SnapshotAccess`, без OS/filesystem-зависимости.

### 1.3 Текущая физиология

`Physiology`:

```cpp
struct Physiology {
    Milli energy;
    Milli max_energy;
    Milli health;
    Milli max_health;
    std::uint64_t age_ticks;
    bool alive;
};
```

Фактическое поведение `advance_physiology`:

1. basal cost списывается каждый living tick;
2. movement cost добавляется только при фактическом успешном move;
3. при `energy == 0` применяется starvation damage;
4. при `energy > 0` восстанавливается health;
5. возраст увеличивается с насыщением;
6. при `health == 0` организм становится dead.

Голод не хранится отдельно: `hunger_milli(phys) = max_energy - energy`.

Нет:

- пищи и питательных ресурсов;
- отдельного hunger/satiety state;
- усталости;
- грузоподъёмности и переноски;
- действий, кроме движения;
- расхода энергии на действия, кроме успешного шага.

`PhysiologyTuning` содержит 8 provisional-полей; все значения являются
гипотезами, а не окончательными биологическими константами.

### 1.4 Текущий полный tick

`Simulation::tick(Controller&)` сейчас выполняет:

1. preflight validation всех Active slots, включая dead;
2. Sense всех Active living;
3. Decide всех Active living;
4. Move phase: все команды, ascending organism slot;
5. Physiology: basal + movement cost для moved;
6. Death marking;
7. Removal;
8. tick counter.

Существенное свойство: **все Sensors и все решения собираются до первой
мутации**. Любая новая механика Stage 04 должна сохранить это свойство:
Controller не должен видеть частично изменённый мир текущего tick.

### 1.5 Sensors, ActionCommand и нейросхема

Сейчас:

- `Sensors` содержит 8 terrain, 8 neighbour_body, body position, supported,
  last_intent, energy/max, health/max, age, alive;
- `NeuralInputs` имеет 40 каналов;
- `NeuralOutputs` имеет 9 каналов: 8 направлений + None;
- `ActionCommand` содержит только `MoveDir move`;
- default network создаёт 40 input + 9 output = 49 neurons;
- `kMaxNeuronsPerNetwork = 64`, `kMaxSynapsesPerNetwork = 192`;
- `Network` input/output schema versions = 1.

Проблема для Stage 04: food/item sensors и новые действия не помещаются в
текущую схему без явного расширения. Простое добавление 8 item-каналов и 5
action-каналов даёт default network 78 neurons, что превышает текущий лимит 64.
Это требует отдельного решения о capacity и schema version.

### 1.6 World и физические тела

`World`:

- клетки `Empty`/`Soil`, `std::vector<CellType>` фиксированного размера;
- реестр тел `kMaxBodies = 64`, `BodyId` stable slot+generation;
- `add_body`/`move_body`/`remove_body`, `can_place_body`, `body_at`;
- тела блокируют грунт и другие тела; stabilise пересчитывает всю карту;
- `World::state_hash` включает cave, cells, body slots;
- нет предметов, еды, инвентаря или item occupancy.

Если предметы просто добавить в отдельный registry вне World, грунт при
stabilise может занять клетку предмета. Поэтому физическое размещение
предметов должно быть согласовано с World.

### 1.7 Hash, snapshot и replay

`World::state_hash` и `Simulation::state_hash` являются диагностическими
FNV-1a 64 hash, не форматом сохранения.

`SimulationSession::state_hash` объединяет:

- schema version session hash;
- initialized byte;
- config seed;
- simulation hash;
- controller hash.

Snapshot v1:

- header 108 B;
- World `1364 + cell_count`;
- Simulation 1548 B;
- Controller 123808 B;
- footer 4 B;
- total `126832 + cell_count`;
- explicit LE, CRC-32/ISO-HDLC, fixed arrays, no heap;
- v1 не содержит items, fatigue, inventory и не знает schema 2.

Stage 04 не может молча расширить v1: новые состояния обязаны попасть в
snapshot и hash. Нужен явный v2.

### 1.8 Тесты и инфраструктура

- 415 Core tests на момент аудита;
- fixed test framework без динамического registry;
- snapshot tests используют test-only `CaptureSink`/`VectorSource`;
- snapshot replay tests уже покрывают per-tick hash, restore, event order и
  event boundaries;
- physiology tests проверяют текущие provisional-формулы;
- World tests проверяют BodyId/generation/capacity/stabilise;
- Neural tests проверяют schema 1, 40 inputs/9 outputs и capacity 64/192.

### 1.9 Пробелы Stage 04

Для Stage 04 отсутствуют:

1. Item registry и stable `ItemId`.
2. Пищевые объекты и их питательная ценность.
3. Порча пищи.
4. Inventory, load, carry capacity.
5. Подбор/оставление/употребление как действия.
6. Item-сенсоры и новые neural input channels.
7. ActionKind и новые neural output channels.
8. Fatigue/recovery и action costs.
9. Item-aware tick phases и conflict rules.
10. Hash/snapshot v2 для новых состояний.
11. Public read-only item API для Desktop.
12. Тестовая вертикаль «обнаружил → решил → дошёл → съел → энергия
    изменилась» без растений Stage 05.

## 2. Архитектурные решения

### 2.1 Хранение предметов

Рассмотрены варианты:

**A. Всё в World.**

Плюсы: физическая коллизия, грунт, state hash и snapshot в одном месте.
Минусы: World получает биологические поля питания/порчи; carried items всё
равно должны быть в организме; World начинает знать слишком много о биологии.

**B. Всё в Simulation, World не знает о предметах.**

Плюсы: чистое разделение биологии и мира.
Минусы: stabilise/soil/body collision не знают предметов; падающий грунт может
занять клетку предмета; movement collision нужно дублировать вне World.

**C. Ground items в World, carried items в Organism; Simulation
оркестрирует.**

Плюсы:

- World остаётся владельцем физического размещения и коллизий;
- грунт, тела и ground items не пересекаются;
- Sensors могут читать предметы через `World`;
- carried items не занимают клетки и не участвуют в World collision;
- Simulation владеет биологическими действиями, питанием и порчей.

Минусы:

- предмет, поднятый в inventory, теряет стабильный ground `ItemId`;
- World item fields включают generic item metadata;
- state hash/snapshot World расширяются.

**Рекомендация: вариант C.**

Конкретно:

- `World` владеет registry **ground items** (один предмет на клетку);
- `Organism` владеет fixed inventory значений `PortableItem`;
- `Simulation` выполняет pickup/drop/eat/decay и проверяет инварианты;
- предметы на земле физически блокируют тела и грунт;
- carried items не находятся в World и не блокируют движение;
- при pickup ground item удаляется из World и копируется в inventory;
- при drop создаётся новый ground item с новым `ItemId` (идентичность
  ground-предмета не обязана сохраняться при переносе).

Это даёт корректную физику без передачи биологической семантики в World и без
двойного item registry.

### 2.2 Единый тип предмета

Рекомендуется один `PortableItem` с категорией и kind, а не отдельные
несвязанные типы Food/Material:

```cpp
enum class ItemCategory : std::uint8_t {
    Food = 0,
    Material = 1,
};

enum class ItemKind : std::uint8_t {
    TestFood = 0,     // Stage 04 test fixture
    TestMaterial = 1, // Stage 04 test fixture
    // Plant/Fruit/Seed/Fungus/Carrion kinds добавляются в Stage 05+
};

struct ItemValue {
    ItemCategory category;
    ItemKind kind;
    std::uint16_t quantity;       // число одинаковых units
    Milli unit_mass;              // масса одного unit
    Milli unit_nutrition;         // энергия одного unit при freshness=1000
    std::uint16_t freshness;      // 0..1000
    std::uint16_t decay_per_tick; // 0..1000; 0 для material
};
```

- `quantity` — число условных единиц/порций; одна единица — один bite.
- `mass = quantity * unit_mass`; масса вычисляется, а не хранится отдельно.
- `nutrition = quantity * unit_nutrition * freshness / 1000`.
- `freshness` — целочисленная доля от исходной питательности.
- `decay_per_tick` — сколько freshness теряется за biological tick.
- `category` разделяет food/material; `kind` оставляет место для Stage 05 без
  появления отдельных классов сущностей.
- Stage 04 не реализует растения, плоды, семена, грибы и останки. TestFood —
  минимальный fixture для вертикали питания.

`ItemId`:

```cpp
struct ItemId {
    std::uint32_t slot;
    std::uint32_t generation;
};
```

Ground registry использует stable slot+generation, first-fit, generation
increment, retired slots на `UINT32_MAX`, как BodyId/OrganismId. Carried
items — значения `ItemValue`, не ground `ItemId`.

### 2.3 Ground items и World

`World` получает отдельный fixed registry `kMaxItems` ground items:

- один ground item на клетку;
- item cell обязан быть `Empty`, без тела и другого item;
- ground item блокирует размещение/движение тела;
- ground item блокирует падение грунта (`blocks_soil` учитывает item);
- `remove_item` освобождает клетку и запускает `stabilize()`;
- `World::state_hash` включает item slots в возрастающем порядке;
- `World` хранит только generic item value, position, state/generation;
- `World` не выполняет питание, decay или inventory-логику.

Рекомендуемые World-API (design, не реализовано):

```cpp
Status add_item(const ItemValue& value, int x, int y, ItemId& out);
Status remove_item(ItemId id);
Status update_item(ItemId id, const ItemValue& value);
const Item* item(ItemId id) const;
bool item_at(int x, int y, ItemId* out = nullptr) const;
std::size_t item_count() const;
std::uint32_t item_capacity() const;
```

`update_item` нужен Simulation для изменения freshness/quantity при decay и
eat. Он не даёт mutable-доступ наружу.

Тела и предметы не пересекаются. `can_place_body`/`add_body`/`move_body`
учитывают ground items. `Sensors::supported` по-прежнему опирается на грунт/
OOB; item не считается опорой, даже если блокирует тело.

### 2.4 Inventory и грузоподъёмность

`Organism` получает fixed inventory:

```cpp
inline constexpr std::uint8_t kMaxCarriedItems = 4; // provisional

struct Organism {
    OrganismId id;
    BodyId body;
    Physiology phys;
    MoveDir intent;
    std::array<ItemValue, kMaxCarriedItems> inventory;
    std::uint8_t inventory_count;
};
```

- inventory order фиксирован; первый свободный slot используется для pickup;
- load = сумма `quantity * unit_mass` по inventory;
- `max_carry_mass` — tuning/biological limit (пока общий, без генетики);
- pickup отклоняется, если нет места или `load + item.mass > max_carry_mass`;
- drop выбирает первый занятый inventory slot (детерминированно); это
  минимальный Stage 04 интерфейс без item-selection каналов;
- drop помещает item в выбранную соседнюю клетку; при невозможности остаётся
  carried;
- eat из inventory выбирает первый food item в inventory order, если нет
  ground food в target cell;
- inventory items портятся так же, как ground items;
- при смерти inventory обрабатывается отдельно (см. §4.6).

Ограничение «первый inventory slot» — осознанный минимализм Stage 04. Если
понадобится выбор предмета, это потребует нового action target, а не скрытого
UI-доступа.

### 2.5 Food, частичное употребление и порча

Питание требует явного действия `Eat`:

- `Eat` нацелен на клетку-пробу в направлении `move`;
- если там ground food — есть его;
- иначе используется первый carried food;
- нет автоматического получения энергии от нахождения рядом.

Одна единица еды:

- `nutrition = unit_nutrition * freshness / 1000`;
- `energy = min(max_energy, energy + nutrition)`;
- `quantity -= 1`;
- если `quantity == 0`, item удаляется из World/inventory;
- excess energy сверх `max_energy` не сохраняется и не превращается в бонус.

Порча:

```text
freshness = max(0, freshness - decay_per_tick)
```

- выполняется каждый biological tick;
- для ground и carried food;
- без environment, температуры, влажности, wall-clock и Desktop speed;
- material имеет `decay_per_tick = 0`;
- freshness=0 означает нулевую питательность; предмет может остаться
  непитательным, пока не будет удалён/оставлен.

### 2.6 Тестовая пища до Stage 05

Stage 04 не создаёт растения. Для тестов и начальных экспериментов
предлагается public deterministic API:

```cpp
Status Simulation::spawn_item(const ItemValue& value, int x, int y,
                              ItemId& out);
Status Simulation::remove_item(ItemId id);
const Item* item(ItemId id) const;
bool item_at(int x, int y, ItemId* out = nullptr) const;
```

Тестовый food создаётся с `ItemCategory::Food`, `ItemKind::TestFood` и
явными unit/freshness/decay параметрами. Это не растение, не рост и не
Stage 05. Автоматическая генерация пищи в World в Stage 04 не обязательна;
тесты создают её через API.

### 2.7 Атомарность и конфликты

- Все команды всех living organisms валидируются до мутаций.
- Move: существующая ascending-slot семантика; item collision — часть
  `can_place_body`.
- Pickup/Eat: ascending organism slot; первый успешный забирает/съедает
  ground item; последующие видят изменённый registry и получают no-op.
- Drop: ascending slot; первый занимает клетку; последующие no-op.
- Inventory операции атомарны: capacity/placement проверяются до изменения.
- Неудачное действие (нет item, нет места, перегруз) — нормальный no-op, не
  Status-ошибка и не частичная мутация.
- Invalid enum/direction/ID — `InvalidArgument` до первой мутации.
- Один организм выполняет не более одного действия за tick.
- Ошибки после начала мутаций не откатываются; caller останавливает run, как
  и в текущей Simulation.

## 3. Физиологическая модель

### 3.1 Энергия, голод, насыщение

- `energy` — текущий доступный запас энергии.
- `hunger_milli = max_energy - energy` остаётся производной величиной.
- Отдельного `satiety` поля в Stage 04 не вводится: насыщение выражается
  запасом энергии и headroom `max_energy - energy`.
- Еда добавляет энергию напрямую с cap; excess отбрасывается.
- Basal cost, movement cost и action costs списываются в physiology phase.
- Starvation damage применяется при `energy == 0`; текущая формула сохраняется.
- Никаких reward/fitness-бонусов за еду нет.

Если позже понадобится digestion delay, это будет отдельное поле/этап с
отдельным обоснованием; Stage 04 его не добавляет.

### 3.2 Усталость и восстановление

`Physiology` получает:

```cpp
Milli fatigue;
Milli max_fatigue;
```

- `fatigue` — накопленная усталость, не energy и не health.
- Successful move увеличивает fatigue.
- Carrying увеличивает fatigue contribution при движении.
- `Rest` action не двигает организм, снижает fatigue и имеет energy cost.
- Fatigue не даёт health/energy bonus; он только увеличивает стоимость
  движения (и, при необходимости, действий).
- Health regeneration остаётся отдельной текущей механикой.
- Fatigue не влияет на deterministic timestep и не использует FP.

Рекомендуемая целочисленная схема:

```text
load_mass = Σ inventory.quantity * inventory.unit_mass

move_cost =
    tuning.move_cost_per_tick
  + milli_mul_div(load_mass, tuning.carry_cost_per_mass,
                  kMilliPerUnit)
  + milli_mul_div(fatigue, tuning.fatigue_cost_at_max,
                  tuning.max_fatigue)

fatigue_after_move =
    clamp(fatigue + tuning.fatigue_per_move
                 + milli_mul_div(load_mass,
                                 tuning.fatigue_per_carried_mass,
                                 kMilliPerUnit),
          0, max_fatigue)

rest:
    energy_cost = tuning.rest_energy_cost_per_tick
    fatigue = clamp(fatigue - tuning.rest_recovery_per_tick,
                    0, max_fatigue)
```

Все формулы — design-level; конкретные значения provisional и требуют
эксперимента. `milli_mul_div` уже реализует integer-only fixed-point.

### 3.3 Новые параметры (provisional, не окончательные)

Все новые значения должны жить в tuning, а не в магических числах по коду.
Рекомендуемое разделение:

- `PhysiologyTuning` — energy/health/fatigue/action/carry.
- `ItemTuning` — defaults для item kinds, decay и capacity-политики.
- `kMaxItems`/`kMaxCarriedItems` — compile-time capacities в `limits.h`.

| Параметр | Смысл | Единица | Диапазон | Где хранится | Влияние | Проверка |
|---|---|---|---|---|---|---|
| `max_fatigue` | предел усталости | milli | 1..kMaxPhysiologyMilli | PhysiologyTuning/Physiology | масштаб усталости | unit + long run |
| `initial_fatigue` | стартовая усталость | milli | 0..max_fatigue | PhysiologyTuning | старт | spawn tests |
| `fatigue_per_move` | прирост за успешный move | milli/move | 0..max_fatigue | PhysiologyTuning | время до отдыха | move/rest tests |
| `fatigue_per_carried_mass` | доп. усталость от груза | milli per mass unit | 0..max_fatigue | PhysiologyTuning | цена переноски | load tests |
| `fatigue_cost_at_max` | доп. energy cost при max fatigue | milli/move | 0..max_energy | PhysiologyTuning | стоимость усталости | energy tests |
| `rest_energy_cost_per_tick` | energy cost отдыха | milli/tick | 0..kMaxPhysiologyMilli | PhysiologyTuning | цена восстановления | rest tests |
| `rest_recovery_per_tick` | восстановление fatigue | milli/tick | 0..max_fatigue | PhysiologyTuning | скорость отдыха | rest tests |
| `eat_action_cost` | energy cost eat | milli/action | 0..kMaxPhysiologyMilli | PhysiologyTuning | цена питания | eat tests |
| `pickup_action_cost` | energy cost pickup | milli/action | 0..kMaxPhysiologyMilli | PhysiologyTuning | цена подбора | carry tests |
| `drop_action_cost` | energy cost drop | milli/action | 0..kMaxPhysiologyMilli | PhysiologyTuning | цена оставления | carry tests |
| `base_carry_mass` | базовая грузоподъёмность | milli | >0 | PhysiologyTuning | load limit | capacity tests |
| `carry_cost_per_mass` | доп. move cost от массы | milli per mass | 0..kMaxPhysiologyMilli | PhysiologyTuning | цена переноски | load tests |
| `food_decay_per_tick` | скорость порчи food kind | freshness/tick | 0..1000 | ItemTuning/ItemValue | питательность | decay tests |
| `unit_mass` | масса одной единицы | milli | >0 | ItemValue/ItemTuning | load | item tests |
| `unit_nutrition` | энергия единицы при freshness=1000 | milli | >=0 | ItemValue/ItemTuning | питание | eat tests |
| `eat_bite_units` | units за одно Eat | units | 1..quantity | ItemTuning | частичное eating | partial tests |

`kMaxItems` и `kMaxCarriedItems` — не биологические константы, а технические
лимиты. Их значения в design помечены provisional и требуют измерения/ревью.

### 3.4 Что не вводится

- нет отдельного satiety/digestion state в Stage 04;
- нет глобального fitness/reward;
- нет бонусов за еду сверх nutrition;
- нет скрытой регенерации энергии;
- нет температуры/влажности/среды;
- нет растений, плодов, семян, грибов, трупов и разложения (Stage 05);
- нет охоты и атак на живых.

## 4. Sensors, actions и neural schema

### 4.1 Sensors extension

`Sensors` расширяется фиксированными полями:

```cpp
std::array<std::uint8_t, 8> item_present;   // 0/1 ground item at probe
std::array<std::uint8_t, 8> item_is_food;   // 0/1 if food
std::array<std::uint8_t, 8> item_freshness; // 0..255 normalized freshness
Milli fatigue;
Milli max_fatigue;
Milli carried_mass;
Milli max_carry_mass;
std::uint8_t carried_items;
```

- Item arrays используют ту же геометрию 8 проб, что terrain/body.
- Item under body невозможен: ground items solid и не пересекаются с телами.
- Carried items не видны в probe arrays; организм получает только load/count.
- `gather_sensors` остаётся read-only и получает item info из World.

### 4.2 Neural inputs v2

Рекомендуемая схема — **64 input channels**:

| Индексы | Смысл |
|---|---|
| 0..7 | out-of-bounds по направлениям |
| 8..15 | Soil |
| 16..23 | neighbour body |
| 24 | supported |
| 25..33 | last_intent one-hot |
| 34 | energy ratio |
| 35 | health ratio |
| 36 | fatigue ratio |
| 37 | carried load ratio |
| 38 | carried item count ratio |
| 39 | reserved (0) |
| 40..47 | ground item present |
| 48..55 | ground item is food |
| 56..63 | ground item freshness |

`kNeuralInputChannels = 64`, input schema version = 2.

### 4.3 Neural outputs v2 и ActionCommand

```cpp
enum class ActionKind : std::uint8_t {
    Move = 0,
    Eat = 1,
    Pickup = 2,
    Drop = 3,
    Rest = 4,
};

struct ActionCommand {
    MoveDir move = MoveDir::None;
    ActionKind action = ActionKind::Move;
};
```

Output channels:

| Индексы | Смысл |
|---|---|
| 0..7 | move N..NW |
| 8 | move None |
| 9 | action Move |
| 10 | action Eat |
| 11 | action Pickup |
| 12 | action Drop |
| 13 | action Rest |

`kNeuralOutputChannels = 14`, output schema version = 2.

Decode rules:

- move channel выбирается как сейчас: unique positive best; иначе None;
- action channel: unique positive best среди 9..13; иначе Move;
- `ActionKind::Move` использует move;
- `Eat`/`Pickup`/`Drop` используют move как направление target-клетки;
- `Rest` игнорирует move;
- tie/invalid action output → Move; invalid enum в `ActionCommand` → tick
  validation error до мутаций.

### 4.4 Network capacity

Для default network потребуется:

```text
64 input + 14 output = 78 neurons
```

Текущий `kMaxNeuronsPerNetwork = 64` недостаточен. Design предлагает:

- `kMaxNeuronsPerNetwork = 96` (provisional);
- `kMaxSynapsesPerNetwork` оставить 192, пока Stage 04 не требует больше
  скрытых связей; вопрос пересмотреть при появлении hidden topology;
- default network строит 64 input + 14 output neurons;
- schema versions input/output = 2;
- controller hash schema = 2.

Это осознанное изменение snapshot v2, а не скрытое расширение v1.

### 4.5 Target semantics без entity ID

В neural output нет ItemId/OrganismId. Target определяется:

- direction (`MoveDir`) → клетка-проба;
- для Drop — соседняя клетка;
- для Eat/Pickup — ground item в этой клетке;
- для carried food — первый food в inventory order;
- для Drop — первый занятый inventory slot.

Это сохраняет компактную схему. Если понадобится выбор конкретного item,
потребуется отдельный action target/extension; в Stage 04 не вводится.

## 5. Полный tick Stage 04

Рекомендуемый порядок:

1. **Preflight validation** всех Active organisms (включая dead):
   - id/slot/generation;
   - physiology (включая fatigue/inventory);
   - body существует и 3×3;
   - item registry invariants;
   - ActionKind/MoveDir validity (до мутаций).
2. **Sense** всех Active living:
   - terrain/body/items;
   - energy/health/fatigue/load/inventory count.
   Все Sensors собираются до первого Decide.
3. **Decide** всех Active living ascending slot:
   - Controller получает read-only Sensors/Organism;
   - возвращает ActionCommand (move + action).
4. **Move apply** для `ActionKind::Move` ascending slot:
   - существующая move semantics;
   - item collision учитывается через World;
   - blocked/None — штатный no-op;
   - movement cost будет начислен в physiology.
5. **Interaction apply** для `Eat`/`Pickup`/`Drop`/`Rest` ascending slot:
   - ground target по move direction;
   - pickup/drop/eat atomic;
   - conflicts first ascending slot;
   - Rest не меняет items; recovery выполняется в physiology.
6. **Item decay**:
   - ground items ascending World item slot;
   - carried items ascending organism slot, затем inventory order;
   - freshness decreases по `decay_per_tick`; no environment.
7. **Physiology** ascending slot:
   - basal cost;
   - movement cost для moved;
   - load/fatigue cost;
   - action cost для успешного Eat/Pickup/Drop;
   - rest energy cost и fatigue recovery;
   - текущая starvation/health regeneration/age логика.
   Eating energy уже добавлена в interaction phase; затем списываются costs
   этого tick.
8. **Death marking**: `intent = None`.
9. **Removal** ascending slot:
   - удалить body;
   - обработать inventory (см. ниже);
   - освободить organism slot.
10. **Tick counter** с насыщением.

Свойства:

- все Sensors/Decisions до мутаций;
- один action на организм за tick;
- Move и interaction взаимоисключающи;
- interactions видят World после Move-фазы;
- item decay не зависит от Desktop speed;
- все живые организмы обновляются каждый tick.

### 5.1 Death и carried items

Текущая Removal удаляет тело. Для Stage 04 предлагается:

- перед/после удаления тела освободить inventory;
- для каждого carried item в inventory order попытаться разместить ground
  item в детерминированной соседней клетке (8 направлений, фиксированный
  порядок), затем в старом footprint;
- если места нет, item теряется с явным документированным правилом;
- corpse/remains и разложение — Stage 05, не Stage 04;
- item decay на потерянные/удалённые предметы не применяется.

Это открытый вопрос для владельца проекта: допустима ли потеря предмета при
полном отсутствии места.

### 5.2 Failed actions

- Нет ground item, нет места, перегруз, нет food в inventory — no-op.
- No-op не меняет item/energy/fatigue и не начисляет action cost.
- Basal cost всё равно списывается.
- Invalid enum/direction/ID — preflight `InvalidArgument` до мутаций.
- После начала мутаций ошибки не откатываются; caller останавливает run.

## 6. State hash и snapshot implications

### 6.1 Hash changes

`World::state_hash`:

- сохраняет width, height, cave, cells, body slots;
- добавляет item slots в возрастающем порядке:
  state, generation, x, y, category, kind, quantity, unit_mass,
  unit_nutrition, freshness, decay_per_tick;
- free/retired item payload canonical и в hash не входит.

`Simulation::state_hash`:

- World hash;
- tick_count;
- все старые tuning fields + новые physiology/action/carry fields;
- organism slots state/generation;
- Active organism: старые поля + fatigue/max_fatigue + inventory_count +
  inventory values (ItemValue) в фиксированном порядке;
- item decay/freshness входит через World/inventory.

`SimulationSession::state_hash`:

- session hash schema version повышается до 2;
- включает simulation/controller hashes;
- config seed и initialized byte сохраняются.

`NeuralController::state_hash`:

- schema version 2;
- input/output schema versions 2;
- все 32 slots, 96 neurons, 192 synapses (или новый capacity после review).

### 6.2 Snapshot v1 недостаточен

v1 не содержит:

- ground item registry;
- inventory;
- fatigue;
- новых tuning fields;
- schema 2;
- расширенного Network capacity.

Поэтому v1 нельзя молча расширять. Формат v1 остаётся историческим.

### 6.3 Snapshot v2

Предлагаемая стратегия:

- новый `format_version = 2`;
- новый header (например, 128 B) с `item_section_size` и явными размерами
  секций;
- порядок секций:
  1. World cells/body slots;
  2. Item section (ground items);
  3. Simulation section (tuning, organism slots, inventory/fatigue);
  4. Controller section (schema 2, capacity 96/192);
  5. Footer CRC;
- header schema versions = 2;
- total/section sizes проверяются в u64;
- item section: active_items + `kMaxItems` item slots;
- simulation section: расширенный organism payload и tuning;
- controller section: новые размеры network arrays;
- footer CRC покрывает все байты до footer.

Совместимость:

- writer Stage 04 emits v2 only;
- v1 reader можно оставить только для диагностического чтения старых
  snapshots; restore v1 в v2 session отклоняется (`UnsupportedVersion`/
  `SchemaMismatch`), потому что отсутствуют items/fatigue/schema2;
- автоматическая миграция v1→v2 не выполняется;
- v1 тесты обновляются на v2 там, где проверяется текущий writer;
- старые v1 snapshots не считаются валидными для Stage 04 restore.

Точные offsets/размеры v2 будут зафиксированы в implementation design перед
кодом; формат v1 не меняется.

### 6.4 Snapshot/restore tests

Нужны:

- v2 roundtrip empty world с items;
- v2 roundtrip с inventory/fatigue/decay;
- v2 header/CRC/section validation;
- v1 rejection/legacy behavior;
- restore на tick N и продолжение;
- hash after restore;
- corrupted item/inventory/freshness;
- source mutation и atomicity;
- snapshot replay tests обновляются для v2.

### 6.5 Desktop read-only access

Desktop не должен получать mutable-доступ к World/Simulation. Минимальные
read-only данные для визуализации и инспектора:

- `World::item(ItemId)`, `World::item_at(x,y)`, `World::item_count()`;
- `Simulation::item(ItemId)`, `Simulation::item_at(x,y)`;
- `const Organism* Simulation::organism(OrganismId)` — уже существует, после
  Stage 04 возвращает inventory/fatigue как часть `Organism`;
- `Simulation::world()` — уже существует; item getters добавляются в World;
- `Sensors` для выбранного организма доступны через диагностический слой, но
  не через mutable World.

Никаких `item_mut`, `inventory_mut`, `set_freshness` в публичном API для
Desktop. Изменения items выполняет только `Simulation::tick`/item operations
Core.

## 7. Лимиты и оценка памяти

Предлагаемые технические лимиты (provisional, требуют review/измерений):

- `kMaxItems = 128` (ground item registry);
- `kMaxCarriedItems = 4`;
- `kMaxNeuronsPerNetwork = 96`;
- `kMaxSynapsesPerNetwork = 192` (пересмотреть при hidden topology).

Оценки:

- `ItemValue`: category/kind + quantity + unit mass/nutrition + freshness +
  decay ≈ 16–24 B;
- ground `ItemSlot`: id/state/generation/x/y + value ≈ 32–40 B;
- 128 ground slots ≈ 4–5 KiB;
- inventory на organism ≈ 4 × 16–24 B ≈ 64–96 B;
- 32 organisms inventory ≈ 2–3 KiB;
- Sensors/tick staging: 32 × (8 item arrays + fatigue/load) ≈ несколько KiB;
- default network 78 neurons; controller arrays per slot:
  state/org/counters/revision/schema + 96×12 + 192×16 ≈ 4.2 KiB;
  32 slots ≈ 135 KiB (PC only; snapshot v2 controller section больше v1);
- item section snapshot ≈ 4–5 KiB;
- simulation section grows due inventory/fatigue/tuning;
- MCU snapshot не поддерживается; MCU получает fixed item/inventory/sensor
  arrays, memory измеряется в Stage 11.

Горячие пути:

- никаких dynamic containers/allocations в tick;
- все item/inventory operations fixed arrays;
- no FP; no RNG; no OS/filesystem;
- item lookup by cell сканирует item slots в фиксированном порядке; при
  `kMaxItems=128` и 8 probes/32 organisms это bounded.

## 8. Детерминизм и платформа

- Все организмы обновляются каждый biological tick.
- Order: organism slot ascending; item slot ascending; inventory order fixed.
- Move interactions: first ascending slot wins.
- Item decay: ground item slot order, затем organism slot/inventory order.
- Никаких wall-clock, Desktop speed, unordered containers, pointer order.
- Controller output deterministic; Sensor values deterministic.
- Snapshot/restore PC only; MCU restart from seed/config, no full snapshot.
- Core без SDL3/ImGui/Windows/FS/MCU SDK.
- Item/World physics changes должны сохранить существующую soil/body
  determinism.

## 9. План подэтапов Stage 04

### 04.1 Item domain and ground registry

Результат:

- `ItemId`, `ItemCategory`, `ItemKind`, `ItemValue`, `ItemSpec`;
- `World` ground item registry, placement/collision/soil/hash;
- `Simulation::spawn_item/remove_item/item/item_at`;
- test food fixture.

Подсистемы: `limits.h`, new `item.h`, `world.h/cpp`, `simulation.h/cpp`,
tests.

Публичный API: item types, read-only item access, spawn/remove for tests and
future resource sources.

Тесты:

- item ID/generation/first-fit/retired/capacity;
- placement bounds/soil/body/other item;
- item blocks body/soil;
- hash sensitivity;
- snapshot v2 item section (if v2 introduced here).

Приёмка: item registry корректен, no dynamic allocation, existing World
physics tests pass with item-aware extensions.

Зависимость: none.

### 04.2 Physiology fatigue/load/tuning and inventory

Результат:

- `Physiology.fatigue/max_fatigue`;
- `Organism.inventory/inventory_count`;
- new physiology/action/carry tuning fields;
- validation/hash/snapshot v2 fields;
- Sensors load/fatigue fields.

Подсистемы: `organism.h/cpp`, `physiology_tuning.h`, `simulation.h/cpp`,
`sensors.h/cpp`, snapshot v2, tests.

Публичный API: read-only physiology/inventory; no action semantics yet.

Тесты:

- fatigue validation/clamps;
- inventory capacity/load;
- hash includes fatigue/inventory;
- snapshot roundtrip;
- no FP/overflow.

Зависимость: 04.1 (items exist).

### 04.3 Neural schema v2, action model and minimal eat vertical

Результат:

- 64 inputs/14 outputs, schema2, network capacity96;
- `ActionKind`, extended `ActionCommand`;
- item sensors encoding;
- action decode;
- `Simulation::tick` interaction phase for Eat;
- test food eat changes energy, partial/exhaustion.

Подсистемы: `neural_network.h`, `neural_factory.cpp`, `neural_io.h/cpp`,
`controller.h`, `sensors.*`, `simulation.*`, snapshot v2, tests.

Публичный API: ActionKind/ActionCommand; new sensor schema; no item ID in
neural interface.

Тесты:

- default network has 64/14 and fits 96;
- action decode ties/defaults;
- item detection → Eat → energy increases;
- no automatic energy from proximity;
- partial item and exhaustion;
- no-op when no food;
- snapshot/replay at each tick.

Приёмка: минимальная вертикаль работает через реальный tick и нейросеть/
ActionCommand; deterministic.

Зависимость: 04.1, 04.2.

### 04.4 Pickup/drop, inventory and load costs

Результат:

- pickup/drop actions;
- load capacity and movement/action costs;
- item placement conflicts;
- item-aware movement collision.

Подсистемы: `simulation.cpp`, `world.*`, `organism.*`, tests.

Публичный API: item read-only already; ActionKind extended; no new mutable
world access.

Тесты:

- pickup success/capacity/load rejection;
- drop success/blocked/remains carried;
- another organism can pick dropped item;
- multiple organisms conflict first ascending;
- body/item collision and drop placement;
- load affects move energy;
- snapshot/replay.

Зависимость: 04.1–04.3.

### 04.5 Food decay, fatigue/rest and death inventory

Результат:

- freshness decay ground/carried;
- Rest action and fatigue recovery;
- action costs and fatigue penalty;
- death inventory drop/loss policy.

Подсистемы: `simulation.cpp`, `organism.cpp`, tuning, tests.

Публичный API: Rest action; read-only fatigue/freshness; no new format.

Тесты:

- decay per tick independent of wall time/Desktop speed;
- decay carried and ground;
- food freshness/nutrition loss;
- rest energy/fatigue;
- fatigue movement cost;
- death inventory placement/loss;
- snapshot/replay after decay/rest.

Зависимость: 04.2–04.4.

### 04.6 Snapshot v2 hardening, replay and regression

Результат:

- final v2 layout and compatibility policy;
- hash/snapshot tests for all new state;
- replay regression with items/fatigue/inventory;
- docs and memory/limits update.

Подсистемы: snapshot.*, session hash, tests, docs.

Тесты:

- v2 roundtrip empty/full;
- v1 rejection/legacy policy;
- corruption/truncation/CRC/hash;
- restore target rules;
- per-tick replay after snapshot with food/carry/decay;
- determinism repeated runs;
- old tests updated for schema/hash/capacity without weakening.

Приёмка: all Core tests, Native/Clang/Sanitizer/Desktop/Windows builds;
snapshot v2 stable; no v1 silent migration.

Зависимость: 04.1–04.5.

## 10. Тестовая стратегия

### 10.1 Unit tests

- Item registry: IDs, generation, first-fit, retire, capacity, stale IDs,
  canonical Free/Retired.
- Item value validation: quantity, mass, nutrition, freshness, decay,
  categories.
- World item placement: bounds, soil, body, item, remove/stabilize, hash.
- Inventory: count/load/capacity/order/atomic pickup/drop.
- Food: nutrition calculation, partial unit, exhaustion, cap/excess.
- Decay: ground/carried, per tick, zero/edge freshness.
- Fatigue: clamp, move/load, rest recovery, energy cost.
- Sensors: item present/food/freshness, load/fatigue, no mutation.
- Action decode: movement/action ties, defaults, invalid enums.
- Hash: item/inventory/fatigue sensitivity, deterministic order.
- Limits: capacity and overflow boundaries.

### 10.2 Integration tests

- Minimal vertical: food at probe → Sensors → controller/action → approach
  (Move) → Eat → energy change.
- No food/too far/wrong action → no energy.
- Partial eating and item exhaustion.
- Pickup, carry, move with load, drop, second organism picks dropped item.
- Two organisms target same item; ascending-slot winner.
- Drop blocked by soil/body/item; item remains carried.
- Body/item collision; spawn/placement.
- Food decay while ground/carried; no wall-clock dependence.
- Rest/fatigue/recovery; starvation/health remains separate.
- Death with inventory.
- Snapshot/restore at tick N and replay per-tick hashes.
- Empty world and existing no-food behavior regression.

### 10.3 Regression tests

- All existing 415 Core tests must pass after explicit expected updates for
  schema/capacity/hash/format.
- Existing movement/physiology/tick behavior unchanged when no items/actions.
- No new heap/FP/RNG/OS/filesystem in Core hot paths.
- Snapshot v1 historical behavior documented; v2 writer/reader tests.
- Windows/Desktop builds continue.

### 10.4 Test-only fixtures

- `spawn_test_food` through public `spawn_item` or test helper;
- fixed item positions, no plants;
- deterministic controllers for eat/pick/drop/rest (existing
  `ScriptedController` can be extended only if action schema permits; otherwise
  use direct `ActionCommand`/Simulation test seam);
- no fake fitness/reward.

## 11. Risks и открытые вопросы

1. **Item storage:** recommendation World ground + Organism inventory; requires
   owner approval before implementation.
2. **Item solidity:** recommendation ground items block bodies and soil; this
   changes movement/placement semantics and must be tested.
3. **Inventory item selection:** first inventory slot/food is deterministic but
   limited; adding item index would expand action schema.
4. **Death inventory:** no corpse system until Stage 05; policy for no space
   (loss vs deferred) needs approval.
5. **Satiety/digestion:** Stage 04 uses direct energy and no separate satiety;
   if owner requires digestion delay, add a separate field later.
6. **Fatigue effect:** energy-cost penalty and rest recovery chosen; exact
   strength requires experiments.
7. **Network capacity:** 64→96 neurons and schema 2 changes default network,
   controller hash and snapshot; synapse capacity 192 may need review.
8. **Snapshot v1 compatibility:** v2 required; decide whether old v1 snapshots
   are read-only or rejected. No automatic migration.
9. **Item capacity:** `kMaxItems=128`, `kMaxCarriedItems=4` provisional; must
   be validated against memory/gameplay.
10. **Food decay zero:** whether freshness=0 items remain as waste or are
    removed; recommendation keep until explicitly removed/consumed.
11. **Drop/eat selection:** no item ID in neural output; first inventory
    semantics may limit behavior.
12. **World hash change:** item registry changes World hash and snapshot; all
    expected hashes/tests must be updated deliberately.
13. **Initial food:** Stage 04 test food via spawn API; automatic world food
    generation belongs to Stage 05.
14. **Corpse/remains:** dead bodies as food is Stage 05; Stage 04 only handles
    carried item drop/loss.

## 12. Критерии завершения Stage 04

Stage 04 считается завершённым, когда:

- organism can detect a ground food item through Sensors;
- neural/ActionCommand path can choose Eat/Pickup/Drop/Rest;
- eating requires an action and changes energy, with partial consumption and
  exhaustion;
- no energy is obtained by proximity or hidden bonuses;
- carry capacity/load and pickup/drop work with deterministic conflicts;
- ground/carried food decays by biological ticks, not wall-clock;
- fatigue and rest/recovery have measurable effects without mixing with
  health/energy;
- item/body/soil placement invariants are enforced;
- state hash includes all new state;
- snapshot v2 restores and replay continues with identical per-tick hashes;
- Core has no new OS/FP/RNG/dynamic hot-path dependencies;
- all Core tests, Native/Clang/Sanitizer/Desktop/Windows builds pass;
- docs and limits/parameter hypotheses are documented;
- Stage 05 plants/fungi/fruit/seed/corpse systems are not implemented.

## 13. Что не входит в Stage 04

- растения, грибы, рост, споры, семена, плоды;
- полноценная экосистема и начальная растительная пища;
- охота и атаки на живых;
- разложение трупов и химия;
- генетика, размножение, обучение, память;
- Desktop save/load UI и MCU snapshot;
- event log/replay commands;
- произвольные окончательные биологические константы без экспериментов.
