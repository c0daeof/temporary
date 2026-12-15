# Stage 06.2-D1 — Core Scene Setup API

Status: implemented in the working tree (not committed). Production network,
schema 1/2/3, `NeuralController`, `Network::evaluate`, `decode_action`,
`Simulation::tick` phase order, Snapshot v3 format/restore, `state_hash_v3`,
Core movement/Eat mechanics and roadmap were not changed.

## 1. Public API signatures

Added to `SimulationSession` (`core/include/neuralworld/simulation_session.h`,
implemented in `core/src/simulation_session.cpp`; private `Simulation` helpers
in `simulation.h/.cpp`):

```cpp
Status spawn_organism_at(const Physiology& initial, int x, int y,
                         OrganismId& out);

Status dig_cell(int x, int y);

Status move_soil(int from_x, int from_y, int to_x, int to_y);
```

No other public API names were added (no `place_soil`, `set_terrain`,
`edit_world`, Desktop movement logic, or runtime world editor).

## 2. Lifecycle restriction (explicit state, not tick_count heuristic)

A new private, non-serialized boolean `scene_setup_allowed_` was introduced in
`SimulationSession`. It is intentionally excluded from `state_hash`,
`simulation_hash`, `controller_hash`, Snapshot v3, and all public APIs.

- Default / uninitialized session: **closed** (methods return
  `InvalidArgument`, "simulation session is not initialized").
- Successful `SimulationSession::create()`: **open**.
- Successful `SimulationSession::reset()`: **open** (reset returns to fresh
  initial world/controller state; config/tuning/factory retained).
- Any call to `SimulationSession::tick()` or `tick(Controller&)`: **closed
  immediately on entry**, regardless of whether the tick later succeeds or
  fails. A failed tick therefore requires `reset()` to reopen setup.
- Snapshot restore: staging session has the flag closed; `SnapshotAccess::
  swap_sessions` swaps the flag along with other session state, so restored
  sessions (v2 and v3) are **closed even when restored at `tick_count == 0`**,
  including restore into a session that previously had setup open. Normal tick
  after restore works; setup remains closed.
- Closed setup call: returns `InvalidArgument` with message
  `"scene setup is only allowed before the first simulation tick"` and changes
  nothing (World, Registry, Simulation, controller state, hashes unchanged).
- `spawn_organism_at` sets `out = OrganismId{}` on every error path (including
  lifecycle/initialization errors).

This state was chosen instead of `tick_count == 0` because restoring a tick-0
snapshot, or a previously opened session, must not allow scene editing.

## 3. `spawn_organism_at` semantics and atomicity

- Exact 3×3 body at `(x, y)` using existing `World::can_place_body` and
  `World::add_body` + existing organism slot allocation/lifecycle.
- Preflight before any mutation:
  1. simulation/world initialized;
  2. `physiology_is_valid(initial) && initial.alive` (same rules as existing
     spawn);
  3. usable organism slot capacity (`usable_organism_slots() > 0`);
  4. usable World body slot capacity (free non-max-generation slots and
     `body_count() < body_capacity()`);
  5. bounds via int64 (`x/y >= 0`, `x+3 <= width`, `y+3 <= height`);
  6. `World::can_place_body({x,y,3,3})`: all 9 cells Empty, no body, no item,
     no plant overlay, no overlap.
- On any preflight failure: no World/Registry mutation; `out = OrganismId{}`;
  deterministic error code (`InvalidArgument` for invalid/dead physiology or
  out-of-bounds; `CapacityExhausted` for organism/body capacity;
  `PlacementFailed` for blocked/occupied position).
- On success: exactly one body and one Active organism slot are created; body
  coordinates are exact; `out` is the exact `OrganismId` (slot/generation).
  No alternative position is searched, no automatic movement, no test-access
  bypass.
- No terrain change, no `stabilize()` needed (adding a body only adds an
  occupancy blocker and does not destabilize stable terrain).
- Tests verify all 9 cells of an existing body reject overlap, item-occupied
  cells reject, all exact coordinates and IDs, bounds, both capacities,
  invalid physiology, repeated spawns, and atomic hashes/occupancy on errors.

## 4. `dig_cell` semantics and stabilization

Thin wrapper over existing `World::dig(x, y)`:

- Validates bounds and that the cell is `CellType::Soil`; otherwise returns
  error before mutation.
- Sets the cell to `Empty` and calls existing `World::stabilize()` (World owns
  stabilization; Session does not call an extra `stabilize()` and does not
  duplicate terrain rules).
- Does not remove or move organisms, items or plants. Occupied cells are not
  Soil (body/item/plant require Empty cells), so they are rejected; existing
  rules for Soil cells have no occupants.
- Derived plant overlay remains owned by World/Simulation plant registry; Soil
  changes cannot invalidate overlay (occupancy blocking rules).
- `World::stabilize()` always succeeds; dig failure paths happen before
  mutation, so errors preserve World/Simulation hashes and occupancy.

## 5. `move_soil` semantics and stabilization

Thin wrapper over existing `World::move_soil(from_x, from_y, to_x, to_y)`:

- Validates (before mutation): bounds, adjacency (8-neighbour, not same cell),
  source Soil, target Empty, target has no body/item/flora overlay.
- Swaps source Soil → Empty and target Empty → Soil, then calls existing
  `World::stabilize()` (including existing falling-soil rules). No additional
  `stabilize()` in Session, no custom movement rules, no other cell types.
- On any error: state and hashes unchanged; objects on target are not moved or
  deleted. On success: derived World/plant/occupancy state remains valid for
  subsequent `SimulationSession::tick()` and Snapshot v3.
- Tests cover success (bottom-row stable cells), source not Soil, target not
  Empty/occupied by item or body, source/target out-of-bounds, non-adjacent
  cells, source == target, repeat/atomic hashes, and object preservation.

## 6. Snapshot v3 / hash compatibility

- Snapshot v3 binary format, section IDs/sizes, restore staging/validation and
  `state_hash_v3` composition/algorithm are unchanged.
- `scene_setup_allowed_` is not serialized and not included in any hash;
  `SnapshotAccess::swap_sessions` swaps it so restore always yields closed
  setup state.
- Existing snapshot/v3 known vectors and all previous snapshot tests pass
  unchanged.
- New tests confirm:
  - same seed/config + same setup sequence => identical
    `simulation_hash`, `controller_hash`, `state_hash` and v3 session hash;
  - different spawn coordinates => different simulation state hash;
  - full Snapshot v3 capture/restore preserves spawned organisms, terrain
    changes (`dig_cell`/`move_soil`), items, hashes, and subsequent `tick()`
    behavior;
  - after restore setup methods are forbidden even at `tick_count == 0`;
  - erroneous setup operations leave hashes/state unchanged.

## 7. Documentation

Added a `Scene setup API (Stage 06.2-D1)` section to
`docs/architecture/SIMULATION_SESSION.md` documenting signatures, lifecycle
flag behavior, atomicity, World stabilization ownership, and hash/snapshot
compatibility.

## 8. Tests and builds

Core tests added in `tests/test_simulation_session.cpp`:
- `scene_setup_spawn_organism_at_success_and_atomicity`
- `scene_setup_spawn_organism_at_bounds_capacity_physiology`
- `scene_setup_dig_and_move_soil_semantics`
- `scene_setup_lifecycle_rules`
- `scene_setup_snapshot_restore_and_determinism`

Results:

| Check | Result |
|---|---|
| GCC Core `nw_tests` | **784 tests passed** |
| GCC CTest (`build`) | **2/2 passed** |
| Clang Core (`build-clang`) | **784 tests passed**; CTest **2/2 passed** |
| ASan/UBSan Core (`build-san`) | **784 tests passed**; CTest **2/2 passed** |
| Desktop Linux build + CTest | build OK; `desktop_runner_tests`, `unit_tests`, `smoke_reproducibility` **3/3 passed** |
| MinGW Core build (`windows-x64-mingw-core`) | `nw_tests.exe` built OK |
| MinGW Desktop build (`windows-x64-mingw-desktop-deps`) | `neuralworld_desktop.exe`, `nw_desktop_runner_tests.exe` built OK |
| Windows runtime | Not run (no Windows/Wine); Windows acceptance not claimed |

## 9. Known limitations

1. Scene setup is intentionally allowed only before the first tick; any tick
   attempt (including failed/explicit-controller tick) closes it until `reset()`.
2. No bulk/multi-operation transaction: each call is individually atomic; a
   caller building a scene must issue a deterministic sequence. There is no
   public rollback/undo and no runtime world editor.
3. `dig_cell` only removes Soil and `move_soil` only moves Soil to adjacent
   Empty unoccupied cells; terrain rules and falling-soil behavior are exactly
   the existing `World` semantics.
4. Scene setup state is non-serialized: after restore it is closed and setup
   diagnostics/flag are not persisted; this is intentional.
5. `spawn_organism_at` requires all 9 cells Empty and unoccupied; it does not
   clear terrain/items/plants or provide `place_soil`/`set_terrain`.
6. Desktop scene is not changed in D1; D2 remains separate and not started.
