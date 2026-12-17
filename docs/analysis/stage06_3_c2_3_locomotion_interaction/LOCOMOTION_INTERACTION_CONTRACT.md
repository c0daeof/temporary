# Stage 06.3-C.2.3 — Locomotion / Interaction Separation Contract

Status: **DESIGN RESEARCH ONLY**. No implementation, no decoder change, no
production behavior change, and no final owner decision are authorized by this
document.

Baseline verified directly against the repository: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40`. All pre-existing modified and
untracked files were preserved unchanged.

Labels used below:

- **Verified:** observed directly in current repository source/tests.
- **Analysis:** derived from verified behavior.
- **Candidate / option:** architecture to compare, not approved.
- **Recommendation:** non-binding suggestion for later owner review.
- **Open / owner decision:** requires explicit owner approval.

This document does not select final channels, channel indices, thresholds,
network topology, weights, Factory ID0 changes, a new Factory ID, a new
schema, Snapshot v4, a state hash change, simultaneous Move + Eat approval, or
a final decoder/core policy.

---

## 1. Executive Summary

1. **Current Locomotion and Interaction are not independent intents.** The
   production interface has one `ActionCommand{MoveDir move; ActionKind action;}`
   and one `decode_action(NeuralOutputs)` function. Two output channel groups
   are decoded independently into these two fields, but Core Move phase executes
   physical translation **only if `command.action == ActionKind::Move`**.
   For Eat/Pickup/Drop/Rest, `command.move` is reused as an **interaction
   direction operand**, and Move phase skips physical locomotion. For Rest,
   direction is ignored. Therefore the decoder can populate both fields, but
   current Core semantics are "Move **or** Interaction," not simultaneous
   Move + Interaction.
2. **Interaction currently can and does execute without locomotion; locomotion
   can execute without interaction.** Eat/Pickup/Drop/Rest never translate the
   body in Move phase (only Gravity may later move it); Eat ground/carried/
   Plant/Pickup/Drop/Rest run in Interaction phase. Conversely an
   `ActionKind::Move` command never runs the Interaction branch; unique
   positive locomotion output with no Interaction action selects pure Move.
   There is no explicit `NoAction`/`NoInteraction` enum: `MoveDir::None` with
   default/fallback `ActionKind::Move` is the de facto no-move/no-interaction
   command, while an action-group tie or non-positive output falls back to
   `ActionKind::Move` (which can unexpectedly become physical locomotion if the
   locomotion group selected a direction).
3. **Absence of action is not represented as a first-class independent
   intention.** `ActionKind` has Move/Eat/Pickup/Drop/Rest only; `ActionKind::
   Move` is both a real locomotion action and the default/no-interaction value.
   `MoveDir::None` means no direction (and Move None resets `organism.intent` to
   None); there is no separate `ActionDirection` symbol in the repository.
   Actual symbols are `MoveDir` and `ActionKind`; `ActionCommand` fields are
   `move` and `action`.
4. **A single direction parameter cannot express key independent-intent
   scenarios.** Because `command.move` is one field, current code cannot express
   `Move E` while simultaneously requesting `Eat W`/`Pickup W`, nor represent a
   separate NoMove locomotion intent together with a directional Interaction
   intent. Current `ActionCommand{E,Eat}` does cause Eat East with no physical
   Move, but only because non-Move action suppresses locomotion and reuses the
   single field as Interaction direction; the locomotion NoMove intent is not
   independent. Conversely current ground/Plant Eat with `move=E` actually
   means Interaction East with no Move; this is why Factory ID0 food/plant
   signals select movement-channel outputs and Eat output channel 10
   simultaneously but result in **Eat with no locomotion** (Eat suppresses
   movement via the current ActionCommand encoding, the exact issue ADR-04 asks
   to separate). Carried-Food Eat can work with `MoveDir::None`.
5. **Core distinguishes invalid commands from valid no-op outcomes, but never
   chooses an alternative direction.** Invalid ActionKind/MoveDir fails
   validation and aborts the tick before Move (no completed action result;
   controller state may already have advanced during Decide, no rollback).
   Valid blocked Move/no-target Eat/Pickup/Drop/Rest at zero fatigue completes
   the tick successfully with success flags false and `ActionExecutionDiagnostics`
   valid for living survivors; diagnostics omit failure reasons/coordinates/
   deltas/attempt flags.
6. **Current next-tick neural feedback has no execution result channel.**
   `NeuralController::decide` receives only `Sensors` encoded into the existing
   80 input channels plus internal `Network` state (existing `output_q8_8`;
   Factory ID0 has no recurrent feedback topology). `Sensors` does not encode
   action outcome/attempt/failure reason, body coordinates/delta, alive/age, or
   Gravity result. `ActionExecutionDiagnostics` and
   `GravityExecutionDiagnostics` are transient host read-only structures,
   cleared each tick, not serialized and excluded from state hashes. C.2.2
   established the previous-completed-tick causal boundary; no same-tick neural
   consumption exists.
7. **Verified tick order is unchanged and constrains simultaneous Move +
   Interaction.** Move runs before Interaction; Interaction targets are
   re-resolved using current World/body position after all Move phase
   movement, and after earlier organism slots' Interaction. If simultaneous
   Move + Interaction were allowed, direction-based target probes would be
   relative to the **post-Move body position**, not the pre-Move sensed
   position; Interaction effects can alter Food/Plant/Inventory/Soil before
   Food Decay/Flora Update/Gravity; Gravity remains an independent later phase
   and may move or return body coordinates after both. Current Physiology also
   suppresses Interaction action cost and Rest recovery when `moved == true`;
   these are open policy consequences of any simultaneous-action decision, not
   something to silently preserve or invent.
8. **Options A–D are compared without a final owner decision.** Option A
   (exclusive operation) is closest to current effective semantics and lowest
   cost but limits expressiveness and conflicts with the ADR-04 principle if
   Eat suppresses Movement merely through encoding; Option B (independent
   Locomotion + Interaction) and Option D (independent intents validated/
   executed separately by Core) give causal clarity and simultaneous-action
   capability but require explicit independent-direction, tie/absence,
   ordering/cost/target, feedback, factory/schema/snapshot decisions; Option C
   (priority/conflict rule) is intermediate but risks hidden/ambiguous
   suppression unless requested vs effective outcomes are reported. Non-binding
   recommendation for further specification is **Option D-style independent
   intents with independent Core validation/results**, preserving current
   phase order and ADR-01/ADR-04/ADR-06 boundaries, with all policy questions
   explicitly owned. No option is approved here.
9. **Snapshot v3/Factory/decoder compatibility is a first-order constraint.**
   Factory ID0 is schema 3, 80 inputs/14 outputs, 94 neurons, 50 synapses;
   Factory ID1 is schema 2, 64 inputs/14 outputs, 78 neurons, 0 synapses.
   Current schema-3 output space uses all 14 channels (9 locomotion-direction
   channels + 5 action-kind channels). A conceptual full independent Locomotion
   direction + Interaction kind + independent Interaction direction exceeds
   14 outputs if encoded naively; new output channels/count would require
   schema/factory/network/snapshot compatibility decisions. Even if channel
   count stays 14, changed decoder semantics would reinterpret old Bound
   Controllers restored from Snapshot v3 (decoder is global/not versioned and
   has no factories/schema parameter); old saved topology bytes restore without
   migration, and changing behavior affects controller/session state hashes,
   known vectors, and baselines. No Snapshot v4/hash/factory change is proposed
   or made here.

---

## 2. Confirmed Current Implementation

### 2.1 Symbol/source facts

Verified directly in current source (not only prior documents):

- **`ActionKind` / `ActionCommand` / `Controller`**:
  `core/include/neuralworld/controller.h` lines 10–35.
  `ActionKind` = `Move=0, Eat=1, Pickup=2, Drop=3, Rest=4`;
  `ActionCommand` has `MoveDir move = MoveDir::None` and
  `ActionKind action = ActionKind::Move`; default `ActionCommand{}` is
  `{None, Move}`. `Controller::decide` receives read-only `Sensors` and
  `Organism`, no World/Simulation access.
- **`ActionDirection`:** no such symbol/type exists in current repository
  (`grep` over core/desktop/tests/docs found none). The actual direction type is
  `MoveDir` (declared in `core/include/neuralworld/organism.h`), used for both
  locomotion direction and the current Interaction direction operand.
- **`Sensors` / `encode_sensors`:** `core/include/neuralworld/sensors.h`,
  `core/src/sensors.cpp`, `core/src/neural_io.cpp`.
  `gather_sensors` probes 8 directions at `center + 2*dir`, direction terrain
  OOB/Soil, neighbor body, ground item present/food/freshness, Plant
  present/edible, below-three-cell `supported` (Soil/OOB only), `last_intent`,
  physiology/carry ratios. `encode_sensors` emits schema-3 80 Q8.8 inputs:
  0–7 OOB, 8–15 Soil, 16–23 neighbor body, 24 supported, 25–33 one-hot
  `last_intent`, 34–38 ratios, 39 forced 0, 40–47 item present, 48–55 food,
  56–63 freshness, 64–71 plant present, 72–79 plant edible.
  Body coordinates (`body_x/body_y`), alive, age, previous outcome/attempt,
  and Gravity result are **not encoded** into neural inputs.
- **`decode_action`:** `core/src/neural_io.cpp` around lines 117–170.
  No schema/factory/version argument; deterministic Q8.8 threshold logic.
  Full algorithm is documented in §9.
- **`NeuralController`:** `core/src/neural_controller.cpp`
  (`NeuralController::decide`, `evaluate`). On first bind it clears/builds via
  factory, validates schema 2/3 network, binds, then evaluates: encode_sensors
  → `Network::evaluate` → `decode_action`. If network evaluate fails it returns
  default `ActionCommand{}`. For invalid slot/generation/dead/failed binding it
  returns default `ActionCommand{}`; `decide` is `noexcept`.
- **`Network::evaluate`:** `core/src/neural_network.cpp` / `core/include/
  neuralworld/neural_network.h`: fixed 128 neurons/192 synapses, schemas:
  schema1 40/9, schema2 64/14, schema3 80/14; integer Q8.8 arithmetic,
  one-evaluation delay for non-Input sources, simultaneous commit of active
  non-Input outputs; no heap/FP/RNG/clock in evaluator.
- **`Factory ID0` / `Factory ID1`:** `core/src/neural_factory.cpp`.
  ID0 (`build_default_network`) = schema 3, 80 Input +14 Output =94 neurons,
  50 enabled synapses, all Identity, biases0; no Hidden neurons/recurrent
  topology. Synapse wiring: supported (24) → movement W/E/N; food inputs
  (48–55) → each movement direction; edible Plant (72–79) → all movement
  directions; blockers subtract on N/E/W; food/edible Plant → Eat output
  channel 10 (weight 128). No positive synapses to action channels 9, 11, 12,
  13; no Pickup/Drop/Rest selection currently. ID1
  (`build_default_network_schema2`) = schema 2, 64 Input +14 Output =78
  neurons, 0 synapses. Both factories ignore `NetworkBuildContext`
  (`seed`, `organism`). Unchanged in this phase.
- **`Simulation::tick`:** `core/src/simulation.cpp`, starts line 1492.
  Tick order:
  `Preflight → Environment derivation → Sense → Decide → ActionCommand validation
  → Move (move_phase) → Interaction → Food Decay → Flora Update → Gravity
  (gravity_phase) → Physiology → Death Marking → Removal → action diagnostics
  population → tick_count++`.
  Details and constraints are recorded in §2.2 and §11.
- **`Simulation::move_phase`:** `core/src/simulation.cpp:1052–1165` (validation
  and apply loops), `World::can_place_body`/`move_body` in
  `core/src/world.cpp:541–649`. Only `ActionKind::Move` attempts translation.
- **Interaction phase:** `core/src/simulation.cpp` Interaction block around
  lines 1601–1885: Eat/Pickup/Drop/Rest ascending organism slot, uses
  `commands[i].move` as direction operand; deferred item removal and one
  `stabilize()` if ground occupancy changed.
- **`Simulation::gravity_phase`:** `core/src/simulation.cpp:1422–1490`, after
  Flora Update before Physiology; fixed stack sort by pre-phase `body.y`
  descending then slot ascending; `can_place_body` full destination; one-cell
  vertical fall with per-move stabilize; no energy/fatigue/intent/ActionCommand
  mutation.
- **`AdvancePhysiology`:** `core/src/organism.cpp:111–183`.
  Current cost selection: if `moved[i] == 0`, then successful Eat/Pickup/Drop
  action cost or Rest cost is passed; if `moved[i] != 0`, no interaction action
  cost is passed. `advance_physiology(..., moved, resting)` applies movement
  cost/fatigue increase if moved; `else if (resting)` applies rest recovery;
  `else` passive recovery. Thus if both moved and rested were ever true, current
  physiology would take moved branch and ignore rest recovery/rest energy cost.
- **Diagnostics:** `core/include/neuralworld/simulation.h:19–38`:
  `ActionExecutionDiagnostics{valid, command, moved, ate, picked, dropped,
  rested}` and `GravityExecutionDiagnostics{valid, fell}`. Cleared at tick
  start; Action diagnostics populated after Removal only for living survivors;
  Gravity diagnostics populated during Gravity; not serialized/hashed.
- **Snapshot v3:** `core/src/snapshot.cpp`: controller slot size4637 bytes,
  section148384 bytes (32 slots); fixed128 neuron×12 +192 synapse×16 +29 header;
  factory kind accepted only0/1; old schema2/schema3 controllers restore as
  stored; diagnostics not serialized; `state_hash_v3`/controller hashes include
  topology/weights/biases/outputs/ids/schema/factory binding.

### 2.2 Verified tick phases relevant to separation

1. **Preflight** validates global item ownership/inventory consistency, Active
   organism slot/generation/physiology/body 3x3, Plant registry/overlay; dead-
   at-start validated but excluded from Sense/Decide.
2. **Environment** `current_environment = environment()` computed after
   preflight/Plant validation, held for later Flora Update.
3. **Sense** gathers `Sensors[i]` for each Active living organism ascending
   slot from pre-mutation World/Plant/Organism.
4. **Decide** calls `controller.decide(sensors[i], organism)` for all Active
   living organisms ascending slot before any world mutation; stores commands
   and present flags. One neural evaluation per living organism; no post-action
   evaluation.
5. **ActionCommand validation** checks `valid_action_kind(commands[i].action)`
   and `direction_vector(commands[i].move, dx,dy)` for all living present.
   Invalid values return a tick error before Move/world mutation.
6. **Move**: `move_phase` validates all living present decisions/ids/bodies and
   then applies ascending slot. It **skips any organism whose action !=
   `ActionKind::Move`**. For `ActionKind::Move`, it sets
   `organism.intent = command.move`; `MoveDir::None` continues without
   translation; non-None validates candidate body `(x+dx,y+dy,3,3)` via
   `World::can_place_body(candidate,self)`; if placeable, `World::move_body`
   updates body and calls `stabilize()` (Soil can fall and affect later
   organisms); `moved[i]=1`; otherwise blocked no-op (`moved=0`) with no error.
   Move phase uses current body at apply time (earlier organisms may have moved
   first). It does not resolve interaction targets.
7. **Interaction**: all living Active organisms ascending slot. Move was already
   applied. `Rest` sets `rested=1` iff `fatigue>0` (world unchanged). Other
   branches skip Move action; Eat/Pickup/Drop use `command.move` as direction
   operand (has_direction = move != None); target probe uses **current body
   position after Move phase** `(body.x+1+2*dx, body.y+1+2*dy)`. Eat ground Food
   priority (only Food quantity>0; requires direction), carried Food fallback
   (first carried Food inventory slot; works without direction), Plant fallback
   if no Food consumed (requires direction; deterministic segment selection via
   counter_before+slot modulo edible_count). Pickup requires direction ground
   item/inventory/capacity; Drop requires direction first valid inventory slot
   and target placeable; Rest ignores direction. Earlier organism Interactions
   mutate World/Inventory/Plant before later organisms interact; deferred item
   removals and one `stabilize()` if ground occupancy changed at end.
8. **Food Decay** after Interaction: ground Food ascending world item slot,
   then carried Food ascending organism slot/inventory order; freshness decreases;
   Material unchanged; fully consumed removed items skipped.
9. **Flora Update** `current_environment`: removes zero-tissue non-root
   segments/clears Plant missing root/stem, applies environment-gated regrowth/
   growth, updates overlay, stabilizes if occupancy changed. Depleted Plant from
   Interaction is removed/trimmed here, not immediately in Interaction.
10. **Gravity** after Flora Update: eligible Active living valid 3x3 bodies;
    stack sort by pre-phase `body.y` descending/slot ascending; candidate
    `Body{x,y+1,3,3}` must pass `can_place_body`; success moves one cell down and
    `stabilize`s; Soil/body/item/Plant/bounds block; no movement cost/fatigue/
    intent/ActionCommand change. Independent from Move/Interaction; may move
    body after both, including undo Move vertical displacement.
11. **Physiology** ascending Active living: basal cost always; if moved==0,
    apply successful interaction/rest action cost; if moved!=0 no interaction
    action cost; movement cost/fatigue if moved; rest recovery if resting and not
    moved; else passive recovery; age/health/starvation/regeneration; can mark
    alive=false.
12. **Death Marking** sets `intent=None` for Active !alive, no removal yet.
13. **Removal** ascending Active !alive: removes body, deterministically returns
    carried items to ground footprint/ring (losing items with no placeable cell),
    clears inventory, stabilizes, frees organism slot. Dead-at-start removed here.
14. **Diagnostics** populated after Removal for Active living present organisms:
    `command`, `moved`, `ate`, `picked`, `dropped`, `rested`; Gravity diagnostics
    already populated during Gravity. `tick_count_` increments (saturating) if
    tick succeeded. Failed tick does not increment tick count; no rollback for
    earlier mutations; controller state may change during Decide before
    validation failure.

### 2.3 Current phase-order consequence

Interaction occurs after Move and re-resolves targets from live current body/
World; it is not based on Sense snapshot alone. A Move can change the body
position used for Interaction probe coordinates; earlier organisms can change
body/Item/Plant/Soil before later ones interact; Interaction can remove items/
Plant segments and trigger stabilization before Food Decay/Flora Update/Gravity;
Gravity can then move the body independently. Any option adding simultaneous
Move+Interaction needs to respect/define this order and these target/effect
interactions; this document does not propose changing phase order without
justification.

---

## 3. Separating Neural Intent, Core Command, Execution Result

These three layers must remain distinct in every option/contract:

| Layer | Meaning | Current representation | Current observability |
|---|---|---|---|
| **Neural Intent** | What the network requested: locomotion direction/no-move and interaction action/kind/required direction/no-interaction (future independent contract; current network emits a single `ActionCommand` via decoder) | `NeuralOutputs` values → `decode_action` output; `ActionCommand` fields | Not separately persisted as a structured intent record; current `ActionCommand` carries both fields but conflates semantics. Diagnostics `command` only transient for living survivors. Neural outputs are executed by decoder/controller, not exposed as separate intent object. |
| **Core Command** | What Core validated/accepted for execution: each independent command (locomotion and/or interaction) and whether validation accepted/rejected it | `Simulation::tick` validates `ActionCommand` action kind/direction; Move validation checks presence/id/body; interaction is interpreted in Interaction phase | Validation failure returns tick error before world mutation (no completed command); valid accepted command is not persistently stored as a contract. Current diagnostics `command` reflects processed command transiently; blocked/no-target is accepted command with false result. |
| **Execution Result** | What actually happened for each operation: locomotion succeeded/blocked/no-move/non-locomotion; interaction succeeded/failed/no-op and behaviorally relevant result; Gravity outcome separate; final state | Move `moved` flag; Interaction `ate/picked/dropped/rested` flags; Gravity `fell` flag; World/Inventory/Plant/Physiology effects; `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` transient | Next neural evaluation currently sees no execution result inputs except current-state sensors and persistent network state; diagnostics are read-only host APIs only, not serialized/hashed. |

Rules to keep explicit:

- Never collapse Locomotion result, Interaction result, Gravity result, and final
  net displacement into one `action_success`/`moved` flag.
- Requested direction ≠ Interaction direction where both are independent;
  validated Core command ≠ attempted execution; valid accepted but blocked/
  no-target/no-op is not a tick validation error; invalid command is not an
  execution result.
- No-result/NoMove/NoInteraction must be conceptually distinguishable from
  failed/blocked/no-target/success, where behavior depends on it.
- Core never chooses an alternative direction/Interaction and never runs hidden
  Wander/state machine. It validates/executes/rejects/reports; next decision is
  neural.

---

## 4. Direct Answers to Current Contract Questions

### 4.1 How is Move direction currently related to Interaction direction?

They are the **same single `ActionCommand.move` field**. For
`ActionKind::Move`, `move` is locomotion direction (including None for no
translation; Move than `move_phase` also writes it to `organism.intent`). For
Eat/Pickup/Drop, `move` is interpreted as Interaction direction relative to the
current body center probe (`center + 2*dir`); physical Move phase skips those
actions. For Rest, `move` is ignored. Thus direction is shared, not independent:
if an action is non-Move, a non-None `move` is an interaction operand and **not**
a Move request; if an action is Move, `move` is locomotion and Interaction does
not run.

### 4.2 What happens if ActionKind is not Move but a direction is given?

`move_phase` skips the organism entirely: no physical translation, `moved=0`,
no movement cost/fatigue, `organism.intent` is **not updated** (remains last
Move intent or None). Interaction then uses that direction:
- Eat: target ground Food/Plant at `body center +2*dir`; carried Food fallback
  can still consume carried Food if no valid ground Food; counter increments;
- Pickup: tries ground item at directional probe; requires direction;
- Drop: tries placing first valid inventory item at directional target; requires
  direction;
- Rest: direction ignored; no world mutation; rests iff fatigue>0.
Earlier/later organisms' moves/interactions can affect target/current body.

### 4.3 Can Interaction execute without Move?

**Yes, currently every Interaction action executes without physical Move**:
Move phase skips when action != Move; Interaction runs after Move against
current body/World. `NoMove + Eat/Pickup/Drop/Rest` is inherently the current
mode when selecting those actions. However, current single `move` field means
"no locomotion" and "directional Interaction" cannot both be expressed: e.g.,
`ActionCommand{None, Eat}` has no ground/Plant direction (only carried-Food
fallback works), while `ActionCommand{E, Eat}` has move=E interpreted as
Interaction direction East with no locomotion (no separate NoMove intent). There is no way to request `NoLocomotion + Eat East` with separate
parameters in current `ActionCommand`.

### 4.4 Can Move execute without Interaction?

**Yes.** `ActionKind::Move` causes `move_phase` to run translation (if non-None
and placeable) and Interaction branch skips action Move. Locomotion with
direction unique positive and no/nonpositive/tied action group selects
`ActionCommand{move=dir, action=Move}` → Move without Interaction. Move None
does not translate. ActionKind Eat/Pickup/Drop/Rest does not physically move
(only Gravity may later move).

### 4.5 How is absence of action represented?

No explicit `NoAction`/`NoInteraction` enum exists. Current representations:
- `ActionCommand{MoveDir::None, ActionKind::Move}` is default/no-move/no-
  interaction (Move phase sets intent None, no translation; Interaction skipped).
- Decoder returns that default when no movement channel is unique positive max
  (or channel8 None unique max) and action group tie/nonpositive leaves default
  `ActionKind::Move`.
- If action group is tie/nonpositive but movement group has unique positive
  non-None direction, decoded action defaults to `ActionKind::Move`, so it
  becomes **Move**, not no-action. If action group unique positive selects
  channel9 Move, it also becomes Move with decoded direction.
- If action group unique positive selects Eat/Pickup/Drop/Rest, absence of
  direction is `move=None`; Rest valid (no direction), Eat carried fallback
  valid, ground/Plant Eat/Pickup/Drop no-direction become valid no-ops; still no
  explicit NoInteraction bit. `ActionKind::Move` doubles as locomotion and
  default/fallback action kind.
- Failed binding/dead/invalid `NeuralController::decide` also returns default
  `ActionCommand{}` = `{None,Move}` (indistinguishable at command value level
  from intentional no-op).

### 4.6 What happens on conflicts of multiple positive outputs?

Detailed algorithm in §9. Summary (verified):
- Locomotion group channels0..8: only strict positive unique maximum and
  channel !=8 (None) yields a non-None `move`; any tie (including channel8
  tied), zeros/negatives, or unique max on channel8 yields `move=None`.
- Action group channels9..13: strict positive unique max yields
  `ActionKind(channel-9)`; any tie or nonpositive yields default
  `ActionKind::Move` (not NoAction).
- Groups are decoded independently; no direct "action vs move conflict" check
  between groups. If action group resolves Eat/Pickup/Drop/Rest, non-None move
  is used as interaction direction and Move phase skips locomotion. If action
  group resolves/falls back to Move, unique positive movement yields physical
  Move; movement tie/nonpositive yields `{None,Move}` no-op.
- Current decoder can emit `{E, Eat}` for unique positive E (channel2) and Eat
  (channel10); this is a legal `ActionCommand` but **current Core executes Eat
  East with no locomotion**, not Move + Eat. Factory ID0 food/plant produces such
  both-group outputs and thus current Eat suppresses locomotion.
- Multiple `ActionKind` positive values with a tie -> fallback Move; multiple
  move positive tie -> no Move, while action may still resolve Eat/Pickup/Drop/
  Rest (interaction attempts without direction as applicable). No exceptions/
  warnings; decoder always returns a valid `ActionCommand` (unless custom
  controller bypasses decoder and returns invalid enum caught by tick
  validation).

### 4.7 Can current decoder express simultaneous Move + Eat?

**Raw fields yes, execution semantics no.** `decode_action` decodes movement
direction from channels0..8 and action kind from channels9..13 independently,
so `ActionCommand` can contain both `move != None` and `action == Eat` (indeed
Factory ID0 Food/Plant wiring causes both groups positive). But Core Move phase
checks `if (commands[i].action != ActionKind::Move) continue;`: for Eat it does
not translate; Interaction Eat uses `command.move` as direction. So current
architecture cannot execute physical Move and Eat in the same tick; it executes
Eat-only (plus independent Gravity). "Simultaneous Move+Eat" is unapproved and
unimplemented.

### 4.8 How does Core distinguish an invalid command from a valid command with zero result?

- **Invalid command:** post-Decide validation fails when `valid_action_kind`
  rejects ActionKind or `direction_vector` rejects MoveDir (custom controller
  only; decoder maps only valid enums). `Simulation::tick` returns error before
  Move; no completed tick, no `tick_count_` increment, no action diagnostics
  populated; pre-Decide simulation world not yet mutated, but controller state
  may already have changed and cannot roll back. `move_phase` validation also
  rejects missing living decision/invalid presence/bad id/body; all before
  apply pass.
- **Valid command with zero result:** validation passes; e.g., Move blocked by
  geometry (`moved=0`, no error), Move None (`moved=0`), Eat no target/no
  edible (`ate=0`, counter increments), Pickup full/no item (`picked=0`), Drop
  occupied/empty inventory (`dropped=0`), Rest fatigue0 (`rested=0`). Tick
  succeeds, physiology basal runs, diagnostics valid for living survivors, no
  error. Diagnostics omit reason/attempt distinction and are host-only.
- Core does not choose alternate directions; next tick decision is neural.

### 4.9 What results are available to the next neural evaluation?

Currently not exposed as neural execution feedback:
- Next `NeuralController::decide` gets `Sensors` (gathered at next tick Sense
  from final World/Organism/Plant state) encoded via `encode_sensors`, plus
  persistent network `output_q8_8`/topology state from controller records.
- `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` are **not**
  arguments to `Controller::decide`, not serialized, not hashed, and not
  included in `Sensors` or `encode_sensors`. They are host read-only APIs after
  tick only.
- Encoded inputs omit action outcome/attempt/failure reason, Gravity result,
  body position/delta, alive/age, previous action kind. The only action-related
  input is `last_intent` one-hot (25..33) from `Sensors.last_intent`, which is
  `Organism::intent` last Move direction updated only by `ActionKind::Move`
  (including None), unchanged by Eat/Pickup/Drop/Rest; not a result or action
  kind.
- Final-state sensors can reflect consequences indirectly: moved body changes
  future directional probes/support/positions if encoded? body coordinate itself
  isn't encoded, but probe neighborhood changed; support/ratio/item/plant
  channels reflect final world/physiology; `uniform_attempt_counter` not encoded
  directly (only plant selection uses it); physiology ratios conflate costs.
- Current persistent `output_q8_8` values are retained in network records, but
  Factory ID0 has no Hidden/recurrent topology/self-feedback; next evaluation
  computes outputs from inputs/weights, not outcome feedback. C.2.1/C.2.2
  establish existing outputs could support future approved recurrent state but
  are not an execution-feedback contract.
- Deterministic continuation across reset/Snapshot restore therefore cannot rely
  on transient diagnostics; C.2.2 previous-completed-tick feedback contract and
  persistence/version decisions remain open.

---

## 5. Locomotion Contract Research

### 5.1 Required conceptual states

| Locomotion intent/result | Meaning | Current representation/behavior |
|---|---|---|
| **Move(direction)** | Neural Intent requests translation in one of 8 directions | Current: `ActionKind::Move` + `move != None`; decoded from unique positive channel0..7; Move phase attempts geometry |
| **NoMove** | Neural Intent explicitly/effectively requests no locomotion this tick | Current: `ActionKind::Move` + `MoveDir::None` (or no unique positive movement output); sets `organism.intent=None`, no translation, no movement cost. Not distinct from default/absence of action; `ActionKind` non-Move actions also have no locomotion but are Interaction, not NoMove intent |
| **Move rejected / invalid** | Core validation rejects malformed action/direction/presence/state | Current: tick returns error before Move; no completed command/result/diagnostics; not blocked/no-op. Distinct from valid Move blocked |
| **Move blocked** | Valid accepted Move command; destination geometry fails (`can_place_body` false) | Current: Move phase sets intent requested direction, `moved=0`, no displacement/action cost; gravity may still act later; reason not in diagnostics |
| **Move succeeded** | Valid accepted Move; destination placeable; body translated one cell (8 dirs) | Current: `World::move_body` moves `(x+dx,y+dy)`, stabilizes Soil, `moved=1`, Move cost/fatigue; `organism.intent=dir`; Gravity later independent |
| **Move succeeded + Gravity moves** | Move phase succeeded, then Gravity phase moved body down one cell | Separate facts; diagnostics `moved=1` + `fell=1`; final coordinate includes both; gravity can offset/cancel vertical Move or shift partial |
| **Move succeeded + Gravity cancellation/return** | Move e.g. N then Gravity S returns to original coordinates; net delta0 | Final state alone indistinguishable from no movement; causal feedback needs separate Move and Gravity results/possibly initial-final delta |
| **Blocked Move + Gravity moves** | Move blocked (`moved=0`) but Gravity falls (`fell=1`) | Action result blocked; final coordinate changed by Gravity; diagnostics separate; must not call Move success from final position |

### 5.2 What the network may need (conceptual; no channels/threshold selection)

- **Requested locomotion direction/intent** (Move E vs NoMove vs absent) to
  interpret feedback/attempts and maintain intended direction across ticks.
- **Validated/accepted Core command** (valid Move attempt vs invalid rejected
  command vs NoMove) to distinguish malformed command from physical block.
- **Actual Move result** (success/blocked/NoMove/not attempted; possibly
  behaviorally relevant failure class — e.g., Soil/bounds/body/item/Plant — open
  granularity) separate from Gravity.
- **Gravity result** (`fell` true/false; reason/no-fall class — support vs
  blocker vs bounds etc. if behaviorally useful) and **current support**;
  `supported` is current state, not fall history, `supported=0` not fall proof.
- **Final displacement/net coordinate change** relative to pre-tick position,
  useful to distinguish successful Move canceled by Gravity/blocked vs moved;
  current snapshot stores final World position but network doesn't receive
  position/delta inputs and no feedback record exists.
- **Energy/fatigue cost/outcome** is current physiology state; exact feedback
  cause/cost may be derived/owned later; no hidden Core choice.

### 5.3 Boundaries

- No Core alternative direction selection, auto-Wander, or automatic Move when
  Neural Intent NoMove/absent; ADR-01/ADR-07.
- Physical feasibility remains Core geometry; blocked Move is reported as
  blocked with next choice by network.
- Gravity remains independent; `supported=0` not fall proof; ADR-06 airborne
  policy for horizontal movement during actual falling remains open from C.1
  (G1 locomotion every tick then Gravity, G2 suppress only on actual fall, G3
  explicit airborne policy); no policy selected here.
- No new movement mechanics, cost, or direction order; no tick-order change
  proposed absent explicit justification.

---

## 6. Interaction Contract Research

### 6.1 Eat

| Eat state/category | Verified conditions/outcome | Distinguishable currently? | What next tick needs conceptually |
|---|---|---|---|
| **Eat not requested** |`command.action != Eat`; no target lookup/counter increment/Eat cost; diagnostics other action/flag; transient command only | At action level transiently command kind, but not persisted/encoded; current `last_intent` unchanged, no action-kind sensor | Distinguish no Interaction request from attempted failed Eat if behavior depends on it; separate interaction intent/no-interaction |
| **Eat requested, no target** | Action Eat accepted; no direction only carried fallback; no ground Food at probe; no carried Food; no Plant or no edible non-root tissue; `consumed=false`, `ate=false`, counter increments; no Eat action cost; basal physiology only | `ate=false` + transient command Eat; no reason persisted/encoded; final state can be unchanged except counter | Attempt/failure visibility vs no Eat; no-target/stale/non-edible vs no-op separation maybe behaviorally useful; exact granularity open |
| **Target stale/unavailable** | All decisions before mutation; earlier organism/slot or Move changed/removed/decremented target before this Interaction; target resolution re-runs live at Interaction; later can fail or consume remainder/fallback; if target quantity remains>0 may succeed. No stale flag/reason; counter increments on later Eat. | `ate=false` (or success if fallback/remaining quantity); no stale attribution; host diagnostics only boolean | Per-organism actual result and conflict/stale distinction if behaviorally useful; don't infer from Sense snapshot; separate Interaction direction/target resolution after Move |
| **Food consumed (ground or carried)** | Ground Food priority if directional ground Food at probe; else first carried Food inventory slot fallback even without direction. `nutrition=unit_nutrition*freshness/1000` (pre-decay), energy capped; quantity--; zero removes/deferred removal/inventory removal/ground occupancy stabilize; `ate=true`; counter++; Eat action cost if survivor not moved. Ground vs carried category not in diagnostics; target id/nutrition hidden. | `ate=true` transient; `could` final item/inventory/energy show change but cause/target ambiguous; current sensors next tick show remaining world/food/energy ratios not cause; carried food content not encoded | Success/failure distinct; ground vs carried maybe useful; zero nutrition/energy cap not equal no-op; food target/cause perhaps behavior category not raw id; decay/flora later phases distinct |
| **Plant consumed** | No Food consumed + direction + Plant at probe with edible non-Root tissue >0; deterministic segment selection `(counter_before+slot)%edible_count`; bite `min(kPlantBiteBiomassMilli, available)` reduces biomass/tissue; species formula adds energy capped; `ate=true`; counter++; Flora Update later can remove zero-tissue/rootless Plant and change Soil overlay/support before Gravity; no Plant id/segment/nutrition in diagnostics | `ate=true` transient only; final Plant state may show reduced/removed/regrown plant; Flora Update removal happens after Interaction; no direct marker of Plant vs Food except persistent state/observations | Distinguish Plant consumption from Food and from no-op; report later Flora depletion/removal separately from interaction success if behavior needs; avoid unnecessary raw segment/species detail maybe |
| **Consumed but nutrition equals zero** | Valid Food can have freshness0 or formula truncate to0; Plant bite nutrition formula can yield0; energy can also be unchanged at energy cap despite positive nutrition. Consumption still quantity--/removes or Plant tissue reduces; `ate=true`; counter++; Eat action cost charged (if moved0) even though energy delta may be0/none after basal; not a no-op | `ate=true` only; energy delta/ nutrition/ cap reason absent; final item/tissue change present; energy state after physiology may differ via action cost/basal | Distinguish successful consumption with zero nutrition/energy cap from no-target failure/no Eat and from positive gain; exact energy/nutrition reporting owner decision |
| **Plant depleted/removed in Flora Update** | Interaction Eat may bring segment tissue/biomass to0 setting `ate=true`; later `update_flora` removes zero-tissue non-root segments, clears Plant if root/stem missing, clears overlay, stabilizes Soil if occupancy changed; then Gravity may fall due changed support. No record later Flora action in Interaction diagnostic; transient `ate` does not convey disappearance cause; final state may show plant absent/Soil changed/body fallen | `ate=true` transient; final plant/overlay/Soil/position observable in state/snapshot; no causal/lifecycle feedback unless contract adds | Preserve Interaction result vs final Plant/Soil fate and phase timing; distinguish depletion from failure/other organism/regrowth; no new mechanics; current counter/plant/tick order fixed |

Additional Eat details: `Eat` always increments `uniform_attempt_counter` even
no-target/no-edible; counter state is persisted in v3 and used for deterministic
Plant segment selection; it is not a feedback result. `ActionKind::Eat` with
`MoveDir::None` can still eat carried Food (fallback scan inventory), but cannot
eat ground/Plant. `Eat` with direction targets 2 cells from center along
command.move in current body position at Interaction; ground Food priority over
carried; Plant only if no Food consumed. `Eat` never translates body.

### 6.2 Pickup

- **Intent:** `ActionKind::Pickup`; requires direction (`command.move != None`);
  no physical Move because action!=Move.
- **Preconditions Core checks:** target ground active item at
  `current body center +2*dir`; item not carried; inventory not full/does not
  already contain item; `item_total_mass` valid; `item_mass <=
  base_carry_mass` and `current_mass <= capacity - item_mass`; inventory add
  succeeds; `World::set_item_carried` succeeds.
- **Results:** success `picked=1`, ground item moves to carried/inventory,
  ground occupancy change triggers later Interaction `stabilize`; Eat/carry
  physiology changes; failure/no-op `picked=0` for no direction/no ground item/
  carried/full/duplicate/overload/capacity; no pickup action cost; world item
  remains. Stale/conflict ordering: earlier organism may pick up item first;
  later sees no item or a dropped item from earlier slot. Diagnostics only
  `picked` transient/command; no reason/item/mass persisted.
- **Next tick need:** distinguish Pickup requested vs success/failure if
  behaviorally relevant; direction category, carried/ground state, final
  inventory/world; failure reason granularity owner decision; no implementation
  new mechanics.

### 6.3 Drop

- **Intent:** `ActionKind::Drop`; requires direction; no physical Move.
- **Preconditions:** first valid inventory slot chosen in fixed order; target
  probe `current body center +2*dir`; `World::place_item` target must satisfy
  `can_place_item` (in bounds, cell Empty — not Soil — no active body, no ground
  item, no Plant overlay); placement sets item ground coords/carried false;
  inventory remove succeeds. Does not try later inventory slots if first target
  fails.
- **Results:** success `dropped=1`, item ground at target, inventory removal,
  ground occupancy stabilization later, drop action cost in physiology (if not
  moved); failure/no-op `dropped=0` for no direction/empty inventory/target
  blocked (Soil/body/item/Plant/bounds) or first item placement failure; item
  remains carried; no drop cost; target may become available later in tick via
  earlier/later interactions; dropped item may be picked by later organism or
  block later body/Gravity/Soil stabilization. Diagnostics only `dropped` bool/
  command; no target/item/reason.
- **Next tick need:** requested/success/failure distinction and behaviorally
  relevant reason category if approved; final ground/inventory/position state;
  interaction direction relative post-Move position; no new mechanics.

### 6.4 Rest

- **Intent:** `ActionKind::Rest`; direction irrelevant; no physical Move; no
  World/Inventory mutation.
- **Preconditions/outcome:** Interaction sets `rested=1` iff `fatigue > 0`;
  fatigue==0 -> `rested=0`; if not moved and rested true, Physiology applies
  rest energy cost and `rest_recovery_per_tick` instead of passive recovery;
  if fatigue0/passive no rest cost. If moved==true, current Physiology movement
  branch dominates and ignores resting (see simultaneous Move+Rest issue).
- **Current production support:** Core implements, decoder maps channel13 to
  Rest; Factory ID0 has no positive action weights selecting Rest (nor Pickup/
  Drop); default production network cannot currently choose Rest. Custom
  Controller can command.
- **Results:** diagnostics `rested` bool/command only; final fatigue/energy
  observable but conflates basal/rest/passive/movement; no attempt flag.
- **Next tick need:** distinguish Rest requested/effective (fatigue>0) vs
  no-op at fatigue0 vs non-Rest if network uses Rest; no direction needed; no
  new mechanics.

### 6.5 General Interaction requirements

- Interaction can execute independently of physical Move in current phase order;
  if simultaneous Move+Interaction is approved, target direction is relative
  post-Move body position and Interaction sees prior Move/other slots' world
  mutations. No automatic Core alternate target/direction.
- Interaction outcome and final effects differ because Food Decay, Flora Update,
  Physiology, Gravity happen later; feedback should preserve Interaction result
  vs later final state/cost.
- Current Interaction `move` field is one direction; independent Interaction
  direction from locomotion requires separate semantic parameter in any approved
  independent contract.
- Failure reasons: behaviorally useful distinctions likely no-target/stale/
  zero-nutrition/Plant-depleted/Pickup over-capacity/Drop blocked/Rest zero-
  fatigue, but exact granularity/channels are owner decisions; avoid unnecessary
  internal details (item ids/segment implementation) unless needed.

---

## 7. Current Architecture Constraints and Separation Findings

- **Single ActionCommand conflation:** `action` gates whether `move` is
  locomotion or Interaction direction. There is no separate Interaction
  direction/no-intent and no explicit NoAction/NoInteraction. `ActionKind::Move`
  is both movement operation and default/fallback interaction kind.
- **Current Eat suppresses locomotion:** Factory ID0 Food/edible Plant wires
  both movement direction channels and Eat channel10 (weights128), producing
  both positive group outputs; decoder yields `move=dir, action=Eat`; Move phase
  skips Eat, so no locomotion occurs while Eat selected. This is an existing
  behavior and the direct target of ADR-04 separation; changing it alters
  production behavior/known vectors/factory policy.
- **Current decoder group independence vs semantic coupling:** Two groups are
  decoded independently; tie/fallback of one group can change effective
  execution of the other: action tie/nonpositive → default Move; if movement
  group unique positive, physical Move occurs (no interaction). Conversely
  movement tie/None → direction None; ground/Plant Eat/Pickup/Drop failure,
  carried Eat/Rest still possible. A future independent-intent decoder should
  not let tie/default of one intent create a different intent of the other
  unless explicitly specified.
- **Current direction shared:** one `MoveDir move` field cannot express
  Move+opposite-direction Interaction or NoMove+directional Interaction; a
  separate Interaction direction semantic is needed if those are approved.
- **Current phase order and target changes:** Move before Interaction; Move may
  change body and Soil stabilization; Interaction re-resolves World targets;
  earlier organism Move/Interaction changes state; Flora Update/Gravity later
  change Plant/Soil/body. Same-tick feedback to neural evaluation impossible
  (one Decide before mutations); feedback belongs to next evaluation only.
- **Current Physiology cost gap for hypothetical combinations:** if
  moved==true, interaction action cost is not applied; if moved&&rested, rest
  recovery/cost branch ignored. Current system never sets both moved and
  interaction because action!=Move skips Move; any Option B/C/D simultaneous
  execution must explicitly define cost/fatigue/rest policy rather than rely on
  current code by accident.
- **Current output space tight:** 14 channels all allocated; no free positive
  Interaction direction group. 94/128 neurons, 50/192 synapses in ID0; 34/142
  spare but ADR-08 says free slots are not automatic permission. New outputs/
  topology/schema/factory/snapshot decisions required if independent full
  directional intents are encoded.
- **Current diagnostics cannot satisfy neural feedback:** success flags only,
  transient, not serialized/hashed, omitted reasons/coords/delta/attempt.
- **Current Snapshot/Factory constraints:** schema2/3, factory kinds0/1, fixed
  sizes, old restore no migration; decoder has no version parameter. See §13.

---

## 8. Directional Semantics

### 8.1 Two separable direction parameters

Conceptually, independent intent requires distinguishing:

- **Locomotion direction** (`NoMove` or one of 8 headings), selecting whether/where
  the body attempts a physical Move in Move phase.
- **Interaction direction** (required/meaningful for directional Interaction:
  Eat ground/Plant/Pickup/Drop; irrelevant/optional for carried-Food Eat; absent
  for Rest or NoInteraction; ground/carried Eat distinction remains target
  resolution behavior).

Current model uses a single `ActionCommand.move` for both; see §4/§9. This
makes several real scenarios inexpressible or ambiguous:

| Scenario | Current expressibility | Reason |
|---|---|---|
| Move E + Eat W | Not as simultaneous; `ActionCommand` can hold only one `move`; if action Eat, `move=E` means Eat E no locomotion; `move=W` means Eat W | One shared direction; action non-Move skips Move |
| Move E + Pickup W | Not simultaneous; only one direction | same |
| Move E + Drop W | Not simultaneous; only one direction | same |
| Move E + Rest (Rest direction irrelevant) | Struct can hold Move direction+Rest but Core skips Move for non-Move Rest; no simultaneous physical Move | action gate |
| NoMove + directional Eat/Pickup/Drop E | Expressible in current ActionCommand only as `ActionCommand{E,Eat/Pickup/Drop}`: physical Move is skipped because action!=Move, and E is interpreted as Interaction direction. There is no separate locomotion NoMove + Interaction E pair; | The single `move` field is reused as Interaction direction, so combining this with a distinct locomotion direction (Move W + Interaction E) is impossible; field semantics conflated |
| Move E + Eat carried/inventory | Carried Eat can work with direction E as target probe? Carried fallback triggers if no ground Food at E; it scans inventory first carried food, so direction E is used for probing but carried fallback works regardless; still no physical Move with action Eat | same |
| NoMove + Rest | `ActionCommand{None,Rest}`/any direction ignored; works, Rest effective if fatigue>0 | no direction needed; current expresses |
| Move E + no Interaction | Unique E movement + action group nonpositive/tie/fallback Move (or unique channel9 Move) → physical Move E, no Interaction; expresses | current expresses Move only |
| NoMove + no interaction | `{None,Move}`/default when no unique positive; expresses de facto no-op but no explicit NoInteraction | default conflation |
| Move E + Interaction Eat/Pickup/Drop all combinations | only one direction field, and Move skipped when action!=Move | not expressible simultaneously |

Note: Current `ActionCommand{E,Eat}`/"NoMove+Eat East" is expressible in the
sense that Core performs Eat East and no Move, but only because Eating
suppresses all locomotion. If owner wants genuine independent locomotion and
interaction directions, a second direction semantic is required; if owner chooses
restricted “single direction for both” or exclusive action, some scenarios
remain impossible by policy and must be explicitly accepted/rejected.

### 8.2 Comparison of direction models

| Direction model | Semantics | Expressible scenarios | Impossible/ambiguous scenarios | Pros/cons (analysis) |
|---|---|---|---|---|
| **Single shared direction** (current field, perhaps explicit action/no-action) | One of `None`/8 dirs used for both locomotion and directional Interaction. If Locomotion and Interaction both active, Interaction direction = Locomotion direction; `NoMove` means `None` direction for both (except carried/rest). | Same-direction Move+Eat/Pickup/Drop; Move only; Interaction only in one direction via action if no Move; Rest; NoMove/carried Eat | Move E + Eat/Pickup/Drop W or N; NoMove + ground/Plant/Pickup/Drop E (unless Interaction action itself still allows direction while locomotion None as a special policy); opposite/independent directions impossible; semantic ambiguity whether `E` is movement or interaction operand | Minimal output channels/topology, simple decoder/Core; preserves current mental model; limits expressivity; conflicts with ADR-04 separation if Eat suppresses Move; requires explicit NoMove vs action direction policy |
| **Independent locomotion + Interaction direction** (two direction params) | Locomotion direction (NoMove/8 dirs) + Interaction intent (NoInteraction or action kind + Interaction direction None/8 dirs as applicable) | Any combination of Move direction/no-move and Interaction kind/direction: MoveE+EatW, NoMove+EatE, MoveE+PickupW, MoveE+DropW, MoveE+Rest, carried Eat no direction, etc. | Only syntactically invalid combinations remain (e.g., missing required direction for Pickup/Drop/ground-Plant Eat; Interaction direction with Rest/NoInteraction defined ignored/invalid; action-specific rules) | Max behavioral expressiveness/causal clarity/ADR-04 separation; decoder/Core/validation more complex; likely new channels/output count/topology/factory/schema/snapshot decisions; testing combinatorics; target post-Move semantics need explicit policy |
| **Directional Interaction under NoMove using current field** | Treat non-Move action's `move` as Interaction direction while no locomotion; as current code does | Eat E no Move; Pickup/Drop E no Move; Rest; Move-only; carried Eat no direction | Cannot combine physical Move and Interaction; cannot separate directions; locomotion intent indistinct when action non-Move | Current behavior/lowest change; not full separation; insufficient for Move+Interaction decisions |
| **NoInteraction / NoMove explicit semantics** | Locomotion: NoMove or direction; Interaction: NoInteraction or action(optional direction); absence encoded as explicit enum/intent states | Clean distinction between no action vs attempted/blocked/no-target; rest no direction; carried Eat optional | Requires enum/default/tie policy; current ActionKind has no NoAction/NoInteraction | Necessary for causal feedback/clarity if independent intents adopted; needs decoder/API changes; default/no-command compatibility policy open |

### 8.3 Directional contract requirements independent of encoding

- Locomotion direction and Interaction direction are conceptually independent
  parameters unless owner explicitly restricts them (e.g., shared-direction or
  exclusive-action policy); no channels/indices chosen here.
- `NoMove` is not "blocked Move"; `NoInteraction` is not "failed Interaction";
  `Rest` has no directional target (direction must be ignored or disallowed per
  owner decision; current Core ignores it); Pickup/Drop require direction and
  fail/no-op without it if valid command allows missing direction; Eat ground/
  Plant require direction, carried fallback can occur without direction; many
  directional no-ops are valid (not validation errors) in current Core.
- Interaction direction is relative to **current body position at Interaction
  phase** (after Move/earlier Moves and prior slots' interactions), not
  Sense-time position; if Move changes position, Interaction target probes
  shift accordingly. No Core auto-targeting/approach/direction selection.
- Direction/tie/absence semantics must be deterministic, integer/fixed-capacity,
  no hidden defaults like current action tie→Move unless explicitly contracted.

---

## 9. Decoder and Tie Semantics

### 9.1 Verified current decoder

`decode_action(const NeuralOutputs&)` in `core/src/neural_io.cpp` (no schema/
factory/version args) operates on 14 Q8.8 values:

**Locomotion group (channels 0..8):**

- `kActionChannels` order: `[N, NE, E, SE, S, SW, W, NW, None]` at indices
  0..8.
- Initialize `best=outputs.values[0]`, `best_channel=0`, `best_count=1`.
- Loop channels 1..8: if value > best: update best/channel, count=1; else if
  value == best: ++count. (No update on less.)
- `command.move` is assigned `kActionChannels[best_channel]` only if
  `best > 0 && best_count == 1 && best_channel != 8`. Otherwise `command.move`
  remains default `MoveDir::None`.
- Thus:
  - unique positive max in channels0..7 → direction;
  - unique positive max on channel8 (explicit None) → None;
  - tie for max (positive, zero, or negative) → None;
  - all values ≤0 → None (even if unique highest ≤0);
  - negative/zero values never positive action/selected; strict positive unique
    maximum is required; `kActionThresholdQ8_8=64` exists in header but is not
    used by current decoder (actual threshold is `>0`);
  - tie with channel8 or with any other direction → None; ties within lower
    non-max values do not matter.
- Verified existing tests: `neural_io_action_ties_return_none` (ties/None
  channel), `neural_io_action_unique_max_with_negative_others`,
  `neural_io_action_repeatable_and_does_not_mutate`; all 8 directions tests.

**Action/Interaction group (channels 9..13):**

- `outputs[9..13]` map to `ActionKind(channel - 9)` = Move, Eat, Pickup, Drop,
  Rest respectively.
- Initialize `best_action=outputs.values[9]`, `best_action_channel=9`,
  `best_action_count=1`.
- Loop channels10..13 same strict-greater/equal-count logic.
- Only if `best_action > 0 && best_action_count == 1`:
  `command.action = ActionKind(best_action_channel - 9)`. Otherwise
  `command.action` stays default `ActionKind::Move`.
- Thus:
  - unique positive max on any channel9..13 selects that ActionKind (channel9 =
    Move; 10=Eat; 11=Pickup; 12=Drop; 13=Rest);
  - no positive output, all ≤0, or tie for max (including tie between Move/Eat
    etc.) → default `ActionKind::Move`, **not** NoAction/NoInteraction;
  - `kActionThresholdQ8_8` unused; strict `>0` only;
  - ActionKind values valid; custom controllers can return invalid enum
    (caught by tick validation); decoder itself never outputs invalid ActionKind
    because it only maps channels9..13.
- Verified existing tests: `neural_io_action_kinds_and_independent_move` loops
  all ActionKinds with movement E; `neural_io_action_ties_and_zero_default_to_move`
  checks tie/negative action → ActionKind::Move.

**Current interactions between the two groups:**

- Decoded independently; no cross-group tie coordination. Action group unique
  Eat + movement group unique E → `ActionCommand{E,Eat}`; Core treats as Eat
  East, no physical Move. Action group tie/nonpositive + movement unique E →
  `ActionCommand{E,Move}`; Core performs physical Move E. Movement group tie/
  None + action unique Eat → `ActionCommand{None,Eat}`; carries fallback Eat
  only, no ground/Plant Eat. Action group unique channel9/fallback Move +
  movement tie/None → `{None,Move}` no physical Move/interaction.
- Current decoder can never output `ActionKind::None`/NoInteraction; can never
  output separate interaction direction. Default no-command from
  `NeuralController::decide` failure/dead is `{None,Move}`.
- Priority/conflict: decoder does not resolve action vs movement conflict; it
  just fills fields; Core's action gate decides semantics. Tie behavior was
  tuned for existing Move/Eat Factory; changing decoder alone changes existing
  behavior/output tests even with identical network outputs.

### 9.2 Conceptual requirements for future independent-intent decoder

Do not choose channels/indices/thresholds here; semantic requirements:

1. **Locomotion selection:** decode Locomotion Intent `NoMove` or direction
   from its own group; define ties/zero/nonpositive/no-output explicitly. A
   locomotion tie must not silently produce an alternate direction or turn into
   Interaction; if NoMove is chosen, must be distinguishable from invalid
   command/blocked Move. Whether tie means NoMove/abstain/error is owner policy;
   no Core auto-direction/fallback.
2. **Interaction selection:** decode Interaction Intent `NoInteraction` or
   action kind (+ intended direction where applicable) from its own group;
   absence/tie/zero/nonpositive/default must be explicit, not default to Move
   merely because ActionKind::Move historically doubles as default. Tie within
   Interaction must not select unrelated action or cancel/replace Locomotion
   unless an explicit priority policy says so and reports it.
3. **Tie independence:** Locomotion tie must only affect locomotive outcome
   according to policy; it must not alter an independently valid Interaction
   decision (e.g., Rest/carried Eat/no-direction Interaction). Interaction tie
   must only affect interaction outcome; it must not create/reset physical Move
   through default Move fallback unless that is an explicit documented legacy
   mode. If both groups can be valid in same tick, define whether group
   processing order matters (it should not create order-dependent cross-cancel
   except explicit priority; deterministic group-independent decode preferred
   conceptually).
4. **Absence/default distinction:** `NoMove` vs `NoInteraction` vs
   `NoCommand`/no-output vs tie/invalid must be semantically defined; initial
   organism/default/no network should not accidentally execute movement. If
   decoder abstains on a group, no hidden Core fallback; network/feedback can
   react next tick.
5. **Direction parameters:** If independent Locomotion/Interaction directions
   approved, decoder must output two direction operands (or equivalent) so
   same-direction/opposite-direction/NoMove+directional Interaction are
   expressible; if single shared direction selected, explicit restriction and
   limitations documented. Rest carries no target direction; Pickup/Drop require
   target direction; Eat direction optional for carried fallback; core/target
   resolution rules retained.
6. **Invalid combinations/validation boundary:** Define at semantic level which
   decoded combinations are valid (e.g., Interaction direction for Rest) vs
   rejected vs ignored; decoder should ideally produce valid intent values;
   invalid custom commands still fail Core validation (failed tick) and must not
   be confused with valid blocked/no-target/no-op. Core must not choose an
   alternate target/direction; if priority rules suppress an intent, report
   requested vs accepted/effective/result so causation clear.
7. **Q8.8 threshold independence:** Future decode rules may keep strict
   positive unique max, use approved bounded integer thresholds/priority, etc.,
   but exact threshold/ties/channels/weights are unresolved owner/C.2.5
   decisions; no activation/float/RNG/heap/wall-clock; no hidden state in
   decoder; deterministic fixed loop order; existing `kActionThresholdQ8_8=64`
   is not an approved change.
8. **Feedback linkage:** Decoder/intents must align with separate feedback:
   requested Locomotion/Interaction intents → validated commands → separate
   execution results → Gravity result → final state; tie/absence/suppression
   must be representable/distinguishable from failed/blocked attempts where
   behaviorally needed.

---

## 10. Architectural Options A–D

No option is selected. Each is compared against ADR-01/03/04/06/07/08,
current phase order, Factory/schema/Snapshot, feedback (C.2.2), recurrent state
(C.2.1), and embedded constraints.

### Option A — Exclusive Action

**Concept:** Network selects only one operation per tick: Locomotion
(`Move(direction)` or `NoMove`) **or** Interaction (`Eat/Pickup/Drop/Rest`/
None), not both. Decoder/Core interpret exclusive action; if Interaction chosen,
no locomotion that tick (current behavior generalized).

- **Pros:** Simple causal model/decoder/Core/feedback (one requested operation +
  independent Gravity); closest to current effective ActionKind gating; low
  output channel/comparison complexity; low embedded cost; easy tests; current
  Factory ID0 behavior could potentially be represented within14 outputs if
  explicit NoAction/tie semantics added (but decoder changes still affect old
  controllers).
- **Cons:** Limits expressiveness: cannot Move+Eat/Pickup/Drop/Rest same tick;
  poor fit for ADR-04 separation principle if Eat/exclusive Interaction
  suppresses Locomotion solely via encoding; approach/eat/move interleaving must
  occur across ticks; no independent interaction direction while moving;
  potential behavioral stagnation if Interaction consumes many ticks; still
  requires explicit absence/tie semantics, feedback for operation result, and
  decision whether core/decoder semantics change.
- **Move+Interaction:** Impossible by design; Gravity still independent.
- **Snapshot/factory:** Least topology/channel impact if can reuse14 output
  channels and94/50 topology; still decoder change semantics requires
  compatibility policy for old Bound Controllers restored under v3; known
  vectors/tests impacted.
- **Embedded:** Lowest decoder/core cost; fixed bounded; no capacity increase
  necessarily; may still need feedback storage/version work C.2.2.

### Option B — Independent Locomotion + Interaction

**Concept:** Network independently chooses Locomotion direction or NoMove and
Interaction action or NoInteraction (and interaction direction where needed);
both may be executed in same tick.

- **Pros:** Maximum expressiveness and clear support for ADR-04 "Eat must not
  automatically suppress movement"; supports independent directions, Move+Eat/
  Pickup/Drop/Rest, NoMove+directional Interaction; causal separation possible
  with two commands/results; matches existing Move→Interaction phase order for
  both; Gravity remains independent; good behavioral/learning richness.
- **Cons:** Decoder complexity/tie/absence semantics for two groups; Core must
  handle two requests/outcomes/validation/execution in same tick; target
  resolution after Move relative new position; cost/fatigue/Rest coupling
  undefined; interaction effects/Soil stabilization before Gravity; ordering
  across multiple organisms; feedback needs separate Locomotion/Interaction/
  Gravity outcomes and requested-vs-effective status; likely new output
  channels/topology/schema/factory; embedded/tests/combinatorics larger; risk
  trivial loops/constant action if both succeed/conflict; compatibility hard.
- **Move+Interaction:** Allowed in principle (scope to be owner-limited by
  action types/conditions); not approved here.
- **Snapshot/factory:** Separate direction/action encoding likely exceeds14
  channels or requires clever encoding/topology update; new factory/schema/
  snapshot compatibility and old Bound controller decoder semantics issue.
- **Embedded:** Two independent decoder groups/outputs + validation/result
  paths; still fixed arrays bounded O(output count/active organisms), but
  additional output neurons/synapses and snapshot channels if schema changes;
  no exact CPU/RAM claim; capacity not auto-increased.

### Option C — Locomotion + Interaction Priority

**Concept:** Two independent intents exist, but an explicit priority/conflict
rule decides which is authoritative/which executes when both requested (e.g.,
Interaction priority, Locomotion priority, phase-dependent, or both allowed
with declared precedence).

- **Pros:** Can have two-intent expressiveness with bounded resolution; priority
  policy makes conflicts explicit/deterministic; can preserve old behavior via
  Interaction priority (but then essentially old suppression); simpler than
  full simultaneous execution if rule suppresses one; feedback can report
  requested vs effective/suppressed vs result.
- **Cons:** Must choose/report priority explicitly; risk priority rule hides/
  drops one intent and weakens ADR-04 if Interaction always suppresses
  Locomotion; if both execute under declared priorities, complexity approaches
  B/D plus extra resolution; interactions between priority and tie/absence/
  invalid/cost/Gravity/feedback complex; tests need all conflict combinations;
  priority in Core could blur ADR-01 boundary unless contract transparent and
  non-direction-selecting; behavior may be less learnable/causal if intent
  silently suppressed.
- **Move+Interaction:** Conditional on priority; if "both" allowed, needs all
  simultaneous contracts; if one suppressed, cannot produce both results.
- **Snapshot/factory:** Depends resolution encoding; if priority in decoder/
  Core behavior/format adds semantics; two-intent channels likely needed;
  compatibility/feedback decisions similar B/D; Core priority branch bounded.
- **Embedded:** Small extra deterministic branch if only priority; if full
  two-intent encoding, similar B/D output/topology costs; fixed bounded.

### Option D — Independent Intent with Core Validation

**Concept:** Network emits two independent intents (locomotion intent and
interaction intent, each with required direction/absence semantics); Core
validates and executes each independently by its own rules, returning separate
results (and Gravity separately). No one action suppresses the other by
ActionKind conflation; each may be accepted/rejected/blocked/succeeded
independently.

- **Pros:** Strongest causal clarity and ADR-04 separation; explicit requested
  Neural Intent → validated Core Commands → separate Execution Results/Gravity/
  final state; supports simultaneous and independent directions cleanly; avoids
  decoder default-Move/tie cross-talk if properly specified; naturally reports
  both successes/failures/no-ops; can keep phase order Move→Interaction→...,
  Gravity; Core remains validator/executor only (no alternate direction/AI);
  testable per-command and combined.
- **Cons:** Highest Core contract complexity for simultaneous commands:
  validation/no-intent/invalid, target relative post-Move position, action
  effects on later phases, Gravity independence, energy/fatigue/action-cost/
  Rest combination policy (current Physiology suppresses action cost/Rest
  recovery when moved—must define), blocked Move + Interaction success, Move
  success + Interaction failure, both fail, world stabilization; decoder/
  ActionCommand/interface likely requires two commands/two directions/no-intent
  representation; output/schema/factory/snapshot compatibility; feedback must
  distinguish each result + requested/effective; embedded bounded but extra
  validation/outputs; test matrix large.
- **Move+Interaction:** Allowed by design if owner approves simultaneous
  execution; exact combination rules/priority/disallowed combos still owner
  decisions; if owner forbids certain combinations, Option D reduces toward
  prioritization with explicit reporting.
- **Snapshot/factory:** Needs independent intent representation/decoder and
  likely new output channels/topology/schema/output count; old Bound Controller
  restore compatibility serious (global decoder/new ActionCommand semantics);
  old ID1/ID0 baseline/known vectors; no Snapshot v4 decided.
- **Embedded:** Fixed-capacity validation/execution for two commands bounded by
  active organism slots and fixed loops; extra outputs/comparisons/synapses if
  schema/topology expands; no heap/float/RNG/clock; capacities not auto-raised.

### 10.1 Comparison table

| Criterion | A Exclusive | B Independent L+I | C Priority | D Independent + Core Validation |
|---|---|---|---|---|
| Behavioral expressiveness | Low (one op/tick) | High (independent intents; both possible) | Medium/conditional (expressed then resolved) | High (independent intents + separate validation/results) |
| Causal clarity | High simple operation result; ActionKind suppresses other | High if separate feedback/directions; needs clear effective results | Lower unless requested vs suppressed/effective reported | Highest if requested/Core command/result separated independently |
| Determinism | High; simple decoder/core | High with fixed rules/order; more combos | High with explicit priority/tie rules; complexity | High with fixed validation/order; cost/target/Rest rules must be explicit deterministic |
| Decoder complexity | Low-medium (explicit absent/tie) | Medium-high (two groups + independent direction/absence) | Medium-high (two groups + priority/tie) | Medium-high (two intents; valid combos/absence; likely Core validation contract) |
| Core complexity | Low (current gating generalized) | Medium-high (simultaneous execution/targets/costs/effects) | Medium-high (priority + outcomes) | High (independent validation/execution/results/cost/fatigue/target/phase rules) |
| Current architecture compatibility | Closest effective semantics; still decoder/absence changes | Moderate-low: ActionCommand/direction/model changes; could leverage Move→Interaction order | Moderate: add priority to two-intent or current gate | Low-moderate: ActionCommand/two commands/Core validation/decoder semantics substantial |
| Support simultaneous Move+Eat | No | Yes (if approved; all combinations/directions) | Conditional (both only if priority allows both) | Yes if approved; Core validates/executes independently |
| Compatibility with Gravity | Good (Gravity phase independent) | Good but final position/results separate; targets before Gravity; cancellation cases | Good if resolved command(s)+Gravity independent | Good; separate Move/Interaction/Gravity results; final delta distinct |
| Feedback needs | Requested/executed single op + Gravity; still need absence/failure/no-target | Separate Locomotion/Interaction results + Gravity + final; requested/effective; directions | Must report requested, suppressed/accepted, effective, each result + Gravity | Separate Locomotion/Interaction commands/results + Gravity; attempt/success/failure per intent; no collapsed flag |
| Embedded cost | Lowest | Higher (outputs/topology/comparisons/validation); fixed bounded | Between A/B/D; extra priority logic/outputs | High end (two validations/two direction intent/output groups); fixed bounded, capacity decisions |
| Testability | Simple baseline but less scenario coverage | Large combinatorial but clear separable oracles | Priority cases+mixed outcomes | Large but clear independent command/result tests; highest behavioral coverage |
| Snapshot/Factory/Schema impact | Smallest; may reuse14/94/50 but decoder behavior changes still compatibility issue | Likely new channels/output count/topology/decoder/factory/schema; old controllers compatibility | Similar B/D depending encoding; priority state semantics | Likely new output/topology/ActionCommand/decoder/factory/schema; old controllers compatibility |
| ADR-04 separation fit | Weak if Interaction suppresses Move through encoding; only if owner explicitly chooses exclusivity | Strong | Conditional; risk priority re-creates suppression | Strongest |

### 10.2 Non-binding recommendation

**Recommendation for further architecture specification (not an owner
decision):** evaluate **Option D** as the primary target, because ADR-04
explicitly requires Locomotion and Interaction separation and "Eat must not
automatically suppress movement solely because of the current ActionCommand
encoding"; D gives the clearest separation between requested Neural Intent,
validated independent Core commands, separate execution results, and independent
Gravity/final state without hidden Core direction selection. Preserve current
tick phase order (Move → Interaction → Food Decay → Flora Update → Gravity →
Physiology/Death/Removal) unless a separately justified phase decision is
approved. D does not by itself answer whether simultaneous Move+Action is
allowed, direction independence, cost/fatigue/Rest coupling, target timing,
tie/absence encoding, or factory/schema/snapshot compatibility—those remain
owner decisions. Option B is the closely related decoder-centric variant;
Option C is a possible bounded compromise if owner wants a declared priority
rule; Option A is the lowest-cost minimal-change baseline but must be
recognized as limiting simultaneous behavior and potentially conflicting with
ADR-04 separation intent. No option is selected and no implementation is
authorized.

---

## 11. Move + Interaction Analysis

### 11.1 Fixed phase order and target semantics

Current verified order is **Move before Interaction**. Therefore, if
simultaneous independent intents are approved, the natural existing execution
order is:

`Decide (intents) → validate both Core commands → Move (locomotion direction) →
Interaction (action/direction at current body position after Move) → Food Decay
→ Flora Update → Gravity → Physiology → Death Marking → Removal`.

Important consequences (verified from current code):
- Move phase runs for all eligible organisms before any Interaction; earlier
  slots can move first and change occupancy/Soil support; current organism's
  own Move updates body before its Interaction.
- Interaction target probe uses **current body position** at Interaction time
  (`center + 2*interaction_direction`), not the pre-Move/Sense body position;
  it re-resolves current World/Inventory/Plant (not a saved target id).
- Interaction runs before Food Decay/Flora Update/Gravity; Plant depletion
  removal and Soil stabilization can happen later in Flora Update; Gravity
  tests final current physical state after all prior phases.
- Current Physiology has no simultaneous policy: if `moved==0`, successful
  interaction/rest action cost is applied; if `moved!=0`, interaction action
  cost is not applied and `advance_physiology` takes moved branch, ignoring
  resting recovery (resting only in else-if when not moved). Any approved
  simultaneous contract must specify energy/fatigue/action-cost/Rest behavior;
  do not leave it accidental.
- If both Move and Interaction are requested but Move is blocked (`moved=0`),
  Interaction uses old current body position; if Move succeeds, Interaction uses
  shifted body position. Stale target/earlier mutations are resolved at
  Interaction.
- Move phase sets `organism.intent = locomotion direction` only for
  `ActionKind::Move` currently; independent contract must define which intent
  (locomotion direction or interaction intent/action kind) is recorded in
  `Organism::intent`/sensors `last_intent`, or whether both are separate/encoded/
  persisted; current single intent field would need policy. Do not change
  schema/layout now.

### 11.2 Twelve required scenarios

The table assumes an approved Option B/C/D-style independent-intent contract if
simultaneous behavior is authorized; where a row says current not expressible,
it is future design. No row approves simultaneity; each records interactions
and required separate results/feedback.

| # | Scenario | Admissibility (owner/design question) | Execution order & interaction | Target change / coupling | Results to keep separate / feedback need |
|---|---|---|---|---|---|
| 1 | **Move East + Eat East** | Only if simultaneous Move+Interaction approved; otherwise exclusive rejects/prioritizes; current not simultaneous (Eat East only). | Move E phase attempts body shift +1x; if succeeds, Interaction Eat probe is relative to **new** body center+direction E (one cell beyond new east edge), not original east probe; if Move blocked, Eat probe uses old body E. Ground Food priority/carried fallback/Plant fallback; earlier organisms/Soil may affect. | Move destination 3x3 must be empty of ground item/Plant/body/Soil/bounds; old east probe cell lies within destination so any item/Plant there would have blocked Move; new Eat target is one cell farther E (outside Move destination) and can exist (e.g., Food just beyond). Target/direction identical labels but body moved changes absolute target; Eat after Move not before; Gravity later independent. | Separate Locomotion result (`moved`/blocked), Interaction result (`ate` outcome/food/plant/no-target), Gravity result/final pos, cost/fatigue; feedback next eval requested dirs/actions and results separate; no-progress/blocked cases not conflated. |
| 2 | **Move East + Eat West** | Only if independent Interaction direction allowed and simultaneous approved; current impossible (single move field; action Eat/E only means no Move). | Move E shifts body; Interaction Eat W probe at **new** center-2 = cell immediately west of new body (body originally x..x+2, new body x+1..x+3, new west probe = old x; old pre-Move west probe was old x-1). If Move blocked, probe remains old x-1. | Old pre-Move west target (x-1) is no longer reachable by Eat W after moving E; new probe (old leftmost body column x) was occupied by own body pre-tick and could only gain a valid ground target via earlier same-tick events (e.g., earlier slot Drop) or become Soil via Move stabilization; Plant cannot be there pre-tick. Carried-Food fallback can still succeed without a ground target if carried Food exists; direction cannot be represented by single shared field current. | Must keep Move E result and Eat W result/direction independent; distinguish no-target/no-op/stale/fallback/carried consumption; Gravity/final body separate; feedback must include interaction direction/target semantics and result separately from locomotion. |
| 3 | **Move East + Pickup East** | Simultaneous approved + independent direction/action; current impossible as simultaneous (Pickup E would be Interaction-only, no Move). | Move E shifts body if placeable; Interaction Pickup probe new center+2E = beyond new east edge; if Move blocked uses old position/direction. Pickup checks ground item/Inventory/capacity/carried; earlier organisms Move/Interaction may alter. | Item in new E probe outside Move destination can be picked after moving (item in Move destination would block Move); new body position changes absolute target; ground occupancy stabilization after pickup before Gravity; carrying affects later physiology/carry cost; Move cost+Pickup cost policy unclear (current moved suppresses interaction cost). | Separate Move result and Pickup picked/failed/no-target/overload/capacity result; inventory/ground state; Gravity/final position; feedback per command including target direction/result/reason if needed; no Core auto-pickup/alternative. |
| 4 | **Move East + Drop West** | Simultaneous approved + independent direction; current impossible as simultaneous (Drop W only, no Move); `ActionCommand{E,Drop}` current Drop target E no Move, not W. | Move E shifts body E; Interaction Drop uses current inventory first valid slot and new Interaction direction W -> target cell immediately west of new body (old vacated body-left column), not old west probe; if Move blocked, target old west probe. `place_item` requires Empty (not Soil)/no body/item/Plant overlay/in bounds; Move's `stabilize()` may move Soil into vacated area making Drop W fail; Drop item may block later Gravity/other bodies. | Target relative new position/vacated region; body's own old location may be empty then Soil may fall; item choice first inventory slot no fallback to later; capacity/ownership; interaction ground occupancy stabilization before Gravity; Move/Drop cost & fatigue policy. | Separate Move outcome, Drop dropped/blocked reason/first-slot selection, item ground/inventory state, Gravity/final positions; feedback distinguishes Move success+Drop failure due target/target changed vs both success; no Core alt direction. |
| 5 | **Move East + Rest** | Policy question: allow simultaneous Rest with locomotion? Rest has no direction; current `Rest` skips Move; if independent contract allows, define whether Rest counts/works while Moving. | Move E attempts translation; Interaction Rest sets `rested` based on current fatigue>0; if Move succeeds current Physiology `moved` branch increases fatigue/pays movement cost and **ignores** resting recovery/rest energy branch; action diagnostic could show moved=true, rested=true with conflicting semantics. If Move blocked (moved0), Rest recovery/cost branch applies normally. | Rest has no world target/direction; body displacement+moved affects physiology/fatigue/cost; ordering Interaction checks fatigue before Physiology updates (move fatigue applied later), so `rested` flag based on pre-physiology fatigue; semantic conflict current code: "rested success" but no rest effect when moved. | Must define admissibility/cost/recovery precedence (e.g., rest prohibited with Move, rest canceled on Move, both effects apply, etc.) as owner decision before implementation; separate feedback for Move result, Rest effective/no-op/suppressed, Gravity/final; cannot rely on current flag pair without policy. |
| 6 | **NoMove + Eat East** | Must be expressible under independent intents (Locomotion NoMove, Interaction Eat E). Current expressible only as action Eat + `move=E` which suppresses Move, but field naming/conflation; `MoveDir::None+Eat` cannot ground/Plant Eat. | No locomotion translation; Interaction Eat uses direction East relative current body (no Move shift); ground Food priority then carried fallback then Plant if no Food; target re-resolved after any earlier organisms' moves/interactions; Gravity independent. | No body shift from locomotion; direction belongs Interaction only; if current shared field absent, need separate direction; `intent` update policy (current non-Move leaves last Move intent unchanged; explicit NoMove may or may not set intent None depending contract); target at old/current probe; Soil stabilization from Eat/Flora before Gravity. | NoMove vs blocked Move vs no intent distinct; Eat result outcome (ground/carried/plant/zero/no-target/stale/energy cap); Gravity/final; feedback separate Interaction direction/result; current diagnostics only ate/no evidence. |
| 7 | **NoMove + Rest** | Must be expressible (Locomotion NoMove, Interaction Rest). Current `ActionCommand{None,Rest}` works; direction ignored. | No Move translation; Rest sets rested iff fatigue>0; Physiology basal + rest cost/recovery if rested; failure/no-op at fatigue0; Gravity may still move unsupported body after (Gravity independent), so final body position may change even with NoMove+Rest; Rest doesn't affect Gravity. | Direction ignored; no world mutation from Rest; fatigue/energy changes after Interaction in Physiology; if fatigue0 rested=false/passive recovery/no rest cost; if body unsupported Gravity still falls. | NoMove/Rest separate; Rest effective vs fatigue0 no-op vs non-Rest; Gravity result/final position independent; feedback `rested`/cost outcome concept; no fake Move. |
| 8 | **Move blocked + Eat (or other Interaction)** | Only if simultaneous intents allowed; otherwise exclusive/priority policy must decide. Current cannot execute Move attempt and Eat simultaneously; current `Eat+dir` does not attempt Move. | Move phase sets locomotion intent, candidate fails `can_place_body` (Soil/body/item/Plant/bounds), `moved=0`, no Move cost; Interaction Eat runs at **old/current body position** with Interaction direction, target re-resolved live, may succeed/fail independent of blocked Move; earlier slot moves may have caused blocker. | Blocked geometry does not prevent Interaction (unless same interaction unavailable); target not shifted by failed Move; intent update may reflect requested locomotion even though blocked; Gravity independent later can still move body; action results independent. | Separate `LocomotionBlocked` (and reason if exposed) vs `InteractionSuccess/Failure`; no Core alternate direction; feedback tells network Move failed but Eat succeeded/failed; final state/Gravity separate; cost/fatigue: no Move cost, Eat cost if succeeds and moved0 under current physiology. |
| 9 | **Move succeeded + Eat failed** | Simultaneous approved; current no simultaneous. | Move E succeeds, body shifts; Interaction Eat at new body position/direction resolves target and fails (no target/no edible/no direction/stale/fallback unavailable), counter increments; no Eat consumption/cost; Move cost applied. | Move success can make previous sensed target stale/behind/outside new probe; earlier Move/other organism/Flora changes target; body now at new location; Gravity later independent. | Feedback must report Move success AND Interaction attempted failure/no-target/stale, not a single `action_success`; target direction/position semantics; final body/energy/Gravity separate; failure reason class owner decision. |
| 10 | **Move succeeded + Eat succeeded** | Simultaneous approved; current no simultaneous. | Move E succeeds; body shifts; Interaction Eat at new body position/direction consumes ground/carried/Plant; both mutation sets applied before Food Decay/Flora; current physiology if broadened: movement cost applied, action cost suppressed when moved under current code unless policy changed; fatigue moved branch. | Target resolved relative **new** body position (and not in Move destination if ground item would have blocked Move unless carried/Eat behind/at adjacent outside); item/tissue removal and energy add; soil occupancy stabilization from Move and/or Eat/Flora before Gravity; target/Plant may be removed in same tick; Gravity later may move/return. | Must keep Move success + Interaction success independently, target category, world/inventory/Plant/energy effects, costs/fatigue policy, Gravity/final delta; both effect timing; feedback next eval requested dirs/actions + separate results; no conflating with Eat-only current. |
| 11 | **Move succeeded + Gravity moved organism** | Any option where Move allowed; Gravity independent always. Interaction if any runs between Move and Gravity. | Move succeeds `(dx,dy)`; Interaction (if simultaneous/NoMove) resolves at post-Move position before Gravity; Food Decay/Flora Update; Gravity independently tests candidate one cell down; if placeable falls `(+0,+1)`. If Move blocked, Gravity still may fall independently from old position. | Interaction target chosen before Gravity displacement; Gravity's Soil/blocks after interaction/Flora stabilization; final body position reflects both Move and Gravity; energy/fatigue only from Move/Interaction/Physiology, not Gravity; Move E + Gravity S may shift diagonal net `(dx,+1)` or cancel vertical Move. | Separate Move result, Interaction result (if any), Gravity result (`fell`/reason/support) and final displacement; feedback cannot infer Move from final position; persist/derive outcomes per C.2.2; no Core alternative. |
| 12 | **Move succeeded + Gravity returned organism to original coordinates** | Move + Gravity independent; Interaction if any runs at intermediate post-Move/pre-Gravity position! | Example body `(x,y)`, Move N succeeds to `(x,y-1)` (placeable); Interaction (if requested in same tick) resolves target relative to `(x,y)` intermediate body position; then Gravity S moves body back to original `(x0,y0)` if candidate placeable; final coordinates equal initial. | Interaction happens before Gravity at intermediate position, so it can consume/drop/pick target not at original final-adjacent probe; world effects may remain at intermediate-relative target after Gravity returns body; final coordinate alone hides both Move and Gravity and earlier Interaction; Soil stabilization can modify world. | Feedback must separately report Move success, Gravity fall, Interaction result, final net delta `(0,0)`, final state; final state alone cannot reconstruct; tests must assert world/item/Plant/Soil changes and per-phase results/feedback; no Core direction change. |

### 11.3 Phase-order observations / no order change proposed

- Keeping Move before Interaction is consistent with current code and ADR-06
  separation; Interaction-at-intermediate-position + Gravity cases (rows 11–12)
  are strong reasons feedback must separate dimensions.
- Changing phase order (e.g., Interaction before Move or after Gravity) would
  alter target semantics, collision/stabilization, energy/cost, Gravity support,
  determinism/known behavior and is **not proposed**; any future order change
  would need explicit separate justification/owner decision under ADR-08 and
  existing phase contracts.
- If simultaneous Move+Interaction is approved, current Interaction target
  semantics (post-Move current body position + direction) can remain fixed
  deterministic order; but `ActionCommand.move` cannot carry independent
  directions, and cost/fatigue/Rest policy under current Physiology requires
  explicit owner definition before implementation.
- If Option A/C suppresses one intent, Core/decoder must report requested vs
  effective/suppressed and separate actual result; never silently treat
  suppressed interaction/locomotion as failed physics or let Core choose an
  alternative direction.

---

---

## 12. Feedback Contract Implications

This section builds on C.2.2; it does not select channels, fields, format,
persistence representation, event-vs-level policy, or timing beyond the verified
current architecture.

### 12.1 Separation inside feedback

For any Locomotion/Interaction option, feedback should conceptually preserve
independent dimensions:

1. **Requested Neural Intent:** locomotion request (direction or explicit
   NoMove/absent) and interaction request (NoInteraction or action kind plus
   direction where required). Distinguish "not requested" from failed/blocked.
2. **Validated Core Command(s):** accepted locomotion command and accepted
   interaction command separately; rejected invalid command/failed tick is
   validation error, not blocked/no-op. If Option C priority suppresses an
   intent, report requested vs effective/suppressed; do not silently equate.
3. **Locomotion Execution Result:** Move accepted/succeeded/blocked/no-move/not
   attempted; optional behaviorally relevant blocker reason; separate from
   Gravity.
4. **Interaction Execution Result:** action attempted/succeeded/failed/no-op/
   suppressed; behaviorally relevant category (ground/carried/Plant Eat,
   zero-nutrition/energy cap, stale/no-target, Plant depletion later, Pickup
   failure/overload/no-target, Drop blocked/inventory, Rest effective/no-op),
   without requiring raw internal ids/implementation details unless owner
   approves.
5. **Gravity Result:** fell true/false; optional support/blocked reason class;
   distinct from `supported` current sensor; `supported=0` not fall proof.
6. **Final state / final displacement:** actual net coordinate delta over
   completed tick (Move + Gravity; Interaction doesn't translate body directly
   but may change world/Soil/support and Gravity after), body position,
   inventory/world/Plant/physiology/lifecycle validity.
7. **Actions/outcomes vs current sensors:** current Environmental Sensors are
   next-tick current observations (Food/Plant/obstacles/support/physiology/
   ratios); they are not execution history and cannot reconstruct attempts/
   causes/no-ops/blocked vs Move+Gravity cancellation.

### 12.2 Current availability vs required future feedback

Verified current:
- `ActionExecutionDiagnostics`: `command`, `moved`, `ate`, `picked`, `dropped`,
  `rested`; only living survivors after Removal; transient, not serialized/
  hashed, no failure reason, no attempt/NoInteraction distinction, no separate
  Interaction direction; `command` contains both move+action fields as
  processed (so for current `{E,Eat}` shows action Eat/move E, not simultaneous
  Move+Eat).
- `GravityExecutionDiagnostics`: `valid`, `fell`; transient, no support/reason/
  coordinates; can transiently remain for organism dying in Physiology/removed
  same tick; dead-at-start no Gravity participation.
- Next neural Decide receives only encoded current Sensors + network state;
  outcomes not inputs. Factory ID0 no recurrent topology; `last_intent` one-hot
  reflects last Move intent only; `uniform_attempt_counter` only Eat attempt
  count.
- C.2.2 findings: tick N outcomes (Move/Interaction/Gravity) known after Decide;
  earliest coherent neural consumption is tick N+1, requiring persistent/
  derived representation; same-tick would require second evaluation/reorder
  (not supported/authorized); diagnostics cannot carry deterministic state;
  snapshot v3 has no execution-feedback record.

### 12.3 Timing and lifecycle implications for Options A–D

- Single evaluation per tick and previous-completed-tick causal boundary remain
  recommended (C.2.2 non-binding); no same-tick feedback via current pipeline.
- For simultaneous independent intents, a future contract needs per-intent
  outcome dimensions (Locomotion result vs Interaction result vs Gravity), even
  if events/levels persist together; must not collapse into one `action_success`.
- Move-blocked+Interaction-succeeded, Move-succeeded+Interaction-failed,
  both-failed, both-succeeded, target-changed-after-Move, Gravity-canceled Move,
  Plant-removal-after-Eat, and no-request/no-op/suppressed must be testable
  from feedback plus final state; final state alone cannot explain them all.
- Feedback must be associated with exact OrganismId slot/generation and
  deterministic ordering (Move ascending slot, Interaction ascending slot,
  Gravity y-desc/slot-asc); new generation/reset/removal must clear/reject old
  pending feedback; default/no previous tick must be deterministic and distinct
  from an outcome.
- If feedback cannot be derived from final state alone, it must be serialized/
  hashed/replayed (likely new snapshot version/format checkpoint per C.2.2);
  diagnostics remain transient/display-only.
- `Organism::intent`/`Sensors.last_intent` currently track only last processed
  Move direction; independent Interaction contract must decide what per-tick
  intent/feedback is persisted and whether `intent` meaning changes—existing
  Snapshot v3/old behavior implications; no change here.
- Event consume-once vs level-until-replaced remains open; simultaneous intents
  may need separate pending/consumed status or a level record with per-intent
  outcomes; snapshot/replay tests must define behavior.
- No exact channels/fields/indices/format selected; C.2.4/C.2.5 owner decisions.

---

## 13. Snapshot v3 and State Hash / Factory Compatibility

### 13.1 Verified baseline

- **Factory ID0:** `build_default_network`, schema 3 (80 inputs/14 outputs),
  94 neurons (80 Input+14 Output), 50 enabled synapses, all Identity/bias0, no
  Hidden/recurrent. Current output uses all 14 channels: 0–8 movement direction
  (N..NW, None), 9–13 action kind (Move,Eat,Pickup,Drop,Rest). Food/Plant inputs
  drive both movement channels and Eat channel10; current result is Eat-only
  (Move suppressed by action gate). ID0 ignores build context (`seed`,
  `organism`).
- **Factory ID1:** `build_default_network_schema2`, schema 2 (64 inputs/14
  outputs), 78 neurons (64 Input+14 Output), 0 synapses. No production current
  movement/Eat wiring; output zeros → default `ActionCommand{None,Move}`.
- `SimulationSession::create` production accepts only the two default factory
  function pointers; `NeuralController` supports schema2 or schema3 runtime
  networks; `Network::validate` allows Hidden channel0 and arbitrary valid
  topology within capacities.
- **Snapshot v3 controller section:** fixed slot size4637 bytes
  (`29 +128×12 +192×16`), 32 slots =148384 bytes; every neuron record includes
  id/bias/`output_q8_8`/kind/activation/channel/flags; synapse records include
  ids/endpoints/weight/flags/reserved; inactive neuron/synapse records must be
  canonical (`empty_neuron_is_canonical` output0 etc); controller validation
  accepts schema2/2 or3/3 bound networks, factory kind only 0 or1
  (`controller_factory_kind_v3`/parse rejects >1 with UnsupportedFactory).
  Old saved schema-3 zero-synapse networks restore without migration.
- **State hash:** `state_hash_v3`/controller hash includes factory kind/seed,
  each controller slot state/organism id, active counts/revision/schema, all
  neuron records including `output_q8_8`, all synapse records. Session v3 hash
  combines Simulation + controller hash + schema/init/seed/domains. Snapshot
  restore verifies simulation/controller/session hashes before swap.
- **Decoder versioning:** `decode_action` is a global function taking only
  `NeuralOutputs`; it has no factory/schema/version argument. `NeuralController::
  evaluate` calls encode_sensors/network.evaluate/decode_action; restored Bound
  networks are evaluated directly on next tick without rebuilding/resetting.
  Therefore changing decoder interpretation while restoring existing v3 Bound
  controllers changes old network behavior under new code, even though old
  topology bytes/outputs are preserved unchanged.
- **Diagnostics:** transient, not serialized/hashed; no execution feedback
  record in v3; old snapshots store final world/body/items/Plants/organism
  physiology/intent/uniform counter/inventory/controller networks.

### 13.2 Option-by-option compatibility consequences

| Option | Factory ID0 | Factory ID1 | Topology/output channels | Snapshot v3 / old Bound Controller | State hash / replay / Factory policy |
|---|---|---|---|---|---|
| **A Exclusive Action** | Could conceptually use existing 14 output channels/94/50 if exclusive action semantics retained/labeled; explicit NoAction/tie/absence may require decoder/interface change and/or output repurposing. Existing Food-Eat suppresses Move behavior could remain (if owner accepts exclusivity) or change; weights/topology may remain or be retuned. | ID1 78/0 preserved; decoder applies globally so its all-zero output still defaults NoMove/Move; explicit absence semantics could alter default ActionCommand/tick behavior/tests if changed. | Least likely to need new output count/topology; current 14 used (9 movement +5 action). If adding explicit NoInteraction/NoAction or separate direction, need new channels/schema/topology or reinterpretation; cannot assume free outputs. | If decoder semantics change, restored old Bound Controller with old ID0/old schema3 bytes will produce different decoded actions under new code unless version/factory policy preserves old interpretation; Snapshot v3 format itself unchanged but behavioral compatibility/known vectors/tests change. Old zero-synapse ID1/schema3 restore still works structurally. | Hashes include network records/factory kind; same topology outputs unchanged may keep controller bytes/weights, but behavior/replay/known action evidence differs if decoder changed; existing golden vectors/tests require owner-approved updates. |
| **B Independent Locomotion + Interaction** | Independent direction+action likely requires more fields/output channels than14 or complex encoding; current 9+5 channels cannot encode 9 locomotion options +5 interaction actions + independent interaction direction (e.g.,9 more options) simultaneously without restructuring; new output neurons/synapses/topology likely; current94/50 would change, capacity headroom 34/142 but ADR-08 no automatic use. | ID1 should remain unchanged historical baseline unless explicitly migrated; if decoder changes globally, ID1 zero-output default behavior could change; must preserve compatibility via policy/factory/schema/decoder version. | Full independent directional intents likely new output schema count >14; Network/Factory/validation/snapshot schema-check/support changes; if within14 via compressed/choice encoding, still decoder semantics/weights changes; cannot select encoding/channels here. | Likely new schema/output count and/or factory identity required; Snapshot v3 accepts only schema2/3 and factory kinds0/1—new output schema/factory kind requires future Snapshot/format compatibility decision (likely new version/extension; no v4 approved). Old Bound schema3 controllers restored must still decode/behave per compatibility policy; new decoder without version breaks old behavior; old snapshots no automatic migration. | New topology/outputs alter network/controller hashes/serialized bytes and known vectors/evidence; state_hash_v3 contract must be preserved unless new version/hash owner decision; replay deterministic if fixed; old/new factory policy (evolve ID0 vs new ID vs legacy) needed. |
| **C Priority** | Two intents/priority need representation; priority at decoder may reuse/two channels or Core rule; likely decoder/behavior changes; if both-capable, output capacity/schema issues like B; if priority reduces to one effective command, still needs requested/suppressed outcome tracking/formats. | ID1 preserved structurally; global decoder/priority change can alter default behavior/feedback tests; keep historical behavior via policy. | Depends whether priority resolves in decoder (still needs two intent groups and maybe extra direction) or Core (needs two Command fields/API); likely output/topology or ActionCommand/Core contract expansion, not automatic fits14/94/50. | Decoder/Core semantic change affects old restored Bound controllers unless versioned; new state/priority/feedback if persistent affects snapshot/hash; old v3 format fixed; new fields/version owner decision. | Hash/known-vector/baseline impact dependent layout; replay tests must cover requested/suppressed/effective/results; old ID1/schema3 compatibility preserved under policy; no v4 approved. |
| **D Independent + Core Validation** | Needs two independent Core commands/intents with two directions (or explicit restricted direction policy), explicit NoMove/NoInteraction semantics; current single ActionCommand/ActionKind cannot carry independent directions and action gating; likely new ActionCommand/core API/output schema/topology/weights; ID0 94/50 must not be changed in this phase. | ID1 historical baseline preserve unchanged; global interface/decoder/Core semantics may affect restored ID1/default behavior unless compatibility switch/version; owner policy needed. | Two intent types + independent directions likely output count >14 or new encoding; new schema/factory/network validation/serialization decisions; capacities fixed128/192 if expanded output neurons/synapses must fit approved budget, no auto increase. | Highest compatibility work: new ActionCommand/Core contract and decoder likely cannot transparently reinterpret old Bound schema3 controllers; need stored decoder/schema/factory version compatibility or explicit legacy handling; Snapshot v3 fixed accepts only old schema/factory kinds; old Bound controller restore/no migration policy must be owner-defined; may require new snapshot version/extension, no v4 approved; state hash known vectors change; diagnostics remain transient. | New topology/factory/output changes controller hashes/bytes/snapshots/known vectors; old schema3/ID1 restore must remain; replay/determinism tests expanded for independent commands/results; no hash/v4 change approved in C.2.3. |

### 13.3 Compatibility requirements to flag for owner/C.2.5

1. **Old Bound Controller + new decoder semantics:** Snapshot v3 restores old
   network topology/outputs and next tick evaluates them under the current
   global decoder. If new contract changes channel interpretation, defaults,
   tie behavior, ActionCommand/ActionKind meaning, or adds independent intents,
   restored old Bound controllers can change behavior even with identical old
   snapshot bytes/hashes. A policy is required (e.g., legacy factory/schema/
   decoder version handling, preserved old factory identity, or explicit
   baseline update/migration) before implementation; no policy chosen here.
2. **Old vs new Factory ID0 bindings:** Evolving ID0 in place makes new
   organisms bind new topology/weights while old Bound controllers restored from
   old v3 snapshots keep saved old topology until reset/rebind; with changed
   decoder they would still be interpreted by new semantics. Introducing a new
   factory identity or schema avoids reinterpreting old controllers only if
   factory/snapshot/decoder supports identity/version; v3 header currently
   accepts only0/1 and fixed schema2/3. Keeping ID1/schema2 as historical
   baseline and creating a new versioned factory/schema is a policy option, as
   is explicitly accepting old snapshot behavior changes—owner decision.
3. **Output channel capacity:** Current 14 outputs all occupied (9 movement,
   5 action). Full independent intents/directions likely need more channels or
   different encoding; schema3 output count validation `channel <
   output_channel_count(3)=14`; new output channel count requires new schema
   version/factory/network validation/snapshot compatibility and potentially
   more output neurons/synapses within 128/192 capacity; no indices/counts
   selected here. Restricting to shared direction/priority/exclusive could
   avoid new channels but limits scenarios/conflicts owner must accept.
4. **ActionCommand/decoder API:** Current single `ActionCommand{MoveDir move,
   ActionKind action}` and global decoder cannot represent full independent
   directions/no-interaction/separate commands without contract/API changes;
   action kind gating and default Move fallback conflict with explicit
   no-intent semantics. Any interface change affects Controller implementors,
   experiments, Desktop/Viewer diagnostics, tests and old saved controller
   behavior; no API change now.
5. **State hash/snapshot layout:** New fields/topology/output channels/factory
   identity alter controller/session hashes/bytes/known vectors; Snapshot v3
   fixed layout accepts only current schemas/factory kinds; changing v3 format/
   adding persistent feedback/state requires future version/extension decision
   (no Snapshot v4 proposed/approved); old snapshots/ID1/old schema3 restore
   compatibility must be preserved under approved policy; diagnostics must
   remain non-serialized/excluded; no migration/change in C.2.3.
6. **Replay/known baseline:** Deterministic replay must cover new decoder/ties/
   absent intents/simultaneous target/cost/Gravity cases; existing production
   tests/evidence expecting current Eat-suppresses-Move/tie/default behavior
   will need owner-approved baseline update only when implementation approved.

---

## 14. Embedded Cost Analysis

Verified constraints: C++17, ESP32-C6 minimum target, fixed-capacity arrays,
integer-only deterministic Core hot path, no heap allocation in hot path, no
floating point, no RNG, no wall-clock, deterministic fixed iteration order,
bounded predictable execution cost; capacities 128 neurons/192 synapses per
network, 32 controller/organism slots, current Factory ID0 94/50, ID1 78/0;
free slots are not automatic permission for use (ADR-08); no exact CPU cycles,
RAM bytes, flash sizes, or timings claimed without measurements (none run in
this phase).

| Criterion / option | A Exclusive | B Independent L+I | C Priority | D Independent + Core Validation |
|---|---|---|---|---|
| Output channels / decoder work | Potential reuse14 channels/9+5 groups if exclusive contract compatible; decode fixed loops over existing groups (~13 comparisons) plus explicit absence/tie policy changes; no extra groups if not needed | Needs independent intent/direction outputs; likely >14 channels/additional output neurons (schema/factory concern) and/or multi-group decoder loops over more outputs; comparisons bounded by fixed output count; integer-only | Two intent groups likely similar output work to B; extra priority/conflict resolution comparisons/branches bounded | Two intents/directions likely similar output/decoder work to B; Core validation of two commands per living organism bounded O(≤32) fixed slots; extra result/status bookkeeping |
| Additional structures / RAM | Lowest if reuse existing structs/schema; explicit NoMove/NoInteraction or masks may add small fixed fields/counters/status if needed; no dynamic memory | Additional intent representation/two-command validation/output schema/network outputs increases fixed arrays/output neurons/synapses; current ActionCommand may need expansion; snapshot/schema bytes increase if fields/channels added | Between A/B; if priority resolution/status stored adds fixed bits/fields; two intents may require B-like representation | Two command/intent/result structures and output neurons/decoder support likely highest fixed RAM/code size; fields bound by fixed capacities, no heap; exact bytes require approved design/measurement |
| Computational cost / worst case | Lowest: current Move phase and Interaction gate largely retained; no extra per-tick validation path; bounded by ≤32 organisms and fixed loops; Gravity unchanged | Higher: decode two intents, validate/execute both commands, resolve interaction at post-Move position, additional cost/fatigue/collision combinations; still bounded by fixed organism slots/phases/arrays; no recursion/unbounded loops | Priority branch/resolution adds small bounded comparisons/branches on top of two-intent decode/validation if two intents represented; worst-case bounded by fixed organisms/groups | Two independent validation/execution/result paths per living organism (≤32) plus explicit cost/fatigue/target/order rules; bounded fixed loops, no dynamic structures; code complexity/test cost high |
| Determinism / embedded rules | High; integer fixed loops if decoder/absence changes deterministic; no heap/FP/RNG/clock | High if rules fixed/ordered; more cross-effects/tie/cost cases to define; same embedded constraints | High with explicit priority/tie rules; suppression must be deterministic/reportable | High with explicit deterministic order/validation/cost/target rules; broad test surface; same constraints |
| Capacity impact | No automatic capacity increase; may fit current14/94/50 if exclusive encoding reused; decoder/behavior compatibility independent | Likely needs additional outputs/topology/schema; would consume fixed neuron/synapse capacity and change snapshot records; must fit/approve, no automatic increase; cannot assume current 34 neuron/142 synapse headroom is permission | Similar B/D depending encoding; priority alone small but two-intent representation/outputs may need capacity; no auto increase | Likely largest topology/output/schema change; fixed allocations only; no capacity increase approved; snapshot/section size increases if channels/fields added; embedded review before implementation |
| Testing/embedded validation | Smallest baseline + absence/tie/suppression tests; few combinations | Larger matrix: per-organism/slot actions/target timing/cost/Gravity/Snapshot/replay combos; many controlled fixtures; code size | Priority conflict matrix plus base scenarios; must report requested/effective/results | Largest matrix: independent command success/failure/absence/suppression, direction pairs, target shift, cost/fatigue/Rest, Gravity, multi-organism, replay/snapshot; needs ESP32-C6 validation later |

**Embedded conclusions:**
- Decoder and Core hot-path additions for any option must remain fixed loops/
  arrays, integer Q8.8/bit/flag logic, no allocation/FP/RNG/clock; bounded by
  fixed capacity. Option A has smallest incremental cost but behavioral limits/
  ADR-04 tension; B/C/D increase decoder/output topology/Core validation/
  feedback/test complexity and likely schema/snapshot/factory compatibility
  work. No exact timing/RAM claim; ESP32-C6 measurements required before
  implementation if new channels/topology/fields or two-command paths approved.
- No capacity increase (128/192 neurons/synapses, 32 slots, 14 outputs schema3)
  is automatically justified by free ID0 slots; changing output count/schema
  requires owner-approved resource/snapshot/factory plan and may need additional
  output neurons/synapses within fixed capacities or separate approved reason.
- Diagnostics/Viewer/Desktop are not persistent feedback/state and cannot be
  used to offset embedded state requirements; snapshot sizes/serialization cost
  change only under future approved format/version design.

---

---

## 15. Behavioral Test Matrix (Design Only)

No tests are added or run in C.2.3. This matrix is for later authorized stages.
Tests marked **current** describe behavior achievable with current Core/decoder;
tests marked **future** describe independent-intent/absence/tie/feedback
contract behavior requiring owner-approved design/code changes. Every future
implementation test should assert requested Neural Intent, validated Core
Command(s), Execution Results (Locomotion/Interaction/Gravity separately),
world/organism state, and feedback visible to next evaluation (per C.2.2), not
one collapsed success flag.

| # | Scenario / initial conditions | Neural Intent (design) | Expected Core Command(s) | Expected Execution Results | Expected world change | Required feedback to next evaluation |
|---|---|---|---|---|---|---|
| 1 | **Move only:** supported body, open Move E destination; no interaction request. | Locomotion Move E; Interaction NoInteraction (current equivalent: ActionCommand{E,Move} with action channels nonpositive/tie/default Move). | Locomotion Move E accepted; no Interaction command. | Move `moved=true`, body `(x+1,y)`; Interaction no action; Gravity `fell=false` on supported floor. | Body x+1; floor unchanged; Move energy/fatigue applied; no Eat/Pickup/Drop/Rest mutation. | Requested Move E/no Interaction; Move success; no Interaction result/Failed; Gravity no fall; final position; **future** explicit no-interaction feedback (current diagnostics transient). |
| 2 | **Interaction only:** supported body; no locomotion request; ground Food at E probe. | Locomotion NoMove; Interaction Eat E. Current equivalent: ActionCommand{E,Eat} (Eat suppresses physical Move). | Locomotion command absent/NoMove; Interaction Eat East accepted. | No Move; Eat `ate=true`, Food quantity--/removed, nutrition capped, counter++; Gravity no fall on supported floor. | Body unchanged; ground Food consumed/reduced; energy/Eat cost/physiology changed; world occupancy stabilization if removed. | Locomotion NoMove no displacement; Interaction Eat success/ground target; Gravity separate; **future** explicit no-move vs failed-move feedback. |
| 3 | **Move + Eat (same direction):** supported floor; open E Move destination; ground Food at target one cell beyond new east edge (not in Move destination); simultaneous intent approved hypothetical. | Locomotion Move E; Interaction Eat E (separate direction params in future contract). | Locomotion Move E accepted; Interaction Eat East accepted independently. | Move succeeds to `(x+1,y)`; Interaction resolves after Move at new body E probe, consumes Food `ate=true`; Gravity no fall; cost/fatigue/Rest-policy to follow owner/Core contract. | Body x+1; Food removed/decremented at post-Move E probe; energy/Eat/Move costs per approved policy; Soil stabilization if any before Gravity. | Separate Move success, Interaction Eat E success, Gravity no fall, final position; **future** simultaneous contract; current Core only executes Eat-only (not simultaneous). |
| 4 | **Move + Pickup:** supported floor; open E Move destination; ground item at one cell beyond new east edge (not blocking Move destination); picked item fits capacity. | Locomotion Move E; Interaction Pickup E. | Locomotion Move E accepted; Interaction Pickup East accepted. | Move succeeds `(x+1,y)`; Pickup resolves post-Move E probe, `picked=true`, item moves ground→carried/inventory; Gravity no fall. | Body x+1; ground item removed, inventory/carried mass added; stabilization if ground occupancy changed; energy/fatigue per approved simultaneous cost policy. | Separate Move success and Pickup success plus item/inventory effect; Gravity/final; **future** simultaneous contract (current no physical Move+Pickup). |
| 5 | **Move + Drop:** body carries item; Move E open; desired Drop W target vacated old left column after Move; target can_place_item valid (Empty/not Soil/no body/item/Plant). | Locomotion Move E; Interaction Drop W (independent interaction direction). | Locomotion Move E accepted; Interaction Drop West accepted. | Move succeeds `(x+1,y)`; Drop after Move chooses first valid inventory slot, places item at post-Move W probe (vacated old left column); `dropped=true`; Gravity no fall supported. | Body x+1; carried item becomes ground at old vacated left cell; inventory removed; ground occupancy stabilized; cost/fatigue per approved policy; Move `stabilize` may Soil-fill target and make Drop fail depending fixture—test both. | Separate Move success, Drop W direction/result/first-slot target, Gravity/final; **future** independent direction and simultaneous contract; current impossible as simultaneous. |
| 6 | **Move + Rest:** body fatigue>0; supported floor; open Move E; Rest requested same tick (Rest has no direction). | Locomotion Move E; Interaction Rest. | Locomotion Move E accepted; Interaction Rest accepted if combination allowed; if prohibited/priority policy must identify which suppressed. | Policy-dependent: if Move succeeds current Physiology moved branch ignores rest recovery/cost even if rested=true; if Move blocked, Rest recovery/cost applies; owner must define allowed/cost/recovery semantics before test oracle. Move result and Rest effective/no-op/suppressed separate. | Body x+1 if Move succeeds; no world mutation from Rest; fatigue/energy depend on explicit contract; Gravity independent. | Feedback must report Move result and Rest result/suppression separately, never conflate rested flag with recovery if moved; **future** owner policy required; current ActionKind Rest skips Move so cannot simultaneous. |
| 7 | **NoMove + Eat:** supported floor; ground Food at E probe (or carried Food fallback); locomotion explicitly NoMove. | Locomotion NoMove; Interaction Eat E. (Current `{E,Eat}` expresses Eat E no physical Move but uses shared field). | Locomotion NoMove/no command; Interaction Eat E accepted. | No Move; Eat succeeds on ground Food (or carried fallback if no ground Food); `ate=true`, counter/energy/Eat cost; Gravity no fall supported. | Body unchanged; Food removed/reduced or carried inventory changed; world/energy per Eat rules. | NoMove distinct from blocked Move; Eat success/target; Gravity/final; **future** explicit independent directions for NoMove+Eat E if shared-field semantics replaced. |
| 8 | **NoMove + Rest:** supported floor; fatigue>0 case and fatigue==0 case. | Locomotion NoMove; Interaction Rest. | Locomotion NoMove; Interaction Rest accepted. | No Move; Rest effective (`rested=true`) when fatigue>0 with rest cost/recovery in Physiology; fatigue0 `rested=false`, no rest action cost/passive branch; Gravity no fall supported. | Body/world unchanged; fatigue/energy per rest/fatigue0 policy; no Move cost. | NoMove/Rest separate; Rest effective vs no-op vs NoInteraction; Gravity/final; current `{None,Rest}` works but lacks explicit intent/feedback record. |
| 9 | **Independent directions Move & Interaction:** supported floor; open E Move; carried Food in inventory or Food/Plant at post-Move target; request Move E + Interaction direction W/N (opposite/different). | Locomotion Move E; Interaction Eat/Pickup/Drop W or N (separate direction params). | Locomotion Move E accepted; Interaction action with independent direction W/N accepted. | Move attempts E; Interaction probe uses **post-Move** position + independent W/N direction; ground target usually outside prior reachable probe (e.g., Move E+Eat W probes vacated left column x; original W target at x-1 no longer in probe; may find earlier dropped item or no target; carried Eat fallback may still consume carried Food; Move E+Drop W targets vacated left column; Pickup W similarly); `ate/picked/dropped` depends actual target. | Body x+1 if Move succeeds; Interaction world/inventory/Plant change at new-position direction; target resolution/timing deterministic; Gravity independent. | Must expose separate Move direction E, Interaction direction W/N, Interaction attempt/success/no-target; final displacement/Gravity; proves single direction insufficient; **future** independent-direction contract, not current simultaneous. |
| 10 | **Blocked Move + successful Interaction:** Soil in E Move destination; ground Food/carried Food available at Eat E old body probe (or carried fallback); supported beneath body. | Locomotion Move E; Interaction Eat E (or Pickup/Drop). | Move E accepted but blocked; Interaction Eat E accepted. | Move `moved=false` (blocked Soil, no Move cost); Interaction Eat E succeeds `ate=true` at old body position; counter/energy/Eat cost applied; Gravity no fall supported. | Body unchanged; Food consumed/reduced; blocked geometry remains; no Core alternative direction; target relative old position because Move failed. | Separate Locomotion blocked result and Interaction success/result; Gravity/final state; no Core direction selection; **future** simultaneous contract. |
| 11 | **Successful Move + failed Interaction:** supported floor; open E Move destination; no Food/Plant/carried Food at post-Move Eat E probe (and no target for chosen Interaction). | Locomotion Move E; Interaction Eat E. | Move E accepted; Interaction Eat E accepted. | Move succeeds `moved=true` body x+1; Interaction resolves after Move at new E probe, no target -> `ate=false`, counter++; no Eat action cost; Gravity no fall supported. | Body x+1; world unchanged by Eat (except counter/physiology/Move cost/fatigue). | Separate Move success vs Interaction attempted failure/no-target vs no Eat request; Gravity/final; **future** feedback reason/attempt; current only `ate` transient. |
| 12 | **Successful Move + successful Interaction:** supported floor; open E Move destination; ground Food/carried target available at post-Move E probe; Move doesn't block target. | Locomotion Move E; Interaction Eat E. | Move E accepted; Interaction Eat E accepted. | Move succeeds `moved=true`; Interaction succeeds `ate=true` at post-Move position; both mutations/energy/Eat/Move cost policy explicit; Gravity no fall supported. | Body x+1; target Food consumed/reduced; inventory/energy/Plant/Soil per Interaction/Flora; final position x+1. | Separate Move success and Interaction success/target/amount; Gravity/final; cost/fatigue policy; **future** simultaneous contract (current only Eat or Move separately). |
| 13 | **Both actions no result:** supported floor; Soil/blocker blocks E Move; no target for Eat E (and no fallback). | Locomotion Move E; Interaction Eat E. | Move E accepted (blocked); Interaction Eat E accepted (no target). | Move `moved=false`; Interaction `ate=false` counter++; no Move/Eat action cost; Gravity no fall supported; tick succeeds (not invalid). | Body unchanged; world unchanged; intent/feedback depends contract; no error; physiology basal only. | Separate Move blocked vs Interaction attempt failure/no-target; distinguish valid no-op from invalid tick; Gravity no fall; **future** simultaneous/feedback; current only diagnostics. |
| 14 | **Move + Gravity:** body supported initially; Move E succeeds onto unsupported column/no Soil below new position; no blockers after Move; Gravity after Interaction. | Locomotion Move E; Interaction NoInteraction (or specified interaction separately). | Locomotion Move E accepted; no Interaction. | Move `moved=true` body `(x+1,y)`; Gravity `fell=true` body `(x+1,y+1)`; no Gravity energy/fatigue; Move cost applied. | Final body `(x+1,y+1)`; support likely0; world unchanged except body/Soil stabilization; intent E. | Separate Move success, Gravity fall, final position/delta; must not infer movement cause from final state alone; **future** feedback record if needed. |
| 15 | **Move + Gravity cancellation/return:** body `(x,y)`, Move N succeeds to `(x,y-1)`; Gravity S returns body to `(x,y)` (placeable vacated/original footprint); supported/unsupported setup deliberate; Interaction none or recorded intermediate. | Locomotion Move N; Interaction NoInteraction (variant: Interaction Eat/Pickup at intermediate `(x,y-1)` position). | Move N accepted (succeeds); Interaction per variant at post-Move pre-Gravity position; Gravity independent. | `moved=true`; Gravity `fell=true`; final position equals initial `(x,y)`, net delta `(0,0)`; if Interaction variant, Interaction target was relative intermediate `(x,y-1)`, not final original position; costs Move/Gravity separate. | Body final same as start (or net x shift for diagonal); any Interaction world/item/Plant/Soil effect remains at intermediate-relative target; final coordinate alone hides Move+Gravity. | Must report Move success + Gravity fall + Interaction result separately and final delta0; final state alone insufficient; **future** causal feedback contract. |
| 16 | **Move blocked by Soil:** supported body; Soil in E candidate 3x3 destination; Move E only or with no interaction. | Locomotion Move E; Interaction NoInteraction. | Move E accepted; blocked geometry; no interaction command. | `moved=false`, no displacement/cost; invalid vs valid no-op distinction: tick success; Gravity independent/supported false/true determined world; choose supported floor for isolation. | Body unchanged; intent E updated; Soil/world unchanged. | Blocked Move vs Move None/NoMove/non-Move; reason class if approved; Gravity/final; **future** feedback; current diagnostics `moved=false` only transient. |
| 17 | **Move blocked by another body:** another Active body occupies destination/overlaps candidate; ascending slot order fixture; Move E only or independent interaction. | Locomotion Move E; Interaction NoInteraction (or specified). | Move E accepted; blocked by other body (or earlier slot moved first leaving/vacating geometry per deterministic order). | `moved=false` for blocked actor; no alternate direction; Gravity independent; earlier organism result per slot order. | No overlap; body positions deterministic by ascending slot Move phase; no world corruption. | Per-organism blocked result/reason class; no Core substitute; Gravity/final; **future** feedback; current transient `moved` only. |
| 18 | **Eat ground Food:** supported floor; ground Food at directional probe; no higher-priority ground/carried conflict; Fatigue>0/0 not relevant. | Locomotion NoMove; Interaction Eat E (ground target). | No locomotion; Interaction Eat E accepted. | Eat succeeds ground Food: pre-decay nutrition/energy capped, quantity--/removed, `ate=true`, counter++, Eat cost if survival/not moved; Gravity no fall supported. | Ground Food reduced/removed; energy/physiology changed; ground occupancy stabilize if removed; counter persisted. | Interaction Eat success/target ground; zero-nutrition/energy cap distinction if approved; Gravity/final; **future** feedback persistence; current diagnostics `ate` transient. |
| 19 | **Eat carried Food:** supported floor; no valid ground Food; carried Food in inventory; Eat with direction pointing no target or MoveDir::None; no carried/plant conflict. | Locomotion NoMove; Interaction Eat (direction optional/None). | No locomotion; Interaction Eat accepted (direction optional; carried fallback). | Ground priority finds none; inventory first carried Food consumed, quantity--/removed; `ate=true`; counter++, nutrition capped/Eat cost; Gravity no fall supported. | Inventory/carried Food changed/removed; ground item absent; energy/physiology changed; body unchanged. | Interaction success/carried fallback vs ground/no-target; amount/nutrition/energy cap if approved; Gravity/final; **future** feedback; current sensors don't encode carried food content/cause. |
| 20 | **Eat Plant:** supported floor; no ground/carried Food; Plant edible non-root tissue at E probe; deterministic counter/slot selection; suitable/invalid environment variant for Flora. | Locomotion NoMove; Interaction Eat E (Plant target). | No locomotion; Interaction Eat E accepted. | Eat `ate=true`; segment tissue/biomass reduced by bite; species nutrition/energy capped; counter++; later Flora Update may remove zero-tissue/rootless plant/clear overlay/stabilize Soil/regrow; Gravity after Flora maybe no-fall supported. | Plant biomass/tissue reduced/removed/overlay changes; Soil may stabilize; energy/physiology changed; body stays unless Gravity changes. | Interaction Plant Eat success vs later Plant fate; Gravity/final state; **future** Plant category/phase-separated feedback; current `ate` only transient. |
| 21 | **Eat zero nutrition:** valid Food with freshness0 or nutrition formula truncates0 (or energy at max with positive nutrition variant); ground/carried; supported floor. | Locomotion NoMove; Interaction Eat target. | No locomotion; Interaction Eat accepted. | Consumption still succeeds `ate=true`; quantity--/removed/Plant tissue reduced; energy delta0/capped; counter++; Eat action cost still charged; Gravity no fall supported. | Food item decremented/removed or Plant tissue changed; energy may change only via action/basal; world/inventory state difference exists; distinct from no-target no-op. | Must report consumption success vs zero nutrition/energy-cap vs no-target failure/no Eat; Interaction result separate; **future** feedback detail; current `ate` transient loses cause. |
| 22 | **Stale Interaction target:** two organisms slots0/1 both sense same ground single-quantity Food or limited Plant at Directional target; slot0 Eat consumes/removes first; slot1 Eat resolves later; no carried/Plant fallback (or include fallback variant); supported floor. | Both Intents Interaction Eat E/W toward same target; Locomotion NoMove. | Both Interaction Eat commands accepted pre-mutation; deterministic ascending slot order. | Slot0 `ate=true` consumes/removes; slot1 re-resolves live target -> no target/`ate=false` (unless remaining quantity/Plant edible/carried fallback); counters both increment; per-slot results differ. | Target removed/reduced only once by slot0; slot0 energy/physiology changes, slot1 basal/no Eat cost; final state deterministic; no duplicate consumption. | Per-organism actual result/stale conflict; cannot infer from initial Sensor snapshot or global flag; **future** feedback/ordering contract; current only slot0/1 transient diagnostics. |
| 23 | **Plant depletion:** Plant with low tissue/biomass; Eat consumes last tissue; Flora Update follows; suitable/invalid environment; supported/unsupported Soil fixture to test later stabilization/gravity. | Locomotion NoMove; Interaction Eat E/Plant. | No locomotion; Interaction Eat E accepted. | Interaction `ate=true`, tissue/biomass to0, nutrition/Eat cost/counter; Flora Update removes zero-tissue segments/clears rootless/stemless plant/overlay and stabilizes Soil if occupancy changed; Gravity afterward independent `fell` per setup. | Plant possibly absent/trimmed/regrown; overlay/Soil may change; body final per Gravity; interaction success before Flora removal. | Separate Interaction Eat success vs final Plant lifecycle/removal/regrowth and Gravity/final body; **future** phase-separated feedback; current `ate` transient. |
| 24 | **Pickup capacity failure:** supported floor; ground item at Pickup E probe; inventory full or item/load exceeds `base_carry_mass`/item mass invalid; valid direction. | Locomotion NoMove; Interaction Pickup E. | No locomotion; Interaction Pickup E accepted. | `picked=false` no item/inventory mutation; no pickup action cost; physiology basal; Gravity no fall supported; valid no-op (not tick error). | Ground item remains; inventory/mass unchanged; body/world unchanged except basal. | Interaction attempted Pickup failure/capacity reason if approved vs success/no interaction; Gravity/final; **future** feedback; current `picked=false` transient only. |
| 25 | **Drop placement failure:** supported floor; carried item; Drop E target out of bounds/Soil/body/ground item/Plant overlay (test multiple fixture variants); inventory has first/second items to verify no fallback. | Locomotion NoMove; Interaction Drop E. | No locomotion; Interaction Drop E accepted. | `dropped=false`; first chosen inventory slot item remains carried/inventory; no drop action cost; no later inventory slot tried; Gravity no fall supported. | World/ground unchanged; inventory/carried item unchanged; body unchanged; physiological basal only. | Interaction Drop failure/blocked-target reason if approved vs success/no request; Gravity/final; **future** feedback; current diagnostics `dropped=false` transient only. |
| 26 | **Rest with zero fatigue:** supported floor; body fatigue==0; Rest requested (with Move None/direction ignored); compare fatigue>0 control. | Locomotion NoMove; Interaction Rest. | No locomotion; Interaction Rest accepted (direction irrelevant). | `rested=false` (no rest success flag) and no rest action cost; passive recovery branch/basal physiology; fatigue remains0; no world mutation; Gravity no fall supported. | Body/world unchanged; fatigue0; energy basal/health/age normal; compare fatigue>0 rest recovery/energy cost case. | Rest requested vs effective/no-op distinction; no Move; Gravity/final; **future** feedback; current `rested=false` transient only and command indicates Rest this tick. |
| 27 | **Tie Locomotion:** supported floor; no Interaction; neural output movement channels have equal positive maxima (e.g., N=E=256) or channel8 None ties/unique max; test separately from action group. | Locomotion ambiguous/tie (conceptual NoMove/abstain per decoder contract); Interaction NoInteraction or independently fixed valid action. | Decoder output Locomotion NoMove/abstain per approved rule; must not choose alternative direction; Interaction group decoded independently. | No physical Move; if independent Interaction valid, it may execute according to its own direction/action; Gravity no fall supported; no Core tie-breaking direction. | Depending Interaction if any; body unchanged by Move; deterministic world/cost; no hidden Wander. | Tie/absence report as requested ambiguity/NoMove vs failed Move; separate Interaction result; **future** contract; current tie → move None and action fallback behavior verified tests. |
| 28 | **Tie Interaction:** supported floor; clear Move direction E (or NoMove variant); action channels tied positive or all nonpositive; movement group independent. | Locomotion Move E (or NoMove); Interaction ambiguous/tie -> NoInteraction/abstain per approved future decoder. | Locomotion decoded independently; Interaction tie must not silently suppress/override locomotion or default to unrelated action except explicit policy; Core validates accepted commands. | If Move E valid, physical Move may execute (current tie action fallback Move but future explicit policy required); no Interaction; or NoMove if variant; Gravity no fall supported. | Body x+1 for Move variant; no interaction world mutation; deterministic tie handling. | Tie Interaction result/no-interaction distinct from failure; no cross-group default Move side effect unless explicit legacy policy; **future** decoder contract; current verified action tie→ActionKind::Move. |
| 29 | **Multiple organisms same tick:** ≥2 organisms ascending slots: conflicting targets/tie resources, Move blocking by earlier move, Interaction first-slot consumes, independent intents, Gravity body ordering/soil stabilization; supported/unsupported mix. | Per-organism valid Locomotion/Interaction intents including some simultaneous depending option; deterministic commands. | All commands validated pre-mutation; Move apply ascending slot; Interaction ascending slot; Gravity y-desc/slot-asc; accepted/rejected per organism. | Per-organism actual Move/Interaction outcomes reflect order/mutations; first Interaction target winner; blocked/order effects; Gravity per order; no cross-slot result leakage. | Final body/world/item/Plant/Soil/inventory/physiology consistent; ownership/global invariants; deterministic ordering. | Per-organism by OrganismId generation: separate Locomotion/Interaction/Gravity results and requested/effective/suppressed; no global summary; **future** feedback contract; existing diagnostics transient. |
| 30 | **Deterministic replay:** multi-tick scripted scenarios covering all above classes (Move success/blocked/None, Interaction Eat/Pickup/Drop/Rest/no-op/tie, independent directions/simultaneous if approved, Gravity/cancellation, multi-organism, death/slot reuse) on repeated runs/restores. | Identical deterministic commands/decisions/feedback sequence per run. | Identical Core Commands/validation outcomes per tick across runs. | Bit-identical Execution Results/ordering/cost/world changes every tick. | Final World/organism/inventory/Plant/position/physiology/hashes/snapshot bytes identical; no RNG/wall-clock/heap/pointer-order. | Identical feedback (requested/effective/result/absence/consumption) every run; no diagnostics/timing/Desktop dependency; includes new independent-intent semantics once approved; **future** replay tests for new contract, current baseline still must pass. |
| 31 | **Snapshot save/restore between ticks:** run into state with nonzero persistent neural/feedback state and pending outcomes, particularly ambiguous cases blocked Move+Interaction success, Move+Gravity cancellation, Eat zero-nutrition/stale, Rest fatigue0; save v3 immediately after tick; restore fresh; continue reference vs restored several ticks. | Restored next-tick Intents/Core Commands identical to continuous reference under approved contract; old Bound controller behavior compatibility per policy. | Same validated commands/order/results as continuous; no reinitialization of pending feedback/state. | Move/Interaction/Gravity outcomes, world/item/Plant/Soil/physiology identical across reference/restored; old saved topology/schema/factory compatibility preserved. | Saved v3 final world/organism/plants/items/controller outputs restored exactly; pending feedback if required must be persisted/restored (or derived per approved contract); hashes/snapshot bytes continuation match; old schema3 empty network restore no migration. | Pending feedback for tick N+1 exactly preserved/consumed per event/level contract; diagnostics excluded/not source; old Bound Controller restored behavior under new decoder policy must be explicit; **future** feedback persistence/v4/compat owner decision. |
| 32 | **Invalid ActionCommand/failed tick (extra):** custom Controller returns invalid ActionKind (e.g.,99) or invalid MoveDir; also missing living decision/invalid presence move validation variant. | Garbage/invalid intent/command not a valid Locomotion/Interaction pair. | No accepted Core command; post-Decide validation fails before Move; no Interaction; Gravity/Physiology not reached if validation error. | Tick returns error; `tick_count_` unchanged; world/physics unchanged by this tick; diagnostics invalid; controller may already have advanced during Decide (caveat). | Simulation state unchanged pre-Decide/world; no movement/Interaction/world mutation; Slot/network controller-side state may reflect attempted decide; no rollback. | No completed-tick feedback event/result for invalid command; distinguish validation error from valid blocked/no-target/no-op; failed tick handling owner contract; **future** feedback/error semantics. |
| 33 | **NoMove + NoInteraction / absence (extra):** supported floor; neural output groups no unique positive/tie appropriate; organism healthy. | Locomotion NoMove; Interaction NoInteraction explicit/absence. | No physical Move command; no Interaction command; valid no-op tick if defaults defined. | No Move/Interaction/Gravity displacement (supported floor); basal physiology/age; no action cost; `ActionCommand{None,Move}` current de facto no-op. | Body/world unchanged; physiology basal/health/age; debug/feedback must distinguish intentional/explicit absence vs network failure/tie if policy requires. | Explicit NoMove/NoInteraction vs tie/invalid/default distinction; current default conflates and `last_intent` Move None/unchanged policy; **future** decoder/absence contract. |

---

## 16. Owner Decision Register

These questions are for the project owner; this document does **not** answer
them, approve an option, or authorize implementation. Each is open until an
explicit owner architecture decision is recorded.

1. **Exclusive or independent Locomotion/Interaction?** Should the network
   choose only one operation per tick (Option A), independent Locomotion and
   Interaction intents (Option B/D), or independent intents with a priority/
   conflict rule (Option C)? How does this reconcile with ADR-04 separation?
2. **Are simultaneous Move + Eat allowed?** May a tick execute both physical
   Move and Eat, in what cases/combinations? (Current Core does not; no decision
   made.)
3. **Are simultaneous Move + Pickup/Drop/Rest allowed?** If yes, under what
   conditions/directions/targets; if no, are they prohibited/suppressed with
   requested-vs-effective reporting or invalid?
4. **Are Locomotion and Interaction directions independent?** Should there be
   separate direction parameters (enabling Move E + Eat/Pickup/Drop W and
   NoMove + directional Interaction), or an explicit shared-direction/
   restricted policy with accepted limitations?
5. **Can Interaction execute with NoMove?** Should NoMove + directional Eat/
   Pickup/Drop and NoMove + Rest be first-class combinations? How is
   `NoMove` distinguished from absent/no-interaction and from blocked Move?
6. **How should independent ties/absence be decoded?** Within Locomotion and
   Interaction groups, what are tie/zero/nonpositive/no-output/invalid rules?
   Should ties abstain/NoMove/NoInteraction, be errors, or follow a declared
   policy? Must a tie in one intent leave the other independent (no default
   Move fallback cross-talk)? Thresholds/channel layout still open.
7. **How should absence of intent be represented?** Is explicit
   NoMove/NoInteraction/no-command a separate semantic/API/encoding state, or
   accepted current `{MoveDir::None, ActionKind::Move}` / default fallback? How
   are first tick/failed binding/dead/organism reset defaults treated?
8. **Should Core accept/validate two independent commands?** Should ActionCommand/
   Controller/interfaces/Core validation change to two independent commands with
   independent accepted/rejected/result status (Option D), or decoder/core
   priority/exclusive semantics? What happens on one invalid and one valid part?
9. **How do Move and Interaction interact when Move changes position?** Confirm
   Interaction target/direction semantics relative to **post-Move body position**
   and current phase order (Move before Interaction). Confirm whether target
   resolution re-runs live after all Move/earlier Interactions, how stale/earlier
   organism effects are handled, and how Move+Gravity cancellation/intermediate
   Interaction behave. Any phase-order change requires separate justification.
10. **How should feedback be split between Locomotion and Interaction?** What
    exact separate dimensions are required for next evaluation: requested
    locomotion/interaction, validated commands, Move/Interaction results,
    Gravity result, final delta/state, suppression/priority, attempt/no-op/
    failure reasons? How are event-vs-level, persistence, snapshot/restore,
    lifecycle clearing, and same-tick restriction handled (per C.2.2)?
11. **Which failure reasons must the network see?** For Move (Soil/Solid vs
    body vs item vs Plant vs bounds vs other), Interaction (no target/stale/
    non-food/non-edible/zero nutrition/energy cap/Plant depleted, Pickup full/
    overload/no item, Drop blocked target/empty, Rest fatigue0), Gravity
    (support vs blocked vs bounds/ineligible), which behavioral categories are
    needed vs unnecessary internal implementation detail?
12. **What Factory ID0 changes are required?** Should ID0 topology/weights/
    output channels be evolved/reweighted/expanded for the chosen contract?
    What neuron/synapse/output-channel counts (within or separately approved
    capacities) and initial behavior are required? No topology/weight/output
    change in C.2.3.
13. **How to preserve Factory ID1?** Must ID1 schema2 78-neuron/0-synapse and
    historical restored controllers remain behaviorally unchanged? Should ID1
    remain a frozen compatibility baseline or be adapted; how are decoder/
    ActionCommand global changes handled for its zero outputs/restored state?
14. **What Snapshot/state-hash changes are required?** Can any chosen
    contract fit existing schema3/14-output/factory kind/controller-v3 format,
    or does it require new output schema/channels/factory identity/network
    topology/persistent feedback fields? Must `state_hash_v3`/known vectors/
    evidence/old snapshot behavior change? Is Snapshot v4 or a versioned
    extension contemplated by owner as a separate checkpoint? (Not approved
    here; no v4 proposal enacted.)
15. **How to handle old Bound Controllers restored from Snapshot v3?** Old
    restored networks keep saved topology/output bytes; changing global decoder/
    ActionCommand/Core semantics can change their behavior. Should legacy
    schema/factory/decoder behavior be preserved (and how/versioned), or is
    explicit baseline behavior change/migration accepted? How are old ID0
    Bound slots vs new Factory ID0 bindings after restore/reset treated?
16. **How does this combine with open ADR-06 airborne/locomotion policy?** Are
    horizontal/lateral Movements allowed while actually falling, suppressed
    only on actual fall, or governed by an explicit airborne policy (C.1
    G1/G2/G3 alternatives)? What are consequences for Move+Interaction order,
    costs/fatigue, collisions, diagnostics, feedback, deterministic replay?
    Gravity remains independent; `supported=0` not fall proof.
17. **Which behavioral scenarios are mandatory for acceptance?** Which subset
    of the §15 matrix and future behavior criteria (Move only, Move+Interaction
    combinations, independent directions, blocked/succeeded/failed/canceled
    cases, Rest/fatigue/cost policy, ties/absence, multi-organism, replay,
    snapshot restore, Viewer/evidence) must be approved before implementation?
    What cost/fatigue/Rest combination semantics apply when Move and
    Interaction coincide?

Additional register questions arising from verified code (also open):

- **Cost/fatigue/Rest policy for simultaneous Move + Interaction:** Should
  both action costs apply, current moved-suppresses-action-cost behavior be
  retained, Rest be allowed/canceled/suppressed with Move, and how are fatigue/
  recovery/energy/health affected? Current Physiology `if moved` branch ignores
  resting recovery; no policy chosen here.
- **Legacy `Organism::intent`/`Sensors.last_intent`/`uniform_attempt_counter`
  semantics:** If independent Locomotion and Interaction intents exist, what
  does persisted `intent` mean (last Move direction? latest locomotion intent?
  no longer sufficient), how should existing sensors/fields report it, and
  should old Snapshot/known behavior stay? No semantic repurposing approved.
- **Viewer/diagnostics presentation:** How should requested/effective/locomo-
  tion/interaction/gravity results be shown for host inspection without
  creating persistent state dependency or Desktop-only behavior? No Desktop/
  Viewer change authorized.

---

## 17. Recommendations for C.2.4, C.2.5, and Later Sequence (Non-Binding)

No next stage is started; recommendations do not approve decisions.

### 17.1 Recommended sequence

1. **Owner review gate on C.2.3:** Resolve the 17+ Owner Decision Register items
   (exclusive vs independent vs priority; simultaneous Move+Eat/Move+Pickup/
   Drop/Rest; direction independence; absence/tie; Core two-command validation;
   post-Move target semantics; feedback split/reasons; factory/schema/snapshot/
   old-controller compatibility; cost/fatigue/Rest; airborne policy; acceptance
   scenarios). Do not proceed to C.2.4/C.2.5 implementation work before this
   gate; no code/decoder changes.
2. **C.2.4 — perception/feedback/persistence contract (design only):** Using
   chosen semantic option, specify deterministic next-tick (previous-completed-
   tick) feedback dimensions for separate Locomotion/Interaction/Gravity/final
   state, requested-vs-effective/suppressed, absence/tie/attempt/failure
   categories, event/level and lifecycle clearing, and sensors vs explicit
   feedback state. Decide whether existing state/sensors suffice or persistent
   feedback fields/encoding are needed; evaluate fixed capacities and Snapshot
   version/hash consequences; no channels/indices selected without owner
   approval. Include independent Interaction direction and NoMove+directional
   behavior if approved. Preserve C.2.1/C.2.2 constraints.
3. **C.2.5 — factory/schema/decoder/version compatibility contract (design
   only):** Based on C.2.3 option and C.2.4 feedback/persistence contract,
   decide Factory ID0 evolution/new factory/legacy split, Factory ID1 frozen
   behavior, output schema/channel count/decoder tie/absence/threshold rules,
   ActionCommand/Controller/Core API changes, Snapshot v3 vs new version/
   extension/hash composition, old Bound Controller restore/versioning policy,
   known vectors/baseline updates, and embedded capacity/budget/validation plan.
   No Snapshot v4/hash/factory/topology changes authorized until owner approves
   that plan.
4. **Implementation planning only after C.2.5 approval:** Build deterministic
   tests from §15 (plus C.2.1/C.2.2 matrices) with explicit Q8.8/command/world/
   feedback oracles, fixed-capacity integer-only Core, no heap/FP/RNG/clock,
   ESP32-C6 measurements before capacity/layout commitment; preserve old
   snapshot compatibility under approved policy; keep diagnostics transient/
   non-hashed; preserve ADR-01 no hidden Core direction/Wander; no simultaneous
   Move+Eat/movement costs/Rest changes without explicit owner decision.

### 17.2 Specific C.2.3→C.2.4 hand-off topics

- Feedback must distinguish **requested Locomotion**, **validated Locomotion
  command**, **Locomotion result** (success/blocked/no-move/not-requested/
  suppression), **requested Interaction**, **validated Interaction command**,
  **Interaction result** (attempt/success/failure/no-op/zero-nutrition/Plant
  fate/Pickup/Drop/Rest/absence/suppression), **Gravity result**, **final
  displacement**, and **current state**. No single `action_success`.
- Move result, Gravity result, final coordinate delta and Interaction result
  remain separate facts; `supported` is not `fell`; supported0 not fall proof;
  no Core alternate direction.
- Failure reason granularity and whether raw target/item/Plant details are
  exposed remain owner/C.2.4 decisions; behaviorally relevant categories
  preferred over internal implementation details; no channels/thresholds here.
- `Organism::intent` currently last Move direction only (not updated by non-
  Move; encoded one-hot `last_intent` sensor); `uniform_attempt_counter` only
  cumulative Eat attempts; both persisted in v3 with existing meanings—any
  independent intent/feedback contract must not silently repurpose them.
- Snapshot v3 has no persistent execution-feedback/interaction-outcome record;
  diagnostics transient/non-hashed. Persistent feedback if required needs
  explicit format/version/hash/lifecycle owner decision; no v4 approved.
- Event-vs-level/consumed-once semantics for feedback and snapshot immediately
  after tick/restore must be specified; no same-tick neural feedback without
  second evaluation/reordering (not authorized).

### 17.3 Specific C.2.3→C.2.5 hand-off topics

- Current output space14 all used (9 locomotion-direction +5 action kind);
  full independent directions/intents likely require new output channels/
  schema/factory/topology or an owner-approved restricted encoding; no
  indices/counts chosen here.
- Factory ID0 (schema3, 94 neurons/50 synapses) and ID1 (schema2, 78/0) remain
  untouched; capacities128/192, 32 controller slots fixed; no automatic
  capacity increase from spare 34 neuron/142 synapses.
- Snapshot v3 controller section fixed4637 bytes/slot/148384 section, factory
  kinds only0/1, schema2/3 only; old Bound controller restore keeps old
  topology/output bytes but global decoder/Core semantic change can alter
  behavior; versioned legacy compatibility policy required before decoder/
  ActionCommand changes.
- State hash covers topology/weights/biases/outputs/bindings; decoder/action
  semantics/factory/output changes affect known vectors/evidence/replay;
  diagnostics must remain excluded.
- Decoder future tie/absence/threshold/NoAction/NoInteraction/direction rules
  are owner decisions; no new indices/thresholds/factory weights selected here.
- Embedded checks: fixed-capacity integer-only hot path, no heap/FP/RNG/clock,
  bounded worst-case decoder/Core validation per active organism; no exact CPU/
  RAM/timing estimates without ESP32-C6 measurements.

---

## 18. Explicit Non-Decisions

This C.2.3 document does not decide or implement:

1. Exclusive vs independent vs priority Locomotion/Interaction architecture
   (Options A–D remain candidates; recommendation is non-binding).
2. Whether simultaneous Move + Eat/Pickup/Drop/Rest is allowed, or priority/
   suppression rules; no new Core mechanics or tick-order change.
3. Whether Locomotion and Interaction directions are independent/shared/absent;
   no exact direction field/channel or ActionDirection type created.
4. Exact decoder channel indices, thresholds, tie/absence/invalid rules,
   `NoMove`/`NoInteraction` representation, or removal of default Move
   fallback; no decoder change.
5. Exact ActionCommand/Controller/Core API changes, two-command validation
   semantics, cost/fatigue/Rest simultaneous policy, target re-resolution
   changes, or moved-suppression behavior changes.
6. New feedback channels/fields/structures/persistence/Snapshot format/state
   hash changes; no use of diagnostics as persistent state; no Snapshot v4.
7. Factory ID0/ID1 changes, new factory identity, output count/schema changes,
   topology/weights/biases/activation changes, or capacity increases.
8. Any change to Gravity, tick order, `supported`, sensors/encoding, Movement/
   Interaction mechanics, action costs/fatigue, or Viewer/Desktop.
9. Hidden Core AI, automatic alternative direction, Wander/fallback, scripted
   behavior, simultaneous Move+Eat approval, or new behavior from Core.
10. Implementation/tests/builds/evidence/additional documents; C.2.4/C.2.5 and
    all later stages are not started.

---

## 19. Verified Sources and Functions

### Primary implementation inspected

- `core/include/neuralworld/controller.h`: `ActionKind` (lines10–15),
  `ActionCommand` (lines20–24), `Controller::decide` interface/no World access.
- `core/include/neuralworld/organism.h`: `MoveDir` definition, `Organism` fields
  `intent`, `uniform_attempt_counter`, `Physiology`; physiology API.
- `core/include/neuralworld/sensors.h`: `Sensors` fields (`terrain`,
  `neighbour_body`, `item_present/is_food/freshness`, `plant_present/edible`,
  `body_x/y`, `supported`, `last_intent`, physiology/carry/age/alive) and
  `gather_sensors` overloads.
- `core/src/sensors.cpp`: `gather_sensors` (direction probes center+2*dir,
  neighbor/item/food/plant/freshness, supported formula three cells below
  `(x..x+2,y+3)` Soil/OOB only).
- `core/src/neural_io.cpp`: `encode_sensors` (schema3 80 channels; reserved39
  forced0); `decode_action` current tie/default/positive-only algorithm (no
  schema/factory parameter).
- `core/src/neural_controller.cpp`: `NeuralController::decide`, `evaluate`,
  bind/clear/rebuild generation behavior, default `ActionCommand{}` returns,
  `state_hash`/v3 hashes.
- `core/src/neural_network.cpp` / `core/include/neuralworld/neural_network.h`:
  `Network::evaluate` one-evaluation-delay integer Q8.8 state, schemas2/3
  output counts14, capacities128/192, `valid_channel`, output channel
  validation, `output_q8_8` persistence, `validate`.
- `core/src/neural_factory.cpp`: Factory ID0 `add_default_three_schema3`
  exact50 synapse specs (movement directions/Eat channel10/blocker weights),
  `build_default_network` schema3 94 neurons; Factory ID1
  `build_default_network_schema2` schema2 78 neurons/0 synapses; build context
  ignored.
- `core/src/simulation.cpp`: `Simulation::move_phase` line1052; Interaction
  block around1601–1885; Food Decay/Flora update; `gravity_phase` line1422;
  `Simulation::tick` line1492; Diagnosis population lines1950–2000;
  `remove_organism`/death drops line867–935; exact phase order/validation.
- `core/src/world.cpp`: `World::can_place_body` line541, `World::move_body`
  line626, `can_place_item`/`place_item`, `is_solid`/`blocks_soil`/`stabilize`,
  item/body placement and stabilization geometry.
- `core/src/organism.cpp`: `advance_physiology` line111–183 (basal/move/action/
  rest costs, fatigue recovery, moved/resting branch precedence, age/health/
  starvation).
- `core/src/simulation.cpp` / `core/include/neuralworld/simulation.h`:
  `ActionExecutionDiagnostics` lines19–30, `GravityExecutionDiagnostics`
  lines31–38, `last_*_diagnostics`, transient/non-serialized/non-hashed.
- `core/src/snapshot.cpp` / `core/include/neuralworld/snapshot.h`: controller
  slot/section sizes4637/148384 lines454–460, factory kind validation
 0/1 (`parse_controller_section_v3` >1 rejection ~4023), network neuron/
  synapse record write/parse, organism intent/uniform counter parse/write
  ~3780–3810, canonical inactive neuron, hash composition/verification, old
  schema3 restore; no diagnostics serialization.
- `core/src/item.cpp`: Food/Material validation (`unit_nutrition>0` for Food,
  freshness range, quantity>0), Eat nutrition formula basis.
- `core/src/simulation_session.cpp`: `create`/`reset`/`clear_state`,
  controller reset, session hashes/factory allowlist.

### Prior architecture/design documents studied (read-only, not modified)

- `docs/analysis/stage06_3_c1_owner_decisions/ARCHITECTURE_DECISIONS.md`
  (ADR-01 Neural Authority, ADR-02 feedback separation, ADR-03 continuous
  exploration, ADR-04 locomotion/interaction separation open, ADR-05 stateful
  neural primary direction, ADR-06 Gravity/airborne open, ADR-07 geometry/no
  hidden AI, ADR-08 embedded constraints, open decisions §12, C.2 questions).
- `docs/analysis/stage06_3_c2_1_recurrent_research/RECURRENT_INITIALIZATION_RESEARCH.md`
  (persistent neural `output_q8_8` representation, zero fixed point, Q8.8
  dynamics, lifecycle/snapshot v3 limits, no topology selected).
- `docs/analysis/stage06_3_c2_2_execution_feedback/EXECUTION_FEEDBACK_RESEARCH.md`
  (verified tick timing/diagnostics limitations, action/Gravity/interaction
  taxonomy, feedback timing A–D, conceptual contract, Snapshot v3 implications,
  embedded costs, test matrix, open decisions/recommendations).
- `docs/analysis/stage06_3_c_neural_locomotion_design/NEURAL_LOCOMOTION_DESIGN.md`
  (current neural locomotion/Eat failure modes, schema/Factory audit, options,
  Snapshot/embedded constraints, future acceptance scenarios).
- `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md` (scope, current path audit,
  Move/Eat semantics question, Snapshot/Factory open questions, implementation
  status baseline).

### Existing tests referenced for verified behavior (read-only)

- `tests/test_neural_io.cpp`: direction/action decoder channel/tie/None/
  default-Move tests, repeatability/nonmutation, action kinds/direction
  independence decode output.
- `tests/test_simulation.cpp`: action/gravity diagnostics, invalid action,
  move blocked/None/non-Move, Eat ground/carried/freshness/energy cap/conflict,
  Pickup/Drop/Rest behavior, Gravity/support/blocked/dead/dying/stabilization.
- `tests/test_simulation_session.cpp`: production path/Factory ID0/ID1,
  B1/B2 exploration/Eat/Plant/Gravity/stale target/snapshot continuation cases.
- `tests/test_carry.cpp`: Pickup/Drop success/failure/capacity/inventory/
  blocked targets/same-tick drop-pickup/conflicts.
- `tests/test_decay_rest.cpp`: Food Decay/Eat freshness timing/Rest fatigue0/
  recovery/blocked Move cost/death inventory.
- `tests/test_plant_eat.cpp`: Plant Eat formula/priority/counter/segment/
  no-food/no-bite/depletion/Flora removal/determinism.
- `tests/test_movement.cpp`: directions/None block/body/soil/bounds/diagonal/
  ordering/validation/diagnostics outcome tests.
- `tests/test_neural_controller.cpp`: recurrent reuse/generation reset/
  determinism/state hash output sensitivity.
- `tests/test_neural_factory.cpp`, snapshot v3 tests
  (`tests/test_snapshot_v3_controller.cpp`, `test_snapshot_v3_hash.cpp`,
  `test_snapshot_v3_behavioral.cpp`, `test_snapshot_v3_plants.cpp`): Factory
  topology/output counts, v3 controller validation/hash/restore old empty
  schema3 compatibility.

### Verification boundary

This phase used read-only source/test/document inspection only. No tests were
added or run, no builds/CMake/compiler were executed, no production/header/
test/Desktop/CMake/Factory/topology/weight/sensor/schema/decoder/ActionCommand/
tick-order/Gravity/Snapshot/hash/evidence files were modified, and no Git
staging/commit/push/history/destructive operations were performed. Only the new
research directory and this single document were created.




