# Stage 05-B.4.4.3 — Reference Model Reproducibility and Contract Closure

Model id: **M1-REF-1.3**
Status labels: **VERIFIED**, **PROPOSED**, **OPEN**, **BLOCKED**.
This report is a historical B.4.4.3 snapshot; it froze no decision at that time.
Stage 05-B Phase 0 later froze Uniform counter persistence and its v3 layout
(see B.4.4.4 and B.4.8); those Phase 0 decisions supersede the OPEN/non-persistent
statements below. Phase 0.1 later approved Bite250, Species A/B parameter
values, initial composition, growth/regen rates, suitability thresholds,
new-plant Flora deferral, stalled damaged Snapshot acceptance and mandatory
no-consumer A/B baselines; OPEN/PROPOSAL labels in this historical report
remain as of B.4.4.3 and are not current statuses. Phase 0.2 later clarified
that the Uniform target list is scoped to the plant in the selected probe-cell;
analytical results were not changed.

## 1. Summary

- **VERIFIED**: Compact lifecycle is compatible with the current PLANTS v3 representation: `segment_count` is the active count, active records are contiguous, no tombstones are stored.
- **VERIFIED**: Constant Registry slot index is a deterministic Uniform targeting base. Counters are per-organism Core organism-slot state; Phase 0 persists them in Snapshot v3 at organism record +87.
- **VERIFIED**: Tick ordering prevents a new Flora segment from being eaten in the same tick and makes tissue=0 immediately unavailable.
- **VERIFIED**: Bite 250 and 500 were both simulated for all 108 consumer scenarios. Aggregate outcomes change; full results are in CSVs.
- **VERIFIED**: Mass balance passes for all 108 consumer scenarios, 108 Focus variants, 72 lifecycle pairs, 12 no-consumer scenarios, and 72 free-space scenarios.
- **PROPOSED**: Compact lifecycle as the v3-compatible reference.
- **OPEN** at B.4.4.3 time: Stable slots, retarget policy, free-cell insertion policy, stall Snapshot validation, tuning values. Counter persistence was later FROZEN by Phase 0.

## 2. Reference configuration and model id

M1 single-pool regenerative model, compact lifecycle, integer-only.

| Parameter | Species A | Species B |
|---|---:|---:|
| initial biomass | 12000 | 27000 |
| max biomass | 24000 | 63000 |
| max segment tissue | 6000 | 9000 |
| growth rate | 8 | 4 |
| regeneration rate | 40 | 20 |
| nutrition per 1000 biomass | 2500 | 2000 |
| initial segments | 1R + 1S(6000) + 1L(6000) | 1R + 1S(9000) + 2L(9000 each) |

Common:

```text
bite = 250 or 500 (separate runs)
environment cycle = 6000
temperature = 18000 +/- 5000
humidity = 550 +/- 150
suitable = 4411/6000; max off-gap = 990 ticks
Eat schedule = start + k*N, N in {5,10,15}
start in {0,500}
organism slots = initial Registry slots 0..m-1
targeting = Stem / Leaf / Uniform
lifecycle = Compact (primary); Stable slots (sensitivity)
free adjacent = always / never / from tick 30000
horizon = 60000 ticks
```

## 3. Compact lifecycle contract

**PROPOSED** and **VERIFIED** against the existing v3 PLANTS shape:

```text
remove Stem/Leaf with tissue == 0
remaining active segments shift left; relative order preserved
new segment appends at the end
segment_count = number of active segments (1..8)
segments[0..segment_count-1] are active and serialized contiguously
no empty records, no tombstones, no segment IDs
```

Consequences:

- segment indices are not persistent identifiers; they change after removal;
- overlay refs encode plant slot + segment index and must be rebuilt/remapped
  after Compact removal; no persistent segment ID is introduced;
- regeneration order is current array order (Stem first, then Leaves ascending);
- Uniform uses current active order;
- a historical plant may create more than 8 segments over its life; Snapshot
  stores only the current active <=8;
- after restore, active order and overlay rebuild preserve the same edible list.

## 4. Uniform targeting contract

**PROPOSED** reference policy:

```text
organism_slot = persistent Registry slot index (not active ordinal)
counter is per organism, starts 0, increments on every Eat attempt
target = active_edible[(counter + organism_slot) % active_edible_count]
active_edible = current Compact order of Root-excluded active segments
empty list -> no-op; counter still increments
```

Behavior:

- organism removal: no target; its counter is discarded (test-controller state);
- new organism: fresh counter 0 in its Registry slot; if a slot is reused,
  the slot index is reused but the counter is new;
- sparse Active slots (e.g., 0,3,7) use 0,3,7, not active ordinals;
- compact removal changes the active list and therefore the next target;
- new segments append and become available on the next tick;
- target index may resolve to a different segment after list mutation;
- Phase 0 later added a persistent `uniform_attempt_counter` u32 at organism
  record +87; it belongs to Core organism-slot state, not Plant state. This
  supersedes the earlier non-persistent reference-model behavior.

Alternative active-ordinal formula was rejected for the reference because it
renumbers when organisms are removed/reused, making target history unstable.

## 5. Tick ordering and segment availability

**VERIFIED** reference order:

```text
1. Interaction: all organisms ascending Registry slot
   - Eat reduces biomass and target tissue immediately
   - tissue=0 is immediately unavailable to later Eat attempts
   - segment record and overlay ref may still exist
2. Zero-tissue removal: Compact shifts/removes records
3. Death check: no Stem -> plant dead
4. Flora update (suitable only):
   - damaged -> Regeneration
   - undamaged -> Growth, then possibly one new segment
5. New segment exists only after Flora; cannot be selected earlier this tick
```

Expected cases:

| Case | Expected result |
|---|---|
| Two organisms target the same 250-tissue Stem | first bite reaches 0; second no-op; Flora removes Stem; plant dies |
| Leaf reaches 0 during Interaction | subsequent Leaf target no-op; Flora removes Leaf; Compact shifts |
| New segment created at Flora tick T | not targetable at T; first targetable at T+1 |
| Segment removed by Compact | later same tick uses old record only for no-op checks; next tick uses shifted indices |
| Regeneration | never creates segments; only repairs existing records |

## 6. Bite 250 vs 500

Full CSVs:

```text
docs/analysis/stage05_b_4_4_3/results/consumers_bite250.csv
docs/analysis/stage05_b_4_4_3/results/consumers_bite500.csv
```

Aggregate over 108 consumer scenarios:

| Metric | bite 250 | bite 500 |
|---|---:|---:|
| dead / alive | 70 / 38 | 72 / 36 |
| eat attempts | 1,154,428 | 1,142,030 |
| successful Eat | 17,241 | 3,474 |
| partial bites | 62 | 50 |
| no-op attempts | 1,137,187 | 1,138,556 |
| consumed biomass | 4,302,550 | 1,726,020 |
| growth biomass added | 1,289,868 | 1,138,748 |
| regeneration biomass added | 2,960,750 | 489,520 |
| new segments | 167 | 144 |
| removed zero segments | 174 | 151 |

Interpretation:

- bite500 halves the number of successful bites but doubles each bite;
- total consumed biomass is lower in aggregate mainly because plants die
  earlier and fewer regeneration/feeding cycles occur across all scenarios;
- bite500 increases deaths by 2 and reduces alive scenarios by 2;
- Focus Leaf still stays alive for all 36 Focus scenarios under both bites;
  this remains a target-policy artifact (fixed/same-kind no-op behavior).

Selected exact scenarios:

| Scenario | bite 250 | bite 500 |
|---|---|---|
| A m1 N5 s500 Stem | D@1075, consumed 29000 | D@595, consumed 9800 |
| B m1 N5 s500 Stem | D@795, consumed 14900 | D@610, consumed 11200 |
| A m1 N5 s500 Leaf | alive, consumed 29000 | alive, consumed 9800 |
| A m1 N15 s500 Uniform | alive, final 15750 | D@3050, final 2336 |
| B m1 N10 s500 Uniform | D@3460, final 20 | D@1390, final 0 |
| B m8 N15 s500 Uniform | D@740, final 0 | D@605, final 0 |

Full 250/500 outcome matrices are in the CSVs; no approximate results are
substituted.

## 7. Consumption metrics and mass balance

Each CSV contains:

```text
eat_attempts
successful_eat_attempts
partial_bites
no_op_attempts
consumed_biomass_total
growth_biomass_added
regeneration_biomass_added
regeneration_tissue_added
final_biomass / final_tissue
growth_invocations / positive_growth_invocations
regeneration_invocations / regeneration_segment_ops
new_segments / new_segment_tissue
removed_zero_segments / removed_zero_tissue
max_unallocated / avg_unallocated
max_biomass_tick
```

Mass balance asserted per scenario:

```text
initial_biomass + growth_biomass_added + regeneration_biomass_added
    - consumed_biomass_total == final_biomass
initial_tissue + regeneration_tissue_added + new_segment_tissue
    - consumed_biomass_total - removed_zero_tissue == final_tissue
```

`removed_zero_tissue` is 0 in all runs: zero-tissue removal does not lose
positive tissue. Partial last bites are counted explicitly.

Examples:

- A m1 N5 s500 Stem, bite250: `12000+0+23000-29000=6000`.
- A m1 N5 s500 Leaf, bite250: `12000+18000+23000-29000=24000`.
- A m1 N5 s500 Uniform, bite250: `12000+24+46450-58450=24`.
- B m1 N5 s500 Leaf, bite500: `27000+45000+2200-11200=63000`.
- No consumers A: `12000+12000+0-0=24000`.

All scenarios pass.

## 8. Focus Leaf retarget variants

Full CSV:

```text
docs/analysis/stage05_b_4_4_3/results/focus_variants.csv
```

| Variant | Dead / alive | Notes |
|---|---:|---|
| Fixed initial Leaf | 0 / 36 | after removal target no-op; plant grows; artifact |
| Retarget same kind | 0 / 36 | targets next/new Leaf; often Stem-only final; no death |
| Retarget any edible | 35 / 36 | after Leaf gone targets Stem; only A m1 N15 s500 alive |

Any-edible exact death matrix (`N5@0 | N5@500 | N10@0 | N10@500 | N15@0 | N15@500`):

```text
A m1: 235 | 1655 | 470 | 3180 | 6225 | A
A m4: 55  | 575  | 110 | 690  | 165  | 905
A m8: 25  | 535  | 50  | 570  | 75   | 605
B m1: 560 | 1395 | 2830| 3450 | 9240 | 9230
B m4: 130 | 645  | 260 | 820  | 390  | 1070
B m8: 70  | 570  | 140 | 640  | 210  | 755
```

These are test strategies, not biological rules.

## 9. No-consumer and free-space results

No-consumer CSV:

```text
docs/analysis/stage05_b_4_4_3/results/no_consumers.csv
```

Start 0 and 500 are identical (no Eat). Exact:

| Sp | Free | final B/T | R/S/L | Growth inv/pos/add | new | max tick | max/avg unalloc |
|---|---|---|---:|---:|---:|---:|---:|
| A | always | 24000/24000 | 1/2/2 | 44110/1500/12000 | 2 | 1999 | 5992/74 |
| A | never | 24000/12000 | 1/1/1 | 44110/1500/12000 | 0 | 1999 | 12000/11750 |
| A | from 30000 | 24000/24000 | 1/2/2 | 44110/1500/12000 | 2 | 1999 | 12000/5850 |
| B | always | 63000/63000 | 1/2/5 | 44110/9000/36000 | 4 | 12677 | 8996/1126 |
| B | never | 63000/27000 | 1/1/2 | 44110/9000/36000 | 0 | 12677 | 36000/32318 |
| B | from 30000 | 63000/63000 | 1/2/5 | 44110/9000/36000 | 4 | 12677 | 36000/14619 |

Free consumer CSV:

```text
docs/analysis/stage05_b_4_4_3/results/free_consumers.csv
```

- `never`: 24 dead / 12 alive; 0 new segments.
- `from 30000`: 24 dead / 12 alive; 48 new segments total.
- Death/survival ordering is unchanged by free mode in these 36 one-organism
  scenarios; final tissue and segment count change for Focus Leaf survivors.

## 10. Snapshot v3 consistency

**VERIFIED** for Compact:

- active segments serialized contiguously;
- `segment_count` equals active count (1..8);
- no tombstones;
- order preserved on restore;
- overlay rebuild uses Plant registry + segment index; no persistent segment ID;
- overlay refs must be rebuilt after Compact removal; this is already required
  by the design's derived-overlay rule;
- no PLANTS layout change/version change;
- Phase 0 adds only the SIMULATION organism counter (`u32`, +87; record 91 B;
  SIMULATION 3104 B), not a PLANTS change.

**BLOCKED** for Stable slots with current v3:

- no alive/tombstone field in the segment record;
- `segment_count` semantics for holes is undefined;
- slot reuse has no segment generation/identity;
- options require a validation/enum change (kind sentinel, flags bit) or a new
  field/section (v4). None is authorized here.

## 11. Reproducibility and artifacts

Reference script (in repo, analysis-only, not production build):

```text
docs/analysis/stage05_b_4_4_3/m1_reference.py
```

Run:

```bash
python3 docs/analysis/stage05_b_4_4_3/m1_reference.py --all
python3 docs/analysis/stage05_b_4_4_3/m1_reference.py --focus
python3 docs/analysis/stage05_b_4_4_3/m1_reference.py --lifecycle
python3 docs/analysis/stage05_b_4_4_3/m1_reference.py --noorg
python3 docs/analysis/stage05_b_4_4_3/m1_reference.py --free
```

Results:

```text
docs/analysis/stage05_b_4_4_3/results/consumers_bite250.csv
docs/analysis/stage05_b_4_4_3/results/consumers_bite500.csv
docs/analysis/stage05_b_4_4_3/results/focus_variants.csv
docs/analysis/stage05_b_4_4_3/results/uniform_lifecycle.csv
docs/analysis/stage05_b_4_4_3/results/no_consumers.csv
docs/analysis/stage05_b_4_4_3/results/free_consumers.csv
```

The simulator is integer-only, uses exact Environment intervals, and asserts
mass balance and Plant invariants. Repeated selected runs produce identical
results.

## 12. Open decisions and recommendations

### OPEN (historical as of B.4.4.3; see Phase 0.1 note above)

1. Compact vs Stable slots for the final biology contract.
2. Tombstone encoding/validation if Stable slots is chosen.
3. Uniform target policy after Compact removal and new-segment insertion.
4. Focus retarget policy: fixed / same-kind / any-edible.
5. Free-cell insertion policy for Stable/reuse.
6. Snapshot rejection of `biomass==max && sum==biomass && damaged`.
7. Growth/Regeneration semantics and rate assignment.
8. Threshold policy (compile-time vs v4 persistent).
9. Tuning values: bite 250/500, regen40/20, growth8/4, tissue caps,
   initial biomass, demo density.

### Recommendations

- **PROPOSED**: Compact lifecycle for the first v3-compatible reference.
- **PROPOSED** at B.4.4.3 time: Uniform uses constant Registry slot index and
  current Compact edible order. Phase 0 later froze counter persistence in v3;
  counter remains Core organism-slot state, not Plant or Desktop state.
- **PROPOSED**: Focus tests use Fixed, Same-kind, Any-edible only as test
  strategies; do not treat their survival as plant biology.
- **PROPOSED**: Keep bite250 as the current reference baseline; bite500 is a
  separate sensitivity config, not a replacement.
- **OPEN**: Final tuning after Compact + policy approval; current results show
  Focus Stem death, Any-edible death, and 4/8-organism pressure.

## 13. Git state

```text
Branch: main
HEAD:   c39caee069882e0f6847419a4316281f23c627e3
```

Expected changed/untracked artifacts:

```text
docs/analysis/stage05_b_4_4_3/m1_reference.py
docs/analysis/stage05_b_4_4_3/STAGE_05_B_4_4_3_REFERENCE_MODEL.md
docs/analysis/stage05_b_4_4_3/results/*.csv
```

Core, Desktop, tests, configs, Snapshot implementation and runtime limits
were not modified. No commit, push, reset, rebase, stash or amend was executed.
