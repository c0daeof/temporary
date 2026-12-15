# Подробные задания этапов

Подробный промт создаётся непосредственно перед началом соответствующего этапа с учётом фактического состояния репозитория и результатов предыдущих этапов. Не следует заранее писать все задания: так они не устареют из-за архитектурных изменений.

Каждый промт ссылается на `PROJECT_SPECIFICATION.md`, `PROJECT_ROADMAP.md` и `AGENT_RULES.md` и описывает только текущий этап.

| Файл | Этап | Статус |
|---|---|---|
| `STAGE_00.md` | Технический фундамент и аудит | Будет подготовлен перед Stage 0 |
| `STAGE_01.md` | Мир и физическая основа | Не подготовлен |
| `STAGE_02.md` | Первый организм | Не подготовлен |
| `STAGE_02_7.md` | Desktop Foundation | Не подготовлен |
| `STAGE_03.md` | Нейросеть | Не подготовлен |
| `STAGE_04.md` | Питание и физиология | Дизайн принят |
| `STAGE_04_3_W.md` | Desktop World Viewer | Реализован, проверен и принят |
| `STAGE_04_3_W_1.md` | Live Simulation Visualization | Реализован, проверен и принят |
| `STAGE_04_4.md` | Pickup/Drop and carrying costs | Реализован, проверен и принят |
| `STAGE_04_5.md` | Food Decay, Fatigue and Rest | Реализован, проверен и принят |
| `STAGE_04_6_DESIGN.md` | Snapshot v2 | Реализован, проверен и принят |
| `STAGE_05_DESIGN.md` | Plants, Fungi and Environment | Architecture freeze; Phase 1.2.1–1.2.3.3 accepted/owner-verified; Phase 1.2.4 implementation 1.2.4.1–1.2.4.5 complete, 1.2.4.6 finalization/audit accepted; Stage 05-B committed `8501debd7c1ed1c3336169028b54204286178a40` |
| `STAGE_05.md` | Растения и грибы | Не подготовлен |
| `STAGE_06_NEURAL_BEHAVIOR.md` | Neural Behavior | Planning document prepared; implementation not started |
| `STAGE_07.md` | Генетика и размножение (ранее Stage 06) | Не подготовлен |
| `STAGE_08.md` | Полноценное поведение | Не подготовлен |
| `STAGE_09.md` | Эволюция и длительные эксперименты | Не подготовлен |
| `STAGE_10.md` | Desktop-интерфейс и сохранения (Desktop Laboratory) | Не подготовлен |
| `STAGE_11.md` | Переносимость и ESP | Не подготовлен |

> **Roadmap revision (owner-approved):** Stage 06 = Neural Behavior;
> Stage 07 = Genetics and Reproduction (moved from previous Stage 06); Stages
> 08–11 keep their numbers. The previously listed Stage 07 goal (Individual
> learning and memory) is preserved as a deferred goal with unresolved stage
> placement; it is not a mandatory dependency of Stage 08 and is not renumbered
> automatically.

Дизайн Stage 02.7: [`STAGE_02_7_DESIGN.md`](STAGE_02_7_DESIGN.md) — архитектурный
аудит и план Desktop Foundation.

Дизайн Stage 03.0: [`STAGE_03_DESIGN.md`](STAGE_03_DESIGN.md) — исторический
architecture baseline; актуальные уточнения — в Stage 03.2–03.4.

Дизайн Stage 03.2: [`STAGE_03_2_DESIGN.md`](STAGE_03_2_DESIGN.md) — вычислительный механизм сети, Q8.8 propagation и тестовая стратегия.

Дизайн Stage 03.3: [`STAGE_03_3_DESIGN.md`](STAGE_03_3_DESIGN.md) — sensor encoding, action decoding и границы NeuralController/Simulation integration.

Дизайн Stage 03.4: [`STAGE_03_4_DESIGN.md`](STAGE_03_4_DESIGN.md) — NetworkFactory, NeuralController, слоты/generation и границы Stage 03.5.

Дизайн Stage 03.5: [`STAGE_03_5_DESIGN.md`](STAGE_03_5_DESIGN.md) — SimulationSession, snapshot/restore, replay и state hash policy.

Дизайн Stage 03.5b: [`STAGE_03_5B_DESIGN.md`](STAGE_03_5B_DESIGN.md) — state/session hash, portable snapshot, restore policy и memory/test design.

Дизайн Stage 04: [`STAGE_04_DESIGN.md`](STAGE_04_DESIGN.md) — аудит и
архитектурный план питания, предметов, переноски, порчи и физиологии.
Stage 04.1, 04.2 и 04.3 реализованы, проверены и приняты.

Stage 04.3-W: [`STAGE_04_3_W.md`](STAGE_04_3_W.md) — Desktop World Viewer
(визуализация мира и предметов, управление симуляцией и камерой, Windows-пакет).
Реализован, проверен и принят.

Stage 04.3-W.1: [`STAGE_04_3_W_1.md`](STAGE_04_3_W_1.md) — Live Simulation
Visualization: временный детерминированный Move-источник, видимое перемещение,
выбор организма, read-only структура нейросети и наблюдаемость реализованных
механизмов. Реализован, проверен и принят (включая Windows Runtime).

Stage 04.4: [`STAGE_04_4.md`](STAGE_04_4.md) — Pickup/Drop, fixed Inventory,
грузоподъёмность, стоимость переноски и PC Viewer с ручным тестовым управлением.
Реализован, прошёл независимый аудит и проверку Windows Runtime, принят.

Stage 04.5: [`STAGE_04_5.md`](STAGE_04_5.md) — Food Decay,
fatigue-dependent Move cost, Active Rest и отображение новых механик в PC
Viewer. Реализован, прошёл независимый аудит и проверку Windows Runtime,
принят.

Stage 04.6: [`STAGE_04_6_DESIGN.md`](STAGE_04_6_DESIGN.md) — Snapshot v2:
единственный формат v2, полный item/inventory/fatigue/tuning/controller state,
atomic restore с полной заменой target (любое прежнее содержимое; при ошибке
target неизменен), v1 только отклоняется. Реализован, прошёл независимый аудит
и проверку Windows Runtime, принят; commit
`c39caee069882e0f6847419a4316281f23c627e3`.

Stage 05: [`STAGE_05_DESIGN.md`](STAGE_05_DESIGN.md) — Plants, Fungi and
Environment: Architecture freeze; Phase 1.1 committed as
`227927de51aed733c321db2489b7c497c473273f`. Phase 1.2.1 Plant overlay,
registry, initial spawn, preflight and static Viewer are accepted. Phase 1.2.2.1
pure Environment derivation, 1.2.2.2 Simulation query and 1.2.2.3 Viewer panel
are accepted; Phase 1.2.2.4 capture/evidence/documentation is accepted, including
owner Windows Runtime verification. Phase 1.2.3.1 Flora update and
Growth/Regeneration is accepted; Phase 1.2.3.2 Plant Eat and Uniform counter is
accepted. Phase 1.2.3.3 Plant Sensors is accepted and owner-verified, including
Windows Runtime; 599 Core tests and the Windows package are confirmed. Phase
1.2.4 (`Stage 05-B / Phase 1.2.4 — Snapshot v3`) is implemented through
1.2.4.1–1.2.4.5; 1.2.4.6 finalization/audit evidence are complete. Owner
accepted Stage 05-B; it is committed at
`8501debd7c1ed1c3336169028b54204286178a40` (`Stage 05-B: complete flora and
snapshot v3`). Owner-accepted subphases: 1.2.4.1, 1.2.4.2, 1.2.4.3, 1.2.4.5
(Windows Runtime 1.2.4.5 owner-checked); 1.2.4.4/1.2.4.4-T evidence are present.
The final section policy rejects unknown section IDs and nonzero directory flags,
with only known optional FUNGI allowed to be absent; full restore rejects a
present FUNGI section. The next focus is Stage 06 Neural Behavior; planning is
prepared, implementation not started.
Sensors schema3 80/14, прямое поедание живой растительной ткани,
растения/грибница как структуры, ресурсы как Items, Snapshot v3, лимиты,
субэтапы и Viewer зафиксированы; Species A/B, Bite250, rates, thresholds,
new-plant deferral, stalled Snapshot acceptance и no-consumer A/B baselines
синхронизированы; Phase 0.2 фиксирует target list только для растения в
probe-cell и increment counter при Item-food/каждом processed Eat. Остальные
открытые tuning-вопросы — §14–15 дизайна.

Stage 06 planning: [`STAGE_06_NEURAL_BEHAVIOR.md`](STAGE_06_NEURAL_BEHAVIOR.md) —
Neural Behavior: real neural-network-controlled movement and Eat in production
Core, visible in Windows World Viewer; planning only, implementation not started.
Stage 07 (Genetics and Reproduction) replaces the previous Stage 06 subject and
will inherit the working neural controller representation from Stage 06.
