# Stage 06.2-F1 — Organism Gravity Design and Decision Freeze

Status: **DESIGN ONLY — NOT IMPLEMENTED — AWAITING OWNER APPROVAL**.
Baseline: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40`. No production code, tests, existing
documentation, Viewer, network, sensor schema, Snapshot v3 or hash code was
modified for this document.

This document separates:

1. **Confirmed facts** of the current Core architecture (§1);
2. **Proposed new mechanics** (§2–§6), including exact future test expectations;
3. **Open technical questions** (§8);
4. **Decisions requiring owner confirmation** (§9).

No gravity code is implemented or started here. Stage 06.2-F2 is not started.

---

## 1. Confirmed current architecture facts

All statements below were checked in the current sources.

### 1.1 Current `Simulation::tick` phase order

`Simulation::tick(Controller&)` (`core/src/simulation.cpp:1422-1893`) currently
runs:

1. Clear non-serialized action diagnostics; verify world initialized
   (`:1423-1429`).
2. Preflight validation of inventory ownership, organism slots/IDs,
   physiology, inventories, bodies (3×3), and plants (`:1431-1475`).
3. Derive `current_environment` once (`:1475`).
4. **Sense**: `gather_sensors(*this, organism, ...)` for every Active living
   organism, in ascending registry slot order, before any Controller call
   (`:1482-1492`).
5. **Decide**: `controller.decide(sensors[i], organism)` for every Active
   living organism, before any movement (`:1494-1502`).
6. Validate every `ActionCommand` (`ActionKind` and `MoveDir`)
   (`:1504-1520`).
7. **Move**: `move_phase(commands, present, moved)` (`:1522-1526`).
8. **Interaction**: Eat, Pickup, Drop, Rest in ascending slot order; uses
   command `move` as probe direction, never moves the body; if ground occupancy
   changed, calls `world_.stabilize()` (`:1528-1806`).
9. **Food Decay**: `decay_items()` (`:1809`).
10. **Flora Update**: `update_flora(current_environment)` (`:1817`): removes
    zero-tissue non-root segments, removes plants without root/stem, updates
    overlay, regenerates/grows segments under Environment gating, and calls
    `world_.stabilize()` when plant occupancy changed
    (`core/src/simulation.cpp:1209-1419`).
11. **Physiology**: `advance_physiology(...)` for every Active living organism
    (`:1844-1845`); uses `moved[i]`, `rested[i]` and interaction result flags
    to apply costs/fatigue; never changes body coordinates.
12. **Death marking**: sets dead organisms' public `intent = None`
    (`:1848-1854`).
13. **Removal**: `remove_organism(id)` for dead Active organisms in ascending
    slot order (`:1856-1877`); removes body, places/discards carried items,
    stabilizes soil.
14. Fill `ActionExecutionDiagnostics` from the tick's `commands`, `moved`,
    `ate`, `picked`, `dropped`, `rested` arrays for still-Active living
    organisms (`:1879-1887`), then increment `tick_count_`.

There is **no gravity or automatic body-fall phase** in this sequence.

### 1.2 Body movement

- Only `Simulation::move_phase` (`core/src/simulation.cpp:1052`) changes an
  organism body position.
- In the apply pass (`:1121-1148`), an organism moves only if
  `commands[i].action == ActionKind::Move`. `organism.intent` is set to the
  command direction (`:1125`). If direction is `None`, no move.
- Candidate body is `{body->x + dx, body->y + dy, 3, 3}` (`:1138`), where
  direction vectors are the usual 8 unit offsets; Move moves body by one cell
  (not two; sensor probes are at distance 2 from body center).
- `world_.can_place_body(candidate, organism.body)` is checked (`:1139`);
  failure is a blocked move (no mutation by Core, no error).
- On success, `world_.move_body(organism.body, candidate.x, candidate.y)`
  (`:1143`) updates the body slot and calls `world_.stabilize()`.
- `move_phase` never checks `supported` or support/terrain under destination
  except through `can_place_body` occupancy validity.

### 1.3 `World::can_place_body`, `move_body`, body storage

`core/include/neuralworld/world.h`:
- Bodies occupy a fixed-capacity slot array (`kMaxBodies = 64`) in `World`
  with stable `BodyId{slot,generation}`; `Body{x,y,width,height}` is stored in
  the slot (`BodySlot`, `World` private).
- `World::can_place_body(Body b, BodyId ignore)` (`core/src/world.cpp:541-575`):
  - width/height > 0; optional valid `ignore` body id;
  - rectangle must be entirely inside the world using int64 bounds checks;
  - every destination cell must be `CellType::Empty` (not Soil);
  - no ground item in any cell (`item_at`);
  - no plant overlay in any cell (`overlay_ == 0xFFFF`);
  - no overlap with any active body except `ignore`.
- `World::add_body` (`world.cpp:577-600`) uses `can_place_body`, allocates a
  body slot, increments generation, stores body, increments active count.
- `World::remove_body_impl` / `remove_body` / `remove_body_deferred`
  (`world.cpp:602-624`) free body slots; non-deferred runs `stabilize()`.
- `World::move_body(id,new_x,new_y)` (`world.cpp:626-649`):
  - body slot must exist;
  - requires requested coordinates differ from current by at most one cell in
    each axis and not equal (8-neighbour adjacent move);
  - constructs candidate, calls `can_place_body(candidate, id)`;
  - updates body slot and calls `stabilize()` (Soil settling after vacated
    support can happen here).

### 1.4 `supported` sensor formula and timing

In `gather_sensors(const World&, const Organism&, Sensors&, ...)`
(`core/src/sensors.cpp:36-130`):

```cpp
const Body* body = world.body(self.body); // must exist, 3x3
const int bx = body->x;
const int by = body->y;

const bool below_left  = world.is_solid(bx,     by + 3);
const bool below_mid   = world.is_solid(bx + 1, by + 3);
const bool below_right = world.is_solid(bx + 2, by + 3);
out.supported = (below_left && below_mid && below_right) ? 1 : 0;
```

- All three cells directly below the 3×3 body (row `body.y + 3`, columns
  `body.x .. body.x+2`) are required.
- `World::is_solid(x,y)` (`core/src/world.cpp:91-96`) returns `true` iff the
  cell is out of bounds OR `cells_ == CellType::Soil`.
- Other organisms do NOT satisfy `is_solid`; Items and Plants overlays do NOT
  satisfy `is_solid`.
- The Simulation overload (`sensors.cpp:132-197`) calls the World overload and
  adds plant fields; `supported` is unchanged.
- `encode_sensors` (`core/src/neural_io.cpp:58-60`) encodes non-zero
  `supported` to input channel 24 = `256`, otherwise `0`.
- Timing: `Simulation::tick` computes `supported` during Sense before Decide
  and before Move (`simulation.cpp:1482-1492`). It reflects the world/body
  position at the start of that tick.

### 1.5 `World::stabilize` is Soil-only

- `World::unstable` (`core/src/world.cpp:168-199`) applies only to
  `CellType::Soil` cells with an Empty below that is not blocking soil.
- `World::stabilize` (`world.cpp:201-224`) repeatedly scans bottom-up,
  left-to-right and moves unstable Soil cells down one cell (up to
  `height_ + 2` passes). It returns `Status::success()`.
- `blocks_soil` (`world.cpp:525-539`) considers out-of-bounds, non-Empty cells
  (including Soil), items, plant overlays, and active bodies as blocking soil
  falls.
- `stabilize()` never moves organisms/bodies, items, or plants.
- Bodies do not require Soil beneath them for existence; there is no
  organism-fall operation anywhere in `Simulation::tick`.

### 1.6 Snapshot v3 and hashes already include body coordinates

- Snapshot v3 `WORLD` section (`write_world_section_v3`,
  `core/src/snapshot.cpp:2526-2562`) stores:
  - world dimensions/cave via section/header,
  - all terrain `CellType` bytes,
  - all body slots: state, generation, `body.x`, `body.y`, `body.width`,
    `body.height`,
  - active body count.
- `validate_world_state_v3` (`snapshot.cpp:2430-2520`) validates active bodies
  are in bounds, non-overlapping, and occupy only `Empty` terrain cells.
- `parse_world_section_v3` (`snapshot.cpp:2565+`) restores those structures;
  full restore validates WORLD/ITEMS/PLANTS/SIMULATION/CONTROLLER cross-state.
- `Simulation::state_hash()` (`core/src/simulation.cpp:1909-1964`) starts with
  `world_.state_hash()`, and `World::state_hash()` (`world.cpp:651+`) mixes
  body slots including body coordinates/state/generations.
- `Simulation::state_hash_v3()` (`simulation.cpp:1966-2027`) extends
  `state_hash()` with Active organism counters, seed, tuning, Environment/
  Flora tuning, and Plant slots.
- `SnapshotAccess::simulation_hash_v3` is `Simulation::state_hash_v3`;
  session v3 hash combines simulation + controller (`snapshot.cpp:399-417`).
- `ActionExecutionDiagnostics` (`core/include/neuralworld/simulation.h:22-32`)
  and `last_action_diagnostics` (`simulation.cpp:1895-1907`) are non-serialized
  diagnostics; `result.moved` currently comes solely from `move_phase`'s
  `moved[i]`.

### 1.7 Confirmed facts relevant to the D2 screenshot issue

The D2 scene (`evidence/stage-06/phase-6.2-d2/REPORT.md`) is built with the
production NeuralController. In the D2 Tick 1 diagnostic (read-only run during
Stage 06.2-E):

- All 8 organisms had `supported = 1` in Sense before Move.
- Organs 0/1 and 3/1 issued `Move / N`; Core succeeded, bodies moved
  `(180,116)->(180,115)` and `(198,116)->(198,115)`.
- After that move their support row `y=118` is `Empty` (floor Soil is at
  `y=119`), so they remain above an actual one-cell empty gap; there is no
  gravity to lower them.
- Organs 4/1–7/1 issued successful `Eat` actions on Tick 1 (no Move); later
  after consuming probe Food they Move one cell off their platform support and
  remain suspended for the same reason.
- Viewer code (`desktop/src/world_view.cpp`) uses one linear `to_screen`
  transform for terrain texture, items, plants and bodies (`:103-116`,
  `:253-283`, `:289-293`, `:314-355`, `:379-383`), with Y increasing downward
  in both world and screen and no offset/rounding gap. The visual gap is
  therefore genuine Core empty-cell space, not a rendering displacement.

---

## 2. Proposed new mechanics (main option)

### 2.1 Fall model (minimal, deterministic)

- Gravity is a separate **Core physics phase** inside `Simulation::tick`.
- It applies to every `Active` organism with `phys.alive == true` and a valid
  body at the time of the gravity phase.
- Gravity acts independently of Controller output (no neural decision is
  required).
- A falling organism moves **vertically downward by at most one cell per
  simulation tick** (`body.y -> body.y + 1`).
- No velocity, acceleration, mass, terminal velocity, or persistent falling
  state is introduced.
- Gravity does not consume neural output, does not alter `ActionCommand`, does
  not alter `moved/ate/picked/dropped/rested` flags, and does not modify
  physiology, energy, fatigue, age, intent, inventory, items or plants.
- Fall is deterministic integer logic using only current World occupancy and
  body coordinates; no wall clock, FP, RNG, or traversal-order dependence on
  internal containers.
- One cell per tick matches the existing movement/timestep scale (Move also
  moves one cell per tick, 3×3 body) and guarantees a falling body cannot skip
  an obstacle cell. Multi-cell teleport/velocity schemes are not recommended in
  v1 because they would require extra collision checks, likely persistent state,
  and would change time-to-land behavior without an owner requirement.

### 2.2 Collision and physical obstacle vs `supported`

For a body at `(bx,by)` with `width=3,height=3`, define the requested downward
candidate:

```cpp
Body candidate{bx, by + 1, 3, 3};
bool fall_clear = world.can_place_body(candidate, organism.body);
```

The body falls one cell iff `fall_clear` is true:

- Destination 3×3 footprint must satisfy the existing `can_place_body` rules:
  inside world bounds, every cell `Empty`, no ground item, no plant overlay, no
  overlap with any other body (self ignored via `ignore = organism.body`).
- Since rows `by+1` and `by+2` are the body's own current rows (valid body
  occupancy), in normal valid states the decisive obstacle check is the new
  bottom row `by+3, x in [bx, bx+2]`; the implementation nevertheless uses the
  full canonical `can_place_body` check rather than assuming this.
- If **any** cell of the candidate 3×3 footprint is blocked (Soil, world bounds,
  another body, ground Item, Plant overlay, or other-body overlap), the whole
  rigid 3×3 body stays at its current coordinates. There is no sliding,
  rotation, partial descent, passing through gaps narrower than the body, or
  object destruction.
- Items and Plants are physical obstacles to falling (they block
  `can_place_body`) but are **not** `supported` (they are not Soil/OOB).
- Another organism is both a body collision obstacle and not `supported`.
- If `fall_clear` is true, the body is moved atomically via existing
  `World::move_body(organism.body, bx, by + 1)`; `move_body` repeats
  `can_place_body`, updates the body slot, and invokes existing
  `World::stabilize()`. No new body movement primitive or physics rules are
  introduced for v1.
- If `move_body` returns an error after a successful pre-check, that is an
  invariant violation and the tick returns the error (same pattern as existing
  `move_phase`); normally impossible after preflight/invariant checks.
- **No automatic removal/movement of other objects by gravity itself.** Existing
  `World::move_body` stabilization may settle Soil after the body vacates cells
  (recognized existing `move_body` semantics; see open question §8.5); it does
  not move bodies/items/plants.
- World boundaries block falling; a body cannot leave the map.

### 2.3 Exact distinction between “physical fall obstacle” and `supported`

Two different predicates exist under this design and must not be conflated:

| Condition under 3×3 body at `(bx,by)` | `fall_clear` (candidate `y+1`) | `supported` sensor |
|---|---:|---:|
| Bottom row all Soil/OOB (`is_solid` true for all 3) | false (blocked) | **1** |
| One/two bottom cells Soil, remaining Empty | false (rigid body blocked) | **0** |
| Bottom row blocked by another body | false | **0** |
| Bottom row blocked by ground Item | false | **0** |
| Bottom row blocked by Plant overlay | false | **0** |
| Any part of candidate out of world bounds | false | depends: `y+3` row OOB gives `is_solid` true ⇒ **1** if all 3 support cells OOB; otherwise 0 |
| All candidate cells valid/empty/no body/item/plant/overlay | true (body falls one cell) | **0** |

Consequences:

- `supported == 1` always implies `fall_clear == false` under current formulas
  (all 3 `by+3` cells are Soil or OOB, which makes candidate invalid).
- `fall_clear == false` does **not** imply `supported == 1`: a body can rest on
  one Soil corner, another organism, an item, or a plant and still have
  `supported == 0`. Such a body will not fall, but the existing exploration
  network sees `supported == 0`. This is an intentional semantic distinction
  for v1: `supported` remains the unchanged sensor for “three Soil/OOB cells
  under the body”, while gravity collision is “the rigid 3×3 body cannot move
  down into occupied/blocked cells”.
- This can create an organism that is physically held by a partial/other
  obstacle while the network thinks it is unsupported; keeping the sensor
  unchanged avoids schema/network changes in F1. Owner must explicitly accept
  this or request a later sensor change (see §9).

### 2.4 Proposed placement of Gravity phase in `Simulation::tick`

Recommended exact location:

```text
... Preflight -> Environment -> Sense -> Decide -> Validate ActionCommand ->
Move -> Interaction (+stabilize if ground changed) -> Food Decay ->
Flora Update (+stabilize if occupancy changed) ->
*** Gravity phase (new) *** ->
Physiology -> Death marking -> Removal -> Diagnostics fill -> tick_count++
```

That is, insert Gravity **after `update_flora(current_environment)` returns and
before the Physiology loop** (`core/src/simulation.cpp` around current lines
1817–1840).

Rationale:

1. **Interaction/Eat/Pickup/Drop** can remove a ground Item (Eat food with
   quantity 0, Pickup moves item to carried, Drop changes ground occupancy) and
   can zero plant tissue; the existing ground-change stabilization has already
   run. Gravity sees the final interaction occupancy of this tick; a body can
   fall into a cell vacated by an eaten item/plant in the same tick rather than
   waiting an extra tick with stale occupancy.
2. **Food Decay** only changes freshness values (no occupancy), but its result
   is part of the completed world state before gravity.
3. **Flora Update** performs structural cleanup (/zero-tissue non-root segments
   removed, dead plants removed, overlay updated), Environment-gated
   regeneration/growth, and calls `world_.stabilize()` if occupancy changed
   (`Simulation::update_flora`, `core/src/simulation.cpp:1209-1419`). Running
   Gravity after it means:
   - a plant segment/overlay that disappeared this tick no longer blocks a
     falling body;
   - a plant segment that grew this tick is already present in the overlay and
     will block a downward body move instead of appearing under a body after
     it fell;
   - Plant Eat/cleanup changes to overlay are consistent with body collision.
4. **World stabilization** has already run for all earlier terrain/occupancy
   changes; Gravity uses `World::move_body`, which itself invokes existing
   `stabilize()` after each successful body drop, preserving `World` invariants
   for the rest of the tick.
5. **Before Physiology** means the final body positions for this tick are
   available to the rest of the tick and to next tick's snapshot; physiology
   uses only `moved[i]` from Move and interaction flags, so Gravity does not
   add movement energy/fatigue cost. Existing `advance_physiology` call remains
   unchanged and receives `moved[i]` only from `move_phase`.
6. **Death marking/Removal** stay after Physiology/Removal as currently.
   - Organisms already dead at tick start are skipped by Gravity (not living)
     and removed in Removal; their bodies still occupy cells during Gravity
     until Removal, so they can physically block another organism above for
     that tick (see scenario 13).
   - An organism that dies during Physiology after Gravity was alive at
     Gravity and can have fallen one cell in that tick before being removed;
     this consequence should be explicitly accepted (or gravity moved after
     Physiology before Death marking if owner prefers dying organisms never
     fall; see §9).
7. **Diagnostics**: `ActionExecutionDiagnostics` is filled at the end of tick
   from `commands/moved/ate/picked/dropped/rested` (`simulation.cpp:1879-1887`).
   Gravity must not modify those flags; its displacement is not attributed to
   the tick's `ActionCommand`. Existing `result.moved` continues to mean “the
   Move command displaced the body in Move phase”; `ActionCommand`/Neural
   Intent diagnostics remain unmodified. A body can fall while command result is
   `no-op` or `Eat` and `moved == 0`; if the Viewer needs to show gravity
   displacement separately, F2/later work needs an explicit non-serialized
   read-only diagnostic or other approved display decision (not silently
   redefining `moved`). See §8.7/§9.
8. **Sensor timing**: Sense for this tick already ran before Gravity; fall
   cannot influence this tick's neural decision. The new position/terrain is
   visible to Sense on the next tick. See §4.

Changing this phase order is not part of F1; owner approval is required before
F2 implementation.

### 2.5 Deterministic processing order and algorithm

Requirements:
- Fixed-capacity, no heap allocation, no floating point/RNG.
- Deterministic independent of container iteration; Registry slots are fixed
  persistent indexes.

Proposed algorithm:

```cpp
struct FallEntry {
    std::uint8_t slot;  // persistent organism registry slot [0..kMaxOrganisms)
    int y;              // body.y at start of Gravity phase
};
std::array<FallEntry, kMaxOrganisms> entries{};
std::uint32_t count = 0;

// Collect eligible living Active organisms in ascending persistent slot order.
for (std::uint32_t slot = 0; slot < kMaxOrganisms; ++slot) {
    OrganismSlot& os = organism_slots_[slot];
    if (os.state != SlotState::Active || !os.organism.phys.alive) continue;
    const Body* body = world_.body(os.organism.body);
    if (body == nullptr) continue; // preflight should guarantee; invariant check
    if (body->width != 3 || body->height != 3) continue; // preflight invariant
    entries[count++] = FallEntry{static_cast<std::uint8_t>(slot), body->y};
}

// Insertion sort (fixed <= 32 entries, stack-only):
// key 1: body.y descending (lower organisms first)
// key 2: persistent slot ascending (stable tie-break)
for (std::uint32_t i = 1; i < count; ++i) {
    FallEntry key = entries[i];
    std::uint32_t j = i;
    while (j > 0 && before(key, entries[j - 1])) {
        entries[j] = entries[j - 1];
        --j;
    }
    entries[j] = key;
}
// before(a,b) = (a.y > b.y) || (a.y == b.y && a.slot < b.slot)

for (std::uint32_t i = 0; i < count; ++i) {
    OrganismSlot& os = organism_slots_[entries[i].slot];
    if (os.state != SlotState::Active || !os.organism.phys.alive) continue;
    const Body* body = world_.body(os.organism.body);
    if (body == nullptr) continue;
    // Candidate always queried using current live World occupancy.
    Body candidate{body->x, body->y + 1, 3, 3};
    if (!world_.can_place_body(candidate, os.organism.body)) continue;
    const Status s = world_.move_body(os.organism.body,
                                      candidate.x, candidate.y);
    if (!s.ok()) return s; // invariant failure
}
```

Properties:

- **No overlap**: every fall uses current `World::can_place_body(candidate,
  self)` and `World::move_body` re-validates; moving body cannot enter Soil,
  item, plant, out-of-bounds, or another body. Bodies processed earlier are
  reflected in live body occupancy for later checks.
- **Vertical chains**: sort key is the body's `y` at phase start, descending;
  for any two bodies whose horizontal x-ranges overlap, non-overlap invariant
  implies lower body's `body.y` is >= upper body's `body.y + 3`, so lower has
  strictly greater initial y and is processed first. If the lower body falls
  one cell, its old top row (`y_lower`) becomes free; the upper body's
  candidate bottom row (`y_upper + 3 == y_lower` for adjacent stack) can then
  be clear, so the upper body may fall one cell in the same tick, preserving
  relative spacing. If the lower body is blocked, upper's candidate overlaps
  lower's body and is blocked too. Equal-y bodies must be horizontally disjoint
  (else invalid overlap), so their order is irrelevant; tie ascending slot
  makes it deterministic anyway.
- **No re-sort / current occupancy**: key is captured at phase start; we do not
  dynamically re-sort after falls. Checks always query live World occupancy,
  including body moves and Soil stabilization from earlier entries. This is
  equivalent to lower-first and avoids order dependence on mutations.
- **Fixed capacity**: at most `kMaxOrganisms=32` entries, insertion sort
  `O(32²)` stack array; no heap allocation, no `std::sort` requirement, no
  creation of temporary containers/vectors.
- **No removals/deaths during Gravity** (no body removal happens in Gravity);
  defensive checks keep invalid slots skipped. Failed `move_body` after
  precheck is an invariant error (same contract style as `move_phase`).
- **Stabilization**: each successful `World::move_body` calls existing
  `World::stabilize()`. This can settle Soil in cells whose support changed due
  to a body vacating a row; that Soil is in the live World before processing
  subsequent entries. No extra `stabilize()` call by Gravity itself.

### 2.6 Interaction with `World::stabilize` (Soil)

- Gravity does not modify Soil rules; it only invokes existing
  `World::move_body`, which invokes `World::stabilize()` after each body move.
- A body can act as a Soil blocker via `blocks_soil`; if body falls away from a
  cell, existing Soil settling may move Soil downward into available cells.
  This is existing `move_body` semantics and can affect subsequent organisms
  in the same Gravity phase; processing order above plus live occupancy makes
  it deterministic.
- No new derived caches are introduced. Existing plant overlay is unaffected by
  body movement except `World::move_body`'s collision check prevents moving
  into overlay cells; `World::stabilize` itself only moves Soil.

---

## 3. Sensor semantics (proposed, unchanged schema)

- Schema 3 stays 80 inputs/14 outputs; no channel added/removed/re-encoded;
  `supported` remains input channel 24 (`256`/`0`).
- `supported` formula remains exactly: all three cells `(bx..bx+2, by+3)` are
  `Soil` or out-of-bounds (`is_solid`). It is computed in Sense before Decide
  and Move (`simulation.cpp:1482-1492`).
- Timing:
  - Sense of tick `T` sees the world/body state at the start of tick `T`
    (after tick `T-1` gravity/removal and any between-tick fixture changes).
  - A body that loses support in Move/Interaction/Flora during tick `T` does
    **not** update this tick's sensor; its neural decision was based on old
    sensors. Gravity runs later in the same tick and may move it down if its
    downward candidate is clear (see §2.4); at Sense of tick `T+1`, the body's
    new position and `supported` are observed.
  - If support loss happens after Gravity in tick `T` (e.g., Removal phase
    removing another body and `stabilize` changing Soil, or external snapshot
    restore/world change), gravity cannot act on it until tick `T+1`.
  - A body falling in tick `T` may remain unsupported after the one-cell drop
    (if still in air); next tick `supported` is `0` and gravity continues for
    at most one more cell. When the body lands with three Soil/OOB cells under
    its new position, `supported` becomes `1` at the following Sense.
- `supported` and physical fall blocking are distinct as formalized in §2.3.
  No new sensor channel is needed to implement minimal gravity. If later owner
  wants a sensor reflecting “physically blocked from falling by any object”,
  that would be a new sensor/schema decision outside F1.

---

## 4. Snapshot v3 and state hash impact

Proposed v1 adds **no persistent gravity state** (no velocity, acceleration,
falling flag, or per-organism motion counter). Gravity is a pure function of
body coordinates and current World occupancy at tick time.

Confirmed facts:

1. Body coordinates are already serialized in Snapshot v3 `WORLD` section:
   `write_world_section_v3` writes body state/generation/x/y/width/height for
   every body slot (`snapshot.cpp:2526-2562`), and
   `validate_world_state_v3` validates active bodies are in-bounds,
   non-overlapping, and on Empty terrain (`snapshot.cpp:2430-2520`).
2. Body coordinate changes already affect `Simulation::state_hash()` because it
   starts with `world_.state_hash()` (`simulation.cpp:1909-1964`), and
   `World::state_hash` includes body slot fields/coordinates
   (`world.cpp:651+`). `state_hash_v3` extends `state_hash()` and therefore
   covers body position changes (`simulation.cpp:1966-2027`); session v3 hash
   uses `state_hash_v3` (`snapshot.cpp:399-417`).
3. No layout/section/size/algorithm changes are needed: gravity only calls
   existing `World::move_body` which updates body coordinates inside existing
   `World` structures.
4. A Snapshot v3 captured between ticks (including while an organism is
   mid-fall) stores its current body y; restore places it at that exact
   position; on the next tick Gravity derives the next one-cell drop from live
   occupancy, with no missing velocity/falling state. Restore validation
   permits a body above Empty cells (it only checks in-bounds/non-overlap/body
   footprint Empty), so mid-air snapshots are valid.
5. `ActionExecutionDiagnostics` remains non-serialized and outside hashes;
   gravity does not modify its fields. No new serialized diagnostics are
   introduced.

Hash/test impact of F2 when implemented (for planning, not now): existing
known vectors for **gravity-free** scenarios remain unchanged; any tests/vector
whose tick includes an organism above empty space will have changed body
coordinates and therefore a different simulation/session hash by the same
already-defined algorithm — no hash formula change. Snapshot section sizes and
Snapshot v3 container layout remain identical. No new state should be added for
gravity unless owner approves a different physics model.

---

## 5. Expected results for future test scenarios (F2)

Fixture convention for these expected-results tests (no production test code
added in F1):

- World `32 × 64`, seed fixed; all cells `Empty` unless Soil is explicitly
  listed.
- Bodies are 3×3 at listed `(x,y)` top-left coordinate; `idle` controller
  returns `ActionCommand{Move, MoveDir::None}` unless Move/Eat is stated.
- Soil fixtures that need to be stable extend downward to the bottom world row
  (so `World::stabilize` does not drop them).
- `supported` “before” is measured in Sense at tick start; “after” is what a
  subsequent `gather_sensors` reports at the final body position (next tick's
  Sense state).
- One-cell maximum fall per tick; order y descending / slot ascending.

| # | Scenario | Setup / action | Expected final body coordinates | Expected collision / fall result | `supported` (before → after) |
|---:|---|---|---|---|---|
| 1 | Stands on Soil | Body `(4,28)`; Soil `x=4..6, y=31..63`; idle one tick | stays `(4,28)` | no fall (`fall_clear=false`; Soil blocks); no overlap | `1 → 1` |
| 2 | Hangs over void | Body `(4,4)`; all Empty; idle one tick | `(4,4) → (4,5)` | falls 1 cell; no collision | `0 → 0` |
| 3 | Loses support after horizontal Move | Body `(4,28)`, Soil columns `x=4..6,y=31..63`; controller Move E on 3 successive ticks (one move per tick, gravity same tick) | t1 `(5,28)`, t2 `(6,28)`, t3 `(7,29)` | t1/t2 Move succeeds; Gravity blocked by remaining Soil `x=5,6`/`x=6` under the 3-wide body; t3 Move to x=7 clears all Soil in destination row, Gravity falls same tick 1 cell; no overlap | `1 → 0` after t1; remains `0` |
| 4 | Support disappears after Soil change between ticks | Body `(4,28)` supported by top Soil row `x=4..6,y=31` with stable Soil rows `31..63`; tick1 idle stays; fixture removes/moves all three `y=31` support Soil cells (D1 setup API forbids runtime soil edit; use test fixture); tick2 idle | t1 `(4,28)`; t2 `(4,29)` | t1 no fall; t2 Gravity candidate clear → falls 1 cell; if Soil rows `32..63` remain, it lands on them; no overlap | `1 → 0` before t2; after t2 `1` if row `y=32` is three Soil cells |
| 5 | Multi-cell fall over several ticks | Body `(4,4)`; Empty; idle 3 ticks | `(4,4)→(4,5)→(4,6)→(4,7)` | one cell per tick; no collision | `0 → 0` each step |
| 6 | Reaches lower world boundary | Body `(4,58)` in `32×64`; Empty; idle 3 ticks | `(4,58)→(4,59)→(4,60)→(4,61)` then stays `(4,61)` | candidate `y=62` out of bounds → blocked by world bounds; no exit; no overlap | `0 → 1` at `y=61` because `is_solid` treats row `y+3=64` OOB as solid; no fall further |
| 7 | Falls near wall | Vertical Soil wall `x=0,y=0..63`; body `(1,4)` (body x=1..3) adjacent to wall; idle one tick | `(1,4) → (1,5)`; x unchanged | vertical-only fall; wall remains; no lateral movement/collision | `0 → 0` |
| 8 | Above another organism | (a) Empty: top `(4,4)`, lower `(4,7)`; idle one tick. (b) Soil under lower: Soil `x=4..6,y=10..63`, lower `(4,7)`, top `(4,4)` | (a) lower `(4,7)→(4,8)`, top `(4,4)→(4,5)`, still vertically adjacent; (b) lower stays `(4,7)`, top stays `(4,4)` | (a) lower processed first (y=7>4), moves; upper candidate uses freed old row, moves; no overlap. (b) lower blocked by Soil row10; upper candidate overlaps lower body → blocked | (a) `0→0` both; (b) lower `1→1` (row10 Soil), top `0→0` (row7 terrain Empty but occupied by lower body; `is_solid=false`) |
| 9 | Two organisms fall in same tick | slot0 `(4,4)`, slot1 `(10,4)`; Empty; idle one tick | slot0 `(4,5)`, slot1 `(10,5)` | both fall 1; same-y tie processed ascending slot; no overlap | `0 → 0` both |
| 10 | Vertical chain of several organisms | (a) top `(4,4)`, mid `(4,7)`, bottom `(4,10)`; Empty; idle one tick. (b) blocked bottom Soil `x=4..6,y=13..63` | (a) top `(4,5)`, mid `(4,8)`, bottom `(4,11)`; (b) unchanged `(4,4),(4,7),(4,10)` | (a) order bottom→mid→top; each moves 1 using vacated row below; spacing preserved; (b) bottom blocked by Soil row13, mid/top blocked by lower bodies; no overlap | (a) `0→0` all; (b) bottom `1→1` (row13 Soil), mid/top `0→0` |
| 11 | Fall after Eat | Body `(4,4)`; Food item quantity 1 at `(5,7)` (middle support cell); controller `Eat/S`; no Soil (all Empty) | body `(4,4)→(4,5)`; Food removed | `supported=0` before (item isn't Soil), but item blocks downward candidate; Interaction consumes/removes item (`ground_occupancy_changed`, stabilize), Gravity same tick sees row7 clear → falls 1; `moved` diagnostic remains 0, `ate=1` | `0 → 0` |
| 12 | Fall after Plant segment disappears | Body `(4,4)`; non-root Plant segment overlay at `(5,7)` with zero remaining tissue to be removed by `update_flora`, or Eat leaves tissue 0; other cells Empty; idle/Eat tick | body `(4,4)→(4,5)`; segment/overlay gone | overlay blocked candidate before Flora; `update_flora` removes segment/reinstalls overlay/stabilizes; Gravity after Flora sees row7 clear → falls 1; no plant/item deletion by Gravity | `0 → 0` (terrain under plant is Empty) |
| 13 | Organism removal during tick | (a) dead-at-start fixture body D `(4,7)` (`alive=false`), living L `(4,4)`, all Empty; idle tick. (b) living L unsupported at Gravity and dies during Physiology | (a) after tick D absent; L stays `(4,4)`; next tick L can fall to `(4,5)` if clear. (b) L may move 1 cell in Gravity before dying; then removed in Removal | Gravity skips dead D; D body still blocks L's candidate row7 during Gravity, then Removal frees D; no overlap. Living L dying after Gravity may fall then is removed | (a) Gravity L support `0→0`; D not living. (b) no lingering L |
| 14 | Deterministic replay same seed/actions | Two identical sessions/config/setup/action sequences; e.g., body `(4,4)` Empty, idle 3 ticks | both `(4,7)` at tick3; identical positions every tick | same order/fall/collision; deterministic hashes (`simulation_hash`, `state_hash`, `state_hash_v3`) | `0→0` both |
| 15 | Snapshot capture/restore mid-fall | Empty `32×64`; body `(4,4)`; tick1→`(4,5)`, tick2→`(4,6)`; write Snapshot v3 at tick2 (midair); restore into fresh target; tick3 | source and restored both `(4,7)` after tick3 | restore preserves body coords/hash/world; Gravity resumes 1-cell fall from stored y; no velocity/falling field; Snapshot v3 layout unchanged | `0→0`; source and restored identical |

Additional test fixtures should include a “blocked by partial Soil edge” case
(§2.3) and a body blocked by Item/Plant/other body with `supported=0`; item
quantity >1 in scenario 11 ensures no fall while item remains.

---

## 6. Embedded constraints and resource considerations

- C++17, fixed capacity (`kMaxOrganisms = 32`, `kMaxBodies = 64`); no new heap
  allocation in `Simulation::tick`/Gravity phase.
- Gravity temporary data: fixed `std::array<FallEntry, kMaxOrganisms>` (each
  entry small `slot/y`) and local insertion sort; O(32²)=≤1024 comparisons;
  no `std::vector`, no dynamic sort/heap.
- Integer-only; no floating point, no RNG, no wall clock, no OS/filesystem.
- Core remains independent from Desktop/SDL/ImGui. No new public API is
  required for the minimal model (Gravity is internal `Simulation` phase).
- No velocity/acceleration/falling persistent state.
- Performance note: calling existing `World::move_body` per falling organism
  triggers existing `World::stabilize()` per successful fall; this preserves
  current invariants but can be O(world cells) per fallen body (worst 32 scans
  per tick on large worlds). Owner/Stage 11 should consider whether a later
  batched Soil stabilization optimization is needed; F1 does not introduce
  complex physics or new Soil rules. At current Desktop scale this is expected
  to be acceptable; embedded C6 timings are not measured.
- Timestep: gravity is one cell per fixed simulation tick, independent of
  wall-clock speed/frame rate, matching existing deterministic Move timescale.
- No change to `Simulation::tick` phase count semantics for other systems except
  the new Gravity phase between Flora Update and Physiology.

---

## 7. Alternatives considered (not selected for v1)

1. **Velocity/acceleration/multi-cell fall per tick**: rejected for v1; would
   need persistent velocity/falling state (Snapshot/hash changes) and extra
   collision tunneling checks; no owner requirement. Current 3×3 body / 1-cell
   Move timescale favors 1 cell/tick.
2. **Gravity before Move or before Sense**: would change sensor/controller
   reaction ordering and prevent utterance of latest same-tick room changes;
   proposed phase after Flora is cleaner and matches task preference.
3. **Gravity after Physiology**: would mean organisms that die in Physiology
   never fall; also physiology would run before final position; task prefers
   before Physiology. See owner decision §9.
4. **Treat Items/Plants/other bodies as `supported` sensor**: would require
   sensor semantic change and likely network/weight changes; F1 keeps schema3
   and sensor formula frozen. Physical obstacle vs `supported` distinction is
   explicitly documented instead.
5. **Slide/rotate/partial descent around obstacles**: complicated physics,
   no requirement; rigid 3×3 body either has a clear 3×3 candidate or stays.
6. **New World gravity API / universal physics engine**: unnecessary; existing
   `can_place_body` + `move_body` cover collision/atomicity for 1-cell fall.

---

## 8. Open technical questions

1. **Rigid-body blocking vs partial support**: Should one blocked cell in the
   3-wide destination row really stop the whole 3×3 body (recommended rigid
   model), or should the body try alternate descent/wrap/slide? Current proposal
   says stop entire body; no sliding/rotation.
2. **`supported` vs physical fall obstacle divergence**: Bodies resting on
   partial Soil/Item/Plant/other body will have `supported=0` but not fall.
   Confirm this is acceptable for Stage 06 (no sensor change) or schedule a
   future sensor semantic decision.
3. **World-boundary semantics**: `World::is_solid` treats out-of-bounds cells
   as solid, so a body resting at the bottom world edge has `supported=1` from
   OOB and is blocked by bounds. Confirm this is desired/should remain.
4. **Same-tick fall**: With proposed phase after Flora, support lost in Move/
   Interaction/Flora can cause a 1-cell fall in the *same* tick's Gravity phase;
   Sense/network sees it only next tick. Confirm this timing is intended.
5. **Soil stabilization side effect**: Using existing `World::move_body` triggers
   existing `World::stabilize()` after each fall; a body vacating a cell can let
   Soil settle. Confirm this existing semantics is desired (vs a dedicated
   gravity move without Soil stabilization), and whether repeated stabilize cost
   is acceptable for embedded targets.
6. **Dying organisms**: With Gravity before Physiology, an organism alive at
   Gravity but dying during Physiology may fall before removal. Confirm this, or
   require Gravity after Physiology / skip dying organisms (which would require
   a different order).
7. **Diagnostics/Viewer**: `ActionExecutionDiagnostics.moved` and Core Result
   remain Move-command-only; gravity displacement is not included. Confirm
   whether F2 should add a separate non-serialized gravity/position-change
   diagnostic or Viewer indication (without changing existing semantics), or
   leave diagnostics unchanged for now.
8. **Runtime Soil changes**: D1 `SimulationSession::move_soil` is setup-only
   before first tick; scenario 4 needs a test fixture to modify Soil between
   ticks. Confirm there is no intended runtime Soil editing API in F2 (tests
   use existing test tools).
9. **Fall speed**: Confirm one cell per simulation tick; alternatives (multi-cell
   or velocity) need explicit owner approval and snapshot/hash review.
10. **Demo scene impact**: After gravity, organisms that neural exploration
    moves off platform edges (D2) will fall rather than remain suspended;
    D2 scene may need later adjustment/tests once F2 behavior is approved. No
    scene/network changes in F1.
11. **Hash/fixture impact**: No Snapshot v3 format/hash algorithm changes are
    proposed; existing tests/known vectors with gravity-free setups should stay
    unchanged, while any scenario that now moves bodies will naturally change
    coordinates/hashes. Confirm expected fixture updates in F2.

---

## 9. Decisions requiring owner approval

Before Stage 06.2-F2 implementation, owner should explicitly approve or amend:

1. **Physical model**: vertical gravity, max 1 cell per tick, no velocity/
   acceleration/sliding/rotation, rigid 3×3 body; gravity applies to all Active
   living organisms, no neural output required, no physiology/energy/fatigue/
   intent/action-flag change.
2. **Collision/support split**: any blocked cell in the downward 3×3 candidate
   stops the entire body; Soil and OOB are support for `supported`, while
   bodies/items/plants/partial Soil are physical fall blockers but not
   `supported` (no sensor/schema change in F2).
3. **Phase placement**: Gravity after Interaction, Food Decay and Flora Update
   (with their stabilization), before Physiology/Death marking/Removal.
4. **Deterministic order**: at Gravity phase start collect living Active
   organisms, sort by initial `body.y` descending / persistent Registry slot
   ascending via fixed-size stack insertion sort; use live World occupancy for
   every check; max one move per organism per tick.
5. **Implementation primitive**: use existing `World::can_place_body` +
   `World::move_body` (including its existing `stabilize()` side effect) rather
   than a new physics engine/velocity state; accept embedded performance note
   or request batching decision.
6. **No persistent gravity state**: Snapshot v3 format/layout/restore and
   `state_hash_v3` algorithm unchanged; body coordinates already covered; no
   new serialized fields.
7. **OOB/bottom behavior**: keep existing `is_solid` convention where world
   bounds block falling and count as `supported`.
8. **Diagnostics/Viewer policy**: do not silently redefine
   `ActionExecutionDiagnostics.moved`; decide whether F2 should add a separate
   non-serialized gravity indicator or leave current diagnostics semantics as
   command-only.
9. **Test fixture approach**: runtime Soil removal scenarios use existing test
   fixtures (D1 setup API remains pre-first-tick only); confirm no production
   runtime Soil editor is required for F2.
10. **Demo scene follow-up**: acknowledge D2 organisms may now fall off
    platforms after Eat/Move; any demo-scene adjustment is a separate later
    change, not part of F1.

---

## 10. References and audit scope confirmation

Primary sources inspected for this design:

- `core/src/simulation.cpp` (`Simulation::tick`, `move_phase`, `decay_items`,
  `update_flora`, `remove_organism`, state hashes, diagnostics);
- `core/src/world.cpp` (`is_solid`, `dig`, `move_soil`, `unstable`,
  `stabilize`, `blocks_soil`, `can_place_body`, `add_body`, `remove_body`,
  `move_body`, `state_hash`);
- `core/src/sensors.cpp`, `core/include/neuralworld/sensors.h`;
- `core/src/neural_io.cpp`;
- `core/src/snapshot.cpp`, `core/include/neuralworld/snapshot.h`;
- `core/include/neuralworld/simulation.h`, `simulation_session.*`;
- `desktop/src/world_view.cpp` (Viewer rendering audit);
- `evidence/stage-06/phase-6.2-d2/REPORT.md` and the D2 capture evidence.

No production code, tests, existing documentation, Viewer, network, sensor
schema, Snapshot/hash code, or D1/D2 files were changed for this F1 design
document. Only this design document and the F1 evidence report are created.

**DESIGN STATUS: PROPOSED — NOT IMPLEMENTED — AWAITING OWNER APPROVAL**
