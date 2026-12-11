# Stage 05-B.4.5 — Growth/Regeneration Contract and Reference Model Alignment

**Status:** analytical/documentation stage. No Core implementation.

Reference model: **M1-REF-2.0**.

## 1. Purpose and scope

This stage aligns the analytical Growth/Regeneration model with the
user-confirmed Stage 05-B.4.5 rules and adds a real-grid, multi-plant
reference model.

Deliverables:

- M1-REF-2.0 simulator and 32 independent analytical scenarios;
- updated biological contract;
- exact mass accounting including death discard;
- deterministic reproducibility artifacts.

## 2. Source evidence and limitations

Read and used:

```text
docs/stages/STAGE_05_DESIGN.md
docs/analysis/stage05_b_4_4_4/STAGE_05_B_4_4_4_BIOLOGICAL_CONTRACT.md
docs/analysis/stage05_b_4_4_3/STAGE_05_B_4_4_3_REFERENCE_MODEL.md
docs/analysis/stage05_b_4_4_3/m1_reference.py
```

Limitations:

- M1-REF-2.0 is **NOT Core**; all results are `NOT_VERIFIED_IN_CORE`.
- Environment is supplied as explicit suitable/unsuitable booleans in these
  analytical tests, not as a full production tick pipeline.
- Consumption is represented by direct tissue damage; it is not a Controller
  simulation.
- World models occupancy only by other Plant segments. It does not represent
  Bodies, Items, Soil, or other cell blockers. A free cell in M1 means only
  "no other Plant segment occupies this cell".
- M1 does not prove the full Core placement/occupancy contract.
- Core-derived references and Desktop overlay references are not modelled.
- These limitations do not weaken the checks for ascending Registry slot
  order, 8-neighborhood candidate enumeration, deduplication, ascending
  cell_index, immediate Plant occupancy updates, and Plant-to-Plant conflicts.
- New plants appearing during a Flora update are not modelled; the contract
  keeps that policy OPEN.
- No production code, tests, configs, Snapshot implementation or runtime
  limits were changed.

## 3. M1-REF-2.0 differences from M1-REF-1.3

| Area | M1-REF-1.3 | M1-REF-2.0 |
|---|---|---|
| Regeneration tissue/biomass | `add_t` and `add_b` limited separately; could differ | `add_t == add_b == add`, jointly limited by budget, segment headroom, biomass headroom |
| Regeneration processing | Could continue after partial repair | Stops immediately if current segment is not fully restored |
| Regeneration reserve | Could use Growth headroom | Uses new external biomass independently; Growth reserve unchanged |
| Growth | Simplified/consumer model | Explicit external biomass inflow; reserve; full new segment; one per tick; type rule |
| Space | Binary free/never/from | Real grid, 8-neighborhood, occupied cells, multiple plants |
| Death | No discard diagnostics | Explicit `biomass_discarded_on_death`, `tissue_discarded_on_death` |
| Multi-plant | Not modelled | Persistent Registry slots, ascending processing, immediate occupancy, conflicts |
| Tests | Consumer/Focus reference | 32 independent analytical Growth/Regeneration/geometry/lifecycle scenarios |

Historical M1-REF-1.3 artifacts remain unchanged.

## 4. FROZEN rules transferred to the contract

The following user-confirmed rules are now FROZEN in
`STAGE_05_B_4_4_4_BIOLOGICAL_CONTRACT.md`, but still `NOT_IMPLEMENTED` in Core:

1. After zero removal/Compact and viability check:
   - dead plant: remove remaining segments/refs, no Growth/Regeneration;
   - unsuitable Environment: neither process;
   - damaged Stem/Leaf: Regeneration only;
   - no damage: Growth only.
2. Damage blocks Growth even if regeneration cannot repair.
3. Regeneration:
   - external new biomass, not Growth reserve;
   - `add=min(budget, segment_headroom, biomass_headroom)`;
   - `tissue += add`, `biomass += add`, `add_t == add_b`;
   - Stem first by Compact index, then Leaf;
   - stop immediately if current segment not fully restored;
   - no budget carry; no Growth in the same tick; Growth waits for next
     suitable Flora tick after full restoration.
4. Growth:
   - `new_biomass=min(growth_rate, max_biomass-biomass)`;
   - reserve = biomass - sum(tissue);
   - one new segment if no damage, active<8, reserve>=max_tissue, free adjacent;
   - new segment full tissue from reserve; biomass unchanged;
   - `growth_rate==0` can still create from existing reserve;
   - biomass==max does not block creation from reserve;
   - no free cell: reserve accumulates; no partial segment.
5. Spatial:
   - 8-neighborhood; ascending `cell_index`; unique/free cells; no RNG;
   - plants ascending persistent Registry slot;
   - occupancy immediate; freed cell can be reused same Flora;
   - first plant claims contested cell; later sees occupied;
   - earlier plants not reprocessed;
   - new segments not targetable until next tick.
6. Death/discard:
   - all remaining segments/refs removed; no Item;
   - `biomass_discarded_on_death` and `tissue_discarded_on_death` tracked;
   - `biomass==max && damaged` is valid; Regeneration may be blocked by zero
     biomass headroom and Growth remains forbidden.

Tuning values and Open questions remain unchanged and are not frozen.

## 5. Reference scenarios and results

Script:

```text
docs/analysis/stage05_b_4_5/m1_ref_2_0.py
```

Results:

```text
docs/analysis/stage05_b_4_5/results/scenarios.csv
```

Run:

```bash
python3 docs/analysis/stage05_b_4_5/m1_ref_2_0.py
```

The script performs 32 independent analytical scenarios and asserts all
invariants and mass balances. Duplicate checkpoint rows were removed rather
than counted as extra scenarios. Result: **32 / 32 pass**.

### Groups

| Group | Coverage | Result |
|---|---|---|
| Regeneration | full/partial Stem, priority, zero budget/headroom, max biomass, next tick, reserve independence | pass |
| Growth | reserve flow, threshold, zero rate, max biomass, no free cell, one/tick, cap8, type | pass |
| Geometry / multi-plant | min cell, duplicate candidates, same-cell conflict, freed cell, reversed Registry input, no-reprocess, duplicate-slot rejection, determinism | pass |
| Consumption / lifecycle / death | damage, unsuitable Environment, zero Leaf, death cleanup/discard/mass, no post-death processing | pass |

No checkpoint rows are counted as independent scenarios. Combined coverage:
13 covers threshold creation; 10 covers add equality; 19 covers freed-cell
reuse; 31 covers death cleanup/occupancy/discard/mass; 34 covers no processing
after death; `registry_duplicate_slot_rejected` covers the one-pass guard.

### Selected exact results

| Scenario | Result |
|---|---|
| 1 full restore one Stem | initial 100/100 -> final 500/500; regen 400/400 |
| 2 full restore two Stems | initial 200/200 -> final 1000/1000; regen 800/800 |
| 4 partial first Stem stop | first Stem 200, second remains 100; regen 100/100 |
| 5 zero regen | tissue stays 100; regen invocation 1, Growth 0 |
| 6 zero biomass headroom | tissue stays 100; regen invocation 1, Growth 0 |
| 8 full restore, no same-tick Growth | final 1000/1000; Growth invocations 0 |
| 9 Growth after full state | final biomass 1100; Growth invocation 1 |
| 10 reserve independence + equality | reserve unchanged; add_t=add_b=100 |
| 12 zero reserve accumulate | final biomass 550; no new segment |
| 13 threshold same tick | new segment 1; final 1000/1000 |
| 15 growth_rate=0 with reserve | new segment 1; biomass unchanged 1000 |
| 16 biomass=max with reserve | new segment 1; biomass 1000 |
| 18 no free cell | no new segment; biomass 2000, tissue 1000 |
| 19 freed cell same Flora | later plant uses freed cell |
| 20 one segment/tick | exactly 1 new segment |
| 21 eight-segment cap | no new segment; occupancy 8 |
| 25 two plants same cell | first claims; second chooses different cell |
| registry duplicate slot | expected AssertionError; first plant processed once |
| 31 last Stem death/cleanup/mass | occupancy 0; discarded 400/400; mass balance |
| 32 unsuitable Environment | no Growth/Regeneration; no mass/occupancy change |
| 33 consumption then regeneration | damage actual 100; regen selected; Growth not run |
| 34 no processing after death | dead plant remains inactive; counters unchanged |

Exact per-scenario fields are in `scenarios.csv`.

## 6. Mass balance

The reference model checks mass balance and Plant invariants after damage, zero removal, death discard, each Regeneration, each Growth, each processed plant, and the completed Flora pass:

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

Meaning:

- Growth/Regeneration are separate external biomass inflows;
- Eat consumption is separate;
- zero-tissue removal contributes no positive tissue loss
  (`removed_zero_tissue=0`);
- new segment tissue comes from reserve and does not increase biomass;
- dead plant remaining biomass/tissue is a separate discard flow;
- no Item is created from discard.

All 32 independent scenarios pass both equations. Example death scenario:

```text
initial 400/400; consumed 0; growth/regen 0;
discarded 400/400; final active 0/0
```

## 7. Determinism and RNG

- Repeated execution with identical inputs produced identical
  `scenarios.csv`; final SHA256 is
  `16c884b79be6e5f6569e0216233458bfe220dcd5b0a6809c48d9bd43bb900ece`.
- Scenario 29 runs two separate fixtures and compares biomass, active state, and
  segment `(kind,tissue,cell)`; its CSV row is derived from its own fixture, not
  from a previous scenario.
- Duplicate Registry slot is covered by a dedicated scenario that expects its
  AssertionError and verifies one processing of the first plant.
- No `random`, RNG import, wall-clock, FPS or platform-dependent operations are
  used in the reference script.
- The same seed/configuration is therefore not applicable here: this analytical
  model has no RNG input; determinism is pure integer execution.

## 8. Snapshot v3 impact

At the time of B.4.5 no Snapshot v3 layout change was made. Stage 05-B
Phase 0 later added the Uniform counter to the SIMULATION organism record
(`u32` at +87; record 91 B; SIMULATION 3104 B); PLANTS layout is unchanged.

M1 checks Plant-segment occupancy only. It does not model Bodies, Items, Soil,
other blockers, Core-derived references, or Desktop overlay refs. A free cell in
M1 means only that no other Plant segment occupies it. Therefore M1 does not
prove the full Core placement/occupancy contract; that remains future
Core/Desktop conformance work. These limits do not weaken the tested Registry
ordering, 8-neighborhood/dedup/cell_index, immediate Plant occupancy, and
Plant-to-Plant conflict rules.

Consequences of the new rules:

- Compact active records and `segment_count=active` remain compatible with the
  static PLANTS shape.
- The new contract does not add persistent fields.
- If future implementation needs extra validation for stalled damaged states,
  that is a separate OPEN decision.
- `biomass==max_biomass && damaged` remains a valid state; it is not
  automatically invalid.
- Core serializer/parser/roundtrip/corruption/replay remain
  `NOT_IMPLEMENTED` / `NOT_VERIFIED_IN_CORE`.

## 9. Open questions

- Specific species values, growth/regen rates, tissue caps, initial biomass,
  nutrition.
- Bite 250 vs 500.
- Environment threshold policy (compile-time vs v4 persistent).
- Real organism target selection (Controller/Brain).
- Stable slots (BLOCKED for v3).
- Behaviour for new plants appearing during Flora update.
- Additional Snapshot validation, if required.
- Stalled damaged state policy.

**Phase 0.1 note:** Bite250, Species A/B values, initial composition,
growth/regen rates, suitability threshold policy/values, new-plant Flora
deferral and stalled damaged Snapshot acceptance were later approved by the
user and are FROZEN in the current design. Mandatory independent no-consumer
A/B Core baselines are also FROZEN and separate from consumer runs. The list
above is historical as of B.4.5; experimental results were not changed.

## 10. Reproducibility and artifacts

Created by this stage:

```text
docs/analysis/stage05_b_4_5/m1_ref_2_0.py
docs/analysis/stage05_b_4_5/results/scenarios.csv
docs/analysis/stage05_b_4_5/STAGE_05_B_4_5_GROWTH_REGENERATION_REFERENCE.md
```

Updated:

```text
docs/analysis/stage05_b_4_4_4/STAGE_05_B_4_4_4_BIOLOGICAL_CONTRACT.md
```

Historical artifacts B.4.4.3 are not modified.

## 11. Branch, HEAD, change report

Before this stage, the repository was on `main` with HEAD
`c39caee069882e0f6847419a4316281f23c627e3` and existing user changes.
The exact before/after Git status is reported by the agent response after the
final checks. No commit, push, reset, rebase, stash, amend or branch switch was
performed. Core, Desktop, tests, configs, Snapshot implementation and runtime
limits were not modified.
