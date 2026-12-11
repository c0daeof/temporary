# Stage 05-B.4.8 — Final Biological Tuning and Decision Matrix

Status: final analytical/decision audit before Stage 05-B implementation.
No Core, Desktop, production tests, configs, Snapshot, public API or runtime
limits were changed.

## 1. Purpose and scope

This report consolidates the results of B.4.3–B.4.7.1 into one decision system
for:

- Bite 250/500;
- Species A/B;
- Growth/Regeneration tuning;
- Environment thresholds;
- M1 evidence limits;
- Stage 05-B implementation readiness.

This historical audit did not freeze new numeric tuning values at B.4.8 time.
Stage 05-B Phase 0 froze Uniform counter persistence; Phase 0.1 later froze
Bite250, Species A/B values, rates, thresholds, new-plant deferral, stalled
Snapshot acceptance and no-consumer A/B baselines. Experimental results and
CSV remain unchanged. Previously frozen architectural constraints remain in
force, including maximum 8 active segments including Root.

Phase 0.2 clarified the final Uniform contract: the plant target list is built
only for the plant in the selected probe-cell, and successful Item-food Eat
still increments the counter exactly once. No experimental result or Snapshot
layout was changed.

## 2. Sources and evidence inventory

Used:

```text
docs/stages/STAGE_05_DESIGN.md
docs/analysis/stage05_b_4_4_3/STAGE_05_B_4_4_3_REFERENCE_MODEL.md
docs/analysis/stage05_b_4_4_3/results/consumers_bite250.csv
docs/analysis/stage05_b_4_4_3/results/consumers_bite500.csv
docs/analysis/stage05_b_4_4_3/results/no_consumers.csv
docs/analysis/stage05_b_4_4_4/STAGE_05_B_4_4_4_BIOLOGICAL_CONTRACT.md
docs/analysis/stage05_b_4_5/STAGE_05_B_4_5_GROWTH_REGENERATION_REFERENCE.md
docs/analysis/stage05_b_4_5/m1_ref_2_0.py
docs/analysis/stage05_b_4_5/results/scenarios.csv
docs/analysis/stage05_b_4_6/STAGE_05_B_4_6_PLANT_TUNING_AUDIT.md
docs/analysis/stage05_b_4_7/STAGE_05_B_4_7_M1_REF_2_0_CONSUMER_MATRIX.md
docs/analysis/stage05_b_4_7/STAGE_05_B_4_7_1_DIAGNOSTICS_CORRECTION.md
docs/analysis/stage05_b_4_7/results/consumer_scenarios.csv
docs/analysis/stage05_b_4_7/results/consumer_aggregates.csv
docs/analysis/stage05_b_4_7/results/regeneration_diagnostics.csv
docs/analysis/stage05_b_4_7/results/no_consumer_baselines.csv
```

Not present as standalone local files:

- B.4.3.1 architecture-freeze report;
- B.4.4.6 report;
- B.4.5.2.1 report.

Their surviving decisions are represented in the B.4.4.4 biological contract
and the B.4.5/B.4.7 reports. This is an evidence limitation, not a new decision.

## 3. Bite 250 versus Bite 500

Source: corrected B.4.7 216-scenario matrix, computed from M1-REF-2.0.

| Metric | 250 | 500 |
|---|---:|---:|
| Dead / alive | 70 / 38 | 72 / 36 |
| Successful Eat | 17,241 | 3,474 |
| Partial bites | 62 | 50 |
| No-op attempts | 1,137,187 | 1,138,556 |
| Consumed biomass | 4,302,550 | 1,726,020 |
| Growth biomass | 1,289,868 | 1,138,748 |
| Regeneration biomass | 2,960,750 | 489,520 |
| New segments | 167 | 144 |

By species:

- A: 34/20 dead/alive at250; 36/18 at500.
- B: 36/18 at both bites.
- A successful Eat: 11,210 vs1,566; B:6,031 vs1,908.
- A consumed: 2,798,620 vs777,120; B:1,503,930 vs948,900.

Interpretation:

- Bite250 gives substantially more incremental successful interactions.
- Bite500 reduces interaction count but increases per-bite intake; plants die
  earlier in some scenarios, reducing total feeding/regeneration opportunity.
- Bite250 has a small A survival advantage; B survival is unchanged.
- Focus Leaf alive at both bites is a **fixed-target artifact**, not evidence of
  plant resilience.
- A Uniform is the clearest bite-sensitive case: 2 alive at250, 0 at500.
- No-op attempts are dominated by fixed-target policies after target removal and
  are not a direct quality metric.
- Missing: real Eat action cost, chewing/handling time, real Controller/Brain.

Status/recommendation at B.4.8 time (historical; later superseded for Bite250):

- Bite250: **PROPOSAL**, confidence medium-low; Phase 0.1 later FROZEN it.
- Bite500: **OPEN** sensitivity only; not selected.
- Bite500 remains unselected; it is not a working value.

## 4. Species A/B

Candidate parameters:

| Parameter | A | B |
|---|---:|---:|
| max biomass | 24000 | 63000 |
| max segment tissue | 6000 | 9000 |
| nutrition /1000 | 2500 | 2000 |
| growth rate | 8 | 4 |
| regeneration rate | 40 | 20 |
| initial biomass | 12000 | 27000 |
| initial structure | 1R+1S+1L | 1R+1S+2L |
| max active segments | 8 (architecture) | 8 (architecture) |

Structural facts:

- Initial biomass equals initial tissue sum for both; reserve0.
- Maximum structural tissue uses at most 7 tissue-bearing segments because one
  of the 8 active segments is Root with tissue0:
  - A: 7×6000 = 42,000; max biomass 24,000 is below that capacity.
  - B: 7×9000 = 63,000; max biomass 63,000 equals the structural tissue capacity.
- B therefore reaches its structural tissue capacity at maturity (Root + 2 Stem +
  5 Leaf = 8 active segments); it has no spare tissue segment slot. A's biomass
  limit binds well below its 42k structural tissue capacity.
- No-consumer result: A reaches max at tick1999, final1R+2S+2L (5 segments);
  B reaches max at tick12677, final1R+2S+5L (8 segments).
- B uses all 8 active slots at maturity; A has 3 spare.

Nutrient comparison (candidate values, not Core):

- A bite250=625 energy; Bite500=1250.
- B bite250=500 energy; Bite500=1000.
- Full biomass energy: A=60,000; B=126,000.
- Initial biomass energy: A=30,000; B=54,000.

A and B cannot be compared only by absolute biomass or segment count:

- A is denser nutrition, faster growth/regen, smaller, fewer final segments.
- B is larger, slower, lower density, and reaches the segment cap.
- B's larger total energy and tissue are offset by slower growth/recovery and
  no spare active slots.
- Consumer evidence: A has more regen-selected/partial events; B has larger
  tissue but fewer completed repairs in the current matrix.
- These are model differences, not validated Core ecology.

Status at B.4.8 time: A and B parameter sets were **OPEN** candidates; Phase
0.1 later FROZEN the values below. Historical confidence:
low-medium. Keep as candidates; no evidence justifies a replacement set now.

## 5. Growth and Regeneration

FROZEN rules (not changed by tuning):

- damage blocks Growth; damaged plant selects Regeneration only;
- Regeneration gets external biomass, not Growth reserve;
- budget not carried; Stem-first, then Leaf;
- partial current segment stops further repair;
- Growth first adds external biomass, then one full segment from reserve;
- no partial segments; no free cell does not destroy reserve;
- Growth and Regeneration are mutually exclusive;
- after full repair, Growth waits for the next suitable Flora tick.

Candidate rates: A growth8/regen40; B4/20.

Evidence:

- No-consumer A reaches max at1999; B12677.
- A reserve max/avg 5992/74; B 8996/1126 (M1-REF-2.0 no-consumer).
- B.4.7.1 corrected diagnostics:
  - A250: regen selected60,948; partial55,216; completed5,732; blocked15,013.
  - B250: 35,010;34,380;630;10,557.
  - A500: 8,885;8,446;439;656.
  - B500:7,145;7,144;1;2,946.
- `regen_no_repair=0`; `regen_rate_zero=0`; `regen_no_biomass_headroom=0`;
  `maxbio damaged=0 ticks/events` in this consumer matrix.
- `biomass==max && damaged` is a valid state; Regeneration may be blocked by
  zero biomass headroom; Growth remains forbidden; Snapshot validation policy
  remains OPEN.
- B reaches 8 active segments at maturity; no spare segment slot.

Status at B.4.8 time: Growth/Regen rules FROZEN; numeric rates **OPEN**. Phase
0.1 later FROZEN rates; Core soak still required. Historical note:
regen partial/stall experiments.

## 6. Environment thresholds

Verified exact formulas:

```text
cycle=6000; P=tick%6000; half=3000
temperature=18000+triangle(P,5000)
humidity=550+triangle(P,150)
suitable = 14000<=T<=22000 && humidity>=450
```

Results:

```text
suitable ticks = 4411/6000 = 73.5167%
suitable intervals: [500,2700], [3300,5509]
off intervals: [0,499], [2701,3299], [5510,5999]
wrap-off gap: [5510,6499] = 990 ticks
temperature-only=4802; humidity-only=5010; intersection=4411
```

Implications:

- 26.5% of the cycle is unsuitable; the 990-tick wrap gap is the longest
  continuous stress window.
- A's faster growth/regen can recover faster in suitable blocks; B's larger
  tissue/reserve may buffer more but its rate is lower.
- Precipitation period9000/intensity300 does not currently gate Growth or
  Regeneration; only temperature/humidity gate.
- Compile-time thresholds: no v3 layout/hash change; replay tied to Core build
  and constants; Viewer should show Core constants/build, not imply Snapshot
  storage.
- Runtime thresholds: require Snapshot v4/layout, hash/config/validation
  changes; not compatible with current v3.

Recommendation at B.4.8 time: **Option A compile-time constants** for first
05-B, with thresholds 14000/22000/450, confidence medium-high structural and
low ecological. Phase 0.1 later FROZEN Option A and these values; the
historical recommendation is retained, but the policy is no longer OPEN.

## 7. M1 evidence and limitations

Proven only in reference models:

- Compact lifecycle structure and 8-segment cap.
- Growth/Regeneration selection, reserve, repair priority and diagnostics.
- Spatial candidate ordering/occupancy only among Plant segments.
- Consumer matrix trends for Bite250/500 and species comparisons.

Not proven:

- Real Controller/Brain target selection.
- Eat action cost or chewing/handling time.
- Body/Item/Soil/other occupancy blockers.
- Core-derived references and Desktop overlay refs.
- Core snapshot/replay/runtime behavior.
- Long-run Core ecology, MCU behavior, Viewer behavior.

Stem/Leaf Focus and Uniform are test-only policies. Survival of Focus Leaf is
not evidence of plant resilience.

Questions requiring Core implementation:

- Does actual Eat timing/cost change the Bite conclusion?
- How do Body/Item/Soil density and item competition affect growth?
- Does real target selection make fixed/Uniform behavior irrelevant?
- Does the 990-tick unsuitable gap cause stall or death under real producers?
- Are B/A recovery differences stable over long runs?

## 8. Decision matrix

Full machine-readable matrix:

```text
docs/analysis/stage05_b_4_8/decision_matrix.csv
```

Summary:

| Topic | Status | Recommendation |
|---|---|---|
| Compact lifecycle | FROZEN | implement exactly |
| Uniform formula | FROZEN | probe-cell plant only; active Stem/Leaf Compact order; pre-increment counter |
| Growth/Regen rules | FROZEN | implement exactly |
| Spatial/occupancy rules | FROZEN | Plant-only M1; Core must extend |
| Death/discard semantics | FROZEN | implement exactly |
| PLANTS v3 layout | FROZEN | no layout change |
| Max active segments8 | FROZEN | implement |
| Focus test policies | FROZEN test-only | not biology |
| Bite250 | FROZEN | Phase 0.1: global 250; Bite500 sensitivity only |
| Bite500 | OPEN | sensitivity only |
| Species A/B values | FROZEN | Phase 0.1: values in STAGE_05_DESIGN §3.1.1 |
| Initial composition | FROZEN | Phase 0.1: A 1R+1S+1L; B 1R+1S+2L |
| Max biomass/tissue/nutrition | FROZEN | Phase 0.1: A 24000/6000/2500; B 63000/9000/2000 |
| Growth rate A/B | FROZEN | Phase 0.1: A8/B4 |
| Regen rate A/B | FROZEN | Phase 0.1: A40/B20 |
| Threshold values | FROZEN | Phase 0.1: T14000..22000, H>=450 |
| Threshold policy A/B | FROZEN | Phase 0.1: Option A compile-time; no runtime v3 tuning |
| Day cycle/precipitation | OPEN | keep candidates |
| Real target selection | OPEN | Controller/Brain |
| Uniform counter persistence | FROZEN | Phase 0; SIMULATION +87 u32; record 91 B; SIMULATION 3104 B |
| Stable slots | BLOCKED | no v3 tombstone |
| New plants during Flora | FROZEN | Phase 0.1: register/occupy now; process next Flora tick |
| Additional Snapshot validation | FROZEN | Phase 0.1: stalled damaged state accepted |
| No-free A/B consumer baseline | OPEN | additional experiment |
| No-consumer A/B Core baselines | FROZEN | Phase 0.1: mandatory and separate from consumer runs |
| Core v3 capacity/runtime | BLOCKED | implementation work |
| Core verification | BLOCKED | after implementation |

Phase 0.1 promoted Bite250 and initial composition from PROPOSAL to FROZEN and
also froze the approved A/B values, rates, thresholds, new-plant deferral and
stalled Snapshot acceptance. Uniform counter persistence is FROZEN by the
separate Stage 05-B Phase 0 documentation decision.

### 8.1 Uniform counter v3 persistence (FROZEN)

Approved Phase 0 layout:

```text
organism record        91 B
uniform_attempt_counter u32 LE at record +87
SIMULATION             3104 B
Active slot            any uint32
Free/Retired slot      0
new/reused organism    0
removed organism       counter destroyed
```

Semantics:

```text
probe_cell = selected probe-cell for this Eat attempt
target_plant = plant whose active segment occupies probe_cell
edible_segments = target_plant's active edible Stem/Leaf in current Compact order
target = (u64(counter_before_increment) + organism_registry_slot) % edible_count
counter = (counter + 1) mod 2^32 after each processed ActionKind::Eat
```

The target list contains no segments of other plants; Root is excluded and the
order is the target plant's Compact order. Empty list -> no plant target.

Increment applies to successful Item-food Eat, successful Plant Eat, partial
Eat, no-op, unavailable Item-food, and empty edible list. Successful Item-food
Eat does not build or consult a plant target but still increments the counter
exactly once.
Move/Pickup/Drop/Rest do not increment it.
Eat order is Item-food first, then Plant Uniform if no Item-food was consumed;
exactly one increment per processed Eat command. At `0xFFFFFFFF` the current
attempt uses that value, then counter becomes `0`. The counter is Core
organism-slot state, not Plant or Desktop state. Snapshot validation requires
`0` for Free/Retired slots; state hash includes the counter for active slots.

## 9. Implementation readiness

### Can implement without further biological decisions

- Compact lifecycle, Uniform formula and counter persistence, Growth/Regeneration
  mechanics, spatial rules, death/discard, PLANTS v3 layout and max8, as
  parameterized components.
- Bite250, Species A/B values, rates, thresholds, new-plant deferral and
  stalled Snapshot acceptance, now FROZEN by Phase 0.1.
- Core conformance tests and independent A/B no-consumer baselines for these
  FROZEN rules.
- Viewer data paths showing real Plant state.

### Requires user decision before implementation

- Bite500 sensitivity use.
- Day-cycle/precipitation tuning.
- Real Controller target selection if Stage 05-B is expected to be autonomous.
- Stable-slot rejection/acceptance.
- No-free-cell A/B consumer baseline experiment.
- Whether Stage 05-B is an autonomous demo or a parameterized resource demo.

### After Core exists

- Body/Item/Soil occupancy interactions.
- Real action cost/chewing/handling and Controller behavior.
- Snapshot parser/roundtrip/corruption/replay.
- MCU memory/timing and Desktop Viewer acceptance.

### Blockers

- Stable slots: current PLANTS v3 has no tombstone contract.
- Current Core still has Stage 04 capacities (`kMaxItems=128`,
  `kMaxNeuronsPerNetwork=96`) and no Plant/Flora v3 runtime; implementation must
  deliver v3 capacity/runtime before Core verification.
- No-free A/B consumer baseline is not yet available.
- Analytical results are `NOT_VERIFIED_IN_CORE`.

### Required Core conformance tests

- partial/exact-zero Eat;
- multiple organisms same segment and zero-tissue unavailability;
- Compact removal/order and append;
- active cap8 and no tombstones;
- Growth/Regeneration selection, reserve, priority, no-headroom, no-free-cell;
- spatial 8-neighborhood/dedup/cell_index/immediate occupancy/Registry order;
- death cleanup/occupancy/discard/mass;
- Uniform formula and counter behavior;
- Snapshot v3 roundtrip/hash/overlay rebuild/corruption/replay;
- deterministic replay and mass balance.

### Viewer acceptance

Viewer must show real Core data:

- plant count/species/segment cells;
- biomass and tissue;
- Stage derived state;
- Eat tissue/biomass loss;
- Regeneration tissue/biomass increase;
- segment creation/deletion;
- plant death and occupancy release;
- Plant-to-Plant and organism competition;
- Environment temp/humidity/precipitation/suitability;
- Core build constants for thresholds, explicitly not Snapshot fields.

No fake biological animation; no separate client-side plant simulation.

## 10. Final recommendations and OPEN decisions

Historical B.4.8 recommendations (not FROZEN at that time; superseded by the
later explicit Stage 05-B approvals):

- Bite: **250** reference candidate, medium-low.
- Species A/B: keep current candidates, low-medium.
- Initial composition: keep candidates, medium structural/low ecological.
- Growth/regen rates: keep candidates, low; require Core soak.
- Threshold policy: Option A compile-time constants, medium-high structural;
  values low confidence.

Phase 0.1 later FROZEN the above values/decisions. The historical confidence
labels and experiment results remain as recorded.

User approvals still required:

1. Bite500 sensitivity use.
2. Day-cycle/precipitation tuning.
3. Real organism target selection/Controller.
4. Stable slots.
5. No-free-cell A/B consumer baseline experiment.
6. Whether Stage 05-B is an autonomous demo or a parameterized resource demo.

Phase 0.1 already approved Bite250, Species A/B values, initial composition,
growth/regen rates, thresholds, new-plant deferral and stalled Snapshot
acceptance; those are no longer user-approval items.

Stage 05-B implementation must not begin until the above is explicitly decided
or explicitly deferred.

## 11. Verification and Git

Checks:

```text
Source CSV numbers cross-checked against B.4.4.3/B.4.7.
B.4.7.1 corrected diagnostics used; no historical artifacts modified.
Decision matrix statuses audited: only FROZEN/PROPOSAL/OPEN/BLOCKED.
Frozen biological rules unchanged.
```

Output:

```text
docs/analysis/stage05_b_4_8/STAGE_05_B_4_8_FINAL_BIOLOGICAL_TUNING.md
docs/analysis/stage05_b_4_8/decision_matrix.csv
```

No commit, push, reset, rebase, stash, amend or branch switch occurred. Core,
Desktop, production tests, configs, Snapshot implementation and runtime limits
were not changed.
