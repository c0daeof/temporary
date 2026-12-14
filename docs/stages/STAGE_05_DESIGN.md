# Stage 05 — Plants, Fungi and Environment (Architecture Freeze with Open Biological Decisions)

**Статус:** ARCHITECTURE FREEZE WITH OPEN BIOLOGICAL DECISIONS
(documentation-only). Архитектурные решения и явно перечисленные FROZEN
правила зафиксированы; часть биологических механик и tuning остаются
OPEN/PROPOSAL. Stage 05-B Phase 0, Phase 0.1 и Phase 0.2
(documentation-only specification sync) завершены. Независимый
документационный аудит этих фаз завершён успешно; критических противоречий
не обнаружено. Документационная подготовка перед реализацией завершена.
Документ не означает окончательное утверждение всех деталей Stage 05.
Stage 05-B Phase 1.1 принят и зафиксирован commit
`227927de51aed733c321db2489b7c497c473273f`. Phase 1.2.1 (Plant overlay,
registry, initial spawn, preflight and static Viewer) принята. Phase 1.2.2.1
(pure Environment derivation), 1.2.2.2 (Simulation query) и 1.2.2.3 (Viewer
panel) и Phase 1.2.2.4 (capture/evidence/documentation) приняты, включая
подтверждённую владельцем Windows Runtime проверку 1.2.2.4. Phase 1.2.3.1
(Flora update + Growth/Regeneration) принята. Phase 1.2.3.2 (Plant Eat +
Uniform counter) принята. Phase 1.2.3.3 (Plant Sensors) принята и проверена
владельцем, включая Windows Runtime; 599 Core tests и Windows package
подтверждены. Phase 1.2.4 (`Stage 05-B / Phase 1.2.4 — Snapshot v3`): implementation of
subphases 1.2.4.1–1.2.4.5 is complete; 1.2.4.6 finalization/audit evidence is
prepared and awaiting owner acceptance. Owner-accepted: 1.2.4.1, 1.2.4.2,
1.2.4.3 and 1.2.4.5 (Windows Runtime 1.2.4.5 owner-checked). Evidence and tests
for 1.2.4.4/1.2.4.4-T are present; a separate owner-acceptance record for them
was not found. Stage 05-B acceptance is not declared. No Phase 1.2 commit has
been created.

Контрольная точка: branch `main`, HEAD
`c39caee069882e0f6847419a4316281f23c627e3` (Stage 04.6 принят).

Документ фиксирует архитектурные решения Stage 05 и отдельно отмечает
FROZEN, OPEN и PROPOSAL статусы биологических механик и tuning.

## 0. Согласованные и окончательные решения

1. Сенсоры расширяются минимально: **только растения**, 80 входных каналов.
2. Организмы непосредственно поедают живую растительную ткань.
3. Плоды/семена/споры/грибы — Items; растения/грибница — отдельные структуры.
4. Snapshot v3 вводится при первом постоянном plant state; v2 не меняется и
   после перехода отклоняется.
5. Никаких фиктивных Snapshot-секций.
6. Первый вариант: ограниченный набор видов, базовые стадии, биомасса,
   съедобная ткань, размножение семенами.
7. Грибница — отдельный этап 05-D.
8. Network: 80/14, capacity 128 neurons/192 synapses; schema 3.
9. Occupancy: World overlay `uint16_t` per cell; CellType остаётся Empty/Soil.
10. Environment derived из `seed`/`tick`/tuning; без per-cell climate grid.

## 1. Аудит (кратко)

- `World`: `CellType {Empty=0, Soil=1}`; physics/stabilize знают terrain, Items,
  Bodies; overlay флоры отсутствует.
- `Item` (current Stage 04.6 runtime): 128 слотов, 1 предмет/клетку;
  v3 design — 256 слотов (см. §8.1.1); `ItemCategory {Food, Material}`,
  `ItemKind {TestFood, TestMaterial}`; ItemValue: quantity, unit_mass,
  unit_nutrition, freshness, decay_per_tick.
- `Simulation::tick`: preflight → Sense → Decide → validation → Move →
  Interaction → stabilize → Food Decay → Physiology → Death → Removal → counter.
- `Sensors` (current Stage 04.6 runtime): 8 направлений; 64 input channels
  исчерпаны; v3 design — 80 (см. §8.1.1).
- `Network`: default 64 input + 14 output = 78 neurons; 0 synapses; schema 2.
- `Simulation` **не хранит seed**; `Simulation::create` передаёт его в
  `World::create`; `tick` не имеет доступа к `SimulationSession::config_`.
- `build_default_network()` создаёт только Input/Output neurons без synapses;
  mutation/crossover в текущем Core отсутствуют.
- Snapshot v2 (historical): fixed sections, schema 2, Controller section
  136096 B (96/192); version-specific, see §8.1.1.
- RNG: только World generation/NeuralFactory; Simulation RNG state нет.

## 2. Network: schema 3 и лимиты

### 2.1 Окончательные размеры

```text
kNeuralInputChannels      = 80
kNeuralOutputChannels     = 14
kMaxNeuronsPerNetwork     = 128
kMaxSynapsesPerNetwork    = 192
default network           = 80 Input + 14 Output = 94 neurons
hidden spare              = 128 - 94 = 34 slots
```

- 34 hidden slots — технический запас, не реализованная эволюция топологии.
- `build_default_network()` по-прежнему создаёт только Input/Output neurons,
  без synapses. Никакие mutation/crossover/topology-evolution в этом дизайне
  не реализованы и не заявляются.
- Synapse capacity 192 **остаётся без изменений**: это технический лимит
  текущего fixed-capacity registry, а не подтверждённая биологическая
  константа. Увеличение числа нейронов не требует увеличения synapse capacity
  для первой версии; 192 достаточно для будущих сетей и сохраняет размер
  Snapshot/памяти. Пересмотр — отдельное измеренное решение.

### 2.2 Schema compatibility (независимые counts)

| Schema | Inputs | Outputs | Использование |
|---|---:|---:|---|
| 1 | 40 | 9 | legacy/historical, не используется контроллером Stage 05 |
| 2 | 64 | 14 | Stage 04; историческая, после v3 не используется |
| 3 | 80 | 14 | Stage 05 |

- Channel counts **должны быть schema-specific constants**, а не текущая
  глобальная `kNeuralInputChannels`. Изменение глобальной константы до 80 не
  должно менять историческое значение schema 2 (64/14).
- `Network::input_channel_count(schema)` / `output_channel_count(schema)`:
  `1→40/9`, `2→64/14`, `3→80/14`, иначе 0.
- `NeuralInputs`: `std::array<NeuralValue, 80>`; `Sensors` остаётся прежним плюс
  plant-поля.
- `NeuralController::state_hash`: `kControllerHashSchemaVersion = 3`.
- `Network::validate`/`valid_channel` поддерживают schema 3; active use — только
  schema 3. Schema1/2 сохранены исторически для старых тестов/форматов, но
  Snapshot v2 после перехода отклоняется.

### 2.3 Controller memory / Snapshot v3 controller section

Фактические размеры: `Neuron = 12 B`, `Synapse = 16 B`, 32 controller slots.

```text
controller slot = 1 + 4 + 4 + 2 + 2 + 8 + 4 + 4
                + 128*12 + 192*16
                = 29 + 1536 + 3072 = 4637 B
controller section = 32 * 4637 = 148384 B
historical v2 (96 neurons; current runtime still 96) = 32 * 4253 = 136096 B
increase = 148384 - 136096 = 12288 B
```

- Snapshot v3 Controller section: **148384 B**.
- In-memory Controller/Network растёт на те же ~12 KB (fixed arrays; без
  dynamic allocation в hot path).
- Default network занимает 94 из 128 neuron slots; остальные 34 — canonical
  empty neurons (generation history сохраняется, payload canonical).

## 3. Plant biomass, tissue и direct eating

### 3.1 Модель без отдельного plant.health

Для 05-B **не храним отдельное `plant.health`**: у него нет самостоятельной
биологической функции. Жизнеспособность определяется наличием обязательных
структурных сегментов и биомассой.

- `Plant` хранит: `state`, `generation`, `species`, `flags`, `age_ticks`,
  `biomass_milli`, `max_biomass_milli`, `segment_count`, `segments[8]`.
- `PlantSegment` хранит: `cell_index u32`, `kind u8`, `flags u8`,
  `remaining_tissue_milli u16`. `x = cell_index % world_width`,
  `y = cell_index / world_width`; `world_width>0`, `cell_index<cell_count`,
  `cell_count = width*height` (overflow-checked).
- Segment kinds:
  - **Root** (`0`): обязательный структурный, несъедобный, ткань 0;
  - **Stem** (`1`): обязательный структурный **и** съедобный;
  - **Leaf** (`2`): съедобный, необязательный.
- Диапазоны: `max_segment_tissue_milli ∈ 1..65535`;
  `remaining_tissue_milli ∈ 0..max_segment_tissue_milli` (для Stem/Leaf >0);
  `0 <= biomass_milli <= max_biomass_milli <= kMaxPhysiologyMilli`;
  Root tissue = 0; `Σ remaining_tissue <= biomass`.
- Инвариант: Root tissue = 0; Stem/Leaf tissue > 0 для живого сегмента (0 →
  сегмент удаляется).
- `plant_edible`/Eat используют `available = min(plant.biomass,
  segment.remaining_tissue)`. Отдельного segment.health нет.

### 3.1.1 FROZEN species, bite and thresholds (Phase 0.1)

Утверждённые значения Stage 05-B:

| Параметр | Species A | Species B |
|---|---:|---:|
| `max_biomass_milli` | 24000 | 63000 |
| `max_segment_tissue_milli` | 6000 | 9000 |
| `nutrition_per_1000_biomass_milli` | 2500 | 2000 |
| `growth_rate_milli` | 8 | 4 |
| `regen_rate_milli` | 40 | 20 |
| initial biomass | 12000 | 27000 |
| initial structure | 1 Root + 1 Stem + 1 Leaf | 1 Root + 1 Stem + 2 Leaf |

Suitability thresholds:

| Threshold | Value | Storage |
|---|---:|---|
| temperature minimum | 14000 | compile-time Core constant |
| temperature maximum | 22000 | compile-time Core constant |
| humidity minimum | 450 | compile-time Core constant |

Temperature range считается включительно (`14000..22000`), humidity —
`humidity >= 450`. Thresholds не являются `EnvironmentTuning`, не
сериализуются в Snapshot и не являются runtime/Snapshot fields.

Общие FROZEN-решения:

- Species count = 2; значения A/B выше не менять без отдельного решения.
- `kPlantBiteBiomassMilli = 250`. Bite500 остаётся только sensitivity-run,
  не рабочим значением.
- Initial biomass равна сумме ткани начальных сегментов; Root tissue = 0.
- Максимум 8 active segments включая Root; максимум тканесодержащих
  сегментов — 7.
- Temperature suitability: `14000..22000` включительно.
- Humidity suitability: `>= 450`.
- Suitability thresholds — compile-time константы Core; не
  `EnvironmentTuning`, не Snapshot fields и не входят в Snapshot state как
  runtime-поля.

### 3.2 Eat formula (окончательная)

```text
available = min(plant.biomass, segment.remaining_tissue)
bite      = min(kPlantBiteBiomassMilli, available)
plant.biomass            -= bite
segment.remaining_tissue -= bite
nutrition = milli_mul_div(bite, species.nutrition_per_1000_biomass, 1000)
organism.energy = clamp(organism.energy + nutrition, 0, max_energy)
```

- Всё integer-only; `kPlantBiteBiomassMilli = 250` (FROZEN).
- Bite500 — только sensitivity-run, не рабочее значение.
- Если `bite == 0` — no-op без action cost (basal всё равно).
- Item из съеденной ткани не создаётся; питание только через Eat.
- **Seed/Spore не участвуют** в этом пути (Material, несъедобны).

### 3.2.1 Uniform plant target list (FROZEN, Phase 0.2)

- Target list строится только для растения, находящегося в выбранной
  `probe-cell`. Сегменты других растений мира в него не входят.
- В список входят только активные съедобные Stem/Leaf выбранного растения;
  Root не съедобен.
- Порядок списка — текущий Compact-порядок сегментов выбранного растения.
- Если в `probe-cell` нет растения или у него нет edible-сегментов, список
  пуст и растительная цель не выбирается.
- Для непустого списка:
  `target_index = (u64(counter_before_increment) + organism_registry_slot) %
  edible_count`.
  Используется pre-increment counter; расширенный тип предотвращает
  переполнение до modulo.
- Счётчик увеличивается ровно один раз за каждую обработанную
  `ActionKind::Eat`, независимо от результата: успешный Item-food, успешный
  Plant Eat, частичное действие, no-op, отсутствие Item-food и пустой
  растительный список.
- При успешном Item-food растительная цель не выбирается, но counter всё
  равно увеличивается.
- Move/Pickup/Drop/Rest counter не увеличивают.
- Counter — `u32`, increment modulo `2^32`; при `0xFFFFFFFF` следующий
  counter равен `0`. Удаление организма уничтожает counter; новый организм в
  повторно использованном Registry slot начинает с `0`.

### 3.3 Сегменты, смерть, регенерация

FROZEN:

- Leaf при `remaining_tissue == 0` удаляется.
- Stem при `remaining_tissue == 0` удаляется (разрушен).
- Root не удаляется поеданием и не регенерируется.
- Растение живо, если есть **≥1 Root и ≥1 Stem**. Иначе — dead.
- Dead: все сегменты/ссылки очищаются в Flora update (после interactions),
  occupancy освобождается; Item из остатков в 05-B не создаётся.
- Regeneration возможна только для живого растения (Root+Stem) при подходящей
  Environment; Root не регенерируется.
- Новые сегменты могут занимать только соседнюю Empty cell.
- Удаление Leaf/Stem с tissue=0 выполняется до дальнейшей обработки Flora
  согласно утверждённому tick order (§5.4, §9).
- Отдельного `plant.health` нет; biomass/tissue bounds — §3.1, §8.7.

**FROZEN Growth/Regeneration contract** (полные правила:
`STAGE_05_B_4_4_4_BIOLOGICAL_CONTRACT.md` §5A):

- Growth и Regeneration взаимоисключающие.
- Любой повреждённый Stem/Leaf блокирует Growth, независимо от возможности
  восстановления.
- Regeneration выбирается при наличии повреждения; порядок: повреждённые Stem
  по возрастанию Compact index, затем повреждённые Leaf.
- Восстановление последовательное; частично восстановленный сегмент
  сохраняет приоритет; остаток `regen_rate` сгорает и не переносится.
- Regeneration увеличивает tissue и biomass на одну и ту же величину из
  внешнего Environment intake; Growth reserve не используется.
- После полного восстановления Growth в том же Flora tick не запускается;
  Growth возможен на следующем подходящем Flora tick.
- `biomass==max_biomass` при повреждённых Stem/Leaf — допустимое состояние;
  regeneration может быть заблокирована нулевым biomass headroom.
- Growth: внешний intake, reserve, не более одного полного сегмента за tick;
  частичные сегменты запрещены; Stem создаётся при `stem_count<2 &&
  leaf_count>=2`, иначе Leaf.
- При отсутствии свободной adjacent cell reserve сохраняется; Growth
  повторяется на следующем подходящем tick.

Ссылки: §3.1, §5.4, §8.3.4, §8.7, §9, §14.

### 3.4 Конфликты и порядок

- Target: probe-клетка `MoveDir`; приоритет ground Food Item → carried food →
  plant segment. Plant target list ограничен только растением в `probe-cell`;
  сегменты других растений не выбираются.
- Organisms обрабатываются ascending slot; состояние применяется немедленно;
  первый успешный ест, последующие видят уменьшенные biomass/tissue.
- Перед каждым Eat ссылка overlay → сегмент пере-разрешается; если сегмент уже
  удалён/растение мертво — no-op.
- Двойного потребления нет; результат детерминирован ascending-slot first-wins.
- Смерть растения не очищает overlay посреди interaction-фазы; overlay
  очищается в Flora update, но Edible=0 сразу после истощения.

### 3.5 Initial plant placement (FROZEN, Phase 0)

Правило одинаково для Species A и B; различается только последовательность
типов начальных сегментов.

1. Root ставится в переданную стартовую клетку. Стартовая клетка должна быть
   допустимой свободной клеткой по тем же правилам (базовая Empty, без Body,
   ground Item, Plant и Mycelium); иначе spawn завершается отказом.
2. Остальные начальные сегменты создаются последовательно в порядке
   утверждённой структуры вида:
   - A: Root, Stem, Leaf;
   - B: Root, Stem, Leaf, Leaf.
3. Для каждого нового сегмента строится объединённое 8-соседство всех уже
   размещённых сегментов.
4. Кандидаты дедуплицируются.
5. Кандидаты сортируются по возрастанию `cell_index`
   (`cell_index = y*world_width + x`, `world_width>0`).
6. Выбирается первая допустимая свободная клетка: базовая Empty, без Body,
   без ground Item, без Plant и без Mycelium.
7. Если размещение невозможно, spawn завершается отказом без частично
   зарегистрированного растения и без утечки occupancy.
8. RNG не используется.
9. Начальные Stem/Leaf имеют полную ткань
   (`species.max_segment_tissue_milli`).
10. Начальная biomass равна сумме ткани всех начальных сегментов; Root
    добавляет 0.
11. Начальный reserve равен нулю.

Правило согласовано с §5: occupancy меняется немедленно, overlay refs
создаются после успешного размещения, а неуспешный spawn не оставляет
частичных ссылок.

## 4. Plant sensors (точные формулы)

Добавляются только plant-каналы; mycelium-каналы в 05-B **не добавляются**
(взаимодействия с грибами идут через Mushroom/Spore Items; прямое поедание
мицелия не планируется).

### 4.1 Sensors fields

```cpp
std::array<std::uint8_t, 8> plant_present; // 0/1
std::array<std::uint8_t, 8> plant_edible;  // 0..255
```

- `plant_present[dir] = 1`, если в probe-клетке живой plant segment, независимо
  от съедобности; иначе 0.
- `available = min(plant.biomass, segment.remaining_tissue)`.
- `plant_edible[dir]` (Sensors, uint8 0..255):
```cpp
if (!plant_alive || !segment_edible || available == 0 ||
    max_available == 0) {
    plant_edible = 0;
} else {
    uint64_t num = (uint64_t)available * 255ULL +
                   (uint64_t)max_available / 2ULL;
    uint64_t val = num / (uint64_t)max_available;
    plant_edible = (uint8_t)(val > 255ULL ? 255ULL : val);
}
```
- `max_available = species.max_segment_tissue_milli`; `max_available == 0`
  проверяется **до** деления и даёт 0.
- Все промежуточные умножения/сложения (`available*255`,
  `edible*256`) — `uint64_t`; результат клампится.
- Отсутствие/мёртвое растение, Root/неedible, `tissue==0`, `biomass==0` →
  `plant_present` независимо (1 если живой segment есть), `plant_edible=0`.

### 4.2 Neural encoding

- Schema3 channels: **64–71 = plant_present**, **72–79 = plant_edible**.
- `present`: `0→0`, `1→256`.
- `edible` Q8.8 (0..256) с uint64-промежутком:
```cpp
uint64_t q = (uint64_t)plant_edible * 256ULL + 127ULL;
q /= 255ULL;
neural_value = (NeuralValue)(q > 256ULL ? 256ULL : q);
```
- Округление: +127 (round-to-nearest) для 0..255→0..256; clamp 256.
- Направление/относительное положение — индекс канала (существующий порядок
  `kSensorDirections`); отдельный канал не нужен.
- Стоимость: 8 O(1) lookup по overlay ref → segment; без аллокаций.
- `Sensors` остаётся read-only; `gather_sensors` получает Flora-overload;
  существующий overload без Flora сохраняется (пустая флора).

## 5. Occupancy overlay (финальная спецификация)

`CellType` остаётся `Empty/Soil`. World получает отдельный **overlay**:
`std::vector<std::uint16_t>` размером `cell_count` (2 B/cell; max 2 MiB при
1M клеток; PC-only, не MCU hot path). Overlay — derived cache, **не
сериализуется**.

### 5.1 Reference layout (uint16)

```text
0xFFFF                 = empty cell
0x0000..0x00FF (256)   = plant ref:    plant_slot*8  + segment_index (0..7)
0x0100..0x02FF (512)   = fungus ref:   0x0100 + colony_slot*16 + segment (0..15)
0x0300..0xFFFE         = reserved/invalid
```

- Plant: 32 slots × 8 segments; fungus: 32 × 16 (future).
- `0xFFFF` — явный sentinel пустой клетки; 0x0000 — валидный plant ref.

#### Lifecycle (обязательный контракт)

- **Registry — единственный источник истины.** Overlay — только derived cache
  и **не является долговременным Entity ID**.
- **Lookup:** для любого ref сначала проверяется Active Registry slot,
  существование сегмента, допустимость ref-диапазона и совпадение
  `segment.cell_index` с клеткой (`cell_index = y*width+x`). Любое несоответствие → ref трактуется как пустой/ошибка,
  никогда не используется как идентичность.
- **Удаление сегмента:** tissue=0 немедленно делает сегмент недоступным для
  Eat; удаление сегмента из Registry и очистка его overlay ref выполняются в
  Flora/Fungi update. До этого ref остаётся, но lookup проверяет сегмент и
  считает его недоступным.
- **Удаление объекта:** все overlay refs всех его сегментов очищаются **до**
  перевода Registry slot в Free. Free slot с refs запрещён.
- **Reuse slot:** допускается только после полной очистки refs; новый объект
  получает только Free slot.
- **Rebuild:** полностью формирует overlay из Active registries (ascending
  slot/segment), не восстанавливая объекты из старых overlay refs. Snapshot
  restore строит новый overlay из PLANTS/[FUNGI].
- **Invalid refs:** duplicate/out-of-bounds/overlap/ref на Free slot/ref на
  несуществующий сегмент → детерминированная ошибка (`InvalidFlora`), без
  частичного принятия.
- **Generation safety:** overlay ref не хранит generation; сравнение двух
  `uint16` само по себе **не обнаруживает** stale generation. Безопасность
  следует только из lifecycle: refs не переживают удаление/rebuild, все refs
  очищаются до Free/reuse, а preflight rebuild/compare является
  defense-in-depth, а не доказательством generation.
- Альтернатива, если lifecycle не может быть гарантирован: 32-bit cell
  (`type:2, slot:5, generation:16, segment:7`, 2 bits reserved) = 4 B/cell
  (4 MiB max). Не рекомендуется: uint16+lifecycle достаточно и экономнее.

### 5.2 Rebuild и invariants (preflight/restore)

Rebuild: ascending Active plants/fungi slots, ascending segment index; записать
ref; duplicate cell/ref → invalid. Проверки:
- every ref in valid range or `0xFFFF`;
- referenced slot Active, сегмент существует, `cell_index < cell_count`, а
  клетка overlay равна `cell_index` (x=cell_index%width, y=cell_index/width);
- каждый Active segment встречается ровно один раз;
- duplicate/out-of-bounds cell_index/overlay ref → invalid;
- Plant refs: базовая клетка `Empty`; нет body/ground Item на клетке;
- Plant и Mycelium не делят клетку (первая версия);
- Mycelium refs не влияют на физику;
- Snapshot restore отвергает duplicate segments/out-of-bounds cell_index/
  Plant-on-Soil; world_width>0 проверяется до вычисления x/y.

### 5.3 Физические правила (окончательные)

| | Empty | Soil | Plant | Mycelium |
|---|---|---|---|---|
| Plant placement | да | **нет** | нет | нет |
| Mycelium placement | да | да (overlay) | нет | нет |
| Body move/place | да | нет | **блокирует** | **не блокирует** |
| Ground Item | да | нет | **запрещено** | разрешено |
| Falling Soil | падает | — | **блокирует** (опора) | **не блокирует**, не опора |

- Plant размещается только в базовой Empty-клетке.
- Mycelium никогда не является физической опорой и не блокирует тела/Items/
  soil.
- При смерти/удалении Plant overlay refs снимаются; клетка снова Empty;
  следующий существующий `stabilize` детерминированно решает падение грунта.

### 5.4 Segment deletion / overlay / stabilize ordering

Точный порядок в одном `Simulation::tick()`:

1. **Interaction (Eat):** `biomass -= bite`, `remaining_tissue -= bite`
   немедленно; `tissue=0` немедленно делает сегмент недоступным следующему
   Eat. Registry/overlay пока не меняются (plant продолжает физически
   занимать клетку).
2. **Existing deferred stabilize** (после Move/Interaction): только для
   изменений ground occupancy от Items/Bodies; plant tissue reduction сама по
   себе физику не меняет.
3. **Food Decay:** только Food Items.
4. **Flora update:**
   - удаление сегментов с `tissue=0` из Registry;
   - определение Plant death **после** обновления структурных сегментов
     (жив, если есть ≥1 Root и ≥1 Stem);
   - очистка всех overlay refs умерших/удалённых сегментов;
   - рост/регенерация/seed germination, новые сегменты/объекты;
   - очистка refs завершается **до** перевода Plant slot в Free.
5. **Stabilize (если flora occupancy changed):** один существующий
   `World::stabilize()` после overlay update и до Physiology. Он обрабатывает
   освобождённые Plant-клетки (падение Soil) и гарантирует World invariants;
   body/Items на Plant-клетках невозможны по validation/growth rules.
6. **Physiology → Death marking → Removal → counter.**

- Во время Interaction plant death ещё не удаляет overlay; Edible=0 сразу.
- После Flora update никакие удалённые сегменты/объекты не имеют refs.
- New plant segments создаются только в Empty-клетках без Bodies/Items, поэтому
  добавление refs не нарушает физику; удаление refs может потребовать
  stabilize (пункт 5).
- Slot reuse внутри Flora update допускается только после очистки refs.

### 5.5 World API contract (overlay-aware)

World stores overlay internally (`uint16_t` per cell); Flora registries живут в
Simulation. Добавляются read-only/mutating overlay методы; все mutating
проверяют preconditions до записи и при отказе не меняют World.

| Метод | Overlay/Plant/Mycelium поведение |
|---|---|
| `create` | overlay инициализируется `0xFFFF` (None) |
| `width/height/cell_count/in_bounds/try_index/index_of/coords_of` | overlay не участвует |
| `cell(x,y)` | возвращает только базовый `CellType` (Empty/Soil); overlay отдельно |
| `is_empty(x,y)` | только базовый terrain Empty; overlay отдельно (историческая семантика) |
| `is_solid(x,y)` | только Soil/OOB; Plant/Mycelium не считаются Soil |
| `dig(x,y)` | разрешён только для Soil; Plant не бывает на Soil; Mycelium overlay не блокирует и сохраняется |
| `move_soil(from,to)` | source Soil; target базовый Empty и **не Plant**; body/Item checks; Mycelium в target разрешён; overlay не меняется; при отказе без мутаций |
| `stabilize()` | использует `unstable`/`blocks_soil`; Plant блокирует Soil, Mycelium — нет; Soil никогда не перемещается в Plant; overlay не меняется |
| `start_cave` | overlay не участвует |
| `body_capacity/body_count/body/body_at` | overlay не участвует |
| `can_place_body(b, ignore)` | каждая клетка должна быть базовый Empty, без ground Item, без **Plant**; Mycelium не блокирует; bodies не пересекаются |
| `add_body(b,out)` | preconditions = `can_place_body`; Plant блокирует |
| `move_body(id,x,y)` | preconditions = adjacent + `can_place_body(candidate,id)`; Plant блокирует; **внутренний `stabilize()` сохраняется** |
| `remove_body/remove_body_deferred` | overlay не меняется; существующая stabilize semantics сохраняется |
| `item_capacity/item_count/item/item_id_at_slot/item_at/item_is_carried/item_registry_is_pristine` | overlay не участвует |
| `can_place_item(x,y)` | базовый Empty, без body, без ground Item, без **Plant**; Mycelium не блокирует |
| `add_item(value,x,y,out)` | preconditions = `can_place_item`; Plant блокирует; Mycelium разрешён |
| `place_item(id,x,y)` | preconditions = `can_place_item`; Plant блокирует; Mycelium разрешён |
| `set_item_carried/update_item/remove_item/remove_item_deferred` | overlay не участвует (stabilize semantics существующие) |
| `state_hash()` | включает overlay refs в фиксированном cell order (derived/rebuild before hash) |
| **new** `flora_type(x,y)` | read-only: None/Plant/Mycelium (out-of-bounds = None/error) |
| **new** `flora_ref(x,y)` | read-only: uint16 ref или `0xFFFF` |
| **new** `set_flora_ref(x,y,ref)` | validate range/type; Plant только base Empty, не Mycelium/Plant; Mycelium Empty/Soil; reject duplicate/overlap; no partial |
| **new** `clear_flora_ref(x,y)` | очищает ref; idempotent; no partial |

- `blocks_soil` (private) returns true for Plant overlay; Mycelium ignored.
- `unstable` (private): below uses `blocks_soil`; above/left/right «empty»
  трактуется как базовый Empty **и не Plant** (Plant — занятая клетка для
  поддержки/overhang); Mycelium не влияет.
- Overlay ref cleanup/rebuild/lifecycle — §5.1/§5.2; Plant cell cannot be
  overwritten обычными World API; только `clear_flora_ref` после корректного
  удаления сегмента/растения.
- Precondition failures → `Status::error`/`false`, World unchanged; никаких
  частичных мутаций.
- Private helpers: `body_at_internal`/`bodies_overlap`/`find_slot`/
  `find_item_slot` overlay не читают; `remove_body_impl`/`remove_item_impl`
  overlay не меняют (stabilize по существующему флагу); `blocks_soil`/`unstable`
  ведут себя как описано выше. `state_hash` включает overlay в фиксированном
  cell order.

## 6. Seed и Environment

### 6.1 Seed внутри Simulation

Подтверждено: `Simulation::create` передаёт `config.seed` в `World::create`, но
`Simulation` его не хранит; `tick` не имеет доступа к `SimulationSession::config_`.

Окончательное решение: добавить `std::uint64_t seed_` в `Simulation`, задавать
его в `create(config, tuning, out)` и при Snapshot v3 restore; `tick` использует
`seed_`. `seed_` входит в `Simulation::state_hash` (v3) и в session hash через
существующий config.seed. Config-файлы не меняются (seed уже есть).

### 6.2 Environment

```text
Environment = f(seed_, tick_count_, EnvironmentTuning)
```

- Детерминированная derived model; **не сохраняется** в Snapshot v3; не имеет
  wall-clock/runtime RNG/per-cell climate grid.
- `Environment` fields: `day_phase u16` (0..999), `temperature_milli i32`
  (milli-°C), `humidity_milli i32` (0..1000), `precipitation_milli u16`
  (0..1000). Integer triangle/periodic functions + stateless event hash
  (§8.8) для осадков; без FP.
- `EnvironmentTuning` (`day_cycle_ticks=6000`,
  `temperature_base_milli=18000`, `temperature_amplitude_milli=5000`,
  `humidity_base_milli=550`, `humidity_amplitude_milli=150`,
  `precipitation_period_ticks=9000`, `precipitation_intensity_milli=300`);
  эти amplitudes/periods/intensity остаются tuning, thresholds — нет.
- **FROZEN suitability thresholds** (compile-time Core constants):
  temperature `14000..22000` включительно, humidity `>=450`. Они не входят в
  `EnvironmentTuning`, не сериализуются в Snapshot и не являются runtime
  tuning; Snapshot v3 и state hash не содержат отдельных threshold fields.
- Suitability определяется из derived temperature/humidity; при unsuitable
  Environment Growth и Regeneration не выполняются.
- Output ranges: `day_phase 0..999`, `temperature_milli
  −1,000,000..1,000,000`, `humidity_milli 0..1000`,
  `precipitation_milli 0..1000`.
- **Cycle:** `cycle = EnvironmentTuning.day_cycle_ticks`; один и тот же
  cycle используется для temperature и humidity. `tick_count_` начинается с 0.
  `p = tick_count_ % cycle`; `half = cycle/2`; при `cycle==1` `delta=0`;
  иначе `p<=half` → `delta=-amp+(2*amp*p)/half`, `p>half` →
  `delta=amp-(2*amp*(p-half))/(cycle-half)`. Деление целочисленное
  (truncation; числители неотрицательны). `v = (int64)base + delta`, затем
  clamp в output range. При tick=0: `p=0`, `cycle=1` → `delta=0`,
  `cycle>1` → `delta=-amp`; `cycle=2` даёт `-amp,+amp`; `cycle=3` даёт
  `-amp,+amp,0`; нечётные циклы используют ту же формулу.
- Humidity base/amp валидируются 0..1000, но `base+amp` может быть >1000 —
  итог clamp-ится. Temperature base/amp ≤1,000,000 по модулю; итог clamp-ится.
- **Precipitation:** `period=precipitation_period_ticks≥1`;
  `phase=tick_count_ % period`. При `phase!=0` `precipitation_milli=0`. При
  `phase==0` — один event hash (domain `PREP`, §8.8), `draw = hash & 0xFF`,
  `base=precipitation_intensity_milli`; `derived_intensity = clamp((base *
  (128+draw)) / 256, 0, 1000)` в `u64`. `period=1` → событие каждый tick;
  `tick=0` всегда phase0; `tick=period-1` →0; `tick=period` →phase0.
  Детали — §8.7/§8.8.
- `EnvironmentTuning` и `FloraTuning` сохраняются в Snapshot v3 (секция
  SIMULATION) и входят в state hash; Environment state — производное.
- Влияние на биологию — через plant/fungus growth/regen rates и FROZEN
  suitability thresholds. Suitability thresholds не tuning; day-cycle и
  precipitation amplitudes/periods/intensity остаются tuning для будущих
  этапов.

## 7. ItemKind: категории, decay, eat, germination

| Kind | Category | Nutrition | Freshness | decay_per_tick | Eat | Food Decay | Germination/Spread |
|---|---|---|---|---|---|---|---|
| Fruit | Food | >0 | 0..1000 | обычная Food Decay | да | да | нет |
| Mushroom | Food | >0 | 0..1000 | обычная Food Decay | да | да | нет |
| Seed | Material | 0 | viability 0..1000 | per-item viability loss/tick 0..1000 (creation default = FloraTuning) | **нет** | **нет** | отдельное событие Flora phase |
| Spore | Material | 0 | viability 0..1000 | per-item viability loss/tick 0..1000 (creation default = FungiTuning) | **нет** | **нет** | отдельное событие Fungi phase (05-D) |

Семантика Seed/Spore (окончательная):

- `freshness` = текущая viability (0..1000), не питательность и не
  универсальный таймер; `decay_per_tick` = **эффективная** потеря viability за
  один biological tick для данного Item.
- **Единственный runtime source эффективной потери viability — само поле
  `ItemValue.decay_per_tick`.** Глобальные `FloraTuning.seed_viability_loss_
  per_tick_milli` / `FungiTuning.spore_viability_loss_per_tick_milli` —
  только **creation default**: при создании Seed/Spore в `decay_per_tick`
  записывается текущее global-значение (0..1000). После создания runtime
  использует per-item значение; global tuning его больше не переопределяет.
- Snapshot v3 хранит `decay_per_tick` как обычное ItemValue-поле; restore
  проверяет только диапазон 0..1000 и валидность kind/category, но **не
  требует равенства** текущему tuning. Значение может отличаться от tuning
  (например, Item создан при другом tuning); это допустимо и сохраняется.
  Ненулевое значение не может появиться «само»; оно задаётся при создании или
  валидным Snapshot-состоянием.
- Viability обновляется **только** в соответствующей Flora (Seed) или Fungi
  (Spore) phase: `freshness -= decay_per_tick` (clamp 0). Food Decay к
  Seed/Spore не применяется.
- Germination/spread — **отдельное** событие Flora/Fungi phase, определяемое
  global `FloraTuning`/`FungiTuning` и Environment, а не `decay_per_tick`.
  `decay_per_tick` уменьшает viability; germination probability/event
  вычисляется отдельно по §8.8 (`SEED`/`SPOR`; spread — `SPRD`).
  Ненулевое `decay_per_tick` не задаёт расписание прорастания.
- Viability уменьшается только у ground Item (не carried) и только при
  выполнении условий среды/клетки; carried Items сохраняют viability
  (транспортировка организмом). Правило детерминировано.
- Порядок в phase: ascending ItemId; сначала применить потерю viability, затем
  отдельную germination/spread попытку по контракту §8.8:
  Seed — domain `SEED`, entity = ItemId, `cell_index` = текущая клетка,
  `event_index=0`; Spore — domain `SPOR`, те же поля; `p =
  seed_germination_rate_q8` / `spore_germination_rate_q8`. Событие:
  `p=0` → false, `p=256` → true, иначе `draw=(hash & 0xFF) < p`.
  Одинаковые seed/tick/entity/cell/config дают одинаковый результат.
- Если viability становится 0: germination/spread невозможны; Item становится
  инертным и **удаляется** в той же phase (документированная потеря), plant/
  fungus не создаётся. Item не остаётся бесконечным мусором.
- Успешное germination/spread: Item удаляется, создаётся plant/fungus в
  допустимой клетке; при неудаче Item остаётся (если viability >0).
- `item_value_is_valid`: TestMaterial strict (freshness=1000, decay=0);
  Seed/Spore Material допускают freshness/decay 0..1000, nutrition=0.
- `is_food` остаётся `category==Food && quantity>0`: Fruit/Mushroom edible,
  Seed/Spore — нет.
- Seed/Spore переносимы через Inventory/Pickup/Drop.
- ItemValue layout **не меняется** (никаких новых полей); семантика
  freshness/decay для Seed/Spore документирована выше.

## 8. Snapshot v3

### 8.1 Политика версий

- v2 binary layout **не меняется**.
- После введения v3 reader принимает только v3; v2 отклоняется
  (`UnsupportedVersion`); v2→v3 migration отсутствует; v1 не поддерживается.
- v3 вводится в 05-B при первом постоянном plant state.
- Overlay и Environment **вычисляются**, не сериализуются.
- `FloraTuning` и `EnvironmentTuning` сохраняются (в SIMULATION) и входят в
  hash.
- Controller section v3: 128 neurons / 192 synapses (148384 B); v2 historical:
  96 neurons / 192 synapses (136096 B).

### 8.1.1 Version-specific constants and runtime limits

Snapshot format sizes are **version-specific** and must not be computed from
current runtime limits. The three concepts are separate:

1. historical Snapshot v2 layout;
2. designed Snapshot v3 layout;
3. current Core runtime limits (Phase 1.1 runtime capacities).

| Constant | Snapshot v2 historical | Snapshot v3 design | Current Core runtime |
|---|---:|---:|---:|
| Item slots | **128** | **256** | **256** (`kMaxItems`) |
| Item record size | 38 B | 38 B | 38 B |
| ITEMS section | **4868 B** (`4+128*38`) | **9732 B** (`4+256*38`) | v2 = 4868 B |
| Neurons per network | **96** | **128** | **128** (`kMaxNeuronsPerNetwork`) |
| Synapses per network | 192 | 192 | 192 |
| Controller slot | **4253 B** (`29+96*12+192*16`) | **4637 B** (`29+128*12+192*16`) | v2 = 4253 B |
| CONTROLLER section | **136096 B** (`32*4253`) | **148384 B** (`32*4637`) | v2 = 136096 B |
| Organism record | **87 B** | **91 B** (counter at +87) | v2 = 87 B |
| SIMULATION section | **2880 B** | **3104 B** (`192+32*91`) | v2 = 2880 B |
| Input channels | 64 | 80 | 80 |
| Output channels | 14 | 14 | 14 |

Arithmetic checks:

```text
v2 ITEMS      = 4 + 128*38 = 4 + 4864 = 4868
v3 ITEMS      = 4 + 256*38 = 4 + 9728 = 9732
v2 controller = 29 + 96*12 + 192*16 = 29+1152+3072 = 4253
v3 controller = 29 + 128*12 + 192*16 = 29+1536+3072 = 4637
v2 section    = 32*4253 = 136096
v3 section    = 32*4637 = 148384
v2 SIMULATION = 8 + 21*4 + 4 + 32*87 = 2880
v3 SIMULATION = 192 + 32*91 = 3104
```

Rules:

- v2 serializer/parser must use **v2-specific constants** (128 items, 96
  neurons, 4868/136096 sections), never current runtime or v3 constants.
- v3 serializer/parser must use **v3-specific constants** (256 items, 128
  neurons, 9732/148384 sections).
- Do not use one global runtime constant for both format versions.
- After v3 is introduced, v2 is rejected; there is no v2→v3 migration and no
  reinterpretation of v2 through new runtime structures.
- The v3 values describe the future format; they do not authorize changing
  current runtime limits in this stage.

> **Implementation note (not part of the frozen Snapshot layout):** current Core
> runtime already uses `kMaxItems=256`, `kMaxNeuronsPerNetwork=128`,
> `kMaxSynapsesPerNetwork=192` and schema 3 with 80 inputs / 14 outputs. These
> are runtime capacities, not a change to historical Snapshot v2 binary layout.
> v2 serialization remains historical (128 Items, 96 neurons, schema2), while
> the designed v3 layout uses 256 Items, 128 neurons and schema3. Snapshot v3 is
> not implemented in this phase. Plant occupancy integration from Phase 1.2.1 is
> already present; no separate implementation note is required.

### 8.2 Header, directory, footer (точные offsets)

Little-endian; все поля packed, без неявного padding. Header **128 B**.

| Offset | Size | Field | Type / значение |
|---:|---:|---|---|
| 0 | 4 | `magic` | u32 = `0x3353574E` ("NWS3") |
| 4 | 2 | `format_version` | u16 = 3 |
| 6 | 2 | `header_size` | u16 = 128 |
| 8 | 4 | `flags` | u32 = 0 |
| 12 | 8 | `total_size` | u64 |
| 20 | 2 | `section_count` | u16 (5 или 6) |
| 22 | 2 | `reserved0` | u16 = 0 |
| 24 | 8 | `directory_offset` | u64 = 128 |
| 32 | 8 | `directory_size` | u64 = section_count × 28 |
| 40 | 4 | `input_schema_version` | u32 = 3 |
| 44 | 4 | `output_schema_version` | u32 = 3 |
| 48 | 2 | `factory_kind` | u16 = 0 |
| 50 | 1 | `log_level` | u8 0..4 |
| 51 | 1 | `reserved1` | u8 = 0 |
| 52 | 8 | `factory_seed` | u64 |
| 60 | 8 | `config_seed` | u64 |
| 68 | 8 | `tick_count` | u64 |
| 76 | 8 | `simulation_hash` | u64 |
| 84 | 8 | `controller_hash` | u64 |
| 92 | 8 | `state_hash` | u64 |
| 100 | 4 | `world_width` | u32 |
| 104 | 4 | `world_height` | u32 |
| 108 | 4 | `cell_count` | u32 |
| 112 | 12 | `reserved2` | 12 bytes = 0 |
| 124 | 4 | `header_crc32` | u32 CRC32 над `[0,124)` |

Directory entry **28 B**, packed (без padding):

| Offset в entry | Size | Field | Type |
|---:|---:|---|---|
| 0 | 2 | `section_id` | u16 |
| 2 | 2 | `flags` | u16 = 0 |
| 4 | 8 | `offset` | u64 от начала файла |
| 12 | 8 | `size` | u64 |
| 20 | 4 | `crc32` | u32 CRC32/ISO-HDLC по `[offset, offset+size)` |
| 24 | 4 | `reserved` | u32 = 0 |

Section IDs (u16, LE из ASCII-пары):

```text
WORLD      = 0x4F57  ('W','O')
ITEMS      = 0x5449  ('I','T')
PLANTS     = 0x4C50  ('P','L')
SIMULATION = 0x4953  ('S','I')
CONTROLLER = 0x4F43  ('C','O')
FUNGI      = 0x5546  ('F','U')   // optional, 05-D
```

Footer **8 B** в конце файла:

| Offset | Size | Field | Type |
|---:|---:|---|---|
| `total_size-8` | 4 | `footer_magic` | u32 = `0x3346574E` ("NWF3") |
| `total_size-4` | 4 | `checksum` | u32 CRC32 над `[0, total_size-8)` |

CRC32 — ISO-HDLC (poly `0xEDB88320`, init `0xFFFFFFFF`, final xor
`0xFFFFFFFF`), как существующий `Crc32IsoHdlc`.

Правила валидации:

- `header_crc32` — над `[0,124)`; `footer.checksum` — над header+directory+
  sections (`[0,total_size-8)`); `footer_magic` проверяется.
- `directory_offset == 128`, `directory_size == section_count*28`;
  `section_count ∈ {5,6}`; multiplication/offset+size в u64 без overflow.
- `header_end = 128 + directory_size`; `footer_offset = total_size - 8`;
  `header_end <= footer_offset`.
- Секции отсортированы по `offset`; первая `offset == header_end`; каждая
  следующая `offset == previous.offset + previous.size`; последняя
  `offset+size == footer_offset`. Это запрещает пересечения, gaps и скрытые
  байты (writer пишет в фиксированном порядке: WORLD, ITEMS, PLANTS,
  SIMULATION, CONTROLLER, [FUNGI]).
- `size > 0`; `offset >= header_end`; `offset+size <= footer_offset`; никакая
  секция не перекрывает header/directory/footer или другую секцию.
- `section_id` уникален; `flags=0`; `reserved=0`; неизвестный `section_id`
  отклоняется; отсутствующая обязательная секция отклоняется; `FUNGI`
  optional. Required: WORLD, ITEMS, PLANTS, SIMULATION, CONTROLLER.
- `total_size == header_end + Σ section.size + 8`.
- WORLD dimensions: `world_width > 0`, `world_height > 0`;
  `cell_count == (u64)world_width * world_height` (multiplication в u64 с
  overflow-check до приведения к u32); `cell_count > 0`, `<= kMaxWorldCells`;
  `world_width`, `world_height` в пределах Core (`World::create` limits).
  WORLD section обязана иметь `cells.size() == cell_count` и те же dims;
  несоответствие → `InvalidWorld`/`InvalidSnapshot`.
- Любое нарушение → `UnsupportedVersion`/`SchemaMismatch`/`InvalidFlora`/
  `InvalidWorld` по категории; частичное принятие запрещено.

### 8.3 Полные payload всех секций

Общие правила: little-endian; fields packed, без padding/alignment; signed —
two's complement; enum/bool u8, bool строго 0/1; reserved bytes = 0; slot
counts фиксированы; никаких «как в v2». Section payload начинается с offset 0
относительно секции.

#### 8.3.1 WORLD (size `1364 + cell_count`)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | `cave.x` i32 |
| 4 | 4 | `cave.y` i32 |
| 8 | 4 | `cave.width` i32 |
| 12 | 4 | `cave.height` i32 |
| 16 | `cell_count` | `cells` u8 (0=Empty, 1=Soil) |
| `16+cell_count` | 64×21 | body slots |
| `16+cell_count+1344` | 4 | `active_bodies` u32 |

Body slot (base `16+cell_count+slot*21`): state u8, generation u32,
x i32, y i32, width i32, height i32 (21 B).
- Active: gen 1..MAX-1, body width/height>0, in-bounds, no overlap, base
  cells Empty; Free: gen<MAX, body `{0,0,1,1}`; Retired: gen=MAX, body
  canonical. `active_bodies` == count.
- WORLD dims/cells must equal Header `world_width/world_height/cell_count`.
- Overlay не сериализуется; Plant-only Empty cross-check выполняется после
  rebuild overlay.

#### 8.3.2 ITEMS (size 9732)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | `active_items` u32 |
| 4 | 256×38 | item slots |

Item slot (base `4+slot*38`): +0 state u8, +1 generation u32,
+5 `item.id.slot` u32, +9 `item.id.generation` u32, +13 category u8,
+14 kind u8, +15 quantity u16, +17 unit_mass i32, +21 unit_nutrition i32,
+25 freshness u16, +27 decay_per_tick u16, +29 x i32, +33 y i32,
+37 carried u8 (ends 38).
- Active: gen 1..MAX-1, `item.id.slot==slot`, id.gen==generation,
  `item_value_is_valid` (Food/Material + new kinds §7), carried 0/1, x/y
  in-bounds; ground: base Empty, no Plant cell, no body, no other ground
  item at cell; carried: coordinates in-bounds.
- Free/Retired: canonical `Item{}` (id slot=0xFFFFFFFF, gen=0, value zeros,
  x=y=0), carried=0; Free gen<MAX, Retired gen=MAX. `active_items` == count.
- `kMaxItems=256` фиксирован для v3; historical v2 использует 128 (см. §8.1.1).

#### 8.3.3 PLANTS (size 2692)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | `active_plants` u32 |
| 4 | 32×84 | plant slots |

Plant slot (base `4+slot*84`):

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | state u8 |
| 1 | 4 | generation u32 |
| 5 | 1 | species u8 |
| 6 | 1 | flags u8 |
| 7 | 4 | age_ticks u32 |
| 11 | 4 | biomass_milli i32 |
| 15 | 4 | max_biomass_milli i32 |
| 19 | 1 | segment_count u8 |
| 20 | 8×8 | segments (64 B) |

Segment (base `20+index*8`): `cell_index u32`, kind u8, flags u8,
remaining_tissue_milli u16 (8 B). `x=cell_index%world_width`,
`y=cell_index/world_width`; `cell_index<cell_count`; `world_width>0`.
- `kind`: 0=Root, 1=Stem, 2=Leaf. `flags=0` в 05-B.
- Free canonical: state=0, generation<0xFFFFFFFF; Retired canonical: state=2,
  generation=0xFFFFFFFF. Both: species=0, flags=0, age=0, biomass=0,
  max_biomass=0, segment_count=0, все segment bytes = 0.
- Active: gen 1..MAX-1, species<`FloraTuning.species_count`, flags=0,
  `max_biomass_milli == species.max_biomass_milli` (и >0),
  `0 <= biomass <= max_biomass`, segment_count 1..8, сегменты уникальны,
  `cell_index < cell_count` (x/y derived, `world_width>0`), kind∈{0,1,2},
  `remaining_tissue <= species.max_segment_tissue_milli`, Root tissue=0,
  Stem/Leaf tissue>0, `Σ tissue <= biomass`, есть ≥1 Root и ≥1 Stem. Каждый segment cell — базовая
  Empty; нет body/ground Item на клетке; нет duplicate cells. `active_plants`
  == count. Stage/edible — derived; отдельного plant.health нет.

#### 8.3.4 SIMULATION (size 3104)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 8 | tick_count u64 |
| 8 | 8 | seed u64 |
| 16 | 84 | PhysiologyTuning: 21×i32 |
| 100 | 60 | FloraTuning |
| 160 | 28 | EnvironmentTuning |
| 188 | 4 | active_organisms u32 |
| 192 | 32×91 | organism slots |

PhysiologyTuning order (21 i32): `default_max_energy`, `default_max_health`,
`initial_energy`, `initial_health`, `basal_cost_per_tick`,
`starvation_damage_per_tick`, `regeneration_per_tick`, `move_cost_per_tick`,
`max_fatigue`, `initial_fatigue`, `fatigue_per_move`,
`fatigue_per_carried_mass`, `fatigue_recovery_per_tick`,
`carry_cost_per_mass`, `eat_action_cost`, `base_carry_mass`,
`pickup_action_cost`, `drop_action_cost`, `fatigue_cost_at_max`,
`rest_energy_cost_per_tick`, `rest_recovery_per_tick`.

FloraTuning (60 B):
- 0 `bite_biomass_milli` i32
- 4 `seed_viability_loss_per_tick_milli` i32
- 8 `seed_germination_rate_q8` u16
- 10 `species_count` u8
- 11 reserved u8 = 0
- 12 `species[2]` ×24 (base `12+species*24`): +0 `max_biomass_milli` i32,
  +4 `max_segment_tissue_milli` i32, +8 `growth_rate_milli` i32,
  +12 `regen_rate_milli` i32, +16 `nutrition_per_1000_biomass_milli` i32,
  +20 `flags` u32.

Seed/Spore tuning precedence (окончательно):
- `FloraTuning.seed_viability_loss_per_tick_milli` и
  `FungiTuning.spore_viability_loss_per_tick_milli` — **creation defaults**:
  при создании Seed/Spore значение копируется в `ItemValue.decay_per_tick`
  (0..1000).
- После создания **единственный runtime source потери viability** —
  `ItemValue.decay_per_tick`; global tuning его не переопределяет. Snapshot
  хранит per-item значение и при restore проверяет только диапазон 0..1000,
  без равенства tuning.
- `FloraTuning.seed_germination_rate_q8` — Q8.8 threshold для `SEED` event
  (§8.8); Fungi `spore_germination_rate_q8`/`spread_rate_q8` — Q8.8 thresholds
  для `SPOR`/`SPRD` events. Species tuning их не переопределяет в 05-B.
- Species tuning не содержит seed/spore viability/germination overrides; нет
  override flags/sentinel. Species задаёт только biomass/tissue/growth/regen/
  nutrition/flags (Flora) и max_segments/growth/regen/max_vitality (Fungi).

EnvironmentTuning (28 B): +0 `day_cycle_ticks` u32, +4 `temperature_base_milli`
i32, +8 `temperature_amplitude_milli` i32, +12 `humidity_base_milli` i32,
+16 `humidity_amplitude_milli` i32, +20 `precipitation_period_ticks` u32,
+24 `precipitation_intensity_milli` u16, +26 reserved u16 = 0.

Organism slot (91 B, base `192+slot*91`):
+0 state u8, +1 generation u32, +5 id.slot u32, +9 id.generation u32,
+13 body.slot u32, +17 body.generation u32, +21 energy i32,
+25 max_energy i32, +29 health i32, +33 max_health i32, +37 fatigue i32,
+41 max_fatigue i32, +45 age_ticks u64, +53 alive u8, +54 intent u8,
+55 inventory[4] × (slot u32, generation u32) (32 B),
+87 uniform_attempt_counter u32 (4 B, ends 91).
- tick == Header.tick_count; seed == Header.config_seed.
- Tuning valid/consistent; species_count=2; flags/reserved=0; ranges §8.7.
- Organism active/free/retired canonical и inventory ownership — полностью
  определены в §8.6; ItemIds ссылаются на ITEMS с kMaxItems=256.
- `uniform_attempt_counter`: Active — любое значение `u32`; Free/Retired —
  строго `0`. Новый организм при повторном использовании Registry slot
  начинает с `0`; удаление организма уничтожает counter. Это Core
  organism-slot state, не Plant и не Desktop.
- Counter semantics (FROZEN): `edible` — active edible Stem/Leaf только
  выбранного растения в `probe-cell`, в Compact-порядке; Root исключён,
  сегменты других растений исключены. Для непустого списка
  `target = edible[(uint64(counter_before_increment) + organism_registry_slot)
  % edible_count]`; после каждой обработанной `ActionKind::Eat`
  `counter = (counter + 1) mod 2^32`. Increment выполняется при успешном
  Eat Item-food, успешном Eat Plant, частичном Eat, no-op и пустом списке
  edible; при успешном Item-food растительная цель не выбирается, но counter
  инкрементируется. Move/Pickup/Drop/Rest не инкрементируют counter. Eat
  order: Item-food first; если Item-food не потреблён — Plant Uniform; ровно
  один increment за обработанную Eat-команду. При `0xFFFFFFFF` текущая
  попытка использует это значение, затем counter становится `0`.
- Serialization: writer пишет counter как u32 LE в `+87`; parser читает и
  сохраняет его без нормализации. Validation: Active — любое `u32`;
  Free/Retired — `0`. Restore staged/atomic; overlay перестраивается только
  после успешной проверки.

#### 8.3.5 CONTROLLER (size 148384)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 32×4637 | controller slots |

Slot base `slot*4637`: +0 state u8, +1 organism.slot u32,
+5 organism.generation u32, +9 active_neurons u16, +11 active_synapses u16,
+13 topology_revision u64, +21 input_schema u32, +25 output_schema u32,
+29 neurons[128] ×12, +1565 synapses[192] ×16 (ends 4637).
Neuron (12 B, base `+29+n*12`): +0 id.slot u16, +2 id.generation u16,
+4 bias i16, +6 output i16, +8 kind u8, +9 activation u8, +10 channel u8,
+11 flags u8. Synapse (16 B, base `+1565+s*16`): +0 id.slot u16,
+2 id.generation u16, +4 from.slot u16, +6 from.generation u16,
+8 to.slot u16, +10 to.generation u16, +12 weight i16, +14 flags u8,
+15 reserved u8.
- Empty: organism {0,0}, counters/rev=0, schema (1,1); neurons id.slot=0xFFFF
  with canonical payload (bias/output/kind/activation/channel/flags zero or
  Hidden/Identity), id.generation any; synapses id.slot=0xFFFF with from/to
  0xFFFF/gen0, weight0, flags0, reserved0, id.generation any.
- Failed: state2, organism.slot==slot, gen≥1, counters/rev=0, schema (1,1),
  same canonical arrays.
- Bound: state1, organism.slot==slot, gen≥1, schema (3,3),
  `network.validate()` and counters match. Stale organism bindings allowed
  (no cross-check with Active organisms).
- Neutral schema-specific counts 1:40/9, 2:64/14, 3:80/14; Bound uses 3.
- 128 neurons (34 spare), 192 synapses.

#### 8.3.6 FUNGI (optional, size 4612; 05-D)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 32 | FungiTuning |
| 32 | 4 | active_fungi u32 |
| 36 | 32×143 | colony slots |

FungiTuning (32 B): +0 `spore_viability_loss_per_tick_milli` i32
(creation default for Spore), +4 `spore_germination_rate_q8` u16,
+6 `spread_rate_q8` u16, +8 `mycelium_growth_rate_milli` i32 **reserved 0 in
05-D**, +12 `mycelium_regen_rate_milli` i32 **reserved 0 in 05-D**,
+16 `species_count` u8, +17 reserved[3]=0, +20 `species[1]` ×12:
+0 `max_segments` u16, +2 `growth_rate_milli` i32, +6 `regen_rate_milli` i32,
+10 `max_vitality_milli` u16.

`spore_germination_rate_q8` используется событием `SPOR`, `spread_rate_q8` —
событием `SPRD` (hash/Q8.8 contract §8.8).

Fungi growth/regen precedence (окончательно): effective growth/regen —
**species-level** `species[].growth_rate_milli` / `regen_rate_milli`; global
`mycelium_growth_rate_milli`/`mycelium_regen_rate_milli` в 05-D **reserved и
обязаны быть 0**, не используются. Snapshot restore отклоняет nonzero global
fields; species fields валидируются по диапазонам §8.7. Нет duplicate
effective source и нет override flags.

Colony slot (143 B, base `36+slot*143`): +0 state u8, +1 generation u32,
+5 species u8, +6 flags u8, +7 age_ticks u32, +11 segment_count u8,
+12 reserved[3]=0, +15 segments[16] ×8 (ends 143).
Segment (8 B, base `+15+i*8`): +0 `cell_index u32`, +4 kind u8 (0=Mycelium),
+5 flags u8, +6 vitality_milli u16. `x=cell_index%world_width`,
`y=cell_index/world_width`; `cell_index<cell_count`, `world_width>0`.
- Free: state0, generation<0xFFFFFFFF, payload zero (species0, flags0, age0,
  segment_count0, 16 segments zero); Retired: state2, generation=0xFFFFFFFF,
  same zero payload. Active: gen 1..MAX-1, species<species_count,
  flags=0, `1 <= segment_count <= min(16, species.max_segments)`, segments
  unique, `cell_index < cell_count` (x/y derived, `world_width>0`), kind=0,
  flags=0, `1 <= vitality <= species.max_vitality_milli`, base Empty or Soil,
  no Plant cell, duplicate cells invalid.
- Mycelium не блокирует Bodies/Items/Soil; overlay refs 0x0100..0x02FF.
- Section optional: absent = empty mycelium; добавляется в 05-D без изменения
  остальных секций и version.

#### 8.3.7 Общий размер и offsets

`D = section_count * 28` (5 или 6). `cell_count` из Header.

```text
WORLD      = 1364 + cell_count
ITEMS      = 9732
PLANTS     = 2692
SIMULATION = 3104
CONTROLLER = 148384
FUNGI      = 4612 (optional)
total_size = 128 + D + WORLD + ITEMS + PLANTS + SIMULATION + CONTROLLER
           + (FUNGI if present) + 8
```

Без FUNGI: `total_size = 165552 + cell_count`.
С FUNGI: `total_size = 170192 + cell_count`.

Пример 256×128 (`cell_count=32768`): no-FUNGI total **198320 B**,
directory 140 B, first section offset 268; with-FUNGI total **202960 B**,
directory 168 B, first section offset 296.

Offsets (от начала файла, `C = cell_count`):

Без FUNGI (`D=140`):

```text
WORLD      = 268
ITEMS      = 1632 + C
PLANTS     = 11364 + C
SIMULATION = 14056 + C
CONTROLLER = 17160 + C
footer     = 165544 + C
total      = 165552 + C
```

С FUNGI (`D=168`):

```text
WORLD      = 296
ITEMS      = 1660 + C
PLANTS     = 11392 + C
SIMULATION = 14084 + C
CONTROLLER = 17188 + C
FUNGI      = 165572 + C
footer     = 170184 + C
total      = 170192 + C
```

`WORLD=128+D`; `ITEMS=WORLD+1364+C`; `PLANTS=ITEMS+9732`;
`SIMULATION=PLANTS+2692`; `CONTROLLER=SIMULATION+3104`;
`FUNGI=CONTROLLER+148384` (если есть); `footer=FUNGI_end или
CONTROLLER_end`; `total=footer+8`. Секции packed, contiguous, без
gaps/overlap (см. §8.2). Directory entry для SIMULATION содержит size
`3104`; section count остаётся `5`/`6`, directory size — `140`/`168`.

Layout assertions:

```text
kOrganismSlotSize       = 91
kOrganismBase           = 192
kSimulationSectionSize  = 192 + 32*91 = 3104
kNoFungiTotal(C=0)      = 165552
kWithFungiTotal(C=0)    = 170192
kNoFungiTotal(C)        = 165552 + C
kWithFungiTotal(C)      = 170192 + C
kSimulationOffset(C)    = 14056 + C
kControllerOffset(C)    = 17160 + C
```

### 8.4 FUNGI policy (окончательная)

- 05-B/05-C **не создают** FUNGI section.
- 05-D добавляет **known optional section `FUNGI` в v3**, не меняя layout и
  семантику существующих секций. Reader, поддерживающий FUNGI, принимает v3 с
  ней и без неё (missing = пустая грибница). Reader без FUNGI-safe
  отклоняет v3 с неизвестной секцией.
- OWNER-APPROVED final directory policy: only known optional `FUNGI` may be
  absent; unknown `section_id` is rejected; every entry uses `flags=0`; nonzero
  flags are rejected. There is no unknown-OPTIONAL bit or skip rule.
- Любое изменение существующих секций/required set/семантики формата → **v4**.
  Это финальная политика, а не открытый выбор.

### 8.5 Saved / derived

- Saved: config seed/log_level/dims; physiology/flora/environment tuning;
  World cells/body slots; Items; Plant registry/segments (biomass/tissue);
  Simulation organisms/inventory/fatigue/tick and per-organism
  `uniform_attempt_counter`; Controller schema3.
- Derived: occupancy overlay (rebuild из PLANTS/[FUNGI]); Environment
  (seed/tick/tuning); plant stage/edible; sensors/Viewer stats; state hash.
- Validation: canonical slots; plant segments unique/in-bounds; Plant only on
  Empty; no body/ground Item on Plant; duplicate/overlay mismatch rejected;
  item kinds; schema3; tuning valid; counter canonical (Active any u32;
  Free/Retired 0); v2 rejection; atomic staging/swap.
- Stalled damaged state: `biomass_milli == max_biomass_milli` while one or
  more remaining Stem/Leaf have `remaining_tissue_milli <
  max_segment_tissue_milli` is **valid** and must be accepted by Snapshot
  validation. Regeneration may remain selected but make no progress because
  biomass headroom is zero; this is not corruption and not a parse error.
- State hash: `Simulation::state_hash` (v3) includes seed, tick, tuning,
  Plant registry/overlay and, for each active organism slot, the
  `uniform_attempt_counter` after the existing inventory fields. Free/Retired
  counter is canonical `0` and is not mixed.

### 8.6 Enum values, flags и canonical slots

#### Enum values (u8, LE где применимо)

| Enum | Values |
|---|---|
| `CellType` | Empty=0, Soil=1 |
| Registry `SlotState` (Body/Item/Organism/Plant/Fungi) | Free=0, Active=1, Retired=2 |
| Controller slot state | Empty=0, Bound=1, Failed=2 |
| `PlantSegmentKind` | Root=0, Stem=1, Leaf=2 |
| `FungiSegmentKind` | Mycelium=0 |
| `ItemCategory` | Food=0, Material=1 |
| `ItemKind` | TestFood=0, TestMaterial=1, Fruit=2, Seed=3, Spore=4, Mushroom=5 |
| `NeuronKind` (existing) | Input=0, Hidden=1, Output=2 |
| `Activation` (existing) | Identity=0, Relu=1, TanhApprox=2, SigmoidApprox=3 (2/3 rejected) |
| `MoveDir` (intent) | None=0, N=1, NE=2, E=3, SE=4, S=5, SW=6, W=7, NW=8 |

Старые значения ItemCategory/ItemKind не меняются; новые ItemKind только
добавляются.

#### Flags

| Поле | Правило |
|---|---|
| Header `flags` | u32 = 0 |
| Directory `flags`/`reserved` | u16/u32 = 0 |
| Section `reserved` | u32 = 0 |
| Plant slot `flags` | u8 = 0 (05-B, все биты reserved) |
| Plant segment `flags` | u8 = 0 (05-B) |
| Fungi slot/segment `flags` | u8 = 0 (05-D) |
| Flora species `flags` | u32 = 0 (05-B) |
| Environment `reserved` | u16 = 0 |
| Controller neuron `flags` | u8 = 0 |
| Controller synapse `flags` | bit0 enabled; bits1..7 = 0; `reserved`=0 |
| Item `carried` | u8 0/1 |
| Organism `alive` | u8 0/1; `intent` 0..8 |

Неизвестные биты/ненулевые reserved → invalid (`SchemaMismatch`/
`InvalidOrganism`/`InvalidNetwork`).

#### Canonical slots (Free / Active / Retired)

`UINT32_MAX = 0xFFFFFFFF`; invalid ID slot sentinel = `0xFFFFFFFF`;
Active generation = 1..0xFFFFFFFE; Free generation < 0xFFFFFFFF;
Retired generation = 0xFFFFFFFF.

| Registry | Free canonical | Retired canonical | Active |
|---|---|---|---|
| Body | state0, body `{0,0,1,1}` | state2, body `{0,0,1,1}` | state1, body in-bounds, no overlap, base Empty |
| Item | state0, `Item{}`: id {0xFFFFFFFF,0}, value zeros, x=y=0, carried0 | state2, same `Item{}` | state1, id matches slot/gen, value valid, ground/carried rules |
| Organism | state0, `Organism{}`: id{0,0}, body{0xFFFFFFFF,0}, energy/max/health/max/fatigue=0, max_fatigue=100000, age0, alive0, intent0, inventory 4×invalid, counter0 | state2, same `Organism{}`, counter0 | state1, id==slot/gen, body Active 3×3, phys valid+alive, inventory, counter any u32 |
| Plant | state0, species0, flags0, age0, biomass0, max_biomass0, segment_count0, 8 segments all zero (`cell_index0,kind0,flags0,tissue0`) | state2, same zero payload | state1, gen1..MAX-1, species<species_count, flags0, max_biomass == species.max_biomass >0, 0≤biomass≤max, segment_count1..8, valid unique segments, ≥1 Root+≥1 Stem |
| Fungi | state0, species0, flags0, age0, segment_count0, 16 segments all zero | state2, same zero payload | state1, gen1..MAX-1, species<species_count, flags0, 1≤segment_count≤min(16,species.max_segments), valid unique mycelium segments, vitality≤species.max_vitality |
| Controller | Empty: organism{0,0}, counters/rev0, schema(1,1), canonical 128/192 arrays | — (no Retired) | Bound: organism.slot==slot/gen≥1, schema(3,3), validate, counters match; Failed=2: organism.slot==slot/gen≥1, counters/rev0, schema(1,1) |

- Plant/Fungi entity ID = `{slot, generation}` (нет отдельного id-поля);
  Active id/generation обязательны; Free/Retired payload обнулён.
- Empty neuron: `id.slot=0xFFFF`, bias/output0, kind Hidden, activation
  Identity, channel0, flags0; `id.generation` may be non-zero (history
  preserved). Empty synapse: `id.slot=0xFFFF`, from/to `{0xFFFF,0}`,
  weight0, flags0, reserved0; `id.generation` may be non-zero.
- Невозможные комбинации (Active с id mismatch, Free с payload, Retired с
  generation≠MAX, Active generation 0/MAX, stale ID) → invalid.

### 8.7 Numeric ranges и безопасная arithmetic

#### Persistent fields

| Field | Type | Range / invariant |
|---|---|---|
| Plant species | u8 | < `FloraTuning.species_count` (=2) |
| Plant flags | u8 | 0 |
| Plant age_ticks | u32 | 0..UINT32_MAX, saturating |
| Plant biomass_milli | i32 | 0..kMaxPhysiologyMilli (1,000,000) |
| Plant max_biomass_milli | i32 | 1..kMaxPhysiologyMilli; biomass≤max; **max == species.max_biomass_milli** |
| Plant segment_count | u8 | 1..8 |
| Plant segment cell_index | u32 | < cell_count |
| Plant segment kind | u8 | 0..2 |
| Plant segment flags | u8 | 0 |
| Plant remaining_tissue_milli | u16 | 0..65535; ≤ **species.max_segment_tissue_milli**; Root=0; Stem/Leaf>0; Σ tissues≤biomass (u64) |
| Organism uniform_attempt_counter | u32 | 0..UINT32_MAX; Active any; Free/Retired=0; wraps modulo2^32 |
| Fungi species | u8 | < FungiTuning.species_count (=1) |
| Fungi flags | u8 | 0 |
| Fungi age_ticks | u32 | 0..UINT32_MAX, saturating |
| Fungi segment_count | u8 | 1..16; ≤ **species.max_segments** |
| Fungi segment cell_index | u32 | < cell_count |
| Fungi segment kind | u8 | 0 (Mycelium) |
| Fungi segment flags | u8 | 0 |
| Fungi vitality_milli | u16 | 1..65535; ≤ **species.max_vitality_milli** |
| Item quantity | u16 | 1..65535 |
| Item unit_mass | Milli i32 | 1..kMaxPhysiologyMilli |
| Item unit_nutrition | Milli i32 | Food>0; Material/Seed/Spore=0; ≤kMax |
| Item freshness | u16 | 0..1000 |
| Item decay_per_tick | u16 | 0..1000; для Seed/Spore — effective per-item viability loss (creation default from global tuning; Snapshot stores/validates range, not equality) |
| Item x/y | i32 | in-bounds for ground; carried in-bounds |

Межполевые инварианты (Active и Snapshot restore):
- Plant: `max_biomass_milli` **равен** `FloraTuning.species[species].
  max_biomass_milli`; `0 ≤ biomass ≤ max_biomass`; каждый `remaining_tissue ≤
  species.max_segment_tissue_milli`; `Σ tissues ≤ biomass`; Root=0,
  Stem/Leaf>0.
- Fungi: `species < FungiTuning.species_count`; `1 ≤ segment_count ≤
  min(16, species.max_segments)`; `1 ≤ vitality ≤
  species.max_vitality_milli`.
- Free/Retired slots: все поля нулевые (кроме state/generation), инварианты не
  применяются. Нарушение Active-инвариантов → `InvalidSnapshot`/`InvalidFlora`;
  несовместимых «допустимо в tuning, но недопустимо в state» нет: tuning caps
  задают границы, persistent max_biomass обязан совпадать с species cap.

#### Tuning ranges

| Field | Type | Range / default |
|---|---|---|
| Flora `bite_biomass_milli` | i32 | `250` (FROZEN Stage 05-B); Bite500 only sensitivity |
| Flora `seed_viability_loss_per_tick_milli` | i32 | 0..1000 (creation default; per-item effective stored in ItemValue.decay_per_tick) |
| Flora `seed_germination_rate_q8` | u16 | 0..256 (Q8.8 probability) |
| Flora `species_count` | u8 | =2 |
| Flora species `max_biomass_milli` | i32 | 1..kMaxPhysiologyMilli |
| Flora species `max_segment_tissue_milli` | i32 | 1..65535 |
| Flora species `growth_rate_milli` | i32 | 0..65535 |
| Flora species `regen_rate_milli` | i32 | 0..65535 |
| Flora species `nutrition_per_1000_biomass_milli` | i32 | 0..kMaxPhysiologyMilli |
| Flora species `flags` | u32 | 0 |
| Environment `day_cycle_ticks` | u32 | ≥1 |
| Environment `temperature_base/amplitude_milli` | i32 | base −1,000,000..1,000,000; amplitude 0..1,000,000 |
| Environment `humidity_base/amplitude_milli` | i32 | 0..1000 |
| Environment `precipitation_period_ticks` | u32 | ≥1 |
| Environment `precipitation_intensity_milli` | u16 | 0..1000 |
| Fungi `spore_viability_loss_per_tick_milli` | i32 | 0..1000 (creation default; per-item effective stored in ItemValue.decay_per_tick) |
| Fungi `spore_germination_rate_q8` / `spread_rate_q8` | u16 | 0..256 |
| Fungi `mycelium_growth/regen_rate_milli` | i32 | **=0 (reserved in 05-D)** |
| Fungi `species_count` | u8 | =1 |
| Fungi species `max_segments` | u16 | 1..16 |
| Fungi species `growth/regen_rate_milli` | i32 | 0..65535 (effective source) |
| Fungi species `max_vitality_milli` | u16 | 1..65535 |

Диапазоны выше — validation bounds. Утверждённые Stage 05-B defaults для
Species A/B, bite и rates зафиксированы в §3.1.1 и не являются свободной
балансировкой.

Все tuning-значения валидируются до использования/сериализации; out-of-range →
`InvalidArgument`/`InvalidSnapshot` без частичного применения. Численные
biological values в этих диапазонах — tunable; диапазоны — технические.

Environment output ranges/arithmetic (integer-only, no FP):
- Output: `day_phase ∈ 0..999`, `temperature_milli ∈ −1,000,000..1,000,000`,
  `humidity_milli ∈ 0..1000`, `precipitation_milli ∈ 0..1000`.
- **Cycle:** `cycle = EnvironmentTuning.day_cycle_ticks` (≥1); **один и тот
  же cycle** для temperature и humidity. `tick_count_` 0-based.
  `day_phase = (cycle==1) ? 0 : ((tick_count_ % cycle) * 1000u) / cycle`
  в `u64`; при tick=0 `day_phase=0`.
- Temperature/humidity triangle:
  `P = (int64_t)(tick_count_ % cycle)`, `half = (int64_t)(cycle/2)`.
  `cycle==1` → `delta=0`.
  Иначе `P<=half` → `delta = -amp + (2*amp*P)/half`,
  `P>half` → `delta = amp - (2*amp*(P-half))/(cycle-half)`.
  Все величины `int64_t`; деление целочисленное с truncation toward zero
  (числители неотрицательны, поэтому = floor). Проверка диапазона:
  `2*amp*P <= 2*1,000,000*4,294,967,295 = 8.59e15 < INT64_MAX`; signed
  overflow нет.
  `v = (int64_t)base + delta`.
  **Порядок:** сначала вычислить `delta`, затем `v`, затем clamp:
  humidity `[0,1000]`, temperature `[-1,000,000,1,000,000]`.
- `cycle` behavior:
  - tick=0: `P=0`, `day_phase=0`; `cycle=1` → `delta=0`; `cycle>1` →
    `delta=-amp`.
  - `cycle=2`: tick 0 `-amp`, tick 1 `+amp`; затем повтор.
  - `cycle=3`: tick 0 `-amp`, tick 1 `+amp`, tick 2 `0`; затем повтор.
  - Нечётные cycle используют ту же формулу; `half=floor(cycle/2)`,
    второй знаменатель `cycle-half`; при `cycle=1` ветка `half=0` не
    вычисляется (delta=0).
- Humidity: `base/amplitude` валидируются `0..1000`; `base+amp` **не обязан**
  быть ≤1000 — итог **clamp-ится**. Temperature: base `−1,000,000..1,000,000`,
  amplitude `0..1,000,000`; `base±amp` может выйти за output range — итог
  clamp-ится, не reject. Граничные `base=0/amp=0`, `base=1000/amp>0`,
  `cycle=1` детерминированы.
- **Precipitation (точный алгоритм):**
  `period = precipitation_period_ticks` (≥1), `phase = tick_count_ % period`.
  - `phase != 0` → `precipitation_milli = 0` (hash не нужен).
  - `phase == 0` → один event hash domain `PREP` (§8.8) с
    `entity.slot=0xFFFFFFFF`, `entity.generation=0`,
    `cell_index=0xFFFFFFFF`, `event_index=0`;
    `draw = hash & 0xFF` (0..255);
    `base = precipitation_intensity_milli` (0..1000);
    `derived_intensity = clamp((base * (128u + draw)) / 256u, 0u, 1000u)`
    в `u64`; `precipitation_milli = (u16)derived_intensity`.
  - `period=1` → `phase=0` на каждом tick, событие каждый tick.
  - Границы: `tick=0` → phase0; `tick=period-1` → 0; `tick=period` → phase0.
  - `base=0` → 0 при любом draw; `base=1000,draw=0` → 500;
    `base=1000,draw>=128` → 1000 (clamp); произведение
    `1000*383=383000` не переполняет `u64`.
  - Осадки — **детерминированная периодическая модель**, не probability gate;
    hash используется только для jitter intensity.
- Environment derived from `seed_`, `tick_count_`, tuning; Snapshot не хранит
  output state. Event hash контракт — §8.8.

#### Integer arithmetic

- `cell_index`: `uint64_t idx = (uint64_t)y * width + x`; проверить `width>0`,
  `x,y>=0`, `idx < cell_count`; обратно `x=idx%width`, `y=idx/width`.
- `available/bite`: `uint64_t available = min((uint64_t)biomass,
  (uint64_t)remaining_tissue); bite=min(kBite, available)`; уменьшения
  выполняются с проверкой/clamp; nutrition — `int64_t`, clamp energy.
- `Σ remaining_tissue`: `uint64_t` sum; сравнение с biomass.
- Seed/Spore viability: `uint64_t next = freshness > decay_per_tick ?
  (uint64_t)freshness - decay_per_tick : 0; freshness=(u16)next`; per-item
  `decay_per_tick` 0..1000; clamp 0; нет underflow.
- growth/regen: `int64_t` intermediate; clamp к max до cast; overflow →
  clamp/reject по документированному правилу, без UB.
- Sensor normalization: `uint64_t` (см. §4); деление только после проверки
  `max_available>0`/`max_segment_tissue>0`; `world_width>0`.
- Age: `uint64_t next = (uint64_t)age + 1; age = next > UINT32_MAX ?
  UINT32_MAX : (uint32_t)next`; wraparound запрещён; Snapshot/hash хранят
  насыщенное u32.
- Все сужения типов выполняются после range-check; overflow не зависит от
  compiler/platform.

### 8.8 Stateless event hash contract

Все вероятностные/событийные вычисления Stage 05 используют **один и тот же
stateless hash**; он не заменяет и не меняет существующий `state_hash`.
Используется уже существующий primitive `nw::Fnv1a64`
(`core/include/neuralworld/hash.h`): FNV-1a 64, byte-wise little-endian для
u16/u32/u64, unsigned multiplication с wrap modulo 2^64. `state_hash` остаётся
без изменений; event hash — отдельный контракт с собственным domain tag.

#### Constants and algorithm

```
kFnv1a64OffsetBasis = 14695981039346656037 (0xCBF29CE484222325)
kFnv1a64Prime       = 1099511628211        (0x00000100000001B3)
kEventHashVersion   = 1 (u8)

h = kFnv1a64OffsetBasis
for each byte b in the canonical sequence below:   // in order
    h = (h XOR b) * kFnv1a64Prime                  // uint64 wrap mod 2^64
return h
```

Никаких `std::hash`, implementation-defined поведения, floating point или
runtime RNG. Результат — pure function переданных полей; порядок вызовов,
wall-clock, FPS и threading не влияют.

#### Canonical sequence

Поля смешиваются строго в этом порядке; все `u32/u64` — little-endian
(младший байт первым), `u8` — один байт:

| # | Field | Width | Encoding |
|---:|---|---:|---|
| 1 | `domain[4]` | 4 B | четыре ASCII-байта в указанном порядке (не u32!) |
| 2 | `version` | 1 B | `kEventHashVersion = 1` |
| 3 | `seed_` | 8 B | u64 LE |
| 4 | `tick_count_` | 8 B | u64 LE |
| 5 | `entity.slot` | 4 B | u32 LE |
| 6 | `entity.generation` | 4 B | u32 LE |
| 7 | `cell_index` | 4 B | u32 LE |
| 8 | `event_index` | 4 B | u32 LE |

`domain[4]` — литеральные байты, например `PREP` = `0x50,0x52,0x45,0x50` в
этом порядке; нельзя интерпретировать как little-endian u32.

#### Domain tags Stage 05

| Event | Domain bytes | ASCII |
|---|---|---|
| Precipitation | `0x50 0x52 0x45 0x50` | `PREP` |
| Seed germination | `0x53 0x45 0x45 0x44` | `SEED` |
| Spore germination | `0x53 0x50 0x4F 0x52` | `SPOR` |
| Fungi spread | `0x53 0x50 0x52 0x44` | `SPRD` |

Любое новое вероятностное событие Stage 05 обязано использовать уникальный
4-байтовый tag (не переиспользовать существующий) и тот же canonical sequence;
при изменении набора/порядка полей — новый `kEventHashVersion`, а не изменение
v3. Domain tag не входит в Snapshot и не меняет layout.

#### Entity / cell / event-index semantics

- **Seed germination:** domain `SEED`; `entity.slot/gen` = `ItemId` Seed
  (u32/u32); `cell_index` = текущая клетка Item
  (`y*world_width+x`, u32); `event_index=0` (одна попытка на Item за tick).
- **Spore germination:** domain `SPOR`; entity = `ItemId` Spore; cell = текущая
  клетка; `event_index=0`.
- **Fungi spread:** domain `SPRD`; entity = `FungiId` colony (slot/generation).
  - **Candidate universe** для colony/tick: **все in-bounds клетки**
    `0..cell_count-1`, перечисленные по возрастанию `cell_index`
    (row-major: сначала `y`, затем `x`).
  - `cell_index` = клетка-кандидат.
  - `event_index` = 0-based ordinal в этом universe. Поскольку universe — все
    in-bounds клетки в ascending `cell_index`, **`event_index == cell_index`**.
  - Ordinal назначается **до любой eligibility-проверки** и до вычисления
    hash. Eligibility (base Empty/Soil, no Plant, capacity и т. п.) решает
    только, будет ли для клетки вычислен hash/draw; пропущенные клетки не
    перенумеровываются и не меняют ordinal уже определённых кандидатов.
  - Один кандидат на клетку на colony/tick; повторных попыток/дублей нет.
  - Для eligible-кандидата hash вычисляется непосредственно перед draw с уже
    зафиксированными `cell_index` и `event_index`.
- **Precipitation:** domain `PREP`; `entity.slot=0xFFFFFFFF`,
  `entity.generation=0`, `cell_index=0xFFFFFFFF` (global sentinel),
  `event_index=0`; hash вычисляется только при `phase==0`.
- **Other events:** та же структура; для global event — sentinel entity/cell;
  для entity event — соответствующий registry ID; event_index — 0-based
  детерминированный ordinal. Для `SPRD` ordinal фиксирован правилом выше
  (`event_index == cell_index`); для остальных событий — по их контракту.
  Кандидаты/попытки перебираются ascending по cell/slot; порядок не зависит
  от контейнера/платформы.

#### Hash → Q8.8 outcome

Для probability parameter `p ∈ 0..256` (Q8.8, где 256 = 100%):

```
draw = (uint8_t)(h & 0xFF)   // 0..255, low byte
if (p == 0)   event = false
else if (p == 256) event = true
else          event = draw < p
```

- `draw` — 8-битное значение 0..255; `p` — порог 0..256.
- `p=0` — событие никогда не происходит (hash можно не вычислять).
- `p=256` — событие происходит всегда (hash можно не вычислять).
- `p=1..255` — вероятность `p/256`; `draw=255` не проходит при `p<=255`.
- Для precipitation Q8.8 не используется: `draw` — jitter; см. §8.7.
- Seed/Spore germination `p = seed_germination_rate_q8` /
  `spore_germination_rate_q8`; Fungi spread `p = spread_rate_q8`.
  Дополнительное eligibility (viability>0, ground Item, cell constraints)
  проверяется до hash; hash не отменяет эти проверки.

#### Examples (boundary/regression vectors)

FNV-1a vectors use `seed_=0` and the tick values in the table. Exact inputs:
- `PREP`: global sentinel `entity.slot=0xFFFFFFFF`, `entity.generation=0`,
  `cell_index=0xFFFFFFFF`, `event_index=0` (as in §8.8).
- `SEED`: `ItemId {slot=0, generation=1}`, `cell_index=0`, `event_index=0`.
- `SPOR`: `ItemId {slot=0, generation=1}`, `cell_index=0`, `event_index=0`.
- `SPRD`: `FungiId {slot=0, generation=1}`, `cell_index=0`,
  `event_index=0` (`event_index == cell_index`).

| Event | tick | Hash | draw | Outcome |
|---|---:|---|---:|---|
| PREP | 0 | `0x35a7dfb30fe64411` | 17 | base300 → `(300*145)/256=169` |
| PREP | 1 | `0x20e660943e01b3b0` | 176 | base300 → `(300*304)/256=356` (period=1) |
| SEED | 0 | `0x03db58601535d286` | 134 | p=134 → false; p=135 → true |
| SPOR | 0 | `0x1cfd7b3afda2f40f` | 15 | p=15 → false; p=16 → true |
| SPRD | 0 | `0xcc8aafbc17321cca` | 202 | p=202 → false; p=203 → true |

Environment cycle examples (amp=100, base=550): `cycle=1` tick0 → delta0,
day_phase0, v=550; `cycle=2` tick0 → 450, tick1 → 650, day_phase 0/500;
`cycle=3` tick0/1/2 → 450/650/550, day_phase 0/333/666. Clamp example:
base=980, cycle=2 tick1 → 1080 → **1000**; base=20 tick0 → −80 → **0**.
`period=1` → precipitation event every tick; `period=9000` → event at ticks
0,9000,...; ticks 1..8999 →0. `base=0` →0; `base=1000,draw=128` →1000;
`base=1000,draw=255` →1496 →clamp **1000**.

#### Cross-platform guarantee

- Все поля фиксированной ширины (`uint8_t/uint32_t/uint64_t`), явный LE;
  не используются `long`, `size_t`, host endianness, структуры с padding.
- FNV multiplication выполняется в `uint64_t`; wrap modulo 2^64 определён
  стандартом; signed overflow отсутствует.
- Event hash state сбрасывается в offset basis на каждый вызов; persistent
  RNG state нет; hash не зависит от порядка выполнения событий.
- `state_hash` не меняется; event hash не входит в Snapshot layout.

## 9. Tick order (точный)

1. **Preflight:** ownership/validity, flora registries, overlay rebuild/compare.
2. **Environment derive** (`seed_`, `tick_count_`, tuning; cycle/precipitation по §8.7, event hash §8.8).
3. **Sense** (Flora-overload; plant channels).
4. **Decide.**
5. **Validate ActionCommand.**
6. **Move** (Plant blocks; Mycelium does not). Существующий
   `World::move_body()` выполняет внутренний `stabilize()` после успешного
   перемещения — это поведение **сохраняется**; отдельная deferred
   стабилизация Move не добавляется.
7. **Interaction** Eat/Pickup/Drop/Rest:
   - Eat Item-food (приоритет) или plant tissue; biomass/tissue уменьшаются
     немедленно; `tissue=0` сразу недоступно следующему Eat; Registry/overlay
     пока не меняются;
   - Seed/Spore не поедаются.
8. **Deferred stabilize** для Item/ground occupancy изменений (существующая
   семантика).
9. **Food Decay** только Food Items.
10. **Flora update:**
    - удаление сегментов с `tissue=0` из Registry;
    - plant death **после** обновления структурных сегментов (жив при ≥1 Root
      и ≥1 Stem);
    - очистка всех overlay refs удалённых/умерших сегментов **до** перевода
      Plant slot в Free;
    - рост/регенерация/seed viability+germination; fungi phase (05-D:
      mycelium/spore viability+spread); germination/spread — §8.8
      (`SPRD`: `event_index == cell_index`, назначен до eligibility); новые
      Items получают полную freshness;
    - если flora occupancy изменилась → один существующий `World::stabilize()`
      после overlay update и до Physiology (Soil падает в освобождённые Plant-
      клетки; body/Items на Plant-клетках невозможны по validation/growth).
    - новые растения, созданные во время Flora, регистрируются и немедленно
      занимают клетки; их occupancy сразу видна остальным растениям, но сами
      они не обрабатываются в текущем Flora tick. Первая обработка — следующий
      подходящий Flora tick.
11. **Physiology.**
12. **Death marking.**
13. **Removal** (death inventory), ascending organism slot:
    - для каждого успешно удаляемого организма: `remove_body_deferred()`
      (освобождение тела без stabilize) → обработка carried Items → **один
      `World::stabilize()`** → освобождение organism slot;
    - stabilize выполняется **после каждого успешно удалённого организма**, не
      одним общим после всей фазы Removal;
    - если удаление не состоялось (stale/ошибка body/inventory), stabilize не
      вызывается и slot не освобождается; tick возвращает ошибку;
    - это существующее поведение Core сохраняется.
14. **Tick counter.**

Свойства: Controller видит только pre-mutation состояние; Interaction
немедленно уменьшает ткань, но физическая occupancy меняется только в Flora
update; plant death/overlay clear завершаются до Free/reuse; Flora stabilize
происходит после overlay update; новые Items не портятся в tick создания;
wall-clock/FPS не влияют. Конфликты — ascending id first-wins.
Stabilization calls: (1) внутри каждого успешного `move_body` в Move;
(2) существующий deferred stabilize после Interaction при ground occupancy
change; (3) один Flora stabilize после Flora update при overlay change;
(4) один stabilize после каждого успешного удаления организма в Removal.
Никакого batch-stabilize после всей Removal и никакого двойного stabilize в
одной операции.

## 10. Детерминизм и RNG

- Ascending slot order: plants, segments, fungi, Items, organisms.
- **Все вероятностные события** (Seed germination, Spore germination, Fungi
  spread; precipitation jitter) используют единый stateless event hash §8.8:
  `Fnv1a64`, domain tag + version + seed/tick/entity/cell/event_index,
  little-endian, unsigned wrap; без persistent RNG state.
- Порог Q8.8: `p=0` → никогда, `p=256` → всегда, иначе `(hash & 0xFF) < p`;
  одинаковые поля → одинаковый результат, независимо от порядка вызовов.
- Overflow capacity — deterministic no-op/documented; новые объекты в первый
  Free slot ascending; нет слота — нет создания.
- Seed/Spore viability: ascending ItemId; loss = `ItemValue.decay_per_tick`
  (per-item effective; global tuning only creation default), then separate
  `SEED`/`SPOR` event §8.8; `cell_index` = текущая клетка, `event_index=0`;
  same seed/tick/entity/cell/config → same result. Carried Items не теряют
  viability. Fungi spread — `SPRD`, entity=colony; candidate universe = все
  in-bounds клетки ascending `cell_index`; `cell_index`=кандидат;
  `event_index`=`cell_index` (ordinal назначен до eligibility и не меняется
  при фильтрации).
- Environment — чистая derived функция; temperature/humidity — общий
  `day_cycle_ticks`; precipitation — детерминированная периодическая модель
  (`period`/`phase` + `PREP` jitter, §8.7/§8.8); RNG state не сохраняется.

## 11. Лимиты и память

| Лимит | Значение | Memory (оценка) |
|---|---:|---:|
| `kNeuralInputChannels` | 80 | NeuralInputs 160 B |
| `kMaxNeuronsPerNetwork` | 128 | Neuron array 1536 B/network |
| `kMaxSynapsesPerNetwork` | 192 | Synapse array 3072 B/network |
| SIMULATION section | 3104 B | +128 B vs pre-Phase0 v3 |
| Controller section | 148384 B | +12288 B vs v2 |
| `kMaxPlants` | 32 | Plant slot ~84 B × 32 ≈ 2.7 KB |
| `kMaxPlantSegments` | 8/plant (256) | входит в plant slots |
| `kMaxFungi` | 32 (05-D) | ~2–3 KB |
| `kMaxMyceliumSegments` | 16/colony (512, 05-D) | ~4 KB |
| `kMaxItems` | 256 (fixed for v3) | +~4.9 KB ITEMS vs v2 128 |
| Occupancy overlay | `uint16 × cell_count` | 2 B/cell (max 2 MiB PC) |

- Overlay/Environment не сериализуются; overlay перестраивается.
- Worst-case fixed arrays; hot path без dynamic allocation. MCU профиль —
  меньшие мир/лимиты; Snapshot не используется.
- 128 neurons/192 synapses — технические лимиты; 192 synapses не биологическая
  константа.

## 12. Viewer / демонстрация (05-B)

- Viewer показывает реальные Core-данные: plant cells/segments, stage
  (derived), biomass, available tissue, damage, regen, death; selected plant
  panel; plant sensors (read-only diagnostics); statistics.
- Реальное поедание — через Core `Eat` action; Viewer не меняет Core.
- Default neural network **не имеет synapses** и не демонстрирует автономное
  принятие решений. Для визуальной демонстрации допускается существующий
  детерминированный test/manual Controller, который посылает настоящие
  `ActionCommand` в Core; это явно помечается как test control, не как
  работающая эволюционная нейросеть.
- Каждый подэтап: реальные screenshots в `evidence/stage-05-*/`, runnable
  Windows package `dist/windows-x64/`, Windows Runtime acceptance.

## 13. Разбиение Stage 05 (финальное)

### 05-B — Minimal Plant System

- Результат: два вида растений (species_count=2 fixed), стадии, биомасса/ткань, рост/конкуренция,
  direct Eat/regen/death, plant sensors, derived Environment, Snapshot v3.
- Core: PlantRegistry/Segment, overlay uint16, growth/regen, Eat tissue,
  Simulation seed_, Flora/Environment tuning, Sensors schema3.
- Desktop: plants/stage/biomass/tissue, selected plant, sensors, stats, ambient
  diagnostics.
- Tests: growth determinism, cell conflicts, unified bite formula, sensor
  formulas, death/regen, no Item from eaten tissue/no hidden energy,
  overlay rebuild/lifecycle safety (uint16, no generation field), snapshot v3 roundtrip/corruption/replay,
  v2 rejection.
- Windows: package, real growth/eating/regen/death visible, screenshots.

### 05-C — Plant Reproduction & Dispersal

- Результат: Fruit/Seed Items, fruiting, wind/drop/organism transport,
  germination.
- Core: new ItemKinds, production/germination, deterministic wind.
- Desktop: fruits/seeds/new plants, stats.
- Tests: production only free cells, no duplication, transport/germination,
  wind determinism, item capacity/decay, replay.
- Windows: package + screenshots.

### 05-D — Fungi

- Результат: mycelium/colonies/spores/mushrooms; mycelium non-blocking;
  optional FUNGI v3 section per §8.4.
- Core: FungusRegistry, mycelium overlay, Spore/Mushroom ItemKinds, spread.
- Desktop: mycelium/colonies/spores/mushrooms, colony panel/stats.
- Tests: growth/colony/spore determinism, no blocking/support, competition,
  overflow, Eat mushroom, snapshot with/without FUNGI, next-version policy.
- Windows: package + screenshots.

### 05-E — Ecosystem Integration & Acceptance

- Результат: full ecosystem, balance/soak, stats, replay, documentation.
- Tests: long deterministic soak, cross-subsystem invariants, snapshot/replay.
- Desktop: full view/stats/selection/deterministic capture.
- Windows: runnable package, long-run stability, evidence.

## 14. FROZEN Stage 05-B values and remaining tuning

FROZEN by Stage 05-B (details §3.1.1):

- Species A/B parameter sets;
- initial A/B structure and initial biomass;
- `kPlantBiteBiomassMilli = 250`;
- plant growth/regen rates;
- Growth/Regeneration contract;
- suitability thresholds `14000..22000` and `>=450` as compile-time Core
  constants, not `EnvironmentTuning`, not Snapshot fields, not runtime tuning.

Bite500 remains a sensitivity configuration only. It is not a working value
and does not replace Bite250.

Remaining tunable values (не входят в перечисленные выше утверждённые
решения):

- seed/spore **creation-default** viability loss and global
  germination/spread rates; после создания effective value —
  `ItemValue.decay_per_tick` (global не переопределяет существующие Items);
- fungi species growth/regen rates and future fungi tuning; global
  `mycelium_growth/regen_rate_milli` reserved 0;
- environment day-cycle/precipitation amplitudes, periods and intensity
  (output clamp §8.7; precipitation model fixed), но не suitability thresholds;
- Q8.8-пороги germination/spread (алгоритм hash §8.8 фиксирован);
- demo initial plant counts/распределение, если это не меняет capacity/format
  и не заменяет утверждённое начальное placement-правило.

Не являются свободно tunable без изменения архитектуры/формата:
`kNeuralInputChannels`, schema counts, `kMaxNeuronsPerNetwork`,
`kMaxSynapsesPerNetwork`, `kMaxPlants/Segments/Fungi`, `kMaxItems`, record
layouts, section format, ItemKind enum, overlay layout, required structural
segment rules, stateless event hash (§8.8: algorithm, constants, domain tags,
field order, Q8.8 mapping), precipitation period/phase model, and the
compile-time suitability thresholds. Runtime threshold tuning requires v4;
it must not be added to v3.

## 15. Оставшиеся открытые вопросы

Фиксированные технические лимиты Stage 05: `kNeuralInputChannels=80`,
`kNeuralOutputChannels=14`, `kMaxNeuronsPerNetwork=128`,
`kMaxSynapsesPerNetwork=192`, `kMaxPlants=32`, `kMaxPlantSegments=8`,
`kMaxFungi=32`, `kMaxMyceliumSegments=16`, `kMaxItems=256`. Их изменение
меняет формат Snapshot/память и поэтому не является свободной балансировкой.

Открытыми остаются:

1. Day-cycle/precipitation amplitudes, periods and intensity (suitability
   thresholds уже FROZEN как compile-time constants).
2. Seed/spore viability/germination and Fungi tuning; Fungi mechanics are
   05-D.
3. Real organism target selection/Controller.
4. Stable slots/tombstones under v3.
5. New-plant-in-Flora behavior beyond the FROZEN scheduling rule (deferred
   processing); future reproduction belongs to 05-C.
6. No-free-cell A/B consumer baseline (additional experiment; distinct from
   the mandatory no-consumer baselines).
7. Demo initial plant counts/distribution.

Windows-сценарии/screenshots — планирование доказательств, не архитектурные
альтернативы; уточняются при реализации каждого подэтапа.

Архитектурные альтернативы (occupancy, v3/FUNGI policy, sensor schema, item
categories, eating model, capacities) больше не открыты: они зафиксированы в
§2–§11.

## 16. Критерии приёмки Stage 05

1. Минимальная работающая растительная система: рост, биомасса/ткань, direct
   Eat, регенерация, смерть; видна в Viewer.
2. Sensors schema3 80/14 (plant present/edible) работают детерминированно;
   schema2 историческая; v2 snapshots отклоняются после v3.
3. Overlay uint16 с lifecycle/rebuild safety (generation не хранится и не сравнивается); Plant блокирует, Mycelium — нет.
4. Snapshot v3: header 128 B, directory entry 28 B, footer 8 B (точные поля/
   offsets §8.2); WORLD/ITEMS/PLANTS/SIMULATION/CONTROLLER, optional FUNGI
   policy; overlay/environment derived; v2 unchanged/rejected; no migration.
5. ItemKinds Fruit/Seed/Spore/Mushroom с согласованными категориями/decay/eat/
   germination; Seed/Spore не edible.
6. Environment derived из seed/tick/tuning; tuning сохранён/хэширован; без
   wall-clock/RNG.
7. Fixed-capacity, integer-only, no hot-path allocation; MCU-compatible.
8. Growth/Regeneration: взаимоисключающие режимы; любой повреждённый
   Stem/Leaf блокирует Growth; после полного восстановления остаток сгорает,
   Growth начинается не раньше следующего подходящего Flora tick; stalled
   `biomass==max` + damage принимается Snapshot validation.
9. Новые растения во Flora: occupancy немедленно, первая обработка — следующий
   Flora tick.
10. Обязательны независимые no-consumer Core baselines для Species A и B;
    consumer runs выполняются отдельно и не заменяют baselines.
11. Каждый подэтап: Viewer, screenshots, Windows package/Runtime acceptance.
12. Core tests, Clang, ASan/UBSan, MinGW, Windows package, `git diff --check`.
13. Uniform: target list только для растения в выбранной `probe-cell`; Root и
    другие растения исключены; Item-food success не выбирает растение, но
    counter всё равно инкрементируется; каждая processed Eat — ровно один
    increment; empty list также инкрементирует; `u32` wrap определён.

## 17. Следующий шаг

Численные значения Species A/B, Bite250, Growth/Regeneration и suitability
thresholds синхронизированы и FROZEN. Открытые вопросы §15 не меняют эти
значения. Phase 1.1 принята; Phase 1.2.1 принята. Phase 1.2.2.1–1.2.2.4
приняты, включая Windows Runtime 1.2.2.4. Phase 1.2.3.1–1.2.3.3 приняты,
включая Windows Runtime 1.2.3.3. Phase 1.2.4 (`Stage 05-B / Phase 1.2.4 —
Snapshot v3`) реализована через 1.2.4.1–1.2.4.5; 1.2.4.6 finalization/audit
evidence подготовлены и ожидают owner acceptance. Приняты владельцем 1.2.4.1,
1.2.4.2, 1.2.4.3 и 1.2.4.5 (Windows Runtime 1.2.4.5 проверен владельцем);
evidence для 1.2.4.4/1.2.4.4-T присутствуют. Следующий основной фокус после
принятия Stage 05-B — реальный neural inference и inference-driven поведение
организмов (roadmap direction; не начато).

## 18. Phase 1.2.1 implementation status

Реализовано в Core:

- фиксированный Plant registry (`kMaxPlants=32`) внутри `Simulation`;
- производный World overlay `uint16`: `0xFFFF` empty, plant refs
  `plant_slot*8+segment_index`;
- read-only World accessors `flora_ref`, `flora_type`, `plant_overlay_is_empty`;
- deterministic Species A/B initial spawn, atomic spawn/remove;
- Registry/overlay preflight rebuild/compare;
- Plant occupancy integration with Body/Item placement and soil stabilization;
- private version-aware v3 hash scaffolding; public v2 hash unchanged;
- v2 Snapshot representability rejection for plant/non-empty overlay state;
- static Desktop Viewer Plant rendering, selected-Plant panel and explicit
  manual spawn/remove controls.

Не реализовано в 1.2.1: Environment calculations, Flora update, Growth,
Regeneration, Plant sensors, Plant Eat/Uniform, Snapshot v3, fungi or
reproduction.

## 19. Phase 1.2.2 Environment implementation status

Реализовано и принято:

- Phase 1.2.2.1 — pure `derive_environment(seed, tick, tuning)` with integer
  triangle, day phase and exact PREP FNV-1a event hash;
- Phase 1.2.2.2 — `Simulation::environment()` derived from current seed, tick
  and tuning, without cache or mutation;
- Phase 1.2.2.3 — read-only ENVIRONMENT panel in the Desktop Viewer.

Phase 1.2.2.4 принята: `--capture-environment` produces real Viewer BMP
screenshots at tick 0 and tick 3000; evidence is stored under
`evidence/stage-05-b/phase-1.2.2.4/`. Documentation is updated in
`docs/architecture/DESKTOP_WORLD_VIEWER.md`. Windows Runtime confirmation was
provided by the owner.

Не реализовано в 1.2.2: plant growth/regeneration consumers, new climate
systems or Snapshot changes.

## 20. Phase 1.2.3.1 implementation status

Реализовано в Core:

- Flora update после Food Decay и до Physiology;
- saturating Plant `age_ticks` increment для живых растений;
- удаление zero-tissue Stem/Leaf, Compact и overlay ref rebuild;
- Plant death, очистка overlay и освобождение slot;
- Environment suitability consumer для Growth/Regeneration;
- Regeneration по FROZEN Stem/Leaf priority и budget/headroom rules;
- Growth biomass inflow, derived reserve, one full segment/tick, type rule;
- deterministic adjacent-cell selection;
- один `World::stabilize()` при изменении flora occupancy;
- Viewer отображает age, biomass, tissue, reserve, damage и segment
  composition;
- `--capture-flora` evidence at `evidence/stage-05-b/phase-1.2.3.1/`.

Phase 1.2.3.1 принята. Plant Eat, Uniform counter, plant sensors and Snapshot v3
were not part of 1.2.3.1.

## 21. Phase 1.2.3.2 implementation status

Реализовано в Core:

- persistent `Organism::uniform_attempt_counter` (u32, initialized to zero,
  cleared on removal, preflight rejects nonzero Free/Retired payloads);
- Plant Eat priority: Ground Food -> Carried Food -> Plant Uniform target;
- Uniform target list from only the plant in the probe cell, active edible
  Stem/Leaf segments in Compact order;
- pre-increment counter + organism Registry slot selection with `uint64_t`
  modular arithmetic;
- frozen Bite250, tissue/biomass mutation and nutrition formula;
- action cost only on successful Plant Eat; zero-bite/no-op still increments the
  counter exactly once;
- v3 hash includes active counters; public v2 hash unchanged;
- Snapshot v2 rejects nonzero active counters and restores counters as zero;
- Viewer displays selected organism Uniform attempts and actual Plant Eat
  effects;
- real `--capture-eat` evidence under `evidence/stage-05-b/phase-1.2.3.2/`.

Phase 1.2.3.2 принята. Plant sensors were not part of 1.2.3.2.

## 22. Phase 1.2.3.3 implementation status

Реализовано в Core:

- `Sensors::plant_present[8]` and `Sensors::plant_edible[8]`;
- Flora-aware `gather_sensors(Simulation, ...)`, while the World-only overload
  leaves plant channels zero;
- exact 0..255 edible normalization using frozen species capacity, with
  `max_available == 0` guarded before division;
- schema3 neural encoding channels 64..71 (present) and 72..79 (edible);
- Viewer Plant Sensors table with raw values and encoded schema3 values;
- `--capture-sensors` evidence under `evidence/stage-05-b/phase-1.2.3.3/`.

Phase 1.2.3.3 принята и проверена владельцем, включая Windows Runtime.
Подтверждены 599 Core tests, Desktop CTest, Windows MinGW package и Viewer
Plant Sensors evidence. Snapshot v3, fungi, seeds and reproduction are not
implemented at the time of Phase 1.2.3.3. (Snapshot v3 was subsequently
implemented in Phase 1.2.4.1–1.2.4.5; fungi, seeds and reproduction remain not
implemented.)

## 23. Phase 1.2.4 — Snapshot v3 status

**IMPLEMENTATION COMPLETE — 1.2.4.6 FINALIZATION/AUDIT PREPARED — AWAITING OWNER ACCEPTANCE**

Официальное название:

```text
Stage 05-B / Phase 1.2.4 — Snapshot v3
```

### 23.1 Approved subphases

- **1.2.4.1** — NWS3 container, version gate, header, directory, footer, CRC.
  - **IMPLEMENTED / OWNER-ACCEPTED**
- **1.2.4.2** — WORLD + ITEMS (1.2.4.2.1–1.2.4.2.4).
  - **IMPLEMENTED / OWNER-ACCEPTED**
- **1.2.4.3** — PLANTS + derived overlay reconstruction.
  - **IMPLEMENTED / OWNER-ACCEPTED**
- **1.2.4.4** — SIMULATION, tuning, seed and Uniform counter.
  - **IMPLEMENTED / EVIDENCE COMPLETE** (separate owner-acceptance record not found)
- **1.2.4.5** — CONTROLLER, full serialization and transactional restore.
  - **IMPLEMENTED / OWNER-ACCEPTED** (Windows Runtime owner-checked)
- **1.2.4.6** — Evidence, documentation, no-consumer baselines and Windows
  Runtime acceptance.
  - **EVIDENCE/FINALIZATION COMPLETE / AWAITING OWNER ACCEPTANCE**

Dependencies and boundaries remain as specified in the planning audit. Scope is
not expanded by this status freeze.

Historical note: 1.2.4.1 реализовал NWS3 container validation, version gate,
header/directory/footer CRC checks и `snapshot_measure_v3`; payload parsing was
deferred at that subphase. Subsequently 1.2.4.2–1.2.4.5 implemented
WORLD/ITEMS/PLANTS/SIMULATION/CONTROLLER serialization, cross-section
validation, derived overlay reconstruction, full internal transactional restore
and `state_hash_v3`. Production Snapshot API remains format-specific:
`snapshot_measure_v3`, `snapshot_validate_v3`, `snapshot_write_v2`. Generic
Snapshot APIs and public v3 writer/restore are absent; the full v3 restore is
internal and declared only in test headers
(`tests/snapshot_v3_controller_layout.h`). Historical v2
measure/validate/restore declarations remain test-only; public v3 reader rejects
v2. Full restore rejects a present FUNGI section (see §23.2.2). Evidence:
`evidence/stage-05-b/phase-1.2.4.*/` (including `phase-1.2.4.5/` and
`phase-1.2.4.6/`).

### 23.2 OWNER-APPROVED decisions

#### 23.2.1 Flora validation error — OWNER-APPROVED

Snapshot v3 API adds:

```cpp
SnapshotError::InvalidFlora
```

It is used for invalid serializable Plant state and Plant Registry/data
validation errors. Existing Snapshot v2 error codes and implementation remain
unchanged.

#### 23.2.2 Optional section handling — OWNER-APPROVED (FINAL)

Final approved Snapshot v3 directory-section policy:

1. Known required sections must be present and pass full validation.
2. The known optional section `FUNGI` may be absent.
3. Any unknown `section_id` is rejected.
4. Any nonzero directory-entry `flags` is rejected.
5. Every directory entry uses `flags = 0`.

There is no unknown-OPTIONAL section rule and no OPTIONAL flag bit. This final
policy replaces the earlier intent to skip unknown optional sections. It does
not change the frozen header/directory/footer layout: header 128 B, directory
entry 28 B, footer 8 B, and existing field placement/semantics remain fixed.
FUNGI remains a known optional section for the future 05-D phase and is not
implemented or serialized in Phase 1.2.4. Full v3 restore in Phase 1.2.4.5
rejects a present FUNGI section with `SchemaMismatch` (owner-approved) rather
than silently ignoring it.

#### 23.2.3 Viewer Save/Load UI — OWNER-APPROVED

Save/Load UI, file dialogs and Desktop persistence workflow are **not** part of
Phase 1.2.4. Allowed: Core Snapshot API, Core tests and read-only format/state
diagnostics if needed for acceptance.

#### 23.2.4 No-consumer baselines — OWNER-APPROVED

No-consumer baseline checks are part of final acceptance in 1.2.4.6, not early
implementation subphases. Record actual conditions/results; do not invent numeric
thresholds or performance requirements.

### 23.3 Additional frozen constraints

- NWS3, format version 3; header 128 B; directory entry 28 B; footer 8 B.
- Sections: WORLD, ITEMS, PLANTS, SIMULATION, CONTROLLER; FUNGI absent in
  Phase 1.2.4.
- Runtime capacities: 256 Items, 32 Plants, 8 segments/Plant, 128 neurons,
  192 synapses.
- Organism serialized record 91 B; `uniform_attempt_counter` at +87.
- SIMULATION 3104 B; PLANTS 2692 B.
- Explicit field serialization; no `memcpy`/`sizeof(struct)` serialization.
- Overlay and Environment are derived, not serialized; overlay is rebuilt after
  Plant validation.
- Restore uses staging and atomic replacement; target unchanged on any error.
- Snapshot v2 implementation/layout remains unchanged; after v3 cutover the
  public reader rejects v2; no v2→v3 migration.
- Core Snapshot API remains independent of filesystem, Desktop, SDL and OS.
- MCU persistence policy is unchanged.

### 23.4 State hash decision — OWNER-APPROVED / IMPLEMENTED

The owner approved the final `state_hash_v3` contract for Phase 1.2.4.5:
FNV-1a64 little-endian over the combined session hash (version 3, initialized,
config seed, `SIMU` + simulation sub-hash, `NEUR` + controller sub-hash). The
simulation sub-hash extends the existing `Simulation::state_hash()` with Active
Uniform counters, seed, Flora/Environment tuning and Plant Registry state in a
fixed order; the derived Plant overlay is excluded. The controller sub-hash
covers factory identity (0 = schema-3 default, 1 = schema-2 historical default),
factory seed, all 32 slots and the complete 128-neuron / 192-synapse capacity.
Exact field order and known vectors are recorded in
`evidence/stage-05-b/phase-1.2.4.5/STATE_HASH_V3.md` and in the implementation
plan §13.9. Public `Simulation::state_hash()`, `SimulationSession::state_hash()`
and `NeuralController::state_hash()` semantics are unchanged.
