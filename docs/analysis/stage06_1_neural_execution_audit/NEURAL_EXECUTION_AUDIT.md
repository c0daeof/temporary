# Stage 06.1 — Neural Execution Audit

Status: **AUDIT / RESEARCH ONLY — no implementation.**
Baseline: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40` (`Stage 05-B: complete flora and
snapshot v3`). Roadmap-revision documents from the preceding task were preserved
(uncommitted). No production code, tests, public headers, binary layouts,
Snapshot v3, hash or build configuration was modified.

## 1. Confirmed production execution path

Verified in the current sources (not from comments alone):

| Stage | Symbol / file | Behavior |
|---|---|---|
| Tick entry | `Simulation::tick(Controller&)`, `core/src/simulation.cpp:1350` | Preflight, Environment derivation, Sense, Decide, validation, Move, Interaction, Food Decay, Flora update, Physiology, Death/Removal, tick_count++. |
| Session entry | `SimulationSession::tick()`, `core/src/simulation_session.cpp:95` | Calls `simulation_.tick(controller_)` (persistent `NeuralController`). `tick(Controller&)` at `:102` uses an injected controller and does not touch the internal controller state/hash. |
| Sense | `gather_sensors(Simulation, ...)`, `core/src/simulation.cpp:1413` → `core/src/sensors.cpp:132` | All living organisms sensed before any `decide`; fixed `Sensors` → `NeuralInputs` via `encode_sensors` (`core/src/neural_io.cpp:42`). |
| Decide | `controller.decide(sensors[i], slot.organism)`, `core/src/simulation.cpp:1425` | Called in ascending organism slot order for every living Active organism. |
| Neural decide | `NeuralController::decide`, `core/src/neural_controller.cpp:156` | Lazy bind/build/validate per organism slot; existing Bound slots evaluate; failures leave Failed/no-op. |
| Evaluate | `NeuralController::evaluate` `core/src/neural_controller.cpp:145` → `Network::evaluate` `core/src/neural_network.cpp:387` | Q8.8 integer evaluation; then `decode_action` `core/src/neural_io.cpp:127`. |
| Validation | `Simulation::tick`, `core/src/simulation.cpp:1435-1446` | Validates ActionKind and MoveDir for every decision before any mutation. |
| Move | `Simulation::move_phase`, `core/src/simulation.cpp:980`, called at `:1448` | Applies only `ActionKind::Move`; sets `Organism::intent`; validates body placement/collision; real World body move. |
| Interaction | `Simulation::tick`, `core/src/simulation.cpp:1453+` | Eat/Pickup/Drop/Rest in ascending slot order; Eat uses `commands[i].move` as probe direction, not movement; real Item/Plant mechanics. |
| Physiology/Flora | `core/src/simulation.cpp:1739-1797` | `update_flora` then `advance_physiology`; action costs, death; tick_count++. |

A production neural decision therefore already reaches World/Organism through the
normal pipeline **if the bound network emits non-zero outputs**. The missing
piece is the network behavior itself, not a missing tick wiring (see §3–§5).

## 2. Sensor acquisition

Source: `core/include/neuralworld/sensors.h`, `core/src/sensors.cpp`,
`core/src/neural_io.cpp:42-125`.

- 8 probe directions in fixed order (`kSensorDirections`): N, NE, E, SE, S, SW,
  W, NW.
- Probe cell = body center `(body.x+1, body.y+1) + 2 * direction`.
- Terrain: `-1` OOB, `0` Empty, `1` Soil (`World::cell` only Soil vs Empty;
  plant/body/item presence is separate).
- Body: 3×3 required; `supported = 1` iff the three cells below
  `(x, y+3), (x+1, y+3), (x+2, y+3)` are solid (`is_solid`: Soil or OOB).
- Items: ground item at probe; `item_present`, `item_is_food`,
  `item_freshness = (freshness*255+500)/1000` clamped 0..255.
- Plant sensors: only the `gather_sensors(Simulation, ...)` overload fills
  `plant_present` (live segment at probe, including Root) and `plant_edible`
  (non-Root, tissue > 0, `available = min(biomass, tissue) > 0`,
  `round(available*255 / species.max_segment_tissue_milli)` clamped 0..255).
  The World-only overload leaves both zero.
- `Sensors` also carries `body_x`, `body_y`, `age_ticks`, `alive`; these are **not
  encoded** into schema-3 inputs. `last_intent`, energy/health/fatigue ratios,
  carried mass/capacity, carried item count are encoded.

Schema-3 input encoding (`NeuralInputs` has 80 channels; `neural_io.cpp:42`):

| Channel(s) | Meaning | Value |
|---|---|---|
| 0..7 | terrain OOB (per direction N..NW) | 256 if OOB else 0 |
| 8..15 | terrain Soil (per direction) | 256 if Soil else 0 |
| 16..23 | neighbour body | 256 or 0 |
| 24 | supported | 256 or 0 |
| 25..33 | last_intent one-hot (None, N, NE, E, SE, S, SW, W, NW) | 256 or 0 |
| 34..38 | energy, health, fatigue, carried mass / max carry mass, carried items / 4 | Q8.8 ratio 0..256 (`ratio_q8_8`) |
| 39 | unused | 0 |
| 40..47 | item_present | 256 or 0 |
| 48..55 | item_is_food | 256 or 0 |
| 56..63 | item_freshness | `round(0..255 * 256 / 255)` Q8.8 |
| 64..71 | plant_present | 256 or 0 |
| 72..79 | plant_edible | `round(0..255 * 256 / 255)` Q8.8 |

`Network::evaluate` rejects any input outside `[-256, 256]`; `encode_sensors`
always produces `0..256` or `-?` no negative values (only 0/256 and ratios).

## 3. Network execution

Source: `core/include/neuralworld/neural_network.h`,
`core/src/neural_network.cpp`.

- Capacity: `kMaxNeuronsPerNetwork = 128`, `kMaxSynapsesPerNetwork = 192`;
  schema channels 1→40/9, 2→64/14, 3→80/14. `NeuralOutputs` has 14 channels.
- Fixed arrays; no heap allocation in `evaluate`; `accum[128]` and
  `next_output[128]` are stack locals (~768 B) plus `NeuralInputs` (160 B) and
  `NeuralOutputs` (28 B).
- `evaluate` order:
  1. Validate all 80 input values in `[-256, 256]`.
  2. Initialize `accum[slot] = bias_q8_8` for every active non-Input neuron.
  3. Walk synapses in ascending slot order (skip inactive/disabled). Resolve
     from/to active neurons; reject Input target; source value is current
     `inputs.values[channel]` for Input neurons, otherwise the source neuron's
     **persistent `output_q8_8` from the previous evaluation** (not the current
     `next_output`). Accumulate with `q8_mul` and saturating `q8_add_sat`
     (clamp ±1,048,576).
  4. For each active non-Input neuron: `next_output = activate(activation,
     clamp_accum(accum))`. `Identity` clamps to `[-256, 256]`; `Relu` to
     `[0, 256]`; `TanhApprox`/`SigmoidApprox` return 0 (and are rejected by
     `validate`).
  5. Validate output neuron channels `< 14`, then commit `output_q8_8` for all
     active non-Input neurons and fill `NeuralOutputs` from Output neurons.
- Key semantic consequence: hidden→output (and any non-input→non-input) paths
  use the **previous evaluation's** neuron outputs, so a multi-layer network has
  a one-evaluation delay; direct input→output synapses act in the same
  evaluation. `output_q8_8` is persistent controller state (serialized/hashed).
- Arithmetic: Q8.8 with `kMaxWeightQ8_8 = 1024`, `kMaxBiasQ8_8 = 1024`,
  `q8_mul` rounds symmetric (`(product ± 128)/256`), saturation at ±1,048,576
  accumulator and ±256 activation output. Integer-only; deterministic; no FP,
  RNG, time or address dependence.
- Validation (`Network::validate`, `neural_network.cpp:510`): schema pair
  (1,1)/(2,2)/(3,3), capacities, active neuron/synapse IDs match slots and
  generation != 0, kinds/activations/channels/flags, no duplicate input/output
  channels, bias/weight ranges, synapse endpoints resolve, Input has no incoming
  synapse, flags bit0-only/reserved=0, no duplicate `(from,to)`, active counts
  match.
- Performance cost per active organism per tick: scan 128 neurons + 192 synapses
  + 128 commitments/output channel validation ≈ 448 slot iterations, no
  allocation. At 32 organisms ≈ 14,336 slot iterations/tick worst case. MCU
  timing/RAM is not measured in Stage 06.1 (Stage 11 scope).

## 4. Action decoding

Source: `core/src/neural_io.cpp:127-164`.

- Movement channels 0..8: N, NE, E, SE, S, SW, W, NW, None.
  Selects the unique positive maximum among 0..8; `best > 0`, `best_count == 1`,
  and `best_channel != 8`. Ties at the maximum, all values ≤ 0, or channel 8
  mean `move = None`.
- Action channels 9..13: 9→Move (0), 10→Eat (1), 11→Pickup (2), 12→Drop (3),
  13→Rest (4). Selects the unique positive maximum among 9..13; otherwise
  `ActionCommand.action` remains the default `ActionKind::Move`.
- Consequences:
  - There is no explicit "no action" encoding other than movement `None` +
    default Move (a no-op).
  - `decode_action` chooses movement direction and action kind **independently**;
    a network can emit `{move=E, action=Eat}`.
  - In `Simulation::tick`, `move_phase` moves only when `action == Move`.
    Interaction Eat/Pickup/Drop uses `commands[i].move` as the probe direction
    while the body stays put (`tx/ty = body center + 2*dir`). `Eat` with
    `move=E` therefore eats east without moving; `Eat` with `move=None` has no
    probe target (Plant Eat requires `has_direction`; Item Eat requires
    direction).
  - If movement channel is `E` and action channel is `Move`, the organism moves
    east. Rest has no direction requirement and is a no-op when fatigue is 0.
- Decode tie-breaking is fixed; Stage 06 topology/weights must produce unique
  positive maxima for the intended action. No external rule contributes.

## 5. Controller integration

Source: `core/include/neuralworld/neural_controller.h`,
`core/src/neural_controller.cpp`, `core/src/neural_factory.cpp`,
`core/src/simulation_session.cpp`.

- `NeuralController` holds `NetworkFactory factory_` and 32 `NetworkSlot`s
  (Empty/Bound/Failed), each with a `Network` + `OrganismId`.
- `decide`:
  - Rejects invalid/zero-generation/dead organism with no-op.
  - If slot is Bound with matching organism id: checks
    `supported_runtime_network` (schema 2/2 or 3/3); if unsupported, clears
    network and marks Failed; otherwise evaluates.
  - If slot is Failed with matching organism: no-op (no rebuild).
  - Otherwise (Empty or different organism/generation): clears network, sets
    organism id, state Failed, builds via `factory_.build(NetworkBuildContext{
    factory_.seed, self.id})`; if build/validate/supported fails, clears and
    stays Failed (no-op); else sets Bound and evaluates.
- Binding is lazy on the first `decide` for an organism, not at spawn/create.
- `SimulationSession::create` restricts `factory.build` to
  `build_default_network` or `build_default_network_schema2` (any other factory
  → `InvalidArgument` "simulation session v1 supports only default factory").
  `NeuralController::network(organism)` is read-only and only returns a network
  for a Bound slot with the exact id; there is no public mutable controller API.
- Factory:
  - `build_default_network` → schema 3, 80 Input + 14 Output = 94 neurons,
    **0 synapses**; neutral outputs for any input.
  - `build_default_network_schema2` → schema 2, 64 Input + 14 Output = 78
    neurons, **0 synapses** (historical v2 compatibility).
  - `build_default_network_for_schema` (`neural_factory.cpp:8-41`) calls
    `out.clear(); set_schema_versions(...)`, adds only Input and Output neurons
    via `add_neuron`, validates; it never calls `add_synapse`. `Network`
    factory is deterministic and currently ignores `context.seed` and
    `context.organism`.
- Why the default network has no synapses: this is the implemented neutral
  baseline. `STAGE_03_DESIGN.md:876` records "Initial weights (resolved Stage
  03.4): zero weights/no synapses; neutral baseline, not a hidden script";
  `STAGE_05_DESIGN.md:61-85` states `build_default_network()` creates only
  Input/Output neurons without synapses and that mutation/crossover/topology
  evolution are not implemented. The 34 spare hidden slots are technical
  capacity only.
- Current default production result: every Output neuron has bias 0 and no
  incoming synapses → all outputs 0 → `decode_action` returns `move=None`,
  `action=Move` → `Simulation::tick` performs no Move/Interaction. There is a
  working neural pipeline but **no neural behavior** to observe.

## 6. Desktop integration

Source: `desktop/src/sim_runner.h/.cpp`, `desktop/src/wander_controller.h/.cpp`,
`desktop/src/desktop_main.cpp`.

- `SimulationRunner` has `WanderController wander_controller_` and
  `demo_movement_enabled_ = true` by default (`sim_runner.h:128,133`).
- `SimulationRunner::next_tick()` (`sim_runner.cpp:387-397`):
  1. if a manual command is pending while paused → `session_.tick(
     ManualOverrideController(wander_controller_, target, command))`; the
     override returns the command only for the target organism and falls back to
     `WanderController` for others;
  2. else if `demo_movement_enabled_` → `session_.tick(wander_controller_)`;
  3. else → `session_.tick()` (real internal `NeuralController` path).
- `ManualOverrideController` (`sim_runner.cpp:61-80`): one-shot, paused-only,
  delivered through the real Controller → tick pipeline; rejected while running
  or when the temporary source is disabled.
- `WanderController` (`desktop/src/wander_controller.{h,cpp}`): stateless
  deterministic Desktop-only test source; always `ActionKind::Move`; direction
  chosen from `age_ticks / 8 + id.slot * 3` modulo 8, scanning sensors for
  `terrain == 0 && !neighbour_body && !item_present`, fallback to start
  direction; only Move (never Eat/Pickup/Drop/Rest); goes through Core
  validation. It is explicitly not biological behavior and not a replacement
  for `NeuralController`.
- Viewer UI:
  - Temporary Move checkbox and note: `desktop_main.cpp:860-875` ("standard
    network still has no synapses, so without the temporary source organisms
    emit no actions").
  - Read-only network graph (`draw_network_section`, `desktop_main.cpp:262-370`)
    shows schema/channels/counts/synapses and "No synapses: network emits no
    actions." when `active_synapse_count()==0`.
  - Selected organism shows `Last intent` (`desktop_main.cpp:649`) and manual
    test controls; there is **no public Core accessor for the last decoded
    `ActionCommand`** (Simulation keeps `commands` local to `tick`). Viewer
    cannot currently display the selected action selected by Core except via
    `intent` (Move only) and resulting state changes.
- Minimal path to production neural behavior: keep Demo movement/manual as an
  explicit test/manual mode, but make the default `session_.tick()` path produce
  real actions via the production schema-3 network; ensure acceptance/tests and
  Viewer default do not rely on `WanderController`. Acceptance must run with the
  temporary source off/manual not queued. Viewer must display the actual action
  selected by Core (observability decision required).

## 7. Snapshot v3 and deterministic constraints

Source: `core/src/snapshot.cpp`, `core/src/simulation.cpp`,
`core/src/neural_controller.cpp`, tests/evidence.

- Factory IDs frozen in v3: `0` = schema-3 default (`build_default_network`),
  `1` = schema-2 historical default (`build_default_network_schema2`); header
  `factory_kind` at offset 48 accepts 0/1; other → `UnsupportedFactory`
  (`validate_v3_header`, `controller_factory_kind_v3`).
- CONTROLLER section (148384 B, 32×4637) serializes every slot's state,
  organism id, active counts, revision, schema pair, all 128 neurons
  (including `output_q8_8`) and all 192 synapses; validation requires Bound
  schema 2/2 or 3/3 and `Network::validate()`. Changing the default network's
  topology/weights does **not** change the binary layout: the produced network
  is serialized verbatim, and restore uses the stored network. No Snapshot v3
  format change is required for a new schema-3 default topology/weights.
- `state_hash_v3`: combined session hash (v3, initialized, config seed,
  `SIMU`+simulation sub-hash, `NEUR`+controller sub-hash). Simulation sub-hash
  extends `Simulation::state_hash()` with Active Uniform counters, seed,
  Flora/Environment tuning, Plant slots (overlay excluded). Controller sub-hash
  includes factory kind/seed, all 32 slots and all 128/192 capacity records
  (including persistent neuron outputs). Changing the default factory's
  topology/weights changes the controller hash for **bound** slots only; the
  empty-controller known vector is unaffected because Empty slots remain
  canonical empty arrays.
- Existing vectors/evidence:
  - `tests/test_snapshot_v3_hash.cpp` known vectors: empty 16×16 session
    (controller slots empty) and bound custom action network (test-built) —
    not determined by default factory topology; should remain stable unless
    tests change.
  - Tests asserting default schema-3 factory/network shape and idle behavior
    will be affected by a production network change:
    - `tests/test_neural_factory.cpp:77-78,146-147` (94 neurons, 0 synapses);
    - `tests/test_neural_controller.cpp:259-260,422` (default bind 94/0);
    - `tests/test_simulation_session.cpp:187,739,791,826` (bound 94, no
      synapses/no movement, 0 synapses);
    - `tests/test_stage05_types.cpp:98-104` (schema3 94/0);
    - `tests/test_snapshot_v3_controller.cpp:209-210` (Bound schema3 94
      neurons, 0 synapses) and `:283-296` (uses neuron slot 94 as unused);
    - `desktop/tests/test_sim_runner.cpp:605` ("default network unexpectedly
      has synapses") and `:511-530` (disabling demo movement expects no body
      motion from NeuralController);
    - `tests/test_snapshot_v3_behavioral.cpp:147` (control with default
      network expects plant unchanged/no Eat).
    Schema-2/v2 tests (`tests/test_snapshot*.cpp`, `test_plant_eat.cpp:361`,
    `test_plant_registry.cpp:367`, v2 layout/snapshot tests) use
    `build_default_network_schema2`; keeping schema-2 factory unchanged
    preserves v2 compatibility.
- Determinism/replay: evaluation is integer Q8.8, slot-ordered, no RNG/FP/time.
  A deterministic factory (seeded by `factory.seed`/context if chosen) preserves
  replay. Snapshot v3 stores the exact controller state and factory seed/kind;
  restored Bound networks evaluate identically (tested by 1.2.4.5 behavioral
  continuation and controller round trips). `SimulationSession::tick()` uses
  internal controller; explicit `tick(Controller&)` does not mutate internal
  controller state/hash.
- Important snapshot behavior: restored sessions with old (synapse-less)
  networks remain valid and unchanged; new default topology affects only
  networks built after the change (unbound slots on first decide or reset),
  not already serialized Bound networks.

## 8. Embedded constraints

- C++17; fixed arrays for World/Items/Plants/Organisms/Network/Controller.
- No heap allocation in `Simulation::tick`, `Sense`, `decide`, `Network::evaluate`
  or `decode_action`: all working storage is fixed-size stack/objects.
  `World` cell/overlay vectors are allocated at creation (cold path), not per
  tick. Snapshot staging allocation is PC-only.
- Core (`core/`) includes no Desktop/SDL3/ImGui/OS/filesystem dependencies;
  evaluation uses only `<array>`, `<cstdint>`, etc.
- Limits: `kMaxOrganisms=32`, `kMaxBodies=64`, `kMaxItems=256`,
  `kMaxPlants=32`, `kMaxPlantSegments=8`, network 128/192. ESP32-C6 remains the
  minimum profile; RAM/timestep measurements are Stage 11 scope.
- Desktop and MCU share the same `Simulation::tick` semantics; Desktop
  `SimulationRunner` only invokes session ticks and renders read-only state.
- Adding synapses/weights within existing 128/192 capacity and schema3 channels
  does not change memory layout or introduce allocation.

## 9. Component status table

| Component | Status | Notes |
|---|---|---|
| Sensor acquisition (all sensors incl. plant) | **Implemented** | `sensors.cpp`; plant-aware overload used by `Simulation::tick`. |
| Schema-3 input encoding (80 channels) | **Implemented** | `neural_io.cpp:42-125`; includes plant channels 64..79. |
| `Network::evaluate` (Q8.8, hidden/output, recurrent previous outputs) | **Implemented** | Deterministic; no alloc; 1-eval delay for non-input sources. |
| `decode_action` (schema3 outputs, tie-breaking, Move/Eat/Pickup/Drop/Rest) | **Implemented** | Independent movement/action channel maxima; default action Move. |
| `NeuralController::decide` lazy bind/build/evaluate | **Implemented** | Session restricts factory to schema3/schema2 defaults. |
| `SimulationSession::tick()` internal controller path | **Implemented** | Console/test/Desktop when demo off. |
| Production default network behavior | **Missing** | `build_default_network` has no synapses; outputs 0; no actions. |
| Neural movement in production | **Missing** | Requires non-zero movement outputs. |
| Neural Eat in production | **Missing** | Requires non-zero action output + direction. |
| Causal behavior comparison evidence | **Missing** | Needs controlled network pair and observable trajectory/action proof. |
| Viewer neural-path visibility (actual action selected by Core) | **Partial** | Shows network structure/last intent/manual controls; no selected ActionCommand display. |
| Desktop temporary movement (`WanderController`/manual) | **Implemented (test/manual)** | Default enabled; not biological/neural behavior. |
| Snapshot v3 CONTROLLER serialization/restore | **Implemented (1.2.4.5)** | Stores full networks + persistent outputs; format frozen. |
| `state_hash_v3` with controller | **Implemented (1.2.4.5)** | Controller sub-hash includes factory kind/seed + all capacity records. |
| Determinism/replay | **Implemented foundation** | Integer/ordered; behavioral continuation tested with custom network. |
| Embedded fixed-capacity/no-heap hot path | **Implemented** | Network/controller fixed arrays; Core independent of Desktop/OS. |

## 10. Why the current production network does not demonstrate neural behavior

1. `build_default_network_for_schema` adds only Input and Output neurons
   (`neural_factory.cpp:8-41`); no synapse is added.
2. `Network::evaluate` gives each Output neuron only its bias (0) because it has
   no incoming synapses; all 14 outputs are 0.
3. `decode_action` requires a unique positive maximum; all outputs ≤ 0, so it
   returns `ActionCommand{move=None, action=Move}`.
4. `Simulation::tick` treats that as a no-op: `move_phase` does nothing for
   `move=None`; Interaction ignores `action=Move`; only basal physiology and
   flora/environment updates occur.
5. Desktop defaults to `demo_movement_enabled_ = true`, so observed movement in
   the current Viewer comes from `WanderController` (Move-only temp source),
   not from `NeuralController`; with the temporary source off, the default
   neural path produces no actions.

Thus the pipeline (Sensors → encode → evaluate → decode → tick → World) is
wired and tested component-by-component, but the default network has no
weights/topology capable of generating a decision. This is a deliberate neutral
Stage 03 baseline, not a broken tick integration.

## 11. Options for the production network

| Option | Description | Pros | Risks / compatibility |
|---|---|---|---|
| **A. Evolve schema-3 default factory (ID 0)** | Add a small deterministic synapse topology/weights to `build_default_network` (within existing 94 channel neurons and/or 34 hidden slots; ≤192 synapses). Keep `factory_kind=0`. | No Snapshot/header/format/hash-composition change; minimal code surface; production session and Desktop `session_.tick()` use it automatically; schema2/v2 factory untouched; deterministic. | Changes behavior/hashes for newly bound slots; breaks existing tests asserting 0 synapses/default no-op; hand-authored topology must be documented as neutral Stage 06 baseline, not genetics/intelligence; owner must approve exact weights/topology. |
| **B. Add a new factory identity (e.g., ID 2)** | Keep ID 0/1 neutral; introduce a new approved schema-3 production factory ID. | Preserves old default tests/hashes; explicit opt-in. | Requires owner-approved change to frozen factory identity/header mapping (currently 0/1), `SimulationSession::create` allow-list, controller hash/test/evidence updates; larger contract change. |
| **C. Config-selected preset at session create** | Select a production network preset via session config; serialize/restore consistency relies on existing controller state/header. | Could keep ID 0 neutral for old configs. | Header only stores factory_kind/seed; a preset selector not currently serialized would require format/identity decisions; risk of restore mismatch for future binds; more API/contract work. |
| **D. Deterministic seeded sparse graph in ID 0** | `build_default_network` creates a deterministic sparse input→hidden/output topology and weights from `factory.seed`/organism context (Stage 03 provisional seeded graph idea), still schema3 ≤192 synapses. | No format change; seed already serialized/header+hash; supports causal comparison by seed; aligns with Stage 03 design direction. | Changes default behavior for all binds; seeded random topology needs careful validation/interpretation to avoid "random is not behavior" concerns; tests/hashes/default no-op expectations change; need owner decision on seed semantics and reproducibility. |

**Recommendation:** Option A (evolve schema-3 default factory ID 0 with a small,
fixed, documented deterministic topology/weights) is the minimal compatible path
for the first vertical scenario; optionally parameterize only weights (not
arbitrary structure) by `factory.seed` if Stage 06.5 needs production-level
controlled variants, or keep variants test-only for causal evidence. Keep
`build_default_network_schema2` and its factory ID 1 untouched for NWS2
compatibility. Do not add a new factory ID unless the owner explicitly approves
changing the frozen identity mapping.

## 12. Recommended architecture for the first working vertical scenario

1. Keep the existing `Sensors → encode_sensors → Network::evaluate →
   decode_action → Simulation::tick` path (no second evaluation path).
2. Make production schema-3 default network non-neutral with a fixed
   deterministic topology: e.g., input channels for plant present/edible,
   item present/food, terrain/body, energy → a small hidden layer or direct
   weights → movement output channels and Eat/Pickup/Drop outputs. Start with
   direct input→output and/or one hidden layer (accounting for the one-tick
   delay for non-input sources), using only valid channels/weights and ≤192
   synapses.
3. Ensure `SimulationSession::tick()` with the internal `controller_` produces
   real Move and Eat actions; explicit `tick(Controller&)` remains available for
   tests/manual input. Keep Core independent of Desktop.
4. Keep `WanderController`/manual override as an explicitly test/manual Desktop
   tool, not production behavior; acceptance runs with demo movement off/manual
   not queued. Confirm the default demo toggle for Stage 06.
5. Preserve determinism: integer Q8.8, slot order, no FP/RNG/time; factory
   deterministic; snapshot/replay via existing CONTROLLER serialization.
6. Viewer: show actual Core movement/Eat and the selected action; expose neural
   input/output diagnostics for the selected organism. Since Core currently
   does not expose the last decoded `ActionCommand`, either add an
   owner-approved read-only diagnostic/accessor or define a deterministic
   Viewer derivation that is documented as derived (preferred: approved Core
   read-only last-action diagnostic if needed for honest display).
7. Build a controlled causal scenario (see §13) before claiming neural
   behavior.

## 13. Causal proof methodology (mandatory evidence concept)

Do not accept a test that merely observes `Network::evaluate` was called.

Proposed evidence experiment:

1. Fix one initial world/seed/config (and flora/items placement) and one
   organism registry setup.
2. Run two branches from identical state:
   - **A**: production schema-3 network (or an approved network variant).
   - **B**: the same network with exactly one controlled change (e.g., flip the
     sign/weight of one synapse, or add/remove one synapse/neuron connection;
     same schema/capacity).
3. Tick both in lockstep over N ticks with the same tick order and no external
   per-tick intervention. Record per tick: sensor inputs/encoded inputs,
   output values, decoded `ActionCommand`, body position, item/plant/energy
   changes, controller/session hashes.
4. Verify:
   - Before any divergence, states and inputs are identical;
   - At the first divergence, the only controlled difference is the network
     weight/topology, and output/decoded action differs;
   - The resulting action difference produces an observable trajectory/state
     difference (moved in different direction/blocked vs moved; Eat vs no Eat;
     different plant tissue/energy);
   - Re-running both branches reproduces the same difference (determinism);
   - Snapshot/restore of each branch reproduces the same continued trajectory.
5. Include a neutral/zero-weight control to show the absence of the network
   connection removes the behavior; optionally swap the weight back to show
   behavior returns.
6. Document the one-evaluation delay for non-input sources if hidden-layer paths
   are used; prefer direct input→output for the minimal first proof.

## 14. Proposed next Stage 06 subphase order

1. **06.2 Production Inference Integration** — choose/approve production network
   option; add deterministic schema-3 topology/weights; keep schema2/v2 and
   Snapshot format intact; update affected tests/known expectations; run
   Control/Viewer diagnostics.
2. **06.3 Neural Movement** — verify movement controlled through existing
   `move_phase`/collision/costs; add deterministic tests.
3. **06.4 Neural Eat** — verify Eat output drives real Item/Plant Eat and
   energy/food change; confirm direction semantics (`move` + `action=Eat` does
   not move).
4. **06.5 Behavior Differentiation** — implement/record causal comparison
   evidence (same world/config, controlled weight/topology change, different
   trajectories/actions).
5. **06.6 Determinism & Viewer Acceptance** — Snapshot/replay checks, Windows
   package/runtime, Viewer selected-action/diagnostics, Windows screenshots.

## 15. Open decisions requiring the owner

1. Production network option (A/B/C/D above), exact initial topology and
   weights, and whether `factory.seed`/organism context may vary topology or
   only weights.
2. Whether to keep the temporary Desktop `WanderController` as an optional
   test/manual mode and change `demo_movement_enabled_` default / acceptance
   flow.
3. Whether Stage 06 may add a read-only Core diagnostic for the last selected
   `ActionCommand` (to let Viewer show the actual Core action) or whether Viewer
   must derive it without API change.
4. Approved update policy for existing tests/evidence that assert default
   network 94 neurons/0 synapses/no movement, and for known hash vectors
   (empty-controller vector should remain; bound-controller vectors may change
   only if test networks change).
5. Whether Stage 06 modifies only schema-3 default factory ID 0 (recommended)
   or adds/renames factory identities (requires frozen-header change approval).
6. Causal comparison scenario parameters and accepted evidence format.
7. Placement of Individual Learning and Memory (deferred goal; not a mandatory
   Stage 08 dependency; separate owner decision).
8. Boundaries for Stage 07 inheritance: which neural controller/network
   representation and factory behavior Stage 07 will inherit/modify.

## 16. Verification / scope confirmation

- This audit read source, tests and documentation; it did not modify production
  Core, public headers, tests, binary layouts, Snapshot v3, hash, neural
  behavior, Viewer implementation or build configuration.
- Only documentation changes: Stage 08 dependency correction and this audit
  document.
- No commit, staging or prohibited Git operation was performed.
- Stage 06.2 (production inference implementation) has not started.
