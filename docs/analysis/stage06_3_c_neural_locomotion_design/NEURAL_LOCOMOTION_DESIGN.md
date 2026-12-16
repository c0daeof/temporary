# Stage 06.3-C — Neural Exploration & Locomotion Design Audit

Status: **DESIGN / AUDIT ONLY — NOT IMPLEMENTED — AWAITING OWNER DECISION**.
Baseline: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40`.
No production code, tests, evidence, weights, topology, schema, Snapshot v3
format, state hash, or tick order was changed for this document.

This document is an architectural decision aid. It records confirmed current
behavior from source and Stage 06.3-B1/B2/B3 evidence, separates target
requirements from decisions that still belong to the owner, compares four
architecture families, and recommends one direction **without fixing weights or
topology**. It does not authorize implementation.

---

## 1. Current problem

### 1.1 Observed symptom

Owner Windows runtime observation for the current Factory ID0 production
Desktop:

- the organism makes one step in the direction of food;
- after the food leaves the organism's sensor/probe area, Neural Intent becomes
  completely zero;
- Core Command becomes `Move / None`;
- the organism stops moving.

### 1.2 What the current implementation actually does

The symptom is consistent with the current Factory ID0 wiring and Core
semantics, with one important precision about `supported`:

1. Factory ID0's exploration outputs come **only** from input 24 (`supported`):
   - `supported -> E (+3)`, `W (+2)`, `N (+1)`.
   - There are no output biases and no other always-on/external exploration
     source.
2. When `supported = 1` and no Food/edible Plant is present:
   - outputs are `N=1, E=3, W=2` (minus probe blockers);
   - `decode_action` selects `Move E`/`W`/`N`, or `None` if all three are
     blocked.
   - B3.3 confirms that after a Food is eaten and disappears, a supported
     organism resumes `Move/E` on the next tick (body `(8,8)->(9,8)`, tick1
     energy `80990` -> tick2 `80960`, fatigue `100`, counter remains `1`).
3. When `supported = 0` and no Food/edible Plant is present in the eight probe
   cells:
   - all 80 inputs that have synapses are zero (or blockers only contribute
     negative values to N/E/W);
   - all 14 outputs are zero (or non-positive);
   - `decode_action` yields `MoveDir::None`, default action `Move`;
   - Core Command is `Move / None`; the network stops; only Core Gravity can
     move the body downward (B1/B2/B3 free-fall and supported=0 cases).
4. When Food/edible Plant is present in a probe cell, Factory ID0 makes the Eat
   action channel positive (`+128`) as well as the direction movement channel.
   `decode_action` returns `{move=food_probe_direction, action=Eat}`.
   `move_phase` only moves bodies when `action == ActionKind::Move`, so an Eat
   command does not move the body: Food/Plant in a probe is eaten **from the
   probe cell** (distance-2 probe), not approached. B3.1/B3.3/B3.4 logs match
   this.
5. Factory ID0 has **no hidden neurons, no recurrent/output-feedback synapses,
   no memory of previous decisions, no feedback of blocked Move success or
   Gravity fall, and no exploration signal independent of `supported`.**
   `Network::evaluate` is capable of one-evaluation-delayed feedback in
   general, but Factory ID0 does not use any non-input source.
6. The problem is therefore a consequence of the deliberate current policy, not
   a bug in `decode_action`, Core Move, or Gravity:
   - if food disappears while `supported=1`, current exploration resumes;
   - if food disappears while `supported=0`, Neural Intent becomes zero and
     the organism stops (aside from Gravity).
   - in particular, after an organism loses full support (dropping off/blocked
     by partial Soil, landing on an overhang, or moving while unsupported), the
     current network has no locomotion signal at all.

### 1.3 Target behavior (draft for discussion, not frozen)

The owner's draft target:

1. Continue exploring when food is absent from the local sensor area.
2. Losing a food signal must not automatically stop the organism.
3. Keep reacting to Food/edible Plant in current perception.
4. Respect obstacles and available directions.
5. Keep Gravity independent of neural decisions.
6. Continue locomotion after landing.
7. Avoid endlessly repeating an obviously unsuccessful action without
   considering alternatives.
8. Keep behavior deterministic.

These requirements are not yet a frozen behavioral contract. Section 10 lists
the decisions that must be made before implementation.

---

## 2. Confirmed facts from source and evidence

### 2.1 Production network / controller

Verified in `core/src/neural_factory.cpp`, `core/src/neural_controller.cpp`,
`core/src/neural_network.cpp`, `core/src/neural_io.cpp`, and B1/B2/B3 tests:

- **Factory ID0** (`build_default_network`):
  - schema `(3, 3)`;
  - 80 Input neurons (channels 0..79, slots 0..79);
  - 0 Hidden neurons;
  - 14 Output neurons (channels 0..13, slots 80..93);
  - 94 neurons total, 50 synapses;
  - all biases 0; all activations `Identity`; Q8.8 integer weights;
  - fixed topology/weights independent of seed/organism/context.
- **Factory ID1** (`build_default_network_schema2`):
  - schema `(2, 2)`;
  - 64 Input + 14 Output = 78 neurons, 0 synapses, biases 0, `Identity`;
  - installed only by explicit family selection/snapshot factory kind 1;
  - not migrated/rebuilt into ID0 when restored.
- **Network capacity**: `kMaxNeuronsPerNetwork = 128`,
  `kMaxSynapsesPerNetwork = 192`; `Network` already stores fixed arrays.
  Factory ID0 uses 94/128 neurons and 50/192 synapses.
- **Q8.8 evaluate semantics** (`Network::evaluate`):
  - validates all 80 input values are in `[-256, 256]`;
  - initializes every non-input neuron accumulator to its bias;
  - iterates active enabled synapses in fixed slot order;
  - for an Input source, uses `inputs.values[channel]`;
  - for a non-Input source (Hidden or Output), uses the **previous persistent
    `source.output_q8_8`** — that is, evaluation is one-tick delayed for
    non-input sources;
  - `q8_mul` uses `(weight * source + 128)/256` for non-negative products and
    analogous negative rounding; accumulation saturates at `±1,048,576`;
  - new outputs are computed for all non-input neurons with
    `activate(activation, clamp_accum(accum))`; `Identity` and `Relu` clamp to
    `[-256, 256]` / `[0, 256]`; `TanhApprox`/`SigmoidApprox` are reserved and
    rejected by validation;
  - all output channels are validated before persistent `output_q8_8` values
    are committed, then returned in `NeuralOutputs`.
  - There is **no topological sort** and no current-tick hidden propagation:
    every non-input source reads previous-tick state, including direct
    hidden->output edges. Existing tests explicitly confirm this:
    `network_evaluation_hidden_output_latency` (output sees a new hidden value
    only after the next `evaluate`), `network_evaluation_output_hidden_cycle`,
    `network_evaluation_self_loop`, `network_evaluation_two_neuron_cycle`.
  - `reset_state()` zeroes only persistent output/hidden `output_q8_8` while
    preserving active structure, revision, IDs, and synapse counts.
  - `Network::evaluate` is deterministic and allocates no dynamic memory.
- **Controller** (`NeuralController`):
  - lazily binds/validates a Factory ID0/1 network on first `decide` for an
    organism id; `evaluate` calls `encode_sensors` -> `Network::evaluate` ->
    `decode_action`;
  - `decode_action`: movement channels 0..8 require a **strict unique positive
    maximum** (`best > 0 && best_count == 1 && best_channel != 8`); ties,
    zeros, and non-positive maxima yield `MoveDir::None`. Action channels 9..13
    select the strict unique positive maximum; otherwise default
    `ActionKind::Move`. `None` movement output channel 8 can participate in
    ties; other action channels 11..13 are never positively driven by Factory
    ID0.
  - persistent `output_q8_8` values from the last evaluation are exposed in
    Snapshot v3 and controller hashes; they are not zeroed between ticks.
  - Factory ID0 currently has no output->output or input->output loops other
    than direct input->output connections, so its persistent outputs have no
    feedback effect.
- **Snapshot/controller hashing facts** (verified in `core/src/snapshot.cpp`
  and `core/src/neural_controller.cpp`):
  - Snapshot v3 controller section stores, fixed-size for 32 controller slots,
    slot state/organism, active neuron/synapse counts, topology revision,
    schema versions, full fixed 128 neuron records (including `bias_q8_8`,
    **persistent `output_q8_8`**, kind, activation, channel, flags), and full
    fixed 192 synapse records;
  - Snapshot v3 header stores factory kind only 0 or 1; `parse_controller` and
    container validation reject factory kind `>1` with `UnsupportedFactory`;
  - `NeuralController::state_hash`/`state_hash_v3` hash factory kind/seed and
    all neuron/synapse records including persistent output values; session
    hashes include controller hash; changes to active topology/weights/hidden
    state alter these hashes;
  - old saved schema3 zero-synapse networks restore as stored and are not
    migrated/rebuilt (B2 test `b2_6_old_saved_schema3_empty_network_restores_
    without_migration_behavior` confirms old zero outputs/no Eat behavior and
    94/0 topology across restore/ticks); Factory ID1 snapshot restores as
    schema2 78/0 (B2 test).

### 2.2 Schema 3 encoding, sensors, and Factory ID0 wiring

From `core/src/sensors.cpp`, `core/src/neural_io.cpp`,
`core/src/neural_factory.cpp`:

- Probes are single cells at `center + 2 * direction` for the 8 directions
  `N, NE, E, SE, S, SW, W, NW` (`kSensorDirections`). They are **not** a
  multi-cell footprint and do not cover the cells immediately adjacent to the
  body or the corners/sides of a 3x3 destination.
- `supported` is 1 only when all three cells `(body.x..body.x+2, body.y+3)`
  are `World::is_solid` — Soil or out-of-bounds. It is not a general
  walkability/fall/obstacle state:
  - a body can be physically blocked by partial Soil, another body, an Item,
    Plant overlay, or world bounds while `supported = 0`;
  - a body in free air with `supported = 0` may fall; a body with
    `supported = 0` can also remain stationary because an off-probe obstacle
    blocks the Gravity candidate (B2/B3);
  - a body on Soil can have `supported = 1` yet still fail a horizontal Move
    because of full 3x3 footprint collision.
- Factory ID0 **uses** only these inputs:
  - `supported` (24) -> exploration W/E/N biases (+2/+3/+1);
  - `item_is_food` (48..55) -> movement directions weights
    `152,144,160,148,140,136,156,132` and Eat channel 10 +128 each;
  - `plant_edible` (72..79) -> all movement directions +1024 (clamped to 256
    at output) and Eat channel 10 +128 each;
  - blockers for N/E/W only: OOB (0,2,6), Soil (8,10,14), neighbour body
    (16,18,22), ground item_present (40,42,46), plant_present (64,66,70), with
    negative weights `-1/-3/-2` for N/E/W respectively.
- Factory ID0 **does not use**:
  - `last_intent` 25..33;
  - energy/health/fatigue/carry ratios 34..38;
  - reserved constant input 39 (always 0);
  - item freshness 56..63;
  - item_present for NE/SE/S/SW/NW (41,43..45,47);
  - plant_present for NE/SE/S/SW/NW (65,67..69,71);
  - terrain/body/blocker channels for non-preferred directions.
- Factory ID1 has schema2 channels 0..63 and 14 outputs, 0 synapses, so it
  emits zero outputs and takes no actions in the comparable production scene
  (B2/B3); it is preserved as historical compatibility only.
- `encode_sensors` has no channels for:
  - body_x/body_y coordinates (Sensors stores them, but encoder does not map
    them);
  - age_ticks/alive;
  - full 3x3 destination footprint occupancy (terrain/body/item/plant per
    candidate cell);
  - per-cell support along the body width (only all-three support flag);
  - previous Move success/failure/blocked flag;
  - whether previous Move was a no-op, was blocked, or was a Move action vs
    Eat/Pickup/Drop/Rest;
  - previous Gravity `fell` flag / whether body is currently falling/blocked
    by an obstacle;
  - exact distance to world boundaries or terrain surfaces beyond 8 probes;
  - whether an Item/Plant is within probe but not reachable/currently edible
    for a non-Eat reason beyond the probe's own kind/flags.
- `last_intent` is derived from `Organism::intent`, which is updated by
  `move_phase` before collision validation (so even a blocked Move records its
  attempted direction). It is not updated for Eat/Pickup/Drop/Rest commands;
  it is a one-hot previous Move-direction hint, not a success/failure history.
- Eat/B3 observations confirm current Factory ID0:
  - Food and Plant in probe trigger `Eat` immediately; body does not move;
  - when a probe Food disappears while `supported=1`, next tick resumes
    `Move/E` (B3.3);
  - when no exploration support is present (`supported=0`) and no Food/Plant
    probe signal remains, outputs become zero, Command `Move/None`, and the
    body only falls if Gravity is unblocked (B3.7/B1/B2);
  - equal full Plant signals in multiple directions clamp movement outputs to
    256 and create a persistent tie -> `Eat/None` no-op with counter
    increasing every tick (B2/B3);
  - carried Food is not visible to network sensors; when only carried Food is
    present, the network explores (`Move/E`) or yields `Move/None` if
    unsupported, rather than choosing Eat (B2 `b2_3_carried_only...`);
  - all 28 Food direction pairs follow the fixed weight priority
    `E > W > N > SE > NE > S > SW > NW`, with blocker weights reducing
    preferred N/E/W outputs when `supported=0` (B2 `b2_2_2...`);
  - weak/full Plant competition and multiple-Plant equal-signal tie were
    observed in B2/B3.
- Factory ID0 topology has 0 hidden neurons, so it is stateless in practice;
  `Network::evaluate` supports Hidden/recurrent feedback but is not used by the
  current factory.

### 2.3 Core movement, Gravity, and tick timing

From `core/src/simulation.cpp`, `core/src/world.cpp`,
`core/include/neuralworld/sensors.h`, and B1/B2/B3 evidence:

Exact tick order in `Simulation::tick`:

`Preflight validation -> Environment -> Sense (all living, before any
Controller call) -> Decide (all living, before any movement) -> Validate
ActionCommand -> Move -> Interaction (+stabilize on ground occupancy change) ->
Food Decay -> Flora Update (+stabilize on occupancy change) -> Gravity ->
Physiology -> Death marking -> Removal -> Diagnostics -> tick_count++`.

Key timing/physics facts:

- Sensors are gathered once at the start of the tick with probe positions
  `center + 2*dir`; later organisms do not see earlier in-tick moves or
  interactions; the network sees Gravity's effect only on the next tick's
  Sense.
- `move_phase` processes only `ActionKind::Move` commands. It sets
  `organism.intent = commands[i].move` on the Move path; `MoveDir::None` does
  not move. Candidate body is `{body.x+dx, body.y+dy, 3, 3}` and
  `World::can_place_body` checks full 3x3: bounds, all cells `Empty`, no
  ground Item, no Plant overlay, no overlap with other bodies. A blocked Move
  sets intent but `moved[i]=0`, leaves body in place, and charges no movement
  cost.
- `World::move_body` requires an adjacent 1-cell move and includes
  `World::stabilize()`; no dynamic allocation/FP/RNG.
- Gravity phase is independent of controller output: all Active living at
  Gravity start, fixed stack array <=32 sorted by `body.y` descending then
  persistent slot ascending via fixed capacity insertion sort; each checks
  `Body{x, y+1, 3, 3}` via `can_place_body(self)`, calls `move_body` (one cell,
  with stabilize) if free, otherwise stays; `GravityExecutionDiagnostics`
  records `valid/fell`; dead-at-start skipped; organism dying in Physiology may
  fall before Removal.
- In the same tick a `Move N` can be followed by a Gravity fall back to the
  original coordinate (`moved=true`, `fell=true`, net unchanged; B1/B3). A
  horizontal Move off a support platform may not fall immediately if residual
  Soil/obstacle in the 3x3 Gravity candidate blocks the drop; the next tick
  sees `supported=0` and current Factory ID0 has no exploration output (B1). A
  `supported=0` body can also be physically blocked from falling by an
  off-probe obstacle (B2/B3).
- Interaction occurs before Gravity and re-resolves target cells; an Eat
  removes/decrements Food or consumes Plant tissue before Gravity can use freed
  cells. Move and Eat are mutually exclusive through `ActionKind`; an Eat
  command does not animate body locomotion.
- Current B1/B2/B3 evidence is therefore both a correctness baseline and a
  direct measure of the six gaps listed in §1.2: no unsupported exploration,
  no memory/feedback, no full footprint sensing, no fall/blocked-state
  awareness, ties/loops, and viewer `Position changed` OR semantics.

### 2.4 Desktop/Viewer baseline facts

From `desktop/src/sim_runner.{h,cpp}`, `desktop/src/desktop_main.cpp`, and B3:

- `SimulationRunner::demo_movement_enabled_` defaults to `false`; production
  uses `SimulationSession::tick()` with its internal Factory ID0
  `NeuralController`.
- Explicit Demo Wander is separate and has no automatic fallback on binding
  failure; binding failure is diagnosed in the runner.
- Viewer displays Controller source, Neural Intent (outputs decoded from
  persistent network state, no re-evaluation), Core Command, Core Result,
  separate Gravity result, actual Core body coordinates, energy/health/fatigue/
  age/uniform counter, and world/Plant overlays.
- Viewer does **not** currently show a dedicated numeric `Supported` field;
  `supported` is verified via Core sensors/logs. Viewer `Position changed` is
  computed as OR of `ActionExecutionDiagnostics.moved` and
  `GravityExecutionDiagnostics.fell`, so Move/N+Gravity (net coordinate
  unchanged) displays `yes`; B3 records this known discrepancy without fixing
  it.
- `Organism::intent` / Viewer `Last intent` is previous Move intent and is not
  updated on Eat; it is not a success/failure memory and should not be
  confused with Neural Intent/Core Command.
- B3 screenshots were generated via a documented test-only offscreen harness
  that reuses unmodified Viewer UI code and production `SimulationRunner`;
  no Desktop production changes were made.

### 2.5 Current evidence baseline status

- Stage 06.3-B1: 19 Core tests; Stage 06.3-B2: 23 Core tests; total Core tests
  **845 passed** on GCC/Clang/ASan/UBSan baseline; Core CTest 2/2; Desktop
  runner tests pass; B3 capture harness `B3_CAPTURE_FAILURES=0` with 9
  screenshots and raw log in `evidence/stage-06/phase-6.3-b3/`.
- These tests must remain baseline regression coverage. Any future behavior
  change must either preserve explicit baseline tests that assert intentional
  old behavior only where the new contract changes them, and must add exact
  new assertions for the new contract—never silently remove B1/B2/B3 coverage.

---

## 3. Current architecture and tick flow

### 3.1 End-to-end production path

```text
Desktop startup
  -> SimulationRunner::initialize()
       SimulationRunner config: 384x224, seed 123456789
       -> SimulationSession::create(config, tuning, NetworkFactory{})
            -> Simulation::create()
            -> NeuralController::configure(&build_default_network)  [Factory ID0]
       -> prepare_demo_terrain / spawn_demo_organisms / spawn_demo_items
  -> SimulationRunner::step()/update() [demo_movement_enabled=false by default]
       -> next_tick()
          -> SimulationSession::tick()
             -> Simulation::tick(NeuralController&)

Simulation::tick:
  Preflight -> Environment -> Sense -> Decide -> Validate ActionCommand
  -> Move -> Interaction (+stabilize) -> Food Decay -> Flora Update (+stabilize)
  -> Gravity -> Physiology -> Death marking -> Removal -> Diagnostics -> tick++
```

### 3.2 Per-phase data flow and feedback boundaries

| Phase | Input | Output / behavior | Feedback limitation relevant to locomotion |
|---|---|---|---|
| Preflight | registry/physiology/bodies/plants/ownership | validates all active incl dead-at-start | errors before Controller; no mutation |
| Environment | seed, tick_count | derived `Environment` for this tick | not encoded into network sensors |
| Sense | World, active organisms | `Sensors[slot]`: 8 probe cells, supported, last intent, phys/carry ratios, ground item/plant flags, freshness | probe cells are only `center + 2*dir`; sensors are stale after this point for the rest of the tick; no full 3x3 footprint, no blocked-Move/fall feedback, no body coordinates/age/alive encoding |
| Decide | `Sensors` + Organism | per-slot `ActionCommand`; Factory ID0 lazily binds/evals network: encode_sensors -> Network::evaluate -> decode_action | all decisions use pre-move/pre-Gravity state; no hidden/feedback in ID0; output ties/non-positive -> None/Move defaults |
| Validate | ActionCommand arrays | validates MoveDir/ActionKind before mutation | invalid command aborts tick without mutation |
| Move | commands/present | `move_phase`: only `action==Move`; intent updated; candidate 3x3 via `can_place_body`; `move_body` + stabilize; `moved[i]` | blocked Move has no movement cost and no persistent success/failure result exposed as a sensor; body movement can be canceled by later Gravity |
| Interaction | commands, current body/World | Eat/Pickup/Drop/Rest ascending slot; target re-resolved from current World; deferred removal; stabilize if ground occupancy changed | Eat does not move body; ground Food has priority over carried Food; Plant is consumed only if no Item Food consumed; Eat counter increments for every Eat attempt including no-op; current network may repeat no-op tie |
| Food Decay | World Items | one decay step for Ground then carried Food | after interaction; no direct network observation of decayed value (freshness input exists but ID0 unused) |
| Flora Update | Environment, Plant registry | overlay cleanup, zero-tissue compaction, death, regen/growth, stabilize | plant deletion/overlay changes can free cells for Gravity later in same tick |
| Gravity | World bodies | sorted vertical fall one cell per tick via `can_place_body` + `move_body`; GravityDiagnostics valid/fell | independent of Controller; body can fall after Move or be blocked by any physical obstacle; network sees resulting position only next Sense; no Graceful stop if Gravity blocked with supported=0 |
| Physiology | phys, moved/action flags | basal + action/move costs; fatigue/health/age; alive false at health 0 | Eat charges action cost only on success; blocked Move/None only basal; current ID0 ignores energy/fatigue/health ratios |
| Death/Removal | alive flags | intent=None; remove_organism; articles stat; stabilize | dead-at-start skipped from Sense/Decide/Move/Interaction/Gravity; dying during Physiology may have moved in Gravity before removal |
| Diagnostics | tick results | `ActionExecutionDiagnostics` (valid command/moved/ate/picked/dropped/rested), `GravityExecutionDiagnostics` (valid/fell), tick counter | non-serialized, excluded from hashes; `moved` is Move-phase success only, not net coordinate change |

### 3.3 Neural evaluation / recurrence semantics relevant to Option B

The existing `Network` data structure is already capable of hidden neurons
and delayed feedback, but **only if a factory creates such a topology**:

- Capacity: 128 neuron slots (94 used by ID0; **34 free**), 192 synapse slots
  (50 used; **142 free**).
- Input neurons 0..79 and output neurons 80..93 exist in schema3; free slots
  94..127 can hold Hidden neurons (channel 0 only); Hidden neurons have
  persistent `output_q8_8` and participate in accumulated metrics/output.
- `Network::evaluate` computes next outputs for all non-input neurons in one
  pass over active synapses; because a non-input source's value is read from
  its old `output_q8_8`, feedback is **one evaluation delayed**. There is no
  topological order ensuring current-tick hidden-to-output propagation.
- `reset_state()` clears persistent non-input outputs without changing structure;
  `NeuralController::reset()` clears networks entirely; generation changes
  rebind a new organism slot network; snapshot restore preserves persistent
  neuron outputs and topology bytes.
- Existing tests confirm delayed hidden output, output-hidden cycles,
  self-loops, two-neuron cycles, and reset semantics. Any recurrent design must
  explicitly accept and test this one-tick delay (or require an owner-approved
  evaluator/tick semantics change; not assumed here).
- Factory ID0 currently has **no hidden neurons and no non-input→output
  synapses**, so its persistent output values do not feed back into future
  computation; it is effectively memoryless per tick.

### 3.4 What currently creates locomotion failure modes

1. **No external exploration source**: exploration depends exclusively on
   `supported`; when `supported=0`, no positive movement bias exists unless a
   Food/edible Plant signal is present.
2. **Eat action suppresses locomotion**: Food/Plant signal drives both
   movement direction and Eat action channel; `decode_action` returns
   `{move=probe direction, action=Eat}`, and `move_phase` skips Move for
   `action==Eat`. Thus food detection is a stationary Eat decision, not an
   approach/locomotion decision.
3. **No memory/feedback**: no hidden state, no recurrent feedback, no input
   for previous Move success/failure/Gravity fall; `last_intent` exists but
   is not connected and only records last attempted Move direction, not
   outcome.
4. **Partial/incomplete obstacle observability**: only single probe cells
   at distance 2 feed terrain/body/item/plant blockers, and only for N/E/W
   preferred directions; full 3x3 `can_place_body` collision, side cells,
   and many directions are unobserved. A blocked Move can repeat because
   nothing changes in sensors/outputs.
5. **Support semantics mismatch**: `supported=0` is not "free fall" nor
   "blocked"; partial Soil/Body/Item/Plant can block Gravity even with
   supported=0; the network has no fall/blocked status input, and Gravity
   runs after decisions.
6. **Tie/saturation behavior**: `Identity` output clamp + symmetric Plant weight
   1024, equal full Plant probes in multiple directions saturate at 256 and
   tie -> `Move None` + `Eat` action, causing repeated no-op Eat/attempt-counter
   increments. Current fixed weights intentionally do not resolve this.
7. **No approach target persistence**: Food/Plant can disappear between Sense
   and Interaction or after one step; network has no persistent target or
   direction memory. Core re-resolves targets safely, but behavior is purely
   tick-local.

---

## 4. Schema 3 inputs/outputs audit and missing data

### 4.1 Schema 3 inputs (80 channels)

Source: `core/include/neuralworld/sensors.h`, `core/src/sensors.cpp`,
`core/src/neural_io.cpp`, `core/src/neural_factory.cpp`.
All encoded values are `NeuralValue` (Q8.8 `int16_t`) in `[-256, 256]`;
flags are `0` or `256`; ratio values are integer rounded `0..256`.
`kSensorDirections` order is `N, NE, E, SE, S, SW, W, NW`.
Factory ID1 is schema2 with input channels 0..63 and 14 outputs, 0 synapses;
input channels 64..79 have no schema2 input neuron and ID1 produces no actions
in the production comparison.

| Input index | Name / encoded meaning | Actual source (range) | Used by Factory ID0 | Used by Factory ID1 | Limitations / notes |
|---|---|---|---|---|---|
| 0..7 | OOB terrain flag per direction `N,NE,E,SE,S,SW,W,NW` | `sensors.terrain[d] == -1` -> 256 else 0 (`terrain` source -1/0/1) | Only 0 (N, weight -1), 2 (E, weight -3), 6 (W, weight -2) as blockers | No (schema2 channels 0..63 exist, 0 synapses; unused) | Probe cell only; OOB at `center+2*dir`, not footprint/bounds distance; no blockers for other directions |
| 8..15 | Soil terrain flag per direction | `sensors.terrain[d] == 1` -> 256 else 0 | Only 8 (N, -1), 10 (E, -3), 14 (W, -2) as blockers | No (unused; 0 synapses) | Probe cell only; partial Soil/side footprint not represented |
| 16..23 | Other-body-at-probe flag per direction | `world.body_at(probe)` excluding self -> 256 else 0 | Only 16 (N, -1), 18 (E, -3), 22 (W, -2) as blockers | No (unused) | Only foreign body covering probe cell; body adjacent/side within 3x3 footprint may be invisible |
| 24 | `supported` | `sensors.supported !=0` -> 256 else 0; raw is all three cells `(body.x..body.x+2, body.y+3)` `is_solid` (Soil/OOB) | Yes: exploration E +3, W +2, N +1 | No (unused) | All-three Soil/OOB only; bodies/Items/Plants/partial support not counted; `supported=0` does not imply falling/clear obstacle; no fall/blocked feedback |
| 25..33 | `last_intent` one-hot: 25 None, 26 N, 27 NE, 28 E, 29 SE, 30 S, 31 SW, 32 W, 33 NW | `Sensors.last_intent` from `Organism::intent` (MoveDir -> one value 256, else 0) | No synapses (unused) | No (unused) | Existing previous-Move-direction hint only; updated by Move phase even when Move blocked; not updated by Eat/Pickup/Drop/Rest; not success/fall history; can be wired without schema change if owner approves weights/topology |
| 34 | Energy ratio | `ratio_q8_8(sensors.energy, max_energy)` -> 0..256 | No | No | Available Q8.8 ratio; not wired by ID0 |
| 35 | Health ratio | `ratio_q8_8(health, max_health)` -> 0..256 | No | No | Available; not wired |
| 36 | Fatigue ratio | `ratio_q8_8(fatigue, max_fatigue)` -> 0..256 | No | No | Available; not wired |
| 37 | Carried-mass ratio | `ratio_q8_8(carried_mass, max_carry_mass)` -> 0..256 | No | No | Available; not wired |
| 38 | Carried-items ratio | `ratio_q8_8(carried_items, kInventoryCapacity)` -> 0..256 | No | No | Available; not wired |
| 39 | Reserved / constant zero | `encode_sensors` always writes 0; no semantics assigned | No | No | Do not invent a meaning without schema/owner decision |
| 40..47 | Ground-item-present flag per direction `N..NW` | `sensors.item_present[d] != 0` -> 256 else 0 (ground item at probe) | Only 40 (N,-1), 42 (E,-3), 46 (W,-2) as blockers | No (unused) | Probe/null cell only; no carried item detection; not a food-only signal |
| 48..55 | Ground-Food flag per direction `N..NW` | `sensors.item_is_food[d] != 0` -> 256 else 0; source Item category Food at probe | Yes: all eight -> movement direction weights `N152, NE144, E160, SE148, S140, SW136, W156, NW132`; -> action Eat channel 10 +128 each | No (unused) | Probe distance only; no distance/approach gradient; one probe cell per direction; freshness not wired; carried Food not encoded; saturation/ties possible when summed with other terms |
| 56..63 | Item freshness per direction `N..NW` | `sensors.item_freshness[d]` raw 0..255 -> encoded `(freshness*256+127)/255` 0..256 | No | No | Available ground probe freshness; Factory ID0 ignores; freshness=0 Food still has `item_is_food=1`; can be wired without schema change if owner approves |
| 64..71 | Live-Plant-segment-present flag per direction | `sensors.plant_present[d] !=0` -> 256 else 0 (segment overlay at probe) | Only 64 (N,-1), 66 (E,-3), 70 (W,-2) as blockers | No (unused) | Probe segment only; Root counts present but not edible; whole plant/footprint not represented |
| 72..79 | Edible-Plant flag per direction | `sensors.plant_edible[d]` raw 0..255 -> encoded `(edible*256+127)/255` 0..256; probe non-Root segment with tissue>0 & available>0 | Yes: all eight -> movement direction +1024 each (output clamps to 256) and action Eat channel 10 +128 each | No (unused) | Probe segment only; saturates easily; equal signals in multiple directions cause movement tie; Root=0; only tissue at probe segment, not total plant biomass |

### 4.2 Schema 3 outputs (14 channels)

Source: `core/src/neural_io.cpp`, `core/include/neuralworld/neural_network.h`.
All outputs are `NeuralValue` Q8.8 clamped by `Identity` activation to
`[-256, 256]`; weights/biases are `[-1024, 1024]`.

| Output index | Name | Decode rule | Factory ID0 wiring / actual behavior | Factory ID1 wiring | Limitations |
|---|---|---|---|---|---|
| 0..7 | Movement directions `N, NE, E, SE, S, SW, W, NW` | Unique positive maximum among channels 0..8; ties/zero/negative -> no movement; `best_channel != 8` | E/W/N exploration from supported (+3/+2/+1) with N/E/W blockers; Food/Plant weights as above; usually positive maximum picks direction; when food/plant signal present, movement direction accompanies Eat action | 0 synapses; all outputs 0 -> no Move | Direction channels drive Eat probe direction too; Eat action suppresses Move; only fixed blockers for N/E/W; no full footprint/side obstacle awareness; output saturation/ties |
| 8 | Movement `None` | Participates in max/tie; if selected as unique max>0 `decode_action` yields no Move | No synapses, always 0 | 0 | Default no-Move alternative; cannot currently be positively driven by ID0 |
| 9 | Action `Move` | Action channels 9..13: unique positive max; otherwise default `ActionKind::Move` | No synapses, always 0; default action selection yields Move when no unique positive action | 0 | Move phase executes body movement only when action is Move; default `move=None` is no-op |
| 10 | Action `Eat` | Unique positive maximum among action channels | +128 from every Food/Plant probe input; positive if any Food/edible Plant sensor; may saturate; combines with movement direction for probe direction; no target -> channel0 | 0 | Any food/plant signal selects Eat even if movement tie/no direction; Eat does not move body; no target persistence/approach; no-op/tie loop possible |
| 11 | Action `Pickup` | Unique positive max | No synapses, always 0; never selected by Factory ID0 | 0 | Core supports Pickup but production network has no output weights |
| 12 | Action `Drop` | Unique positive max | No synapses, always 0; never selected by Factory ID0 | 0 | Core supports Drop but production network has no output weights |
| 13 | Action `Rest` | Unique positive max | No synapses, always 0; never selected by Factory ID0 | 0 | Core supports Rest but production network has no output weights |

### 4.3 Free capacity and missing locomotion information

- Current schema3 factory ID0 uses 94/128 neuron slots (**34 free**) and
  50/192 synapse slots (**142 free**); free neuron slots could host Hidden
  neurons (channel 0) and free synapses could add input->hidden, hidden->output,
  hidden->hidden, output feedback, or additional input->output connections.
  This is a capacity fact only — not a proposed topology/weight change.
- Existing inputs that could be connected without changing schema3 (but would
  require owner-approved weight/topology changes): `last_intent` 25..33,
  freshness 56..63, energy/health/fatigue/carry ratios 34..38, and existing
  blocker channels beyond N/E/W; input39 is reserved constant0 and must not be
  repurposed without schema decision.
- Missing information for robust locomotion/obstacle behavior (none of these
  are encoded in current 80 inputs):
  1. **Full local 3x3 footprint geometry**: walkability of all 9 candidate
     cells for each possible Move direction (not just one probe cell).
  2. **Support by part of body / partial support**: which of the three cells
     at `y+3` are Soil/OOB vs blocked, and whether an obstacle (Item/Plant/
     Body/Soil) blocks only part of the candidate; `supported` is all-or-nothing.
  3. **Obstacle by direction at all cells**: blockers exist only for N/E/W
     single probe cells, not all 8 directions/full footprint; Item/Plant/Body
     vs Soil/bounds not fully differentiated for non-preferred directions.
  4. **Previous Move success/failure/blocked reason** and whether previous
     command was Move vs Eat/Pickup/Drop/Rest.
  5. **Previous direction** exists as `last_intent` 25..33 but represents
     commanded Move direction only, not success/fall; available and unused by
     ID0, but not a complete outcome history.
  6. **Fall/air/Gravity-blocked state**: whether Gravity fell on previous
     tick, whether a downward candidate is blocked vs free, whether body is
     currently supported/falling; `supported=0` alone conflates air and
     blocked/partial support.
  7. **Boundary proximity/terrain surface distance** beyond single probe cells;
     local geology/corridor width; whether a narrow passage fits the 3x3 body.
  8. **Whether a Food/Plant target is reachable/approachable** and target
     persistence across ticks; network sees current probe only.
- Whether to add a new schema (e.g., additional input channels) is an owner
  decision. A schema change would affect Snapshot v3/header schema fields and
  network factory compatibility and should not be bundled implicitly into a
  weight/topology change. Some requirements could be addressed by connecting
  existing unused channels plus stateful network; full footprint/blocked/fall
  requirements cannot be fully observed with current 80 inputs without either
  new observation channels or a bounded deterministic Core feedback/support
  mechanism (Option D, see §5/§6).

---

## 5. Architectural options (A/B/C/D)

### 5.1 Option A — Stateless continuous exploration

**Mechanism**: change Factory ID0 exploration policy so positive movement
outputs are not based solely on `supported`; e.g., a stateless function of
existing probe/blocker/last_intent/ratio inputs or biases can produce a
direction even when `supported=0`. No hidden neurons/memory required; could
keep schema3 and 94/50 topology if only weights/biases change, or add synapses
using existing inputs (topology change) if new inputs are wired.

**Potential benefits**:
- Minimal conceptual/implementation change; easy to trace per tick; no state,
  no Snapshot/hash format changes; no new schema if existing channels suffice;
  preserves real sensor→network→action path; deterministic.
- Could immediately avoid all-zero outputs when `supported=0` by using an
  always-active signal, and can use blocker inputs to steer away from
  visible Soil/OOB/body/item/plant probes.

**Problems/risks**:
- Stateless policy has no way to know that a previous Move was blocked or that
  Gravity returned the body to the same cell; repeated unsuccessful Move/fall
  loops can persist unless a sensor/probe change happens. `last_intent` only
  stores the last commanded Move direction, not success/failure, and is not
  updated by non-Move actions.
- No full 3x3 footprint or partial support observation; side obstacles remain
  invisible; `supported=0` does not distinguish free fall from blocked air;
  movement during fall can cause uncontrolled drift/oscillation, ceiling/wall
  clipping only as far as `can_place_body` rejects, ledge/overhang stalls, and
  repeated blocked commands.
- Exploration direction behavior is hard to make robust without memory; a
  deterministic cycle using `last_intent` could produce continuous patrol but
  cannot adapt to failures except through currently visible blocker probes;
  rules for avoiding constant one-direction drift (e.g., toggling/cycling) need
  explicit designed behavior.
- If it uses only current blocked N/E/W probes, it still cannot detect
  `supported=0` physical blocks, side footprint, or gravity cancellation; it
  would not fully satisfy target requirements 4/5/6/7 without additional
  observation or hybrid support.
- Changing Factory ID0 weights/biases/topology changes controller/session
  hashes/known vectors; old saved networks remain old behavior; weight changes
  require calculations and test scenarios (not proposed here).

**Stage 06 fit**: partially preserves neural causal path and is a useful
minimal experiment, but alone is unlikely to satisfy robust exploration,
obstacle avoidance, and no-repeat-failed-action requirements with current
observations. Best as baseline/ablation or a component of a broader design.

### 5.2 Option B — Stateful neural behavior

**Mechanism**: use existing recurrent/delayed network mechanics or add Hidden
neurons/feedback paths so the network itself carries bounded internal state
(e.g., previous direction, exploration drive, recent failed/blocked/fall
history, target approach state). Keep Core physics unchanged (Move/Gravity
remain authoritative). Optionally combine with owner-approved observation/
sensor expansion if full footprint/fall feedback is required.

**Potential benefits**:
- Keeps neural network as the actual source of high-level decisions and
  preserves Stage 06 causal goal (weights/topology changes affect behavior;
  deterministic; no hidden scripted AI controller in Core).
- Existing infrastructure already supports Hidden neurons, Identity/Relu
  activations, persistent output values, and one-evaluation delayed feedback;
  `Network::evaluate` is deterministic and fixed-capacity.
- 34 free neuron slots and 142 free synapse slots are available within
  existing fixed capacity; no new dynamic memory/FP/RNG needed.
- Snapshot v3 controller section already serializes all fixed neuron records
  including persistent `output_q8_8` for Hidden/Output and all synapse records;
  hidden-state continuation across Snapshot restore is technically supported
  by the format within capacity (factory/version policy still needs owner
  decision). Old saved networks restore as stored, no automatic migration.
- Can express exploration drive independent of `supported`, direction
  transitions/cycling, and responses to non-food observations; can be tested
  with exact multi-tick sequence/snapshot/A-B causal tests.
- Core remains simple physics: neural state lives in controller/network, not as
  hidden Core behavior rules.

**Problems/risks**:
- `Network::evaluate` has **one-evaluation delay** for every non-input source
  and **no topological sort**; conventional multi-layer feedforward same-tick
  hidden→output semantics do not hold. Any hidden/recurrent design must use
  explicit delayed-state semantics and tests (existing latency/cycle tests
  document this). If same-tick hidden layers are required, that is an
  evaluator/topology semantics change needing separate approval.
- Without new observations, state still cannot directly know blocked Move
  success, gravity fall, or full 3x3 footprint. It can use `last_intent`
  (commanded direction) and blocker probes, but cannot reliably detect
  side-cell collisions or distinguish `supported=0` free fall from physical
  block; target requirement 4/7 may remain incomplete or need new sensor
  channels/feedback.
- Recurrent dynamics may oscillate/enter attractors; requires careful
  deterministic topology/weights, systematic tests, and acceptance scenarios.
- Changing Factory ID0 in place changes topology/weights/controller hashes/
  known test vectors and old-vs-new behavior; deciding in-place evolution vs
  new factory identity is an owner decision. Snapshot v3 header/factory kind
  currently accepts only 0/1; a new factory identity would require header/
  factory-id/version/hash decision.
- If a new sensor schema is added, header schema fields/Snapshot compatibility
  and old schema migration policy need separate approval.
- Verification/design complexity higher than A; but still bounded fixed
  integer arrays.

**Stage 06 fit**: strongest fit for real neural behavior and long-term causal
acceptance, provided owner accepts delayed feedback semantics, fixes the
observation contract (existing inputs vs approved sensor/feedback additions),
and approves Factory ID0 identity/Snapshot policy.

### 5.3 Option C — Explicit locomotion state machine

**Mechanism**: introduce explicit states such as Explore, Approach, Eat,
Recover/Rest, Escape/Obstacle response; choose/transition state in Core,
controller wrapper, or Desktop; state modifies or overrides neural output.

**Potential benefits**:
- Deterministic, easy to make explicit exploration/approach/recovery/escape;
  simple diagnostics if state exposed; can solve immediate stop/loop issues
  with small, bounded logic; low compute if fixed enum per organism.

**Problems/risks**:
- **Who owns the state?** If Core `Simulation` owns behavioral state and
  chooses Explore/Approach/Escape, Core becomes a hidden AI controller and
  conflicts with Stage 06 requirement that real neural network decisions drive
  behavior; network causality can be diluted or bypassed.
- If state persistence is added in Core, Snapshot v3 simulation/world sections
  need new serialized fields/version/state hash changes/migration; if state is
  kept in controller, `NeuralController` serialization/factory/hash contract
  changes and `SimulationSession`/Snapshot v3 controller ownership needs
  design; Desktop-only state would not be production Core behavior.
- Transitions may be hardcoded sensor thresholds/rules independent of weights,
  making "network controls behavior" causal proof weaker; testing must
  distinguish network decision from state machine's decisions.
- If state machine emits actions directly, it risks becoming scripted
  "Wander" inside Core; forbidden fake behavior.
- Requires new diagnostics to expose state; extra Snapshot/embedded decisions
  for little gain over Option B's bounded hidden state (which can represent
  modes internally while preserving neural causal source). Could be useful as
  a controller-wrapper abstraction only if it does not override network and is
  serialized; still not preferred for Stage 06's neural-source goal.

**Stage 06 fit**: weak for preserving neural causality; potentially high
risk of hidden AI/controller semantics. Could be considered only as an
explicit owner-approved behavior-level abstraction if state transitions are
themselves neural outputs and serialized in network state, which collapses
back toward Option B. Not recommended as primary Core architecture.

### 5.4 Option D — Hybrid neural + deterministic locomotion support

**Mechanism**: neural network selects intent/action/direction (and emits
Eat/Move); a bounded deterministic locomotion/support layer (in Core or
controller pipeline) accounts for geometry, Gravity, and physical availability
(e.g., validates full 3x3 placement, selects a feasible alternative when the
neural target direction is physically blocked, continues exploration when
network yields no feasible Move, reports fall/blocked status). Boundary and
fallback rules must be explicitly specified; ideally support layer never
selects an action that contradicts neural intent without transparent
diagnostics.

**Potential benefits**:
- Can directly use existing `World::can_place_body`/full geometry and Gravity
  knowledge that the network currently cannot observe, avoiding new sensor
  schema for side footprint/partial support/fall blocked vs free; deterministic
  and cheap; could be delivered with minimal changes in tick/diagnostics.
- Can satisfy continuity/recovery/obstacle scenarios quickly while keeping
  network as high-level intent source, if fallback is narrowly scoped (e.g.,
  only resolve physically impossible selected direction, never replace
  neural-selected action kind/target or hide behavior).
- Could be stateless per tick (no Snapshot format change to existing 3D/HS
  fields) if support decision derives from current World + neural command +
  sensors, though behavior/hash results change; diagnostics can expose
  `requested neural command` vs `substituted Core command` separately
  (non-serialized fields analogous to Action/Gravity diagnostics).

**Problems/risks**:
- **Hidden Wander risk / causality**: if deterministic support chooses an
  alternative direction or exploration direction when neural outputs are zero,
  Core is making behavioral decisions; weights/topology causal proof can be
  undermined. Need strict contract: network must still choose direction/action
  in accepted cases; fallback must be deterministic, bounded, documented, and
  testable; A/B weight changes must still visibly change behavior.
- If support logic needs memory (e.g., remember failed directions across ticks,
  persisted exploration direction), new persistent state is needed in Core or
  controller, requiring Snapshot v3/state hash/version/migration decisions.
  Stateless fallback can still repeatedly choose an alternative and loop
  unless deterministic scan/rotation/choice rule is carefully designed.
- Semantic changes to `ActionCommand`/diagnostics: if Core changes the executed
  direction after Controller, Neural Intent vs Core Command no longer strictly
  match; diagnostics must distinguish requested vs actual; existing tests
  assert equality of neural intent and command and will need explicit contract
  update. Application of `World::can_place_body` inside support may duplicate
  Move-phase validation; must keep single source of truth and avoid
  double-stabilization/ordering differences; structuing support as a query
  before/coupled to Move phase must be designed carefully.
- Scope creep: deterministic support for exploration/falling/recovery can
  become a full locomotion AI; owner must limit it and decide whether this is
  acceptable at all (owner question 5).
- `supported=0`/blocked/falling semantics need explicit rules; if support
  silently treats unsupported as "falling" or overrides Gravity, it can create
  visual/behavioral contradictions.
- If new diagnostic fields/substitution state are serialized or influence
  hash/behavior, Snapshot/version changes; non-serialized read-only diagnostic
  fields can avoid format changes.
- Still needs neural design for Food/Plant target approach, tie behavior,
  exploration goal switching; hybrid only fixes physical support/continuation.

**Stage 06 fit**: potentially practical transitional layer for geometry/
recovery, but only if owner explicitly approves deterministic support and
accepts a documented neural-intent vs Core-command boundary; as primary
architecture it risks looking like hidden scripted AI. Not recommended as the
sole long-term design; can be a bounded optional enhancement after/alongside
Option B if the owner prioritizes quick robust locomotion and accepts
transparent fallback rules.

### 5.5 Comparison summary

| Criterion | Option A Stateless continuous | Option B Stateful neural | Option C Explicit state machine | Option D Hybrid neural + deterministic support |
|---|---|---|---|---|
| Real neural source for direction/action | Yes | Yes (strongest) | Weakened/ambiguous | Yes for intent; fallback can dilute |
| Basic continuous exploration (no food) | Possible if policy changed; weak at `supported=0`/obstacles | Strong if recurrence/drive designed | Strong | Strong |
| Memory to avoid repeated failed action | No (except existing `last_intent` hint, not outcome) | Yes (hidden/feedback, needs observation design) | Yes (state machine), but hidden AI risk | Only if fallback state/logic; stateless can still loop |
| Full 3x3 geometry / partial support / fall awareness | Not from current sensors | Needs new observations or delayed feedback inputs | Core state could access World, but hidden AI | Can use Core `can_place_body`/World directly |
| Gravity independent | Yes | Yes | Yes | Yes (must not override/bypass Gravity) |
| Deterministic/fixed memory/no FP/no heap | Yes | Yes within existing fixed arrays | Yes but state/serialization decisions | Yes (stateless variant; stateful needs serialization) |
| Topology/weights change required | Usually yes (policy/bias/weights; maybe synapses if using new inputs) | Yes (hidden/feedback/topology and weights) | Maybe not, but behavioral rules hardcoded | Maybe network unchanged or minimal; deterministic logic added |
| New sensor schema needed for full target? | Likely yes for full obstacle/fall | Likely yes unless D feedback or limited scope | No (Core sees World) but AI risk | No for geometry if Core query; diagnostics/contract needed |
| Snapshot v3 format/version | Format no if same capacity/schema; hashes/known vectors change; old networks as-is | Format already supports hidden/output state within capacity; in-place ID0 no format change but hashes change; new factory needs header/version decision | Likely new persistent Core state/version/hash change | Stateless no format change; stateful/fallback memory needs version/hash decision |
| Embedded cost | Minimal fixed arrays | Minimal within existing 128/192; evaluate already fixed loops | Small state if not serialized; but controller risk | Small stateless logic; bounded queries |
| Owner/Stage 06 risk | Might not meet requirements 4/7 | Design/test complexity; needs observation/feedback decisions | Hidden AI controller; weak neural causality | Hidden Wander/fallback risk; intent-command divergence |
| Overall fit | Useful experiment/ablation, insufficient alone | **Recommended primary direction** | Not recommended | Optional bounded support only if owner approves; not sole primary |

---

## 6. Recommended architecture (conditional, not approved)

### 6.1 Recommendation

**Recommend Option B — stateful neural behavior — as the primary architecture
direction for Stage 06 neural exploration/locomotion**, with an explicit
observation/feedback contract decided by the owner before topology/weights are
fixed.

Rationale:

1. It preserves the Stage 06 requirement that the production neural network is
   the real source of directional/action decisions; Core remains physics
   (`Move`/`Gravity` checks) rather than becoming a hidden behavior controller.
2. The existing infrastructure already provides bounded hidden/recurrent
   mechanics: 34 free neuron slots, 142 free synapse slots, fixed-capacity
   arrays, deterministic Q8.8 evaluation, persistent hidden/output state, and
   Snapshot v3 controller records that include persistent `output_q8_8` for
   all neuron kinds. This makes Option B feasible without new dynamic memory
   or non-deterministic elements, and without necessarily changing the
   Snapshot binary layout if topology stays within capacity/schema.
3. It can provide the missing exploration drive/memory (continuation after
   Food signals disappear, avoiding pure one-tick statelessness) while keeping
   network weights/topology causally testable via A/B experiments.
4. Options C/D carry higher risk of hidden Core behavior/scripted fallback and
   weaken the causal claim "network weights determine behavior"; Option A
   alone cannot reliably satisfy target requirements 4 and 7 with current
   observations.

**Important qualifications**:

- This recommendation does **not** choose hidden count, topology, weights,
  activation choices, or output encoding. Those require separate owner
  approval, calculations, and A/B/snapshot tests.
- A stateful network still needs usable observations. If current 80 inputs are
  frozen, Option B can use existing unused channels (`last_intent`, freshness,
  ratios, additional blockers) but cannot observe full 3x3 footprint,
  blocked-Move success, Gravity fell, or `supported=0` blocked-vs-air. The
  owner must choose between:
  (a) an approved minimal observation/feedback extension (new inputs in a
      new schema or explicitly approved semantic additions; new Snapshot
      schema/format/hash decision), and/or
  (b) a **bounded** Option D deterministic support/filter for physical
      feasibility only, with transparent requested-vs-actual diagnostics and
      no hidden exploration fallback; or
  (c) accepting a narrower target where stateful neural behavior uses only
      existing observations and full obstacle/fall feedback remains future
      work.
- Option A can be retained as a controlled ablation/baseline experiment to
  measure how much continuous drive alone achieves before adding hidden state;
  it should not be treated as satisfying the full target contract.
- Option C is explicitly not recommended as a Core-hidden state machine; if an
  explicit mode abstraction is desired, modes should be represented in
  serialized neural state/controller output with clear causal mapping, not
  hardcoded Core actions.
- Gravity remains fully independent and authoritative in all cases; no option
  may let the network, state machine, or support layer bypass Move/Gravity
  collision checks or duplicate Gravity.

### 6.2 Conceptual target flow under Option B (no implementation yet)

```text
World → gather_sensors (existing + owner-approved observation contract)
→ encode_sensors
→ Network::evaluate (fixed-capacity Q8.8; hidden/recurrent delayed state if
   approved; no heap/FP/RNG)
→ decode_action (deterministic unique-positive rules; any tie/None rule
   explicitly designed/tested)
→ ActionCommand
→ Core Move/Interaction/Gravity/Physiology (authoritative, unchanged)
→ read-only diagnostics: Neural Intent, Core Command, Action Result,
   Gravity Result, plus any approved observation/state diagnostics
```

The design must decide, per owner answers, whether exploration drive is
encoded as persistent hidden/output feedback independent of `supported`, how
the network represents prior direction/blocked/fall information, and how
Food/Plant approach vs immediate Eat is represented. No weights are proposed
here.

---

## 7. Snapshot v3 and state hash consequences by option

### 7.1 Baseline facts (current, must not be silently changed)

- Snapshot v3 controller section has fixed capacity for 32 slots, 128 neuron
  records per slot, 192 synapse records per slot; each neuron record includes
  `id`, `bias_q8_8`, persistent `output_q8_8`, kind, activation, channel,
  flags; each synapse record includes ids/endpoints/weight/flags/reserved.
  `kV3ControllerSectionSize` is fixed, independent of active counts.
- Header `input_schema_version`/`output_schema_version` must be 3/3 for v3;
  `factory_kind` accepts only 0 (build_default_network / schema3 default) or 1
  (build_default_network_schema2 / schema2 historical); anything else is
  `UnsupportedFactory`.
- `Network::evaluate` persistent hidden/output outputs are restored by
  Snapshot v3 automatically when present; old saved networks restore their
  stored records without automatic migration/rebuild.
- `NeuralController::state_hash`, `state_hash_v3`, `Simulation::state_hash_v3`
  and session hash include controller records/output states and factory
  kind/seed; changing Factory ID0 topology/weights/hidden outputs changes
  these hashes/known vectors for new binds; old snapshots restore old bytes
  and hashes.
- Any behavior change also changes resulting World/physiology/positions/hash
  values; baseline tests B1/B2/B3 will need explicit contract updates where
  intentional new behavior replaces old behavior, while retaining all
  determinism/Snapshot structural invariants.

### 7.2 Per-option implications

| Option | Snapshot v3 binary/version | `state_hash` / known vectors | Old saved schema3 networks / migration | New schema/factory identity |
|---|---|---|---|---|
| **A Stateless** | No format/version change required if schema3 stays same and topology/weights fit current 128/192 fixed records; section already serializes all input/output/synapse records. Behavior changes will change bytes/hashes. | Controller/session hashes and any hardcoded known vectors change for newly bound Factory ID0; empty-controller constants may remain if unbound. | Old saved networks restore as stored, no automatic migration; they continue old behavior unless a deliberate migration/version process is approved (migration prohibited without owner decision). | No schema/factory extension required for weight/bias changes within existing channels; adding new input semantics should not abuse reserved index39 without decision. |
| **B Stateful neural** | Binary layout already supports Hidden/Output persistent `output_q8_8` and up to 128/192 records within fixed section; **no format change required** if evolving ID0 within schema3/capacity and hidden outputs serialized. **New factory identity** would hit header factory_kind<=1 / UnsupportedFactory and requires header/factory-id extension plus version/hash/compatibility decision. New sensor schema would require schema fields/Snapshot compatibility/version decision. | Hidden topology/weights/persistent outputs alter controller/session hashes and default bound-network vectors; empty-session known vectors unaffected; must update affected tests/evidence with explicit owner approval. | Old schema3 snapshots restore old stored topology/outputs and keep old behavior; no automatic migration/rebuild (per existing test policy). | Best compatibility if evolve schema3 ID0 in place, but owner must approve in-place ID0 topology/weights evolution; new ID or new schema requires explicit Snapshot/version decision. |
| **C State machine** | If persistent behavioral state is stored in Core Simulation/World or controller, existing sections/fields have no place for it; requires new serialized fields/new Snapshot version/state hash change/migration policy. If state is only transient per tick, no persistence but no memory benefit; if stored by reusing unrelated fields, unacceptable hidden encoding. | Persistent state affects state_hash_v3/session hash; new version/hash semantics needed. Transient stateless FSM only changes behavior/hash results. | Old snapshots lack state; migration/version policy required. | Likely new Snapshot version/state hash decision; may not need new factory only if no network change, but causation weaker. |
| **D Hybrid** | Stateless per-tick support uses existing World/geometry/neural command; no new persistent state -> Snapshot binary layout/version can remain unchanged (diagnostics non-serialized), behavior changes hashes/results. If support needs persistent prior-attempt/fallback state or new Core fields, requires Snapshot version/state hash/migration decision. | Behavior changes resulting World/physiology/hash; controller hash unchanged if network unchanged; diagnostics non-serialized can preserve hash contract. If ActionCommand substitution stored only in non-serialized diagnostics, no controller/session hash field addition, but Core command/result semantics change needs tests. | Old saved networks restore unchanged; behavior of restored session under new Core support logic may differ from pre-change build (cross-version behavior compatibility policy must be decided; not automatic migration of network). | No new schema strictly required for geometry fallback because Core World has it; however transparency diagnostics/semantics need explicit Core API/diagnostic decisions and may require new contract; no hidden state allowed unless approved. |

No Snapshot/state hash change is made in Stage 06.3-C. Any future implementation
must stop and obtain explicit owner decisions on in-place Factory ID0 vs new
factory identity, schema additions, Snapshot version/migration, and known-hash
updates before touching serialization or hashes.

---

## 8. Embedded cost and constraints

Current fixed infrastructure (`core/include/neuralworld/neural_network.h`,
`core/src/neural_network.cpp`, controller/simulation headers):

- `Network` stores fixed arrays: 128 `Neuron` records and 192 `Synapse`
  records per organism controller slot; 32 controller slots exist in
  `NeuralController`. Active counts do not change the array allocation.
- `Network::evaluate` already loops over the fixed 128 neuron and 192 synapse
  arrays (with quick active checks), uses fixed local stack arrays of 128
  `int32` accumulators and 128 `NeuralValue` next outputs; no heap, no
  dynamic containers, no floating point, no RNG, no OS/filesystem.
- Factory ID0 currently has 94 neurons/50 synapses; 34 neuron slots and 142
  synapse slots are free. Adding Hidden/recurrent wiring within those limits
  does not enlarge `Network` storage and keeps fixed short evaluation loops
  bounded by existing maxima; active-synapse/hid computation increases
  per-tick integer operations but remains bounded and deterministic.
- `Simulation` staging arrays are fixed (Sensors 32, ActionCommand 32, flags,
  Gravity entries <=32); Gravity phase uses fixed <=32 insertion sort, no
  heap/FP/RNG.
- Snapshot v3 controller section size is fixed by fixed 32 slots/128/192
  records regardless active topology; evolving topology within schema3
  capacity does not increase serialized per-slot capacity (section bytes remain
  fixed; CRC depends on contents). Additional Core persistent state outside
  existing records would increase Snapshot bytes/version complexity.
- ESP32-C6 target: integer Q8.8, fixed capacities, deterministic slot order,
  no dynamic allocation/FP/RNG wall-clock in Core hot path. Larger active
  networks within fixed 128/192 bounds trade extra integer operations for
  capability; no claim of measured MCU timing/RAM is made here; Stage 11 will
  measure. Snapshot I/O and controller struct size already fixed; new schema/
  state fields would add serialized bytes/copy cost if introduced.
- Cross-compiler determinism: GCC (Alpine 15.2.0), Clang (22.1.3), MinGW GCC
  15.2.0 baseline tests/snapshots currently pass 845 Core tests; future designs
  must preserve fixed slot-order evaluation, integer arithmetic, explicit
  deterministic tie rules, and snapshot continuation.

---

## 9. Future acceptance scenarios

These are acceptance scenarios for a future implementation, not implemented or
approved behavior. Each scenario must be tested through the real production
path (`SimulationSession::tick()` / Factory ID0 or approved factory) with
exact coordinates/outputs/World/physiology/diagnostics and, where applicable,
Viewer evidence. For Option B/D decisions that are not frozen, expected
behavior is stated relative to the proposed target and the owner decisions in
§10.

| # | Scenario | Setup | Expected behavior (target, pending §10 decisions) | Required diagnostics / checks | Pass criterion | Core test? | Viewer test? |
|---:|---|---|---|---|---|---|---|
| 1 | Exploration on flat surface without food | Stable Soil floor, supported body, no Food/Plant, many ticks (e.g. >= 20) | Continuous deterministic exploration; no immediate stop; no uncontrolled drift; direction changes/patrol behavior per approved policy | Neural Intent outputs; Core Command/Result; Action `moved`; Gravity `fell=false`; body coordinates; supported=1; energy/fatigue; no Food/Plant changes | Every tick has approved non-None exploration behavior; body remains valid/non-overlap; exact deterministic trajectory; no starvation-unrelated stop | Yes | Yes |
| 2 | Exploration after Food disappears from probe | Food in probe, Eat it or remove via earlier slot; keep body supported | After Food gone, no Eat no-op; network switches to exploration and moves; no stuck zero output | Ticks before/after; outputs/Eat channel; Action `ate=false`; Core Command Move/Explore; body coordinate changes; counter behavior per Eat rules; energy | Exact transition tick and new movement; no unintended Eat/no-op loop | Yes | Yes |
| 3 | Movement while `supported=0` in free space | Body in open air, no floor, no targets, multiple ticks | Per owner decision: either controlled air exploration (non-None direction, Gravity falls per Core) or explicit no-air locomotion contract (Move None while falling, no hidden fallback) | Outputs/Intent; Core Command; Action `moved`; Gravity `fell`; body coordinates/coordinates delta; supported=0 | Matches approved policy every tick; no contradiction between neural command and Core physics; deterministic | Yes | Yes |
| 4 | Fall and landing | Body in air above Soil; no targets; several ticks | Gravity deterministic fall one cell/tick; no neural bypass; supported becomes 1 after landing; Core/Action/Gravity diagnostics separated | Gravity `fell` true each fall tick then false; body coordinates; supported before/after; Action moved vs Gravity fell; no overlap | Exact fall coordinates/ticks; supported transition observed; Gravity independent of network | Yes | Yes |
| 5 | Continue movement after landing | Same as #4 then tick after landing | Next Sense sees supported=1; exploration resumes via network decision; body moves according to decoded command | Neural Intent after landing; Core Command/Result; Action moved; Gravity fell false; energy/fatigue/age | Non-None approved locomotion on first post-landing tick (or documented intentional rest if decision says so); exact coordinates | Yes | Yes |
| 6 | Obstacle directly ahead | Solid obstacle (Soil/Body/Item/Plant) blocking a preferred movement / full footprint | Network/support avoids repeating blocked direction; picks feasible alternative or explicit no-op with recoverable state; no silent penetration | Probe/full-footprint sensor values (new/existing as approved); Neural Intent; Core Command/Result; `moved=0` on blocked attempt; alternative direction; final coordinates; Gravity fell | No repeated identical blocked Move indefinitely; deterministic alternative or documented state transition; physical invariants preserved | Yes | Yes |
| 7 | Blocked direction and alternative choice | Block one preferred direction by probe blocker and side footprint variants; available other directions | Fallback to a deterministic feasible alternative; distinguish probe-visible blocker from side footprint; no hidden scripted movement outside approved contract | All blocker inputs; Intent/Command/match or substitution diagnostics; Action moved; final coords; Gravity; blockers unchanged | Choice matches approved deterministic rule; no overlap; exact coordinates and diagnostics | Yes | Yes |
| 8 | Narrow passage | Corridor/passage width exactly 3 cells (fits 3x3) and width <3 (does not fit); all nearby cells checked | Fits: body can traverse/pass with full footprint validation; too narrow: no penetration, blocked attempt/alternative/stop per contract | Full-footprint placement, body coordinates, movement outcomes, supported/terrain, no overlap; repeated attempt count/state | Exact pass/block behavior; no clipping; deterministic across seeds/frames | Yes | Yes |
| 9 | Platform with partial support | Body at edge where only 1–2 cells of `y+3` are Soil/OOB, not all three; separated free-air-blocked and actual-fall cases | `supported=0` handled without false assumption: Gravity blocks if physical obstacle, falls only if candidate free; behavior matches approved exploration/obstacle/fall policy; no infinite no-op unseen? | Supported=0; Gravity `fell` false vs true; body coords; Action moved/result; sensor/footprint observations; obstacle unchanged | Exact distinction verified; no `supported=0` implication of falling; deterministic state/action | Yes | Yes |
| 10 | Ledge / drop | Body moves horizontally off a full-support platform edge; with/without residual blocking Soil | Movement off support then Gravity outcome per Core `can_place_body`; if falling, continue/land/explore per approved policy; no Gravity cancellation loop unless intentional/documented | Before/after coordinates; Action moved; Gravity fell; supported transition; outputs/Intent; energy/fatigue; no overlap | Exact per-tick trajectory; no unexpected stall or repeated net-zero cycle; Gravity independent | Yes | Yes |
| 11 | Food in immediate proximity | Food qty1/quantity>1 in probe cell, supported and unsupported variants | Network detects Food, chooses Eat/approach behavior per approved decision; if immediate Eat, Food removal/quantity decrement, energy gain, counter per rule; no movement stall beyond approved behavior; after food gone continue | Outputs Food/Eat channels; Intent; Command move/action; Action ate/moved; Food identity/quantity/removal; energy; counter; body coordinates; Gravity | Exact consumption/state transition and post-Eat behavior; Intent alone never counted as success | Yes | Yes |
| 12 | Plant in immediate proximity | Edible Stem/Leaf and root-only Plant at probe; full/depleted tissue; supported/unsupported variants | Edible Plant detected/Eat or approach per approved policy; tissue/biomass decrease; energy/counter; root-only no false Eat; depletion/Flora clears overlay; post-event continuation | Sensor plant present/edible; Plant biomass/tissue/overlay refs; Action ate/moved; energy; counter; Gravity; post-depletion transition | Exact Core Plant state/overlay/energy/counter matches; no Eat on root-only; deterministic continuation | Yes | Yes |
| 13 | Food disappears between Sense and Interaction | Two organisms share probe Food or first slot consumes last unit in same tick; reproduce stale-target scenario | Later organism's Interaction safely re-resolves target; no double-eat/stale-ID use; no crash/corruption; deterministic no-op with documented counter/result; post-tick behavior per approved policy | Sensor snapshot vs Interaction target; Action ate; counter; Food removal once; energy; Global inventory ownership; hashes/invariants | Exactly one consumption; later Eat no-op safely; deterministic state; no stale target access | Yes | Optional log/Viewer |
| 14 | Repeated unsuccessful Move | Body enclosed/fully blocked on all candidate directions for many ticks; with/without visible probe blockers | Does not endlessly repeat identical failed action without considering alternatives; either deterministic alternative attempts/state change/recalled failure or explicit bounded no-op with diagnostics; no hidden memoryless loop | Full-block sensor/observed attempts; Intent/Command; Action moved=0; state/exploration phase if any; tick/energy; potential Owner-approved fallback; body remains valid | Within bounded ticks no infinite identical failed command; behavior matches approved rule; deterministic; diagnostics explain failure | Yes | Yes |
| 15 | Snapshot/restore mid-exploration | Execute several exploration ticks, write full Snapshot v3, restore to fresh session, continue both | If design uses Hidden/recurrent/persistent network state, snapshot restore preserves topology/output/hidden state; both sessions follow identical future trajectories/actions; hashes match; no migration surprises | simulation_hash/controller_hash/state_hash/session_state_hash_v3; World/body; plant/item/overlay; phys/counter; persistent outputs/hidden state; Action/Gravity diagnostics after continued ticks | Restore preserves state; identical future ticks/hashes; old saved networks unchanged as stored; format/version policy respected | Yes | Optional snapshot diagnostics |
| 16 | Two identical organisms in identical conditions | Two independent sessions same seed/config/actions, or same session symmetric isolated bodies with documented slot effects; repeated tests | Deterministic identical outcomes for identical state/slot; symmetric slot-1 vs slot-2 differences must be deterministic and documented (no RNG/wall-clock/order-dependence) | Full state/positions/outputs/actions/hashes per tick; slot IDs; uniform counters; diagnostics | Exact equality for identical sessions; deterministic repeat with independent sessions; no undefined ordering | Yes | Desktop replay optional |
| 17 | Long deterministic run (several hundred ticks) | Same setup as #1/#4/#11/#12 plus obstacles; run >=300–500 ticks; identical independent sessions; snapshot replay | No drift/non-determinism; bounded loops/states; accepted behavior remains within contract; performance bounded; hashes/positions/physiology identical; no overflow/undefined behavior | Per-tick or sampled outputs/actions/positions/phys; final and intermediate hashes; Snapshot restore compare; core invariants | All ticks deterministic and within contract; no invariant violation; no unbounded resource/latency; reproducible replay | Yes | Yes (sampled) |

General acceptance rules for future tests:

- Use real production `SimulationSession::tick()` / Factory (ID0 or approved
  new ID); no injected FixedController/DecisionController for network behavior.
- Interact with real Core World/Plants/Items; do not assert only
  `Network::evaluate` or `decode_action`.
- Keep Neural Intent, Core Command, Action Result, Gravity Result, actual body
  coordinates, World/Plant/Inventory state, and physiology separated.
- Never treat `moved=true` as final-coordinate proof; always check actual body
  coordinates; do not treat `supported=0` as proof of falling; do not infer Eat
  success from Intent; check Plant tissue/overlay and Food/energy/counter in
  Core.
- Snapshot v3 format/hash compatibility and deterministic ordering must be
  verified explicitly if topology/state/schema changes.

---

## 10. Owner decisions required before implementation

The following are concrete questions for the owner. No topology/weights/state
is fixed by this document.

### 10.1 Mandatory questions from the task

1. **Continuous exploration**: Should the organism continuously explore space
   until it finds food, and under what conditions may it stop (e.g., complete
   enclosure, exhaustion, resting)? Should exploration be an explicit
   persistent drive independent of current Food/Plant signals?
2. **Movement during falling**: May the organism perform neural-directed
   horizontal/lateral locomotion while `supported=0` / in free fall, or should
   fall ticks be Gravity-only and exploration resume only after landing? If
   allowed, should movement be constrained before/after Gravity in tick order
   (current order: Move then Gravity), and how are air loops/energy costs
   treated?
3. **Internal memory**: Is bounded internal memory required/approved to avoid
   repeated failed actions and preserve exploration direction/target state? If
   yes, should it live in neural hidden/recurrent state (Option B), in
   persistent Core/Controller state (new Snapshot/hash consequences), or is a
   stateless `last_intent`/geometry policy acceptable? What memory duration/size
   is acceptable?
4. **Neural authority**: Must the neural network alone select the direction
   (and action), with Core only validating physical possibility (Option B/A),
   or may Core deterministically substitute/override an infeasible neural
   direction/action (Option D)? If substitution is allowed, what exactly may
   be substituted (only direction among neural preferences, only physical
   fallback, or also choose exploration when network emits None) and how must
   diagnostics expose requested vs executed command?
5. **Deterministic locomotion support**: Is a separate bounded deterministic
   locomotion support/fallback logic acceptable at all? If yes, specify its
   authority boundary, transparency, priority order, and whether it may use
   existing World `can_place_body` geometry without new sensors; if no, the
   network/observation schema must carry the needed capability.
6. **Schema 3 stability**: Must schema3/80 inputs/14 outputs stay unchanged?
   If yes, is wiring existing unused inputs (`last_intent`, freshness, ratios,
   extra blockers) acceptable, and are full footprint/fall/blocked-Move
   requirements allowed to remain out of scope until a later schema decision?
   If a new schema is allowed, what new channels are approved, what
   Snapshot/version/hash/migration policy applies, and must old schema3
   factories remain unchanged? Note current Snapshot v3 only accepts schema
   3/3 and factory kinds 0/1.
7. **Navigation vs exploration**: Is full navigation/pathfinding to Food
   required now, or is stable exploration + local Food/Plant reaction enough?
   Should current immediate probe-Eat behavior stay, or should the organism
   approach/move toward detected Food when it is not directly eatable? How
   should target loss/approach persistence be handled?

### 10.2 Additional decisions raised by the audit

8. **Factory identity and Snapshot/hash policy**: Should future network
   changes evolve Factory ID0 (`build_default_network`) in place within
   schema3/fixed capacity, or introduce a new factory identity? Current
   Snapshot v3 header/controller factory kind only accepts 0/1; a new factory
   requires header/factory-id extension and Snapshot version/hash/compatibility
   decision. In-place ID0 changes default controller/session hashes/known
   vectors; old saved networks restore as stored without automatic migration.
   What old-snapshot compatibility is required?
9. **Observation/feedback contract**: If Option B is chosen, which signals must
   it receive: full 3x3 destination walkability per direction, per-cell/partial
   support, obstacle reasons, previous Move success/failure (blocked flag),
   previous Gravity `fell`/blocked-by-obstacle state, previous direction,
   bounds/surface proximity, target persistence? Which are provided via new
   sensor channels vs Core feedback vs deterministic support query vs derived
   from existing sensors? No free index may be invented; input39 is reserved0.
10. **Tie/None/blocked policy**: What is the desired deterministic behavior
    for equal Plant/weight outputs, all-blocked directions, `supported=0` with
    Gravity blocked, and network output `None`? Should ties use an explicit
    deterministic rule in decoder/network outputs (and if so, change
    `decode_action` semantics or add output bias/structure), or should hidden
    state/weights avoid ties naturally? How should no-op Eat loops be avoided
    while preserving current Eat rules/counter semantics?
11. **Eat/approach semantics**: Should detection of Food/Plant continue to
    trigger immediate Eat (no body movement) as today, or should the network
    first approach/move when target is not directly consumable? Core `Eat`
    currently probes a distance-2 cell and does not move the body; changing
    approach behavior may require separated Move/approach intent and Eat
    action decision, and care not to create Eat/Move oscillation when a target
    disappears from probe.
12. **Diagnostics/Viewer acceptance**: What diagnostics must be added (e.g.,
    requested neural direction vs deterministic fallback reason, blocked-move
    feedback, fall/unsupported state, hidden network state/memory summary,
    `Position changed` net-coordinate correction)? Viewer `Position changed`
    OR discrepancy and missing numeric `supported` field are known baseline
    findings; decide whether they are corrected in a future Viewer task when
    behavior changes. Diagnostics must remain non-serialized or follow the
    approved Snapshot/hash contract.
13. **Embedded budget**: What maximum per-tick CPU/cycles/RAM/latency targets
    are acceptable on ESP32-C6 for a future factory (current fixed controller
    capacity 128/192 already exists; active hidden/synapses add operations),
    and should any new sensor/observation state be measured before decisions?
14. **Regression/compat scope**: Confirm which B1/B2/B3 baseline behaviors
    (current weights/priorities, old saved networks, Factory ID1, Snapshot v3
    layout/hash, `decode_action` ties, old-schema restore) must remain frozen
    vs intentionally changed by an approved new Factory ID/schema; no changes
    to weights/topology should be made without calculations and A/B/snapshot
    test plans.

---

## 11. Proposed sequence of further stages

No implementation is proposed by this document beyond the decision gate.
A minimal, owner-gated sequence:

1. **Stage 06.3-C.1 — Owner Architecture & Contract Decision Gate (design
   only)**:
   - Answer §10 questions; select Option B (or another) and authority boundary
     (neural-only vs bounded deterministic support); decide schema3/schema
     extension, factory ID in-place vs new ID, Snapshot version/migration/hash
     policy, and target acceptance subset.
   - Deliverable: approved design decision record with explicit frozen
     contracts and non-goals; no production code.

2. **Stage 06.3-C.2 — Observation/Feedback & Factory Policy Design (design
   only)**:
   - If Option B requires missing observations, design the exact observable
     contract for full 3x3 geometry/partial support/blocked-Move/fall/previous
     direction/outcome, deciding which are new sensor channels vs existing
     inputs vs Core read-only feedback; define schema/Snapshot/hash/version
     implications and embedded estimates. If schema3 must stay unchanged,
     document which target scenarios remain partially unobservable and what
     bounded Option D support (if approved) would cover.
   - Deliverable: exact sensor/feedback/schema/Factory ID specification with
     no weights fixed and test plan mapped to §9 scenarios.

3. **Stage 06.3-C.3 — Controlled Neural Locomotion Architecture Implementation
   & Core Acceptance (implementation only after explicit approval)**:
   - Implement approved Factory ID0 evolution or new factory identity within
     agreed schema/Snapshot contract; fixed-capacity hidden/recurrent state
     and/or approved support layer; preserve real neural path; no hidden
     scripted Core AI; keep Gravity independent.
   - Core tests: all §9 scenarios (minimum Core tests for #1–#17), exact
     outputs/commands/coordinates/World/physiology/diagnostics, A/B controlled
     weight/topology causal experiments, old saved-network compatibility,
     Snapshot restore/continuation, determinism hundreds of ticks, embedded
     constraints/no heap/FP.
   - Acceptance: target contract met; known baseline tests intentionally
     updated only where approved; all existing non-contract tests green.

4. **Stage 06.3-C.4 — Viewer/Desktop Observability & Windows Acceptance
   (Desktop/evidence only after behavior stabilization)**:
   - Update only approved Viewer/Desktop diagnostics for new observations/
     fallback/hidden state and known diagnostic issues (e.g., `Position
     changed`, explicit `supported`, requested-vs-executed command) after
     separate owner approval; capture real multi-tick evidence; Windows
     MinGW package and manual Windows runtime acceptance checklist.
   - Acceptance: Viewer displays actual Core state and neural behavior for
     exploration/recovery/Food/Plant/Gravity scenarios; no fake/duplicated
     screenshots; Windows runtime verified by owner.

5. **Regression & handoff**: preserve B1/B2/B3 evidence/tests as historical
   baseline; update only tests whose expected behavior is explicitly replaced
   by approved contract; hand off to Stage 06.4/06.5/06.6 as applicable.
   Do not start any phase without owner decision; do not fix weights/topology
   implicitly.
