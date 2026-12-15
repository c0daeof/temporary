# Stage 06.2-F2 — Organism Gravity Implementation

Status: **IMPLEMENTED — AWAITING OWNER CORE + WINDOWS RUNTIME REVIEW**.
Baseline: branch `main`, HEAD `8501debd7c1ed1c3336169028b54204286178a40`
(unchanged before/after). No commit, staging or push was performed.

## 1. Scope

Implemented deterministic Core organism gravity according to the approved
Stage 06.2-F1 design (`docs/analysis/stage06_2_f_gravity_design/GRAVITY_DESIGN.md`)
without changing neural weights/topology, sensor schema, Snapshot v3 layout,
section IDs/sizes, restore semantics, `state_hash_v3`, or persistent physics
state.

Files changed for F2:

- `core/include/neuralworld/simulation.h` — private `gravity_phase()` helper;
  non-serialized `GravityExecutionDiagnostics` + `last_gravity_diagnostics()`.
- `core/src/simulation.cpp` — Gravity phase, deterministic insertion sort,
  diagnostics fill/clear, call between Flora Update and Physiology.
- `desktop/src/sim_runner.h` — read-only `gravity_diagnostics()` wrapper.
- `desktop/src/desktop_main.cpp` — Viewer displays separate Command moved /
  Gravity / total Position changed lines; capture-sensors harness selects a
  feasible edible-plant probe anchor for the new physical scene.
- `desktop/tests/test_sim_runner.cpp` — updated demo-movement majority check
  to observe successful Move diagnostics; added Gravity diagnostics wrapper test.
- `tests/test_simulation.cpp` — 18 new Gravity tests (all F1 scenarios).
- `tests/test_simulation_session.cpp` — mid-fall Snapshot capture/restore
  continuation test; updated two existing coordinate/gravity expectations.
- `tests/test_carry.cpp`, `tests/test_decay_rest.cpp`,
  `tests/test_snapshot_v3_behavioral.cpp`, `tests/test_tick.cpp` — updated only
  existing expectations/fixtures affected by the new physics.
- `docs/architecture/SIMULATION.md`, `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md`
  — minimal Stage 06 / tick-order documentation updates.
- `evidence/stage-06/phase-6.2-f2/REPORT.md` and `captures/*.bmp`.

All pre-existing Stage 06.1 / 06.2-A/B/C/D1/D2/F1 uncommitted changes were
preserved; no unrelated tracked modified file was reverted or rewritten.

## 2. Core gravity implementation

### Phase position

Exact order in `Simulation::tick`:

`Preflight → Environment/Sense → Decide → Validate ActionCommand → Move →
Interaction (+stabilize) → Food Decay → Flora Update (+stabilize) → Gravity →
Physiology → Death marking → Removal → Diagnostics → tick_count++`

Gravity runs after Interaction/Food Decay/Flora Update and before Physiology,
so it sees the current World occupancy/overlay. Active living organisms at the
start of Gravity participate; organisms already dead at tick start and pending
Removal are skipped. An organism that becomes dead during Physiology may move
down one cell in Gravity before Removal in the same tick (approved behavior).

### Deterministic algorithm

- Fixed stack array `std::array<FallEntry, nw::kMaxOrganisms>` (`slot`, `body.y`),
  no heap allocation.
- Collect all Active living organisms with their initial `body.y`.
- Fixed-capacity insertion sort: `body.y` descending, tie-breaking by persistent
  Registry slot ascending. No dependency on container traversal order.
- Initial sort coordinates are captured at Gravity start; no re-sort during the
  phase.
- For each organism in sorted order: re-read current body; candidate
  `Body{body.x, body.y + 1, 3, 3}`; test
  `World::can_place_body(candidate, self)` against live World occupancy
  (including bodies already moved this phase); if allowed call
  `World::move_body(self, body.x, body.y + 1)` (exact one-cell fall, which keeps
  its existing `World::stabilize()` interaction), else leave the body unchanged.
- At most one cell per organism per tick; no sliding, rotation, partial
  movement, velocity/acceleration, floating point, RNG or wall-clock.
- No overlap; vertical chains and simultaneous falls are deterministic by the
  lower-body-first order.

### Collision and supported semantics

- Blocking candidate placement: Soil, another Body, Item, Plant overlay, and
  World bounds. Gravity never deletes, moves or consumes any object.
- `supported` sensor formula is unchanged:
  `is_solid(bx, by+3) && is_solid(bx+1, by+3) && is_solid(bx+2, by+3)`,
  where `is_solid` counts Soil and OOB only. Partial Soil support, bodies,
  Items and Plants can physically block a fall while leaving `supported=0`.
- Schema 3 and the 80 sensor channels are unchanged.

### Soil stabilization interaction

`World::move_body` is used unchanged, so every successful fall runs the existing
`World::stabilize()`. Falling bodies free cells, Soil can settle during
stabilization, and the next organism in the Gravity order is checked against the
updated live World occupancy. No extra batch stabilization or bypass was added.

### Diagnostics and Viewer

- Existing `ActionExecutionDiagnostics` fields (`moved`, `command`, `ate`,
  `picked`, `dropped`, `rested`) and Core Command/Result and Neural Intent keep
  their original semantics: they describe the neural/action command pipeline,
  not gravity.
- Added minimal non-serialized read-only `GravityExecutionDiagnostics { valid,
  fell }` and `Simulation::last_gravity_diagnostics(OrganismId)` (cleared at
  tick start; valid for living Active organisms that participated in Gravity;
  not serialized, not in any hash, no persistent falling state).
- `SimulationRunner::gravity_diagnostics()` forwards the Core result read-only.
  Viewer now shows the factual Core coordinates plus separate
  `Command moved: yes/no`, `Gravity: fell 1 cell / no fall / N/A`, and total
  `Position changed` (command Move or Gravity fall). This avoids the previous
  misleading `Position changed` value when only Gravity moves a body.
- Viewer rendering still reads body/World coordinates directly from Core; no
  visual offset or coordinate correction was added.

## 3. Snapshot / state hash compatibility

- No Snapshot v3 binary layout, section ID/size, restore semantics or
  `state_hash_v3` algorithm changes.
- No velocity, acceleration or falling state was added; body position is
  already serialized and hashed through the existing World/organism state.
- `last_gravity_diagnostics` is non-serialized and excluded from hashes.
- New test restores a full Snapshot v3 after two Gravity ticks and verifies the
  next Gravity phase produces identical positions and hashes in source and
  restored sessions.

## 4. Tests

### New mandatory Core tests (19 new tests; 784 -> 803 total)

`tests/test_simulation.cpp` (18 tests covering F1 scenarios):

1. `gravity_stands_on_soil_and_is_blocked` — standings on Soil, no fall,
   `valid=true/fell=false`, hash advances.
2. `gravity_hangs_over_void_and_falls_one_cell_per_tick` — void fall one cell
   per tick, `fell=true`, repeated multi-tick descent.
3. `gravity_loses_support_after_horizontal_move` — Move E off platform; partial
   Soil blocks Gravity while `supported=0`; once fully clear, falls same tick;
   Action moved and Gravity fell both recorded separately.
4. `gravity_falls_onto_soil` — multi-cell fall stops on Soil top (`y=9`),
   `supported=1`, `fell=false` on landing tick.
5. `gravity_stops_at_bottom_world_boundary` — stops at `y=61` in 64-high world;
   OOB bottom blocked; `supported=1` via OOB `is_solid`.
6. `gravity_falls_next_to_vertical_wall` — falls beside solid wall without x
   shift; wall unchanged.
7. `gravity_organism_above_another_organism` — two empty-world bodies both
   fall preserving gap; lower on Soil stays, upper blocked by lower body and
   reports `supported=0`.
8. `gravity_two_organisms_fall_same_tick` — two bodies at equal y both fall.
9. `gravity_vertical_chain_falls_and_blocked_chain_stays` — 3-body chain in air
   all fall; chain resting on Soil stays with upper `supported=0`.
10. `gravity_falls_after_eat_removes_item_obstacle` — Food at probe consumed by
    Eat removes obstacle, Gravity falls same tick; Action `moved=0/ate=1`;
    remaining quantity-2 Food still physically blocks.
11. `gravity_falls_after_plant_segment_disappears` — Eat exhausts a stem; Flora
    Update removes zero-tissue segment and stemless plant/clears overlay;
    Gravity falls; plant registry lifecycle and overlay valid.
12. `gravity_dead_at_start_is_skipped` — dead-at-start body skipped and does
    not fall; blocking body's `valid=false`; living body blocked until dead body
    Removal, then falls next tick.
13. `gravity_organism_dying_in_physiology_can_fall_before_removal` — living
    organism falls before Physiology death/Removal; Gravity diagnostic records
    `fell=true`; body slots freed.
14. `gravity_deterministic_replay` — identical sessions produce equal hashes
    and positions over multiple ticks.
15. `gravity_interaction_then_gravity_with_soil_stabilization` — Eat removes
    Food supporting Soil; Interaction stabilization drops Soil to bottom, then
    Gravity lowers body.
16. `gravity_soil_stabilization_precedes_next_organism_check` — lower body falls
    and stabilization moves Soil into its old top row; upper organism is then
    checked against updated live occupancy; final coordinates/soil/overlap
    verified.
17. `gravity_does_not_override_action_diagnostics` — blocked Move N still
    reports `moved=false` / Core command N while Gravity moves body down and
    reports separate `fell=true`.
18. `gravity_does_not_change_energy_or_fatigue` — supported and falling bodies
    have identical energy/fatigue/health/age after idle tick; only positions and
    Gravity diagnostics differ.

`tests/test_simulation_session.cpp` (1 test):

19. `gravity_snapshot_restore_mid_fall_continues_deterministically` — full
    Snapshot v3 at mid-fall (`y=6`), restored hashes/positions equal, next tick
    Gravity moves both source and restored to `y=7`, hashes and Gravity
    diagnostics match.

### Updated existing tests (genuine new-physics expectation changes only)

- `tests/test_carry.cpp`: pickup/drop/death carried-item tests now compute probe
  coordinates from actual falling body / updated gravity-shifted drop cells;
  death drop footprint asserts gravity-shifted row.
- `tests/test_decay_rest.cpp`: pickup/drop ground cell updated; Rest and
  decay-sensor tests add stable Soil columns under the organism to isolate the
  unrelated mechanic from gravity.
- `tests/test_snapshot_v3_behavioral.cpp`: `build_action_session` adds stable
  Soil support under the fixed custom-network organism so behavioral/plant Eat
  continuation isolates the network, not gravity.
- `tests/test_simulation.cpp`: `simulation_action_diagnostics_record_command_and_outcome`
  uses stable Soil columns so its command/result assertions isolate action
  phases from gravity.
- `tests/test_simulation_session.cpp`: explicit-controller bounds test expects
  settling on the cave floor (`cave.y + cave.height - 3`); normal neural tick
  test expects +1 y from Gravity while x stays unchanged.
- `tests/test_tick.cpp`: all-eight-directions expected y adds Gravity drop;
  blocked Move test expects Gravity drop; conflict-order test expects final
  post-Gravity coordinates.
- `desktop/tests/test_sim_runner.cpp`: `test_demo_movement_moves_organisms`
  tracks successful Move diagnostics across 200 ticks (a floor Move can return
  to the same coordinate in the same tick via Gravity, so final-position-only
  counting is insufficient); new
  `test_gravity_diagnostics_are_separate_from_action_diagnostics` checks
  pre-tick invalid and post-tick Core-matching validity/separate Action result.
- `desktop/src/desktop_main.cpp` capture-sensors harness now selects a probe
  with a deterministic feasible edible-plant anchor after the binding tick; this
  is capture-harness setup only, not simulation physics.

### Verification results

| Check | Result |
|---|---|
| GCC Core (`build/linux-native`, `nw_tests`) | **803 passed** |
| GCC CTest (`build/linux-native`) | **2/2 passed** |
| Clang Core (`build-clang`, `nw_tests`) | **803 passed** |
| Clang CTest (`build-clang`) | **2/2 passed** |
| ASan/UBSan Core (`build-san`, `nw_tests`) | **803 passed** |
| ASan/UBSan CTest (`build-san`) | **2/2 passed** |
| Linux Desktop build (`linux-native-desktop-deps`) | **OK** (`neuralworld_desktop`, `nw_desktop_runner_tests`, `neuralworld_smoke`, `nw_tests`) |
| Linux Desktop CTest (`linux-native-desktop-deps`) | **3/3 passed** (runner, unit, smoke) |
| Linux Viewer captures | `--capture` and `--capture-sensors` run OK under `SDL_VIDEODRIVER=offscreen` |
| MinGW Core (`windows-x64-mingw-core`) | `nw_tests.exe` build OK |
| MinGW Desktop (`windows-x64-mingw-desktop-deps`) | `neuralworld_desktop.exe`, `nw_desktop_runner_tests.exe`, `neuralworld_smoke.exe` build OK |
| MinGW package | `package-windows` published `dist/windows-x64` |
| Windows runtime | **Not run in this environment; acceptance not claimed** |

Published `dist/windows-x64/` contains `NeuralWorld.exe` (SHA-256
`e5bc1ac0a0d8163159193e668e337af4c0d17aaf26d1342a80f837d4ea24adcc`),
`SDL3.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll`,
and updated `manifest.json`.

## 5. D2 scene verification and Viewer captures

Real Linux SDL offscreen Viewer captures are in `captures/` (not synthetic
images; framebuffer output from the built Desktop executable showing Core
state). They were produced with:

```sh
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
  build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture evidence/stage-06/phase-6.2-f2/captures
```

- `01_initial_world.bmp` — D2 384x224 scene at tick 0 before any Gravity tick
  (`state_hash=96821F0E2DEFB093`); all 8 organisms initially on supported Soil
  platforms/floor (`supported=1` for all 8).
- `02_organisms_moving.bmp` — after 22 deterministic demo ticks including real
  Gravity (`state_hash=99C005EBA0284169`), scene/terrain from Core.
- `03_selected_organism.bmp` — selected living organism on Soil with the
  updated Viewer diagnostics panel showing separate `Command moved`, `Gravity`
  and factual `Position changed` (same tick 22 / hash).
- `04_world_changed.bmp` — after 45 Gravity-enabled ticks
  (`state_hash=60870FECE731A2DE`); multiple upper organisms have moved/fallen
  (probe at tick 45: org positions `[180,116] [186,116] [192,116] [198,116]
  [185,108] [187,111] [189,108] [201,108]`, several `supported=0`).
- `05_movement_off.bmp` — production `NeuralController` active at tick 67
  (`demo_move=0`, `state_hash=B3FF4DF14D555EF9`, capture log
  `changed_bodies=1 bound_networks=8 food=7 units=35`), showing real post-fall
  Core positions after Gravity with the production neural path.

Probe over the D2 demo sequence to tick 67 confirmed: all 8 organisms start
supported, 181 Gravity `fell` events occurred across organisms/ticks, bodies
stayed non-overlapping in valid Empty cells, all 8 bodies remained present, and
no body/terrain overlap occurred. Viewer renders the same Core body coordinates;
no visual coordinate adjustment exists.

## 6. Known limitations / risks

1. Windows runtime manual test was not executed in this environment; only
   MinGW cross-build and package publishing were verified. Owner Windows
   Runtime review remains required.
2. `supported` intentionally remains Soil/OOB-only, while physical fall
   blocking includes any Body/Item/Plant/partial Soil; an organism can report
   `supported=0` while physically stopped by such an obstacle.
3. Gravity uses existing `World::move_body` per falling organism (which runs
   existing stabilization each call); no batch stabilization optimization was
   added, consistent with the frozen scope.
4. A floor Demo Wander Move can be returned to the same coordinate by Gravity
   in the same tick (Action `moved=true`, Gravity `fell=true`, net position
   unchanged). This is real physics, not a Viewer or test workaround.
5. `last_gravity_diagnostics` is transient read-only state for the last tick;
   it is not serialized and not persisted across Snapshot restore. Queries for
   organisms skipped because they were dead at tick start return `valid=false`;
   old removed ids cannot collide with a later slot generation.
6. D2 static cave/platform geometry remains the previously documented fixture
   (including ceiling shafts from Soil columns); F2 did not alter scene
   construction or neural/sensor/schema behavior.
