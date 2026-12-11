# Stage 05-B.4.7 — M1-REF-2.0 Consumer Matrix

Status labels: **FROZEN**, **EXISTING CANDIDATE**, **PROPOSED**, **OPEN**,
**NOT_VERIFIED_IN_CORE**.

## 1. Source inventory

Read and used:

```text
docs/stages/STAGE_05_DESIGN.md
docs/analysis/stage05_b_4_4_4/STAGE_05_B_4_4_4_BIOLOGICAL_CONTRACT.md
docs/analysis/stage05_b_4_5/STAGE_05_B_4_5_GROWTH_REGENERATION_REFERENCE.md
docs/analysis/stage05_b_4_5/m1_ref_2_0.py
docs/analysis/stage05_b_4_5/results/scenarios.csv
docs/analysis/stage05_b_4_6/STAGE_05_B_4_6_PLANT_TUNING_AUDIT.md
docs/analysis/stage05_b_4_4_3/results/consumers_bite250.csv
docs/analysis/stage05_b_4_4_3/results/consumers_bite500.csv
docs/analysis/stage05_b_4_4_3/results/no_consumers.csv
```

Historical B.4.4.3 artifacts were not modified.

## 2. Model and experiment wrapper

The B.4.5 model is imported unchanged as `m1_ref_2_0`. The consumer wrapper is:

```text
docs/analysis/stage05_b_4_7/m1_ref_2_0_consumer.py
```

It only adds the consumer loop, diagnostics, and CSV/aggregate generation; it
does not modify the source model, Compact lifecycle, Uniform formula,
Growth/Regeneration rules, spatial rules, or death semantics.

Experiment basis:

- Species A/B initial profiles from B.4.4.3/B.4.6.
- One plant per consumer scenario with real grid cells:
  - A: Root, Stem, Leaf;
  - B: Root, Stem, 2 Leaves.
- Organisms: 1, 4, 8; Registry slots 0..N-1.
- Eat intervals: 5, 10, 15; starts 0 and 500.
- Policies: Stem, Leaf, Uniform.
- Bite: 250 and 500; only bite differs within each pair.
- Horizon: 60000.
- Exact B.4.5 Environment suitability; no full Core tick pipeline.
- Horizon/attempts are deterministic; no RNG, wall-clock or FPS.

Total: **216 scenarios** = 108 B.4.4.3 scenario pairs × 2 bite values.

## 3. Bite aggregate results

All values are from the generated `consumer_scenarios.csv`.

| Bite | Species | Dead / alive | Successful Eat | Partial | No-op | Consumed | Growth added | Regen added | New segments |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 250 | A | 34 / 20 | 11,210 | 31 | 568,683 | 2,798,620 | 475,976 | 2,266,820 | 77 |
| 250 | B | 36 / 18 | 6,031 | 31 | 568,504 | 1,503,930 | 813,892 | 693,930 | 90 |
| 500 | A | 36 / 18 | 1,566 | 25 | 569,236 | 777,120 | 328,728 | 346,620 | 54 |
| 500 | B | 36 / 18 | 1,908 | 25 | 569,320 | 948,900 | 810,020 | 142,900 | 90 |

Combined:

```text
bite250: dead 70 / alive 38; successful 17,241; partial 62;
         consumed 4,302,550; regen 2,960,750; new 167
bite500: dead 72 / alive 36; successful 3,474; partial 50;
         consumed 1,726,020; regen 489,520; new 144
```

The no-op totals are dominated by fixed-target strategies after the target
segment is removed. A no-op is not equivalent to a zero-effect bite; the
wrapper records no-op attempts separately from partial bites.

## 4. Regeneration diagnostics

From `regeneration_diagnostics.csv`:

| Bite | Sp | Selected | No repair | rate=0 | no bio headroom | partial current | completed | blocked next | maxbio damaged ticks/events | reserve damaged ticks/events |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 250 | A | 60,948 | 0 | 0 | 0 | 55,216 | 5,732 | 15,013 | 0 / 0 | 22,451 / 3,006 |
| 250 | B | 35,010 | 0 | 0 | 0 | 34,380 | 630 | 10,557 | 0 / 0 | 19,667 / 629 |
| 500 | A | 8,885 | 0 | 0 | 0 | 8,446 | 439 | 656 | 0 / 0 | 6,490 / 439 |
| 500 | B | 7,145 | 0 | 0 | 0 | 7,144 | 1 | 2,946 | 0 / 0 | 645 / 1 |

Definitions used by the wrapper:

- `regen_selected`: actual `stats.regen_inv` delta after `ref.process()`; death
  before process selection does not count;
- `regen_no_repair`: actual Regeneration invocation with zero `regen_t` delta;
- `regen_partial_current`: actual repair occurred and at least one damaged
  Stem/Leaf remained after processing;
- `regen_completed`: actual repair occurred and no damaged Stem/Leaf remained;
- `regen_blocked_next`: post-Flora priority order (Stem then Leaf, current
  Compact order) has a partial first damaged segment and another damaged segment
  after it.

The earlier B.4.7 values counted pre-Flora zero-tissue segments as regeneration
candidates. This produced 32 false `regen_selected` and 32 false
`regen_no_repair` events. Corrected semantics use actual model counters and
post-Flora state; see `STAGE_05_B_4_7_1_DIAGNOSTICS_CORRECTION.md`.
- `maxbio damaged ticks/events`: `biomass==max_biomass && damaged`;
- `reserve damaged ticks/events`: damaged tissue while `biomass > sum(tissue)`.

Observed:

- `maxbio damaged` occurred **0 ticks / 0 events** in this consumer matrix.
- `regen_rate_zero` and `regen_no_biomass_headroom` occurred **0** times because
  both species have positive regen and the matrix did not enter zero-headroom
  state; `regen_no_repair` is also 0 after correction.
- Partial/blocked repair is common, especially for A.
- `regen_blocked_next` changed versus the pre-correction report because it now
  uses post-Flora state and the Stem-then-Leaf Compact order, not pre-Flora
  object references.
- The source model does not expose leftover regeneration budget, so
  "completed because budget exhausted" cannot be distinguished from "completed
  because all damage was repaired." `regen_completed` is the observable count.

## 5. No-consumer baselines

From `no_consumer_baselines.csv`. Bite250/500 rows are byte-equivalent in
biological state; no-consumer outcome does not depend on bite.

| Species | Bite/start | final B/T | R/S/L | Growth inv/pos/add | New | max unalloc | avg unalloc |
|---|---|---:|---:|---:|---:|---:|---:|
| A | 250/500, 0/500 | 24000/24000 | 1/2/2 | 44110/1500/12000 | 2 | 5992 | 74 |
| B | 250/500, 0/500 | 63000/63000 | 1/2/5 | 44110/9000/36000 | 4 | 8996 | 1126 |

- No consumption, damage, or growth/regen interaction with bite.
- No-free-cell baseline is not part of this wrapper; the existing M1-REF-2.0
  no-free scenario is a custom test, not a full A/B no-consumer baseline.
  This remains an OPEN experimental gap.

## 6. M1-REF-1.3 versus M1-REF-2.0

For B.4.4.3 and this matrix:

| Metric | Bite250 old/new | Bite500 old/new |
|---|---:|---:|
| Dead / alive | 70/38 == 70/38 | 72/36 == 72/36 |
| Successful Eat | 17,241 == 17,241 | 3,474 == 3,474 |
| Partial bites | 62 == 62 | 50 == 50 |
| No-op attempts | 1,137,187 == 1,137,187 | 1,138,556 == 1,138,556 |
| Consumed biomass | 4,302,550 == 4,302,550 | 1,726,020 == 1,726,020 |
| Growth added | 1,289,868 == 1,289,868 | 1,138,748 == 1,138,748 |
| Regeneration added | 2,960,750 == 2,960,750 | 489,520 == 489,520 |
| New segments | 167 == 167 | 144 == 144 |

All tested flow/outcome metrics reproduce. Differences are in state reporting:

- M1-REF-1.3 CSV `final_bio`/`final_tissue` for a dead plant described the
  remaining plant state at death.
- M1-REF-2.0 reports final **active** biomass/tissue as 0 and records the
  remaining mass in `discarded_biomass`/`discarded_tissue`.
- M1-REF-2.0 adds regeneration diagnostics not present in B.4.4.3.

Do not call the models equivalent solely because aggregate numbers match; the
death/discard accounting and diagnostics differ.

## 7. Mass balance and invariants

The wrapper uses `ref.damage()` and `ref.process()` unchanged. The source model
asserts:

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

Plus:

- `0 <= biomass <= max_biomass`;
- `sum(tissue) <= biomass`;
- Root tissue 0;
- no negative tissue;
- Compact segment uniqueness;
- no occupancy after death;
- no Growth/Regeneration after death;
- no Growth while damaged;
- no Regeneration new segments;
- no partial new segments.

All 216 generated scenarios completed without assertion failure.

## 8. Answers to required questions

1. **Bite250 advantage in successful interactions?** Yes: 17,241 vs 3,474 total;
   A 11,210 vs1,566; B6,031 vs1,908.
2. **Consumed-biomass difference?** Yes: 4,302,550 vs1,726,020 aggregate;
   bite500 consumes less because plants die earlier, not because one bite is
   intrinsically less effective.
3. **A/B survival?** A: 34/20 (250) vs36/18 (500); B:36/18 both. Bite250 gives
   A a small survival advantage; B is unchanged in this matrix.
4. **Growth/Regen changes?** Flow totals match B.4.4.3 exactly; M1-REF-2.0 adds
   death discard and regeneration diagnostics. No new flow difference was
   observed in these one-plant scenarios.
5. **`biomass==max && damaged` frequency?** 0 ticks /0 events in this matrix.
   This state remains possible analytically (B.4.5 test) but was not reached by
   these consumers.
6. **Duration of such states?** 0 ticks in this matrix.
7. **A/B recovery difference?** A performs far more regen selected/partial
   operations; B has larger tissue but fewer completed repairs; survival is
   similar under stem/small-consumer pressure.
8. **Policy dependence?** Strong: Stem deaths are total; fixed Leaf survival is
   an artifact; Uniform A has 2 alive at bite250 vs0 at bite500; B Uniform dies
   in all cases.
9. **Unreliable conclusions?** Fixed Leaf survival, no-op-dominated attempts,
   absence of Body/Item/Soil occupancy, no Controller/action cost, no real
   chewing/handling time, and old/new death-state reporting.
10. **Enough to choose bite?** Not definitively. Bite250 is the better-supported
    reference choice for interaction granularity, but final choice needs Core
    behavior and action-cost/handling experiments.

## 9. Model limitations

- M1 models only Plant-segment occupancy; no Bodies, Items, Soil or other
  blockers.
- No real Controller/Brain target selection.
- No action cost, chewing/handling time, or movement economy.
- No new plants during Flora.
- No free-cell A/B no-consumer baseline in this wrapper.
- No Core serializer/Snapshot/replay verification.
- All results are `NOT_VERIFIED_IN_CORE`.

## 10. Recommendations

| Area | Recommendation | Status | Confidence | Evidence/limitations |
|---|---|---|---|---|
| Bite | **250** as reference | PROPOSED | Medium-low | 17,241 interactions; finer depletion; B.4.4.3/M1-REF-2.0 flow; no handling cost |
| Bite 500 | Keep as sensitivity | OPEN | — | Fewer interactions, more deaths; not selected |
| Species A/B | Keep current candidates | EXISTING CANDIDATE | Low-medium | A/B distinction clear; no Core evidence |
| Regeneration tuning | Keep 40/20 pending rerun | OPEN | Low | High partial/blocked counts; no Core run |
| Growth tuning | Keep 8/4 pending rerun | OPEN | Low | A fast/B slow; no Core run |

None of these are FROZEN.

## 11. Reproducibility and artifacts

Output directory:

```text
docs/analysis/stage05_b_4_7/results/
```

Files and SHA256:

```text
a65bca33f16f68f609a2490f0ddb90a5e94dedc83e2a4821d293fe2ce03a2803  consumer_scenarios.csv
5398505370e0656089de9f5eafe04aaf6b360aa608eede17eca5d842f5754a54  consumer_aggregates.csv
9486c664d5e28b7629fcd8311356a2aac5028e5c61622fcbbef42a89d867ec88  regeneration_diagnostics.csv
44fa776664590d49b069b6859afa7359aecdd4a95d3162996e0060b799d8cad0  no_consumer_baselines.csv
```

Combined CSV-set SHA256 (sorted file hashes):

```text
ccafa731042595f441693749265ef6d78dbcc71f117dd8713ba2afb7b9f1101a
```

Two consecutive runs produced identical hashes. No RNG/wall-clock/FPS used.

Run:

```bash
python3 docs/analysis/stage05_b_4_7/m1_ref_2_0_consumer.py
```

## 12. Git and scope confirmation

Branch: `main`
HEAD: `c39caee069882e0f6847419a4316281f23c627e3`

Created/modified in this stage:

```text
docs/analysis/stage05_b_4_7/m1_ref_2_0_consumer.py
docs/analysis/stage05_b_4_7/results/consumer_scenarios.csv
docs/analysis/stage05_b_4_7/results/consumer_aggregates.csv
docs/analysis/stage05_b_4_7/results/regeneration_diagnostics.csv
docs/analysis/stage05_b_4_7/results/no_consumer_baselines.csv
docs/analysis/stage05_b_4_7/STAGE_05_B_4_7_M1_REF_2_0_CONSUMER_MATRIX.md
```

The exact before/after Git status is reported by the agent response after the
final checks. Core, Desktop, production tests, configs, Snapshot implementation,
runtime limits and public API were not changed. No commit, push, reset, rebase,
stash, amend or branch switch occurred. Stage 05-B implementation was not
started.
