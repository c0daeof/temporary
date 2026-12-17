# Stage 06.3-C.2.4 — Sensor / Feedback Input Contract

Status: **DESIGN-ONLY RESEARCH — NO IMPLEMENTATION AUTHORIZED**.

Baseline verified directly against the repository: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40`. All pre-existing modified and
untracked files were preserved unchanged. No production code, headers, tests,
CMake, Viewer/Desktop, Factory, topology, weights, sensors, decoder,
ActionCommand, tick order, Gravity, Snapshot v3, state hash, or evidence files
were changed.

Labels:

- **Verified:** directly observed in current repository source/tests.
- **Approved:** explicitly accepted in Stage 06.3-C.1 (ADR-01..08) or
  Stage 06.3-C.2.3.1 (Option D record).
- **Proposed option:** design alternative under consideration.
- **Open / owner decision:** requires explicit owner approval.
- **Recommendation:** non-binding suggestion.

This document does not select final neural input indices/channels, Q8.8 values,
output channels, schema4, Factory policy, decoder versioning, Snapshot v4,
persistence format, feedback timing model, physiological rules, or any
implementation. It also does not authorize unapproved simultaneous combinations
(Move+Eat, Move+Pickup, Move+Drop, Move+Rest, NoMove+Eat, NoMove+Pickup,
NoMove+Drop, NoMove+Rest).

---

## 1. Executive Summary

1. **Current Core produces rich internal state but the neural network receives
   only a narrow subset.** `gather_sensors` fills `Sensors` (directional probes,
   `supported`, `last_intent`, physiology/carry ratios, body_x/y, age/alive),
   but `encode_sensors` maps only 80 schema-3 inputs: OOB/Soil/neighbor probes,
   `supported`, one-hot `last_intent`, energy/health/fatigue/carry ratios, and
   directional item/food/freshness/plant/edible probes. Body coordinates,
   position delta, alive/age, action request/outcome/attempt/failure reason, and
   Gravity result are not encoded.
2. **Existing diagnostics are host-only transient summaries, not feedback
   state.** `ActionExecutionDiagnostics` has `valid`, processed `command`, and
   `moved/ate/picked/dropped/rested` booleans. `GravityExecutionDiagnostics` has
   `valid` and `fell`. Both are cleared at tick start, are not serialized in
   Snapshot v3, and are excluded from state hashes. They omit failure reasons,
   attempts, independent Locomotion/Interaction results, target/cost details,
   body coordinate/delta, support, and eligibility/block causes.
3. **Option D independent intentions are approved only at architecture level.**
   Locomotion Intent and Interaction Intent are independent; directions are
   independent; Core validates/executes independently; results remain separate;
   Core does not choose directions/behavior. Only `Move + NoInteraction`
   (admissibility confirmed) and `NoMove + NoInteraction` (permitted) are
   currently confirmed combinations. All other simultaneous combinations remain
   open; this contract must not assume them.
4. **Current single-command semantics remain the verified implementation
   baseline.** One `ActionCommand{MoveDir move; ActionKind action}` and global
   `decode_action`; Move phase translates only when `action == ActionKind::Move`;
   for non-Move actions `move` is an Interaction direction operand; Rest ignores
   direction; no explicit `NoAction`/`NoInteraction`; action ties/nonpositive
   fall back to `ActionKind::Move`; raw fields can hold movement+action output
   values but current Core executes only one operation type (Eat suppresses
   locomotion). This is verified background, not the approved future decoder
   layout.
5. **A causal feedback contract needs separate dimensions, not one success
   flag.** For a future approved contract, distinguish requested/shape of
   Locomotion and Interaction intentions, Core validation acceptance/rejection,
   attempt/execution, operation-specific results/failure categories, independent
   Gravity result, and final state/delta. Current code cannot reconstruct many
   of these from final state or sensors (blocked Move vs NoMove/non-Move;
   Move+Gravity cancellation; eaten zero-nutrition vs no-op; stale target;
   Gravity no-fall reason; Rest effective vs fatigue-zero no-op).
6. **Timing: current pipeline supports previous-tick feedback only if carried
   or derived; no same-tick neural result consumption exists.** One Decide per
   living organism per tick precedes Move/Interaction/Gravity. Model A
   (previous-tick feedback) matches this single-evaluation causal boundary;
   Model B (same-tick) requires second evaluation/phase reordering; Model C
   (split execution with possible second evaluation) changes evaluation/tick
   semantics and requires owner redesign; Model D (derived final-state only)
   fails to explain many operation causes and current encoder gaps. Non-binding
   recommendation: evaluate Model A as primary causal contract with explicit
   independent dimensions, Model D only as supplemental derived observations;
   no model is selected here.
7. **Feedback persistence must be decided separately from final-state
   derivation.** Current Snapshot v3 serializes controller neuron states
   including persistent `output_q8_8`, but no feedback diagnostics/records.
   Existing `output_q8_8` can hold recurrent neural state (C.2.1) but is not a
   semantically safe authoritative feedback record; a new persistent feedback
   buffer changes fixed v3 layout/validation/hash/version (likely Snapshot v4 or
   versioned extension; not approved). Transient/derived feedback avoids new
   fields but cannot preserve causal event history across restore where final
   state is ambiguous. Snapshot v3 unchanged in this phase.
8. **Gravity and physiology are independent constraints on the contract.**
   Gravity remains independent after Interaction/Flora Update; `supported=0` is
   not proof of fall; Gravity diagnostics report only `fell`, no reason/support/
   eligibility. Current Physiology applies Interaction/Rest action cost only
   when `moved==0`, and `advance_physiology` applies movement/fatigue branch
   over Rest recovery when `moved`; simultaneous physiology/cost policy for
   unapproved combinations is open. Final physiology values do not reveal
   which operations/costs occurred; explicit causal feedback or approved
   policies are required.
9. **Factory/schema compatibility is unresolved until C.2.5.** Factory ID0
   remains schema3 80 inputs/14 outputs, 94 neurons, 50 synapses; Factory ID1
   remains schema2 64/14, 78 neurons, 0 synapses. Feedback inputs beyond current
   encoded information require new channel/schema/factory/output compatibility
   decisions; old networks cannot receive new inputs without schema/topology
   changes. Old Bound Controllers restored from Snapshot v3 use saved topology/
   outputs; global decoder changes can reinterpret them. No Factory/schema/
   decoder/version decision is made here.
10. **Deliverable is a contract framework and decision register, not an
    implementation.** It defines semantic dimensions, vocabulary, timing models,
    persistence/compatibility trade-offs, physiology/Viewer analysis, and a
    deterministic acceptance scenario matrix for future implementation once
    owner decisions are made.

---

## 2. Scope and Frozen Decisions

### 2.1 Approved constraints inherited from C.1 and C.2.3.1

- **ADR-01 Neural authority:** Neural network remains sole source of behavioral
  decision; Core gathers observations, validates intents, executes permitted
  operations, applies physical constraints, produces results/feedback. Core
  must not choose replacement behavior, hidden Wander, automatic movement on
  NoMove, or implicit state machine.
- **ADR-02 perception/decision/execution feedback:** three-part contract;
  requested direction/action, execution results, `moved`, Gravity `fell`, and
  final coordinate delta are distinct facts and must not be merged. Exact
  fields/indices/format remain open.
- **ADR-03 continuous exploration:** neural intent generation must not depend
  exclusively on Food presence or `supported==1`; intent principle does not
  grant physical execution during falling or Core exploration.
- **ADR-04 Locomotion/Interaction separation:** approved separation principle;
  Option D now accepted as direction (C.2.3.1): independent Locomotion and
  Interaction intents, independent directions, independent Core validation,
  separate results; exact channels/decoding/combination permissions open.
- **ADR-05 stateful neural behavior:** Option B stateful neural behavior primary
  direction; exact topology/weights/initialization open; recurrent state must
  not silently become Core feedback storage.
- **ADR-06 Gravity:** independent Core phase; `supported=0` not proof of fall;
  horizontal locomotion during actual falling remains OPEN (G1/G2/G3
  alternatives); Core no direction choice.
- **ADR-07 deterministic support:** Core geometry validation only; no hidden
  substitute direction/exploration; any deterministic support requires separate
  approval.
- **ADR-08 embedded constraints:** C++17, fixed capacity, integer-only
  deterministic hot path, no heap/float/RNG/wall-clock in Core hot path,
  deterministic iteration order; capacities128 neurons/192 synapses/32
  controller slots and current Factory ID0 94/50 are constraints, not auto
  permission to use free slots.
- **C.2.3.1 Option D record:** Locomotion Intent direction/NoMove with no
  Interaction direction; Interaction Intent type/NoInteraction with own
  direction when directional; non-directional operations no artificial
  direction; directions independent; Core independently validates both intents;
  result of one does not substitute/replace the other; failure of one does not
  by itself auto-cancel the second (exceptions/physical constraints open).
- **Combination statuses (C.2.3.1 §3):** only Move + NoInteraction (admissibility
  confirmed) and NoMove + NoInteraction (permitted) confirmed. NoMove+Eat,
  Move+Eat, Move+Pickup, Move+Drop, Move+Rest, NoMove+Pickup, NoMove+Drop,
  NoMove+Rest require separate confirmation. This contract does not infer
  permission from Option D.
- **Tick order baseline:** `Preflight → Environment derivation → Sense → Decide
  → Validate ActionCommand → Move → Interaction → Food Decay → Flora Update →
  Gravity → Physiology → Death Marking → Removal → Diagnostics → tick_count++`.
  No reorder authorized.
- **Snapshot/no-change constraint:** Snapshot v3, state hash, Factory ID0/ID1,
  decoder, sensors, ActionCommand, tick order, Gravity, physiology, tests, and
  Viewer are unchanged in C.2.4.

### 2.2 What this document may define vs what remains owner-reserved

This document defines a **conceptual semantic contract**: dimensions, meanings,
timing possibilities, persistence trade-offs, requirements, risks, and
acceptance scenarios. It does **not** define final channels/indices, Q8.8
thresholds/values, output neurons, topology, weights, schema4, Factory policy,
decoder implementation, Snapshot v4/migration, persistent field layout,
physiological rule changes, simultaneous combination approvals, Gravity policy
changes, or implementation sequence beyond a proposed next order.

---

## 3. Verified Current Implementation

### 3.1 Primary source audit

| Area | Verified file/symbol/line facts |
|---|---|
| Simulation header | `core/include/neuralworld/simulation.h:19-38`: `ActionExecutionDiagnostics` (valid, command, moved/ate/picked/dropped/rested), `GravityExecutionDiagnostics` (valid, fell); `last_action_diagnostics`/`last_gravity_diagnostics`; fixed diagnostic arrays lines ~138-151; comment excludes diagnostics from serialization/hash. |
| Simulation tick | `core/src/simulation.cpp`: `Simulation::tick` starts line1492. Diagnostics reset1493-1501; preflight1504-1547; Environment derivation pre-Sense; Sense1551-1565; Decide1567-1575; command validation after; Move call1595-1596 (`move_phase` line1052); Interaction block around1601-1885; Food Decay; Flora Update ~1887-1890; `gravity_phase` line1422-1490 after Flora; Physiology ~1902-1926; Death marking ~1928-1934; Removal ~1936-1948 (`remove_organism` line867); Action diagnostics population1950-1972; `last_action_diagnostics`1975, `last_gravity_diagnostics`1989; `state_hash`2003; `state_hash_v3`2060. |
| Sensor data/encode | `core/include/neuralworld/sensors.h:29-64` `Sensors` fields; `core/src/sensors.cpp` `gather_sensors` directional probes and `supported`; `core/src/neural_io.cpp` `encode_sensors` maps 80 Q8.8 inputs, `decode_action` line127 current single ActionCommand decoder. |
| Neural controller/network | `core/src/neural_controller.cpp` `NeuralController::decide` returns default `ActionCommand{}` on invalid/dead/failed/eval failure; `evaluate` encode_sensors → `Network::evaluate` → `decode_action`; state_hash_v3 includes controller outputs. `core/include/neuralworld/neural_network.h` / `network.cpp`: capacities128/192, schema1 40/9, schema2 64/14, schema3 80/14, Q8.8 evaluate, one-evaluation delay, `output_q8_8`. |
| Factory | `core/src/neural_factory.cpp`: `build_default_network` schema3 80+14=94 neurons, 50 synapses, Identity/bias0/no Hidden; movement channels0-8, Eat channel10; no positive Pickup/Drop/Rest wiring; `build_default_network_schema2` schema2 64+14=78 neurons, 0 synapses. Build context ignored. |
| Physiology | `core/src/organism.cpp:111-183` `advance_physiology`; `simulation.cpp` Physiology block: `action_cost` nonzero only if `moved[i]==0`; moved branch adds movement cost/fatigue increase; else resting rest recovery/cost; else passive recovery; basal/energy/health/starvation/regeneration/age/death. |
| Snapshot v3 | `core/src/snapshot.cpp`: controller slot fixed4637 bytes, section148384 (32 slots); bound schema accepted2/2 or3/3; factory kind accepted0/1 (`controller_factory_kind_v3`, parse >1 unsupported); neuron records include `output_q8_8`; old schema3 networks restore without migration; inactive canonical validation; diagnostics not serialized; session/simulation/controller hashes verified on restore; staging swap atomic. |
| Viewer | `desktop/src/desktop_main.cpp:407-470` action diagnostics panel; `desktop/src/sim_runner.cpp:464-522` neural intent/output diagnostics and snapshot measure; `desktop/src/sim_runner.h:35-140` diagnostics/snapshot structs. |

### 3.2 Exact tick pipeline verified

1. Initialize/clear diagnostics arrays, reject uninitialized world.
2. Preflight global item ownership/consistency, Active organism ids/physiology/
   inventories/bodies, Plant registry/overlay.
3. Derive `current_environment = environment()` once for Flora Update.
4. Sense all Active living organisms ascending slot via `gather_sensors`.
5. Decide all Active living organisms ascending slot: one `controller.decide`
   call each; collect commands/present.
6. Validate `ActionKind`/`MoveDir` for all living present before mutation.
7. Move (`move_phase`): two-pass validation/apply ascending slots; only
   `ActionKind::Move` updates `intent`/attempts translation; `can_place_body`
   and `move_body` (with `stabilize`) on success; blocked normal no-op.
8. Interaction ascending slot: Rest (fatigue>0 → rested), Eat (ground Food
   priority then carried Food fallback then Plant if no Food + direction),
   Pickup (direction/ground item/inventory/capacity), Drop (direction/first valid
   inventory slot/place_item); deferred item removal and one `stabilize` if
   ground occupancy changed.
9. Food Decay once: ground Food ascending item slot, carried Food ascending
   organism/inventory; freshness decreases; Material untouched.
10. Flora Update using derived Environment: trim/remove zero-tissue segments,
    clear rootless/stemless Plant/overlay, age/regrow/grow, stabilize if
    occupancy changed.
11. Gravity (`gravity_phase`): eligible Active living valid3x3 bodies sorted by
    pre-phase y desc/slot asc; candidate y+1 must pass `can_place_body`; success
    moves one cell down with `stabilize`; Soil/body/item/Plant/bounds block; no
    energy/fatigue/intent/action change; dead-at-start skipped; alive-at-Gravity
    dying in Physiology may fall before removal.
12. Physiology ascending Active living: basal + activity (if moved==0) + movement
    (if moved); energy/health/starvation/regeneration; fatigue increase if moved,
    else rest recovery if resting, else passive; age++; death if health0.
13. Death marking: Active !alive intent=None, no removal yet.
14. Removal ascending Active !alive: body removed, carried items deterministic
    ground drop footprint/ring (unplaceable items lost), inventory clear,
    stabilize, slot freed. Dead-at-start removed here too.
15. Diagnostics populated after Removal for Active living present; Gravity
    diagnostics populated during Gravity. `tick_count_` increments if success;
    failed tick no tick_count increment/no rollback (controller state may have
    changed during Decide).

### 3.3 Current action/decoder baseline facts (not future contract approval)

- `ActionKind`: Move=0, Eat=1, Pickup=2, Drop=3, Rest=4.
  `ActionCommand{MoveDir move=MoveDir::None, ActionKind action=ActionKind::Move}`;
  default `{None,Move}`. No `ActionDirection` type; actual type is `MoveDir`.
- Current `decode_action`: channels0..8 directions `[N,NE,E,SE,S,SW,W,NW,None]`
  require strict positive unique max and channel !=8 else `move=None`; channels
  9..13 map ActionKind via strict positive unique max else default
  `ActionKind::Move`; `kActionThresholdQ8_8=64` declared but unused; no schema/
  factory/version parameter. Groups decoded independently but Core Move phase
  only executes when `action==Move`; otherwise `move` is Interaction direction
  operand. No explicit NoInteraction/NoMove enum; current ties/default can
  trigger Move if movement group positive. This baseline must be distinguished
  from future independent Locomotion/Interaction decoder requirements.
- Current diagnostics:
  - `ActionExecutionDiagnostics`: valid, command (processed ActionCommand),
    moved/ate/picked/dropped/rested; populated for living survivors only;
    cleared tick start; no failure reason/attempt/interaction direction/target/
    costs/coords/delta/support; transient/non-serialized/non-hashed.
  - `GravityExecutionDiagnostics`: valid, fell; populated during Gravity for
    processed Active living; dead-at-start invalid; alive-but-dying-in-Physiology
    can transiently remain valid/fell after same-tick removal; no eligibility/
    no-fall reason/support/delta; transient/non-serialized/non-hashed.
  - Viewer `Position changed` is computed as `execution.moved || (gravity.valid &&
    gravity.fell)`, not actual net coordinate delta; it cannot show cancellation
    or support/blocker reasons and has no separate new-intent/feedback fields.

### 3.4 Current persistent state and hash baseline

- Snapshot v3 controller slot fixed4637 bytes (`29 +128*12 +192*16`), 32 slots
  =148384 bytes; neuron `output_q8_8` serialized; inactive neuron canonical
  output0; bound controllers schema2/3, factory kinds only0/1; old saved schema3
  networks restore as stored without migration; restore validates all hashes and
  swaps staging atomically.
- `NeuralController::state_hash_v3` includes factory kind/seed, slots binding/
  state/organism, active counts/revision/schema, all neuron fields including
  `output_q8_8`, all synapse records. Session v3 hash composes simulation+
  controller hashes; diagnostics excluded. Simulation state hash includes
  world/body/items/organism physiology/intent/counter/tuning/tick count etc.
- Transient diagnostics arrays (`action_diagnostics_`, `gravity_diagnostics_`)
  are not serialized, not in hashes, cleared at tick start; no feedback record
  exists.

---

## 4. Current Sensor Inventory and Sensor/Feedback Boundary

### 4.1 `Sensors` fields vs encoded neural inputs (verified)

| `Sensors` field | Gathered source | Encoded into schema3 inputs? | Current relevance / causal limit |
|---|---|---|---|
| `terrain[8]` (-1 OOB,0 Empty,1 Soil) | Direction probe cells at center+2*dir | Yes: 0..7 OOB=256, 8..15 Soil=256; Empty0 | Current local perception, not causal history; plants/items/bodies handled separate channels |
| `neighbour_body[8]` | Other active body at probe | Yes: 16..23 =256 if present | Current occupancy; does not reveal earlier Move/collision result or exact body id |
| `item_present[8]` | Ground non-carried item at probe | Yes: 40..47=256 if present | Current world; no attempt/outcome/target id |
| `item_is_food[8]` | Ground item is Food category (`gather_sensors` sets flag; encode emits 256 when food) | Yes: 48..55=256 if food | Current, not eaten result/cause |
| `item_freshness[8]` | Ground item freshness normalized 0..255 | Yes: 56..63 normalized Q8.8 | Current freshness; conflates decay/eat/flora timing; no state change event |
| `plant_present[8]` | Selected live Plant segment at probe | Yes: 64..71=256 if present | Current local Plant; no eaten/removed/regrown cause |
| `plant_edible[8]` | Selected segment non-root available normalized | Yes: 72..79=256 if >0 | Current; no interaction result/attempt |
| `body_x`, `body_y` | Current body coordinates | **No** | Present in Core/Snapshot; omitted by encoder; needed for position delta/final position but current absolute only, not previous/delta |
| `supported` | `below_left && below_mid && below_right` all `is_solid` (Soil/OOB) | Yes: 24=256 if supported | Current derived condition, not `fell`/Gravity result; obstacle bodies/items/Plants not solid |
| `last_intent` | `Organism::intent` (last Move intent; updated only ActionKind::Move) | Yes: 25..33 one-hot | Not current action intent/ActionCommand/Interaction intent/result; stale for non-Move actions |
| `energy`, `max_energy` | Organism physiology | Yes: 34 ratio Q8.8 | Current final physiology; not cause/cost detail |
| `health`, `max_health` | Organism physiology | Yes: 35 ratio Q8.8 | Current final health; damage/starvation/death cause absent |
| `fatigue`, `max_fatigue` | Organism physiology | Yes: 36 ratio Q8.8 | Current final fatigue; movement increase/rest/passive recovery cause conflated |
| `carried_mass`, `max_carry_mass` | Inventory sum vs tuning | Yes: 37 ratio Q8.8 | Current carry context; item identities/cause absent |
| `carried_items` | Count inventory | Yes: 38 ratio to kInventoryCapacity Q8.8 | Current count ratio only; no item identity/kind/target result |
| `age_ticks` | Organism physiology age | **No** | Present in Core/Snapshot; not encoded; no age-based feedback |
| `alive` | Organism physiology alive | **No** | Living organisms only decide; dead/removed no next eval; not encoded |

`encode_sensors` (schema3 80 inputs) mapping verified:
`0..7` OOB, `8..15` Soil, `16..23` neighbor_body, `24` supported, `25..33`
last_intent one-hot, `34..38` energy/health/fatigue/carried_mass/carried_items
ratios, `39` reserved forced0, `40..47` item_present, `48..55` item_is_food,
`56..63` item_freshness, `64..71` plant_present, `72..79` plant_edible.
`encode_sensors` always fills the 80-value schema3 `NeuralInputs` array
(`kNeuralInputChannels == kSchema3InputChannels == 80`). Schema2 networks have
64 Input channels and only reference channels0..63 via their Input neurons;
`Network::evaluate` still validates all80 values in the input array, but schema2
resources/unwired upper channels do not affect its synapses/behavior. Do not
change this in C.2.4.

### 4.2 Categorical sensor/feedback boundary

| Category | Existing verified fields/encoding | Missing information | Current-state or previous-tick? | Persistence / transient |
|---|---|---|---|---|
| World/environment sensors | terrain OOB/Soil channels0..15; neighbor_body16..23; item/plant/freshness40..79; supported24 | Full footprint/all 3x3 occupancy/block reason, previous position/world change, environmental cause | Current-state at Sense | Recomputed from World/Plant on each tick; World/Plant persistent via Snapshot but neural inputs not previous-tick feedback |
| Local perception sensors | Directional probe arrays above; body_x/y gathered but not encoded | Body coordinates/delta and age/alive not encoded; current carried item identity/food content not encoded; full local geometry | Current-state | `Sensors` transient per tick (local C++ stack); body/world persisted in Simulation snapshot |
| Organism physiology sensors | energy/health/fatigue/carried mass/count ratios34..38 | Cost breakdown, cause of change, health/death outcome, rest effectiveness, exact action-cost paid | Current cumulative state | Organism physiology persistent in Snapshot; ratios transient encoded inputs |
| Locomotion feedback sensors | No dedicated fields in `Sensors`/encoded inputs; only `last_intent` partial | Requested/decoded Locomotion Intent, Core validation/acceptance, attempt, blocked/geometry reason, executed displacement/no displacement, later Gravity displacement, final delta | Previous-tick feedback; not current observation | Current diagnostics `moved` only transient host; no persistent feedback record |
| Interaction feedback sensors | No dedicated fields in `Sensors`/encoded inputs | Requested Interaction Intent/type/direction, validation/acceptance, attempt, operation-specific result/failure (no target/stale/capacity/invalid), successful/partial/zero-value state change, cost/recovery | Previous-tick feedback; not current local state | Current `ate/picked/dropped/rested` transient host-only; no persistent record |
| Gravity feedback sensors | No dedicated fields; only `supported` current-state input24 and final body position in World not encoded | Gravity eligibility, attempt/test, displacement `fell`, blockage/no-fall reason, final supported state explicit feedback, final delta | Previous-tick physics result; current supported state next Sense | Gravity diagnostics valid/fell transient host-only; no persistent record |
| Final-state observations | World/body/items/Plants persisted; `Sensors` current probes/support/ratios/body_x/y gathered; body_x/y/alive/age not encoded | Previous position for delta, body position not encoded, explicit alive/dead/lifecycle, full final world context, explicit operation results | State-like current observations | Snapshot v3 serializes authoritative state and controller neuron states; not causal history |
| Diagnostic-only information | `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics`; Viewer panel fields | Full dimensions/reasons/coords/delta/separate intents; persistence | Last completed tick host-facing only | Non-serialized, non-hashed, cleared every tick; must not be required deterministic feedback |

### 4.3 Duplication/derivation assessment

- **Keep current environmental sensors as current-state perception**; do not
  duplicate them as feedback sensors unless a causal distinction is demonstrated
  (e.g., previous target/eaten result vs current item absent).
- **`supported` vs Gravity result:** `supported` is a current three-cell
  Soil/OOB condition; `fell`/Gravity result is a previous-tick action outcome.
  They are not equivalent; keep distinct concepts. Final supported state can be
  recomputed at next Sense from final World/body; Gravity displacement/blockage
  cannot be inferred from final supported state alone (e.g., `supported0` may
  fall or be blocked by body/item/Plant; obstacle becomes clear later).
- **Body position:** absolute final `(x,y)` is available in World/Sensors but
  not currently encoded; final state does not include previous position/delta.
  If feedback needs delta/Move-vs-Gravity attribution, either capture
  previous-position/outcomes explicitly or encode absolute position plus
  network memory—semantic limits/opening decisions.
- **Physiology:** final ratios are current cumulative state; they do not tell
  whether fatigue came from Move, whether Eat action cost was suppressed by
  `moved`, whether Rest applied, or whether health changed due to starvation/
  regeneration; causal feedback needs operation outcome/cost semantics if
  behavior depends on cause.
- **Attempt vs final state:** final absent item/Plant, missing inventory item,
  changed position/support/energy can be observed, but cannot distinguish no
  attempt vs stale/no-target/invalid/capacity failure/blocked vs executed
  without outcome vocabulary; avoid unnecessary raw internal identifiers.

---

---

## 5. Locomotion Feedback Contract

### 5.1 Required dimensions (semantic, not channel allocation)

| Dimension | Meaning | Core phase/source (verified current facts) | Why not collapse |
|---|---|---|---|
| Requested Locomotion Intent | Network requested Move(direction) or explicit NoMove (future Option D independent intent; current single ActionCommand/decoder is baseline only) | Controller decision at Decide (current `ActionCommand{move,action}`; future independent intent API open) | Distinguishes intended movement from what Core accepted/executed; Move None/NoMove vs blocked vs non-Move/non-locomotion |
| Decoded/encoded direction or NoMove | Concrete requested direction among 8 or no-move, independent of Interaction direction (future contract) | Decoder/Intent representation (current action group gating; future decoder open) | Needed to evaluate outcome against requested direction and for feedback; not the same as actual displacement |
| Core validation/acceptance | Whether Core accepted the Locomotion command as valid for execution (vs invalid/rejected command/failed tick) | Tick validation / move_phase validation pass; invalid ActionKind/MoveDir errors before Move; current no separate accepted bit persistent | Rejected malformed command is not blocked geometry/no-op; current tick returns error/no completed result; future two-intent validation edge open |
| Execution attempted | Whether Move phase tried geometry for this organism (e.g., `ActionKind::Move` non-None; current non-Move skips Move; NoMove not attempted) | `move_phase` apply: only Move action; `move == None` continues without geometry; non-None calls `can_place_body` | No-attempt/NoMove vs attempted-but-blocked; `moved=false` alone conflates |
| Execution result | Succeeded displacement, blocked/geometry failure, no displacement, or not attempted; optional behaviorally relevant failure class | `move_phase`: `can_place_body` success → `move_body`/`moved=1`; failure → blocked normal no-op `moved=0`; `move_body` stabilizes Soil; current diagnostics `moved` only | Different causes drive different future behavior; must not merge with Gravity/no-op |
| Physical blockage category (if owner needs) | Geometry cause preventing candidate body placement: out of bounds, Soil cell, other active body overlap, ground item, Plant overlay, (validation/invalid state separately); also earlier-organism occupancy/soil stabilization changes | `World::can_place_body` checks bounds, cell Empty (not Soil), no item_at, no Plant overlay, bodies_overlap; current diagnostics exposes none | Final position/sensors cannot reconstruct exact blocker after changes; exposing each internal cause may be unnecessary detail; granularity owner decision |
| Successful displacement | Actual Move phase coordinate change `(dx,dy)` one cell in requested direction; `moved=true`; Move cost/fatigue applies in Physiology | `World::move_body` updates body x/y, stabilizes; `moved[i]=1`; `ActionExecutionDiagnostics.moved` transient | Must be separate from later Gravity displacement and net final delta |
| No displacement | Move not requested/NoMove/not attempted/blocked; `moved=false`; no Move movement/fatigue cost; intent may update for current ActionKind Move | Move phase blocked/None continue; diagnostics `moved=false` | Valid no-op/blocked/NoMove/non-locomotion must be distinguishable at least by requested/attempt/result dimensions; no `action_success` |
| Later Gravity displacement | Gravity phase independently falls body one cell down (`fell=true`) when candidate placeable; not a neural Move result; no Move cost | `gravity_phase` after Flora; Gravity diagnostics valid/fell transient | Gravity may cancel/offset Move or move without Move; adjacency/support cannot identify cause |
| Final position/delta | Body final coordinates after Move+Interaction/Decay/Flora/Gravity; net delta relative to tick start | Final World/body is authoritative and Snapshot-persisted; current neural inputs omit body_x/y/delta; `Sensors` gathers current body_x/y but encoder drops | Absolute final position doesn't give delta without prior position; final position can be same despite Move+Gravity cancellation; needed for outcome analysis depending contract |

### 5.2 Verified current Move cases and feedback gaps

- **Move accepted + succeeds:** current ActionKind::Move, non-None direction,
  valid candidate; `organism.intent` updated; `World::move_body` changes body
  and stabilizes; `moved=1`; Physiology movement energy cost includes base move
  + carried mass + pre-increment fatigue cost; fatigue increases; basal always.
  Current diagnostic command/moved available only transiently for survivors.
- **Move accepted + blocked by geometry:** current `can_place_body` false (OOB,
  Soil, ground item, Plant overlay, other active body overlap/earlier movement
  effects); intent still updated to requested direction; `moved=0`; no Move
  cost/fatigue; tick succeeds. Current diagnostic only `moved=false`; no blocker
  reason; cannot distinguish from Move None/no-Move/non-Move via flag alone.
- **Move None / NoMove:** current `ActionKind::Move`, `MoveDir::None`: Move phase
  sets `organism.intent=None`, no geometry/translation, `moved=0`, no Move cost;
  later Gravity still independent. Current no explicit independent Locomotion
  Intent NoMove separate from default/absence; action-group tie/nonpositive can
  default Move (see §3), so no-op can be accidental unless future decoder/
  absence contract defines explicit semantics.
- **Non-Move action (Eat/Pickup/Drop/Rest):** current Move phase skips entirely
  (`moved=0`, intent unchanged); `command.move` interpreted as Interaction
  direction (or ignored for Rest); current cannot simultaneously execute
  independent Locomotion + Interaction or independent directions (Option D
  future direction; combinations open).
- **Invalid command/rejected:** invalid ActionKind/MoveDir validation returns
  tick error before world mutation; no completed action result/diagnostics;
  controller may already have advanced during Decide; failed tick not blocked
  outcome. Future two-independent-command validation behavior if one invalid is
  owner open.
- **Gravity overlap/cancellation:** Move N succeeds then Gravity S may return
  body to original position; Move E succeeds then Gravity S yields diagonal net
  `(dx,+1)`; Move blocked then Gravity may fall; final position/delta alone
  cannot tell which operations occurred. Need separate Locomotion result,
  Gravity result, final displacement.
- **Earlier organism ordering/soil stabilization:** earlier slots can move
  first/Soil stabilize before later Move; a blocked `can_place_body` for a given
  organism is resolved against current occupancy at its apply turn. Feedback
  must be per-organism actual outcome/order and deterministic; no Core
  replacement direction.

### 5.3 Proposed Locomotion feedback states (semantics only)

For Locomotion, a future contract should conceptually distinguish at least:
requested NoMove vs requested direction; Core accepted vs rejected/invalid;
attempted vs not attempted; executed displacement vs blocked/no displacement;
optional blockage category; executed/blocked result; later Gravity result;
final position/delta. These are semantic dimensions, not final enum/channels;
exact vocabulary in §10 is proposed and owner-reviewable. No single `moved`
boolean is sufficient to satisfy these distinctions. Core never chooses a
different direction on blocked Move; no locomotion during actual falling
policy remains ADR-06 open.

---

## 6. Interaction Feedback Contract

### 6.1 General dimensions (semantic, not channel allocation)

| Dimension | Meaning | Verified current sources/limits |
|---|---|---|
| Requested Interaction Intent | Explicit NoInteraction or action type (Eat/Pickup/Drop/Rest) plus own direction where required; non-directional Rest must not receive artificial direction | Current single `ActionKind` + shared `move`; no explicit NoInteraction; future Option D independent Interaction Intent (channels/encoding open) |
| Interaction direction | Independent direction for directional operations (ground/Plant Eat, Pickup, Drop); absent/irrelevant for carried-Food Eat fallback? (fallback can ignore direction) and Rest | Current `commands[i].move` reused as Interaction direction; body center+2*dir probe at current body position; future independent direction parameter open; no index selection |
| Core validation/acceptance | Valid ActionKind/direction accepted vs invalid/rejected tick/command error; valid no-direction directional operation may be valid no-op current; future independent validation edge open | Tick validation checks action kind/direction; interaction phase checks operation-specific preconditions; current no per-interaction accepted status record |
| Execution attempted | Whether Interaction phase evaluated the selected operation (e.g., Eat lookup/counter even no target; Pickup/Drop with/without direction; Rest fatigue check) | Interaction loop; Eat always increments counter even no target/no direction; Pickup/Drop direction required or no-op; Rest always evaluated/no world change |
| Operation-specific result | Success/failure/no-op/category per operation (Eat ground/carried/Plant/no target/stale/zero nutrition/Plant depleted; Pickup success/no target/full/overload; Drop success/blocked target/empty/no direction; Rest effective/fatigue0) | `ate/picked/dropped/rested` booleans only; no target/reason/category; transient/non-serialized |
| Capacity/invalid target failures | Pickup inventory full/contains/overload/capacity failure; Drop blocked placement; directional missing; invalid/stale target state | Pickup/Drop code conditions; diagnostics only booleans; final ground/inventory state may be unchanged/ambiguous |
| State change / partial/zero-value consumption | Successful item/Plant/Inventory change vs consumed with zero nutrition/energy cap vs no state change (e.g., Rest fatigue0/no-op); Plant removed later by Flora Update; Pickup/Drop state changes | `ate=true` can include zero nutrition/energy cap; `picked/dropped/rested` bool; final state shows effects but not cause/attempt/amount; Food Decay/Flora later alter final |
| Physiological cost/recovery consequence | Eat/Pickup/Drop action costs, Rest energy/recovery, fatigue effects, health/energy changes; exact causes vs cumulative final physiology | Current Physiology action costs charged only if `moved==0`, one precedence branch; final energy/fatigue/health ratios cannot attribute cause; movement branch can suppress rest/action outcomes in hypothetical combos |

### 6.2 Operation-specific contracts

#### Eat

Verified current behavior:
- Direction needed for ground Food/Plant probe; carried Food fallback scans
  inventory without requiring direction. Ground Food priority over carried Food;
  Plant only if no Food consumed and direction valid. Eat always increments
  `uniform_attempt_counter`; nutrition pre-decay `unit_nutrition*freshness/1000`
  added capped; quantity--/remove or Plant biomass/tissue bite; later Food Decay/
  Flora Update/Physiology/Gravity proceed.
- Request/outcomes to distinguish conceptually: Eat not requested/NoInteraction;
  Eat requested but no target/direction; target stale/unavailable due earlier
  Move/Interaction/order; target exists but non-food/non-edible/invalid for Eat;
  ground Food success; carried Food success; Plant success; positive nutrition
  vs zero nutrition (freshness0/truncation) or energy cap (state mutation still
  occurred); Plant depleted/removed later in Flora Update; physiological cost
  occurrence/success; no-op/failed vs successful state change vs partial
  consumption (quantity decremented/Plant bite, zero energy gain).
- Current diagnostics only `ate` boolean (and command) for survivors; no
  attempt/category/value/target/Plant fate/cost; final item/Plant/energy state
  can show some effects but not cause/attempt/zero-nutrition vs failure. `ate`
  true does not equal energy gain; `ate=false` does not mean Eat not requested.
- Required conceptual feedback: requested Eat/direction; accepted/attempted;
  result category/target category (if behaviorally needed) including no-target/
  stale/invalid vs consumed; consumed result with state change vs zero-value/
  energy-cap note if needed; later Plant depletion separate from Interaction
  success; cost/physiology consequence if not derivable; Gravity separate.

#### Pickup

Verified current behavior:
- Requires direction; probe current body center+2*dir; requires ground active
  non-carried item; inventory not full/does not contain; item total mass valid;
  item+current mass <= `base_carry_mass`; inventory add + World::set_item_carried
  success; `picked=true`, ground occupancy changed/stabilize later; Physiology
  pickup cost when moved==0. No direction/no item/carried/full/duplicate/
  overload/capacity failures are normal no-ops, `picked=false`, no pickup cost.
- Conceptual results: NoInteraction/not requested vs Pickup requested; accepted/
  attempted; success (item moved to carried/inventory, mass/count capped
  changes); failure categories no target/no direction/invalid target/full/
  duplicate/capacity overload; final inventory/ground/carry mass; cost paid;
  later Gravity/other organisms effects. Current diagnostics only `picked`
  boolean; no reason/item/capacity; final state may show carried/ground changes
  but no attempt/failure cause.
- Required feedback: requested Pickup + direction; accepted/attempted; success/
  failure category if behaviorally useful; inventory/ground/carry result;
  cost/fatigue consequence; Gravity separate; no artificial Move/NoMove
  coupling.

#### Drop

Verified current behavior:
- Requires direction; selects first valid inventory slot (fixed order, no fallback
  to later slots if first placement fails); target cell must pass
  `World::place_item` (`can_place_item`: in bounds, Empty not Soil, no active
  body, no ground item, no Plant overlay); success removes inventory entry,
  item ground at target, `dropped=true`, ground occupancy stabilize later;
  Physiology drop cost when moved==0. No direction/empty inventory/Soil/body/
  item/Plant/bounds/first-slot failure are normal no-ops `dropped=false`, no
  drop cost; carried item retained.
- Conceptual results: requested/NoInteraction; accepted/attempted; success with
  item/new ground location; failure category (no direction/empty/blocked target
  type/placement invalid); which first inventory slot item (internal detail may
  be unnecessary except behaviorally); ground/inventory result; cost/fatigue;
  later Pickup/Gravity/others; Plant/Soil interactions. Current diagnostics only
  `dropped` bool; no target/item/reason; final state may differ via other phase.
- Required feedback: requested Drop + direction; accepted/attempted; success/
  failure category if approved; ground/inventory state change; cost/fatigue;
  Gravity separate; no Core substitution target/direction.

#### Rest

Verified current behavior:
- No direction needed/ignored; no world/inventory mutation; Interaction sets
  `rested=true` iff fatigue>0 at Interaction time; Physiology when not moved
  charges `rest_energy_cost_per_tick` and applies `rest_recovery_per_tick` if
  rested; fatigue0 `rested=false`/no rest cost/passive recovery branch; basal/
  health/age always. If moved and rested both true hypothetically, current
  `advance_physiology` moved branch takes precedence and ignores rest recovery
  and action cost suppressed if moved; not approved/unhandled.
- Conceptual results: Locomotion intent separate (NoMove or approved combo);
  Rest requested vs no-op/fatigue0 vs effective vs suppressed (if Move
  interaction open); no artificial direction; recovery/cost/fatigue/energy
  consequence vs final physiology (conflated with basal/passive/move);
  Gravity independent. Current diagnostics only `rested` bool transient; final
  fatigue/energy can show aggregate but not cause.
- Required feedback if Rest is network-selectable: requested/effective/no-op/
  suppressed; cost/recovery/fatigue outcome per approved physiology; no fake
  direction; Gravity/final separate.

### 6.3 Interaction feedback common requirements

- Do not infer all interactions share one result enum: Eat has target category/
  zero-nutrition/Plant depletion; Pickup has capacity/load; Drop has target
  placement/first-slot; Rest has fatigue effectiveness/non-directional.
  Operation-specific result payloads/categories are owner design.
- Attempt vs success vs no-op vs failure vs suppressed vs NoInteraction must be
  distinguishable where behaviorally useful; `ate/picked/dropped/rested` flags
  are insufficient as a complete feedback contract.
- Current no simultaneous combinations approved; any interaction-only/NoMove
  behavior depends on owner confirmation table in C.2.3.1 §3. Do not infer
  permission from this contract.
- Interaction result is known at Interaction phase, but final Plant/Food/
  inventory/physiology/body state after Food Decay/Flora Update/Gravity/
  Physiology may differ; keep interaction outcome and final state separate or
  explicitly define completed-tick semantics (open).

---

## 7. Gravity Feedback Contract

### 7.1 Verified current mechanics and diagnostics

- `gravity_phase` after Interaction/Food Decay/Flora Update, before Physiology;
  eligible Active living organisms with valid 3x3 body (dead-at-start excluded);
  fixed stack entries sorted by pre-phase `body.y` descending then persistent
  slot ascending; each candidate `Body{x,y+1,3,3}` tested with
  `World::can_place_body` (bounds, Empty not Soil, no ground item, no overlay,
  no other active body); on success moves one cell y+1 and calls `stabilize()`
  (Soil may move and affect later organisms); no slide/velocity/acceleration/
  falling state; max1 cell/tick; no energy/fatigue/intent/ActionCommand/action
  diagnostics change.
- `GravityExecutionDiagnostics` (`valid`, `fell`): populated only during Gravity
  for processed Active living organisms; no diagnostic for dead-at-start; an
  alive-at-Gravity organism dying in Physiology can have transient valid/fell
  even after removal; not serialized/hashed; no eligibility reason/no-fall
  reason/support/coordinates/delta.
- `supported` in `gather_sensors`: 1 iff all three cells
  `(body.x..body.x+2, body.y+3)` satisfy `World::is_solid` (Soil/OOB); ignores
  bodies/items/Plants. It is a current derived condition at next Sense, not
  Gravity result; `supported=0` can coexist with `fell=true` or `fell=false`;
  `fell=false` does not imply `supported=1`.

### 7.2 Gravity feedback dimensions

| Dimension | Meaning | Current observability | Derivable from final state? | Explicit feedback need / notes |
|---|---|---|---|---|
| Gravity eligibility | Active/living/valid 3x3 body at Gravity phase start (dead-at-start excluded; slot state/cleanup) | `gravity_phase` internal eligibility; no diagnostic reason; dead-at-start no diagnostic | Final state lacks reason; dead-at-start removed anyway; no next eval for dead | Lifecycle eligibility is mostly internal/lifecycle; may need only for diagnostics/tests; no persistent falling state; no velocity |
| Gravity attempt/test | Whether Gravity evaluated candidate downward move for this organism | Every eligible organism receives candidate test; no separate attempted flag | Not derivable from final coordinates/support alone (blocked vs supported) | If reason/attempt needed for feedback, explicit; otherwise `fell` boolean may suffice for behavioral feedback depending owner |
| Gravity displacement | Whether body moved exactly one cell downward due to Gravity (`fell=true`) | `GravityExecutionDiagnostics.fell` transient; body final coordinate in World | Final position alone can confuse with Move/Gravity cancellation/other; final delta needs previous position; support final not proof | Separate Gravity result distinct from neural Move; no energy cost; transient currently; next-tick policy open |
| Gravity blockage/no displacement | Why no fall: supported Soil/OOB, body overlap, ground item, Plant overlay, Soil in destination footprint, world bounds, dead/ineligible | Current diagnostic only fell=false; `supported` sensor only derived Soil/OOB below; no reason | Final state/support/current occupancy cannot reliably reconstruct historical Gravity state/reason after interactions/stabilization/removal | If behavior needs Gravity blocking/support distinctions, explicit category/feedback or sufficient approved state observation; no invent velocities/falling state |
| Final supported state | Whether three below cells are Soil/OOB after all tick effects; current derived sensor next Sense | Computed next `gather_sensors`; encoded input24; not stored as feedback result | Yes, current final World/body determines it; `supported` is current state not `fell` | May be available as final-state observation; do not duplicate unless needed; doesn't reveal Gravity outcome cause |
| Final position | Authoritative final body coords after Move/Interaction/Flora/Gravity | World/body persisted/snapshot; `Sensors.body_x/y` gathered but not encoded; current diagnostics no coords | Yes in authoritative state; not neural encoded; delta needs initial/previous position | Position/delta observations open; separate from Gravity result; body coords could be new inputs/feature if owner approves schema |

### 7.3 Gravity contract constraints

- Gravity remains independent; Locomotion Intent/Core Move Result, Gravity
  Result, Interaction Result, Final State must remain distinct; Gravity
  displacement is not a neural locomotion result.
- `supported` current state and `fell` previous physics outcome must not be
  conflated; `supported==0` not proof of fall; no persistent falling velocity/
  state invented; one-cell deterministic step only.
- ADR-06 remains open; this contract must not authorize horizontal movement
  during actual falling (G1/G2/G3 alternatives open); no tick order/Gravity
  changes.
- Gravity eligibility/attempt/block reason granularity and persistence are owner
  open; not every internal reason must become neural input.

---

## 8. Final-State Observation Contract

### 8.1 Post-tick state available at next decision

Verified lifecycle: after tick completes (or on restore), next tick Sense
gathers `Sensors` from current World/Organism/Plant state before Decide; dead/
removed organisms do not get next Sense/Decide (Removal frees slots). Snapshot v3
serializes authoritative final world/body/items/Plants/organism physiology/
intent/counter/inventory/controller networks. Neural network receives only
`encode_sensors` subset + its persistent internal state.

| Final-state fact | Authoritative location / Snapshot v3 | Current `Sensors` field | Current encoded neural input? | Availability/limits |
|---|---|---|---|---|
| Body position `(x,y)` final | World active Body / Snapshot world section | `body_x/body_y` populated | **No** (encoder drops) | Absolute final position available in Core; previous position not stored; delta not directly derivable; final position may be unchanged due Move+Gravity cancellation |
| Position delta from tick start | Not stored as delta; requires previous position capture/comparison | None | No | Not derivable from final state alone unless prior position state exists |
| Supported state | Derived from final World/body via `gather_sensors` three cells Soil/OOB | `supported` 0/1 | Yes: input24 =256 if supported | Current state only; not Gravity outcome; `supported0` not fall; full 3x3 geometry/blocks not encoded |
| Terrain/local probes | World/Plant/Organism final state | directional terrain/OOB/Soil, neighbor, items/food/freshness, Plant/edible | Yes: inputs0..23,40..79 | Current observations; no attempt/outcome/cause; Sense-time pre-mutation in the tick they are gathered |
| Physiology energy/health/fatigue | Organism `phys` final state / Snapshot organism records | milli values plus max values | Ratios only inputs34..36 (`ratio_q8_8` quantized) | Cumulative final state; no cost breakdown/cause; energy/health/fatigue can be 0; alive not encoded |
| `age_ticks` / `alive` | Organism physiology/Snapshot | `age_ticks`, `alive` available | **No** | Age absent; alive true only for deciding living organisms; dead/removed no next decision; no death cause encoded |
| Inventory / carried mass | World items + Organism inventory / Snapshot | `carried_mass`, `max_carry_mass`, `carried_items` | Mass/count ratios inputs37/38 | No item identity/kind/food content; count/mass ratios quantized; no Pickup/Drop/Eat result cause |
| Local ground items/plant/freshness | World items/Plant/Snapshot | directional present/is_food/freshness/plant present/edible | Yes: inputs40..79 | Current presence/state; no target/consumption/removal/regrowth history |
| Item/Plant final changes | World/Plant/Snapshot | directional probes | Partially encoded current existence/freshness/edible | Eat/Pickup/Drop/Flora/Decay effects visible as state but cause/attempt/value/cost not inferable; plant removed vs never existed ambiguous |
| Gravity/displacement result | Diagnostics transient; final body position World | No Gravity result in Sensors | **No** | Final coordinate/support cannot reconstruct Gravity attempt/fell/block reason; position delta requires previous position |
| Operation requests/results (Move/Interaction) | Not persistent as feedback; current Action diagnostics transient host only | None | **No** | Not reconstructible from final state in general (blocked/no-op/stale/zero-nutrition/cancel/attempt) |

### 8.2 Final-state contract principles vs open decisions

- Final-state observations are state-like facts derivable from authoritative
  saved World/Organism/Plant state; they are not previous-tick causal feedback.
  They may be reused in next Sense/encoding where causally sufficient; do not
  duplicate as feedback unless causal distinction is demonstrated.
- Current encoder omits body position/previous delta/alive/age; if future
  behavior needs these final-state observations as neural inputs, adding
  channels requires C.2.5/owner schema/network decision; no input indices/channel
  count selected here.
- Final state cannot distinguish many causes/attempts; final-state-only feedback
  is limited and may be acceptable only for explicitly accepted subset.
- Authoritative state persistence is Snapshot v3 already; new feedback event/
  history needs separate persistence decision (§11), not assumed.
- Timing: values observed at next Sense are after previous tick complete
  (including Removal) and before current Move/Interaction/Gravity; dead/removed
  organisms do not observe final state; process-local diagnostics not available
  after restore/replay unless persisted/rederived.

---

## 9. Timing and Causal Models

No timing model is selected here. Current pipeline has one `controller.decide`
per living organism per tick before Move/Interaction/Gravity/Physiology; there
is no post-execution neural callback. The models below are evaluated against
that architecture and approved Option D.

### 9.1 Model A — Previous-tick feedback

**Definition:** At tick N, the network receives/observes feedback produced by
tick N-1 (outcomes of tick N-1 actions/physics/final state), while outcomes
produced by tick N become available no earlier than tick N+1 evaluation.

- **Causal ordering:** Clean completed-tick boundary; tick N Decide uses only
  state/outcomes from before tick N mutations plus prior feedback. Outcomes of
  tick N Move/Interaction/Gravity/Physiology/Removal are known after Decide and
  can affect tick N+1 Sense/Decide if stored/derived/encoded.
- **Which outcomes can be known:** All outcomes that are captured during tick
  N phases or derived from saved final state can be available at N+1: requested/
  accepted command/attempt/result/failure categories for Move/Interaction,
  Gravity result, final state/delta if prior position/outcome recorded. No
  outcome of tick N can affect tick N command through this model.
- **Additional network evaluation:** None; one evaluation per tick per living
  organism, matching current architecture and Option D architecture direction.
- **Can distinguish blocked/rejected/no-target/success?** Yes if explicit
  feedback dimensions/state are carried or deterministically derived; no, if
  relying only on final-state sensors (Model D subset). Blocked geometry vs
  rejected invalid command vs NoMove/non-Move; stale/no-target/failure vs
  successful/zero-value Interaction; Gravity fall vs blocker require captured
  dimensions (or enough persistent state) rather than final coordinate alone.
- **Hidden Core decision authority:** No; Core only reports/stores outcomes and
  next network decision uses them. No Core alternate direction/behavior. It does
  require a defined persistent/derived feedback interface, but that is
  observation/state, not behavioral authority.
- **Derived/embedded implications:** Bounded fixed capture/update if explicit;
  no second evaluation, no heap/FP/RNG/clock if integer/bit flags; memory
  overhead depends on feedback record/input encoding; deterministic fixed
  iteration/order required.
- **Snapshot/hash consequences:** If feedback is not derivable from saved final
  state and needed for N+1, it must be persisted/serialized/hashed (new persistent
  buffer/format/version likely; no v3 layout field for it). If derivable from v3
  state, no new record needed but causal semantics limited. Lifecycle
  clear/consume/restore semantics required.
- **Option D compatibility:** High: independent intents evaluated simultaneously
  once per tick; separate Locomotion/Interaction results captured per intent;
  Gravity independent; combinations can remain subject to separate approvals;
  no evaluation count/tick-order change.

### 9.2 Model B — Same-tick feedback

**Definition:** Network receives outcomes from operations executed earlier in
the same tick (e.g., after Move/Interaction/Physics, before a subsequent neural
evaluation/decision in that tick).

- **Causal ordering:** Current single Decide occurs before all mutations; there
  is no same-tick post-action evaluation point. To observe same-tick Move/
  Interaction/Gravity outcome, a second neural evaluation is required after
  relevant phase(s), or Decide/phase order must be restructured (e.g., decide
  locomotion, execute, evaluate interaction, etc.). This changes causal boundary/
  number of neural state transitions per tick.
- **Which outcomes can be known:** Potentially outcomes of earlier phases in the
  same tick if second evaluation is placed after them (e.g., Move result before
  second decide; Interaction before Gravity; etc.). Depending on placement,
  same-tick evaluation may see earlier phase state/world mutations; it cannot see
  phases not yet executed (e.g., Gravity outcome if decide before Gravity).
- **Additional network evaluation:** Yes, at least one additional neural
  evaluation/state transition per active organism depending on phase(s) to
  observe; increases fixed/bounded CPU/neural evaluation cost, possibly encoder/
  decoder passes, and creates two meaningful decisions/state updates per tick or
  a delayed action queue.
- **Can distinguish blocked/rejected/no-target/success?** If explicit outcome
  dimensions are stored/encoded before second evaluation, yes; but rejected
  invalid command currently fails tick before Move, so no subsequent same-tick
  evaluation occurs without redesign. Stale/no-target/success can be captured at
  Interaction; blocked Move result available after Move; Gravity result only
  after Gravity if second evaluation placed after Gravity, but action for that
  tick already over.
- **Hidden Core decision authority:** Risk of semantic authority/coupling:
  Core triggering an extra neural evaluation/phase timing is architectural
  orchestration, not direction choice, but it changes when/how next behavioral
  action is chosen; must not become Core choosing behavior or auto fallback.
  Option D approval did not authorize second evaluations or reordered phases.
- **Derived/embedded implications:** Higher complexity/cost; deterministic if
  fully specified fixed order/state transitions; two evaluations per tick break
  current one-eval-per-tick assumptions/known behavior, controller hash update
  count, energy/action timing, snapshot timing; potential need extra decision
  buffering/action scheduling; embedded budget increases.
- **Snapshot/hash consequences:** Must define snapshot timing within tick,
  state transitions per evaluation, hashes covering intermediate/post-first-
  evaluation state; currently snapshots/tick contracts assume tick-boundary
  state; transient same-tick feedback cannot survive restore; major
  compatibility/version consequences if persisted mid-tick; old baseline/hashes
  altered.
- **Option D compatibility:** Option D does not require same-tick feedback and
  current approved phase order does not provide it; Model B would require
  separate owner redesign/approval beyond Option D, not compatible as-is with
  single-evaluation implementation.

### 9.3 Model C — Split execution

**Definition:** Locomotion and Interaction are evaluated/executed in separate
passes, with a possible second neural evaluation (e.g., evaluate
locomotion/Move, then evaluate interaction using post-Move information/feedback,
possibly before/without a second full action loop).

- **Causal ordering:** Requires defining split phases/evaluation timing and
  whether the second evaluation is optional or always executed; could allow
  Interaction Intent to depend on post-Move result/position within tick, or use
  first evaluation for Locomotion and second for Interaction. Current tick order
  is Move→Interaction after a single Decide; reordering/adding evaluation step
  is not authorized and could affect target/position/Soil/Energy/Gravity
  semantics.
- **Which outcomes can be known:** If second evaluation occurs after Move,
  first-pass Move result/sensors can inform Interaction Intent; if after
  Interaction/Flora/Gravity, other outcomes can be seen; not all outcomes can
  inform the same action that produced them; exact phase split determines
  available facts. A second evaluation after all actions would be Model B-style
  waiting for next action.
- **Additional network evaluation:** Possible second evaluation (one or more),
  likely extra bounded encoder/evaluate/decode per living organism; could be
  conditional (only when Move executed/approved) requiring explicit deterministic
  condition/cost; state updates twice per tick for controller outputs/hidden
  state; snapshot/hash needs reflect intermediate state/evaluation count.
- **Can distinguish blocked/rejected/no-target/success?** Potentially yes for
  first operation result before second decision; rejected invalid command may
  abort tick; Interaction second-pass can see Move result and target post-Move;
  but same constraints for outcomes after second evaluation (Interaction/Gravity
  results not visible until next tick unless more passes). Complexity of
  distinction depends explicit feedback capture.
- **Hidden Core decision authority:** Risk of splitting becoming implicit logic/
  policy if Core decides whether/when to run Interaction evaluation or
  orchestrates behavior; must be purely defined evaluation schedule with no
  Core direction selection/auto behavior. Option D only says independent intents
  validated/executed independently, not split-evaluation/two-decision authority;
  requires explicit owner architecture decision.
- **Derived/embedded implications:** Higher computation/state-transition cost
  than Model A; deterministic if schedule/phase/order fully fixed; conditional
  second eval must be bounded/no heap; two evaluations may double controller
  hash state transitions per tick; energy/fatigue ordering relative Interaction
  needs definition; complex test/acceptance surface.
- **Snapshot/hash consequences:** Tick/state hashes/timing must cover two
  evaluation phases/intermediate state; mid-tick snapshot/restore semantics if
  supported at all; old snapshots/tests known vectors change; persistent
  pending-interaction state may be needed if split across ticks; compatibility/
  version concerns high.
- **Option D compatibility:** Option D does not authorize split execution or
  second evaluation; current phase order preserved by C.2.3.1 is baseline; Model
  C would be an additional architecture decision for later owner review, not a
  consequence of Option D.

### 9.4 Model D — Derived final-state feedback

**Definition:** Network receives only observations derived from final state
(current World/Organism/Sensors/encoded inputs); no explicit prior operation
outcome/attempt/reason record.

- **Causal ordering:** Next tick Sense occurs after prior completed tick/Removal;
  `Sensors` gathered from final state before Decide; no additional evaluation
  or phase change. One evaluation per tick; deterministic from saved state.
- **Which outcomes can be known:** Only facts reconstructible from final
  authoritative state/sensors: final position (if encoded), support, current
  food/Plant/terrain/neighbor/inventory/physiology ratios, current world/Plant
  presence/freshness. Cannot know causal action attempt/acceptance/failure/reason
  if net effect ambiguous or no effect; cannot tell Move vs Gravity contribution
  when final position same/canceled; cannot tell whether Eat was attempted/no
  target/zero nutrition if final state unchanged/energy same; cannot tell
  whether Gravity was blocked vs supported when supported0/no-fall state looks
  similar; cannot tell Rest fatigue0 vs nonexistent action/cost cause.
- **Additional network evaluation:** None; current one evaluation per tick.
- **Can distinguish blocked/rejected/no-target/success?** Generally no for
  unchanged/ambiguous states; some successes can be inferred from visible state
  changes (e.g., Food absent after Eat, position changed if absolute pos
  available) but attribution/attempt/stale/capacity/invalid/reason remains
  invisible; rejected command currently no next tick state difference; blocked
  vs NoMove identical final state; zero-nutrition consumption and energy-cap
  success conflated; Move+Gravity cancellation invisible. Model D cannot fulfill
  full six-question objective without other history/state.
- **Hidden Core decision authority:** None; pure current observation, no Core
  choice. It also avoids new Core outcome state but requires deciding which
  final facts encoded (possible schema/encoder changes) and lifecycle.
- **Derived/embedded implications:** Lowest added feedback cost/no second eval;
  integer fixed processing if derived; but encoding body coords/delta/alive/age
  changes schema/network input allocation (C.2.5 decision); no feedback buffer
  memory; if using only existing encoded inputs, even less info (body_x/y,
  alive/age etc omitted); deterministic.
- **Snapshot/hash consequences:** Existing v3 final state and controller outputs
  enough for strictly derived observations; no new feedback record/version for
  derived values (state hash unchanged unless new schema/fields); but cannot
  reconstruct causal history/outcomes; old snapshot restore preserves current
  state only; if new encoded channels/schema, compatibility decisions still
  required. No persistent feedback history.
- **Option D compatibility:** Compatible as observation supplement; cannot by
  itself fulfill separate Locomotion/Interaction/Gravity causal feedback
  contract; no approval of combination semantics; compatible with unchanged
  tick order and one evaluation, but may require sensor schema changes for
  missing final-state fields.

### 9.5 Model comparison summary

| Criterion | Model A Previous-tick | Model B Same-tick | Model C Split execution | Model D Derived final-state |
|---|---|---|---|---|
| Causal ordering | Completed ticks; N outcomes → N+1 eval; matches current Decide-before-mutations | Requires second eval/reorder; partial-phase causality complicated | Requires split/scheduled eval phases; defined order critical | Current next-Sense final-state only; no operation causal boundary |
| Outcomes knowable | Prior requested/accepted/attempted/result/reason/Gravity/final if captured or derived | Earlier same-tick outcomes only after second eval; rejected invalid tick complicates | First pass outcomes before second eval; later outcomes delayed/need more passes | Only final-state facts; ambiguous causes/attempts missing |
| Extra neural evaluation | No | Yes (at least one) | Possible second evaluation or split schedule | No |
| Distinguish blocked/rejected/no-target/success | Yes with explicit feedback; final-state-only no | Yes only if second eval/feedback defined; invalid rejection may abort | Yes for outcomes before second pass; complexities | Generally no; only visible final changes; no cause/attempt |
| Hidden Core decision authority | No (Core reports, network decides) | Risk via eval scheduling/phase orchestration; must not choose behavior | Higher risk of implicit schedule/behavior authority; must be explicit non-AI schedule | No; limited observation |
| Determinism / embedded cost | Deterministic fixed if feedback capture/storage fixed; bounded memory/input design needed | More evaluation/state transitions/cost; deterministic only with full redesign | Higher/inconsistent cost if conditional; fixed bounded schedule needed | Lowest cost; deterministic if fixed derivation; may need schema/input expansion |
| Snapshot/hash | New non-derived feedback needs persistence/hash/version; state hashes unchanged for derived | Requires mid-tick state/eval semantics/hash/snapshot redesign; pending buffers | Requires two-phase state/hash/snapshot semantics; high compatibility impact | Existing v3 state sufficient for derived facts; no feedback record; schema changes separate |
| Option D compatibility | High; single eval, independent intents/results, fixed order | Requires separate owner redesign; not current/approved | Requires separate owner redesign; not implied by Option D | Limited supplement/compatible; insufficient for full causal contract |
| Verdict (analysis only) | Best causal fit for Option D if feedback dimensions/persistence approved | Not supported current; major architecture change | Major architecture change; not implied | Useful supplemental final observations; insufficient alone |

**Non-binding timing recommendation:** If the project wants the network to
distinguish blocked/rejected/no-target/zero-value/Gravity/no-displacement causes
while preserving the approved single-evaluation Option D direction and current
phase order, **Model A (previous-completed-tick feedback)** is the primary
candidate to specify in later contracts, with explicit session/controller
persistence and separate dimensions. Model D can supplement final-state
observations but cannot replace causal feedback; Models B/C require separate
owner architecture decisions for second evaluations/phase split and should not be
assumed. No timing model is selected here.

### 9.6 Why final sensors alone may not reveal causal failure

Concrete verified/current examples:

- **Blocked Soil Move vs NoMove/NoInteraction:** both can leave body/world/
  support identical, no `moved`, basal physiology only; final state/sensors may
  be identical (except `Organism::intent` updated for Move action current;
  future independent NoMove/Blocked semantics need explicit distinction; final
  state alone cannot confirm attempt/blocked cause).
- **Move + Gravity cancellation:** Move N succeeds then Gravity S returns body
  to original; final position/support can equal no movement, but Move cost/
  fatigue changed and `moved/fell` facts occurred; final state cannot recover
  cause without prior/result feedback.
- **Move blocked + Gravity fall vs Move succeeded + Gravity displacement:**
  final position may coincide in some directions/configs despite different Move
  results; final coordinate/cost does not identify causality.
- **Supported vs blocked Gravity:** `supported=0` may be followed by fall or no
  fall depending body/item/Plant/Soil/bounds; final supported/final position may
  appear same as blocked/eligible scenarios under different prior occupancy;
  `fell=false` no reason; `supported` alone not proof.
- **Eat zero nutrition/energy cap vs no-target/stale/no Eat:** all may leave
  energy unchanged after physiology/basal; zero-nutrition can mutate/remove
  item; final absence might indicate consumption or another organism/action/
  flora; `ate=true` transient not encoded; final state cannot tell attempt/
  stale/cause reliably.
- **Eat request vs no Eat with empty target:** final world/energy/body identical
  except `uniform_attempt_counter` increase (which is cumulative and not
  directly encoded); no neural input for action kind/attempt; final sensors
  cannot distinguish.
- **Pickup/Drop failure vs no action:** final ground/inventory may be unchanged;
  Pickup capacity/load/drop blocked reasons not in final state; `picked/dropped`
  transient booleans not inputs.
- **Rest fatigue0 vs no Rest:** fatigue0/energy after basal/passive may be
  identical; transient `rested=false` not encoded; final physiology cannot
  prove Rest request/effect/fatigue/energy branch.
- **Physiology cost attribution:** final energy/fatigue ratio does not tell
  movement cost vs interaction cost vs basal/rest/starvation/regeneration or
  whether action cost suppressed due `moved`; final state is cumulative.

---

## 10. Feedback Vocabulary and Encoding

### 10.1 Semantic state vocabulary (proposed, not final enum/channels)

The following states are a conceptual vocabulary. They are not all applicable
to every operation, not all must be externally encoded, and no exact bit/field/
channel/Q8.8 value is prescribed. "Observable next decision?" assumes Model A
feedback availability and approved contract; "Derivable from final state?"
means from final authoritative state/current sensors alone.

| State / term | Meaning | Core phase establishing it | Observable by next decision? | Derivable from final state? | Needs explicit storage? |
|---|---|---|---|---|---|
| **NoIntent** | Explicit absence of request for that intent dimension (`NoMove` for Locomotion; `NoInteraction` for Interaction) | Decide/decoder intent representation | Yes only if explicit absence semantics represented/encoded/decoded; current default can conflate | No; absence vs failure/no-op not generally provable from final state | Yes if network/behavior needs explicit absence (or defined default/level contract); at least intent representation/storage policy |
| **Accepted** | Core validation accepted intent as a valid executable command (not rejected) | Post-Decide validation/Move/Interaction validation phases | Yes if carried in feedback; current diagnostics valid only host/transient; invalid tick no diag | No; final state may be unchanged for accepted blocked/no-op | Yes if distinguishing accepted vs rejected/blocked/no-intent across ticks (persistent or approved event/derived policy) |
| **Rejected** | Core validation rejects malformed/invalid command/intent (invalid ActionKind/direction/unsupported combo) before execution | Tick ActionCommand validation; invalid returns tick error before Move; future per-intent rejection semantics open | Only if future contract defines failed-tick/per-intent feedback; current failed tick has no completed outcome feedback | No; final state unchanged by validation, no outcome; controller may state-advance | Owner decision: explicit rejection feedback/error channel vs failed-tick external error; if required, persistent/event policy |
| **NotAttempted** | Intent accepted/exists but operation not executed/attempted due no attempt/suppression/policy (e.g., non-Move/non-locomotion in current semantics, future suppressed/priority/combination disallowed) | Move/Interaction phase skipping conditions; future Option D/combination policy | Yes if explicit feedback; current `moved/picked/etc=false` conflates with blocked/no-target | Not reliably; final unchanged can equal no intent/no-op | Yes if behavior depends on not-attempted vs attempted-failed; storage/event policy open |
| **Blocked** | Valid Move attempted, geometry prevented displacement (Soil/OOB/body/item/Plant/etc; current `can_place_body` false) | Move phase apply (`move_phase`) | Yes if feedback captured/encoded; current `ActionExecutionDiagnostics.moved=false` transient/no reason | No (blocker/reason/attempt not in final position/support uniquely) | Yes for causal distinction; exact blockage reason storage/granularity owner decision |
| **NoTarget** | Interaction attempted but no valid current target (Eat no ground/carried/Plant, Pickup no ground item, Drop empty etc where applicable) | Interaction phase lookup/validation | Yes if feedback captured; current `ate/picked/dropped=false` transient | Generally no; final state identical to no intent/stale/no-effect | Yes if behavior needs attempt/no-target distinction; operation-specific |
| **StaleTarget** | Target observed/valid earlier was consumed/moved/changed by earlier organism/Move/phase before Interaction resolved; later operation sees target absent/insufficient/no-op | Interaction re-resolution/order after Sense/Move; order deterministic ascending slots | Yes only if Interaction captures stale context/outcome; current no stale flag (later `ate=false` etc) | No; final state lacks attempt/prior target/stale cause | Yes if network needs stale conflict info; storage/event policy and target-history granularity owner decision |
| **CapacityFailure** | Pickup fails inventory full/already contains/item invalid mass/load exceeds base carry capacity | Interaction Pickup conditions | Yes if feedback captured/categorized; current `picked=false` transient | No; final ground/inventory unchanged same as no attempt/no target/etc | Yes if behavior needs capacity vs other failure; operation-specific |
| **InvalidOperation** | Operation/target/combination/command invalid for reason other than geometry/capacity/no target (e.g., invalid enum handled tick error, invalid direction/target type, unapproved combination policy) | Tick validation / Interaction input validation / future combination contract | Only if explicit rejection/error contract; current invalid ActionKind tick error no completed feedback | No; final state unchanged/not representative | Need policies distinguishing validation error vs valid no-op; owner decision; explicit storage/error channel if network must learn |
| **ExecutedWithoutStateChange** | Operation was attempted/accepted and completed but produced no mutation to world/inventory/Plant/body/physiology resources (e.g., Rest fatigue0? failed no-target? carefully operation-specific; distinguish no-op vs blocked/failure) | Interaction/Move phase outcome classification; Rest fatigue0; potentially no-effect operations | Yes if explicit result classification; current booleans false/no-op conflates | Sometimes final state unchanged cannot distinguish from no intent/failure; Rest fatigue0 vs no Rest indistinguishable final state | Yes if behavior needs executed-no-change vs no-intent/failure; operation-specific definitions open |
| **ExecutedWithStateChange** | Operation succeeded and mutated authoritative state (Move displacement; Eat item/Plant/energy/counter; Pickup inventory/ground; Drop inventory/ground; Rest fatigue/energy if effective) even if nutrition/energy delta zero/capped | Move/Interaction phases + Physiology (state changes); Plant/Food changes later by Decay/Flora | Yes if explicit operation success/target/state-change feedback; current flags only success boolean transient; final state shows effects | Partially derivable final state (e.g., item gone, inventory/ground/world changes) but cause/attempt/amount/zero-value/partial not reliably | Yes for causality/attempt/result details beyond visible effects; exact detail owner decision |
| **PartialResult** | Operation produced partial outcome rather than full expected state change (e.g., Eat decrements quantity but quantity remains/reduces Plant segment but Plant remains; Plant bite vs whole depletion). Move is one-cell success; Pickup/Drop are atomic item transfers. | Interaction specifics (Eat quantity/Plant tissue/biomass; later Flora trim), resource quantity | Yes if contract captures operation-specific magnitude/partial category; current only boolean `ate` | Partially final state shows remaining quantity/tissue but not target/attempt/start value; cause/amount maybe not; final state can reveal reduced item but not whether partial expected/allowed | Depends owner granularity; partial/value info may require explicit storage/event or accepted derivation; no exact fields/value selected |

### 10.2 Applicability is operation-specific (do not force all states into every op)

| Operation dimension | Applicable vocabulary (primary/optional) | Notes |
|---|---|---|
| Locomotion Move/NoMove | NoIntent/NoMove, Accepted, Rejected (invalid command), NotAttempted (non-Move/non-locomotion or future suppressed), Blocked (geometry), ExecutedWithStateChange (displacement), ExecutedWithoutStateChange (operation completed with no displacement where policy distinguishes from Blocked/NoMove). NoTarget/CapacityFailure/StaleTarget not applicable. | Current single ActionCommand conflates; Option D NoMove explicit; no Core alternative; production must distinguish NoIntent vs Blocked/Accepted |
| Eat | NoIntent/NoInteraction, Accepted, Rejected/InvalidOperation (invalid command/unsupported), NotAttempted, NoTarget, StaleTarget, ExecutedWithStateChange (consumed Food/Plant/counter/energy; includes zero-nutrition consumption state mutation), PartialResult (quantity remaining/Plant segment bite), InvalidOperation (non-food/non-edible/invalid target); CapacityFailure not applicable | Plant depletion in Flora Update separate later phase outcome; `ate=true` does not distinguish value/partial/zero nutrition |
| Pickup | NoIntent/NoInteraction, Accepted, Rejected/InvalidOperation, NotAttempted, NoTarget/StaleTarget, CapacityFailure, ExecutedWithStateChange (carried/inventory/ground) or no-op; PartialResult generally atomic (item moved entirely; no partial pickup) | Direction missing current no-op; no target vs overload distinction currently lost |
| Drop | NoIntent/NoInteraction, Accepted, Rejected/InvalidOperation, NotAttempted, NoTarget (no carried item/inventory empty), InvalidOperation/Target blocked (Soil/body/item/Plant/bounds), ExecutedWithStateChange (ground item/inventory removed); CapacityFailure not applicable; PartialResult generally no (item placed whole) | First valid inventory slot choice/no later fallback; target blocked category maybe useful; current `dropped=false` conflates |
| Rest | NoIntent/NoInteraction, Accepted, Rejected/InvalidOperation, NotAttempted, ExecutedWithStateChange (effective rest recovery/cost) or ExecutedWithoutStateChange (fatigue0 no-op under approved policy); direction irrelevant/artificial direction prohibited; NoTarget/CapacityFailure/StaleTarget not applicable | Current `rested=true/false`; fatigue0 no-op vs Rest not requested/suppressed; no artificial direction; cost/recovery consequence |
| Gravity | Eligibility/attempt/displacement/block/no-fall/final supported state; vocabulary may use Fell/NoFall/BlockedBySupport/BlockedByObstacle/NotEligible or flags; not an action request so NoIntent/Accepted/Rejected/NoTarget/Capacity/Stale not applicable | Gravity result separate dimension; no neural request accepted notion; no persistent falling velocity; dead/removal lifecycle |
| Lifecycle | Active/survives, Dead/Removed/NotParticipating, NoPreviousTick/new generation, reset | No next neural decision for dead/removed; stale feedback must not leak; Snapshot lifecycle clearing |

This matrix is semantic guidance; exact storage flags/enums/input availability
owner decision. Operation-specific extra states (e.g., Gravity reason classes)
are allowed if approved; do not force unrelated states into every operation.

### 10.3 Mutually exclusive categorical states vs independent flags

**Categorical/mutually exclusive result per dimension/operation:**

- Concept: one primary result enum per requested/attempted operation (e.g.,
  NoIntent, Accepted/NotAttempted, Blocked, ExecutedWithStateChange, etc.) plus
  optional orthogonal reason/effect fields.
- Pros: prevents impossible combinations (simultaneous success+blocked, no-intent
  +attempted); compact transitions; clear primary meaning/mutual exclusivity;
  easier deterministic test oracle/serialization/validation; avoids needing
  many bits.
- Cons: some outcomes are genuinely multi-dimensional (e.g., executed success
  with partial quantity and zero nutrition; accepted+attempted+blocked with
  reason; Interaction success + later Flora removal + Gravity fall; Move success
  + Gravity cancellation + physiology cost). One enum cannot encode all
  independent facts without exploding into combinations; extension requires
  enum versioning/new value; distinction attempt vs result vs reason must be
  multiple fields/enums; no-intent/not-attempted/rejected may require separate
  primary category policy.
- Suitability: per-intent/per-operation primary result enum separate from
  independent flags/auxiliary facts (e.g., Locomotion primary result enum +
  blocker reason + Move displacement/delta; Interaction primary result enum per
  operation type + effect/partial/cost bits; Gravity result enum independent)
  may reduce invalids while retaining dimensions; exact structure open.

**Independent flags/bitfields (orthogonal dimensions):**

- Concept: separate boolean/bits for requested/accepted/attempted/succeeded/
  blocked/failed/no_target/stale/capacity/partial/state_changed etc.
- Pros: naturally expresses simultaneous/combined dimensions (accepted AND
  blocked; executed AND no state change; success AND zero nutrition; Move
  success AND Gravity fell); easy separate persistence/hash/input mapping;
  operation-specific bits can be ignored by other ops; additive extension
  semantics easier; can represent unknown/not applicable separately.
- Cons: invalid combinations possible (accepted+rejected; no-intent+attempted;
  success+failed+blocked; no-target+state_changed) requiring validation/encoding
  rules; more bits/fields; absence/default vs false ambiguity; storage/input
  overhead; risk ambiguous contradictions/undefined states; requires
  deterministic normalization/testing; combined flag semantics can hide
  mutually exclusive guarantee.
- Suitability: combine with per-operation primary category/invariants rather
  than raw global flags; or use explicit composite records. No final choice.

**Proposed conceptual guidance (non-binding):**
- Do not use one global interchangeable `success`/`moved` boolean across
  operations.
- Prefer separate primary semantic results per intent/operation plus optional
  orthogonal reason/effect/outcome fields where independent dimensions coexist
  (e.g., Locomotion result + blocker class + displacement; Interaction
  operation result + target/effect/partial/cost; Gravity result + block/support
  class), with validity/default/NA rules and explicit invariant validation.
- Preserve separate Locomotion/Interaction/Gravity dimensions even if common
  container/record; a flag in one must not auto-select/substitute another.
- Exact enum values/bit widths/flags/encoding/channels/indices/Q8.8 values/
  neuron counts are open; no capacity or schema decided.

### 10.4 Event-like vs level-like feedback

| Aspect | Event-like (consume once) | Level-like (visible until replaced) | Hybrid/combination |
|---|---|---|---|
| Meaning | Each completed tick outcome is a pending event consumed once at next neural evaluation (or per defined tick/evaluation ownership) | Outcome/state of last available tick remains readable until new outcome replaces/cleared | Event transitions plus persistent current/last outcome/state level; separate event flags from state |
| Determinism | Deterministic if consume timing/pending/consumed state defined; one-shot causal clarity | Deterministic read but stale if multiple/repeated evaluations or no new tick | Deterministic if each component timing/ownership explicit; richer but more state complexity |
| Repeated evaluations/direct controller calls | Needs define consume-on-evaluation vs per-tick; event cleared/consumed state; prevents duplicate response | Old outcome visible repeatedly; risk oscillations/stale responses if no replacement; needs clear/replace rules | Events one-shot, levels used for status/feedback; tests define both |
| Lifecycle/absence | Requires explicit "no pending event/default" distinct from valid outcome; clear on reset/death/removal/slot reuse | Requires clear/default/no-previous state on creation/reset/removal; stale level risks leaking if not generation-bound | Requires combined defaults/clearing rules and generation binding |
| Snapshot/restore | Must serialize pending/consumed status and event fields; save after tick N preserves pending, save after consumption clears; hash includes if behavior-affecting | Must serialize latest level/replacement epoch/validity; restore must preserve exact level; old stale level risk | Must serialize both event flags/pending status and level/state; more fields/format work |
| Failure/timing | Failed tick/abort after decide may consume/partial update; deterministic policy needed; no rollback controller state | Last level remains from previous successful tick; can mislead if tick failed/partial; policy needed | Define event update only on completed phases/successful tick vs partial; level fallback policy |
| Compatibility/feedback learning | Natural "what happened last tick" causal feedback; no repeated event; good for blocked/success transition | Useful for persistent status/support/current known context; can be confused with current state; static/repeated signal risk | Event for attempt/result transitions + level for last known status/final observations; exact encoding owner decision |

No event/level/hybrid policy is selected. Current architecture has one
evaluation per living organism per tick, but direct `NeuralController::decide`
calls/Controller implementations/tests can evaluate outside tick; future
contract must define feedback consumption/evaluation ownership if explicit
event. Diagnostics are cleared at each tick start and are not level state;
persistent neural state `output_q8_8` is not an outcome buffer.

---

## 11. Persistence, Snapshot v3, and State Hash

### 11.1 Verified Snapshot v3 audit

| Question | Verified current fact |
|---|---|
| Which controller state is serialized? | Snapshot v3 writes all 32 controller slots: slot state/organism ID, active neuron/synapse counts, topology revision, input/output schema; all128 neuron records (id,bias,output_q8_8,kind,activation,channel,flags); all192 synapse records (ids,endpoints,weight,flags,reserved). Slot size4637 bytes, section148384 bytes fixed. |
| Is neuron `output_q8_8` persistent? | Yes. Every neuron record includes `output_q8_8`; active Hidden/Output values are read/written by `Network::evaluate` and restored; inactive neurons must be canonical with output0; controller/network hashes include `output_q8_8`; old schema3 networks restore as stored. This is neural state, not an execution-feedback record. |
| Are feedback diagnostics serialized? | No. `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` are `Simulation` transient arrays; not in Snapshot v3; cleared at tick starts; not in simulation/controller/session hashes; absent/invalid after restore/reset/new process. |
| Does current state hash include controller outputs? | Yes. `NeuralController::state_hash_v3`/controller hash iterates all slots/neuron fields including `output_q8_8`, synapses, schemas, factory kind/seed, bindings; session v3 hash composes simulation+controller hashes; snapshot restore verifies simulation/controller/session hashes before atomic staging swap. |
| Would a new persistent feedback buffer change v3 layout? | Yes if stored in serialized state requiring fixed slots/fields: v3 has fixed section sizes/format and no feedback record field; adding field/record changes layout/snapshot version/validation/size/hash contract (likely new Snapshot v4 or explicitly versioned extension). Not permitted/decided now. |
| Is storing feedback in existing neuron output state semantically safe? | Numerically serialized/hashed, but not semantically safe as authoritative Core feedback: `output_q8_8` is neural state overwritten every evaluation, Q8.8 quantized/clipped, no independent action/Gravity/reason/attempt validation, mixes neural computation with feedback truth, snapshot preserves only numeric state; old networks/decoder semantics risk; not recommended/selected. |
| How would old Bound Controllers restored from v3 behave under changed feedback contract? | Restored Bound slots retain saved topology/weights/outputs and are evaluated directly on next tick under current global `decode_action`/`encode_sensors`/Core contract code; if feedback inputs/schema/topology/decoder semantics change, old restored networks cannot automatically receive new feedback inputs and may be reinterpreted/misbehave unless legacy version/factory/decoder policy is defined. Old v3 parser accepts only schema2/3 and factory kinds0/1; old zero-synapse schema3 restores structurally. No migration policy decided. |
| Does Snapshot restore apply feedback/initializer? | Current restore overwrites controller slots/network outputs from saved snapshot, validates/canonicalizes, verifies hashes, swaps staging session; does not call Factory/initializer over restored Bound networks; Empty slots bind later when organism decides. Any future feedback buffer must define restore default/clear/consumption; initializer must not overwrite saved pending feedback. |

### 11.2 Persistence options comparison (no selection)

| Option | Determinism | Replay | Restore continuation | Hash | Atomic restore | Fixed memory cost | Legacy compatibility |
|---|---|---|---|---|---|---|---|
| 1. Transient feedback derived from current state | High if deterministic derivation from saved World/Organism/Plant/Sensors; no hidden Core state | Deterministic for derivable final facts only; causal event/attempt/outcome history not replayable if not derivable from saved state | Restores final observations/derived facts; cannot preserve pending event/attempt/stale/block cause not in saved state; same final state may follow different prior outcomes | No new field/hash change for existing v3 state/sensors; if new sensors/encoding added, schema/network/hash implications | Existing v3 staging swap already atomic; no new buffer to restore | Lowest (no feedback buffer; may need sensor encoding memory if new inputs) | Existing old controllers structurally unaffected if schema unchanged; behavior limited by available observations; derived semantics may need decoder/sensor policy |
| 2. Explicit persistent feedback buffer | High if initialized/cleared/updated in fixed deterministic order and included in validation; integer/bit vocabulary deterministic | Deterministic if buffer is part of saved state/hash and event/level/replacement/consumption rules fully defined | Preserves exact pending/last feedback across save/restore; snapshot after tick N preserves tick N outcomes for N+1; restore continuation can match continuous trajectory | Must include buffer in deterministic state hash (simulation or controller ownership; snapshot hash composition/version); changing layout/hash/version needed | Must validate/restore buffer atomically with other state/staging; reject invalid canonical/default; lifecycle clearing rules | Additional fixed per-organism/per-slot buffer bytes (no dynamic allocation); exact size depends approved vocabulary/bits; fixed arrays budget/ESP32-C6 measurement later | Old v3 snapshots lack buffer; need compatibility/default/version policy; old Bound Controllers/no feedback behavior; new factory feedback inputs/schema likely; old v3 parser factory kinds/schema constraints |
| 3. Feedback represented in existing neural `output_q8_8` state | Numeric evolution deterministic if encoded in weights/operations, but semantic feedback accuracy subject to clipping/saturation/overwrite/network behavior; not a stable independent truth | Replay works only as numeric neural state, not as reliable causal contract; different network outputs may encode same/lost outcomes | Restore preserves numbers but not independently validated feedback; pending event/attempt/reason can be lost/clipped; hard to guarantee continuous semantics across network changes | Included in existing controller hash/snapshot; no format change nominally | Existing atomic restore preserves neural outputs; no feedback-specific validation/consume semantics | No additional buffer (existing neuron storage), but topology/weights/network complexity/capacity use; conflation risk | Old controllers restore outputs but future decoder/feedback semantics reinterpretation risk; not semantically safe/authoritative; old snapshots no feedback contract |
| 4. Snapshot version extension or new Snapshot version | Deterministic if new layout/fields/validation/hash/version rules fully specified | Deterministic if buffer/version covered; replay version-specific; test old/new snapshots | New snapshot can explicitly preserve pending/last feedback + versioned semantics; old v3 snapshots still restore old state under compatibility policy (if supported) | New format/version/hash composition/domain; must include feedback; old `state_hash_v3`/known vectors/old snapshot hashes preserved or separately versioned | Staging/validation atomic extended to new sections/version; old atomic restore preserved for v3; migration policy owner decision | Fixed snapshot/memory bloat per sections; code/validation complexity; embedded budget; no auto capacity increase | Highest compatibility complexity: parser version dispatch, factory kinds/schema/decoder version, old Bound Controllers, old v3 snapshots, migration/no-migration policy; no Snapshot v4/migration approved |

### 11.3 Persistence conclusions / open decisions

- Verified: current v3 can preserve authoritative final state, organism state,
  and neural persistent `output_q8_8`; cannot preserve transient diagnostics or
  non-derivable per-tick causal feedback. No feedback buffer exists.
- **Semantic safety:** storing feedback in existing neural outputs or
  `uniform_attempt_counter`/`intent` is not an acceptable substitute for an
  authoritative Core feedback contract without explicit owner design; those
  fields have neural/counter/legacy semantics and clipping/overwrite/limit
  risks.
- **New persistent feedback buffer** if needed for Model A/event/attempt/reason
  continuation requires fixed layout/validation/ownership/lifecycle/hash and
  likely Snapshot extension/new version; this is an owner decision in C.2.5/
  checkpoint, not done here.
- **Transient derived** option avoids new fields/version but cannot satisfy
  causal distinctions/final-state ambiguity; acceptable only for limited
  explicitly approved subset (likely supplemental).
- **Snapshot v4/migration** not proposed/approved; old v3 compatibility must be
  preserved under any future policy; diagnostics remain excluded; atomic swap
  must not be weakened.

---

## 12. Factory and Network Compatibility

### 12.1 Verified current facts

- Factory ID0 (`build_default_network`): schema3, 80 inputs /14 outputs,
  94 neurons (80 Input+14 Output), 50 synapses, Identity/bias0, no Hidden/
  recurrent; current schema3 inputs all mapped 0..79 (input39 reserved0;
  repurposing not approved); outputs all14 used current mapping movement0..8/
  action9..13.
- Factory ID1 (`build_default_network_schema2`): schema2, 64 inputs/14 outputs,
  78 neurons (64 Input+14 Output), 0 synapses.
- Current `Network` capacities128 neurons/192 synapses; input/output channel
  counts fixed per schema (`valid_channel` output<schema output count; Input
  channel<schema input count). `encode_sensors` currently creates fixed
  `NeuralInputs` sized schema3 (80 values) and fills80 fields; schema2 network
  neurons only reference channels0..63; schema3 references up to79.
- Snapshot v3 bound controller validation accepts schema2/2 or3/3 only; factory
  kinds only0/1; old saved networks restore bytes/topology unchanged; controller
  hashes include network records/outputs; global `decode_action` has no schema/
  factory/version parameter.
- Current Factory ID0 behavior is baseline/evidence; no topology/weights/
  outputs/schema changes in C.2.4.

### 12.2 Compatibility analysis (options, no owner decisions)

| Question/option | Analysis |
|---|---|
| **Do proposed feedback inputs require new schema?** | Current 80 schema3 input channels do not encode requested/accepted/attempted outcomes, blocked/no-target/stale/capacity/invalid reasons, previous position/delta, Gravity result, alive/age, etc. If neural network must consume causal feedback beyond existing final-state observations, new input channels/schema (e.g., schema4) or a new feedback decoding/API layer into existing channels is needed; exact channel count/indices/schema not selected. Reusing existing input39 or overloading existing fields is not approved and must not be assumed. |
| **Can old networks receive new feedback without topology changes?** | Old networks have 64 input (schema2) or80 input (schema3) Input neurons and existing weights/synapses; they cannot reference new channel indices (>80) without adding Input neurons/synapses/topology and changing schema/validation. An old network only "receives" feedback if feedback is encoded into its existing channels via an approved semantic mapping; current channels do not have those semantics and remapping changes behavior. Derived-only final-state observations added to existing channels would require schema/topology/weights changes or overloaded semantics; old restored controllers cannot magically use new feedback. |
| **Optional vs required feedback sensors** | Required: any network expected to use new independent feedback must have schema/input contract including those fields; old networks lacking them cannot meet requirement. Optional: feedback channels exist in new schema/factory but old/legacy networks don't bind them; requires schema/factory versioning and network validation/defaults, and old restored controllers must stay legacy. Optional feedback in same schema but unused channels? old schema3 count fixed80; adding channels changes schema; old networks cannot validate schema4 if restored? old v3 saved schema3 retains schema3; new schema4 factory networks use new schema; coexistence needs version policy. |
| **Evolve Factory ID0 / new Factory ID / compatibility layer** | Options: (a) evolve ID0 in place (same factory kind0, new topology/inputs/outputs; old v3 snapshots restore old topology bytes, new sessions bind new; global decoder/schema/input changes can affect old restored controllers; old ID0 baseline evidence/known vectors change); (b) introduce new Factory ID (requires Snapshot factory kind extension/version, old v3 accepts only0/1); (c) keep ID0 legacy and add new factory/schema for new behavior (requires version/identity/decoder routing). No choice; requirements: old v3 compatibility/ID1 preserve/Factory build context/known vectors/evidence policy. |
| **Decoder versioning** | Current global `decode_action` no version/factory/schema parameter. Independent Locomotion/Interaction decoder and feedback inputs may need versioned behavior per factory/schema/decoder model; otherwise restored old networks decode under new rules. Versioning/identification policy required before implementation; no decision/format now. |
| **Old Bound Controllers restored from Snapshot v3** | Old network topology/outputs saved; restore reconstructs them under old schema2/3 and factory kind; if new `encode_sensors` input layout adds channels/schema, old networks cannot accept new schema4 input count unless restored old schema evaluation path/legacy decoder/normalization defined; new independent decoder can reinterpret old14 outputs. Compatibility layer/legacy semantics/factory version policy needed; no migration/alteration of old v3 behavior unless owner-approved. |
| **Coexistence of factory-generated and restored networks** | Need explicit network schema/factory/decoder version association and validation; old restored networks keep their schema/factory ID; new factory networks use new version; if same factory kind0 evolves, restore old bytes but same global decoder/schema path may misinterpret; versioned routing/identity policy must be approved in C.2.5. No capacity increase automatic; new input/output neurons/synapses must fit fixed128/192 or separate approval; new snapshot sections/format likely new version/compat extension. |

No Factory ID0/ID1/schema4/decoder/version/migration decision is made in
C.2.4.

---

## 13. Physiology and Action Cost Interaction

### 13.1 Verified current physiology implementation

Source: `core/src/simulation.cpp` Physiology block around lines1902–1926 and
`core/src/organism.cpp::advance_physiology` lines111–183.

- Tick computes `action_cost = 0`; **if `moved[i] == 0`** it chooses exactly one
  successful action cost in precedence:
  `ate -> eat_action_cost; else picked -> pickup_action_cost; else dropped ->
  drop_action_cost; else rested -> rest_energy_cost_per_tick`. If `moved[i] != 0`,
  `action_cost` remains 0 (current interaction action cost suppressed).
- `advance_physiology(phys, tuning_, activity_cost_milli, carried_mass_milli,
  moved, resting)`:
  - If `!alive` return (dead not processed).
  - `cost = basal_cost_per_tick + activity_cost_milli`; if `moved` add
    `movement_energy_cost(phys,tuning,carried_mass)` = `move_cost_per_tick +
    carry_energy_cost(carried_mass) + fatigue_energy_cost(pre-move fatigue)`.
  - Energy -= cost clamp `[0,max_energy]`.
  - Health: if energy==0 subtract `starvation_damage_per_tick`, else add
    `regeneration_per_tick`, clamp `[0,max_health]`; if health==0 → alive=false.
  - Fatigue: if `moved` increase by `fatigue_per_move` + carried mass term,
    clamp max_fatigue; `else if (resting)` decrease by `rest_recovery_per_tick`
    clamp0; `else` decrease by `fatigue_recovery_per_tick` clamp0.
  - Increment age_ticks saturating; if health==0 alive=false.
- Interaction Rest sets `rested` iff `phys.fatigue > 0` at Interaction time
  (after Move phase; Move phase doesn't update fatigue, Physiology does later).
- Current ActionKind single-command semantics prevents `moved` and Interaction
  execution coexisting except through the old `action!=Move` gating; any
  simultaneous independent Option D combination is unapproved except confirmed
  Move+NoInteraction/NoMove+NoInteraction. Analysis below does not approve
  unapproved combos or new physiology.

### 13.2 Scenario analysis (cause vs final physiology)

| Analysis scenario | Current code consequence if scenario existed / current equivalent | What final physiology can derive | What requires explicit causal feedback / owner decision |
|---|---|---|---|
| **Successful Move + successful Interaction** (unapproved simultaneous unless separately confirmed; analysis) | Current Physiology: `moved==1` so `action_cost` remains0; `advance_physiology` charges basal + movement cost (base+carry+fatigue), fatigue increases; interaction action cost not charged under current branch. Interaction world/resource changes occurred before Physiology; Gravity later independent. | Final position/health/energy/fatigue/age and world/inventory/Plant state observable in Snapshot/next Sensors ratios; cannot attribute energy/fatigue split or whether interaction cost should apply | Must decide separately whether both Move and Interaction costs apply, which fatigue effects combine, whether Rest/Interaction effects allowed; explicit Move/Interaction result/cost feedback if network needs causal costs; no new rule approved here |
| **Successful Move + failed Interaction** (unapproved simultaneous; analysis) | Current hypothetical moved==1 suppresses interaction action cost; failed Interaction has no `ate/picked/dropped` flag, so no action cost; movement cost/fatigue increase applies; final physiology reflects movement/basal only. | Final energy/fatigue/health can be compared to expected movement cost only via external model; final state does not tell interaction failed/no target vs no attempt unless result feedback | Feedback must separate Move success and Interaction attempted/failed/result; cost/fatigue policy for failed Interaction with Move success (no Interaction cost now, but owner must confirm); final state alone cannot report failure cause |
| **Blocked Move + successful Interaction** (unapproved simultaneous; analysis) | Current hypothetical moved==0: no movement cost/fatigue increase; `action_cost` selects successful Interaction cost (Eat/Pickup/Drop; Rest cost if rested); advance applies action cost/basal; Rest recovery vs passive based resting; no Move cost; final body position unchanged by Move. | Final energy/fatigue/health changes include Interaction/basal/rest; cannot tell blocked Move/no Move vs accepted Move failure cause or whether Interaction succeeded without feedback | Separate Move blocked result vs Interaction success/cause; owner confirm cost/fatigue/action-cost behavior; feedback alt/physiology outcome if needed |
| **NoMove + successful Interaction** | Current equivalent for single non-Move action: `moved==0`; successful Eat/Pickup/Drop action cost applied, basal; Rest recovery/cost; no Move cost. No explicit independent NoMove intent/current Interaction direction field; Option D semantics open for unapproved combos. | Final physiology cumulative state/ratios; no Move intent/result/cost cause; final energy/fatigue cannot distinguish active interaction cost vs basal/rest/passive/rest | NoMove vs blocked/absent; Interaction result/cost/recovery feedback; final state alone can't attribute; no artificial direction for Rest / combination approval required |
| **Move + Rest** (unapproved combination; analysis) | If current code were fed `moved==true, resting==true`: `action_cost` remains0 (moved!=0); `advance_physiology` `if (moved)` increases fatigue/charges movement cost and skips rest recovery; `rested` may have been set true earlier from fatigue>0 before move fatigue update. Final energy/fatigue reflects movement/basal, not Rest recovery/rest energy cost; `rested` flag diagnostic could contradict physiology effect. | Final energy/fatigue/age/health observable; cannot tell Rest was requested/effective/suppressed vs Move alone; movement cost/fatigue cause not separately labeled | Owner must decide admissibility, whether Rest blocks Move or Move cancels Rest, whether both costs/recovery/fatigue effects apply; current moved branch suppressing rest is an implementation fact, not approved future policy; explicit feedback needed if Rest/behavior depends |
| **NoMove + Rest** | Current `ActionKind::Rest, MoveDir::None` equivalent: no Move; `rested=true` iff fatigue>0; Physiology action_cost rest_energy_cost + rest recovery if moved0/rested; fatigue0 `rested=false`/no rest cost, passive recovery branch; basal/health/age. | Final fatigue/energy/health/age observable; cannot distinguish Rest effective vs fatigue0 no-op/no Rest/passive recovery cause except final values shared/conflated with basal; `rested` transient not persistent | Separate NoMove/Rest Intent, Rest effective vs no-op vs suppressed, cost/recovery consequence; final state alone ambiguous; owner decisions on explicit combo/cost/feedback |

### 13.3 Physiology contract implications

- Basal cost is charged every living tick; movement cost/fatigue increase only
  on successful Move; action cost only on successful Interaction/Rest when
  `moved==0` currently; rest recovery requires `resting` and `!moved` in current
  `advance_physiology`; passive recovery otherwise; starvation/regeneration and
  death can occur even with no/successful actions.
- Final physiology values (`energy`, `health`, `fatigue`, `age_ticks`, `alive`)
  are cumulative state derivable from saved organism state (ratios encoded for
  energy/health/fatigue; age/alive not encoded); they do not attribute cost/
  recovery/event causes or operation results. Explicit causal feedback is
  required if network behavior depends on distinguishing successful action vs
  movement vs rest vs failure and their physiological costs.
- No new physiological rules, cost formulas, or simultaneous behavior are
  approved by C.2.4; owner decisions in C.2.3.1 §6 and C.2.4 register remain.

---

## 14. Viewer and Diagnostics

### 14.1 Verified current Viewer diagnostics

Desktop/Viewer source inspected (not modified):

- `desktop/src/sim_runner.h:58-79`: `NeuralIntentDiagnostics` from last
  production neural tick's persistent output neurons (no re-evaluation), only
  available if last tick used neural controller and not demo/manual stale;
  `action_diagnostics(organism)` forwards `Simulation::last_action_diagnostics`;
  `gravity_diagnostics(organism)` forwards
  `Simulation::last_gravity_diagnostics`; comments note transient/non-serialized/
  not part of Snapshot/hash.
- `desktop/src/sim_runner.cpp:464-486`: `SimulationRunner::neural_intent` reads
  bound network Output neuron `output_q8_8` by channel, calls `decode_action`,
  fills single `move`/`action` +14 raw outputs; returns unavailable for
  demo/manual/no network. No separate Locomotion/Interaction intents/results.
- `desktop/src/desktop_main.cpp:130-160`: `action_result_name` labels:
  Move None →"no-op (no direction)", Move succeeded/blocked or not moved; Eat
  succeeded or "Eat no-op (no target or consumed)" (ambiguous); Pickup/Drop
  succeeded/no-op; Rest succeeded/"Rest no-op (fatigue 0)".
- `desktop/src/desktop_main.cpp:407-470`: panel
  `NEURAL / CORE ACTION DIAGNOSTICS` displays Controller (`Demo Wander` test or
  `NeuralController` production), single Neural Intent action/dir + raw14
  outputs, `Core Command: action=... dir=...`, `Core Result` label,
  `Command moved yes/no`, Gravity (`fell 1 cell`/`no fall`/`N/A`), and
  `Position changed` computed as
  `position_changed = execution.moved || (gravity.valid && gravity.fell)`. This
  is **not** actual net coordinate delta (can report yes when Move+Gravity
  cancel to original; cannot show move blocked + gravity fall net cancellation;
  no final/support/coordinates/delta comparison). No separate supported field
  in action panel; no acceptance/rejection/attempt/stale/capacity/reason/physio
  cost/interaction direction/Plant fate details.
- `desktop/src/desktop_main.cpp:730-755`: selected organism panel shows position,
  energy/health/fatigue/age, uniform attempts, last intent, action diagnostics,
  inventory; read-only actual simulation state. No Desktop-only second behavior
  for production; Demo Wander is explicit test/manual tool, no fallback.
- Existing B3 evidence noted `Position changed` OR discrepancy, missing numeric
  `Supported`, last-intent behavior, Plant detail not simultaneous with
  diagnostics; current source confirms `Position changed` OR calculation.

### 14.2 Recommended future diagnostic presentation (non-binding; no changes now)

Future Viewer/diagnostics should remain a **read-only view of actual Core and
neural state**, never a second behavior implementation or persistent-state
substitute. Recommended separate presentation sections/rows (exact UI not
approved/implemented):

1. **Neural Intent (requested):** Locomotion Intent (direction/NoMove) and
   Interaction Intent (type/NoInteraction/own direction where applicable), plus
   network/schema/factory identity and raw outputs if useful.
2. **Core Acceptance/Validation:** accepted/rejected/error status for each
   independent intent; rejected/failed validation marked separately from
   accepted-but-blocked/no-op; show exact validated commands.
3. **Core Execution Results:** separate Locomotion result (succeeded/blocked/
   NoMove/not attempted/reason class if approved) and Interaction result
   (operation-specific result/attempt/no target/stale/capacity/invalid/success/
   partial/zero-value/Plant fate/NoInteraction).
4. **Gravity Result:** eligibility/fell/no-fall/block class/support context if
   approved; clearly separate from Move result and `supported` current sensor;
   no invented velocity/falling state.
5. **Final Position/State:** before/after position and true net delta; final
   support/terrain/items/Plants/inventory/physiology; distinguish final state
   from operation cause; no `Position changed = moved || fell` unexplained.
6. **Physiology Consequences:** energy/fatigue/health before/after and known
   Move/Interaction/Rest/basal/starvation/regeneration costs if explicitly
   approved; avoid implying final ratio proves cause.
7. **Lifecycle/Feedback Status:** active/alive/dead/removed, pending/last
   feedback availability, source tick/generation, N/A vs false distinction;
   diagnostics transient/non-serialized marker; never required for deterministic
   replay/restore.

No Desktop/Viewer changes authorized here; no behavior/Simulation changes for
Viewer; diagnostics must not become persistent feedback state.

---

## 15. Deterministic Acceptance Scenarios (Design Only)

No tests are added or run in C.2.4. These are future acceptance designs for
authorized implementation/approval stages. All must compare explicit feedback
dimensions, neural state, Intent/Core Command/result, world/final state, hashes/
snapshots where applicable; expected feedback is subject to owner-approved
contract/vocabulary/timing/persistence. "Must differ" = observable contract
must distinguish; "may remain equal" = can share final state/value or not needed
per operation/owner granularity.

| # | Scenario | Setup / conditions | Feedback dimensions must differ | May remain equal / constraints |
|---|---|---|---|---|
| 1 | **NoMove + NoInteraction** | Supported body; neural output explicit absence/NoMove/NoInteraction per approved decoder; no action. | Explicit NoMove vs NoInteraction absence vs accepted/blocked/failure/default/tie; no Move attempt/result, no Interaction attempt/result; Gravity result/final state (may no-fall/supported). | Final body/world/physiology basal may equal Move None/no-op; explicit absence vs other no-op must be semantic; current default cannot prove it without approved encoding. |
| 2 | **Move accepted and executed** | Supported floor; open E destination; Locomotion Move E; NoInteraction (confirmed combo). | Requested E/accepted/attempted/Move succeeded/displacement vs blocked/NoMove/non-Move; Interaction NoInteraction; final delta; Gravity no fall. | Final position/move cost/fatigue may be predictable baseline; Gravity no fall/supported same as other supported states; no interaction result should be expected. |
| 3 | **Move blocked by geometry** | Move E valid but destination blocked by Soil (and separate fixtures body/item/Plant/bounds); NoInteraction. | Accepted+attempted+blocked/no displacement vs NoMove/rejected/not-attempted/non-Move; optional blocker category if approved; Gravity result independent; final position unchanged. | Final body/world may equal NoMove/no-op; blocker category granularity may be collapsed/optional; Gravity may fall/no-fall depending world. |
| 4 | **Move accepted but no displacement** | Move valid but candidate blocked (Soil/body/etc), or Move None accepted no-op; include distinction fixture. | Requested direction/None vs accepted/attempted/blocked/no displacement; NoMove vs blocked; rejection vs valid no-op; no Move cost/fatigue where blocked/None. | Final position/world/final energy-fatigue may equal NoMove/no-op (basal/age); Gravity independent may differ; explicit accepted/blocked/None must be learned/carried not inferred final alone. |
| 5 | **Gravity displacement after neural Move** | Supported/unsupported floor; Move E succeeds to unsupported destination; Gravity candidate placeable; Move+NoInteraction. | Separate Move success/displacement, Gravity `fell`/Gravity result, final position/delta; Gravity not a neural Move; Move/Gravity costs distinct (Gravity no cost). | Final x+1,y+1/unsupported may be explained by feedback; support final may be 0 same as pre-move; Move cost/fatigue independent. |
| 6 | **Gravity displacement without neural Move** | NoMove/Move blocked or None; body unsupported; Gravity falls one cell; no action costs. | No Move request/attempt vs Gravity displacement result; final delta due Gravity only; Gravity result separate from Move/no-op; NoMove vs blocked Move if applicable. | Final position changed but Move did not; energy/fatigue basal/passive may be same as blocked/NoMove (no movement cost); support may be0 before/after. |
| 7 | **Move followed by Gravity cancellation of net displacement** | Body `(x,y)`; Move N succeeds to `(x,y-1)` placeable; Gravity S returns to `(x,y)`; NoInteraction or approved Interaction variant separately. | Move success+displacement vs Gravity fall+fell vs net final delta0; no inference no movement from final position; Move cost/fatigue vs Gravity no cost; final state same as no-movement baseline. | Final body/world/support may equal pre-tick/no-Move; energy/fatigue differ if Move cost applies; must not collapse; Gravity/diagnostics/feedback separate. |
| 8 | **Eat successful positive nutrition** | NoMove+Eat E (if owner confirms; current `{E,Eat}` simulation) ground Food at probe with positive freshness/nutrition; supported floor. | Requested Eat/type/direction/accepted/attempted/success state change; ground Food consumption/positive nutrition/energy change/counter action cost; Gravity no fall; target category ground vs carried/Plant as approved. | Final body/position/support may equal no Eat/minus item absence; energy increase/food removal visible but nutrition amount/cause needs feedback if needed; other interactions (no target/etc) must differ in outcome category. |
| 9 | **Eat zero nutrition but state mutation** | Food with freshness0 or nutrition truncates to0; or energy at maximum cap with positive nutrition; Eat consumes item/quantity or Plant tissue; supported floor. | Consumed state mutation success (`ate=true`/ExecutedWithStateChange/partial) vs no target/failure/no Eat; zero nutrition/energy-cap distinction if approved; action cost/physiology effect vs no Eat; item/Plant reduction/removal vs nothing. | Final energy may equal no Eat/basal/action cost effects can differ; body/support same; item may be removed in both positive/zero nutrition; zero nutrition consumption is not failure/no-op. |
| 10 | **Eat with no target** | Empty probe/carried-none/no Plant; Eat requested with direction; supported floor. | Eat requested/accepted/attempted/no target category vs NoInteraction/Eat not requested; `ate=false` vs consumed zero-value/success; counter/Eat cost vs no-target no action cost (basal only); optional failure reason. | Final body/world/item/Plant unchanged; final energy basal/passive may equal no action except counter change; `uniform_attempt_counter` increments but not neural input; final state alone lacks attempt/result. |
| 11 | **Stale Eat target** | Two organisms same tick (ascending slot) sense same single Food/limited Plant; earlier consumes/removes; later Eat re-resolves target/no fallback; supported floor. | Per-organism requested/attempted/actual result/order: first success vs second no-target/stale/failure; stale vs never-target if approved; separate Move/no Move/action results per organism. | Final target absent/reduced same global world; later energy/action cost may equal no target/no Eat apart from counter; later must not inherit first success; final state cannot attribute two-organism order alone. |
| 12 | **Pickup capacity failure** | NoMove+Pickup E (owner confirmation required if independent combo; current Pickup-only semantics) ground item at probe; inventory full or overload/item mass > capacity; valid direction. | Pickup requested/accepted/attempted/capacity failure vs success/no target/no direction/not requested; no state change vs carried inventory/ground change; cost not paid; direction/target category if approved. | Final ground/inventory/body unchanged may equal no Pickup/no-target/no direction; capacity vs no-target reason needs explicit feedback if approved; no pickup action cost visible solely final ratios. |
| 13 | **Drop placement failure** | NoMove+Drop E (confirmation required if independent combo) carried item; target Soil/body/item/Plant/OOB invalid (also empty inventory/first-slot failure fixture); valid direction. | Drop requested/accepted/attempted/blocked target/failure vs success/NoInteraction; carried item retained/inventory unchanged vs dropped ground; optional target/reason category; no drop cost. | Final inventory/ground/world unchanged may equal no Drop/empty inventory/no direction; target blocked categories maybe unnecessary detail; final state alone no cause; Gravity may interact with ground item only on success. |
| 14 | **Rest with fatigue** | NoMove+Rest (owner confirm combination if independent) fatigue>0; supported floor. | Rest requested/accepted/effective success (`rested=true`) vs fatigue0 no-op/suppressed/NoInteraction; cost paid/recovery applied vs basal/passive/move; fatigue/energy outcome vs final state; no direction/target. | Final body/world unchanged; final fatigue/energy values may overlap other restore/basal cases; exact cause needs feedback if behavior depends; no artificial direction. |
| 15 | **Rest without fatigue** | NoMove+Rest fatigue==0; supported floor; compare no-Rest/NoInteraction. | Rest requested but no-op/ExecutedWithoutStateChange/fatigue0 vs NoInteraction/no Rest vs suppressed; no rest action cost/passive recovery; no direction. | Final fatigue0/energy basal/world may equal no Rest/NoInteraction and passive; outcome semantics/no-rest distinction must be explicit if required; Gravity independent maybe fall if unsupported. |
| 16 | **Death/removal boundary** | Organism starves/dies in Physiology after Gravity (or dead-at-start) with carried items/Food; removal deterministic; black-box next tick slot reuse/new generation. | Lifecycle result alive/died/removed vs survivor; action/Gravity results before death vs no next neural evaluation; no feedback leaks to new organism/generation; dead-at-start no Gravity participation; carried items dropped/removed state. | Final world/body/slot freed may match no organism/no prior state; old action/gravity transient diagnostics must not be required persistent feedback; new generation fresh; final state after death has no organism; hashes/snapshot states differ per lifecycle. |
| 17 | **Snapshot save/restore continuation** | Multi-tick scenario with ambiguous outcomes (blocked Soil vs Move+Gravity cancellation; zero-nutrition Eat/partial/stale; Gravity blocked/support; physiology costs) save immediately after tick, restore fresh session, continue reference vs restored several ticks. | Pending/last feedback status and all independent Locomotion/Interaction/Gravity/final/physiology dimensions must be identical across reference/restored next eval; old v3 format no implicit feedback fields. | Final world/organism/controller outputs/hashes must restore exact; continuation behavior/actions/results/snapshots equal; if explicit feedback not persisted, causal distinctions may be lost—test must detect policy failure; old v3 snapshots legacy behavior preserved per owner policy. |
| 18 | **Old Snapshot v3 Bound Controller compatibility** | Save v3 snapshot with old Factory ID0/ID1 Bound controller network (old topology/outputs/schema), restore under new/future contract/decoder/factory policy; continue ticks; inspect outputs/actions/hashes/snapshot bytes. | Old Bound Controller topology/outputs byte/hash restoration vs new factory/organism binding; if legacy decoder/feedback semantics kept vs new semantics; no new feedback inputs injected/misinterpreted silently; old schema2/3 restore no migration. | Old world/body/organism/network records restore exact v3 fields/hashes; behavior must match owner compatibility policy; restored/new decoder semantics must be explicit; no migration assumed; old zero-synapse schema3 restore works structurally. |
| 19 | **Deterministic replay across GCC/Clang and sanitizer builds** | Run scripted multi-organism deterministic scenarios (actions/feedback/tie/absence/Gravity/snapshots) with GCC, Clang, ASan/UBSan builds (future authorized harness) compare states/feedback/actions/world/hashes/snapshot bytes. | Same deterministic feedback dimensions, state transitions, action/results, Gravity, final state/hash/snapshot bytes across compilers/sanitizers; no undefined behavior/overflow/uninitialized/stale data; fixed-capacity/no heap/FP/RNG/clock evidence. | Different compiler/sanitizer may have different debug output/timing/log strings; must not affect simulation state/feedback; no test/build/run performed in C.2.4; this is future validation requirement. |
| 20 | **Invalid/rejected vs accepted no-op** | Custom Controller invalid ActionKind/direction (failed tick) vs valid blocked Move/no-target Eat/Rest fatigue0; compare tick success/tick_count/diagnostics/feedback/world. | Rejected invalid command/failed tick vs accepted blocked/no-op/no-target/no-direction; no completed action result/feedback for invalid tick vs valid result category; controller state caveat; future per-intent rejection policy if approved. | World/body/final state may be unchanged in valid no-op and invalid pre-Move; tick success/tick count/diagnostics validity differ; final state alone insufficient; no tick/feedback implementation in C.2.4. |
| 21 | **Plant Eat partial/depletion/Flora** | Plant edible tissue; Eat bite smaller than biomass/tissue (partial) vs exhaust segment/plant (Flora clears overlay); supported/unsupported Soil fixture. | Interaction Eat success/partial/bite vs Plant final removed/regrown/Soil stabilization; Interaction result separate from later Flora phase; target category Plant vs Food; zero/positive nutrition if applicable; Gravity result/final after Flora. | Final body supported/world may resemble other Plant absence/default; final plant state can show tissue remaining or absent but not interaction cause/attempt/soil history; requires feedback/timing separation owner. |
| 22 | **Physiology cost attribution/combined scenarios** | Deterministic future harness scenarios (only for owner-approved combos): successful Move+successful Interaction; successful Move+failed Interaction; blocked Move+successful Interaction; NoMove+successful Interaction; Move+Rest; NoMove+Rest; compare energy/fatigue/health/age. | Separate Move/Interaction results, cost/recovery/fatigue effects vs final cumulative physiology; moved-suppression behavior; Rest effective/no-op/suppressed; no one final ratio proves cause. | Final energy/fatigue/health may coincide across combinations due caps/starvation/clamps/passive; owner physiology policy must be approved before expected exact values; unapproved combos remain analysis only. |
| 23 | **Independent decoder tie/absence semantics** | Future network/output fixtures: locomotion tie, interaction tie, NoMove+directional interaction, Move+NoInteraction, no positive outputs, explicit NoInteraction/NoMove; compare old vs new decoder versions/factory. | Locomotion result NoMove/abstain vs blocked/failed; Interaction NoInteraction vs failed/attempted; tie one group does not trigger other group; absence one does not block/trigger other; explicit default/NoCommand distinguished; old decoder/Factory compatibility. | Raw output value Q8.8 may be equal/ties in different groups; final body/world could be unchanged; decoder semantics/feedback must differ where required; no exact thresholds/indices chosen. |
| 24 | **Multi-organism deterministic ordering/feedback attribution** | Multiple organisms same tick: Move order blocking, Interaction target conflict/stale, Drop+Pickup same tick, Gravity y-desc/slot-asc/Soil stabilization, varying positions/ids/generations; repeat/replay. | Per-organism feedback bound to slot/generation; first/earlier actual result vs later no-op/stale/blocked; Gravity order/cause; final per-organism res/physiology; no cross-slot bleed/stale generation. | Aggregate world/item/Plant state may be same for different actor attribution; per-organism feedback must differ; final state alone cannot assign attribution; deterministic state hash/snapshot/replay. |

**Acceptance-test constraints:** deterministic integer/fixed-capacity Core;
no heap/FP/RNG/wall-clock in Core hot path; no test builds/runs authorized now;
tests should compare full neural state, Intent/Command/results, feedback
dimensions, world/organism state, diagnostics Viewer consistency, hashes,
Snapshot bytes; maintain old v3 compatibility/ID1 per owner policy; distinguish
current verified vs future contract scenarios so incomplete/unapproved features
are not reported as passing implemented behavior.

---

## 16. Owner Decision Register

### A. Architectural decisions already approved (only C.1 and C.2.3.1)

From C.1 / C.1.1 Owner ADR (accepted principles):
- ADR-01 Neural authority: network sole behavioral source; Core observes/
  validates/executes/reports; no hidden Wander/automatic Move on NoMove/Core
  replacement direction or AI.
- ADR-02 perception/decision/execution-feedback three-part contract; requested
  direction/action, Move result, Gravity result, final delta separate.
- ADR-03 continuous exploration intent generation independent of Food/`supported
  ==1`; not permission for Core movement/falling locomotion.
- ADR-04 Locomotion/Interaction separation principle (mechanism resolved as
  Option D in C.2.3.1).
- ADR-05 stateful neural behavior Option B primary direction; zero-state/init/
  snapshot/etc open.
- ADR-06 Gravity independent physical phase; `supported==0` not proof of free
  fall; `supported`/fall/block distinction; Airborne/horizontal-during-fall
  policy remains OPEN G1/G2/G3; Core no direction replacement.
- ADR-07 Core geometry validation only/no hidden substitute/exploration; any
  deterministic support needs separate approval.
- ADR-08 embedded constraints C++17/fixed-capacity/int-only deterministic hot
  path/no heap/FP/RNG/wall-clock; capacity constraints not auto permission.
- Snapshot/Factory/no-change constraints from C.1 and related owner principles.

From C.2.3.1 Owner Decision Record:
- Option D Independent Intent with Independent Core Validation approved as
  architectural direction.
- Locomotion Intent (direction/NoMove, no Interaction direction); Interaction
  Intent (type/NoInteraction, own direction if directional, no artificial
  direction for Rest/non-directional); directions independent.
- Core receives/independently validates both intents; result one doesn't
  substitute/replace other; Core no direction choice; failure one doesn't by
  itself auto-cancel second (architectural principle; concrete exceptions open).
- Combination statuses: only Move+NoInteraction admissibility confirmed and
  NoMove+NoInteraction permitted; NoMove+Eat, Move+Eat, Move+Pickup, Move+Drop,
  Move+Rest, NoMove+Pickup, NoMove+Drop, NoMove+Rest require separate
  confirmation.
- Current tick order preserved baseline (Move→Interaction→Food Decay→Flora→
  Gravity→Physiology/Death/Removal); no reorder.
- Decoder architecture requirements independent Locomotion/Interaction decoders,
  explicit absence, tie independence, no Interaction not auto Move, no
  Locomotion not block Interaction (details/channels/thresholds open).
- Feedback separation Locomotion/Interaction requested/accepted/executed/result,
  Gravity result, final state; no single action_success; causal feedback not
  replaced by sensors/transient diagnostics.
- Gravity/ADR-06 open preserved; airborne movement not permitted by separation;
  Locomotion Intent/Core Move Result/Gravity Result/Final State separately
  analyzable.
- Factory ID0 schema3 94/50, ID1 schema2 78/0 facts; ID1 unchanged without
  separate decision; current output channels not approved future decoder
  contract.
- No implementation authorized in C.2.3.1/C.2.4.

### B. Decisions still open (not answered here)

1. **Timing model:** Previous-tick Model A vs same-tick B vs split execution C
   vs derived final-state D (recommendation A non-binding; no selection);
   evaluation count/tick semantics, consumption timing, event/level/hybrid.
2. **Feedback persistence representation:** transient derived only vs explicit
   persistent Core feedback buffer vs existing neural `output_q8_8` vs Snapshot
   version extension/v4; ownership, lifecycle, clearing, generation binding,
   event consume-once/level; hash inclusion; old v3 compatibility/migration.
3. **Feedback vocabulary/failure reasons:** exact per-operation semantic states/
   categories, reason granularity (blocker type, no-target/stale/capacity/
   invalid/partial/zero nutrition/energy cap/Plant fate/Gravity no-fall reason),
   mutually exclusive enum vs orthogonal flags/hybrid, exact fields/values/bit
   widths; no states forced uniformly across operations.
4. **Neural input allocation:** which feedback dimensions become neural inputs
   vs remain Core internal/diagnostics; channel indices/counts, input schema,
   optional/required inputs, encoding/Q8.8 representation/default values;
   final-state observations to encode (body coords/delta/support/alive/age)
   vs feedback; avoid duplication.
5. **Simultaneous combination permissions/costs:** all eight C.2.3.1 combos
   requiring separate confirmation; physical exceptions to one-failure-not-
   cancel-other; Interaction target post-Move/stale/availability; target/result
   timing.
6. **Physiology decisions:** independent Move/Interaction costs; Move+Eat both
   costs; Move+Rest allowed/Rest blocks Move; fatigue/recovery precedence;
   successful Move+failed Interaction; blocked Move+successful Interaction;
   Pickup/Drop/Rest costs; energy/health/starvation/death edge; `moved` branch
   semantics for future contracts; cost/recovery feedback needs.
7. **Gravity/airborne:** ADR-06 G1/G2/G3 horizontal-during-fall policy still
   open; Gravity eligibility/attempt/block/support result reason detail and
   representation; no persistent falling velocity/state; Gravity feedback
   persistence.
8. **Factory/decoder/version compatibility:** Factory ID0 evolve in place vs
   new factory ID vs legacy split; schema4/new input/output channel counts/
   input/output neuron counts/topology/weights; decoder versioning/identification;
   old Bound Controllers restored from Snapshot v3 interpretation; ID1
   preservation/behavior; optional vs required feedback inputs; factory-generated
   and restored networks coexist/routing.
9. **Snapshot/state hash/migration:** whether new persistent feedback fields
   require Snapshot v4/extension layout/validation; what hash covers/version
   composition; old v3 snapshots/state hashes/known vectors/evidence/migration
   policy; no Snapshot v4/migration approved.
10. **Diagnostics/Viewer presentation:** future read-only separate Intents/
    acceptance/results/Gravity/final position/physiology/feedback status;
    fix inaccurate OR `Position changed`/ambiguous strings/missing Supported;
    ensure no Desktop behavior state dependency; no changes authorized.
11. **Lifecycle/feedback defaults:** first tick/new organism/no previous feedback,
    reset, death/removal, slot reuse/generation, Snapshot save/restore boundary,
    event consume/level defaults, failed tick/aborted Decide controller-state
    caveat; stale feedback rejection/clearing.
12. **Acceptance criteria:** mandatory subset/behavioral criteria/thresholds and
    cross-compiler/sanitizer/embedded/evidence policy; test timing/permitted
    stages; no implementation/tests now.

### C. Experimentally testable questions (deterministic Core experiments; none authorized/run now)

- For each owner-approved combination (if later allowed): target availability/
  post-Move position/Soil stabilization/earlier-organism conflict outcome
  behavior; blocked Move + Interaction; Move success + Interaction/Plant
  depletion; Move+Gravity cancellation with Interaction world effects.
- Final-state vs feedback derivability: which required distinctions disappear
  when using only current `Sensors`/encoded inputs vs explicit dimensions;
  body coords/delta/support/alive/age observability; whether support/fell/final
  position can distinguish Gravity cases; zero-nutrition/partial/Plant Flora
  effects.
- Physiology trajectories/energy/fatigue/health/death combinations for
  hypothetical/owner-approved scenarios (current moved-suppression/Rest branch
  vs alternatives); cost/fatigue trade-offs/edge clamps/starvation/death;
  what can be inferred solely from final physiology.
- Multi-organism ordering/stale target/conflict attribution and deterministic
  replay/snapshot behavior; event/level consumption under repeated/
  multiple evaluation/direct Controller calls; failed tick/control-state edge.
- Decoder/absence/tie behavior for independent intents under synthetic outputs
  once future decoder contract approved; old vs new controllers/decoder output
  behavior; Q8.8 threshold/saturation effects.
- Persistent feedback alternatives under save/restore/lifecycle/replay and
  fixed memory/ESP32-C6 RAM/flash/CPU/snapshot-size measurements; no numbers
  claimed without measurement.
- Viewer diagnostic readability/correctness for separate results vs actual Core
  state; no second simulation; no behavior influence.

### D. Decisions dependent on future Snapshot/Factory/compatibility decisions

- New feedback input channels/schema4/network input count/output neurons/
  synapses/weights/topology and Factory ID0 evolve/new ID/legacy/ID1 freeze.
- Decoder versioning/global decoder compatibility and old Bound Controllers
  restored from v3; schema/factory identity routing; old v3 snapshots/state
  hash/known vectors/evidence/replay updates; migration/no-migration policy.
- Explicit persistent feedback buffer fields/layout/ownership/hashing and
  Snapshot v4/extension/atomic restore validation; optional/required feedback
  fields; canonical/default/generation clearing; hash schema/version composition.
- Fixed memory/size/serialization/validation/embedded capacity consequences of
  new inputs/feedback fields/output channels/topology; no capacity increase
  automatic; ESP32-C6 measurement plan.
- Whether feedback can stay transient/derived-only with accepted causal
  limitations or requires new persistent serialization/version; this determines
  C.2.5 scope and implementation feasibility.
- Old Factory/schema/decoder compatibility and baseline updates for known
  vectors/evidence/old snapshot tests; any migration/legacy path.

---

## 17. Risks and Dependencies

### 17.1 Risks

1. **Diagnostics-to-neural overexposure:** turning every diagnostic/host field
   into neural input adds channels/topology/latency/duplication and may not be
   behaviorally useful; must justify causal need and avoid noise/overfitting/
   capacity consumption. Conversely under-exposure leaves causal distinctions
   unrecoverable.
2. **Causal misattribution from final-state sensors:** final position/support/
   energy can coincide for opposite causes (Move+Gravity cancellation, blocked
   vs NoMove, zero-nutrition vs failure, Gravity blocked vs supported, Rest
   fatigue0 vs no action); deriving feedback only from final state silently
   loses cause/attempt and can create wrong learning/behavior assumptions.
3. **Collapsing dimensions:** one `action_success`/`moved` flag conflates
   Locomotion/Interaction/Gravity, accepted/rejected, attempted/no-op/blocked/
   no-target/stale/capacity/partial/zero-value; violates ADR-02/03/04/Option D.
4. **Timing/authority drift:** same-tick or split-execution second evaluation
   changes tick/state semantics, doubles neural state transitions/cost, risks
   Core orchestration becoming hidden behavioral authority, breaks current
   snapshot/hash/baseline assumptions. Option D does not authorize it.
5. **Event/level/repeated evaluation bugs:** event consumption/ownership
   ambiguity can duplicate/drop feedback; level semantics can cause stale
   repeated responses; direct Controller eval/tests/failed tick/restore paths
   need deterministic rules.
6. **Persistence/Snapshot compatibility:** adding feedback fields changes fixed
   v3 layout/validation/bytes/hashes/old snapshot behavior; storing feedback in
   output_q8_8/counter/intent conflates semantics and clips/loses information;
   Snapshot v4/extension/migration policy/old Bound controller legacy behavior
   unresolved; diagnostics must never become required persistent state.
7. **Factory/schema/decoder capacity/compat:** feedback input channels/schema4/
   new topology/weights/output neurons/synapses may consume fixed capacities
   (128/192) and alter Factory ID0 94/50; old schema2/3 networks cannot receive
   new inputs without changes; global decoder/old restored controllers/ID1
   compatibility high risk; no automatic capacity increase.
8. **Physiology cost/suppression ambiguity:** current `moved` suppresses
   Interaction action cost and Rest recovery branch; simultaneous/combination
   costs/fatigue/health may produce misleading final physiology; final values
   cannot attribute cost; unhandled `moved&&rested` conflict; no new physiology
   approved.
9. **Gravity/airborne policy drift:** treating Gravity displacement as neural
   Move, using supported as fall proof, exposing invented velocity/falling state,
   or assuming horizontal movement while falling violates ADR-06/open G1/G2/G3.
10. **Combination/priority assumptions:** inferring approval of Move+Eat/
    Pickup/Drop/Rest or NoMove+Eat/Pickup/Drop/Rest from Option D violates
    C.2.3.1 status table; physical exceptions/target after Move/cost policy
    still open; must test/approve per combination.
11. **Lifecycle/stale feedback:** reset/death/removal/slot reuse/generation/
    first tick/failed tick must not leak old outcomes; old restored controllers
    must not consume new feedback inputs/topology unexpectedly; deterministic
    initialization/clearing/hashing required.
12. **Embedded cost/test complexity:** persistent buffers/records/new input
    channels/output channels/increased snapshot sizes consume fixed RAM/flash/
    code/CPU; deterministic tests across GCC/Clang/sanitizers/ESP32-C6 are
    required before implementation; no exact measurement claims made now.
13. **Viewer/diagnostics confusion:** current `Position changed` OR formula and
    ambiguous "no target or consumed"/"blocked/not moved" labels can mislead
    observers; Viewer must remain read-only actual-state diagnostic, not second
    behavior/persistent source; no Viewer changes now.

### 17.2 Dependencies

- C.1 ADR-01..08 + C.1.1 clarifications (authority, feedback separation,
  continuous exploration, Gravity/ADR-06, embedded constraints, Snapshot/hash).
- C.2.1 recurrent research (output_q8_8 neural state, zero-state/quantization/
  lifecycle; feedback not neural state; Snapshot v3 neuron state).
- C.2.2 execution feedback research (tick timing, diagnostics limitations,
  movement/Gravity/interaction taxonomy, Model A-D comparison, Snapshot v3
  feedback implications, embedded costs, test matrix, open decisions).
- C.2.3 Locomotion/Interaction contract & C.2.3.1 owner decisions (Option D,
  independent directions/intents, combination statuses, physiology/decoder/
  factory/snapshot/feedback open registers, tick order, Gravity/ADR-06 open).
- C.2.4 owner decisions on timing/vocabulary/input dimensions/persistence/
  combinations/physiology/factory; C.2.5 Factory/Version/Compatibility contract
  depends on them; implementation planning only after both owner-approved.

---

## 18. Recommended Next Sequence

**Evaluation of proposed sequence:** The sequence remains appropriate, with an
owner review gate before C.2.5 and implementation planning:

1. **C.2.4 — Sensor / Feedback Input Contract (this document, design only):**
   completes semantic dimensions/vocabulary/timing/persistence/Factory/
   compatibility/physiology/Viewer/test scenario analysis. Owner reviews and
   decides which dimensions are required, timing model, event/level vocabulary,
   persistence vs derived representation, combination permissions, physiological
   policy, and compatibility constraints. No implementation.
2. **Owner decision review of C.2.4:** resolve open items needed for C.2.5
   scope: are new feedback inputs/fields needed (vs existing/derived only);
   which dimensions/outputs/failure reasons; event/level and persistence; new
   schema4/channels; decoder versioning needs; Factory policy direction;
   Snapshot/version compatibility constraints. Without these decisions C.2.5
   cannot determine whether schema/factory/version changes are required.
3. **C.2.5 — Factory / Version / Compatibility Contract (design only, not
   started here):** depends on C.2.4 owner decisions and must define Factory
   ID0 policy (evolve/new ID/legacy), ID1 preservation, schema4/input channel
   counts/output channels/output neurons/synapses within fixed capacities,
   encoder/decoder/network validation changes, old Bound Controllers restored
   from Snapshot v3/legacy decoder behavior, Snapshot v3 compatibility vs
   extension/v4/hash composition/migration, optional vs required feedback
   inputs, fixed memory/embedded budget, known vectors/evidence/replay
   baselines. If owner chooses derived-only/no new inputs, C.2.5 still required
   for decoder/tie/old-controller/schema compatibility; do not skip it.
4. **Owner decision review of C.2.5:** approve compatibility/version/factory/
   snapshot/data decision and implementation scope; no implementation before
   explicit review.
5. **Separate implementation planning only after both contracts approved:**
   build deterministic acceptance/test harness from §15 and prior matrices first
   or alongside approved changes; verify GCC/Clang/sanitizers/old/new
   snapshots/replay/ESP32-C6 budgets; preserve ADR/option constraints and all
   compatibility guarantees. No C.2.5 start, code, tests, or implementation in
   C.2.4.

**Dependency note:** C.2.4 remains appropriately before C.2.5 because feedback
dimensions/timing/persistence/vocabulary determine whether new neural inputs,
schema, persistent fields, decoder/factory version changes are needed, which are
exactly C.2.5 inputs. Some C.2.5 questions (Factory/Schema/Snapshot mechanics)
can be researched preliminarily but should not be finalized before C.2.4 owner
decisions. This document does not start C.2.5 or implementation.

---

## 19. Source Audit References

### 19.1 Verified current source files / symbols

- `core/include/neuralworld/simulation.h`:
  - `ActionExecutionDiagnostics` (lines19–30): valid, command,
    moved/ate/picked/dropped/rested.
  - `GravityExecutionDiagnostics` (lines31–38): valid, fell.
  - `last_action_diagnostics`/`last_gravity_diagnostics` declarations;
    diagnostic slot arrays lines~138–151; `state_hash`, `state_hash_v3` private.
- `core/include/neuralworld/simulation_session.h`: public `create/reset/tick`,
  `simulation_hash/controller_hash/state_hash`, `network` read-only; private
  controller/simulation/scene_setup flags; diagnostics excluded comments.
- `core/src/simulation.cpp`:
  - `Simulation::tick` line1492; diagnostics reset1493–1501; preflight
    1504–1547; Sensor/Decide/validation; `move_phase` line1052; Interaction
    block ~1601–1885; Food Decay/Flora; `gravity_phase` line1422; Physiology
    ~1902–1926; Death marking/Removal (`remove_organism` line867); diagnostics
    population 1950–1972; `last_action_diagnostics`1975, `last_gravity_diagnostics`
    1989; `state_hash`2003, `state_hash_v3`2060.
  - `move_phase` validation/apply, `can_place_body`, `World::move_body` call,
    `moved` flag; Interaction Eat/Pickup/Drop/Rest conditions/outcomes;
    `decay_items`, `update_flora`.
- `core/src/sensors.cpp` / `core/include/neuralworld/sensors.h`:
  `Sensors` struct lines29–64; `gather_sensors` (direction probe
  center+2*dir, terrain/neighbor/item/food/freshness/plant/edible,
  `body_x/y`, `supported` three below cells Soil/OOB, `last_intent`,
  physiology/carry/age/alive); World vs Simulation overloads.
- `core/src/neural_io.cpp`: `encode_sensors` 80 input mapping (0..79; input39
  forced0); `decode_action` line127 current channels0..8/9..13 strict positive
  unique max/tie/default Move.
- `core/src/neural_controller.cpp`: `NeuralController::evaluate/decide` line
  around140–205; default ActionCommand returns; slot bind/clear/rebuild; state
  hashes; `factory_kind`.
- `core/include/neuralworld/neural_network.h` / `core/src/neural_network.cpp`:
  capacities128/192, schema channel constants, `NeuralInputs` 80,
  `NeuralOutputs`14, `Network::evaluate` fixed integer Q8.8 one-eval delay,
  `output_q8_8` persistent, `valid_channel`/validation.
- `core/src/neural_factory.cpp`: `build_default_network` schema3 80+14=94
  neurons/50 synapses, movement0..8/Eat10/blocker weights, no Pickup/Drop/Rest
  positive channels; `build_default_network_schema2` schema2 64+14=78/0;
  `add_default_schema3_synapses`; build context ignored.
- `core/src/organism.cpp` (`advance_physiology` lines111–183,
  `physiology_is_valid`, `initialize_organism`); `core/include/neuralworld/
  organism.h` `Organism` physiology/intent/uniform_attempt_counter,
  `MoveDir`/ActionKind related types.
- `core/src/world.cpp`: `is_solid`, `can_place_body` line541, `move_body` line626,
  `can_place_item`/`place_item`, `remove_item_deferred`/`remove_body_deferred`,
  `stabilize`, body/item/plant placement.
- `core/src/snapshot.cpp` / `core/include/neuralworld/snapshot.h`: v3 constants
  `kV3ControllerSlotSize=4637`/`kV3ControllerSectionSize=148384` lines454–460;
  `empty_neuron_is_canonical` line1017; controller factory kind validation
  `controller_factory_kind_v3`/parse >1 rejection lines3874/4026; neuron
  output_q8_8 write/read; old schema3 restore no migration; canonical inactive
  checks; simulation/controller/session hash verification/staging swap;
  diagnostics absent.
- `core/src/simulation_session.cpp`: session `create/reset/clear_state`,
  controller reset, hashes; `desktop/src/sim_runner.cpp:464-522` neural intent/
  snapshot diagnostics; `desktop/src/sim_runner.h:35-140`; `desktop/src/
  desktop_main.cpp:130-160` action result labels, `407-470` diagnostics panel,
  `730-755` selected organism panel.

### 19.2 Prior documents studied (read-only; not modified)

- `docs/analysis/stage06_3_c1_owner_decisions/ARCHITECTURE_DECISIONS.md` (ADR-01
  ..ADR-08, C.1.1 clarifications, open C.2 questions/principal/acceptance)
- `docs/analysis/stage06_3_c2_1_recurrent_research/RECURRENT_INITIALIZATION_RESEARCH.md`
- `docs/analysis/stage06_3_c2_2_execution_feedback/EXECUTION_FEEDBACK_RESEARCH.md`
- `docs/analysis/stage06_3_c2_3_locomotion_interaction/LOCOMOTION_INTERACTION_CONTRACT.md`
- `docs/analysis/stage06_3_c2_3_1_owner_decisions/LOCOMOTION_INTERACTION_DECISIONS.md`
- `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md`

### 19.3 Existing tests referenced for verified current behavior (read-only; not run)

- Sensor/io/decoder: `tests/test_sensors.cpp`, `tests/test_plant_sensors.cpp`,
  `tests/test_neural_io.cpp` (channel mapping/tie/default/action kinds/
  repeatability).
- Neural controller/network/factory: `tests/test_neural_controller.cpp`,
  `tests/test_neural_network.cpp`, `tests/test_neural_factory.cpp`.
- Simulation/actions/Gravity/physiology: `tests/test_simulation.cpp`,
  `tests/test_simulation_session.cpp` (B1/B2 production behavior/Gravity/
  snapshots/stale target), `tests/test_movement.cpp`, `tests/test_carry.cpp`
  (Pickup/Drop/capacity/blocked/same-tick), `tests/test_decay_rest.cpp`
  (Food Decay/freshness/Rest/fatigue/movement cost), `tests/test_plant_eat.cpp`
  (Eat Plant/counter/zero-bite/depletion/Flora), `tests/test_organism.cpp`
  physiology.
- Snapshot v3/restore/hash: `tests/test_snapshot_v3_controller.cpp`,
  `tests/test_snapshot_v3_hash.cpp`, `tests/test_snapshot_v3_behavioral.cpp`,
  `tests/test_snapshot_v3_plants.cpp`, B1/B2 snapshot continuation tests.
- Desktop diagnostics/behavior baseline: `desktop/tests/test_sim_runner.cpp`,
  B3 capture report evidence (prior stage, read-only reference).

### 19.4 Verification boundary

This phase used read-only source/test/document inspection. No tests were added
or run, no builds/CMake/compiler/sanitizers were executed, no production/
header/test/Desktop/Viewer/CMake/Factory/topology/weight/sensor/decoder/
ActionCommand/tick-order/Gravity/physiology/Snapshot/state-hash/evidence files
were modified, and no staging/commit/push/reset/rebase/stash/amend/checkout/
branch-switch/clean/delete/move/rename/revert operations were performed. Only
the new research directory and this single document were created.



