# Stage 05-B.4.4.4 — Biological Contract Decision and Freeze

> **Phase 0.1 update (documentation-only):** Bite250, Species A/B parameter
> values, initial segment composition, growth/regen rates, suitability
> thresholds, new-plant Flora deferral, stalled Snapshot acceptance and
> no-consumer A/B baselines were later approved by the user. Decision tables
> below are synchronized to that approval. Historical experimental results
> and CSVs were not changed.
>
> **Phase 0.2 update (documentation-only):** final Uniform contract clarified
> that the plant target list is scoped to the selected plant in the probe-cell;
> successful Item-food Eat still increments the counter exactly once. No
> historical result or Snapshot layout was changed.

**Status:** analytical contract; no Stage 05-B implementation.
**Reference model:** M1-REF-1.3 (Compact primary).
**Source evidence:** `docs/analysis/stage05_b_4_4_3/STAGE_05_B_4_4_3_REFERENCE_MODEL.md`,
`m1_reference.py`, and B.4.4.3 CSVs.

## 1. Purpose and scope

This document records the lifecycle and reference-targeting contract for
Stage 05-B:

- Compact PlantSegment lifecycle;
- Uniform target formula;
- separation of test-only Focus strategies from biological behavior;
- tick-ordering contract;
- Snapshot v3 static compatibility boundaries;
- architecture-versus-tuning decision table;
- required Core conformance tests.

Focus Fixed/Same-kind/Any-edible are already fixed **solely as methodology for
reference experiments**. They are not biological behavior and not a
Controller/Brain action-selection algorithm. Compact lifecycle and Uniform
target formula are **FROZEN by explicit user confirmation**. No other new
architectural or biological decision is approved by this document without
explicit user confirmation.

## 2. Source evidence and limitations

Evidence:

- `STAGE_05_B_4_4_3_REFERENCE_MODEL.md` and `results/*.csv`;
- M1-REF-1.3 historical integer-only simulator;
- M1-REF-2.0 Growth/Regeneration and real-grid reference simulator;
- 108 consumer scenarios at bite250 and bite500;
- 108 Focus variants;
- 72 free-space scenarios;
- 12 no-consumer scenarios;
- 72 Compact/Stable lifecycle pairs.

Limitations:

- Reference simulator is **NOT Core**. Its results are
  `NOT_VERIFIED_IN_CORE`.
- Core Plant Registry, overlay integration, Growth/Regeneration and Snapshot
  v3 serializer/parser are not implemented.
- The simulator omits non-plant phases (Food Decay, deferred stabilize,
  Physiology, Controller/Brain) when they cannot affect a plant-only scenario.
- No production code, tests, configs, Snapshot implementation or runtime limits
  were changed.

## 3. Decision summary

| Decision | Status | Recommendation |
|---|---|---|
| Compact lifecycle | **FROZEN** | User-confirmed |
| Uniform target formula | **FROZEN** | User-confirmed |
| Fixed/Same-kind/Any-edible Focus strategies | **FROZEN** (test-only) | Reference methodology only |
| Real organism target selection | **OPEN** | Controller/Brain responsibility |
| Bite 250 | **FROZEN** | Phase 0.1: global `kPlantBiteBiomassMilli=250`; Bite500 sensitivity only |
| Bite 500 | **OPEN** | Sensitivity run only |
| Growth/Regeneration exact semantics | **FROZEN** | User-confirmed Stage 05-B.4.5 rules |
| Spatial placement / conflicts | **FROZEN** | Real-grid contract |
| Reference mass accounting / death discard | **FROZEN** | M1-REF-2.0 diagnostics only |
| Segment tissue caps / rates / initial biomass / nutrition | **FROZEN** | Phase 0.1: values in STAGE_05_DESIGN §3.1.1 |
| Environment thresholds | **FROZEN** | Phase 0.1: compile-time `14000..22000`, `>=450`; not runtime/Snapshot |
| Counter persistence across Snapshot restore | **FROZEN** | SIMULATION organism slot +87 u32 LE; record 91 B; SIMULATION 3104 B |
| Stable slots | **BLOCKED** | No v3 tombstone contract |
| New plants appearing during Flora | **FROZEN** | Phase 0.1: register/occupy immediately; process next Flora tick |
| Additional Snapshot validation / stalled damaged state | **FROZEN** | Phase 0.1: `biomass==max` with damage is valid; accept on restore |

## 4. Compact lifecycle contract

### 4.1 Rules

**FROZEN** (user-confirmed):

- Stem/Leaf with `tissue == 0` are removed in the Flora phase.
- Remaining active segments shift left; relative order is preserved.
- New segments append at the end.
- `segment_count` is the number of active segments.
- Active records occupy `[0, segment_count)`.
- No tombstones and no persistent segment IDs.
- Maximum simultaneously active segments = 8.
- Historical creations are not limited by the current count, as long as active
  count ≤ 8.

Root rules:

- Root is not removed by Eat and is not regenerated.
- Root preserves its relative order among surviving segments.
- A Compact removal before Root can change Root's segment index.
- Segment index is not a persistent identifier for Root or any other segment.
- After any Compact mutation, all derived overlay references must correspond to
  the new indices; no persistent segment ID is introduced.
- Root tissue is always 0.

### 4.2 Consequences

- Segment index is not a stable identifier.
- Compact removal changes indices of subsequent segments.
- Overlay refs encode segment index; overlay must be rebuilt/remapped after
  Compact mutation.
- Snapshot stores current active order; after restore the edible order must
  match the order before saving.
- No new PLANTS fields/layout changes.

### 4.3 Design consistency

| Design area | Status |
|---|---|
| PLANTS v3 active records contiguous | Compatible, **NOT_VERIFIED_IN_CORE** |
| `segment_count` 1..8 active | Compatible, **FROZEN** clarification |
| Root/Stem/Leaf only | Compatible |
| No tombstone encoding | Compatible |
| Overlay derived | Compatible; rebuild required |
| Segment IDs | Absent; no layout change |

No static contradiction with PLANTS v3 was found. Runtime compatibility is
**NOT_VERIFIED_IN_CORE**.

## 5. Uniform targeting contract

### 5.1 Formula

**FROZEN** (user-confirmed):

```text
organism_registry_slot = persistent Registry slot index
counter[organism] = per-organism attempt counter
probe_cell = selected probe-cell for the Eat attempt
target_plant = plant whose active segment occupies probe_cell
edible_segments = target_plant's active edible Stem/Leaf in current Compact order
target = edible_segments[(u64(counter_before_increment) +
                          organism_registry_slot) % edible_count]
```

Rules:

- The target list is built only for the plant occupying the selected
  probe-cell. Segments of other plants in the world are excluded.
- The list contains only active edible Stem/Leaf of that plant. Root is not
  edible. List order is the target plant's current Compact order.
- If the probe-cell has no plant, or the selected plant has no edible segment,
  the list is empty and no plant target is selected.
- Counter starts at 0.
- Counter increments exactly once for every processed `ActionKind::Eat`,
  regardless of outcome: successful Item-food Eat, successful Plant Eat,
  partial Eat, no-op, unavailable Item-food, and empty plant target list.
- Successful Item-food Eat does not select a plant target, but still increments
  the counter.
- Move, Pickup, Drop and Rest do not increment the counter.
- Empty edible list -> no plant target; counter still increments exactly once.
- New segment is available starting from the next tick.
- Compact removal changes the next edible list immediately for subsequent
  attempts.
- Sparse Registry slots use real slot indices, not active ordinals.
- Removing an organism discards its runtime counter.
- Reusing a Registry slot creates a fresh counter=0.
- Counter is Core organism-slot state, not Plant state and not Desktop state.
- Counter is persisted in PC Snapshot v3 at organism-record offset `+87`
  (`u32` LE). Organism record size is `91` B and SIMULATION is `3104` B.
- Active slots may hold any `u32`; Free/Retired slots store exactly `0`.
- Removing an organism destroys its counter. A new organism in a reused
  Registry slot starts at `0`.
- Counter selection uses the pre-increment value:
  `target = edible[(u64(counter_before_increment) + organism_registry_slot)
  % edible_count]`. The `u64` intermediate prevents overflow before modulo.
- After each processed `ActionKind::Eat`, counter increments modulo `2^32`.
  This includes successful Item-food Eat, successful Plant Eat, partial Eat,
  no-op, and empty edible list. Move/Pickup/Drop/Rest do not increment it.
- Eat order is Item-food first, then Plant Uniform if no Item-food was
  consumed; the counter increments exactly once per processed Eat command.
- Successful Item-food Eat does not build/consult a plant target; counter still
  increments.
- At `0xFFFFFFFF` the current attempt uses that value, then counter becomes
  `0`.

### 5.2 Status boundaries

- Formula is **FROZEN** as a targeting contract, but **NOT_VERIFIED_IN_CORE**.
- Registry slot index and counter behavior must be exercised by future
  conformance tests.
- After Snapshot restore, the counter is restored and the original target
  sequence continues deterministically.

## 5A. Growth / Regeneration and spatial contract — FROZEN

**FROZEN by explicit user confirmation (Stage 05-B.4.5).** These rules are
analytical contract; Core is `NOT_IMPLEMENTED` and `NOT_VERIFIED_IN_CORE`.

### 5A.1 Process selection

After zero-tissue removal and Compact, process plants by ascending persistent
Registry slot:

1. Check plant viability: at least one Root and one Stem.
2. If dead, remove all remaining segments/derived refs; Growth/Regeneration do
   not run.
3. For a live plant, check Environment suitability.
4. If unsuitable, neither Growth nor Regeneration runs.
5. If suitable:
   - if any Stem/Leaf is damaged (`tissue < cap`), select Regeneration;
   - otherwise select Growth.

Damage blocks Growth regardless of whether regeneration can actually repair
anything. `regen_rate==0`, `biomass_headroom==0`, or inability to repair the
current segment do not permit Growth. If Regeneration fully restores all
damage, Growth waits until the next suitable Flora tick.

### 5A.2 Regeneration

Regeneration receives new biomass from Environment independently of the Growth
reserve. The Growth reserve is not consumed by Regeneration.

For each damaged segment, in this order:

1. damaged Stems by ascending current Compact index;
2. damaged Leaves by ascending current Compact index.

For the current segment:

```text
segment_headroom = segment_capacity - tissue
biomass_headroom = max_biomass - biomass
add = min(remaining_regen_budget, segment_headroom, biomass_headroom)

tissue += add
biomass += add
remaining_regen_budget -= add
```

`add_tissue == add_biomass == add`.

If the current segment is not fully restored, Regeneration stops immediately;
later Stem/Leaf segments are not processed. Leftover budget is not carried to
the next tick.

If budget is zero, total capacity is zero, or another limit prevents repair,
Regeneration is still the selected process and Growth does not run.

### 5A.3 Growth

Growth receives new biomass from Environment:

```text
new_biomass = min(growth_rate, max_biomass - biomass)
biomass += new_biomass
reserve = biomass - sum(segment.tissue)
```

A new segment is created at most once per Growth tick when all conditions hold:

- no damaged Stem/Leaf;
- active segment count < 8;
- reserve >= max_segment_tissue;
- a valid free adjacent cell exists.

New segment tissue is full `max_segment_tissue`:

```text
reserve -= max_segment_tissue
sum(segment.tissue) += max_segment_tissue
biomass unchanged by segment creation
```

`growth_rate` controls only biomass inflow. If `growth_rate==0`, segment
creation is allowed when the accumulated reserve is sufficient. Reaching
`biomass==max_biomass` does not block creation from existing reserve.

If no free cell exists, Growth continues to accumulate biomass up to max; the
reserve remains; partial segments are not created; search repeats on the next
Growth tick.

New segment type:

```text
if stem_count < 2 and leaf_count >= 2: create Stem
else: create Leaf
```

### 5A.4 Spatial placement and conflicts

- Consider 8-neighbor cells of the plant's segments.
- Sort candidates by ascending `cell_index`.
- Exclude occupied and duplicate cells.
- Choose the first free candidate.
- No RNG.
- Plants are processed by ascending persistent Registry slot.
- Occupancy changes are immediate.
- A cell freed by an earlier plant's Compact removal can be used by a later
  plant in the same Flora tick.
- If multiple plants compete for one cell, the earlier Registry slot claims it;
  later plants see it occupied and choose the next candidate.
- Earlier processed plants are not re-run.
- A segment created during Flora is not available to Interaction in that tick;
  earliest interaction is the next tick.

### 5A.5 Death and discarded mass

- Death removes all remaining segments and derived refs; no Item is created.
- Track `biomass_discarded_on_death` and `tissue_discarded_on_death`.
  These are **diagnostic quantities of the analytical reference model**, used
  for mass-balance and experiment reports. They are not persistent Core
  counters, not Snapshot fields, and not a production runtime requirement.
- Discarded mass is a separate flow from Eat consumption and zero-tissue
  removal.
- `biomass==max_biomass && damaged==true` is valid and must be accepted by
  Snapshot validation; Regeneration may be blocked by zero biomass headroom,
  and Growth remains forbidden. This is FROZEN by Phase 0.1.
- This does not mean Snapshot parser must accept any damaged or otherwise
  invalid state. Additional validation policy remains OPEN.

### 5A.6 Mass accounting

Reference model accounting:

```text
initial_biomass
+ growth_biomass_added
+ regeneration_biomass_added
- consumed_biomass_total
- biomass_discarded_on_death
== final_active_biomass
```

```text
initial_tissue
+ regeneration_tissue_added
+ new_segment_tissue
- consumed_tissue
- removed_zero_tissue
- tissue_discarded_on_death
== final_active_tissue
```

These are reference-model equations; Core adaptation is `NOT_IMPLEMENTED`.

## 6. Focus experiment policies

**FROZEN** as test methodology only:

1. Fixed initial segment: after removal, target no-op.
2. Retarget same kind: next available Stem/Leaf of the same kind.
3. Retarget any edible: first available Leaf, then Stem if no Leaf remains.

These are not biological rules. They are test strategies for reference
experiments.

- Fixed/Same-kind survival must not be interpreted as plant resilience.
- Real organism target selection is **OPEN** and will be determined by sensors
  and Controller/Brain.
- Do not introduce a production action-selection algorithm here.

## 7. Tick ordering contract

Must match full Stage 05 order:

```text
Preflight
-> Environment derive
-> Sense
-> Decide
-> Validate
-> Move
-> Interaction (Eat/Pickup/Drop/Rest)
-> deferred stabilize for Item/ground occupancy
-> Food Decay
-> Flora update
-> stabilize if flora occupancy changed
-> Physiology
-> Death marking
-> Removal
-> tick counter
```

Plant-specific ordering:

1. Eat reduces biomass and target tissue immediately.
2. tissue=0 is immediately unavailable to later Eat attempts in the same
   Interaction phase.
3. Zero-tissue records are physically removed in Flora update.
4. Compact shift happens at zero removal in Flora.
5. Growth/Regeneration and new segment creation happen in Flora.
6. A new segment cannot be selected in the same tick; earliest is next tick.
7. Death is determined after structural segment removal.
8. Plant is alive only with at least one Root and one Stem.
9. Overlay refs must be valid/updated after Compact mutation; no stale refs.

Reference simulator collapses the non-plant phases because they do not affect
plant-only metrics. That is a scope simplification, not a change to the full
Stage 05 tick order.

## 8. Snapshot v3 compatibility

### Static structure

**FROZEN static contract / NOT_VERIFIED_IN_CORE**:

- PLANTS v3 can store Compact active records contiguously.
- `segment_count` = active count (1..8).
- No tombstone representation.
- No persistent segment ID.
- Segment order is serialized and restored in the same order.
- Overlay is derived; restore rebuilds refs from Plant registry and current
  segment indices.
- No PLANTS layout/version change.

### Runtime boundaries

| Check | Status |
|---|---|
| Serializer/parser Compact | **NOT_IMPLEMENTED** |
| Roundtrip save/restore | **NOT_VERIFIED_IN_CORE** |
| Corruption rejection | **NOT_VERIFIED_IN_CORE** |
| Deterministic replay after restore | **NOT_VERIFIED_IN_CORE** |
| Overlay rebuild after restore | **NOT_VERIFIED_IN_CORE** |

### Stable slots

**BLOCKED** for current v3:

- no alive/tombstone field;
- `segment_count` semantics with holes undefined;
- no segment generation/identity for slot reuse;
- requires enum/flags validation change or v4/new field.

PLANTS layout is unchanged by this document. Phase 0 adds only the
Uniform counter field to the SIMULATION organism record; it does not change
PLANTS records or Compact semantics.

### Uniform counter persistence

**FROZEN by explicit user decision (Stage 05-B Phase 0)**:

```text
SIMULATION organism record: 91 B
uniform_attempt_counter:    u32 LE at record +87
SIMULATION section:         3104 B
Active slot:                any uint32
Free/Retired slot:          0
new/reused organism:        0
removed organism:           counter destroyed
```

Serializer/deserializer must preserve this field exactly. Validation rejects
nonzero counter in Free/Retired slots. State hash mixes the counter for active
organism slots after the existing inventory fields (ascending slot order).
Restore is staged/atomic and rebuilds derived overlay only after validation.

## 9. Architecture vs tuning

| Parameter/rule | Category | Status |
|---|---|---|
| Compact lifecycle | Architecture | **FROZEN** |
| Uniform target formula | Controller contract | **FROZEN** |
| Focus Fixed/Same-kind/Any-edible | Test methodology | **FROZEN** (test-only) |
| Real organism target selection | Biology/Controller | **OPEN** |
| Bite biomass | Tuning | **FROZEN** (`250`) |
| Growth/Regeneration exact rules | Architecture | **FROZEN** |
| Spatial placement/conflicts | Architecture | **FROZEN** |
| Reference mass/death accounting | Analytical reference | **FROZEN** |
| Growth rate A/B | Tuning | **FROZEN** (`8/4`) |
| Regeneration rate A/B | Tuning | **FROZEN** (`40/20`) |
| Segment tissue caps | Tuning | **FROZEN** (`6000/9000`) |
| Initial biomass | Tuning | **FROZEN** (`12000/27000`) |
| Nutrition coefficient | Tuning | **FROZEN** (`2500/2000`) |
| Environment thresholds | Architecture/tuning policy | **FROZEN** (compile-time) |
| Counter persistence / Snapshot v3 layout | Persistence policy | **FROZEN** |
| Stable slots | Lifecycle alternative | **BLOCKED** for v3 |
| New plants during Flora | Biology | **FROZEN** (deferred processing) |
| Additional Snapshot validation / stalled damaged state | Persistence | **FROZEN** |

Bite250 is FROZEN as the working global value (Phase 0.1). Bite500 remains a
sensitivity run only and is not an approved working value.

## 10. Core conformance test plan

All tests below are **NOT_IMPLEMENTED** until Stage 05-B implementation.
Independent no-consumer Core baselines for Species A and B are mandatory and
must remain separate from consumer scenarios; M1 remains reference only.

| # | Test | Setup | Action | Expected | Invariant | Subsystem |
|---:|---|---|---|---|---|---|
| 1 | Partial bite | Stem tissue 100; bite 250 | Eat | bite=100; tissue=0; biomass-100 | no negative tissue | Simulation/Eat |
| 2 | Exact-zero tissue | Stem tissue 250; bite250 | Eat | tissue=0; no underflow | segment unavailable | Simulation/Eat |
| 3 | Multiple organisms same segment | two organisms, same target | Eat in ascending slots | first bite; second no-op if tissue=0 | death only after Flora | Interaction/Plant |
| 4 | Zero unavailable same phase | tissue reaches 0 | later Eat same tick | no-op | no resurrection | Interaction |
| 5 | Compact removal order | [Root,Stem,L1,L2], L1=0 | Flora | [Root,Stem,L2] | relative order | Flora/Registry |
| 6 | Append after removal | remove Leaf, then Growth | Flora | new segment at end | count≤8 | Flora/Registry |
| 7 | Active capacity 8 | 8 active | attempt new | no new segment | active≤8 | Flora/Registry |
| 8 | No tombstone in Snapshot | save active segments | serialize | contiguous records | segment_count=active | Snapshot |
| 9 | Overlay after Compact mutation | refs for L2 after L1 removal | Flora+rebuild | refs map to new indices | no stale refs | World/Flora |
| 10 | Overlay rebuild after restore | save/restore | rebuild | same edible order/refs | deterministic | Snapshot/World |
| 11 | Uniform sparse slots | organism slots 0,3,7 | attempt Eat | target uses real slots | deterministic | Controller/Test |
| 12 | Counter success/no-op | one organism | mixed attempts | counter increments both | no reset | Controller/Test |
| 13 | Reused Registry slot | remove org, new org same slot | first Eat | counter=0 | no stale counter | Controller/Test |
| 14 | New segment same tick | create at Flora T | Eat at T | not selectable | earliest T+1 | Flora/Interaction |
| 15 | Deterministic replay | same seed/config/commands | replay | identical hashes/results | deterministic | Simulation |
| 16 | Mass balance (reference equations) | Eat/Growth/Regen | run | both balances hold | biomass/tissue conservation | Simulation |
| 17 | Full tick order checkpoints | plant death/Eat | full tick | checkpoints 1-9 hold | matches §9 | Simulation |
| 18 | Counter Snapshot persistence | active counters 0/max | save/restore | same counter/hash | roundtrip | Snapshot |
| 19 | Target list scoped to probe plant | two plants; probe one | Eat | only probe plant's Stem/Leaf in list | other plant excluded | Interaction/Uniform |
| 20 | Item-food success increments | Item-food available | Eat Item-food | no plant target; counter increments once | one increment per Eat | Interaction/Uniform |

### Test 3 details — multiple organisms, same segment

Test 3a (partial first bite, then remainder):

```text
setup: one Stem with tissue=500; bite=250; two organisms in Registry slots 0,1;
       both target the same Stem; Interaction ascending slot
slot 0 action: bite=min(250,500)=250; Stem tissue 250; biomass -250
slot 1 action: bite=min(250,250)=250; Stem tissue 0; biomass -250
Flora: Stem removed; plant death if no other Stem
expected: two successful bites; tissue=0; no negative tissue; death after Flora
invariant: sum(tissue) <= biomass; tissue >= 0
```

Test 3b (first bite zeroes, second no-op):

```text
setup: one Stem with tissue=250; bite=250; two organisms in Registry slots 0,1;
       both target the same Stem
slot 0 action: bite=250; Stem tissue=0; biomass -250
slot 1 action: target tissue=0 -> no-op; no biomass change
Flora: Stem removed; plant death if no other Stem
expected: one successful Eat, one no-op; death after Flora
invariant: tissue=0 immediately unavailable; no double consumption
```

Subsystem: Simulation Interaction + Plant Registry + Flora death.

### Test 6 details — append after removal (future Core conformance)

Setup preconditions:

```text
plant remains alive after removal (Root + at least one Stem);
Environment suitable;
active segment count < 8;
approved Growth contract reaches its new-segment condition;
biomass headroom meets the approved threshold;
a valid adjacent Empty cell exists.
```

Action:

```text
remove a zero-tissue Leaf/Stem in Flora (Compact shift);
then execute the approved Growth/new-segment step.
```

Expected:

```text
new segment appends at the end; no hole is created;
segment_count increases by 1;
new segment is not targetable in the creation tick.
```

Invariants:

```text
segment_count <= 8; sum(tissue) <= biomass;
no tombstone; relative order of survivors preserved.
```

Status: **FROZEN mechanics; NOT_IMPLEMENTED in Core**. Exact numeric values
are supplied by the test configuration; creation happens in the same Flora
tick when the FROZEN Growth conditions are met.

### Test 16 details — mass balance (reference equations)

Biomass balance:

```text
initial_biomass
+ growth_biomass_added
+ regeneration_biomass_added
- consumed_biomass_total
- biomass_discarded_on_death
== final_active_biomass
```

- `growth_biomass_added`: sum of actual positive biomass deltas during Growth;
- `regeneration_biomass_added`: sum of actual biomass deltas during Regeneration;
- `consumed_biomass_total`: sum of actual bite amounts (not the number of bites);
- `final_biomass`: biomass after the final Eat/Flora state being checked.

Tissue balance:

```text
initial_tissue
+ regeneration_tissue_added
+ new_segment_tissue
- consumed_tissue
- removed_zero_tissue
- tissue_discarded_on_death
== final_active_tissue
```

- `regeneration_tissue_added`: sum of actual `add_t` during Regeneration;
- `new_segment_tissue`: tissue of newly created segments (taken from
  unallocated biomass, not added to biomass);
- `consumed_tissue`: actual tissue removed by Eat; in M1 Eat consumes the same
  number from biomass and tissue, but the balances remain separate;
- `removed_zero_tissue`: tissue lost by zero-tissue removal; normally 0.
- `biomass_discarded_on_death`: biomass remaining in a dead plant at death.
- `tissue_discarded_on_death`: tissue remaining in a dead plant at death.
- No Item is created from discarded mass.
- Do not mix biomass balance with tissue balance.

Status: these are **reference-model equations** and must be adapted to the
finally approved Growth/Regeneration semantics before Core implementation.

### Test 17 details — full tick order checkpoints

1. Eat immediately reduces biomass and target tissue.
2. tissue=0 is immediately unavailable to subsequent Eat attempts in the same
   Interaction phase.
3. Segment Registry record and overlay refs are not physically removed in the
   middle of Interaction.
4. Flora removes zero-tissue segments and performs Compact shift.
5. Plant death is determined after structural segment update.
6. Growth/Regeneration runs in the approved order after zero removal.
7. Overlay is updated/valid before the corresponding stabilize.
8. Physiology runs after Flora.
9. New segments cannot be targeted by Eat in their creation tick.

Status: checkpoints 1-6 and 7-9 follow the Stage 05 order and the FROZEN
Growth/Regeneration contract. Do not change the main tick order.

### Analytical model test set (M1-REF-2.0) — not Core conformance

The analytical scenarios are separate from the Core conformance table above.
There are 32 independent scenarios; no synthetic checkpoint rows are counted
as scenarios. They are recorded in:

```text
docs/analysis/stage05_b_4_5/results/scenarios.csv
```

Coverage:

- Regeneration: full/partial Stem restore, multiple Stem/Leaf priority, zero
  regen, zero biomass headroom, max biomass + damage, full restore without
  same-tick Growth, reserve independence, add_t==add_b.
- Growth: zero/sufficient reserve, threshold same tick, growth_rate=0,
  biomass=max, insufficient reserve, no free cell, one segment/tick, capacity
  8, type selection, Growth after full state.
- Geometry: minimum cell index, duplicate candidates, two plants same cell,
  freed cell reused same Flora, Registry ordering with reversed input,
  per-slot no-reprocess, deterministic repeat.
- Consumption/lifecycle: zero Leaf removal, last Stem death/cleanup/discard,
  no processing after death, unsuitable Environment, damage then Regeneration,
  duplicate Registry slot rejected by the one-pass guard.

All 32 independent analytical scenarios pass in the reference run; duplicate
checkpoint rows were removed. This is `NOT_VERIFIED_IN_CORE`.

## 11. Open decisions

Phase 0.1 resolved the formerly open bite, species/tuning, environment-policy,
new-plant scheduling and stalled-Snapshot items by explicit user approval.
Remaining open items at this contract level:

1. Real organism target selection policy (Controller/Brain).
2. Stable slots or rejection under v3.
3. Future additional Snapshot validation beyond the currently FROZEN rules,
   only if a later contract requires it (without changing v3 layout).

## 12. Freeze recommendation

- **Compact lifecycle:** **FROZEN by user confirmation**. No static
  contradiction with PLANTS v3 was found; runtime is not implemented.
- **Uniform targeting formula:** **FROZEN by user confirmation**, subject to
  future Core conformance tests.
- **Focus policies:** FROZEN as test-only methodology.
- **FROZEN** Growth/Regeneration and spatial rules from Stage 05-B.4.5.
- **FROZEN by Stage 05-B Phase 0.1:** Bite250, Species A/B parameter sets,
  initial composition, growth/regen rates, tissue caps, initial biomass,
  nutrition, suitability thresholds, new-plant Flora deferral and stalled
  damaged Snapshot acceptance.
- **Counter persistence and Snapshot v3 counter layout are FROZEN by Stage
  05-B Phase 0.**
- **Do not choose** Stable slots under current v3.

## 13. Git and change report

Before this stage:

```text
Branch: main
HEAD:   c39caee069882e0f6847419a4316281f23c627e3
 M README.md
 M docs/PROJECT_ROADMAP.md
 M docs/stages/README.md
 M docs/stages/STAGE_04_3_W.md
 M docs/stages/STAGE_04_4.md
 M docs/stages/STAGE_04_5.md
 M docs/stages/STAGE_04_6_DESIGN.md
 M docs/stages/STAGE_04_DESIGN.md
?? docs/analysis/
?? docs/stages/STAGE_05_DESIGN.md
```

Created by this stage:

```text
docs/analysis/stage05_b_4_4_4/STAGE_05_B_4_4_4_BIOLOGICAL_CONTRACT.md
```

No Core, Desktop, tests, configs, Snapshot implementation or runtime limits
were changed. No commit, push, reset, rebase, stash, amend or branch switch
was performed.

Final Git status is reported in the accompanying agent response after the
whitespace/diff checks.
