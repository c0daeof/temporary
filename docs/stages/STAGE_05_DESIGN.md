# Stage 05 — Plants, Fungi and Environment (Design Freeze)

**Статус:** DESIGN FREEZE (уточнён после архитектурного согласования).
Реализация не начата. Commit не создавался.

Контрольная точка: branch `main`, HEAD
`c39caee069882e0f6847419a4316281f23c627e3` (Stage 04.6 принят).

## 0. Согласованные решения (зафиксированы)

1. Сенсорная архитектура расширяется минимально необходимыми каналами для
   растений/грибницы.
2. Организмы непосредственно поедают живую растительную ткань.
3. Поедание уменьшает биомассу/здоровье растения и даёт организму питание.
4. Плоды, семена, споры и другие отделяемые ресурсы — обычные Items
   (Inventory/Pickup/Drop/Eat/Decay).
5. Растения и грибницы — отдельные структуры Core, не Items.
6. Snapshot v3 вводится при первом новом постоянном состоянии флоры;
   Snapshot v2 не меняется и после перехода отклоняется; миграции v2→v3 нет.
7. Никаких фиктивных секций Snapshot для ещё не существующих структур.
8. Первый вариант: ограниченное число видов растений, базовые стадии роста,
   биомасса, здоровье, размножение семенами.
9. Грибница — отдельный этап после базовых растений.

## 1. Аудит текущего состояния

### 1.1 Фактические подсистемы

- `World`: `CellType {Empty=0, Soil=1}`; cells `std::vector<CellType>`;
  `stabilize`/`blocks_soil`/`can_place_body` знают только terrain, Items и
  Bodies. Overlay флоры отсутствует.
- `Body`: 64 слота, организмы 3×3; тела блокируют грунт/движение.
- `Item`: 128 слотов, 1 предмет на клетку; `ItemCategory {Food, Material}`,
  `ItemKind {TestFood, TestMaterial}`; `ItemValue` (quantity, unit_mass,
  unit_nutrition, freshness, decay_per_tick); Items блокируют тела/грунт;
  carried Items невидимы и хранят старые координаты.
- `item_value_is_valid`: Food nutrition>0; Material nutrition=0,
  freshness=1000, decay=0; freshness/decay ≤1000.
- `Simulation::tick`: preflight → Sense → Decide → validation → Move →
  Interaction (Eat/Pickup/Drop/Rest) → deferred stabilize → Food Decay →
  Physiology → Death marking → Removal → tick counter. Environment нет.
- `Sensors`: 8 probe-направлений terrain/body/item/food/freshness, body pos,
  supported, last_intent, energy/health/fatigue/carried/age/alive.
- `NeuralInputs`: `kNeuralInputChannels=64`; каналы 0–63 заняты:
  0–7 OOB, 8–15 soil, 16–23 body, 24 supported, 25–33 intent, 34–38
  physiology/load, 39 reserved, 40–47 item present, 48–55 item food,
  56–63 item freshness. Свободных каналов нет.
- `Network`: `kMaxNeuronsPerNetwork=96`, `kMaxSynapsesPerNetwork=192`,
  schema v2 = 64 input / 14 output; default network = 78 neurons.
- `Snapshot v2`: header 128 B; World (`1364+cell_count`), Items (4868),
  Simulation (2880), Controller (136096), footer CRC; schema 2; v1 rejection.
- `state_hash`: World cells/bodies/items, Simulation tuning/tick/organisms/
  inventory, Controller, session.
- Desktop `WorldView`: terrain, cave, Items (Food/Material), organisms.
- RNG: только генерация World/NeuralFactory; Simulation RNG state нет.

### 1.2 Ограничения

- Fixed-capacity, hot path без dynamic allocation; World cells — единственный
  существующий динамический буфер мира.
- Core без OS/filesystem/Desktop/MCU SDK; Snapshot PC-only.
- Integer-only, ascending slot order, без wall-clock.
- Snapshot v2 binary layout не меняется; v1 не поддерживается.
- Существующая биология меняется только по согласованным решениям выше.

### 1.3 Проблемы, требующие решения в реализации

1. Нет occupancy для статических структур; нужен отдельный слой или
   расширение CellType.
2. Нет каналов сенсоров для растений; 64 канала исчерпаны → нужен schema 3.
3. Нет environment; для Stage 05 достаточно детерминированной глобальной
   модели, вычисляемой из seed/tick (без отдельного сохраняемого state).
4. Нет постоянного состояния флоры → Snapshot v3 при первом plant state.
5. Нет ItemKind для плодов/семян/спор/грибов.
6. Общий `kMaxItems=128` может быть тесен.

## 2. Сенсоры и нейросеть (schema 3)

### 2.1 Минимальный набор новых сигналов

Добавляются **только** каналы растений; грибница сенсоров в первой версии не
получает, потому что запланированные взаимодействия с ней идут через
Mushroom/Spore Items и существующие item-каналы. Прямое поедание мицелия не
планируется. Если оно появится позже — отдельное расширение schema.

| Каналы | Сигнал | Смысл | Range | Нормализация |
|---|---|---|---|---|
| 64–71 | `plant_present[dir]` | в probe-клетке направления есть живой сегмент растения | 0/1 (Q8.8 0/256) | 256 если есть, иначе 0 |
| 72–79 | `plant_edible[dir]` | доступная съедобная биомасса сегмента | 0..256 Q8.8 | `(edible*256 + max/2)/max`, clamp 256 |

- `dir` — существующий порядок `kSensorDirections`; направление/относительное
  положение кодируется самим индексом канала, отдельный канал направления не
  нужен.
- Условие получения: probe-клетка в границах и overlay = Plant, сегмент жив,
  здоровье >0; `plant_edible` = нормализованный `min(biomass, segment_health)`
  относительно `max_biomass`/`max_segment_health`.
- Отсутствие объекта/мёртвое растение/несьедобная стадия: `present=0`,
  `edible=0`.
- Стоимость: 8 O(1) lookup по overlay + owner ref (без полного сканирования
  registry); без аллокаций.
- Необходимость: обязательна для 05-B (поиск/поедание растения). Грибница —
  не обязательна; откладывается.

### 2.2 Точное изменение размеров

- `kNeuralInputChannels`: **64 → 80**.
- `NeuralInputs`: `std::array<NeuralValue, 80>`.
- `kNeuralOutputChannels`: 14 без изменений.
- `kMaxNeuronsPerNetwork`: 96 без изменений; default network
  80 input + 14 output = **94 нейрона** (2 слота запаса); synapses 192.
- Схема сети: **(input 3, output 3)** — обе версии поднимаются, т.к. меняется
  входной контракт.
- `NeuralController::state_hash`: `kControllerHashSchemaVersion` **2 → 3**.
- `Network::validate`/`input_channel_count`/`valid_channel`: поддержка schema 3
  (80/14); active use — только schema 3. Schema 1/2 остаются историческими и не
  используются контроллером Stage 05.
- `Sensors`: добавляются `std::uint8_t plant_present[8]`,
  `std::uint8_t plant_edible[8]` (0..255, как item_freshness; encode в Q8.8).
- `gather_sensors`: нужен read-only доступ к флоре. Рекомендуется overload
  `gather_sensors(const World&, const Flora&, const Organism&, Sensors&, tuning)`
  и сохранить существующий overload без Flora (пустая флора) для старых
  тестов/standalone. `Simulation::tick` использует Flora-overload.
- Влияние: controller/factory tests (64/14, 78 neurons), neural_io channel
  counts, Snapshot v3 schema3, Desktop expected counts; v2 snapshots с schema2
  отклоняются после v3. Config остаётся прежним; новые tuning — default-
  совместимые.

## 3. Непосредственное поедание живой растительной ткани

### 3.1 Выбор цели

1. `ActionKind::Eat` с `MoveDir`; probe-клетка = `body.center + 2*dir`
   (существующая Eat-геометрия).
2. Приоритет: существующий ground food Item → существующий carried food →
   живой растительный сегмент в probe-клетке. Это сохраняет Stage 04
   поведение и добавляет plant-ветку только при отсутствии Item-цели.
3. `MoveDir::None` не может есть растение (нужен probe-клетка); carried food
   поведение не меняется.
4. Допустимость: plant жив, сегмент kind ∈ edible (stem/leaf), `health > 0`,
   `biomass > 0`, клетка занята Plant overlay.

### 3.2 Расчёт поедания (integer-only, provisional)

- `bite = min(plant.biomass, kPlantBiteBiomassMilli)`; `kPlantBiteBiomassMilli`
  provisional `500` (0.5 биомасс-единицы; обоснование — половина типичного
  сегмента/небольшой кусок, не мгновенное уничтожение).
- `segment_damage = bite` (health units); `segment.health -= segment_damage`
  (clamp 0); `plant.biomass -= bite`.
- `nutrition = milli_mul_div(bite, plant_species.nutrition_per_1000_biomass,
  1000)`; energy += nutrition, clamp `max_energy`. Значения provisional:
  `nutrition_per_1000_biomass` ≈ 3000 (примерно 1.5× существующей food-единицы
  на половину биомассы; уточняется при балансировке).
- Нет создания Item из съеденной ткани. Нет скрытой энергии: питание только
  через это действие.
- `ate` flag устанавливается только при `bite > 0`; иначе no-op без action cost
  (basal всё равно).
- Если `segment.health == 0` — сегмент удаляется; если у plant не осталось
  структурных (root/stem) сегментов или `health == 0` — plant помечается dead;
  occupancy очищается в Flora update (после interactions), чтобы не менять
  физику посреди interaction-фазы.
- Восстановление: в Flora update при живом растении, наличии root/stem и
  подходящем environment `biomass += regen`, `segment.health += regen`,
  clamp по max; мёртвое растение не восстанавливается.
- Конфликты/детерминизм: organisms ascending slot; состояние изменяется сразу;
  первый успешный ест, последующие видят уменьшенную биомассу/health и
  получают no-op при 0. Двойного потребления нет; результат не зависит от
  порядка, кроме явного ascending-slot first-wins.

## 4. Физика и occupancy (точные правила)

Рекомендуется отдельный **occupancy overlay** в World (по одному
`uint8`-клеточному ref + kind, либо `kind + owner slot/segment`), базовый
`CellType` сохраняется.

| Объект / клетка | Empty | Soil | Plant | Mycelium |
|---|---|---|---|---|
| Plant growth target | разрешено | **запрещено** | нет | нет (взаимоисключение) |
| Mycelium growth | разрешено (overlay) | разрешено (overlay) | нет | нет |
| Body placement/move | да | нет | **блокирует** | **не блокирует** |
| Ground Item placement | да | нет | **запрещено** | разрешено (не блокирует) |
| Falling soil | проходит/падает | — | **блокирует** (plant — опора) | **не блокирует**, soil падает сквозь/в клетку |
| Plant death/release | overlay снимается, клетка снова Empty; soil может упасть на следующем stabilize | — | — | — |

- Plant занимает только Empty; не заменяет Soil и не растёт в Soil.
- Mycelium — биологический overlay; **никогда** не является физической опорой
  и не блокирует тела/Items/soil.
- Plant и Mycelium не делят клетку в первой версии.
- Plant-клетка блокирует падающий грунт (растение — опора); после гибели
  overlay снимается, и существующий `stabilize` детерминированно решает
  падение грунта.
- Overlay — производная от Flora registries; на restore перестраивается из
  сохранённых сегментов и валидируется, отдельно не сериализуется (см. §5).

## 5. Snapshot v3

### 5.1 Когда вводится

Snapshot v3 вводится в **05-B** — при первом постоянном состоянии растений
(plant registry + sensors schema3). До этого environment вычисляется из
seed/tick и не требует v3. v2 binary layout не меняется; после введения v3
reader принимает только v3, v2 отклоняется (`UnsupportedVersion`), миграции
нет.

### 5.2 Структура (provisional)

- Magic `NWS3`, format_version=3, header с section directory
  (`section_id u16`, `flags u16`, `offset u64`, `size u64`, `crc32 u32`,
  `reserved u32`), schema input/output=3.
- Обязательные секции: `WORLD`, `ITEMS`, `PLANTS`, `SIMULATION`, `CONTROLLER`.
- `WORLD`: cells `u8` (Empty/Soil), body slots/active bodies (как v2).
  Overlay **не сериализуется** — перестраивается из `PLANTS`/`FUNGI`.
- `ITEMS`: item slots (layout как v2, 38 B/slot) + active_items; новые
  ItemKind значения используют те же поля; `kMaxItems` provisional 256
  (если согласовано), иначе 128 с contention.
- `PLANTS`: plant tuning header + plant slots:
  `state u8, generation u32, species u8, flags u8, age_ticks u32,
  biomass_milli i32, max_biomass_milli i32, health_milli i32,
  max_health_milli i32, segment_count u8,
  segments[8] {x i16, y i16, kind u8, health_milli i32, flags u8}`.
  Stage и edible-классификация — производные (вычисляются из age/biomass/
  health/species и не хранятся как истина).
- `SIMULATION`: tick, 21 tuning, organism slots/inventory/fatigue (как v2).
- `CONTROLLER`: 32 controller slots, 96 neurons/192 synapses (как v2), но
  schema=3.
- `FUNGI`: **не создаётся в 05-B** (фиктивная секция запрещена). В 05-D
  рекомендуется добавить optional section `FUNGI` через section directory
  (v3 остаётся v3; старые v3 без FUNGI остаются читаемыми, новые с FUNGI
  отклоняются старыми reader'ами). Альтернатива — v4; требует согласования.
- `ENVIRONMENT`: не сериализуется; day phase/temperature/humidity/
  precipitation вычисляются из `config.seed` и `tick_count` детерминированно.
  Если позже понадобится сохраняемое weather-state — новый version/секция.

### 5.3 Сохраняемое / вычисляемое / производное

- Сохраняется: config seed/log_level/dims; tuning; World cells/body slots;
  Items; Plant registry/segments (primitives); Simulation organisms/inventory/
  fatigue/tick; Controller schema3 networks.
- Вычисляется при восстановлении: occupancy overlay из plant/fungi segments;
  `plant.stage`/edible из biomass/health/age; environment из seed/tick.
- Производное: sensor values, Viewer colors, stats, state hash (вычисляется).
- Validation: canonical free/retired slots; plant segments unique/in-bounds;
  plants only on Empty; no body/ground item on Plant cells; biomass/health
  ranges; overlay consistency after rebuild; item kinds valid; schema3;
  controller/network validation; environment derivation; v2 rejection.
- `state_hash`: World (cells/bodies/items + overlay rebuilt), Plants, Simulation,
  Controller, session. Новые поля меняют hash — ожидаемо (v3).

## 6. Предлагаемый порядок tick

1. Preflight (ownership, flora registries, overlay consistency).
2. Environment derive/update (из seed/tick; без сохранения).
3. Sense (Flora-overload; plant channels).
4. Decide.
5. Validate ActionCommand.
6. Move (Plant блокирует; Mycelium нет).
7. Interaction Eat/Pickup/Drop/Rest: Item-food приоритет, затем plant tissue.
8. Deferred stabilize.
9. Food Decay существующих Items.
10. Flora update: plants ascending id → segments;рост/регенерация/плодоношение/
    germination (05-C); новые Items получают полную freshness; Fungi (05-D).
11. Physiology.
12. Death marking.
13. Removal (death inventory).
14. Tick counter.

Конфликты: ascending id first-wins; изменения применяются сразу; plant death
очищает overlay в Flora update; новые Items не портятся в tick создания;
wall-clock/FPS не влияют.

## 7. Детерминизм и RNG

- Порядок: plants by slot, segments by index; fungi by slot; items by slot;
  organisms ascending slot.
- Ветер/вероятности — stateless deterministic hash
  `(config.seed, tick_count, entity_id, event_index, cell)`; без persistent
  RNG state. Это упрощает Snapshot v3 и replay.
- Overflow capacity: детерминированный no-op/отказ создания; документируется.
- Новые Items/сущности — первый свободный слот ascending; нет слота → нет
  создания.

## 8. Лимиты и память (provisional)

| Лимит | Значение | Оценка | Примечание |
|---|---:|---:|---|
| `kMaxPlants` | 32 | ~80 B × 32 ≈ 2.5 KB | технический |
| `kMaxPlantSegments` | 8/plant (256) | ~10 B × 256 ≈ 2.5 KB | технический |
| `kMaxFungi` | 32 (05-D) | ~2 KB | отдельный этап |
| `kMaxMyceliumSegments` | 16/colony (512, 05-D) | ~4 KB | overlay non-blocking |
| `kMaxItems` | 128 → 256 (предложение) | +~4.9 KB v3 | fruits/seeds/spores |
| Occupancy overlay | cell_count × (kind+owner) | +2–3 B/cell (PC) | не сериализуется |

Worst-case: overlay + fixed registries, без hot-path allocation. MCU: меньшие
лимиты/мир, Snapshot не используется. Overflow — documented no-op.

## 9. Snapshot v3 / конфигурации / совместимость

- `PhysiologyTuning` не расширяется plant-полями; вводятся отдельные
  `FloraTuning`/`EnvironmentTuning` с default-значениями; Session config
  расширяется additive (defaults сохраняют старое поведение). v3 хранит
  flora tuning для воспроизводимости; environment tuning — compile-time
  defaults/derived.
- Старые config-файлы (`seed`, `log_level`, dims) продолжают работать.
- Controller schema3; старые schema1/2 сети не используются; Snapshot v2
  отклоняется после v3.
- v1 не поддерживается; миграции нет.

## 10. Разбиение Stage 05 (пересмотрено)

### 05-B — Minimal Plant System (первый работающий ресурс)

- Результат: ограниченный набор видов растений (например, 2), стадии, биомасса,
  здоровье, рост, конкуренция за клетки; организмы видят и едят живую ткань;
  восстановление после частичного поедания.
- Core: `PlantId/PlantRegistry/PlantSegment`, occupancy overlay Plant, growth/
  maintenance/competition, direct Eat plant tissue, Environment derived,
  Sensors schema3, `FloraTuning`/`EnvironmentTuning` defaults.
- Desktop: растения по стадиям/биомассе/health, selected plant panel, stats,
  ambient diagnostics.
- Snapshot: **v3** (WORLD/ITEMS/PLANTS/SIMULATION/CONTROLLER); overlay derived;
  environment derived; v2 rejected.
- Tests: growth determinism, cell conflicts, direct eating/partial/regrow/death,
  no hidden energy/no Item from eaten tissue, sensor channels/normalization,
  snapshot v3 roundtrip/corruption/replay, v2 rejection.
- Windows: package, plant growth/eating visible, screenshots
  `evidence/stage-05-b/`.
- Зависимость: согласование v3/schema3/overlay.

### 05-C — Plant Reproduction & Dispersal

- Результат: плоды/семена как Items; производство, ветер/осыпание/перенос
  организмами, germination в новые растения.
- Core: новые ItemKind (Fruit/Seed), production/germination, wind deterministic
  events, Inventory transport; Food Decay integration.
- Desktop: fruits/seeds colors, new plants, stats, selected resource.
- Snapshot: v3 Items (same layout, new kinds); plant registry; no new section.
- Tests: production only in free cells, no duplication, transport/drop/
  germinate, wind determinism, item capacity/overflow, decay, replay.
- Windows: package, fruit/seed lifecycle visible, screenshots
  `evidence/stage-05-c/`.

### 05-D — Fungi

- Результат: mycelium growth/colonies/spores/mushrooms; mycelium non-blocking;
  mushrooms/spores as Items; конкуренция.
- Core: `FungusId/FungusRegistry/MyceliumSegment`, Mycelium overlay
  (non-blocking), spore/mushroom ItemKinds, spread.
- Desktop: mycelium/colonies/spores/mushrooms, selected colony, stats.
- Snapshot: optional `FUNGI` section in v3 (recommended) или v4 — согласовать;
  no fictitious section in 05-B.
- Tests: growth/colony/spore determinism, no physical support/blocking,
  competition, overflow, Eat mushroom, snapshot/replay.
- Windows: package, colony/spread visible, screenshots `evidence/stage-05-d/`.

### 05-E — Ecosystem Integration & Acceptance

- Результат: plants/fungi/items/environment совместно, баланс/soak,
  отсутствие hidden energy, полная диагностика.
- Core: без новых биологических механизмов; фиксация tuning/limits.
- Desktop: полная экосистема, статистика, выбор plant/fungus/resource,
  deterministic capture.
- Snapshot: v3 (с FUNGI при 05-D) roundtrip/replay.
- Tests: long deterministic soak, cross-subsystem invariants, replay,
  resource/population stats.
- Windows: runnable package, long-run stability, screenshots
  `evidence/stage-05-e/`.

## 11. Viewer — обязательное отображение

- Каждый подэтап: реальные данные Core, без фальшивой анимации.
- 05-B: Plant cells/segments (цвет по stage/health), biomass/health в selected
  panel, plant stats, ambient diagnostics.
- 05-C: Fruits/seeds (Item colors), новые растения, seed/fruit stats,
  germination events.
- 05-D: Mycelium/colonies (overlay), mushrooms/spores, colony panel/stats.
- 05-E: полная экосистема, population/resource stats, deterministic capture.
- Windows Runtime acceptance для каждого подэтапа: запуск `dist/windows-x64/`
  package, проверка отображения/стабильности, реальные screenshots.

## 12. Открытые решения (после согласования)

Согласовано и зафиксировано: sensors 80/14 schema3; direct plant eating;
fruits/seeds/spores as Items; plants/mycelium as structures; v3 at first flora;
limited first plant set; fungi separate.

Остаются:
1. Occupancy representation: overlay (рекомендуется) vs CellType extension;
   точный overlay layout (kind + owner ref).
2. Snapshot v3 fungi persistence: optional FUNGI section in v3 (рекомендуется)
   vs v4.
3. Точные видовые параметры: 1–2 вида, max biomass/health, bite, nutrition,
   growth/regen rates, seeding distribution.
4. Environment: подтвердить derived-from-seed/tick (рекомендуется) и набор
   параметров/порогов; per-cell climate не вводить.
5. Plants only Empty (рекомендуется) vs Soil growth; plant blocks soil
   (рекомендуется).
6. Растение при гибели: не создавать Item (рекомендуется) vs remains Item.
7. `kMaxItems`: 256 (рекомендуется) vs 128.
8. Spore representation: Item (рекомендуется) vs event; Food/Material category.
9. Config/tuning storage: отдельные `FloraTuning`/`EnvironmentTuning` defaults
   + v3 flora tuning (рекомендуется).
10. Windows acceptance scenarios/screenshots per substage.

## 13. Критерии приёмки Stage 05

1. Минимальная работающая растительная система (рост, биомасса, здоровье,
   прямое поедание, восстановление) реализована и видна в Viewer.
2. Плоды/семена/грибы/споры доступны через существующие Items/Inventory/
   Pickup/Drop/Eat/Decay; нет дублирования/скрытой энергии.
3. Сенсоры schema3 (80/14) дают plant present/edible; нейросеть/контроллер
   работают детерминированно; старые v2 snapshots отклоняются.
4. Snapshot v3 сохраняет постоянное состояние флоры; environment/overlay
   производны; v2 не изменён; v1/v2 не поддерживаются после перехода.
5. Физика: plants блокируют тела/грунт/Items; mycelium не блокирует и не
   является опорой; разрушение растения освобождает клетку детерминированно.
6. Все registries fixed-capacity; overflow документирован; hot path без
   dynamic allocation; MCU-compatible.
7. Каждый подэтап имеет реальные screenshots и Windows Runtime acceptance.
8. Core tests, Clang, ASan/UBSan, MinGW, Windows package, `git diff --check`
   проходят по мере реализации.

## 14. Рекомендуемый следующий шаг

Согласовать §12 (в первую очередь occupancy и fungi persistence), затем
начать **05-B** с sensors schema3, plant registry/overlay, derived environment
и Snapshot v3. Реализацию не начинать до отдельного подтверждения.
