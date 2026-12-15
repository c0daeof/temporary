# Stage 06.2-C — Desktop Neural Integration

Status: implemented in the working tree (not committed). Core neural pipeline
(factory ID 0 weights/topology, schema 3, `decode_action`, tick phase order,
Snapshot v3, `state_hash_v3`) was **not changed**. This stage adds only:

- Core read-only last-action execution diagnostics;
- Desktop production-default integration of the existing internal
  `NeuralController`;
- explicit Demo Wander test mode;
- Viewer Neural Intent + Core command/result diagnostics;
- Desktop tests and capture/evidence updates.

## 1. Production default behavior

- `SimulationRunner::demo_movement_enabled_` now defaults to **false**.
- Normal ticks call the internal session controller path:
  `SimulationSession::tick()` → `gather_sensors` → `NeuralController::decide`
  → `Network::evaluate` (factory ID 0, schema 3, 80/14, 94 neurons,
  50 synapses) → `decode_action` → Core Move/Interaction.
- `WanderController` is not used in the default production path.
- No automatic fallback to `WanderController` exists on neural failure.
- After a neural-path tick, the runner verifies that every living organism has
  a bound network. If any living organism remains unbound, the tick fails with
  an explicit error:
  `simulation step failed: neural controller binding failed for organism
  <slot>/<generation>`.
  The runner stops and keeps production mode; Demo Wander is not enabled.
- Creation failures remain explicit through the existing error path
  (`failed to create simulation: ...`) and do not enable Demo Wander.

### Demo scene adjustment for visible neural behavior

The previous 256×128 demo cave was 16×8 with organisms spawned at its top; all
8 demo organisms had `supported = 0`, so the approved production network could
only emit `Move None` (or initial Eat at a probe), not visible movement. The
Desktop demo scene therefore uses (Desktop-only, Core rules unchanged):

- world `512 × 48` with a `32 × 3` start cave; the 8 organisms spawn on the
  cave floor with `supported = 1`;
- Demo food placement keeps a small number of Food items on the cave middle
  row (first probe cell left empty for initial movement) and places remaining
  Food/Material deterministically outside the cave;
- result in the default production scene: organisms genuinely Move/Eat via the
  production NeuralController (verified in Desktop tests and by probe runs).

This changes the Desktop demo scene layout and the default demo Snapshot v3
measure size (`165552 + 512*48 = 190128` bytes), not the Snapshot format,
section layouts, restore contract, or hash algorithm.

## 2. Demo / test mode

- `SimulationRunner::set_demo_movement_enabled(true)` explicitly enables Demo
  Wander (`WanderController`) for ordinary Move decisions.
- Manual one-shot test commands (`queue_manual_command`) are available only in
  Demo Wander mode while paused.
- Demo Wander never binds/advances the internal `NeuralController`; its network
  remains unbound (or unchanged if a previous neural tick bound it).
- Turning Demo Wander off returns to the production internal `NeuralController`
  on the next tick; there is no hidden mode switch.
- Viewer labels the mode explicitly: `NeuralController (production)` or
  `Demo Wander (test mode)`.
- Existing desktop capture modes that use manual test actions explicitly enable
  Demo Wander (physiology, carry, eat, and the general demo capture sequence).
  `--capture-sensors` explicitly disables Demo Wander and now re-resolves its
  probe cell after the neural binding tick (the production network can move the
  actor on that tick).

## 3. Viewer diagnostics

The selected-organism panel contains a compact
`NEURAL / CORE ACTION DIAGNOSTICS` section (existing engineering style):

1. **Controller mode**
   - `Controller: NeuralController (production)`
   - `Controller: Demo Wander (test mode)`
2. **Neural Intent** (network decision; from persistent output neurons of the
   bound network, read-only, no network re-evaluation):
   - `Neural Intent: action=<Move|Eat|Pickup|Drop|Rest> dir=<...>`
   - raw 14 outputs: `N, NE, E, SE, S, SW, W, NW, None, Move, Eat, Pickup,
     Drop, Rest`
   - shows `Neural Intent: N/A (Demo Wander active)` in demo mode, or
     `Neural Intent: N/A (no neural tick yet)` before the first production
     neural tick / after reset / after mode switch until the next neural tick.
3. **Core ActionCommand** (actual processed command from Core):
   - `Core Command: action=<ActionKind> dir=<MoveDir>`
4. **Core Result** (actual outcome, distinct from Neural Intent/command):
   - Move: `Move succeeded`, `Move blocked / not moved`, or
     `no-op (no direction)`;
   - Eat: `Eat succeeded` or `Eat no-op (no target or consumed)`;
   - Pickup: `Pickup succeeded` / `Pickup no-op`;
   - Drop: `Drop succeeded` / `Drop no-op`;
   - Rest: `Rest succeeded` / `Rest no-op (fatigue 0)`.
5. **Position changed**: `yes` / `no` (based on actual Core `moved` flag).

Therefore Neural Intent `Eat N` is not treated as success unless Core reports
`ate = true`; blocked Move/no-op Eat/no-op Rest show explicit failure/no-op
results. Before any tick, after reset and when data is unavailable, the panel
shows honest `N/A` values. Per-organism diagnostics are keyed by exact
`OrganismId`, so selecting another organism shows that organism's own last-tick
command/result; stale neural intent is suppressed across demo/manual ticks and
mode switches until the next production neural tick.

### Core read-only diagnostic seam

Added in `core/include/neuralworld/simulation.h` /
`core/src/simulation.cpp`:

```cpp
struct ActionExecutionDiagnostics {
    bool valid = false;
    ActionCommand command{};
    bool moved = false;
    bool ate = false;
    bool picked = false;
    bool dropped = false;
    bool rested = false;
};

ActionExecutionDiagnostics last_action_diagnostics(OrganismId id) const noexcept;
```

- Fixed capacity (`std::array<..., kMaxOrganisms>`), no heap allocation.
- Filled from the already-existing local tick command/result arrays after a
  successful tick; cleared at tick start (failed/uninitialized ticks invalid).
- Not serialized, not part of `state_hash`, Snapshot v3, or restore; restored
  sessions start with no last-tick diagnostics until their next completed tick.
- Reset (`Simulation::create`) clears them naturally.
- No changes to `Simulation::tick` phase order, mechanics, sensors, network,
  `decode_action`, Snapshot, or hash.

`SimulationRunner` adds read-only helpers:

- `NeuralIntentDiagnostics neural_intent(OrganismId) const` — reads persistent
  output `output_q8_8` values from the bound network and calls existing
  `decode_action`; never evaluates a network. Available only when the last
  tick used the internal `NeuralController`.
- `ActionExecutionDiagnostics action_diagnostics(OrganismId) const` — delegates
  to `Simulation::last_action_diagnostics`.

## 4. Tests

Core tests (`tests/test_simulation.cpp`) add
`simulation_action_diagnostics_record_command_and_outcome` covering:

- invalid before first tick / on wrong generation / invalid slot;
- Move success (`moved = true`) and blocked Move (`moved = false`);
- Eat success and Eat no-op;
- Rest success and zero-fatigue Rest no-op;
- Pickup success/no-op and Drop success/no-op;
- failed tick invalidates diagnostics.

Desktop tests (`desktop/tests/test_sim_runner.cpp`) updated/added:

- production default is NeuralController (network bound, 94 neurons/50
  synapses, intent matches Core command);
- Demo Wander moves organisms only when explicitly enabled;
- Demo Wander does not bind NeuralController and exposes no neural intent;
- disabling Demo Wander returns to NeuralController with fresh intent;
- injected binding failure is reported explicitly, does not enable Demo Wander,
  and does not move the organism via a Wander fallback;
- diagnostics reflect actual Core ActionCommand;
- Neural Intent and execution result are not mixed;
- Eat no-op, blocked Move and zero-fatigue Rest are not reported as success;
- diagnostics reset on reset, are per-organism on selection changes, and
  suppress stale neural intent across demo/manual ticks;
- manual tests explicitly enable Demo Wander;
- snapshot diagnostics expectation updated only for the new Desktop demo world
  dimensions (format/size formula unchanged).

Test/build results:

| Check | Result |
|---|---|
| GCC Core (`build/tests/nw_tests`) | **779 tests passed** |
| GCC CTest (`build`) | **2/2 passed** (unit_tests + smoke_reproducibility) |
| Clang Core (`build-clang/tests/nw_tests`) | **779 tests passed** |
| ASan/UBSan Core (`build-san/tests/nw_tests`) | **779 tests passed** |
| Linux Desktop build (`build/linux-native-desktop-deps`) | **OK** (`neuralworld_desktop`, `neuralworld_smoke`, `nw_tests`, runner tests) |
| Desktop CTest | **3/3 passed** (desktop_runner_tests, unit_tests, smoke_reproducibility) |
| Linux Viewer captures | `--capture`, `--capture-sensors`, `--capture-eat` run OK under `SDL_VIDEODRIVER=offscreen` |
| MinGW Core build (`windows-x64-mingw-core`) | **`nw_tests.exe` built** |
| MinGW Desktop build (`windows-x64-mingw-desktop-deps`) | **`neuralworld_desktop.exe`, `nw_desktop_runner_tests.exe` built** |
| MinGW package | **`package-windows` published `dist/windows-x64`** |
| Windows runtime / Windows Viewer acceptance | **Not run** (no Wine/Windows host in this environment); owner manual check pending |

Fixed-capacity/heap/FP/Core-dependency checks: new Core diagnostics are fixed
arrays, no heap/FP/new OS/Desktop dependency; Core hot path remains
deterministic; exact Snapshot sizes/restore/hash tests pass unchanged except
the Desktop demo-world measure expectation noted above.

## 5. Screenshots (Linux SDL offscreen capture; not Windows)

Real Viewer captures from the built Linux Desktop executable with
`SDL_VIDEODRIVER=offscreen` (no synthetic images):

- `01_neural_intent_and_core_result.bmp` — `--capture-sensors` first frame
  after the default production NeuralController tick (`tick=1`,
  `demo_move=0`), selected organism panel showing Controller=NeuralController
  (production), Neural Intent, raw neuron outputs, Core Command and Core
  Result/Position changed.
- `02_demo_manual_eat_core_result.bmp` — `--capture-eat` frame after real
  Core Plant Eat through the manual Demo Wander test control; shows actual
  Core Eat result/attempt counter (Demo Wander mode, Neural Intent N/A).
  
These are Linux captures for diagnostics verification; they are not claimed as
Windows runtime screenshots. Windows Viewer manual acceptance is still
required from the owner.

## 6. Known limitations / owner notes

1. **Demo world size changed** from 256×128 to 512×48 (32×3 cave) to put all 8
   organisms on supported ground and make production neural Move/Eat/obstacle
   reactions observable immediately. Core world generation rules and Snapshot
   format are unchanged, but Desktop demo scene geometry/hash/measure size
   changed; the initial demo simulation hash is now `8D7274104106CB3B`.
   Owner should confirm this demo-scene adjustment.
2. Default Desktop demo food placement is curated to put Food on the cave
   middle row and other Food/Material outside the cave so movement is not
   blocked and neural Eat is visible. Total demo food/material counts remain
   12/6.
3. Core diagnostics are non-serialized; after Snapshot full restore or reset
   they are `N/A` until the next completed tick. This is intentional read-only
   diagnosis, not simulation state.
4. Demo Wander mode always shows Neural Intent `N/A` (even if an earlier neural
   tick left a bound network); after switching back to neural, intent becomes
   available only after the next neural tick (prevents stale display).
5. Binding failure is detected from unbound living organisms after a neural
   tick. Evaluation failures that leave the slot bound are not separately
   surfaced; the production schema-3 network is validated and does not produce
   such errors in normal operation.
6. Viewer diagnostics display stored persistent output values (`output_q8_8`)
   and decode them with existing `decode_action`; no network re-evaluation is
   performed. No extra Core diagnostic fields were added for neural outputs.
7. Linux screenshots are headless/offscreen captures; Windows Viewer manual
   acceptance remains owner work. No fake Windows runtime claims are made.
8. Existing `docs/architecture/DESKTOP_WORLD_VIEWER.md` still describes the
   pre-06.2-C baseline (temporary source default / synapse-less default
   network); it was not modified in this stage (evidence report only).
