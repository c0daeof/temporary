# Stage 06.2-F1 — Organism Gravity Design and Decision Freeze

Status: **DESIGN ONLY — NOT IMPLEMENTED — AWAITING OWNER APPROVAL**.
Baseline: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40` (unchanged before/after).

## 1. Files created

- `docs/analysis/stage06_2_f_gravity_design/GRAVITY_DESIGN.md` — full F1 design
  specification with confirmed source facts, proposed gravity model, exact
  collision/support semantics, deterministic algorithm, phase placement,
  Snapshot v3/hash analysis, future test expectations, embedded constraints,
  open questions and owner decisions.
- `evidence/stage-06/phase-6.2-f1/REPORT.md` — this report.

No production code, tests, existing documentation, Viewer, network, sensor
schema, Snapshot v3/hash code, Desktop scene, or prior Stage 06.1/06.2-A/B/C/D1/D2
files were changed. Initial and final `git status --short` are identical; only
the new design/evidence files above were added. No tests/builds were run in F1
because no implementation or test changes were made; this is a source-audited
design stage.

## 2. Confirmed current architecture (source audit)

- `Simulation::tick(Controller&)` (`core/src/simulation.cpp:1422-1893`) current
  order: preflight → Environment → Sense (`gather_sensors`) → Decide →
  Validate ActionCommand → Move (`move_phase`) → Interaction (+ `stabilize` on
  ground occupancy change) → Food Decay → Flora Update (+ `stabilize` if plant
  occupancy changed) → Physiology (`advance_physiology`) → Death marking →
  Removal (`remove_organism`) → diagnostics fill → tick counter.
- No gravity/free-fall phase or organism-falling operation exists in
  `Simulation::tick`; only `Simulation::move_phase` changes body coordinates
  for `ActionKind::Move` via `World::move_body`.
- `World::move_body` (`core/src/world.cpp:626-649`) moves a body one adjacent
  cell after `World::can_place_body` and calls `World::stabilize()`.
- `World::can_place_body` (`world.cpp:541-575`) rejects any candidate whose
  cells are out of bounds, non-Empty/Soil, occupied by Item/Plant overlay, or
  overlapping another body (self excluded via `ignore`).
- `World::stabilize`/`World::unstable` (`world.cpp:168-224`) settle falling
  **Soil only**; bodies/items/plants are not moved by stabilize. `blocks_soil`
  treats bodies/items/plants as blockers for Soil falls.
- `supported` (`core/src/sensors.cpp:123-129`) = all three cells
  `(body.x..body.x+2, body.y+3)` satisfy `World::is_solid`; `is_solid` is true
  only for Soil or out-of-bounds. Other organisms/Items/Plants are not support.
  `supported` is computed in Sense before Decide/Move; encoded at neural input
  channel 24 (`neural_io.cpp:58-60`); sensor schema3/80 channels unchanged.
- Snapshot v3 `WORLD` section already serializes every BodySlot
  state/generation/x/y/width/height and terrain cells
  (`snapshot.cpp:2526-2562`), validates body bounds/non-overlap/Empty footprint
  (`snapshot.cpp:2430-2520`); `Simulation::state_hash()` includes
  `world_.state_hash()`/body coordinates (`simulation.cpp:1909-1964`) and
  `state_hash_v3`/session hash build on it (`simulation.cpp:1966-2027`,
  `snapshot.cpp:399-417`).
- `ActionExecutionDiagnostics` is non-serialized; `moved` reflects only
  Move-phase command displacement.

## 3. Proposed Gravity phase and deterministic algorithm

- Insert a new **Gravity phase after `update_flora` and before the Physiology
  loop**, so Interaction/Eat, Food Decay, Flora cleanup/growth/overlay and
  their existing stabilization are complete before bodies fall; Physiology
  still uses only command/move/interaction flags and Gravity adds no
  energy/fatigue cost.
- Every Active living organism (`phys.alive`) attempts downward candidate
  `Body{body.x, body.y+1, 3, 3}` using `World::can_place_body(candidate,
  self)`; if clear, move atomically via existing `World::move_body` (one cell
  max per tick, no velocity/acceleration/falling state). If blocked by Soil,
  world bounds, other body, Item, Plant overlay, or overlap, the whole rigid
  body stays in place; no slide/rotation/partial descent/object destruction.
- Deterministic order: collect up to `kMaxOrganisms` (32) living Active
  organisms into a fixed stack array with their initial `body.y`; sort by
  `body.y` descending (lower first), tie ascending persistent Registry slot,
  using fixed-size insertion sort (no heap, no floating point/RNG). For each
  body in that order, query live World occupancy (so prior falls and Soil
  stabilization in this phase are visible). This lets a vertical chain fall
  one cell each in the same tick when lower bodies move, and blocks upper
  bodies when lower is blocked; no overlap is created.
- Gravity does not modify `ActionCommand`, `moved/ate/picked/dropped/rested`
  flags, `Organism::intent`, physiology/energy/fatigue, items/plants, or
  serialized diagnostics. Existing `World::move_body` stabilization may settle
  Soil after body movement (existing semantics; see open question).

## 4. Collision vs `supported` distinction

- Physical fall blocker: any blocked cell in the downward 3×3 candidate (or
  out-of-bounds) stops the entire rigid body.
- Sensor `supported`: only three Soil/OOB cells under body at `y+3`; other
  bodies, Items, Plants, partial Soil edges do not satisfy `supported`.
- Consequences: `supported=1` always blocks fall; `supported=0` may still be
  physically held by a partial Soil edge/other body/Item/Plant with no fall;
  free fall requires `supported=0` and clear candidate. Sensor schema remains
  unchanged; owner must confirm this semantic split.
- `supported` is computed before Move/Gravity in each tick; support lost in
  Move/Interaction/Flora can result in same-tick Gravity fall (if candidate
  clear) while the network sees the loss only next tick; a fallen body remains
  `supported=0` until its new `body.y+3` row has three Soil/OOB cells.

## 5. Snapshot v3 / hash impact

- No new persistent gravity/velocity/falling state is proposed. Body coordinate
  changes already persist in Snapshot v3 WORLD body slots, are validated by
  restore (in-bounds/non-overlap/Empty footprint), and are already included in
  `World::state_hash` / `Simulation::state_hash` / `state_hash_v3` / session
  hash.
- Snapshot v3 format, section IDs/sizes, restore semantics and hash algorithm
  remain unchanged. A mid-fall tick-boundary snapshot stores current body y;
  restore and next tick Gravity deterministically continue from that y/current
  occupancy without velocity state. Existing gravity-free known vectors remain
  valid; scenarios with new gravity movement will naturally change body
  coordinates/hashes through existing algorithm (F2 test updates only).

## 6. Future F2 test scenarios

Detailed expected results for all required scenarios (1 stands Soil, 2 hangs
void, 3 horizontal Move support loss, 4 support Soil change, 5 multi-cell fall,
6 world bottom, 7 near wall, 8 above organism, 9 two fall same tick, 10 vertical
chain, 11 fall after Eat, 12 fall after Plant segment disappearance, 13
organism removal during tick, 14 deterministic replay, 15 Snapshot
capture/restore mid-fall) are tabulated with explicit `(x,y)` coordinates,
collision outcome, order, and before/after `supported` in
`docs/analysis/stage06_2_f_gravity_design/GRAVITY_DESIGN.md` §5.

Key expectations: one-cell vertical fall per tick; bodies blocked by any
obstacle cell; vertical chains move lower-first preserving spacing; World bottom
blocks fall (OOB counts as solid so `supported=1` at bottom per current
`is_solid`); Item/Plant Eaten/removed before Gravity can free a body for fall
in the same tick; dead-at-start bodies are skipped but still block during
Gravity until Removal; mid-air Snapshot restore resumes deterministic fall with
unchanged layout/hash algorithm.

## 7. Embedded/resource considerations

- Fixed-capacity stack array (`<=32` entries) + insertion sort, O(32²) worst;
  no heap allocation, no FP, no RNG, no wall-clock, no Desktop/OS dependencies
  in Core.
- Existing `World::move_body` invokes existing `World::stabilize()` per
  successful fall; embedded C6 timing is not measured and repeated full-map
  stabilization cost should be considered for later profiles; no new physics
  engine/velocity state introduced.

## 8. Open questions / owner decisions before F2

1. Approve minimal model: 1 cell/tick rigid vertical fall, no velocity/
   acceleration/sliding/rotation, live Active organisms only, no physiology/
   energy/fatigue/intent/action-flag changes, no persistent state.
2. Approve collision/support split: any blocked cell in 3×3 downward candidate
   stops whole body; `supported` remains Soil/OOB-only (bodies/items/plants/
   partial Soil block fall but report `supported=0`).
3. Approve Gravity phase placement after Interaction/Food Decay/Flora Update
   and existing stabilization, before Physiology/Death marking/Removal.
4. Approve deterministic order (initial `body.y` descending, slot ascending,
   fixed insertion sort) and live-occupancy checks.
5. Approve use of existing `World::move_body`/`can_place_body` including
   existing Soil-stabilize side effect (and related embedded cost), or request
   an alternative.
6. Approve OOB bottom behavior (blocked by bounds, `is_solid` OOB gives
   `supported=1`).
7. Approve same-tick fall consequence when support is lost in Move/Interaction/
   Flora earlier in the tick, and dying-during-Physiology consequence (alive at
   Gravity may fall before removal), or request order adjustment.
8. Confirm no Snapshot v3 format/hash algorithm change and no velocity state;
   gravity-free known vectors unchanged.
9. Confirm `ActionExecutionDiagnostics.moved`/Core Result remain command-only
   and decide whether F2/Viewer needs a separate non-serialized gravity
   indication (do not silently redefine existing diagnostics).
10. Confirm test fixture approach for runtime Soil-change scenario (D1 setup
    API remains pre-first-tick only; no runtime Soil editor required for F2) and
    acknowledge D2 demo scene/platform fall follow-up is separate.
