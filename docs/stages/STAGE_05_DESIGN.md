# Stage 05 — Plants, Fungi and Environment (Design)

**Статус:** архитектурный аудит и проектирование подготовлены. Реализация
биологии не начата. Commit не создавался. Все контрактные изменения ниже
требуют отдельного согласования владельца.

Контрольная точка: branch `main`, HEAD
`c39caee069882e0f6847419a4316281f23c627e3` (Stage 04.6 принят).

## 1. Аудит текущего состояния

### 1.1 Инвентарь подсистем

- `World`/`CellType`: только `Empty=0`, `Soil=1`; `cells_` — `std::vector<CellType>`;
  `is_solid` = Soil/OOB; стабилизация (`stabilize`) двигает Soil в Empty вниз;
  `blocks_soil` блокируется Soil, предметом и телом; `can_place_body` требует
  Empty, отсутствия предмета и непересечения тел.
- `Body`: 64 слота, 3×3 организмы, `BodyId` slot/generation; тела блокируют
  грунт и движение; `remove_body` стабилизирует.
- `Item`: 128 слотов, одна клетка на предмет, `ItemCategory {Food, Material}`,
  `ItemKind {TestFood, TestMaterial}`; `ItemValue` (quantity, unit_mass,
  unit_nutrition, freshness, decay_per_tick); предметы блокируют тела/грунт;
  carried-предметы хранят старые координаты и невидимы на земле.
- `World::item_value_is_valid`: Food требует nutrition>0; Material требует
  nutrition=0, freshness=1000, decay=0; freshness/decay ≤1000.
- `Simulation::tick`: preflight ownership/validity → Sense → Decide →
  command validation → Move → Interaction (Eat/Pickup/Drop/Rest) →
  deferred stabilize → Food Decay → Physiology → Death marking → Removal →
  tick counter. Environment отсутствует.
- `Sensors`: 8 probe-направлений (terrain/body/item/food/freshness), body pos,
  supported, energy/health/fatigue/carried/age/alive. Растений/грибов нет.
- `PhysiologyTuning`: 21 поле; `Config`: seed, log_level, width/height.
- `Snapshot v2`: header 128 B, секции World (`1364+cell_count`), Items (4868),
  Simulation (2880), Controller (136096), footer CRC; v2 reader принимает
  только cells `0/1`, items `Food/Material`, schema 2; v1 отклоняется.
- `state_hash`: World (cells, body slots, item registry с ITEM-доменом),
  Simulation (tuning/tick/organisms/inventory), Controller, session.
- Desktop `WorldView`: текстура terrain, cave, ground items (Food/Material
  цвета), organisms; панель статистики/выбранного организма.
- Тесты: детерминированные fixtures, snapshot v2 roundtrip/replay/corruption,
  physiology/carry/tick. RNG используется только при генерации мира (Stage 01)
  и в NeuralFactory seed; Simulation не хранит RNG state.

### 1.2 Ключевые ограничения

- Fixed-capacity, без dynamic allocation в hot path; World cells — единственный
  существующий динамический буфер (создаётся при `World::create`).
- Core не зависит от Desktop/OS/filesystem; Snapshot PC-only, без MCU runtime.
- Детерминизм: integer-only, ascending slot order, никакого wall-clock.
- Нельзя менять Snapshot v2 binary layout в этой задаче; v1 не поддерживается.
- Нельзя менять существующую биологию без согласования.

### 1.3 Найденные архитектурные проблемы

1. **Нет места для растений/грибов в Snapshot v2.** v2 — единственный формат с
   фиксированными секциями и строгой валидацией cells `0/1`; новые registries
   и/или overlay не помещаются без нового version. Изменение v2 запрещено.
   Следствие: Stage 05 требует **Snapshot v3** (или одобренного расширения),
   а v2 остаётся принятым историческим форматом. Это открытое решение.
2. **Занятость клеток не поддерживает статические биологические структуры.**
   World знает только terrain/items/bodies. Растение/грибница не являются
   обычным Item и не обязаны занимать одну клетку. Нужен отдельный слой
   занятости (overlay) или расширение `CellType`; оба варианта меняют контракт
   World/hash/snapshot.
3. **ItemKind не покрывает плоды/семена/споры/грибы.** Нужны новые виды и
   правила `item_value_is_valid`; Item section layout (u8 поля) это позволяет,
   но persistence — только в v3.
4. **Sensors не видят растения/грибы/среду.** Существующие item-каналы покрывают
   только ground items (плоды/семена как Items — да; структуры/грибница — нет).
   Расширение neural schema 64/14 — отдельное согласование (меняет controller
   snapshot/schema, Stage 03/04 совместимость).
5. **Environment отсутствует.** Нет day/night, temperature, humidity,
   precipitation. Для Stage 05 достаточно детерминированной глобальной модели;
   per-cell climate grid не обязателен.
6. **Нет RNG state в Simulation.** Для ветра/спор лучше использовать
   stateless deterministic hash от `(seed, tick, entity id, event index)`, чтобы
   не добавлять RNG state в snapshot/hash. Это рекомендация, не решение.
7. **Item capacity 128 общая** для еды/материалов/плодов/семян/спор. Нужна
   оценка и, возможно, увеличение/разделение; иначе deterministic overflow.

## 2. Предлагаемая модель

### 2.1 Общая идея

- **Растения и грибница — отдельные биологические структуры** (не Items),
  владеющие набором клеток и развивающиеся во времени.
- **Плоды, семена, споры и плодовые тела грибов — обычные Items** (по крайней
  мере те, которые должны переноситься/поедаться/портиться), с новыми
  `ItemKind` и существующими Pickup/Drop/Eat/Decay/Inventory.
- **Поедание живой структуры растения** (стебель/лист) уменьшает биомассу/
  health структуры напрямую; это не создаёт Item и не даёт скрытой энергии.
- **Environment** — детерминированная глобальная модель (day phase,
  temperature, humidity, precipitation intensity), без per-cell climate grid в
  первой версии.

### 2.2 Занятость клеток (рекомендуемый вариант)

Рекомендуется добавить в World отдельный **occupancy overlay** (по одному
`std::uint8_t` на клетку): `None`, `Plant`, `Mycelium`. Базовый `CellType`
(Empty/Soil) сохраняется, поэтому смерть растения открывает исходный terrain.

- `can_place_body`, `add_item`, `move_soil`, `blocks_soil` учитывают overlay.
- Plant-клетки блокируют тела и падающий грунт; mycelium — настраиваемо (по
  умолчанию не блокирует тела, но блокирует высадку растений/предметов).
- Overlay входит в World hash и Snapshot v3.
- Альтернативы (для согласования): (a) расширить `CellType` значениями
  Plant/Mycelium (проще физика, но теряется базовый terrain под структурой);
  (b) полностью вычислимая занятость сканированием Flora registries (без
  overlay, но O(segments) на каждую проверку и сложнее физика грунта).

### 2.3 Растения

- `PlantId` (slot/generation), fixed registry; каждый plant владеет небольшим
  числом сегментов-клеток (`PlantSegment`: x/y, kind, health, flags).
- Стадии: seed → sprout → growing → mature → flowering/fruiting → damaged →
  dead. Развитие по biological ticks, детерминированно.
- Рост: занимает соседнюю подходящую Empty-клетку (overlay None, без body/item,
  не Soil) по фиксированному порядку направлений; при конфликте выигрывает
  меньший PlantId/segment index.
- Поддержание: каждый tick стоимость роста зависит от числа сегментов и
  environment; при недостатке условий — остановка роста/деградация.
- Конкуренция: пространство (overlay), локальная плотность (число занятых
  клеток в радиусе) и environment; без химической модели почвы.
- Поедание: Eat по клетке растения уменьшает health/биомассу сегмента и даёт
  nutrition; при health=0 сегмент удаляется. Растение восстанавливается, если
  сохранены корневые/стволовые структуры; иначе погибает.
- Плоды: mature plant производит Fruit Items в свободные соседние клетки;
  Items доступны через Pickup/Eat/Decay. Семена: Seed Items; germination в
  подходящей клетке после задержки; распространение ветром (детерминированный
  выбор клетки), осыпанием рядом с родителем и переносом организмами
  (Inventory/Pickup/Drop).
- Plant tissue не дублируется как Item; fruit/seed — отдельные Items.

### 2.4 Грибы

- `FungusId` (slot/generation), colony registry; mycelium segments в overlay
  (Mycelium), mushroom fruiting bodies — Items (Food).
- Грибница растёт в подходящие Empty/Soil-adjacent клетки (mycelium overlay),
  образует новые колонии через споры.
- Споры: либо Spore Items (перенос/поедание/наблюдение), либо determinистические
  события рассеивания; рекомендация — Spore Items для интеграции с существующей
  системой и наблюдаемости, при согласовании ItemKind/лимитов.
- Конкуренция за пространство/overlay и environment (влажность); сложные
  симбиотические сети не вводятся.
- Плодовые тела (Mushroom Items) производятся mature colony и поедаются.

### 2.5 Environment (минимальная модель)

- Глобальные величины: `day_phase` (из tick_count), `temperature_milli`,
  `humidity_milli`, `precipitation` (0..N). Обновление детерминированное,
  integer-only, с медленными циклами; без wall-clock и FPS.
- Влияние: пороги/скорости роста растений и грибов, производство плодов/спор;
  мягкие штрафы за отклонение, без экстремальных катастроф.
- Организмы получают сигналы среды через Sensors — расширение каналов
  согласуется отдельно (schema 64/14 не менять в этом аудите).
- Неравномерность ресурсов: детерминированная начальная раскладка растений/
  грибов и/или локальные зоны, а не полноценная климатическая карта.

## 3. Предлагаемый порядок tick (Stage 05)

1. **Preflight** (ownership/validity, flora registries, overlay consistency).
2. **Environment update** (derive/advance ambient для текущего tick).
3. **Sense** всех living (существующие каналы; flora/ambient — при согласовании).
4. **Decide** всех living.
5. **Validate** всех ActionCommand.
6. **Move** (flora overlay учитывается как препятствие).
7. **Interaction** Eat/Pickup/Drop/Rest, включая Eat plant tissue; предметы
   (fruits/seeds/spores/mushrooms) — существующим путём.
8. **Deferred stabilize**.
9. **Food Decay** существующих Items (как Stage 04.5).
10. **Flora update**: plants ascending PlantId → segments; fungi ascending
    FungusId → segments; рост/регенерация/плодоношение/гermination/споры;
    создание Items/новых сущностей в свободные слоты; wind/dispersal через
    stateless hash. Новые Items получают полную freshness и decay начнут на
    следующем tick.
11. **Physiology** living organisms.
12. **Death marking**.
13. **Removal** (существующий death inventory).
14. **Tick counter**.

Свойства: весь Controller Sense/Decide до мутаций; flora видит результат
interactions; новые Items не портятся в tick создания; ascending-id
first-wins; wall-clock/FPS не влияют.

## 4. Детерминизм и RNG

- Порядок обхода: plants by PlantId slot, segments by index; fungi by FungusId
  slot; Items by ItemId slot; organisms ascending slot (существующее).
- Ветер/вероятности — stateless deterministic hash от
  `(config.seed, tick_count, entity_id, event_index, cell)`; без persistent RNG
  state. Это устраняет необходимость сериализовать RNG и сохраняет replay.
- Конфликт клеток/слотов: меньший id/segment index выигрывает; проигравший —
  no-op.
- Переполнение capacity: детерминированный no-op/отказ в создании; правило
  документируется (без скрытого удаления уже существующего).
- Новые сущности/Items создаются в первый свободный слот ascending; при
  отсутствии слота — нет создания (документированная потеря события роста).

## 5. Лимиты и память (provisional)

| Лимит | Значение | Обоснование | Memory (оценка) |
|---|---:|---|---:|
| `kMaxPlants` | 32 | достаточно для демо-экосистемы, fixed arrays | ~80 B × 32 ≈ 2.5 KB |
| `kMaxPlantSegments` | 8/plant (256 всего) | растение 2–8 клеток | 256 × ~8 B ≈ 2 KB |
| `kMaxFungi` | 32 | аналогично plants | ~64 B × 32 ≈ 2 KB |
| `kMaxMyceliumSegments` | 16/colony (512 всего) | локальная грибница | 512 × ~8 B ≈ 4 KB |
| `kMaxItems` | 128 → **256** (предложение) | fruits/seeds/spores делят registry | +128×38 ≈ 4.9 KB snapshot |
| Overlay | `cell_count` bytes | Empty/Soil + Plant/Mycelium | +1 B/cell (≤1 MiB PC) |

- Worst-case: overlay + fixed registries; hot path без dynamic allocation.
- MCU: предлагаемые лимиты — технические, не аппаратные; для MCU profile
  используются меньшие world/лимиты. Snapshot — PC-only, MCU не сериализуется.
- Snapshot v3: новые секции Flora/Overlay увеличат размер (~10–20 KB + overlay),
  state_hash изменится; v2 не менять.

## 6. Разбиение Stage 05 на субэтапы

### 05-B — Environment & Persistence Foundation

- Биологический результат: детерминированные суточные циклы и мягкие
  temperature/humidity/precipitation; начальная раскладка ресурсов.
- Core: `Environment` struct (derived/advanced), tuning-поля порогов; без
  per-cell climate.
- World/Simulation: environment доступен Simulation/physiology/flora; без
  изменения существующих organism-правил.
- Items/Inventory: без изменений.
- Snapshot/hash: **Snapshot v3** с секцией Environment/Overlay/Flora-заглушкой;
  v2 остаётся historical, v1 запрещён. Требует согласования.
- Тесты: deterministic cycles (same seed/ticks), no wall-clock, snapshot v3
  roundtrip/corruption, v2 rejection.
- Viewer: ambient panel (day phase, temperature, humidity, precipitation),
  реальные значения Core.
- Windows acceptance: package запускается, ambient panel стабилен, reset
  воспроизводит тот же ambient sequence.
- Риски: v3 scope/format; per-cell climate не вводим.

### 05-C — Plant Structure & Growth

- Биологический результат: растения растут из seeds/начальных растений,
  занимают клетки, конкурируют за пространство, повреждаются поеданием и
  восстанавливаются при сохранённых структурах.
- Core: `PlantId`, `PlantRegistry`, `PlantSegment`, overlay Plant; growth/
  maintenance/competition; Eat plant tissue.
- World: overlay участие в `can_place_body`/`blocks_soil`/item placement.
- Items/Inventory: без плодов/семян пока; plant tissue не Item.
- Snapshot/hash: v3 Flora section + overlay; новые hash-поля.
- Тесты: growth order/determinism, cell conflicts, Eat partial/regrow, death,
  capacity overflow, snapshot v3/flora/overlay, no hidden energy.
- Viewer: plants по стадиям/health, выбранный plant panel, статистика.
- Windows acceptance: растения растут/повреждаются/восстанавливаются на
  реальных данных; screenshots в `evidence/stage-05-c/`.
- Риски: overlay contract, поедание структур, рост в грунт (запрещён).

### 05-D — Plant Reproduction & Dispersal

- Биологический результат: mature plants производят Fruits/Seeds; семена
  распространяются ветром, осыпанием и организмами; germination создаёт новые
  растения.
- Core: `ItemKind` Fruit/Seed, production, germination timers, wind dispersal
  (stateless hash), organism transport через Inventory.
- Items: новые Food kinds, Food Decay/Pickup/Drop/Eat; capacity rules.
- Snapshot/hash: v3 item kinds + flora; seed/germination state.
- Тесты: production only in free cells, no duplication, seed transport/drop/
  germinate, wind determinism, item capacity exhaustion, decay integration,
  roundtrip/replay.
- Viewer: fruits/seeds colors, new plants, stats.
- Windows acceptance: fruit/seed lifecycle виден, Windows screenshots.
- Риски: item capacity; seed germination semantics; wind vs RNG.

### 05-E — Fungi: Mycelium, Colonies, Spores

- Биологический результат: мицелий растёт, колонии образуются через споры,
  грибы (плодовые тела) производятся и поедаются; конкуренция за клетки.
- Core: `FungusId`, colony/mycelium segments, overlay Mycelium, spore Items/
  events, mushroom Items.
- World/Items: mycelium overlay semantics, spore/mushroom kinds.
- Snapshot/hash: v3 fungi/spores; deterministic spread.
- Тесты: growth order, colony formation, competition, spore dispersal
  determinism, capacity overflow, Eat mushroom, snapshot/replay.
- Viewer: mycelium/colonies/spores/mushrooms, selected colony panel, stats.
- Windows acceptance: colony growth/spread visible on real data.
- Риски: mycelium blocking policy, spore representation (Item vs event).

### 05-F — Ecosystem Integration & Acceptance

- Биологический результат: plants/fungi/items/environment совместно дают
  автономные источники ресурсов; баланс/soak, отсутствие hidden energy.
- Core: без новых биологических механизмов; фиксация tuning, диагностика.
- Tests: long deterministic soak (fixed seed/ticks), population/resource
  stats, snapshot/replay, cross-subsystem invariants.
- Viewer: full ecosystem view, stats, selected plant/fungus/organism.
- Windows acceptance: runnable package, long-run stability, evidence.
- Risks: balance/tuning; performance/MCU; deterministic overflow behavior.

## 7. Viewer plan (per substage)

- 05-B: ambient diagnostics (day phase, temperature/humidity/precipitation),
  реальные Core-значения, без анимации.
- 05-C: plant cells/segments (цвет по stage/health), selected plant panel
  (species/stage/segments/health), plant count stats.
- 05-D: fruits/seeds как Items (цвета), новые растения, seed/fruit stats,
  germination events.
- 05-E: mycelium/colonies (overlay), mushrooms/spores, colony panel/stats.
- 05-F: полная экосистема, статистика, выбор объектов, детерминированный
  capture; реальные screenshots в `evidence/stage-05-*/`.
- Все данные — из публичного Core API; никаких Desktop-side правил/фикций.

## 8. Открытые решения (требуют согласования владельца)

1. **Snapshot v3**: подтвердить новый version (v2 не менять) и политику
   отклонения v2; либо согласовать иной механизм persistence.
2. **Занятость**: overlay vs расширение `CellType`; блокирует ли mycelium тела.
3. **Sensors**: расширять ли neural schema (64/14) для растений/грибов/среды
   или отложить (fruits/seeds доступны как Items уже сейчас).
4. **Eat plant tissue**: прямое поедание структуры vs создание Items-кусочков.
5. **Resource Items**: новые `ItemKind` (Fruit/Seed/Spore/Mushroom), какие
   Food/Material, и увеличение `kMaxItems` до 256.
6. **Споры**: Items vs determinистические события рассеивания.
7. **Environment**: глобальная derived модель vs per-cell climate; набор
   параметров и порогов (provisional).
8. **Конкуренция**: только space/overlay+environment vs простая fertility/
   nutrient model (последнее — вне scope, если не согласовано).
9. **Растения и грунт**: могут ли растения расти только в Empty (рекомендация)
   или также из Soil; как обрабатывать падение грунта на растения.
10. **Плоды/семена на клетке растения**: запрещать (рекомендация; только
    соседние свободные клетки) или разрешать специальную клетку.
11. **Capacity overflow**: no-op/потеря события vs замена старых сущностей
    (рекомендация — no-op + документация).
12. **Windows acceptance**: набор сценариев/скриншотов для каждого субэтапа.

## 9. Критерии приёмки Stage 05 (в целом)

1. Растения автономно растут, развиваются, производят плоды/семена и
   распространяются без скриптов.
2. Грибница растёт, образует колонии и распространяется спорами.
3. Частичное поедание и восстановление растений работают; нет hidden energy.
4. Плоды/семена/грибы доступны через существующие Item/Pickup/Drop/Eat/Decay.
5. Environment детерминированно влияет на рост; нет wall-clock/FPS влияния.
6. Все registries fixed-capacity; overflow детерминирован и документирован.
7. Snapshot (v3, если согласован) сохраняет полное состояние; replay
   детерминирован; v2/v1 политика документирована.
8. PC Viewer показывает реальные растения/грибы/ресурсы/среду; есть реальные
   screenshots и Windows Runtime acceptance для каждого субэтапа.
9. Core независим от Desktop/OS/filesystem; hot path без dynamic allocation.
10. Тесты, Clang, ASan/UBSan, MinGW, Windows package и `git diff --check`
    проходят (по мере реализации субэтапов).

## 10. Рекомендуемый следующий шаг

Согласовать открытые решения §8 (в первую очередь Snapshot v3 и occupancy
model), затем начать **05-B** с фиксации Environment и persistence foundation.
До согласования биологию не реализовывать.
