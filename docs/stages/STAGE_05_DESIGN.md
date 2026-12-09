# Stage 05 — Plants, Fungi and Environment (Final Design Freeze)

**Статус:** FINAL DESIGN FREEZE (documentation-only). Реализация Stage 05-B не
начата. Commit не создавался.

Контрольная точка: branch `main`, HEAD
`c39caee069882e0f6847419a4316281f23c627e3` (Stage 04.6 принят).

Документ фиксирует окончательные архитектурные решения Stage 05 и отдельно —
tunable biological parameters, которые можно менять без изменения архитектуры,
форматов и контрактов.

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
- `Item`: 128 слотов, 1 предмет/клетку; `ItemCategory {Food, Material}`,
  `ItemKind {TestFood, TestMaterial}`; ItemValue: quantity, unit_mass,
  unit_nutrition, freshness, decay_per_tick.
- `Simulation::tick`: preflight → Sense → Decide → validation → Move →
  Interaction → stabilize → Food Decay → Physiology → Death → Removal → counter.
- `Sensors`: 8 направлений; 64 input channels исчерпаны.
- `Network`: default 64 input + 14 output = 78 neurons; 0 synapses; schema 2.
- `Simulation` **не хранит seed**; `Simulation::create` передаёт его в
  `World::create`; `tick` не имеет доступа к `SimulationSession::config_`.
- `build_default_network()` создаёт только Input/Output neurons без synapses;
  mutation/crossover в текущем Core отсутствуют.
- Snapshot v2: fixed sections, schema 2, Controller section 136096 B (96/192).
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
current v2 (96 neurons) = 32 * 4253 = 136096 B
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
- `PlantSegment` хранит: `x i16`, `y i16`, `kind u8`,
  `remaining_tissue_milli u16`, `flags u8`.
- Segment kinds:
  - **Root** (`0`): обязательный структурный, несъедобный, ткань 0;
  - **Stem** (`1`): обязательный структурный **и** съедобный;
  - **Leaf** (`2`): съедобный, необязательный.
- Инвариант: `Σ segment.remaining_tissue <= plant.biomass`; Root tissue = 0;
  Stem/Leaf tissue > 0 для живого сегмента (0 → сегмент удаляется).
- `plant_edible`/Eat используют `available = min(plant.biomass,
  segment.remaining_tissue)`. Отдельного segment.health нет.

### 3.2 Eat formula (окончательная)

```text
available = min(plant.biomass, segment.remaining_tissue)
bite      = min(kPlantBiteBiomassMilli, available)
plant.biomass            -= bite
segment.remaining_tissue -= bite
nutrition = milli_mul_div(bite, species.nutrition_per_1000_biomass, 1000)
organism.energy = clamp(organism.energy + nutrition, 0, max_energy)
```

- Всё integer-only; `kPlantBiteBiomassMilli` provisional `500`.
- Если `bite == 0` — no-op без action cost (basal всё равно).
- Item из съеденной ткани не создаётся; питание только через Eat.
- **Seed/Spore не участвуют** в этом пути (Material, несъедобны).

### 3.3 Сегменты, смерть, регенерация

- Leaf при `remaining_tissue == 0` удаляется.
- Stem при `remaining_tissue == 0` удаляется (разрушен).
- Root не удаляется поеданием.
- Растение живо, если есть **≥1 Root и ≥1 Stem**. Иначе — dead.
- Dead: все сегменты/ссылки очищаются в Flora update (после interactions),
  occupancy освобождается; Item из остатков в 05-B не создаётся.
- Регенерация (Flora update): если plant жив (Root+Stem) и environment
  подходит, `biomass_milli += growth_rate`, существующие Stem/Leaf получают
  ткань до cap; новые Leaf/Stem могут появляться в свободные соседние Empty-
  клетки по фиксированному порядку. Root не регенерируется.
- `plant.biomass` — общий живой запас; `remaining_tissue` — локальная
  съедобная часть. Рост/регенерация увеличивают оба согласованно, сохраняя
  инвариант.

### 3.4 Конфликты и порядок

- Target: probe-клетка `MoveDir`; приоритет ground Food Item → carried food →
  plant segment.
- Organisms обрабатываются ascending slot; состояние применяется немедленно;
  первый успешный ест, последующие видят уменьшенные biomass/tissue.
- Перед каждым Eat ссылка overlay → сегмент пере-разрешается; если сегмент уже
  удалён/растение мертво — no-op.
- Двойного потребления нет; результат детерминирован ascending-slot first-wins.
- Смерть растения не очищает overlay посреди interaction-фазы; overlay
  очищается в Flora update, но Edible=0 сразу после истощения.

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
- `plant_edible[dir] = (available * 255 + max_available/2) / max_available`,
  clamp 0..255; 0 если нет plant/сегмент несъедобен (Root)/tissue=0/biomass=0.
  `max_available = species.max_segment_tissue_milli` (>0).
- Отсутствие/мёртвое растение: `present=0`, `edible=0`.

### 4.2 Neural encoding

- Schema3 channels: **64–71 = plant_present**, **72–79 = plant_edible**.
- `present`: `0→0`, `1→256`.
- `edible`: `value ∈ 0..255 → (value*256 + 127)/255`, clamp 256.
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
- Overlay ref не хранит generation. Безопасность обеспечивается тем, что
  overlay — **derived cache**, а не источник истины:
  - освобождение plant/fungus slot разрешено только после удаления всех его
    сегментов и очистки всех overlay refs;
  - новый объект получает только Free slot; overlay refs на Free slots
    запрещены;
  - preflight **перестраивает** overlay из Active registries (ascending
    slot/segment) и сравнивает с текущим; mismatch = `InvalidFlora`
    (детерминированный отказ, caller останавливает tick);
  - Snapshot restore не читает overlay, а перестраивает его из PLANTS/FUNGI и
    валидирует;
  - stale ref после reuse slot поэтому невозможен: ref не переживает rebuild;
    если он всё же появится, rebuild/compare обнаружит.
- Альтернатива при требовании хранимой generation: 32-bit cell
  (`type:2, slot:5, generation:16, segment:7`, 2 bits reserved) = 4 B/cell
  (4 MiB max). Не рекомендуется: uint16 + derived/rebuild достаточен и
  экономнее.

### 5.2 Rebuild и invariants (preflight/restore)

Rebuild: ascending Active plants/fungi slots, ascending segment index; записать
ref; duplicate cell/ref → invalid. Проверки:
- every ref in valid range or `0xFFFF`;
- referenced slot Active и сегмент существует, координаты совпадают с клеткой;
- каждый Active segment встречается ровно один раз;
- Plant refs: базовая клетка `Empty`; нет body/ground Item на клетке;
- Plant и Mycelium не делят клетку (первая версия);
- Mycelium refs не влияют на физику;
- Snapshot restore отвергает duplicate segments/out-of-bounds/Plant-on-Soil.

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
  (0..1000). Integer triangle/periodic functions + stateless hash от
  `(seed, tick)` для осадков; без FP.
- Provisional `EnvironmentTuning` (tunable): `day_cycle_ticks=6000`,
  `temperature_base_milli=18000`, `temperature_amplitude_milli=5000`,
  `humidity_base_milli=550`, `humidity_amplitude_milli=150`,
  `precipitation_period_ticks=9000`, `precipitation_intensity_milli=300`.
- `EnvironmentTuning` и `FloraTuning` сохраняются в Snapshot v3 (секция
  SIMULATION) и входят в state hash; Environment state — производное.
- Влияние на биологию — через plant/fungus growth thresholds/rates; exact
  coefficients tunable.

## 7. ItemKind: категории, decay, eat, germination

| Kind | Category | Nutrition | Freshness / decay | Eat | Food Decay | Germination |
|---|---|---|---|---|---|---|
| Fruit | Food | >0 | freshness 0..1000; decay>0 | да | да | нет |
| Mushroom | Food | >0 | freshness 0..1000; decay>0 | да | да | нет |
| Seed | Material | 0 | freshness = viability/countdown 0..1000; decay_per_tick = germination rate 0..1000 | **нет** | **нет** | да (Flora phase) |
| Spore | Material | 0 | freshness = viability/countdown 0..1000; decay_per_tick = spread/germination rate 0..1000 | **нет** | **нет** | да (fungus, 05-D) |

- `item_value_is_valid` расширяется per-kind: TestMaterial остаётся strict
  (freshness=1000, decay=0); Seed/Spore Material допускают freshness/decay в
  0..1000 как seed/spore viability/germination, nutrition=0.
- `is_food` остаётся `category == Food && quantity > 0`, поэтому Seed/Spore
  несъедобны; Fruit/Mushroom — Food и участвуют в Food Decay/Eat/Inventory.
- Seed/Spore germination обрабатывается Flora phase (не Food Decay); прогресс
  идёт только в подходящих условиях; при успехе Item удаляется, создаётся
  plant/fungus; при неуспехе — Item остаётся/удаляется по документированному
  правилу (tunable).
- Seed/Spore can be carried/transported через Inventory/Pickup/Drop.
- ItemValue layout не меняется; semantics Seed/Spore freshness/decay
  документируется.

## 8. Snapshot v3

### 8.1 Политика версий

- v2 binary layout **не меняется**.
- После введения v3 reader принимает только v3; v2 отклоняется
  (`UnsupportedVersion`); v2→v3 migration отсутствует; v1 не поддерживается.
- v3 вводится в 05-B при первом постоянном plant state.
- Overlay и Environment **вычисляются**, не сериализуются.
- `FloraTuning` и `EnvironmentTuning` сохраняются (в SIMULATION) и входят в
  hash.
- Controller section: 128 neurons / 192 synapses (148384 B).

### 8.2 Section directory (окончательные правила)

- Little-endian; directory entry 32 B:
  `section_id u16, flags u16, offset u64, size u64, crc32 u32, reserved u32`.
- Header содержит `section_count u16`, `directory_offset u64`,
  `directory_size u64`, schema input/output=3, magic `NWS3`, version=3.
- Offsets/sizes — u64 от начала файла; секции не пересекаются, не выходят за
  total_size; offset+size без overflow.
- Дублирующиеся `section_id` запрещены; `flags=0`, `reserved=0`.
- Каждая секция имеет CRC32/ISO-HDLC по своим байтам; footer/общий checksum —
  CRC32 по всем байтам до footer (или эквивалентный общий CRC).
- Обязательные секции: `WORLD`, `ITEMS`, `PLANTS`, `SIMULATION`, `CONTROLLER`.
- Неизвестная `section_id` **отклоняется** (`UnsupportedVersion`/
  `SchemaMismatch`); opaque bytes не сохраняются и не пропускаются молча.
- Отсутствующая обязательная секция → ошибка. Лишние/пересекающиеся секции →
  ошибка.

### 8.3 Секции

- `WORLD`: cells u8 (Empty/Soil), body slots/active bodies (как v2). Overlay не
  сериализуется.
- `ITEMS`: item slots (layout как v2, 38 B/slot) + active_items; новые kinds
  через те же поля. `kMaxItems = 256` — фиксированный технический лимит Snapshot v3.
- `PLANTS`: plant slots (см. §3), tuning в SIMULATION.
- `SIMULATION`: tick u64, PhysiologyTuning (84 B), **FloraTuning**,
  **EnvironmentTuning**, active_organisms u32, 32 organism slots (как v2).
  Точные размеры tuning-блоков фиксируются при реализации; они сохраняются и
  хэшируются.
- `CONTROLLER`: 32 slots × 4637 B = 148384 B; schema 3.
- `FUNGI`: **не создаётся в 05-B**.

### 8.4 FUNGI policy (окончательная)

- 05-B/05-C **не создают** FUNGI section.
- 05-D добавляет **known optional section `FUNGI` в v3**, не меняя layout и
  семантику существующих секций. Reader, поддерживающий FUNGI, принимает v3 с
  ней и без неё (missing = пустая грибница). Reader без FUNGI-safe
  отклоняет v3 с неизвестной секцией.
- Любое изменение существующих секций/required set/семантики формата → **v4**.
  Это финальная политика, а не открытый выбор.

### 8.5 Saved / derived

- Saved: config seed/log_level/dims; physiology/flora/environment tuning;
  World cells/body slots; Items; Plant registry/segments (biomass/tissue);
  Simulation organisms/inventory/fatigue/tick; Controller schema3.
- Derived: occupancy overlay (rebuild из PLANTS/[FUNGI]); Environment
  (seed/tick/tuning); plant stage/edible; sensors/Viewer stats; state hash.
- Validation: canonical slots; plant segments unique/in-bounds; Plant only on
  Empty; no body/ground Item on Plant; duplicate/overlay mismatch rejected;
  item kinds; schema3; tuning valid; v2 rejection; atomic staging/swap.

## 9. Tick order

1. Preflight (ownership, flora registries, overlay rebuild/compare).
2. Environment derive (`seed_`, `tick_count_`, tuning).
3. Sense (Flora-overload; plant channels).
4. Decide.
5. Validate ActionCommand.
6. Move (Plant blocks; Mycelium does not).
7. Interaction Eat/Pickup/Drop/Rest (Item-food first, then plant tissue;
   Seed/Spore not eaten).
8. Deferred stabilize.
9. Food Decay (Food Items).
10. Flora update: plants ascending id → segments (growth/regen/seed
    germination; new Items full freshness); fungi in 05-D.
11. Physiology.
12. Death marking.
13. Removal (death inventory).
14. Tick counter.

Конфликты ascending id first-wins; изменения применяются сразу; plant death
очищает overlay в Flora update; новые Items не портятся в tick создания;
wall-clock/FPS не влияют.

## 10. Детерминизм и RNG

- Ascending slot order: plants, segments, fungi, Items, organisms.
- Ветер/вероятности — stateless hash `(seed_, tick_count_, entity_id,
  event_index, cell)`; без persistent RNG state.
- Overflow capacity — deterministic no-op/documented; новые объекты в первый
  Free slot ascending; нет слота — нет создания.
- Environment — чистая derived функция; RNG state не сохраняется.

## 11. Лимиты и память

| Лимит | Значение | Memory (оценка) |
|---|---:|---:|
| `kNeuralInputChannels` | 80 | NeuralInputs 160 B |
| `kMaxNeuronsPerNetwork` | 128 | Neuron array 1536 B/network |
| `kMaxSynapsesPerNetwork` | 192 | Synapse array 3072 B/network |
| Controller section | 148384 B | +12288 B vs v2 |
| `kMaxPlants` | 32 | Plant slot ~84 B × 32 ≈ 2.7 KB |
| `kMaxPlantSegments` | 8/plant (256) | входит в plant slots |
| `kMaxFungi` | 32 (05-D) | ~2–3 KB |
| `kMaxMyceliumSegments` | 16/colony (512, 05-D) | ~4 KB |
| `kMaxItems` | 256 (fixed for v3) | +~4.9 KB ITEMS vs v2 128 |
| Occupancy overlay | `uint16 × cell_count` | 2 B/cell (max 2 MiB PC) |

- Overlay/Evironment не сериализуются; overlay перестраивается.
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

- Результат: 1–2 вида растений, стадии, биомасса/ткань, рост/конкуренция,
  direct Eat/regen/death, plant sensors, derived Environment, Snapshot v3.
- Core: PlantRegistry/Segment, overlay uint16, growth/regen, Eat tissue,
  Simulation seed_, Flora/Environment tuning, Sensors schema3.
- Desktop: plants/stage/biomass/tissue, selected plant, sensors, stats, ambient
  diagnostics.
- Tests: growth determinism, cell conflicts, unified bite formula, sensor
  formulas, death/regen, no Item from eaten tissue/no hidden energy,
  overlay rebuild/generation safety, snapshot v3 roundtrip/corruption/replay,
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

## 14. Tunable biological parameters (без изменения архитектуры)

Можно менять, не меняя формат/контракты (после фиксации defaults):
- plant species count/типы в рамках enum (1–2 для 05-B);
- `max_biomass_milli`, `max_segment_tissue_milli`;
- `kPlantBiteBiomassMilli`, `nutrition_per_1000_biomass`;
- growth/regen rates, leaf/stem thresholds, seed/spore viability/germination
  rates;
- environment amplitudes/periods/intensity/thresholds;
- вероятностные пороги spread (в рамках stateless hash);
- demo initial plant counts/распределение (если не меняет capacity/format).

Не являются свободно tunable без изменения архитектуры/формата:
`kNeuralInputChannels`, schema counts, `kMaxNeuronsPerNetwork`,
`kMaxSynapsesPerNetwork`, `kMaxPlants/Segments/Fungi`, `kMaxItems`, record
layouts, section format, ItemKind enum, overlay layout, required structural
segment rules.

## 15. Оставшиеся открытые вопросы (только tuning)

Фиксированные технические лимиты Stage 05: `kNeuralInputChannels=80`,
`kNeuralOutputChannels=14`, `kMaxNeuronsPerNetwork=128`,
`kMaxSynapsesPerNetwork=192`, `kMaxPlants=32`, `kMaxPlantSegments=8`,
`kMaxFungi=32`, `kMaxMyceliumSegments=16`, `kMaxItems=256`. Их изменение
меняет формат Snapshot/память и поэтому не является свободной балансировкой.

Открытыми остаются только численные значения tuning из §14:
1. Species stats: `max_biomass_milli`, `max_segment_tissue_milli`;
2. `kPlantBiteBiomassMilli`, `nutrition_per_1000_biomass`;
3. growth/regen rates, leaf/stem thresholds, seed/spore viability/germination;
4. environment amplitudes/periods/intensity/thresholds;
5. demo-распределение растений (в пределах capacity, без изменения формата).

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
3. Overlay uint16 с rebuild/generation safety; Plant блокирует, Mycelium — нет.
4. Snapshot v3: WORLD/ITEMS/PLANTS/SIMULATION/CONTROLLER, optional FUNGI policy;
   overlay/environment derived; v2 unchanged/rejected; no migration.
5. ItemKinds Fruit/Seed/Spore/Mushroom с согласованными категориями/decay/eat/
   germination; Seed/Spore не edible.
6. Environment derived из seed/tick/tuning; tuning сохранён/хэширован; без
   wall-clock/RNG.
7. Fixed-capacity, integer-only, no hot-path allocation; MCU-compatible.
8. Каждый подэтап: Viewer, screenshots, Windows package/Runtime acceptance.
9. Core tests, Clang, ASan/UBSan, MinGW, Windows package, `git diff --check`.

## 17. Следующий шаг

Согласовать численные tuning-значения §14/§15, затем начать 05-B. Реализацию
не начинать до отдельного подтверждения.
