# NeuralWorld — Stage 04: Питание и физиология

Версия: 1.1 (historical design baseline; Stage 04.1–04.6 впоследствии приняты).

Базовая контрольная точка: `5d1358f38a339caa529f8712219cf434dcb381b0`.

Ветка: `main`.

Статус: документ фиксирует исходный design baseline Stage 04. По факту
Stage 04.1–04.6 реализованы, прошли независимый аудит и проверку Windows
Runtime и приняты; актуальные уточнения — в STAGE_04_4/04_5/04_6 документах.

## 1. Исходное состояние и аудит

### 1.1 Репозиторий и проверки

На момент аудита и review corrections:

- ветка `main`;
- HEAD `6d623d8dd46d5986619fb943c6f131eb68a42949`;
- рабочее дерево до изменений: чистое;
- Native Core build: успешно (`build/linux-native`);
- Native Core tests: **415 passed**;
- Native CTest: **2/2**;
- Desktop build/CTest: build успешен, CTest **3/3**;
- Clang build/tests: build успешен, CTest **2/2**;
- Sanitizer build/tests: build успешен, CTest **2/2**;
- MinGW Core build: успешен;
- MinGW Desktop build: успешен;
- Windows runtime tests: не запускались (только cross-build).

Наличие build-каталога само по себе не считалось доказательством успешной
сборки; в отчёте указаны только реально выполненные команды.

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

- carried item остаётся в World registry с location=carried и сохраняет
  `ItemId`;
- World item fields включают generic item metadata;
- state hash/snapshot World расширяются.

**Рекомендация: вариант C.**

Конкретно:

- `World` владеет registry всех items (ground и carried location flag);
- `Organism` владеет fixed inventory **ItemId references**;
- `Simulation` выполняет pickup/drop/eat/decay и проверяет инварианты;
- предметы на земле физически блокируют тела и грунт;
- carried item не виден через `item_at()` и не блокирует движение;
- при pickup item помечается carried и `ItemId` добавляется в inventory;
- при drop item снова становится ground; item data не копируется.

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
- ground item не является опорой для организма: `Sensors::supported` по-прежнему
  опирается только на Soil/OOB;
- `remove_item` освобождает клетку; если это может лишить опоры грунт над
  клеткой, освобождение запускает стабилизацию;
- `World::state_hash` включает item slots в возрастающем порядке;
- `World` хранит только generic item value, position, state/generation и
  ground/carried location flag;
- `item_at()` видит только ground items; carried item не считается ground;
- `World` не выполняет питание, decay или inventory-логику.

Рекомендуемые World-API (design, не реализовано):

```cpp
Status add_item(const ItemValue& value, int x, int y, ItemId& out);
Status remove_item(ItemId id);                 // public: stabilize if needed
Status remove_item_deferred(ItemId id);        // tick path: no stabilize
Status update_item(ItemId id, const ItemValue& value);
const Item* item(ItemId id) const;
bool item_at(int x, int y, ItemId* out = nullptr) const;
std::size_t item_count() const;
std::uint32_t item_capacity() const;
```

`update_item` нужен Simulation для изменения freshness/quantity при decay и
eat. Он не даёт mutable-доступ наружу.

Полный перечень операций, которые обязаны учитывать ground items:

| Операция | Требование |
|---|---|
| `add_item` | Item cell in bounds, `Empty`, no body, no other item, no Soil; assign first-fit stable `ItemId`; registry capacity; no stabilization required because adding a blocker cannot destabilize soil. |
| `remove_item` | Validate `ItemId`; clear slot; cell becomes empty; may destabilize soil above; public operation stabilizes immediately. |
| `remove_item_deferred` | Same validation/removal, no `stabilize()`; used inside tick so one stabilization can run after all interactions. |
| `update_item` | Validate `ItemId` and `ItemValue`; position unchanged; cell remains valid; no stabilization; used for freshness/quantity updates. |
| `add_body` | Candidate 3×3 footprint must contain no ground item; item blocks body placement. |
| `can_place_body` | Candidate footprint must contain no ground item; item is an obstacle for bodies. |
| `move_body` | Candidate footprint must contain no ground item; item blocks movement. |
| `move_soil` | Target cell must be `Empty` and contain no ground item; source must be Soil; item cell rejects soil movement. |
| `dig` | Dig target must be Soil; item cells are Empty, so a direct dig on an item cell fails. Any subsequent `stabilize()` must treat items as blockers. |
| `stabilize` / `blocks_soil` | Ground item blocks falling soil; soil never enters an item cell. Items do not support organisms. |
| Item placement validation | One item per cell; no body, no Soil, no other item; in bounds; item registry capacity. |

Тела и предметы не пересекаются. `can_place_body`/`add_body`/`move_body`
учитывают ground items. Item не считается опорой, даже если блокирует тело.

### 2.3.1 Стабилизация при удалении предметов

Если `pickup`/`eat`/`remove_item` освобождает несколько item-клеток в течение
одного tick, вызов полного `stabilize()` после каждого удаления даст лишние
O(cell_count) проходы и может изменить промежуточное состояние между
interactions. Рекомендуется:

- в tick использовать `remove_item_deferred`;
- собрать факт освобождения item-клеток;
- после завершения всех interaction и item decay фаз выполнить один
  `World::stabilize()` до physiology/death phases;
- public `remove_item` вне tick может стабилизировать сразу;
- порядок стабилизации — существующий детерминированный bottom-up,
  left-to-right проход; никаких дополнительных аллокаций.

Если реализация решит не вводить deferred API, она обязана доказать, что
немедленная стабилизация после каждого удаления не меняет interaction
semantics; по умолчанию этот вариант не рекомендуется.

### 2.4 Inventory и грузоподъёмность

Stage 04.2 использует fixed `Inventory` из `inventory.h`:

```cpp
inline constexpr std::uint8_t kInventoryCapacity = 4;

class Inventory {
    std::array<ItemId, kInventoryCapacity> slots_;
public:
    bool add(ItemId);
    bool remove(ItemId);
    bool contains(ItemId) const;
    ItemId at(std::size_t) const;
    std::size_t size() const;
    bool empty() const;
    bool full() const;
    // capacity(), clear()
};
```

- inventory хранит **ItemId references**, а не копии ItemValue;
- пустой слот — invalid `ItemId`;
- duplicate/invalid `ItemId` отклоняются `add`;
- stale ID проверяется на уровне Simulation: item должен быть Active и
  carried;
- inventory order фиксирован; первый свободный slot используется для add;
- `Organism` содержит `Inventory inventory{}`;
- `Simulation::inventory_mass(OrganismId)` вычисляет
  `Σ ItemValue.quantity * ItemValue.unit_mass` в `int64_t`;
- `Simulation::inventory_is_consistent(OrganismId)` проверяет active/carried
  IDs и отсутствие дублей;
- item не может одновременно быть ground и inventory: `World` хранит
  `carried` flag, `item_at` игнорирует carried items;
- `Simulation::inventory_ownership_is_consistent()` проверяет глобально все
  active organisms, inventory slots и item slots: carried item должен иметь
  ровно одного владельца, ground item не должен быть в inventory, а
  ownerless/stale/duplicate IDs отклоняются.

Stage 04.2 **не** реализует pickup/drop/eat. Inventory API предназначен для
проверки структуры и будущих Stage 04.3–04.4 действий. `kInventoryCapacity=4`
является provisional фиксированной ёмкостью.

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

**Точный порядок freshness в tick:**

1. Interaction phase читает freshness, установленную decay-фазой предыдущего
   tick. Eat использует это значение в момент действия.
2. Eat, съевший последнюю единицу, удаляет item; оставшиеся единицы того же
   item не участвуют в decay текущего tick.
3. Pickup/Drop в текущем tick не меняют freshness; предмет переносится с
   текущим значением.
4. После завершения **всех** interactions выполняется decay-фаза.
5. Decay применяется ровно один раз к каждому оставшемуся food item —
   ground или carried, включая предметы, подобранные/оставленные в этом tick.
6. Предмет, полностью съеденный в текущем tick, decay не получает.
7. Один организм может оставить предмет, а другой организм, обрабатываемый
   позднее в ascending organism slot order, может подобрать этот предмет в той
   же interaction phase. В конце фазы предмет получает ровно один decay
   независимо от того, остался он на земле или оказался в inventory.

Иными словами: Eat использует freshness на начало interaction phase; decay
применяется к оставшимся предметам после всех interactions. Ground и carried
items используют одинаковое правило.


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

- Все ActionCommand валидируются после Decide, но до первой мутации.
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

**Stage 04.2 implementation subset:** реализованы `fatigue`/`max_fatigue`,
`fatigue_per_move`, `fatigue_per_carried_mass`, `fatigue_recovery_per_tick` и
`carry_cost_per_mass`.

**Stage 04.5 actual defaults (provisional, согласованы владельцем):**
`fatigue_per_move=100`, `fatigue_cost_at_max=100`,
`rest_energy_cost_per_tick=10`, `rest_recovery_per_tick=1000`;
`fatigue_recovery_per_tick=10`, `fatigue_per_carried_mass=10` сохранены.
Food Decay реализован отдельной фазой после interactions; Active Rest заменяет
пассивное восстановление и оплачивает `rest_energy_cost_per_tick` сверх basal.
Fatigue-dependent Move cost использует fatigue до прироста текущего tick.

### 3.3 Новые параметры (provisional, не окончательные)

Все новые значения должны жить в tuning, а не в магических числах по коду.
Рекомендуемое разделение:

**В Stage 04.2 фактически реализованы:** `max_fatigue`,
`initial_fatigue`, `fatigue_per_move`, `fatigue_per_carried_mass`,
`fatigue_recovery_per_tick`, `carry_cost_per_mass`. Остальные строки таблицы
остаются design-only для последующих подэтапов.

- `PhysiologyTuning` — energy/health/fatigue/action/carry.
- `ItemTuning` — defaults для item kinds, decay и capacity-политики.
- `kMaxItems` — compile-time capacity в `limits.h`;
- `kInventoryCapacity` — compile-time capacity в `inventory.h`.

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

`kMaxItems` и `kInventoryCapacity` — не биологические константы, а технические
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
- `max_carry_mass` в Stage 04.3 был равен 0; с Stage 04.4 он равен
  `tuning.base_carry_mass`, а input channel 37 отражает реальное отношение
  carried load / capacity.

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
- tie/invalid action output → Move;
- invalid enum в `ActionCommand` → validation error после Decide, до мутаций;
- Stage 04.3 выполняет эффекты только для Move и Eat; Pickup/Drop/Rest —
  безопасные no-op.

### 4.4 Network capacity

Текущие факты:

- 40 input channels;
- 9 output channels;
- default network = 49 neurons;
- `kMaxNeuronsPerNetwork = 64`;
- `kMaxSynapsesPerNetwork = 192`;
- `Network::add_neuron`/`add_synapse` используют first-fit и fixed arrays;
- hidden neurons уже поддерживаются тестами, но default network их не создаёт;
- capacity входит в controller hash, snapshot и memory.

Stage 04.3 implementation — 64 input + 14 output = 78 input/output neurons.
При `kMaxNeuronsPerNetwork = 96` остаётся 18 hidden slots.
`Network::validate` also accepts legacy schema 1 with 40 input/9 output
channels; schema 1 is not executed by the v2 NeuralController runtime.

Оценка:

- 18 hidden slots достаточно для минимального Stage 04 default network и
  базовых тестовых hidden-структур, но не является доказательством
  достаточности для будущих learning/genetics/topology stages;
- `kMaxSynapsesPerNetwork = 192` при 96 neurons сохраняет текущую ёмкость;
  default network не создаёт synapses, поэтому Stage 04 не требует её
  увеличения;
- controller memory на host растёт: 32 slots × (96×12 + 192×16 + fixed
  fields) ≈ 136 KiB portable controller section вместо ~124 KiB v1;
- на MCU полный controller уже является крупным fixed allocation; snapshot
  там не поддерживается, но RAM/stack должны измеряться в Stage 11;
- увеличение capacity меняет controller hash, snapshot v2 и существующие
  expected values.

Альтернатива без увеличения capacity — сократить sensor schema так, чтобы
64/14 → 48/14 = 62 neurons. Это помещается в 64, но теряет часть item/
freshness/internal каналов. В design она не рекомендуется, потому что
ухудшает наблюдаемость Stage 04.

**Решение не финальное:** 96 neurons/192 synapses — provisional technical
hypothesis. Если измерений/будущих подэтапов недостаточно, значения остаются
открытым вопросом; измерять controller size, snapshot size, tick time и
MCU RAM в Stage 11. Не объявлять 18 hidden slots достаточными навсегда.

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

1. **Preflight state validation** всех Active organisms (включая dead):
   - id/slot/generation;
   - physiology (включая fatigue/inventory);
   - body существует и 3×3;
   - item registry invariants;
   - никаких ActionCommand здесь ещё нет: Controller ещё не вызывался.
2. **Sense** всех Active living:
   - terrain/body/items;
   - energy/health/fatigue/load/inventory count.
   Все Sensors собираются до первого Decide.
3. **Decide** всех Active living ascending slot:
   - Controller получает read-only Sensors/Organism;
   - возвращает ActionCommand (move + action).
4. **ActionCommand validation** после Decide, но до первой мутации:
   - все living organisms имеют команду;
   - `ActionKind` допустим;
   - `MoveDir` допустим;
   - остальные поля команды валидны;
   - при ошибке Simulation не изменена, хотя Controller уже был вызван.
5. **Move apply** для `ActionKind::Move` ascending slot:
   - существующая move semantics;
   - item collision учитывается через World;
   - blocked/None — штатный no-op;
   - movement cost будет начислен в physiology.
6. **Interaction apply** для `Eat`/`Pickup`/`Drop`/`Rest` ascending slot:
   - ground target по move direction;
   - pickup/drop/eat atomic;
   - conflicts first ascending slot;
   - Rest не меняет items; recovery выполняется в physiology.
7. **Deferred World stabilization**:
   - если interactions удалили ground items и освободили опору, выполнить один
     `stabilize()` после всех interactions;
   - порядок стабилизации существующий детерминированный.
8. **Item decay**:
   - ground items ascending World item slot;
   - carried items ascending organism slot, затем inventory order;
   - freshness decreases по `decay_per_tick`; no environment;
   - Eat использует freshness на начало interaction phase; decay применяется
     только к оставшимся после interactions предметам.
9. **Physiology** ascending slot:
   - basal cost;
   - movement cost для moved;
   - load/fatigue cost;
   - action cost для успешного Eat/Pickup/Drop;
   - rest energy cost и fatigue recovery;
   - текущая starvation/health regeneration/age логика.
   Eating energy уже добавлена в interaction phase; затем списываются costs
   этого tick.
10. **Death marking**: `intent = None`.
11. **Removal** ascending slot:
    - удалить body;
    - обработать inventory;
    - выполнить stabilization, если требуется;
    - освободить organism slot.
12. **Tick counter** с насыщением.

Свойства:

- все Sensors/Decisions до мутаций;
- ActionCommand validation выполняется после Decide и до первой мутации;
- один action на организм за tick;
- Move и interaction взаимоисключающи;
- interactions видят World после Move-фазы;
- item decay не зависит от Desktop speed;
- все живые организмы обновляются каждый tick.

### 5.0 Stage 04.2 actual tick subset (historical)

В реализованном Stage 04.2 полный tick сохраняет прежний порядок:

1. preflight state validation;
2. Sense;
3. Decide;
4. existing Move phase;
5. Physiology: `advance_physiology` один раз на living organism;
6. Death marking;
7. Removal;
8. tick counter.

Дополнительно Stage 04.2:

- preflight сначала проверяет
  `inventory_ownership_is_consistent` глобально, затем локальную
  согласованность каждого Active организма;
- перед physiology считается `inventory_mass` через ItemId references;
- `advance_physiology` получает carried mass и moved flag;
- fatigue увеличивается на successful move от `fatigue_per_move` и carried
  mass, либо снижается на `fatigue_recovery_per_tick` при idle;
- `carry_cost_per_mass` добавляет energy cost при successful move с грузом.

Interaction phase, Eat/Pickup/Drop/Rest, item decay и death inventory
drop пока **не реализованы**; они остаются Stage 04.3–04.5. Поэтому Stage
04.2 не меняет Sense/Decide/Move и не добавляет новые Sensors/actions.

### 5.0.1 Stage 04.3 interaction subset

Stage 04.3 extends the same tick with:

1. preflight state validation;
2. Sense with schema v2 item/fatigue/load data;
3. Decide;
4. validation of every ActionCommand (ActionKind and MoveDir) after Decide and
   before any mutation;
5. Move apply only for `ActionKind::Move`;
6. Interaction apply for `ActionKind::Eat`, ascending organism slot;
7. deferred item removal and one World stabilization after a ground item was
   removed;
8. existing physiology, death marking, removal and tick counter.

Eat uses the direction probe for ground food, or the first carried food in
inventory order. Nutrition uses current freshness before decay; Stage 04.3 has
no decay phase. Pickup, Drop and Rest are decoded but safe no-ops. Eat action
cost is applied in physiology after nutrition. No Controller sees a partially
modified world from another organism in the same tick.

### 5.1 Death и carried items

Строгий порядок Removal для одного dead организма:

1. Смерть уже зафиксирована (`alive == false`, `intent = None`).
2. Освободить тело.
3. Обработать carried inventory.
4. Выполнить stabilization, если она требуется после удаления тела/предметов.
5. Освободить organism slot.

Текущий `World::remove_body()` вызывает `stabilize()` сразу. Для соблюдения
порядка 2→3→4 в tick нужен internal deferred путь: удалить тело без
немедленной полной стабилизации, затем разложить inventory, затем один
`stabilize()` перед освобождением organism slot. Public
`Simulation::remove_organism()` вне tick может сохранить текущую
немедленную семантику, если это явно документировано.

Inventory processing:

- обход carried inventory строго ascending inventory slot;
- для каждого item поиск клетки в фиксированном порядке:
  1. старый 3×3 footprint row-major (после удаления тела);
  2. соседнее кольцо вокруг footprint в порядке
     `N, NE, E, SE, S, SW, W, NW`;
- клетка должна быть `Empty`, без тела, без другого ground item и без Soil;
- после размещения item занимает клетку и блокирует последующие размещения;
- несколько предметов раскладываются по одному, с учётом уже размещённых;
- если свободной клетки нет или item registry заполнен, предмет теряется;
  это явное документированное правило Stage 04, не скрытое исчезновение;
- corpse/remains и разложение — Stage 05, не Stage 04;
- item decay на потерянные/удалённые предметы не применяется.

Hash/snapshot последствия:

- размещённые items входят в ground item registry, World hash и snapshot v2;
- удалённые из inventory предметы больше не входят в organism payload;
- потерянные items не входят ни в ground registry, ни в inventory;
- операция полностью детерминирована порядком inventory и клеток.

### 5.2 Failed actions

- Нет ground item, нет места, перегруз, нет food в inventory — no-op.
- No-op не меняет item/energy/fatigue и не начисляет action cost.
- Basal cost всё равно списывается.
- Invalid enum/direction/ID — validation после Decide, до мутаций;
  `InvalidArgument`.
- После начала мутаций ошибки не откатываются; caller останавливает run.

## 6. State hash и snapshot implications

### 6.1 Hash changes

`World::state_hash`:

- сохраняет width, height, cave, cells, body slots;
- добавляет item slots в возрастающем порядке:
  state, generation, x, y, category, kind, quantity, unit_mass,
  unit_nutrition, freshness, decay_per_tick;
- free/retired item payload canonical и в hash не входит.

`Simulation::state_hash` (Stage 04.4 actual):

- World hash, включая ground/carried items;
- tick_count;
- восемь старых tuning fields + `max_fatigue`, `initial_fatigue`,
  `fatigue_per_move`, `fatigue_per_carried_mass`,
  `fatigue_recovery_per_tick`, `carry_cost_per_mass`, `eat_action_cost`,
  `base_carry_mass`, `pickup_action_cost`, `drop_action_cost`;
- organism slots state/generation;
- Active organism: старые поля + `fatigue`/`max_fatigue` + все 4
  `ItemId` inventory slots в фиксированном порядке;
- item values/ground state входят через World hash.

`SimulationSession::state_hash`:

- schema version не повышалась; hash меняется через simulation/controller
  hashes;
- config seed и initialized byte сохраняются.

`NeuralController::state_hash` (Stage 04.3 actual):

- schema version 2;
- input/output schema versions 2 for default network;
- 64 input / 14 output channels;
- 96 neuron / 192 synapse capacity.

### 6.2 Snapshot v1 недостаточен

v1 не содержит:

- ground item registry и carried location;
- inventory ItemId;
- fatigue/max_fatigue;
- новых tuning fields;
- будущей neural schema 2.

Stage 04.2 transitional behavior:

- v1 format/header/offsets/CRC не изменены;
- snapshot v1 отклоняется (`UnsupportedVersion`) при non-pristine item
  registry, непустом inventory, нестандартных fatigue/tuning новых полях, а
  также при schema2 controller state;
- pristine/default session без items/inventory/fatigue всё ещё пишет
  прежний v1 при условии, что parser использует default new fields;
- старые v1 snapshots до Stage 04.2 не гарантируются и могут получить
  hash mismatch;
- v2 остаётся Stage 04.6; после перехода v1 reader/writer не сохраняются,
  даже в диагностическом режиме.

### 6.3 Final snapshot version policy (Stage 04.6)

Однозначное решение для последующего перехода:

- Stage 04.6 реализует Snapshot **v2 как единственный актуальный формат**;
- после перехода Snapshot v1 **отклоняется** (`UnsupportedVersion`);
- старые v1-сохранения **не мигрируются** и **не поддерживаются**;
- конвертер v1 → v2 не создаётся;
- обязательное диагностическое чтение v1 не проектируется;
- Stage 04.2 v1 guard — временная мера до v2, а не обещание совместимости.

### 6.4 Snapshot v2 implementation details

Реализованная стратегия:

- `format_version = 2`;
- header 128 B с `item_section_size` и явными размерами секций;
- порядок секций:
  1. World cells/body slots;
  2. Item section (ground items);
  3. Simulation section (tuning, organism slots, inventory/fatigue);
  4. Controller section (schema 2, capacity 96/192);
  5. Footer CRC;
- header schema versions = 2;
- total/section sizes проверяются в u64;
- item section: active_items + `kMaxItems` item slots (4868 B);
- simulation section: расширенный organism payload и tuning (2880 B);
- controller section: schema2, capacity 96/192 (136096 B);
- world section: 1364 B + cell_count;
- footer CRC покрывает все байты до footer;
- Restore: staging session + atomic member swap; target может быть любым
  (default/initialized/populated/другие dims), при ошибке target неизменен.

Совместимость:

- Stage 04.6 writer emits v2 only;
- Stage 04.6 reader accepts v2 only;
- v1 snapshots отклоняются (`UnsupportedVersion`) без диагностического
  чтения и без частичного восстановления;
- v1 reader/writer и v1→v2 converter не реализуются;
- автоматическая миграция v1→v2 не выполняется;
- v1 тесты исторической временной реализации Stage 04.2 не означают
  поддержку v1 после Stage 04.6;
- старые v1 snapshots не считаются валидными для Stage 04 restore.

Точные offsets/размеры v2 — в
[`STAGE_04_6_DESIGN.md`](STAGE_04_6_DESIGN.md). Snapshot v2 реализован; формат
v1 не менялся, v1 reader/writer/миграция/конвертер отсутствуют.

### 6.5 Snapshot/restore tests (implemented)

Реализованы в `tests/test_snapshot.cpp`, `tests/test_snapshot_restore.cpp`,
`tests/test_snapshot_replay.cpp`:

- v2 roundtrip empty/populated world с items;
- v2 roundtrip с inventory/fatigue/decay/schema2;
- v2 header/CRC/section/offset validation;
- v1 rejection; no legacy reader/writer and no migration;
- restore на tick N и продолжение;
- hash after restore;
- corrupted item/inventory/ownership/controller;
- source mutation, truncation, IO error и atomicity;
- restore в любой target (default/initialized/populated/different dims):
  полная замена; при ошибке target unchanged;
- snapshot replay tests для v2.

### 6.6 Desktop read-only access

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
- `kInventoryCapacity = 4`;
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
- deferred item removal/stabilization path;
- test food fixture.

Подсистемы: `limits.h`, new `item.h`, `world.h/cpp`, `simulation.h/cpp`,
tests.

Публичный API: item types, read-only item access, spawn/remove for tests and
future resource sources.

Тесты:

- item ID/generation/first-fit/retired/capacity;
- placement bounds/soil/body/other item;
- item blocks body/soil;
- move_soil/dig/stabilize item interactions;
- deferred stabilization determinism;
- hash sensitivity;
- snapshot v2 item section (if v2 introduced here).

Приёмка: item registry корректен, no dynamic allocation, existing World
physics tests pass with item-aware extensions.

Зависимость: none.

### 04.2 Physiology fatigue/load/tuning and inventory (implemented; accepted)

Результат:

- `Physiology.fatigue/max_fatigue`;
- `Inventory` fixed 4 slots of `ItemId`;
- `Organism.inventory`;
- `Simulation::inventory_mass`/`inventory_is_consistent`;
- new physiology/action/carry tuning fields;
- hash includes fatigue/inventory/new tuning;
- snapshot v1 transitional guard for unsupported new state.

Подсистемы: `inventory.h`, `organism.h/cpp`, `physiology_tuning.h`,
`simulation.h/cpp`, `snapshot.cpp`, tests.

Публичный API: read-only inventory helpers; no pickup/drop/eat semantics.

Тесты:

- inventory capacity/duplicate/invalid/stale;
- global ownership: duplicates across organisms/slots, ownerless carried,
  ground-in-inventory and stale references;
- inventory mass and consistency;
- fatigue validation/clamps/accumulation/recovery/load;
- hash includes fatigue/inventory;
- snapshot v1 guard;
- no FP/overflow.

Зависимость: 04.1 (items exist).

### 04.3 Neural schema v2, action model and minimal eat vertical (implemented; accepted)

Результат:

- 64 inputs/14 outputs, schema2, network capacity96;
- `ActionKind`, extended `ActionCommand`;
- item sensors encoding;
- action decode;
- `Simulation::tick` interaction phase for Eat;
- test food eat changes energy, partial/exhaustion.

Подсистемы: `neural_network.h`, `neural_factory.cpp`, `neural_io.h/cpp`,
`controller.h`, `sensors.*`, `simulation.*`, tests. Snapshot v2 **не входит**
в 04.3 и относится только к Stage 04.6.

Публичный API: ActionKind/ActionCommand; new sensor schema; no item ID in
neural interface.

Тесты:

- default network has 64/14 and fits 96;
- action decode ties/defaults;
- ActionCommand validation после Decide и до мутаций;
- item detection → Eat → energy increases;
- no automatic energy from proximity;
- partial item and exhaustion;
- no-op when no food;
- snapshot/replay at each tick.

Приёмка: минимальная вертикаль работает через реальный tick и нейросеть/
ActionCommand; deterministic.

Зависимость: 04.1, 04.2.

### 04.4 Pickup/drop, inventory and load costs (implemented; awaiting review)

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

**Stage 04.4 actual (implemented; awaiting owner review):**

- `World` exposes atomic `set_item_carried` / `place_item` / `can_place_item`;
  the same `ItemId` and `ItemValue` move between ground and carried, no
  removal/recreation.
- Pickup/Drop run in the interaction phase, ascending organism slot,
  first-wins; missing item/slot/capacity/target are normal no-ops.
- Approved provisional defaults: `base_carry_mass=2000`,
  `pickup_action_cost=5`, `drop_action_cost=5`, `carry_cost_per_mass=10`;
  existing `fatigue_per_carried_mass=10`.
- Successful actions pay their action cost; failed actions pay only basal.
  Successful Move pays load energy and load fatigue.
- `Sensors.max_carry_mass` and neural input 37 use real capacity/load.
- Snapshot v1 binary format is unchanged; non-default new tuning is rejected by
  the compatibility guard, and item/inventory states remain unsupported.
- Desktop Viewer exposes carried items/mass, capacity/remaining, per-item
  ItemId, and manual test Pickup/Drop via the real Controller pipeline.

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
- freshness snapshot для Eat; eaten/picked/dropped item decay ordering;
- food freshness/nutrition loss;
- rest energy/fatigue;
- fatigue movement cost;
- death order body → inventory → stabilization → slot free;
- inventory placement order/loss when no cells;
- snapshot/replay after decay/rest/death.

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
- v1 rejection; no legacy reader/writer;
- corruption/truncation/CRC/hash;
- restore target contract: full replacement of any target (default/
  initialized/populated/different dims), target unchanged on error;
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
- Death with inventory and deferred stabilization order.
- ActionCommand validation after Decide before mutations.
- Decay ordering for eaten/picked/dropped items.
- Snapshot/restore at tick N and replay per-tick hashes.
- Empty world and existing no-food behavior regression.

### 10.3 Regression tests

- All existing 415 Core tests must pass after explicit expected updates for
  schema/capacity/hash/format.
- Existing movement/physiology/tick behavior unchanged when no items/actions.
- No new heap/FP/RNG/OS/filesystem in Core hot paths.
- Snapshot v1 historical note retained only for Stage 04.2; v2 writer/reader tests; v1 rejected after Stage 04.6.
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
8. **Snapshot v1 compatibility:** v2 required; after Stage 04.6 v1 snapshots
   are rejected outright, with no read-only/diagnostic support and no automatic
   migration.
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
- ActionCommand validation выполняется после Decide и до первой мутации;
- Eat/decay ordering и death inventory ordering зафиксированы и покрыты тестами;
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
