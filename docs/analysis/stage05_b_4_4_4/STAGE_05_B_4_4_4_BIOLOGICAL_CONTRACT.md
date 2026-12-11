# Stage 05-B.4.4.4 — Biological Contract Decision and Freeze

**Status:** analytical contract; no Stage 05-B implementation.
**Reference model:** M1-REF-1.3 (Compact primary).
**Source evidence:** `docs/analysis/stage05_b_4_4_3/STAGE_05_B_4_4_3_REFERENCE_MODEL.md`,
`m1_reference.py`, and B.4.4.3 CSVs.

## 1. Purpose and scope

This document proposes the lifecycle and reference-targeting contract for
Stage 05-B:

- Compact PlantSegment lifecycle;
- Uniform target formula;
- separation of test-only Focus strategies from biological behavior;
- tick-ordering contract;
- Snapshot v3 static compatibility boundaries;
- architecture-versus-tuning decision table;
- required Core conformance tests.

No item below is FROZEN by this document. Items proposed for freeze require
explicit user approval.

## 2. Source evidence and limitations

Evidence:

- `STAGE_05_B_4_4_3_REFERENCE_MODEL.md` and `results/*.csv`;
- M1-REF-1.3 integer-only simulator;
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
| Compact lifecycle | **PROPOSED** | Freeze candidate |
| Uniform target formula | **PROPOSED** | Freeze candidate |
| Fixed/Same-kind/Any-edible Focus strategies | **FROZEN** (test-only) | Reference methodology only |
| Real organism target selection | **OPEN** | Controller/Brain responsibility |
| Bite 250 | **OPEN** | Reference baseline only, not biological constant |
| Bite 500 | **OPEN** | Sensitivity run only |
| Growth/Regeneration exact semantics | **OPEN** | Requires separate approval |
| Segment tissue caps / rates / initial biomass / nutrition | **OPEN** | Tuning |
| Environment thresholds | **OPEN** | Compile-time vs v4 persistent policy unresolved |
| Counter persistence across Snapshot restore | **OPEN** | Future persistent-controller policy |
| Stable slots | **BLOCKED** | No v3 tombstone contract |

## 4. Compact lifecycle contract

### 4.1 Rules

**PROPOSED** (freeze candidate):

- Stem/Leaf with `tissue == 0` are removed in the Flora phase.
- Remaining active segments shift left; relative order is preserved.
- New segments append at the end.
- `segment_count` is the number of active segments.
- Active records occupy `[0, segment_count)`.
- No tombstones and no persistent segment IDs.
- Maximum simultaneously active segments = 8.
- Historical creations are not limited by the current count, as long as active
  count ≤ 8.

Root remains at its current record; Root tissue is always 0.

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
| `segment_count` 1..8 active | Compatible, **PROPOSED** clarification |
| Root/Stem/Leaf only | Compatible |
| No tombstone encoding | Compatible |
| Overlay derived | Compatible; rebuild required |
| Segment IDs | Absent; no layout change |

No static contradiction with PLANTS v3 was found. Runtime compatibility is
**NOT_VERIFIED_IN_CORE**.

## 5. Uniform targeting contract

### 5.1 Formula

**PROPOSED** (freeze candidate):

```text
organism_registry_slot = persistent Registry slot index
counter[organism] = per-organism attempt counter
edible_segments = current active Stem/Leaf in Compact order
target = edible_segments[(counter + organism_registry_slot) % edible_count]
```

Rules:

- Root is not edible.
- Counter starts at 0.
- Counter increments on every Eat attempt, including no-op.
- Empty edible list -> no-op; counter still increments.
- New segment is available starting from the next tick.
- Compact removal changes the next edible list immediately for subsequent
  attempts.
- Sparse Registry slots use real slot indices, not active ordinals.
- Removing an organism discards its runtime counter.
- Reusing a Registry slot creates a fresh counter=0.
- Counter is test-controller state, not Plant state; it is not added to
  Snapshot v3.
- Future persistent-controller counter policy is **OPEN**.

### 5.2 Status boundaries

- Formula is **PROPOSED**, not verified in Core.
- Registry slot index and counter behavior must be exercised by future
  conformance tests.
- After Snapshot restore, original target sequence is not guaranteed unless a
  future controller-state policy is defined.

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

**PROPOSED / NOT_VERIFIED_IN_CORE**:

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

No Snapshot layout is changed by this document.

## 9. Architecture vs tuning

| Parameter/rule | Category | Status |
|---|---|---|
| Compact lifecycle | Architecture | **PROPOSED** for FROZEN |
| Uniform target formula | Controller contract | **PROPOSED** for FROZEN |
| Focus Fixed/Same-kind/Any-edible | Test methodology | **FROZEN** (test-only) |
| Real organism target selection | Biology/Controller | **OPEN** |
| Bite biomass | Tuning | **OPEN** |
| Growth rate A/B | Tuning | **OPEN** |
| Regeneration rate A/B | Tuning | **OPEN** |
| Segment tissue caps | Tuning | **OPEN** |
| Initial biomass | Tuning | **OPEN** |
| Nutrition coefficient | Tuning | **OPEN** |
| Environment thresholds | Architecture/tuning policy | **OPEN** |
| Counter persistence for future persistent controllers | Persistence policy | **OPEN** |
| Stable slots | Lifecycle alternative | **BLOCKED** for v3 |

Bite250 is a reference baseline only. Bite500 is a sensitivity run; neither is
an approved biological constant.

## 10. Core conformance test plan

All tests below are **NOT_IMPLEMENTED** until Stage 05-B implementation.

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
| 16 | Mass balance | Eat/Growth/Regen | run | balance equation holds | biomass/tissue conservation | Simulation |
| 17 | Full tick order | plant death/Eat | full tick | death after Flora structure | matches §9 | Simulation |

## 11. Open decisions

1. Approve Compact lifecycle as FROZEN.
2. Approve Uniform formula as FROZEN.
3. Decide real organism target selection policy (Controller/Brain).
4. Decide bite250 vs500 or another value.
5. Decide Growth/Regeneration exact semantics.
6. Decide tuning values.
7. Decide environment threshold policy (compile-time vs v4 persistent).
8. Decide counter persistence for future persistent controllers.
9. Decide Stable slots or reject it.
10. Decide Snapshot rejection of stall state
    (`biomass==max && sum==biomass && damaged`).

## 12. Freeze recommendation

- **Compact lifecycle:** propose FROZEN after user approval. No static
  contradiction with PLANTS v3 was found; runtime is not implemented.
- **Uniform targeting formula:** propose FROZEN after user approval, with
  conformance tests.
- **Focus policies:** FROZEN as test-only methodology.
- **Do not freeze** bite, growth/regen, tissue caps, initial biomass,
  nutrition, thresholds, or counter persistence.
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
