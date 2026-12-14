# Phase 1.2.4.4-T — Uniform Continuation Test

Test-only behavioral regression added to
`tests/test_snapshot_v3_full_prefix.cpp` as
`snapshot_v3_uniform_counter_continuation`.

No production code, layout, formula, tuning, Eat behavior or `state_hash_v3`
was changed.

## Source-audited selection formula

From `Simulation::tick` interaction phase (`core/src/simulation.cpp`):

```
counter_before = organism.uniform_attempt_counter;
edible[]       = ascending segment indices of the probe Plant where
                 kind != Root, remaining_tissue != 0,
                 min(plant_biomass, remaining_tissue) > 0;
target_index   = (counter_before + organism.id.slot) % edible_count;
selected       = edible[target_index];
...
organism.uniform_attempt_counter = counter_before + 1U;  // unsigned
```

- Ground Food has priority over carried Food; Plant Eat only if no Item food was
  consumed.
- The probe cell is `body.center + 2*dir`.
- The increment happens once per processed Eat, after target selection.
- `uint32_t` wraparound is intentional.

The test asserts this formula; a post-increment implementation or a
non-restored counter would fail the test.

## Fixture (valid WORLD + Body + PLANTS + SIMULATION)

- 32×32 world, all cells Empty.
- One organism in registry slot 0, generation 1, body `3×3` at `(7,9)`, energy
  `50000`, health `100000`.
- Eat direction East → probe cell `(10,10)`.
- One active Plant in slot 0: species 1 (`max_biomass=63000`,
  `max_segment_tissue=9000`), biomass `27000`, 4 segments:

| Index | Kind | Cell | Tissue |
|---:|---|---|---:|
| 0 | Root | (10,10) | 0 |
| 1 | Stem | (11,10) | 9000 |
| 2 | Leaf | (12,10) | 9000 |
| 3 | Leaf | (13,10) | 9000 |

- Edible list = `{1, 2, 3}` (Root excluded, `edible_count = 3`).
- No ground or carried Food Items; inventory empty.
- Flora species growth/regen rates set to `0` (valid tuning) so the single tick
  changes tissue/biomass only by the bite. The override is serialized normally
  in SIMULATION and restored identically in both branches.
- Pre-Eat state is captured with the full-prefix World+Items+Plants+Simulation
  writer/parser. The restored branch is parsed from those bytes.

## Scenarios and observed results

Bite = `min(kPlantBiteBiomassMilli=250, available)` = 250. Nutrition =
`250 * 2000 / 1000 = 500`; physiology basal cost = 10 (health regeneration does
not affect energy), so energy `50000 → 50490` in every scenario.

| counter before | slot | selected index = (c+slot)%3 | selected segment | tissue after [1,2,3] | biomass | energy | counter after |
|---:|---:|---:|---|---|---|---:|---:|
| `1` | 0 | 1 | 2 (Leaf @12,10) | `[9000, 8750, 9000]` | `27000 → 26750` | `50000 → 50490` | `2` |
| `2` | 0 | 2 | 3 (Leaf @13,10) | `[9000, 9000, 8750]` | `27000 → 26750` | `50000 → 50490` | `3` |
| `0xFFFFFFFF` | 0 | 0 | 1 (Stem @11,10) | `[8750, 9000, 9000]` | `27000 → 26750` | `50000 → 50490` | `0` (wrap) |

Root tissue remains `0`; plant segment count remains 4; only one edible segment
changes per scenario.

## Equality checks between reference and restored branches

Before the Eat tick:

- `simulations_equal` (tick, seed, all three tunings, all organism slots,
  all Plant slots).
- Overlay vectors identical.
- Re-serializing the restored branch equals the captured pre-Eat bytes.
- Both organisms Active in slot 0 with the same pre-Eat counter.
- Same physiology and flora tuning, seed and tick.

After one Eat tick in each branch:

- Counter incremented exactly once (including `0xFFFFFFFF → 0`).
- Exactly the same segment lost exactly 250 tissue; other edible segments
  unchanged; Root 0.
- Biomass `-250` in both branches.
- Energy delta identical (`+490`) and final energy identical.
- `simulations_equal` and overlay vectors identical.
- Both `tick()` calls returned success.

Because target selection depends on the pre-increment counter and registry slot,
restoring the exact counter is what makes the restored branch choose the same
segment as the continuously running reference.
