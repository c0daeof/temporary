# Stage 05-B.4.7.1 — Regeneration Diagnostics Correction

Status: analytical/documentation correction. No Core, Desktop, Snapshot,
production code or biological rules changed.

## 1. Root cause

The B.4.7 wrapper classified Regeneration **before** calling
`ref.process()`:

- it inspected damaged Stem/Leaf records before zero-tissue removal and
  Compact;
- it counted `regen_selected` from that pre-Flora list;
- it used pre-Flora segment object references for post-Flora classification.

`ref.process()` first:

1. removes zero-tissue Stem/Leaf;
2. performs Compact;
3. checks plant viability;
4. only then selects Growth or Regeneration.

Therefore, a segment that was damaged but had `tissue == 0` before Flora could
be counted as a Regeneration candidate even though it was removed before the
process choice. That produced false `regen_selected` and false
`regen_no_repair` events.

## 2. Corrected diagnostics semantics

The wrapper now snapshots actual source-model counters immediately before
`ref.process()`:

```text
regen_inv_before, growth_inv_before, regen_t_before
```

After `ref.process()`:

- `regen_selected` = actual `stats.regen_inv` delta; death before process
  selection does not count;
- `regen_no_repair` = actual Regeneration invocation with zero `regen_t` delta;
- `regen_rate_zero` = actual Regeneration invocation with `regen_rate == 0`;
- `regen_no_biomass_headroom` = actual Regeneration invocation with zero
  pre-Flora biomass headroom and no repair;
- `regen_partial_current` = actual repair occurred and at least one damaged
  Stem/Leaf remains after Flora;
- `regen_completed` = actual repair occurred and no damaged Stem/Leaf remains;
- `regen_blocked_next` = post-Flora priority order (Stem then Leaf, current
  Compact order) has a partial first damaged segment and another damaged segment
  after it.

The wrapper also asserts per Flora call:

```text
not (regen_inv_delta > 0 and growth_inv_delta > 0)
regen_selected == stats.regen_inv at scenario end
regen_no_repair <= regen_selected
partial + completed <= regen_selected
rate_zero <= regen_selected
no_bio_headroom <= regen_selected
blocked_next <= regen_selected
```

No diagnostics counter changes Growth/Regeneration behavior.

## 3. False events removed

Old/new aggregate diagnostics:

| Bite | Sp | regen_selected old -> new | no_repair old -> new |
|---:|---|---:|---:|
| 250 | A | 60,955 -> 60,948 | 7 -> 0 |
| 250 | B | 35,018 -> 35,010 | 8 -> 0 |
| 500 | A | 8,893 -> 8,885 | 8 -> 0 |
| 500 | B | 7,154 -> 7,145 | 9 -> 0 |

Total false `regen_selected`: **32**.
Total false `regen_no_repair`: **32**.

`regen_partial_current` and `regen_completed` are unchanged. `regen_blocked_next`
changed because it is now computed from post-Flora state and priority order, not
pre-Flora references:

| Bite | Sp | blocked old -> new |
|---:|---|---:|
| 250 | A | 14,841 -> 15,013 |
| 250 | B | 10,434 -> 10,557 |
| 500 | A | 664 -> 656 |
| 500 | B | 2,924 -> 2,946 |

`regen_rate_zero` and `regen_no_biomass_headroom` remain 0. `regen_no_repair` is
now 0. `maxbio_damaged` remains 0 ticks/events in this matrix.

## 4. Main experiment results unchanged

All 216 scenarios were rerun with unchanged species, organisms, intervals,
starts, policies, bites, Environment schedule and horizon.

Comparison against the pre-correction scenario CSV for these fields:

```text
outcome, death tick, eat attempts, successful Eat,
partial bites, no-op attempts, consumed biomass/tissue,
Growth invocations/biomass, Regeneration invocations/biomass/tissue,
new segments, removed zero segments/tissue,
discarded biomass/tissue, final active biomass/tissue,
Root/Stem/Leaf counts
```

Result: **0 differences** across all 216 scenarios.

The aggregate CSV is byte-identical to pre-correction. `no_consumer_baselines.csv`
is unchanged.

`consumer_scenarios.csv` changed only in diagnostic columns.
`regeneration_diagnostics.csv` changed because diagnostics were corrected.

## 5. Mass balance and invariants

Source model assertions passed:

```text
initial_biomass + growth_biomass_added + regeneration_biomass_added
- consumed_biomass - discarded_biomass_on_death
== final_active_biomass
```

```text
initial_tissue + regeneration_tissue_added + new_segment_tissue
- consumed_tissue - removed_zero_tissue - discarded_tissue_on_death
== final_active_tissue
```

Also checked:

- no negative biomass/tissue;
- `sum(tissue) <= biomass`;
- Compact active-only segment records;
- Root not involved in Eat/Regeneration;
- no segments/occupancy after death;
- Growth and Regeneration not selected in the same Flora call.

## 6. Determinism and SHA256

Two complete runs produced identical CSV files.

```text
no_consumer_baselines.csv
44fa776664590d49b069b6859afa7359aecdd4a95d3162996e0060b799d8cad0

consumer_aggregates.csv
5398505370e0656089de9f5eafe04aaf6b360aa608eede17eca5d842f5754a54

consumer_scenarios.csv
a65bca33f16f68f609a2490f0ddb90a5e94dedc83e2a4821d293fe2ce03a2803

regeneration_diagnostics.csv
9486c664d5e28b7629fcd8311356a2aac5028e5c61622fcbbef42a89d867ec88
```

Combined sorted CSV-set SHA256:

```text
ccafa731042595f441693749265ef6d78dbcc71f117dd8713ba2afb7b9f1101a
```

No RNG, wall-clock or FPS dependency was introduced. The underlying reference
model has no random input.

## 7. Remaining diagnostics limitations

- `regen_completed` cannot distinguish completion by budget exhaustion from
  completion by repairing all damage; the source model does not expose leftover
  budget.
- `regen_no_repair` has no remaining cases in this matrix; if they occur
  elsewhere, rate-zero and no-headroom can overlap.
- `regen_blocked_next` is defined from post-Flora priority order; it is not
  identical to the old pre-Flora object-reference count.
- M1 does not model Bodies, Items, Soil, real Controller target selection,
  action cost or chewing/handling time.
- All results remain `NOT_VERIFIED_IN_CORE`.

## 8. Scope and Git

Changed only within `docs/analysis/stage05_b_4_7/`:

```text
m1_ref_2_0_consumer.py
results/consumer_scenarios.csv
results/consumer_aggregates.csv
results/regeneration_diagnostics.csv
results/no_consumer_baselines.csv
STAGE_05_B_4_7_M1_REF_2_0_CONSUMER_MATRIX.md
STAGE_05_B_4_7_1_DIAGNOSTICS_CORRECTION.md
```

`docs/analysis/stage05_b_4_5/m1_ref_2_0.py`, B.4.4.4 contract, Stage 05 design,
Core, Desktop, production tests, configs, Snapshot and public API were not
changed. No commit, push, reset, rebase, stash, amend or branch switch occurred.
