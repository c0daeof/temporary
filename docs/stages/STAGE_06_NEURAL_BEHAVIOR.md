# Stage 06 — Neural Behavior

Status: **IN PROGRESS — Stage 06.2-F2 Organism Gravity implemented.**
Roadmap revision: Stage 06 is now Neural Behavior; the previous Stage 06
(Genetics and Reproduction) moved to Stage 07. Stages 08–11 keep their numbers.

## 1. Purpose

Demonstrate real neural-network-controlled behavior in the production Core
simulation: an organism uses actual Core sensor inputs, production network
evaluation and real action decoding to control movement and Eat, with actual
World/Organism state changes visible in Windows World Viewer. Changing network
weights or topology must produce reproducible behavioral differences caused by
the network itself.

## 2. Scope and non-goals

In scope:

- Real sensor inputs → `Network::evaluate` → `decode_action` → `Simulation::tick`
  path in production Core.
- Neural-network-controlled Move and Eat using existing Core mechanics.
- Controlled behavior differentiation between networks.
- Determinism, Snapshot v3/replay compatibility, and Viewer observability.

Non-goals (must not be silently included in Stage 06):

- Genetic inheritance, genomes, crossover or mutation (Stage 07).
- Reproduction, eggs, birth/lifecycle (Stage 07).
- Learning, memory, weight plasticity, attention (deferred goal; placement
  unresolved).
- Population evolution or complex social behavior (Stages 08–09 / later).
- New simulation mechanics or a fake/scripted behavior path presented as
  neural control.

## 3. Dependencies

- Stage 03: `Network`, `Neuron`/`Synapse`, `NetworkFactory`,
  `NeuralController`, schema 3 (80/14), Q8.8 evaluation, sensor/action codec.
- Stage 04: `ActionCommand`, Move/Eat/Pickup/Drop/Rest, physiology, World
  bodies/items, Inventory.
- Stage 05 (including 05-B): Plant Registry, Plant Eat, plant sensors/schema 3,
  derived Environment, Snapshot v3 (CONTROLLER section and `state_hash_v3`).
- Viewer infrastructure (Stage 02.7 / 04.3-W / 04.5) for visible Windows
  observation.
- Stage 07 (Genetics and Reproduction) will depend on Stage 06; Stage 06 must
  not depend on genetics/reproduction.
- Stage 08 (Full Behavior) depends on new Stage 06 and Stage 07. Individual
  Learning and Memory remains a deferred goal, not a mandatory dependency of
  Stage 08; its roadmap placement requires a separate owner decision.

## 4. Current execution path — source audit

Verified against the current repository (no implementation changes are made by
this planning task):

| Step | Location | Current state |
|---|---|---|
| Sensor gathering before Decide | `Simulation::tick`, `core/src/simulation.cpp:1413` | Implemented; Simulation-aware `gather_sensors` fills plant channels (`core/src/sensors.cpp:140-197`). |
| Controller decision | `core/src/simulation.cpp:1425` | Implemented; `controller.decide(sensors[i], slot.organism)` called for each living Active organism. |
| `NeuralController::decide` | `core/src/neural_controller.cpp:156-184` | Implemented; binds/builds via `factory_.build`, validates with `Network::validate`, evaluates schema 2/3 networks. |
| Network evaluation | `Network::evaluate`, `core/src/neural_network.cpp:387` | Implemented; explicit slot-order Q8.8 evaluation, no FP/RNG/allocation. |
| Sensor/action codec | `encode_sensors` / `decode_action`, `core/src/neural_io.cpp:42,127` | Implemented; schema 3 inputs 0..79; outputs 0..8 movement, 9..13 action. |
| Action execution | `Simulation::tick`, `core/src/simulation.cpp:1448,1453+` | Implemented; Move via `move_phase`, interaction Eat/Pickup/Drop/Rest. |
| Session tick path | `SimulationSession::tick()` `core/src/simulation_session.cpp:95` | Uses internal `controller_`; explicit `tick(Controller&)` at line 102 is for injected/test controllers. |
| Default production network | `build_default_network_for_schema`, `core/src/neural_factory.cpp:8-50` | **Gap:** adds input/output neurons only, **no synapses**; outputs are 0 and decoded actions are no-ops. |
| Factory restriction | `SimulationSession::create` | Accepts only default schema-3 and historical schema-2 factories; both are currently synapse-less. |
| Desktop temporary source | `desktop/src/sim_runner.cpp:387-397`, `desktop/src/desktop_main.cpp:860-875` | Temporary deterministic `WanderController`/manual override used for demonstration; UI explicitly states the standard network has no synapses. |

Consequently, the production plumbing exists, but **meaningful
inference-driven organism behavior is not yet active in the default production
path**. Stage 06 must close this gap without introducing a Desktop-specific or
test-only shortcut as production behavior.

## 5. Preliminary subphase structure

Candidates for owner review (not permission to implement):

- **06.1 — Neural Execution Audit:** confirm the production path above, the
  factory/schema behavior, `decode_action` semantics, and all temporary Desktop
  movement/bypass sources; produce the exact missing-integration list.
- **06.2 — Production Inference Integration:** provide a real production
  schema-3 network/topology with synapses and deterministic weights that drives
  actions through the normal `SimulationSession::tick()` path; preserve
  determinism, Snapshot v3 and `state_hash_v3` behavior; no Desktop-only
  simulation logic.
- **06.3 — Neural Movement:** network outputs select real Move commands through
  existing Core movement rules (blocking, costs, body updates).
- **06.4 — Neural Eat:** network outputs select real Eat actions; existing Item
  and Plant Eat mechanics remain the consumers (energy, tissue/biomass, counter).
- **06.5 — Behavior Differentiation:** same world/seed/config with controlled
  network weight/topology changes; demonstrate different actions/trajectories
  caused by the network rather than an external hardcoded rule.
- **06.6 — Determinism and Viewer Acceptance:** reconstruction/replay, Snapshot
  compatibility, Windows package/runtime check, and Viewer display of actual
  Core movement/Eat and selected action plus useful neural diagnostics.

## 6. First vertical scenario (mandatory)

```
Sensors → Network::evaluate → decode_action → Simulation::tick → World
```

The scenario must use real Core sensor values as network inputs, production
network evaluation, real output decoding, and normal Core action execution, and
must visibly change organism/World state (movement and/or Eat) in the Windows
Viewer. No test-only injection or Desktop-specific movement source may replace
the neural decision in the production result.

## 7. Proposed mandatory acceptance criteria

### Neural execution

- Production Core uses real `Network::evaluate`; actual sensor values enter the
  network; outputs are decoded by `decode_action`; actions execute through the
  normal simulation.
- No hardcoded movement source replaces neural decisions in the production
  path.

### Movement

- Organism movement is controlled by network output.
- Changing network weights or topology can change movement.
- Movement uses existing Core mechanics only.

### Eat

- Eat is selected through neural output.
- Real Core Item/Plant interaction occurs.
- Energy/food state changes through existing mechanics.
- No test-only shortcut is used as production behavior.

### Causal behavior comparison

- Same initial world, seed, and configuration.
- Two networks differ in a controlled way.
- Their actions or trajectories differ.
- Evidence shows the difference originates in network evaluation, not a
  hardcoded external rule.

### Determinism

- Identical configuration and network give reproducible results.
- Snapshot v3/replay semantics remain valid.
- No uncontrolled randomness or wall-clock dependency.

### Viewer

- Windows World Viewer displays actual Core organism movement/Eat.
- Selected organism exposes useful neural input/output diagnostics.
- Viewer shows the action actually selected by Core.
- No independent Desktop simulation is introduced.

### Embedded compatibility

- C++17; fixed-capacity structures; no dynamic allocation in the Core hot path.
- Core independent of Desktop, SDL3, ImGui, OS and filesystem.
- ESP32-C6 remains the minimum target profile.
- Desktop and MCU timestep semantics remain identical.

## 8. Windows Viewer acceptance

- Build and package `dist/windows-x64`; run on Windows x64.
- Observe neural-controlled movement and Eat caused by the production Core
  neural path (not the temporary `WanderController`/manual override).
- Verify the selected organism shows the action selected by Core and useful
  neural input/output diagnostics.
- Verify reproducible behavioral difference for two networks with controlled
  weight/topology differences.

## 9. Embedded constraints

- Integer-only deterministic evaluation; no FP, RNG, OS or filesystem in Core.
- No dynamic allocation in the hot path; bounded 128-neuron / 192-synapse
  network per controller slot; at most 32 organisms.
- Same step semantics on Desktop and MCU; ESP32-C6 remains the minimum profile.
- MCU RAM/timing measurements remain Stage 11 scope; no unmeasured claim.

## 10. Open technical questions

1. **Old Stage 07 learning/memory placement:** the previously listed Stage 07
   goal (Individual learning and memory) is preserved as a deferred goal with
   unresolved stage placement; it is not a mandatory dependency of Stage 08,
   and its roadmap placement requires a separate owner decision.
2. **Production default network:** should Stage 06 evolve the existing schema-3
   default factory to contain synapses/weights, or introduce a new approved
   factory identity? Snapshot v3 factory IDs (0 = schema-3 default, 1 =
   schema-2 historical default) are frozen; any new factory identity requires
   owner approval.
3. **Network topology/weights:** Stage 03 deferral of exact initial
   topology/seed remains open; Stage 06 needs a concrete deterministic
   production network without pretending it is evolved/genetic behavior.
4. **Sensor→action policy:** which sensor channels drive which outputs, how
   thresholds/tie-breaking and output ambiguity are handled, and how to keep
   behavior network-caused rather than hardcoded.
5. **Move vs Eat semantics:** `ActionCommand` carries one action and one
   direction; `decode_action` selects movement and action channels
   independently; `Eat` with a direction does not move. Confirm intended
   combined semantics and network output encoding.
6. **Plant/Item Eat targeting:** confirm how neural outputs select direction and
   Eat targets within current probe-cell mechanics.
7. **Desktop temporary source:** confirm whether `WanderController`/manual
   override remains a separate test/manual tool (not production behavior) while
   acceptance uses the neural path.
8. **Snapshot/hash compatibility:** changing the default bound network changes
   controller serialization/hash values for bound slots; define expected
   updates to known vectors/evidence while keeping format and hash contract
   frozen.
9. **Behavior-differentiation evidence methodology:** define deterministic
   scenarios/metrics sufficient to prove network-caused differences.
10. **Scope boundary with Stage 07/08:** confirm Stage 06 stops before
    genetics/reproduction and before learning/memory.

## 11. Implementation status (planning baseline)

At the time of the initial roadmap-revision planning document, Stage 06
implementation had not started. See §12 for current implementation progress.


## 12. Implementation progress (Stage 06.2-F2)

- Production schema-3 network factory ID 0 is implemented (94 neurons,
  50 synapses); exploration Move and Eat channels and causal A/B evidence are
  documented in production inference evidence and earlier phase reports under `evidence/stage-06/`.
- Desktop production path uses the internal `NeuralController`; Demo Wander is
  an explicit test-only source. D2 2D scene and D1 scene setup API are in place.
- **Organism Gravity (Stage 06.2-F2)** is implemented in Core per the approved
  Stage 06.2-F1 design: deterministic one-cell vertical fall, collision through
  `World::can_place_body`/`World::move_body`, fixed-capacity insertion sort by
  initial `body.y` descending then slot ascending, separate Gravity phase after
  Flora Update and before Physiology, non-serialized Gravity diagnostics, and
  unchanged Snapshot v3/hash/sensor schema. Details, test coverage and Viewer
  captures are in `evidence/stage-06/phase-6.2-f2/REPORT.md`.
- Stage 06.3/06.4/06.5/06.6 and final Windows runtime acceptance remain subject
  to owner review and subsequent owner instructions.
