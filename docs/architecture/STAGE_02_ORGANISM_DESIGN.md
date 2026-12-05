# Stage 02 — First Living Organism — Design and Implementation Plan

Версия: 3.0 (approved architecture, final specification).
Статус: **архитектура утверждена**. Stage 02.1 (stable `BodyId`), Stage 02.2
(organism + fixed-point physiology), Stage 02.3
(Simulation/registry/spawning), Stage 02.4a (Sensors), Stage 02.4b
(Controller interface), Stage 02.5b (movement helper), Stage 02.6b (moved),
Stage 02.6c (tuning/tick counter) и Stage 02.6d (полный tick) реализованы.
RNG/шум/нейросети/генетика/размножение и последующие этапы не начаты. Отчёты:
[`02.1`](../reports/STAGE_02_1_REPORT.md),
[`02.2`](../reports/STAGE_02_2_REPORT.md),
[`02.3`](../reports/STAGE_02_3_REPORT.md),
[`02.4a`](../reports/STAGE_02_4A_REPORT.md),
[`02.4b`](../reports/STAGE_02_4B_REPORT.md),
[`02.5b`](../reports/STAGE_02_5B_REPORT.md),
[`02.6b`](../reports/STAGE_02_6B_REPORT.md),
[`02.6c`](../reports/STAGE_02_6C_REPORT.md),
[`02.6d`](../reports/STAGE_02_6D_REPORT.md).
Документ фиксирует утверждённые решения по миграции `BodyId`, ёмкостям,
детерминированному размещению, инъекции контроллера, provisional-константам и
сенсорным пробам.

## 1. Исходное состояние (аудит)

- Ветка: `stage/01-world-physics`, HEAD
  `3475e80e80053377afc712572e269c2a50abcc51`; рабочее дерево чистое (кроме
  этого проектного документа).
- `nw_core` (C++17) не зависит от UI, ОС, ФС, времени и ESP-IDF.
- `nw::World` (Stage 01) владеет клетками `Empty`/`Soil` и физическими телами
  `Body { x, y, width, height }`; реализует коллизии, `dig`/`move_soil`,
  стабилизацию и `state_hash`.
- Тела блокируют грунт и друг друга; `create()` даёт устойчивый мир;
  `remove_body`/`move_body` запускают стабилизацию; ошибки — value-based
  `Status`.
- Ограничение Stage 01: индексная адресация тел инвалидируется при удалении.
  Утверждено: заменить её на stable `BodyId` немедленно, без deprecated-обёрток.

## 2. Цели и границы Stage 02

Входит:

- организм с телом `3×3`;
- размещение и коллизии через World;
- fixed-point физиология: энергия, здоровье, возраст, жив/мёртв;
- дискретное движение по явным командам (8 направлений);
- урон и смерть с отдельной детерминированной фазой удаления тела;
- детерминированные сенсоры: террейн, соседние тела, внутреннее состояние;
- тесты и документация.

Не входит:

- нейросети, обучение, память, геном, мутации;
- любой временный pseudo-intelligence; только явные `ActionCommand`;
- размножение, яйца, родительская забота;
- растения, грибы, пища, предметы;
- ambient environment (температура/влажность/циклы) — Stage 05;
- урон от обрушения и инфраструктура физических impact-событий;
- GUI, сохранения, Stage 10/11.

## 3. Слои и владение

```
Simulation (core, платформенно-независимый)
 ├── World            — клетки, тела, коллизии, устойчивость (без биологии)
 ├── Organism[]       — фиксированная ёмкость kMaxOrganisms (32)
 ├── Rng              — биологическая случайность (Stage 02 не используется)
 └── tick counter

Controller (передаётся в tick(Controller&), не хранится в Simulation)
 └── читает Sensors/Organism, возвращает ActionCommand

Desktop (host): конфиг, I/O, диагностика, smoke/CLI
```

| Слой | Отвечает за | Не делает |
|---|---|---|
| `World` | клетки, грунт, устойчивость, реестр тел, `BodyId`, коллизии, атомарные place/move/remove, world hash | физиология, намерения, сенсоры, организмы |
| `Organism` | данные и чистые функции физиологии | доступ к World, RNG, I/O |
| `Simulation` | владение World/реестром/RNG, сенсоры, порядок тика, смерть/удаление, sim hash | хранение контроллера, биология в World |
| `Controller` | выдача `ActionCommand` по сенсорам | изменение мира/организмов, владение сущностями |
| Desktop | конфиг, запуск, вывод | биологические правила |

`Simulation` — единственный мост между World и биологией. `Organism` не владеет
World и не вызывает его методы. `Simulation` не хранит `Controller`; контроллер
инъектируется на каждый тик.

## 4. Stable BodyId и немедленная миграция (утверждено)

### 4.1. Тип и жизненный цикл

```cpp
struct BodyId {
    static constexpr std::uint32_t kInvalidSlot = 0xFFFFFFFFu;
    std::uint32_t slot = kInvalidSlot;
    std::uint32_t generation = 0;

    bool is_valid() const { return slot != kInvalidSlot; }
};
```

- `BodyId` действителен только при `slot < body_capacity()`, активном слоте и
  совпадении `generation`.
- `generation == 0` недействительно; первая выдача слота даёт `generation = 1`.
- Удаление тела не меняет generation других слотов и не сдвигает их.
- Повторное использование слота увеличивает generation и инвалидирует старый
  `BodyId` этого слота.
- При переполнении `uint32 generation` слот **выводится из оборота** (retired),
  что гарантирует безопасность stale ID (ABA-коллизия исключена). Политика
  утверждена.
- Stale/invalid ID отклоняется безопасно: `body()` → `nullptr`,
  `move_body`/`remove_body` → `Status` с `ErrorCode::InvalidArgument` и явным
  сообщением; `can_place_body` со stale `ignore` → `false`. Мир не меняется.

### 4.2. Немедленная миграция API

- Индексный API (`add_body` без `BodyId`, `remove_body(size_t)`,
  `move_body(size_t,...)`, `can_place_body(..., size_t ignore)`) **удаляется**.
  Deprecated-обёртки не сохраняются.
- Все внутренние call sites и тесты Stage 01 переводятся на `BodyId`.
- Правила физики Stage 01 не меняются: клетки, грунт, коллизии, стабилизация,
  `create()`-устойчивость остаются прежними. Меняется только адресация/реестр
  тел.

### 4.3. Обязательный интерфейс World

```cpp
class World {
public:
    // Прочие Stage 01 методы сохраняются.
    std::uint32_t body_capacity() const; // kMaxBodies (64)
    std::size_t body_count() const;      // активные тела

    Status add_body(const Body& body, BodyId& out);
    bool can_place_body(const Body& body,
                        BodyId ignore = BodyId{}) const;
    Status move_body(BodyId id, int new_x, int new_y);
    Status remove_body(BodyId id);

    const Body* body(BodyId id) const;   // nullptr для stale/invalid
    bool body_at(int x, int y, BodyId* out = nullptr) const;

    // Read-only границы стартовой пещеры (для детерминированного размещения).
    struct CellRect { int x; int y; int width; int height; };
    CellRect start_cave() const;
};
```

- `add_body`: детерминированный first-fit по возрастанию `slot`; проверка
  геометрии/грунта/тел; при заполнении — `ErrorCode::CapacityExhausted`.
- `body_at`: обход активных слотов по возрастанию `slot`; stale не выдаётся.
- Геометрия/пересечения — через `int64_t` (как в Stage 01 Final Polish).
- `start_cave()` — read-only доступ к фактическому прямоугольнику пещеры,
  вырезанному генерацией; поведение мира не меняет.

### 4.4. Хэш реестра

`World::state_hash()` включает все слоты в порядке `slot`: active, retired,
generation, поля `Body`. Это полностью кодирует реестр и детерминировано. Hash
Stage 01 изменится; ожидаемые значения тестов обновляются, физика — нет.

## 5. Ёмкости (утверждено)

Единый источник — `core/include/neuralworld/limits.h`:

```cpp
inline constexpr std::uint32_t kMaxBodies = 64;    // физические тела
inline constexpr std::uint32_t kMaxOrganisms = 32; // живые/умирающие организмы
static_assert(kMaxOrganisms <= kMaxBodies,
              "organism capacity must not exceed body capacity");
```

- `World` резервирует `kMaxBodies` слотов при создании; `Simulation` резервирует
  `kMaxOrganisms` слотов организмов при инициализации.
- Фиксированная ёмкость; никаких аллокаций в тиках; переаллокации отсутствуют.
- Различие сохранено: тела — все физические объекты (организмы + будущие
  яйца/предметы); организмы — только биологические сущности.
- Переполнение: `World::add_body` → `ErrorCode::CapacityExhausted`;
  `Simulation::spawn_*` → `ErrorCode::CapacityExhausted`.
- Значения централизованы, документированы и проверяются `static_assert`;
  магические числа по коду не разбросаны.

## 6. Fixed-point физиология (утверждено)

### 6.1. Представление

```cpp
using Milli = std::int32_t;
inline constexpr Milli kMilliPerUnit = 1000;          // 1.0 == 1000
inline constexpr Milli kMaxPhysiologyMilli = 1000000; // provisional safe cap
```

- Все физиологические величины — целые `Milli` (тысячные доли).
- Диапазон: `[0, kMaxPhysiologyMilli]`; `max_energy`, `max_health` не превышают
  cap.
- `age_ticks` — `uint64_t`, насыщается на `UINT64_MAX`.
- Конфигурация задаёт только целые значения; FP-парсинг не вводится.

### 6.2. Арифметика, округление, переполнение

- Промежуточные вычисления — `int64_t`; результат клампится в `[0, max]`.
- `spend = basal_cost_per_tick + max(0, activity_cost_milli)`;
  `energy = clamp(energy - spend, 0, max_energy)`.
- Энергия в текущей модели **никогда не регенерирует**.
- Регенерация восстанавливает **только здоровье**.
- `damage = energy == 0 ? starvation_damage_per_tick : 0`
  `regen = energy > 0 ? regeneration_per_tick : 0`
  `health = clamp(health - damage + regen, 0, max_health)`.
- Регенерация и урон голодом взаимоисключающие.
- Если расход опускает энергию до нуля, урон голодом применяется в том же тике.
- `move_cost_per_tick` — стоимость одного успешного физического шага. Tick
  передаёт его как `activity_cost_milli` только при `moved[slot] == 1`;
  blocked/None не оплачиваются. Basal cost списывается каждый living tick.
- Деление (если нужно) — целочисленное, усечение к нулю для неотрицательных;
  правило фиксируется в коде/тестах.
- Signed overflow исключён: `int64`-промежутки + клампы; FP в hot path нет.

### 6.3. Централизация provisional-констант

Все константы физиологии и их значения находятся в одном месте:
`core/include/neuralworld/physiology_tuning.h`; функции физиологии не содержат
магических чисел.

Каждая константа обязана иметь метаданные: единица, допустимый диапазон,
назначение, гипотезу/обоснование, статус `provisional`. Фактические имена полей
`PhysiologyTuning`:

| Константа | Единица | Диапазон | Назначение | Гипотеза | Статус |
|---|---|---|---|---|---|
| `kMaxPhysiologyMilli` | milli | 1..1000000 | верхняя граница | безопасные int64-промежутки | provisional cap |
| `default_max_energy` | milli | 1..1000000 | предел энергии | задаёт масштаб голодания | provisional |
| `default_max_health` | milli | 1..1000000 | предел здоровья | задаёт запас урона | provisional |
| `initial_energy` | milli | 0..default_max_energy | стартовая энергия | стартовый запас | provisional |
| `initial_health` | milli | 1..default_max_health | стартовое здоровье | не больше default_max_health | provisional |
| `basal_cost_per_tick` | milli/tick | 0..1000000 | базовый расход | задаёт время жизни без пищи | provisional |
| `starvation_damage_per_tick` | milli/tick | 0..1000000 | урон при нуле энергии | ограничивает время до смерти | provisional |
| `regeneration_per_tick` | milli/tick | 0..1000000 | восстановление здоровья при энергии > 0 | медленнее урона, без мгновенного лечения | provisional |
| `move_cost_per_tick` | milli/tick | 0..1000000 | стоимость успешного movement step | оплачивается только при `moved=1`; blocked/None — нет | provisional |

- Конкретные числовые значения provisional; произвольные константы не
  фиксируются (спецификация §18).
- Валидация: `default_max_energy`/`default_max_health` в `[1, 1000000]`;
  costs/damage в `[0, 1000000]`; `initial_energy <= default_max_energy`;
  `1 <= initial_health <= default_max_health`.

### 6.4. Тайминг дефолтного idle-сценария

- `initial_energy = 80000`, `basal_cost_per_tick = 10`: энергия достигает нуля
  на тике **8000**.
- Урон голодом (`starvation_damage_per_tick = 50`) применяется на том же тике
  8000; при `initial_health = 100000` здоровье становится `99950`.
- После истощения требуется 2000 применений урона по 50; первое совпадает с
  тиком истощения. Поэтому смерть (`health == 0`) наступает на тике **9999**
  (8000 + 1999), а не 10000. «~2000 тиков после истощения» — округлённая
  формулировка этого сценария.
- Это дефолтный idle-сценарий без activity cost; значения provisional.

## 7. Детерминированное cave-first размещение (утверждено)

- `World::start_cave()` возвращает фактический прямоугольник пещеры
  `C = {x, y, width, height}`, вырезанный Stage 01 генерацией (centered cave).
- Поиск top-left позиций организма `3×3`: **только внутри C**,
  `px ∈ [C.x, C.x + C.width - 3]`, `py ∈ [C.y, C.y + C.height - 3]`.
- Порядок — row-major: `py` возрастает, затем `px` возрастает.
- Для каждой позиции проверяется **весь** footprint `3×3` через
  `World::can_place_body({px, py, 3, 3})`: границы, все 9 клеток `Empty`,
  отсутствие других тел.
- Первая подходящая позиция используется; случайность не применяется.
- Если `C.width < 3` или `C.height < 3`, либо свободных мест нет →
  `ErrorCode::PlacementFailed` с явным сообщением.
- **Fallback отсутствует:** поиск вне пещеры не выполняется, случайное или
  «первое любое» размещение запрещено. Ошибка возвращается вызывающему.
- Начальная группа создаётся **атомарно** (`spawn_initial_group`): preflight
  проверяет Physiology, organism capacity и набор cave-позиций до любых
  мутаций. При ошибке World/реестр/generation не меняются, частичные ID не
  выдаются. Snapshot/rollback не используется. Body capacity структурно
  достаточна (`kMaxOrganisms <= kMaxBodies`, Simulation — единственный создатель
  тел); отдельная проверка body capacity не вводится. Размер группы задаёт
  вызывающий код.
- При стабилизации после `create()` содержимое пещеры могло измениться; поиск
  идёт по фактическим клеткам в границах `C`, а не по предположению о полости.

Интерфейс:

```cpp
// Stage 02.3 implemented subset
class Simulation {
public:
    Status spawn_in_cave(const Physiology& initial, OrganismId& out);
    Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                               OrganismId* out_ids, std::size_t out_capacity);
    Status remove_organism(OrganismId id);
};
```

`spawn_in_cave` — одиночный cave-first путь; `spawn_initial_group` — атомарная
группа с preflight и caller-owned буфером ID. Оба используют `World::add_body`.

## 8. Инъекция контроллера (утверждено)

```cpp
enum class MoveDir : std::uint8_t { None, N, NE, E, SE, S, SW, W, NW };

struct ActionCommand {
    MoveDir move = MoveDir::None; // Stage 02: только движение
};

class Controller {
public:
    virtual ~Controller() = default;
    virtual ActionCommand decide(const Sensors& sensors,
                                 const Organism& self) const = 0;
};
```

- `Simulation::tick(Controller&)` принимает контроллер на тик.
- `Simulation` **не хранит** указатель/ссылку на `Controller`.
- Контроллер получает `const Sensors&` и `const Organism&`, возвращает
  `ActionCommand`; не меняет организмы/World и не владеет сущностями.
- `ScriptedController` — только тесты/CLI, возвращает заранее заданную
  последовательность команд; не pseudo-intelligence.
- Stage 03 нейросеть реализует тот же интерфейс без изменения физики и
  физиологии.

## 9. Tick, урон, смерть и удаление (утверждено)

`Simulation::tick(Controller&)`:

1. **Sense** — для каждого живого организма по возрастанию `slot` вычислить
   `Sensors` (только чтение World).
2. **Decide** — для каждого живого организма по `slot` вызвать
   `controller.decide(...)`, сохранить `ActionCommand`.
3. **Move** — для каждого живого организма по `slot` применить команду через
   World; неудача — штатный отказ (без изменений).
4. **Physiology** — для каждого живого организма по `slot`: расход энергии,
   урон голодом, регенерация, `age_ticks++`, проверка смерти.
5. **Death marking** — при `health == 0`: `alive = false`, `intent = None`,
   пометка `pending_removal`. С этого момента организм не чувствует, не
   движется и не тратит энергию.
6. **Removal phase** — отдельно, по возрастанию `slot`: `World::remove_body(id)`
   (стабилизация освобождённой области), затем освобождение слота организма
   (`generation++`).
7. `tick++`.

- `Organism::intent` — последняя movement-команда, обработанная Move-фазой.
  Move-фаза записывает команду **до** проверки успешности; заблокированное
  движение всё равно обновляет intent; `MoveDir::None` сбрасывает intent.
  Sense идёт до Decide/Move, поэтому `Sensors::last_intent` видит значение
  предыдущей Move-фазы. Death marking сбрасывает intent в `None`.
- Смерть в тике `T`: организм уже прошёл Sense/Decide/Move и потребил энергию в
  Physiology этого тика; после пометки смерти он не обрабатывается, тело
  удаляется в фазе Removal того же тика. Со следующего тика слот свободен.
- Удаление тел/слотов никогда не происходит внутри фаз 1–4; итерация безопасна.
- Мёртвые/неактивные организмы пропускаются во всех фазах.
- `BodyId` стабилен: удаление одного тела не инвалидирует ID других.
- Ошибка `remove_body` (нарушение инварианта) возвращается из `tick` как
  `Status`; молчаливое продолжение запрещено.
- Урон Stage 02: `Starvation`, `Test`. `Crush`/`Collision` зарезервированы, но
  не используются (impact-события отложены).

## 10. Сенсорные пробы (утверждено)

### 10.1. Модель

Stage 02: только террейн, соседние тела и внутреннее состояние. Ambient
temperature/humidity отсутствуют. Сенсоры read-only и детерминированы.

```cpp
struct Sensors {
    // 8 направлений: N, NE, E, SE, S, SW, W, NW
    std::array<std::int8_t, 8> terrain{};       // 0 Empty, 1 Soil, -1 OOB
    std::array<std::uint8_t, 8> neighbour_body{}; // 0/1 в клетке пробы

    std::int32_t body_x = 0;
    std::int32_t body_y = 0;
    std::uint8_t supported = 0;  // опора под нижним рядом
    MoveDir last_intent = MoveDir::None;

    Milli energy = 0, max_energy = 0;
    Milli health = 0, max_health = 0;
    std::uint64_t age_ticks = 0;
    std::uint8_t alive = 0;
};
```

### 10.2. Точное отображение координат

Тело: top-left `(bx, by)`, размер `3×3`, центр `(cx, cy) = (bx+1, by+1)`.
Для каждого направления `d` проба — ближайшая клетка вне footprint вдоль луча
центра: `probe(d) = (cx + 2*dx, cy + 2*dy)`.

| Направление | (dx, dy) | Клетка пробы (px, py) |
|---|---|---|
| N  | (0, -1)  | `(bx + 1, by - 1)` |
| NE | (1, -1)  | `(bx + 3, by - 1)` |
| E  | (1, 0)   | `(bx + 3, by + 1)` |
| SE | (1, 1)   | `(bx + 3, by + 3)` |
| S  | (0, 1)   | `(bx + 1, by + 3)` |
| SW | (-1, 1)  | `(bx - 1, by + 3)` |
| W  | (-1, 0)  | `(bx - 1, by + 1)` |
| NW | (-1, -1) | `(bx - 1, by - 1)` |

- Кардинальные пробы берут центральную клетку соответствующей стороны (одну из
  трёх), диагональные — клетку за углом. Это фиксированная конвенция.
- Ни одна диагональная проба не лежит внутри footprint: по X это `bx-1` или
  `bx+3`, по Y — `by-1` или `by+3`.
- `terrain[i]`: `-1`, если проба вне мира; иначе `0` для `Empty`, `1` для
  `Soil` (через `World::cell`/`is_solid`).
- `neighbour_body[i]`: `1`, если проба в мире и `World::body_at(px,py)`
  возвращает активное тело; иначе `0`. Тело занимает `Empty`-клетку, поэтому
  `terrain=0` и `neighbour_body=1` могут быть одновременно.
- `supported`: все три клетки `(bx, by+3)`, `(bx+1, by+3)`, `(bx+2, by+3)`
  твёрдые по `World::is_solid` (Soil или граница мира), иначе `0`. Тела как
  «земля» не учитываются.
- Готового сигнала «опасно» нет; передаются измеримые признаки.

### 10.3. Шум (утверждено: выключен)

```cpp
struct SensorNoiseConfig { bool enabled = false; Milli amplitude = 0; };
void apply_sensor_noise(Sensors&, const SensorNoiseConfig&, Rng&);
```

- Интерфейс предусмотрен; в Stage 02 `enabled=false`, шум не применяется, RNG не
  потребляется → sensing строго noise-free и детерминирован.
- Включение шума — будущий этап с отдельным seed-потоком и тестами.

## 11. Детерминизм

- Один биологический timestep; все живые организмы обновляются каждый тик.
- Порядок тика §9 и обход по возрастанию `slot`.
- Fixed-point целочисленная физиология; FP в hot path нет.
- RNG: `xoshiro256**`; производные потоки по назначению (`NW_WORLD` — мир,
  будущий `NW_SIM` — биология/шум). Сейчас в `Simulation` поля RNG нет;
  RNG state **не** хэшируется. Будущий биологический поток планируется.
- Нет `unordered`-контейнеров, адресов памяти, системного времени и
  ОС-зависимого порядка.
- Фактический `Simulation::state_hash()`: `World::state_hash()` +
  `tick_count_` (u64) + все восемь полей `tuning_` (u32 каждое) + организмы в
  порядке `slot` (state/generation; для active — id, BodyId, physiology,
  intent). RNG state пока не входит. Диагностика, не формат сохранения.
- `BodyId`-реестр хэшируется полностью (active/retired/generation/body).

## 12. Память и MCU

- `World`: `kMaxBodies = 64` слотов, резерв при создании; без переаллокаций в
  тике.
- `Simulation`: `kMaxOrganisms = 32` слотов, резерв при инициализации.
- `Organism`, `Sensors`, `ActionCommand` — компактные POD-подобные структуры;
  без `std::function`, динамических контейнеров и аллокаций в горячем пути.
- Линейный обход малых массивов предсказуем и MCU-совместим.
- Core: `-fno-exceptions -fno-rtti`; ошибки через `Status`.
- Оценки RAM/времени C6/S3 не заявляются до измерений Stage 11.

## 13. Точные интерфейсы (сводка)

```cpp
// limits.h
inline constexpr std::uint32_t kMaxBodies = 64;
inline constexpr std::uint32_t kMaxOrganisms = 32;
static_assert(kMaxOrganisms <= kMaxBodies);

// World
struct BodyId { std::uint32_t slot; std::uint32_t generation; bool is_valid() const; };
Status add_body(const Body&, BodyId& out);
bool can_place_body(const Body&, BodyId ignore = {}) const;
Status move_body(BodyId, int new_x, int new_y);
Status remove_body(BodyId);
const Body* body(BodyId) const;
bool body_at(int x, int y, BodyId* out = nullptr) const;
std::uint32_t body_capacity() const; // kMaxBodies
std::size_t body_count() const;
World::CellRect start_cave() const;

// Organism
struct OrganismId { std::uint32_t slot; std::uint32_t generation; };
struct Organism {
    OrganismId id{};
    World::BodyId body{};
    Physiology phys{};
    MoveDir intent = MoveDir::None;
};

// Simulation
class Simulation {
public:
    static Status create(const Config&, Simulation& out);
    static Status create(const Config&, const PhysiologyTuning&, Simulation& out);
    const World& world() const;
    const PhysiologyTuning& physiology_tuning() const;
    std::uint64_t tick_count() const;
    std::size_t organism_count() const;
    const Organism* organism(OrganismId) const;
    Status spawn_in_cave(const Physiology& initial, OrganismId& out);
    Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                               OrganismId* out_ids, std::size_t out_capacity);
    Status remove_organism(OrganismId id);
    Status tick(Controller& controller);
    std::uint64_t state_hash() const;
};
```

- `organism(id)` валидирует slot+generation; stale → `nullptr`.
- `spawn_in_cave`/`spawn_initial_group` атомарны: при отказе World/реестр/
  generation не меняются.
- `Simulation` хранит неизменяемую после create копию `PhysiologyTuning`;
  `spawn_*` не перезаписывает переданную Physiology.
- `tick_count_` инкрементируется после каждого успешного полного tick
  (saturating на `UINT64_MAX`); failed tick не инкрементирует.
- `tick(Controller&)` реализован: Sense→Decide→Move→Physiology→Death→Removal→
  tick++. Controller не хранится и не хэшируется.
- Simulation не хранит `Controller`.

## 14. План реализации (обновлён)

1. **World: немедленная миграция на `BodyId`.** Fixed-capacity слоты,
   generation/retirement, `add/can_place/move/remove/body/body_at`,
   `body_capacity`, `start_cave`, `CapacityExhausted`; обновить все Stage 01
   call sites и тесты. Правила физики не меняются.
2. **Fixed-point + Physiology.** `Milli`, централизованный `PhysiologyTuning`,
   клампы/формулы, тесты границ/overflow.
3. **Controller/ActionCommand.** Интерфейс; `ScriptedController` только тесты.
4. **Simulation + registry.** `kMaxOrganisms`, `spawn_in_cave`,
   `spawn_initial_group`, `remove_organism`, инварианты «тело/грунт не
   пересекаются».
5. **Sensors.** Точная 8-пробная карта, `supported`, body_at; read-only,
   noise-free.
6. **Move phase.** 8 направлений, атомарность, конфликты по slot order.
7. **Physiology/Death/Removal.** Порядок §9, стабилизация после удаления,
   безопасная итерация.
8. **Sensor noise hook.** `enabled=false`, hash/RNG-инвариантность.
9. **Config.** `initial_energy`/tuning validation, `PlacementFailed`/capacity
   errors; без ключей ёмкостей (константы централизованы).
10. **state_hash + determinism.** GCC/Clang, ASan+UBSan, повторяемость,
    документация Stage 02 и отчёт.

Каждый шаг — с тестами; следующий только после зелёного предыдущего.

## 15. План тестов

- **BodyId:** стабильность ID при удалении других тел; повторное использование
  слота инвалидирует старый ID; stale slot/generation отклоняются; `body_at`;
  ёмкость 64 и `CapacityExhausted`; отсутствие изменений при отказах; хэш
  реестра детерминирован; индексный API отсутствует.
- **Capacity/limits:** `static_assert(kMaxOrganisms <= kMaxBodies)`;
  переполнение тел/организмов — явные ошибки; различие body/organism capacity.
- **Placement:** cave-first, row-major; полный footprint `3×3`; отказ вне
  пещеры/при занятости; `PlacementFailed` при отсутствии места; детерминизм
  последовательного заселения; `start_cave` соответствует генерации.
- **Fixed-point:** клампы; насыщение; отсутствие overflow на границах
  `kMaxPhysiologyMilli`; монотонность `age_ticks`.
- **Размещение организма:** `3×3` в пустой области; отказ при грунте/теле/
  границе; атомарность; нет пересечения тел и грунта.
- **Движение:** все 8 направлений; блокировка грунтом/телом/границей; позиция
  не меняется при отказе; конфликт двух организмов детерминирован; контроллер
  не мутирует мир/организмы.
- **Сенсоры (8 проб):** точные координаты всех направлений; диагонали не читают
  своё тело; границы мира → `terrain=-1`; `Soil`/`Empty`; `neighbour_body` при
  теле в клетке пробы; `supported`; read-only (hash неизменен); шум выключен →
  RNG не потребляется.
- **Физиология/смерть:** расход, голод, регенерация, смерть при `health=0`;
  мёртвый не чувствует/не движется/не тратит энергию; удаление в отдельной
  фазе; грунт стабилизируется, материал сохраняется; слот освобождён, stale
  `OrganismId` недействителен.
- **Детерминизм:** одинаковые seed/config/команды → одинаковый
  `Simulation::state_hash`; повторные прогоны; GCC/Clang.
- **Санитайзеры:** ASan+UBSan на полном наборе.
- **Регрессия Stage 01:** все тесты мира зелёные после миграции на `BodyId`.

## 16. Проверка согласованности (final review)

- **Data model ↔ interfaces:** `Organism.body` — `World::BodyId`;
  `OrganismId` — `{slot, generation}`; capacities — `kMaxBodies`/`kMaxOrganisms`.
- **Ownership:** World не знает биологию; Organism не трогает World; Simulation —
  единственный мост; Controller не хранится и не владеет.
- **Tick ↔ lifecycle:** Sense→Decide→Move→Physiology→Death marking→Removal→tick++;
  удаление вне итерационных фаз; мёртвый не обрабатывается после пометки.
- **Sensors ↔ geometry:** пробы `center + 2*d`; диагонали вне footprint; тесты
  покрывают все 8 направлений и границы.
- **Placement ↔ capacities:** только внутри `start_cave`, row-major, полный
  footprint; ошибки `PlacementFailed`/`CapacityExhausted`.
- **Determinism:** slot order, fixed-point, отсутствие FP/времени/unordered.
- **MCU:** фиксированные ёмкости, резерв, без аллокаций в тике.

## 17. Нерешённые вопросы / открытые детали

1. Конкретные provisional-числа `PhysiologyTuning` устанавливаются при
   реализации с записанной гипотезой и тестами; архитектурно место и метаданные
   определены.
2. Имя/форма контейнера `PhysiologyTuning` (агрегат vs набор `constexpr`) —
   деталь реализации, не влияющая на контракт.
3. Точный набор `ErrorCode`: предлагаются `CapacityExhausted` и
   `PlacementFailed`; stale ID использует `InvalidArgument` с явным сообщением.
4. Размер начальной группы (8–12) задаётся вызывающим кодом; отдельный
   config-ключ `initial_organisms` не вводится в этой фазе, чтобы не фиксировать
   лишнюю константу.
5. Будущее увеличение `kMaxBodies`/`kMaxOrganisms` — изменение централизованных
   констант с повторной проверкой памяти/тестов, не архитектурная правка.

## 18. Что явно не делается в Stage 02

- Нейросеть, обучение, память, внимание, цели, pseudo-intelligence.
- Геном, мутации, размножение, яйца, старение по возрасту.
- Растения, грибы, пища, предметы, порча.
- Урон от обрушения и impact-события.
- Ambient environment — Stage 05.
- Сложные эмоции, коммуникация, социальное обучение.
- GUI, сохранения; оптимизации без измерений.

## 19. Критерии готовности дизайна

- `BodyId` финализирован: немедленная миграция, stale-ID, retirement, ёмкость.
- Ёмкости 64/32 централизованы, документированы, проверены.
- Cave-first размещение с точными границами/порядком/ошибкой.
- `tick(Controller&)` без хранения; контроллер не мутирует и не владеет.
- Fixed-point с единицами/диапазонами/округлением/overflow; константы
  централизованы с метаданными.
- 8 сенсорных проб с точной картой координат; read-only, noise-free.
- Tick/смерть/удаление и безопасная итерация определены.
- Согласованность data model/interfaces/ownership/lifecycle/capacity/tests
  проверена.
- Production-код не изменён, Stage 01 поведение не изменено, коммит не создан.
