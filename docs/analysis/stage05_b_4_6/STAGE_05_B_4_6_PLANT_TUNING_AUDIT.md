# Stage 05-B.4.6 — Plant Tuning and Environment Threshold Audit

Status labels: **FROZEN**, **EXISTING CANDIDATE (not approved)**, **PROPOSED
RECOMMENDATION**, **OPEN**, **NOT_VERIFIED_IN_CORE**.

This is an analytical audit. It does not implement Core and does not freeze
any numeric value.

## 1. Source inventory and evidence references

Primary sources:

```text
docs/stages/STAGE_05_DESIGN.md
docs/analysis/stage05_b_4_4_4/STAGE_05_B_4_4_4_BIOLOGICAL_CONTRACT.md
docs/analysis/stage05_b_4_5/STAGE_05_B_4_5_GROWTH_REGENERATION_REFERENCE.md
docs/analysis/stage05_b_4_5/m1_ref_2_0.py
docs/analysis/stage05_b_4_5/results/scenarios.csv
docs/analysis/stage05_b_4_4_3/STAGE_05_B_4_4_3_REFERENCE_MODEL.md
docs/analysis/stage05_b_4_4_3/results/consumers_bite250.csv
docs/analysis/stage05_b_4_4_3/results/consumers_bite500.csv
docs/analysis/stage05_b_4_4_3/results/no_consumers.csv
docs/analysis/stage05_b_4_4_3/results/focus_variants.csv
docs/analysis/stage05_b_4_4_3/results/free_consumers.csv
```

No standalone B.0/B.1/B.2/B.3 report files exist in the local repository.
Their surviving evidence is represented by the B.4.4.3 report and CSVs above.

Critical evidence limitation:

- B.4.4.3 consumer CSVs were produced by **M1-REF-1.3**, whose Regeneration
  accounting predates the FROZEN B.4.5 contract.
- Those CSVs are useful for direction and bite-sensitivity, but they are not
  exact predictions for M1-REF-2.0 or future Core behavior.
- M1-REF-2.0 currently has 32 independent analytical scenarios; it does not
  contain the full A/B consumer matrix.
- All model outputs are `NOT_VERIFIED_IN_CORE`.

## 2. Current candidate parameter table

| Parameter | Candidate | Status |
|---|---:|---|
| Species A max biomass | 24000 | EXISTING CANDIDATE |
| Species A max segment tissue | 6000 | EXISTING CANDIDATE |
| Species A nutrition /1000 biomass | 2500 | EXISTING CANDIDATE |
| Species A growth rate | 8 | EXISTING CANDIDATE |
| Species A regeneration rate | 40 | EXISTING CANDIDATE |
| Species A initial biomass | 12000 | EXISTING CANDIDATE |
| Species A initial segments | 1 Root + 1 Stem(6000) + 1 Leaf(6000) | EXISTING CANDIDATE |
| Species B max biomass | 63000 | EXISTING CANDIDATE |
| Species B max segment tissue | 9000 | EXISTING CANDIDATE |
| Species B nutrition /1000 biomass | 2000 | EXISTING CANDIDATE |
| Species B growth rate | 4 | EXISTING CANDIDATE |
| Species B regeneration rate | 20 | EXISTING CANDIDATE |
| Species B initial biomass | 27000 | EXISTING CANDIDATE |
| Species B initial segments | 1 Root + 1 Stem(9000) + 2 Leaf(9000 each) | EXISTING CANDIDATE |
| Bite size | 250 or 500 | OPEN |
| day_cycle_ticks | 6000 | EXISTING CANDIDATE |
| temperature base/amplitude | 18000 / 5000 | EXISTING CANDIDATE |
| humidity base/amplitude | 550 / 150 | EXISTING CANDIDATE |
| temperature suitability | [14000, 22000] | OPEN policy/value |
| humidity suitability | >=450 | OPEN policy/value |
| precipitation period/intensity | 9000 / 300 | EXISTING CANDIDATE |
| max active segments | 8 | FROZEN architecture |
| Snapshot PLANTS v3 layout | unchanged | FROZEN architecture |

FROZEN and not part of this audit:

- Compact lifecycle; Uniform target formula; Growth/Regeneration selection and
  execution; spatial placement; Registry ordering; death/discard semantics;
  PLANTS v3 layout.

## 3. Bite 250 versus 500 — actual B.4.4.3 CSV evidence

All values below are from the B.4.4.3 M1-REF-1.3 consumer CSVs, not new Core
measurements.

### Aggregate

| Metric | bite 250 | bite 500 |
|---|---:|---:|
| Scenarios | 108 | 108 |
| Dead / alive | 70 / 38 | 72 / 36 |
| Successful Eat attempts | 17,241 | 3,474 |
| Partial bites | 62 | 50 |
| No-op attempts | 1,137,187 | 1,138,556 |
| Consumed biomass | 4,302,550 | 1,726,020 |
| Growth biomass added | 1,289,868 | 1,138,748 |
| Regeneration biomass added | 2,960,750 | 489,520 |
| New segments | 167 | 144 |

By species:

| Species | Bite | Dead / alive | Successful Eat | Consumed | Regen biomass |
|---|---:|---:|---:|---:|---:|
| A | 250 | 34 / 20 | 11,210 | 2,798,620 | 2,266,820 |
| A | 500 | 36 / 18 | 1,566 | 777,120 | 346,620 |
| B | 250 | 36 / 18 | 6,031 | 1,503,930 | 693,930 |
| B | 500 | 36 / 18 | 1,908 | 948,900 | 142,900 |

Selected policy evidence:

```text
A m1 Stem:    bite250 dead 18/18; bite500 dead 18/18
B m1 Stem:    bite250 dead 18/18; bite500 dead 18/18
A m1 Leaf:    bite250 alive 18/18; bite500 alive 18/18
B m1 Leaf:    bite250 alive 18/18; bite500 alive 18/18
A m1 Uniform: bite250 dead 16 / alive 2; bite500 dead 18 / alive 0
B m1 Uniform: bite250 dead 18; bite500 dead 18
```

Interpretation:

- Bite500 reduces successful Eat interactions by about 80% and consumed
  biomass by about 60% in this aggregate. It does not simply "feed less":
  plants die earlier in some scenarios, so total feeding opportunity falls.
- Bite250 produces more incremental interactions: more successful Eats and
  more Regeneration biomass across the same horizon.
- Partial bites are visible in both configurations (62 vs 50).
- No-op attempts are dominated by fixed-target strategies after a target is
  removed; they are not a useful sole measure of bite quality.
- Focus Leaf survival is 18/18 for both bites. This is a **target-policy
  artifact** (fixed Leaf target; no retargeting), not evidence that bite500 is
  biologically safe.
- A Uniform is the clearest bite-sensitive case: bite250 has 2 alive, bite500
  has 0.
- The model does not represent chewing/handling time, action cost, or the
  Controller's real target selection. Bite cannot be chosen solely from
  survival.

No-consumer baseline is independent of bite:

| Sp | Free | final B/T | R/S/L | Growth ops | new | max tick |
|---|---|---|---:|---:|---:|---:|
| A | always | 24000/24000 | 1/2/2 | 44110/1500/12000 | 2 | 1999 |
| A | never | 24000/12000 | 1/1/1 | 44110/1500/12000 | 0 | 1999 |
| B | always | 63000/63000 | 1/2/5 | 44110/9000/36000 | 4 | 12677 |
| B | never | 63000/27000 | 1/1/2 | 44110/9000/36000 | 0 | 12677 |

## 4. Species A/B parameter assessment

### 4.1 Parameter effects

| Parameter | A / B | Effect and interaction | Evidence | Risk / confidence |
|---|---:|---|---|---|
| max biomass | 24000 / 63000 | Upper growth/regen/energy bound; A reaches max faster | No-consumer A max at tick1999; B at12677 (B.4.4.3/M1-REF-1.3) | B large; confidence low-medium because Core not run |
| max segment tissue | 6000 / 9000 | Caps per-segment tissue; B has larger edible units | A initial Stem/Leaf6k; B Stem9k +2 Leaf9k | B is more bite/event-scaled; low-medium |
| nutrition /1000 | 2500 / 2000 | Bite energy = bite*nutrition/1000; A denser, B larger total | bite250: A625, B500 per bite; full A60k, B126k | B higher total but lower density; low |
| growth rate | 8 / 4 | Biomass inflow only when undamaged; reserve/new segment | No-consumer max ticks 1999 vs12677 | A fast, B slow; low-medium |
| regeneration rate | 40 / 20 | Repair budget per suitable Flora tick; external biomass | B.4.4.3 regen differences; B.4.5 contract | high regen can look nearly inexhaustible; low |
| initial biomass | 12000 / 27000 | Starts at sum tissue; reserve0 | Initial A/B snapshots | valid but no reserve; medium structural |
| initial composition | 1R+1S+1L / 1R+1S+2L | B more leaf mass, more segments | B reaches8 segments at max; A5 | B has no spare active segment at maturity; medium |

### 4.2 Meaningful difference

- A: fast, small, high nutrient density, fewer final segments (5 at max).
- B: slow, large, lower density, reaches the 8-segment cap (1R+2S+5L).
- A has 3 spare segment slots at maturity; B uses all 8.
- B segment tissue is larger; B's initial nutrition total is greater
  (54k vs A30k), while A's per-bite energy is higher.
- These are meaningful model differences, but not yet validated in Core.

### 4.3 Risks

- B reaches exactly 8 active segments at max biomass; at maturity it has no
  spare active slot. Any structural loss must use Compact removal/re-growth.
- A's high growth/regen and lower max may produce faster recovery and less
  persistent damage; B may recover slower.
- Initial biomass equals initial tissue for both; no reserve. Growth must
  accumulate reserve before new segments; Regeneration adds external biomass.
- `biomass==max_biomass && damaged` is valid; a damaged max-biomass plant can
  be stalled by zero biomass headroom. This is a valid state, not a tuning
  failure.
- Regen rates can appear high in analytical runs; this is not evidence of good
  ecological balance.

## 5. Initial composition and structural capacity

FROZEN structural facts:

- maximum 8 active segments including Root;
- Root tissue0, not edible/regenerating;
- Compact active records;
- `sum(tissue)<=biomass<=max_biomass`;
- PLANTS v3 layout unchanged.

Candidates:

| Item | A | B |
|---|---:|---:|
| Initial root | 1 | 1 |
| Initial stem | 1×6000 | 1×9000 |
| Initial leaf | 1×6000 | 2×9000 |
| Initial biomass | 12000 | 27000 |
| Initial tissue sum | 12000 | 27000 |
| Initial reserve | 0 | 0 |
| Max active at maturity | 5 | 8 |

- Initial tissue equals biomass; no hidden reserve.
- A has 3 unused segment slots at max; B has 0.
- Structural caps and Snapshot v3 fields are consistent; no new fields needed.
- Ecological roles are distinct in the model: A fast ephemeral, B slow bulk.

## 6. Environment schedule verification

Formulas from the design:

```text
cycle = 6000
P = tick % 6000
delta(P, amp) = -amp + (2*amp*P)/3000       for P <= 3000
             =  amp - (2*amp*(P-3000))/3000  for P > 3000
temperature = 18000 + delta(P, 5000)
humidity    = 550 + delta(P, 150)
suitable = 14000 <= temperature <= 22000 and humidity >= 450
```

Verified by integer enumeration:

```text
suitable ticks = 4411 / 6000 = 73.5167%
suitable intervals in one cycle: [500,2700], [3300,5509]
off intervals: [0,499], [2701,3299], [5510,5999]
maximum continuous off gap across wrap: [5510,6499] = 990 ticks
```

- Temperature-only 4802 ticks; humidity-only 5010; intersection 4411.
- tick0 is unsuitable (T=13000, H=400); first suitable tick is 500.
- The 990-tick wrap gap is the critical stress window.
- Precipitation period9000/intensity300 does not currently gate
  Growth/Regeneration; suitability uses temperature/humidity only. It is
  ambient/precipitation presentation under the current contract.
- These thresholds are not `EnvironmentTuning` fields.

## 7. Option A versus Option B

| Aspect | A: compile-time constants | B: persistent runtime tuning |
|---|---|---|
| Snapshot v3 | No change | Requires v4/layout revision |
| State hash | Thresholds not in hash | Thresholds included |
| Replay | Same Core build/constants | Self-contained in Snapshot |
| Cross-Core restore | Same Snapshot may evolve differently | Same snapshot tuning |
| Config/Desktop | Not tunable; display Core build/constants | Tunable/validated fields |
| MCU | Compile-time, minimal | Additional fields/validation |
| Compatibility | Compatible with current v3 | Not compatible without v4 |
| Testing | constants/boundary tests | serialization + validation tests |

Recommended policy: **Option A** for the first 05-B implementation, with
thresholds 14000/22000/450 as compile-time constants. Confidence:
medium-high on structural compatibility, low on biological values. The final
choice remains **OPEN** for the user.

If Option B is chosen, Snapshot v4 would be required; this audit does not
authorize that change.

## 8. Recommended defaults

All are **PROPOSED RECOMMENDATIONS**, not FROZEN.

| Item | Recommendation | Confidence | Rationale |
|---|---|---|---|
| Bite | **250** | Medium-low | More incremental interactions and less abrupt tissue removal; 500 remains sensitivity; B.4.4.3 is old-model evidence and no action/handling cost is modelled |
| Species A/B values | Keep candidate table | Low-medium | No sufficient new evidence to change; A/B distinction is meaningful in model; needs M1-REF-2.0 consumer rerun |
| Initial composition | Keep A/B candidate | Medium structural, low ecological | Fits PLANTS v3 and 8-segment limits; B reaches cap at maturity |
| Threshold policy | Option A constants | Medium-high structural, low ecological | v3 compatibility; no new fields/hash; values still need validation |
| Threshold values | 14000/22000/450 | Low | Verified duty cycle 4411/6000 and 990 gap; biological suitability not validated |
| day_cycle/temp/humidity | Keep current candidates | Low | Analytical schedule only; no Core validation |
| Precipitation period/intensity | Keep current candidates | Low | Not a growth/regen gate in current contract |
| max segment count | 8 FROZEN | — | Architecture |
| Initial biomass=tissue | Keep; no reserve | Medium structural | Valid with invariant and v3 |
| Snapshot PLANTS | Unchanged | FROZEN | No layout change |

Do not treat survival rate as sufficient: Focus Leaf and fixed targets create
artifacts; bite500 not selected solely because of deaths; A/B values not
validated in Core.

## 9. Decisions requiring user approval

1. Bite 250 vs 500 or another value.
2. Species A/B parameter values.
3. Growth/regeneration rates and tissue caps.
4. Initial biomass and initial segment composition.
5. Nutrition coefficients.
6. Environment threshold policy A vs B.
7. Threshold numeric values and day-cycle/precipitation tuning.
8. Real organism target selection via Controller/Brain.
9. Stable slots (BLOCKED for v3).
10. New plants appearing during Flora.
11. Additional Snapshot validation/stalled-state policy.

Counter persistence is no longer open: Stage 05-B Phase 0 FROZEN the
SIMULATION organism counter (`u32` at +87; record 91 B; SIMULATION 3104 B).

**Phase 0.1 note:** Bite250, Species A/B parameter sets, initial composition,
growth/regen rates, suitability threshold policy/values, new-plant Flora
deferral, stalled damaged Snapshot acceptance and mandatory no-consumer A/B
baselines were later approved by the user and are FROZEN in the current design.
The list above is historical as of B.4.6; analytical results were not changed.

## 10. Limitations and experiments that would reduce uncertainty

Material limitations:

- Bite evidence is B.4.4.3 M1-REF-1.3, not M1-REF-2.0/Core.
- M1-REF-2.0 has 32 structural/reference scenarios but not the full consumer
  A/B matrix or real Controller.
- Focus Leaf fixed-target survival is not biological resilience.
- No action cost/handling time; no Body/Item/Soil occupancy.
- Environment is a simple suitability gate; precipitation doesn't gate growth.
- No Core serializer/replay, no production validation, no Desktop overlay.
- No real reproduction/new-plant behavior.

Experiments that would materially help:

1. Re-run the 108 consumer matrix against M1-REF-2.0 with the FROZEN Regeneration
   semantics and bite250/500.
2. Add a real-grid multi-plant consumer variant with Body/Item/Soil occupancy.
3. Test with zero/nonzero Eat action cost or handling time, if considered.
4. Run the environment schedule against actual Core suitability and record
   growth/regen at 4411/6000 and the 990-tick gap.
5. Tune A/B growth/regen with long soak and verify no persistent stalled
   max-biomass damaged states.
6. Validate Viewer distinguishability and interaction frequency for 250/500.
7. Decide Option A/B before implementing any Core threshold storage.

No commit, production code, tests, configs, Snapshot implementation or runtime
limits were changed by this audit. All numeric recommendations remain
unapproved until explicit user approval.
