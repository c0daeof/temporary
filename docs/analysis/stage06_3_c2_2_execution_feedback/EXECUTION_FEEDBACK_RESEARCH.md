# Stage 06.3-C.2.2 — Neural Execution Feedback Contract

Status: **DESIGN ONLY / RESEARCH ONLY**. No implementation is authorized.

Baseline verified against branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40`. No production, header, test,
Desktop/Viewer, CMake, Factory ID0/ID1, weight, topology, sensor, schema,
ActionCommand, tick-order, Gravity, Snapshot v3, state-hash, or evidence file
was modified.

Labels used below:

- **Verified:** observed directly in current repository source/tests.
- **Analysis:** consequence derived from verified behavior.
- **Hypothesis / candidate:** an architecture option under consideration.
- **Recommendation:** a non-binding suggestion for later stages.
- **Open / owner decision:** requires explicit approval before implementation.

No exact feedback channel, channel index, sensor schema, output channel,
decoder change, simultaneous Move+Eat, feedback persistence representation,
Snapshot v4, factory identity/version policy, or final timing approach is
selected here.

---

## 1. Executive Summary

1. **The current tick has one neural evaluation per living organism, before all
   execution outcomes.** `Simulation::tick` performs Preflight, Environment
   derivation, Sense, Decide, ActionCommand validation, Move, Interaction, Food
   Decay, Flora Update, Gravity, Physiology, Death Marking, Removal, then
   populates read-only diagnostics and increments `tick_count_`. No Move,
   Interaction, Gravity, or lifecycle outcome from tick N can influence tick
   N's neural decision through the current path. The natural causal boundary is
   therefore **tick N outcomes becoming available for tick N+1's single neural
   evaluation**, if they are carried across the tick boundary or deterministically
   derived.
2. **Current diagnostics are transient host displays, not feedback state.**
   `ActionExecutionDiagnostics` stores the processed command and success flags
   (`moved`, `ate`, `picked`, `dropped`, `rested`).
   `GravityExecutionDiagnostics` stores only `valid` and `fell`. Both are reset
   at tick start, are not serialized and are excluded from state hashes, and
   omit failure causes, attempts, coordinates/deltas, support, and lifecycle
   details. They cannot be the sole record required for deterministic
   continuation across reset, save/restore, or replay.
3. **`moved`, `fell`, `supported`, and final coordinates are independent
   facts.** A successful Move can be followed by a Gravity fall. A Move can
   succeed and Gravity can return the body to its original coordinates, giving
   zero net displacement. A blocked Move can still be followed by a Gravity
   fall. `supported == 0` does **not** prove `fell == true`, and `fell == false`
   does not prove support: `supported` checks whether the three cells
   `(body.x..body.x+2, body.y+3)` are Soil or out of bounds, while Gravity checks
   the complete 3x3 destination footprint for Empty cells, no ground item, no
   Plant overlay, no other body, and bounds.
4. **Interaction booleans hide behavioral distinctions.** `ate == true`
   conflates ground Food, carried Food, Plant bite, zero nutrition, and energy
   cap; `ate == false` conflates no Eat request, no direction/target, non-food,
   non-edible Plant, and stale/conflicting target. Pickup, Drop, and Rest are
   implemented in Core and mapped by the decoder, but built-in Factory ID0
   currently selects none of them with positive action weights; their
   diagnostics are also only success booleans.
5. **Final-state-only feedback is insufficient for causal attribution.**
   Current snapshots preserve World/body positions, items, Plants, organism
   physiology/intent/`uniform_attempt_counter`, inventory, and controller
   neuron outputs. They do not preserve action/Gravity diagnostics or per-tick
   outcome records. Current encoded neural inputs also omit body coordinates,
   position delta, alive/age, action outcome/attempt, and Gravity outcome/reason.
   Final position/support cannot generally distinguish blocked Move vs Move
   None vs non-locomotion, Move canceled by Gravity, Gravity blocked vs
   supported, stale Eat vs no Eat, or zero-nutrition success vs failure.
6. **Feedback must be conceptually separate from neural internal state.** C.2.1
   verified that active Hidden/Output `output_q8_8` can hold serialized
   recurrent neural state. Execution feedback is an observation about Core
   action/physics outcomes; storing it in neuron outputs would mix layers, lose
   causal clarity, and expose it to evaluation overwrites and Q8.8 clipping.
   Diagnostics likewise cannot carry it across snapshots. A future approved
   architecture may derive feedback from persistent Core state, store a
   separate persistent feedback record, or use another explicitly justified
   contract; no choice is made here.
7. **Snapshot v3 is not changed and cannot losslessly carry new feedback
   history.** Existing v3 can continue behavior driven by saved final state and
   restored controller `output_q8_8` recurrence. Outcomes that cannot be
   reconstructed from final state and are needed by tick N+1 require persistent
   serialized feedback; adding a separate record changes fixed section
   layout/format and likely needs Snapshot v4 or an explicitly versioned
   extension plus state-hash inclusion. No such change is approved here.
8. **A previous-completed-tick, one-evaluation contract is the primary
   candidate to evaluate (non-binding recommendation).** It matches the existing
   pipeline, keeps action and Gravity results independent, and does not need a
   second evaluation. Same-tick feedback would require adding an evaluation or
   changing phase order and is not naturally supported. Event (consumed once)
   versus level (retained until replaced) semantics remains an owner decision.

---

## 2. Verified Current Tick Pipeline

### 2.1 Exact phase sequence

Verified primarily in `core/src/simulation.cpp`, `Simulation::tick` starting at
line 1492, with helper symbols in `core/src/world.cpp`, `core/src/organism.cpp`,
`core/src/sensors.cpp`, and `core/src/neural_controller.cpp`.

| Step | Verified behavior and relevant facts | Source reference |
|---|---|---|
| Initialization | Every `action_diagnostics_` and `gravity_diagnostics_` slot is reset at tick start. Invalid/uninitialized world is rejected before other work. | `core/src/simulation.cpp:1492-1501` |
| Preflight | Read-only validation of item ownership/global inventory consistency, all Active organism slots (id slot/generation, valid physiology, valid 3x3 body), and Plant registry/overlay consistency. Dead-at-start organisms are validated but excluded from Sense/Decide. | `core/src/simulation.cpp:1504-1547`; `validate_plants` |
| Environment derivation | `const Environment current_environment = environment()` is computed after preflight/Plant validation and before Sense. It is not stored as mutable Environment state; it is passed to Flora Update later. | `core/src/simulation.cpp` (`environment()`, `update_flora(current_environment)`); `docs/architecture/SIMULATION.md` |
| Sense | For each Active living organism in ascending slot order: `gather_sensors(*this, organism, sensors[i], tuning_)`. It reads pre-mutation World/Plant/Organism into `Sensors`; it does not encode neural inputs yet. | `core/src/simulation.cpp:1551-1565`; `core/src/sensors.cpp`; `core/include/neuralworld/sensors.h` |
| Decide | For each Active living organism in ascending slot order: `commands[i] = controller.decide(sensors[i], slot.organism)` and `present[i] = 1`. All living decisions are collected before any world mutation. Controller has read-only sensor/organism access, no World/Simulation access; it may update its own persistent neural state during `decide`. | `core/src/simulation.cpp:1567-1575`; `core/include/neuralworld/controller.h`; `core/src/neural_controller.cpp` (`NeuralController::decide`, `evaluate`) |
| ActionCommand validation | For each living present organism, validates `valid_action_kind(commands[i].action)` and `direction_vector(commands[i].move, dx, dy)` before Move. Failure returns error from `tick`; no world mutation has yet occurred from this tick, but controller state may already have changed during Decide and there is no rollback. `tick_count_` is not incremented on failure. | `core/src/simulation.cpp` (validation loop) |
| Move | `move_phase` has a complete validation pass then an apply pass in ascending organism-slot order. Only `ActionKind::Move` updates `organism.intent` and attempts translation. `MoveDir::None` sets intent None and does not attempt geometry. Non-Move commands skip movement. For non-None Move, candidate is `(body.x+dx, body.y+dy, 3, 3)`; `World::can_place_body(candidate, self)` validates full destination; `World::move_body` updates position and calls `World::stabilize()`. Blocked geometry is a normal no-op, no error, `moved=0`. | `core/src/simulation.cpp:1052-1184` (`move_phase`); `core/src/world.cpp:541-649` (`can_place_body`, `move_body`, `stabilize`) |
| Interaction | Active living organisms ascending slot. `Rest` sets `rested` iff `fatigue > 0`. `Eat/Pickup/Drop` use `commands[i].move` as a direction operand (`has_direction = move != None`), not as locomotion. `Eat` ground Food priority then carried Food fallback, then Plant if no Food consumed and direction valid; `Pickup` ground item to inventory; `Drop` first valid inventory slot to ground target. Earlier slots mutate world/inventory before later slots resolve. Deferred item removals and one `World::stabilize()` if ground occupancy changed. | `core/src/simulation.cpp` Interaction block (around line 1603); `core/src/world.cpp` item/body APIs |
| Food Decay | Exactly one deterministic `decay_items()` step after interactions: ground Food in ascending world item slot order, then carried Food in ascending Active organism slot/inventory order. `freshness = max(0, freshness - decay_per_tick)`; Material untouched; already consumed/removed items skipped. Eat in this tick uses pre-decay freshness for the consumed bite; remaining item decays afterward. | `core/src/simulation.cpp` (`decay_items`, tick Food Decay block); `tests/test_decay_rest.cpp` |
| Flora Update | `update_flora(current_environment)`: removes zero-tissue non-Root segments, clears Plants lacking root or stem, updates age/growth/regeneration, updates registry/overlay, runs `stabilize()` if occupancy changed. Plant depleted by Eat is trimmed/removed here, not immediately during Interaction; Soil support can change before Gravity. | `core/src/simulation.cpp` (`update_flora`); `tests/test_plant_eat.cpp`; `tests/test_simulation.cpp` (`gravity_falls_after_plant_segment_disappears`) |
| Gravity | `gravity_phase()` after Flora Update/stabilization, before Physiology. Builds fixed stack entries for Active living organisms with valid 3x3 bodies; sorts by pre-phase `body.y` descending then persistent slot ascending (insertion sort, no heap); for each rechecks current eligibility/body and tests `Body{x, y+1, 3, 3}` via `World::can_place_body(..., self)`. On success `World::move_body` moves exactly one cell down and runs `stabilize()` (soil may fall and affect later entries). Dead-at-start skipped. Dead-at-start body remains active in World until Removal and can block living bodies. Gravity does not alter energy, fatigue, intent, ActionCommand, or ActionExecutionDiagnostics. | `core/src/simulation.cpp:1422-1490`; `docs/architecture/SIMULATION.md`; `tests/test_simulation.cpp` gravity tests |
| Physiology | Ascending Active living slots: `advance_physiology(phys, tuning_, action_cost, carried_mass, moved[i] != 0, rested[i] != 0)`. Always basal cost; movement cost only if moved; interaction/rest action cost only if successful (`ate/picked/dropped/rested`) when not moved; fatigue increase if moved, rest recovery if rested, else passive recovery; age increment; starvation damage/regeneration; sets `alive=false` if health reaches 0. | `core/src/simulation.cpp` Physiology block; `core/src/organism.cpp:111-183` (`advance_physiology`) |
| Death marking | Active organisms with `!phys.alive` only have `organism.intent = MoveDir::None`; no removal yet. | `core/src/simulation.cpp` Death marking block |
| Removal | Ascending Active slots with `!phys.alive`: `remove_organism(id)` removes body without intermediate stabilize, returns carried items to deterministic ground drop cells (old footprint row-major, then surrounding ring N,NE,E,SE,S,SW,W,NW; items with no placeable cell are lost), clears inventory, stabilizes once, and frees organism slot. Dead-at-start also removed here. No rollback for earlier mutations. | `core/src/simulation.cpp:867-935` (`remove_organism`, `find_death_drop_cell`) |
| Diagnostics | After Removal, for each Active living organism with `present[i]==1`, populates `ActionExecutionDiagnostics` (`valid=true`, `command=commands[i]`, flags `moved/ate/picked/dropped/rested`). `GravityExecutionDiagnostics` was already populated during Gravity for processed living organisms. Both are fixed non-serialized diagnostic arrays, excluded from state hash. | `core/src/simulation.cpp:1950-2000` |
| Tick counter | On success, `tick_count_` increments with saturation at `UINT64_MAX`. Failed ticks do not increment. | `core/src/simulation.cpp:1971-1974`; `docs/architecture/SIMULATION.md` |

### 2.2 Differences/nuances versus the expected sequence

The phase order matches the expected
`Preflight → Environment/Sense → Decide → Validate ActionCommand → Move →
Interaction → Food Decay → Flora Update → Gravity → Physiology → Death Marking →
Removal → Diagnostics → tick_count++`. Important implementation nuances:

- Environment is derived once after preflight/Plant validation and before Sense,
  then held for Flora Update; there is no stored Environment mutation phase.
- Interaction performs deferred item removal/stabilization before Food Decay.
- Flora Update stabilization happens before Gravity; Gravity calls
  `stabilize()` after each successful fall.
- Diagnostics are cleared at tick start, not only at end of success.
- Controller state can advance during Decide even if a later validation error
  fails the tick; a failed tick does not roll back controller state and does not
  increment `tick_count_`.
- Action diagnostics are populated only for surviving living organisms after
  Removal; Gravity diagnostics are populated during Gravity and can remain
  transiently queryable for an organism that died later in Physiology and was
  removed in the same tick (`gravity_organism_dying_in_physiology_can_fall_before_removal`).
- `Organism::intent` is updated only by Move phase for `ActionKind::Move` (set
  to command.move, including `None`); Eat/Pickup/Drop/Rest do not update it.
  `last_intent` sensor therefore reflects last Move intent, not last command.

### 2.3 When feedback from tick N can first be observed

Current path has exactly one `controller.decide` call per living organism per
tick, before Move. `Controller` has no post-execution callback/evaluation hook.

| Tick N outcome | Known after which phase? | Earliest current neural observation | Analysis / caveat |
|---|---|---|---|
| Decoded Neural Intent / ActionCommand | Decide (pre-execution) | Same tick is already the command being processed | Not an execution outcome; raw command itself is not retained across ticks except partial `intent`, or transient diagnostic `command` |
| Command validation / invalid rejection | ActionCommand validation after Decide | No completed tick feedback for invalid command | Tick returns error before Move; world unchanged by command validation, controller may already have changed state; failed tick not a normal outcome event |
| Move result (`moved` true/false/blocked/None/non-Move) | Move phase | Tick N+1 Decide if carried/approved as feedback | Final state may not distinguish blocked/None/non-Move; Move can later be offset by Gravity |
| Interaction result (Eat/Pickup/Drop/Rest success/attempt) | Interaction phase | Tick N+1 Decide if captured/encoded or derivable | Later Decay/Flora/Physiology can change target/resource/energy; `ate` diagnostic lacks target/attempt/cause |
| Food Decay result | After Interaction, before Flora | Tick N+1 Decide (often derived from remaining Food) | Remaining food freshness is persisted in world/items; no explicit decay event; consumed items already absent |
| Flora Update result (Plant trim/removal/growth, Soil stabilization) | After Food Decay, before Gravity | Tick N+1 Decide (often derived from final Plant/Soil state) | Can remove depleted Plant or change support before Gravity; transient action diagnostic does not include later Flora outcome |
| Gravity result (`fell` and why/why not) | Gravity phase | Tick N+1 Decide if captured/encoded; current `supported`/position only partial state | `supported` is derived below-row condition, not history/reason; `fell=false` not proof of support; Gravity runs before Physiology/death |
| Final position/delta | After Gravity for survivors | Tick N+1 Decide if prior position/outcome represented | Current Sensors has body_x/y but encoder does not send them; final position cannot distinguish Move+Gravity cancellation/blocked/non-Move |
| Physiology/energy/fatigue/health/death | Physiology after Gravity | Tick N+1 Decide only if organism survives; dead/removed has no next evaluation | Final energy/fatigue conflate basal, move, action, rest, starvation/regeneration; no per-phase cause record |
| Death marking / Removal | After Physiology | No next evaluation for dead/removed organism | Gravity may already have run while alive; carried items dropped to ground in Removal; feedback cannot leak to new generation |
| Host diagnostics read | Action diagnostics after Removal; Gravity during Gravity | Read-only host query after `tick`; not persistent/network input | Cleared next tick and not serialized/hashed; not a state carrier |

**Conclusion:** action result, Gravity result, final position delta, and
interaction success/failure from tick N are all produced after tick N's neural
evaluation. They can only be observed by tick N+1's evaluation if the
architecture supplies them across the tick boundary (persistent state/derived
state/inputs); current diagnostics cannot be the only storage. Same-tick
observation would require a second evaluation or moving/restructuring the
pipeline.

---

## 3. Existing Diagnostics and Limitations

### 3.1 `ActionExecutionDiagnostics` (verified)

Declaration (`core/include/neuralworld/simulation.h:19-30`):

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
```

Verified population/behavior (`core/src/simulation.cpp:1492-1501`, `1950-2000`):

- All action diagnostic slots are cleared at the start of every `tick`.
- Populated after Removal only for Active, living organisms with `present[i] ==
  1` (i.e., living at Sense/Decide and surviving through Physiology).
- `command` is the exact processed `ActionCommand` for that tick.
- `moved` is `move_phase`'s moved flag (`ActionKind::Move` only, non-None,
  placeable destination).
- `ate`, `picked`, `dropped` are Interaction success markers.
- `rested` is true only for Rest with `fatigue > 0`.
- `last_action_diagnostics(id)` checks id slot/generation against stored
  diagnostic organism; invalid/stale/not-participating ids return invalid.
- Dead-at-start organisms do not get an action diagnostic. Organisms dying in
  Physiology and removed before diagnostics population also do not get one.
- Invalid command in tick validation returns an error before Move and leaves
  diagnostics invalid for that tick.

Limitations:

- No attempt flag: `ate=false`/`picked=false`/`dropped=false`/`rested=false`
  conflate "action was requested and failed/no-op" with "a different action or
  no interaction was requested." Only transient `command.action` can currently
  tell the action kind for surviving organisms this tick; no last-action-kind
  state exists in Organism/snapshot/sensors.
- No failure/reason classification: blocked Move details (Soil, body, item,
  Plant, bounds, earlier body move, stabilization), Pickup failure (no
  direction, no ground item, full, contains, overload), Drop failure (empty,
  Soil, body, item, Plant, bounds, first-inventory-slot placement failure),
  Rest fatigue0, Eat stale/non-food/non-edible are all collapsed.
- No Move vs interaction vs Gravity separation beyond separate flags; no
  coordinates/delta, support, or Gravity information.
- No target category/id/value/quantity, nutrition delta, energy cap outcome,
  inventory change, Plant bite/segment/depletion/regrowth, or lifecycle result.
- No cross-tick persistence, no serialization in Snapshot v3, no inclusion in
  `Simulation::state_hash()`/session hashes; reset at next tick; cannot supply
  deterministic continuation.
- Action diagnostics are host-facing read-only last-tick data, not an action
  result state record.

### 3.2 `GravityExecutionDiagnostics` (verified)

Declaration (`core/include/neuralworld/simulation.h:31-38`):

```cpp
struct GravityExecutionDiagnostics {
    bool valid = false;
    bool fell = false;
};
```

Verified (`core/src/simulation.cpp:1422-1490`, `1989-2000`; tests):

- Cleared at tick start.
- Set during Gravity for every organism processed by Gravity (Active, living,
  valid 3x3 body): `valid=true`, `fell` whether `World::move_body` moved it one
  cell down.
- Dead-at-start skipped and no valid Gravity diagnostic.
- An organism alive at Gravity start that dies in Physiology can have
  `valid=true, fell=true/false` transiently on its old id even after Removal;
  `gravity_organism_dying_in_physiology_can_fall_before_removal` verifies this.
  Removal does not immediately clear the transient diagnostic array; next tick
  starts clear.
- Independent from ActionExecutionDiagnostics:
  `gravity_does_not_override_action_diagnostics` verifies a blocked Move
  (`action.moved=false`) plus Gravity fall (`gravity.fell=true`) remain separate.
- Not serialized, not hashed; not persistent.

Limitations:

- Only `fell`; no reason (Soil/support, other body, item, Plant overlay, world
  bounds, dead-at-start/other ineligibility), no `supported` snapshot value, no
  before/after coordinates/delta, no ordering/other-organism context.
- `fell=false` is not proof of `supported=true`; `supported=0` is not proof of
  free fall.
- Does not report Gravity block/no-fall for dead-at-start (invalid) or future
  next evaluation of removed organisms; cannot be used as persistent feedback.

### 3.3 Current sensors and neural encoding gaps (verified)

`Sensors` (`core/include/neuralworld/sensors.h`) has directional terrain/OOB/
Soil, neighbor body, ground item present/food/freshness, Plant present/edible,
`body_x`, `body_y`, `supported`, `last_intent`, energy/health/fatigue/max/
carried mass/max carry/carried items/age/alive.

`encode_sensors` (`core/src/neural_io.cpp`) encodes only:

- 0..7 OOB (`terrain == -1`), 8..15 Soil (`terrain == 1`), 16..23 neighbor body;
- 24 supported (one Q8.8 value when `supported != 0`);
- 25..33 one-hot `last_intent` (`None`, N..NW; invalid default maps None);
- 34..38 energy/health/fatigue/carried mass/carried count ratios;
- 39 forced 0;
- 40..47 item_present; 48..55 item_is_food; 56..63 item_freshness;
- 64..71 plant_present; 72..79 plant_edible.

The network therefore currently does **not** receive encoded body position,
previous body position/position delta, age, alive, successful/attempted action
outcome, action failure reason, Gravity outcome/reason, target identity/counter,
or completed-tick lifecycle/death state. Some of those fields exist in `Sensors`
(e.g., body_x/body_y, alive, age) but are dropped at encode time. Derived-state-
only feedback through current neural inputs is therefore very limited even
beyond final-state causality limits.

### 3.4 Existing persistent fields that can be mistaken for feedback

- `Organism::intent` (MoveDir): persisted in Snapshot v3; set only by Move phase
  for ActionKind::Move, including None; not updated by Eat/Pickup/Drop/Rest.
  It is last processed Move intent, not full prior ActionCommand/result.
- `Organism::uniform_attempt_counter`: persisted in v3; incremented on every Eat
  command attempt regardless success/failure (including no target/zero-bite),
  independent of other actions; used for deterministic Plant segment selection.
  It is not a general outcome or per-tick success indicator.
- Physiology (`energy`, `health`, `fatigue`, `age_ticks`, `alive`): persisted;
  final state reflects cumulative basal/action/move/starvation/regeneration and
  does not attribute causes. `alive=false` organisms are removed in same tick
  after death marking.
- Inventory/carried items/World/Plant state: persisted; shows effects, but
  cannot reconstruct attempts/stale interactions/causes when effects are
  ambiguous or offset.
- Controller neurons `output_q8_8`: persisted via Snapshot v3 controller
  records; are neural state, not Core execution feedback.

---

## 4. Movement Feedback Taxonomy

Terminology verified in `core/include/neuralworld/controller.h` and
`core/src/neural_io.cpp`: `ActionCommand` has independent `move` (`MoveDir`) and
`action` (`ActionKind`) fields. `decode_action` selects `move` from channels
0..8 and `action` from channels 9..13 (strict positive unique maximum; default
`ActionCommand` remains `ActionKind::Move`, `MoveDir::None` if no action channel
wins). In Core Move phase, physical translation occurs only when
`command.action == ActionKind::Move`; for Eat/Pickup/Drop/Rest, `command.move`
is a direction operand for Interaction. This is existing composition semantics;
simultaneous physical Move + Eat is not executed or approved.

### 4.1 Event taxonomy

| Event | Known facts | Not known / ambiguity | Behaviorally visible to next evaluation? | Action vs Physics |
|---|---|---|---|---|
| Neural Intent requests Move with direction | Command `action=Move`, non-None valid `move`; command validation passes; Move phase sets `organism.intent = move`; candidate translation attempted; if `can_place_body` true then `move_body` updates position one cell and `moved=1`; if false `moved=0`; Move energy/fatigue/carry cost only if moved; later Gravity may move body independently. | Blocked geometry reason (Soil/body/item/Plant/bounds), occupancy/stabilization affected by earlier organisms, whether later Gravity offset the Move, net displacement vs initial position. | **Yes conceptually** for success/blocked/None distinction if represented; current diagnostics transient only; final state alone insufficient. | Action execution result (Move); later Gravity is separate physics. |
| Neural Intent requests Move with None | Command `action=Move`, `move=None`; Move phase sets `organism.intent=None`; no geometry call, `moved=0`; no movement cost/fatigue; later Gravity independent. | A single `moved=false` does not say whether blocked, None, or non-Move; `command` diagnostic only transient for survivor. | **Yes conceptually** if feedback includes action/command attempt distinction. | Action command/locomotion intent no-op, not blocked physics. |
| Core rejects invalid command | Invalid ActionKind or MoveDir validation failure after Decide; `tick` returns error before Move; `tick_count_` unchanged; no world mutation from this tick; action diagnostics remain invalid for that tick. Controller may have advanced neural state already during Decide; no rollback. | Not a normal completed action outcome; no result/feedback event for invalid tick; failed tick may have controller-state side effect. | **No completed feedback**; should be handled as validation error/failed tick, not as blocked/no-op outcome. | Validation/error/lifecycle; not execution. |
| Core accepts command but movement blocked by geometry | Valid Move direction; `organism.intent` updated to requested direction; `World::can_place_body` false (Soil cell, ground item, Plant overlay, another active body overlap, or destination out of bounds); `moved=0`; no Move displacement/cost; Gravity later independent. | Exact blocker/reason; whether blocker moved/stabilized earlier same tick; whether attempted Move direction matters to future state; current `ActionExecutionDiagnostics.command` only transient. | **Yes** blocked vs succeeded vs None/non-Move; cause granularity owner decision. Do not let Core choose an alternative direction. | Action execution outcome (failed/no displacement). |
| Movement succeeds | Valid non-None Move destination placeable; `World::move_body` shifts body `(dx,dy)` and stabilizes vacated/occupied Soil; `moved=1`; organism intent updated; Move energy/fatigue/carry costs applied in Physiology; later Gravity independently tests downward candidate. | Final position delta attribution between Move and Gravity; Gravity no-fall reason; whether another later same-tick action changed availability/support. | **Yes** action success; needs distinct Gravity/final dimensions. | Action result; Gravity/Physics separate. |
| Movement succeeds but Gravity later moves organism | Move succeeds (`moved=1`, body moves by `(dx,dy)`), then Gravity candidate `(body.x, body.y+1)` placeable; Gravity moves body one cell down (`fell=1`); both costs: Move applies energy/fatigue, Gravity adds no energy/fatigue cost. | From final state alone, causal attribution of x/y change between Move and Gravity; reason for Gravity eligibility/blocking; need separate outcomes. | **Yes conceptually** both action success and Gravity displacement; current diagnostics separate transient flags; persistent contract requires independent dimensions. | Action succeeded + physics Gravity moved; distinct outcomes. |
| Movement succeeds but Gravity returns organism to original coordinates | Example: body at `(x,y)`, Move N succeeds to `(x,y-1)` (placeable), Gravity then falls S one cell to `(x,y)` (placeable in vacated/original footprint); `moved=1`, `fell=1`, final position equals pre-tick position. | Final state alone looks like no movement; no causal record after diagnostics cleared; support/blocked/non-locomotion ambiguous. | **Yes** if separate Move result, Gravity result, and final delta retained; final-state-only cannot. | Action success + physics fall with net cancellation; distinct facts. |
| No movement occurs because command is not locomotion command | `action` is Eat/Pickup/Drop/Rest; `move_phase` skips all of them (`moved=0`, `organism.intent` unchanged); `command.move` is direction operand for Interaction (or None; carried Food Eat works without direction); Interaction may mutate world/inventory or Rest; Gravity still independent after. | Previous action kind not persisted in Organism/sensors (`last_intent` only last Move); diagnostic `command.action` transient; `moved=false` alone looks like blocked/None. | **Yes conceptually** separate non-locomotion command from failed Move; action result/Eat/Pickup/Drop/Rest separate. | Action selection vs locomotion; not failed Move; Gravity separate. |

### 4.2 Movement conclusions

- A single `moved` flag or final coordinate delta is insufficient. The contract
  must conceptually distinguish requested Move direction, validated command,
  whether Move executed/blocked/None/non-Move, and separately Gravity outcome
  and final displacement.
- A failed route does not authorize Core to select another direction or emit
  Wander; Core only validates/rejects/executes physics, network decides next.
- `Core rejects invalid command` is a failed tick/error path, not a normal
  "blocked Move" feedback event; failed tick has no completed deterministic
  feedback contract.
- Current `ActionExecutionDiagnostics` supplies some transient facts for living
  survivors (`command`, `moved`), but not reason, coordinates/delta, support,
  Gravity cause, or persistence.

---

## 5. Gravity Feedback Taxonomy

### 5.1 Verified Gravity mechanics

- `gravity_phase()` runs after Interaction/Food Decay/Flora Update, before
  Physiology/Death/Removal.
- Eligibility at phase start: Active living organism with valid 3x3 body.
  Dead-at-start is skipped; dead-at-start body remains in World until Removal
  and occupies space during this Gravity pass (existing test
  `gravity_dead_at_start_is_skipped`).
- Order: fixed stack entries sorted by pre-phase `body.y` descending, then
  persistent slot ascending; insertion sort, no heap. Process entries in that
  order; each uses current occupancy and `World::can_place_body` against current
  Soil/item/Plant/body state; a successful `World::move_body` moves one cell
  down and calls `stabilize()`, possibly moving Soil that affects later entries.
- Blocking geometry for `Body{x, y+1, 3, 3}`: world bounds, any Soil cell in
  destination 3x3, any ground item, any Plant overlay, overlap with any other
  Active body (including another dead-at-start body still not removed).
- Gravity does not alter energy, fatigue, intent, ActionCommand,
  ActionExecutionDiagnostics, inventory, food freshness, or Plant state directly
  (only body position and Soil stabilization).
- At most one cell down per tick.

### 5.2 Event taxonomy

| Event | Verified known facts | Not known / ambiguity | Network relevance / better represented? | Action vs Physics |
|---|---|---|---|---|
| Gravity moves organism downward | Eligible at Gravity; candidate placeable; `move_body` succeeded; y+1; Gravity diag valid/fell=true; body position final. May occur after Move success/blocked, Eat removing an obstacle, Plant removal/Soil stabilization, etc. | Whether preceding Move occurred; net final delta attribution; why no blocks; order interactions with other bodies; support at gravity start. | Yes as independent physics result; final state alone cannot explain movement; separate from Move result. | Physics result independent of action result. |
| Gravity does not move because Soil supports it | `supported` checks three cells below body `(x..x+2,y+3)` are Soil/OOB via `is_solid`; if all true, destination bottom row blocks `can_place_body`; gravity diag fell=false; no movement. | Exact support configuration/reason not stored; `fell=false` does not itself prove support; other Soil cells/obstacles may independently block; final state/sensors next tick can derive support but not historical cause. | Yes: no fall/current support; `supported` current sensor can cover part of state; no-fall result separate from support0 blocker. | Physics outcome; current state support sensor derived separately. |
| Gravity does not move because another physical obstacle blocks destination | Destination 3x3 contains another body, ground item, Plant overlay, or Soil; `can_place_body` false; `fell=false`; `supported` can be 0 when blocker in support/destination is not Soil/OOB (`supported` ignores bodies/items/Plants). | Which obstacle/type/cell blocked; whether obstacle appeared same tick (Move/Interaction/Flora); `fell=false` + `supported=0` does not reveal reason. | Yes: `supported=0` must not imply fall; no-fall due obstacle vs support; expose current physical state/sensors and/or conceptual gravity result/reason if needed. | Physics outcome; can be affected by prior Interaction/Flora/stabilization. |
| Gravity does not move because destination out of bounds | Destination body footprint exceeds world bounds (e.g., bottom rows); `can_place_body` false; no fall. `is_solid` treats OOB as solid for `supported`, so `supported` may be 1 at bottom rows even though no Soil; gravity diag fell=false. | Whether no-fall due bounds vs Soil/body/item/Plant; bounds not separately encoded. | Yes if reason needed; at minimum distinguish actual fell false and current physical context; don't infer support from fell false. | Physics outcome with geometry bounds. |
| Organism not eligible at Gravity phase start | Slot not Active, or physiology `!alive` at start (dead-at-start). Not included in Gravity entries; no Gravity movement; no valid gravity diagnostic. Dead-at-start body can still block living organisms until Removal. | No next neural evaluation for dead organism; why organism dead (starvation/damage/lifecycle) not Gravity. | Lifecycle eligibility, not a Gravity result; no persistent feedback to dead organism; neighbor feedback must not absorb dead result. | Lifecycle/eligibility boundary. |
| Organism marked dead during current tick | Death marking occurs after Physiology, which is after Gravity. An organism alive at Gravity start was eligible/processed and may have fallen before dying in Physiology (existing test `gravity_organism_dying_in_physiology_can_fall_before_removal`); later Death marking sets intent None and Removal frees body. Gravity diagnostic can transiently remain valid for old id; no next evaluation for dead/removed. | Cannot treat death as Gravity ineligibility in same tick; no persistent feedback to removed old id; removal drops item state after Gravity. | Lifecycle result + transient Gravity participation; dead organism receives no next neural feedback; must not leak to new generation. | Both action/physics happened before lifecycle death/removal; feedback not delivered to dead. |
| Organism removed during current tick | Removal after Physiology/Death marking: removes body, returns carried items to deterministic ground drop cells, removes inventory, stabilizes, frees slot; old OrganismId stale for future. Gravity occurred earlier if alive at Gravity start; dead-at-start skipped Gravity then removed. | No persistent outcome record for removed organism; gravity diagnostic transient only; old slot/new generation must not receive old feedback. | Lifecycle/removal result; slot reuse reset required; no future neural evaluation for removed organism. | Lifecycle/physics separation; Gravity not rerun after death/removal. |

### 5.3 `supported == 0` versus Gravity not moving

Verified formulas and implications:

- `World::is_solid(x,y)` returns true for Soil or out-of-bounds, false for
  `CellType::Empty` (and is called only on cell type `Soil`/OOB? `is_solid`
  returns `cells[idx] == CellType::Soil`; item/Plant/body do not make is_solid
  true).
- `gather_sensors` sets `supported = below_left && below_mid && below_right`
  where each is `world.is_solid(body.x+c, body.y+3)`, c=0,1,2.
- `gravity_phase` tests `can_place_body(Body{body.x, body.y+1, 3, 3}, self)`,
  which requires all 9 destination cells: in bounds, `CellType::Empty` (not
  Soil), no ground item, overlay sentinel empty (no Plant), no overlapping
  active body.
- Thus `supported == 1` implies the three bottom-row cells of the candidate are
  Soil/OOB, so `can_place_body` fails and no fall occurs (for that body at that
  moment). `supported == 0` may still have no fall if body/item/Plant/Soil in
  other destination cells or bounds blocks; verified setup test
  `b2_4_supported_zero_vs_gravity_obstacle_difference` demonstrates
  `supported=0` with `fell=true` in one world and `supported=0` with `fell=false`
  when a Material item blocks the destination.
- `fell=false` does not identify support vs obstacle/bounds/dead ineligibility.
- `supported` is a current derived sensor, not a Gravity result; final position
  plus support cannot prove whether Gravity was allowed/blocked earlier once
  same-tick obstacles/stabilization have changed.

---

## 6. Interaction Feedback Taxonomy

### 6.1 Verified Eat execution and timing

- Interaction runs after Move for all living organisms in ascending slot order;
  all command decisions were collected before Move. Move phase skips non-Move
  actions, so an organism selecting Eat does not move itself in that tick, but
  other organisms may have moved before Interaction, affecting bodies/targets.
- Direction for Eat: `has_direction = command.move != MoveDir::None`; probe
  center is `(body.x+1, body.y+1)`, target `(body.x+1+2*dx, body.y+1+2*dy)`.
  `move` is an interaction direction operand, not locomotion.
- Ground Food priority: if `has_direction` and `world.item_at(tx,ty,item)` finds
  ground item (`World::item_at` iterates item slots ascending, skips carried,
  returns active ground item at exact coordinates), target is used only if
  category Food and quantity > 0 (`is_food`). Non-food ground item is ignored
  and `item_target` invalid.
- Carried Food fallback: if no valid ground Food target, scans `organism.inventory`
  slots in order for first `is_food(item)` AND `world.item_is_carried(id)`;
  works even when `!has_direction` (MoveDir::None). Ground Food has priority
  over carried.
- Food consumption: `nutrition = unit_nutrition * freshness / 1000` using
  pre-decay freshness (integer division); adds to energy capped at
  `phys.max_energy`; decrements quantity by 1; if quantity 0, removes from
  inventory if carried and defers world item removal (ground removal sets
  `ground_occupancy_changed`), else updates item value. `consumed=true` iff item
  target valid and Food; `ate=true` if consumed.
- Plant fallback: only if `!consumed` and `has_direction` and target in bounds;
  looks up Plant overlay cell; gathers non-Root segments with
  `remaining_tissue_milli > 0` and `min(plant.biomass, tissue) > 0`; selects
  index `(counter_before + organism.id.slot) % edible_count`; re-resolves overlay
  `flora_ref`, mutates Plant biomass/segment tissue by `bite =
  min(kPlantBiteBiomassMilli, available)`, adds energy by
  `milli_mul_div(bite, species.nutrition_per_1000_biomass_milli, 1000)` capped;
  sets `consumed=true`/`ate=true` if valid. If no edible Plant segment, no
  mutation/ate.
- Regardless of outcome, `organism.uniform_attempt_counter = counter_before + 1U`
  and Eat exits; no Move occurred; `intent` unchanged. Physiology later charges
  Eat action cost only if `ate != 0` and `moved == 0`; basal always; health/
  fatigue/age updated per physiology.
- Food Decay later decays remaining Food (consumed item already removed/
  decremented skipped as appropriate); Flora Update later removes zero-tissue
  non-Root segments/rootless-or-stemless Plants, applies environment-driven
  regrowth/growth, updates overlays, stabilizes Soil if occupancy changed; then
  Gravity may move body.
- Food item validation (`core/src/item.cpp`): Food requires `unit_nutrition > 0`
  and quantity > 0; freshness may be 0..kMilliPerUnit (1000); so zero nutrition
  can result from freshness 0 or integer truncation of
  `unit_nutrition*freshness/1000` to 0, or energy delta can be 0 due to energy
  cap.

### 6.2 Interaction event taxonomy

| Event | Known facts | Not known / ambiguity | Behaviorally useful vs unnecessary detail | Timing/causality |
|---|---|---|---|---|
| Eat succeeds on ground Food | If direction and ground Food at target, Food prioritized; nutrition added (capped), quantity--/removed, `ate=true`, counter increments; `ground_occupancy_changed` if removed (deferred removal + later stabilize); Eat cost if survivor not moved. | Target id/type (ground vs carried), quantity/nutrition/energy delta, exact item state vs other actions; diagnostic only `ate`+command transient. | Ground Food vs carried/Plant may be useful for behavior/learning; at minimum consumption success distinct from no-op. Whether to expose exact target/id is owner detail decision. | Interaction phase; later Decay/Flora/Gravity can alter final state. |
| Eat succeeds on carried Food | No valid ground Food at target; finds first carried Food inventory slot (even if no direction); consumes/decrements/removes; inventory remove for zero quantity; `ate=true`; counter++; World ground occupancy not changed for carried; energy/Eat cost as above. | Diagnostics has no carried/ground marker or target id; current neural inputs have no carried-food content channel; final inventory/count/mass ratios may show effect but not cause. | Distinguish carried consumption from ground/Plant/no Eat; exact Food identity needed only if owner deems behaviorally important; avoid internal details unnecessary for behavior. | Interaction phase; decay applies to carried remaining Food later in Food Decay; physiology costs carried mass. |
| Eat succeeds on Plant | No Food consumed; has direction; Plant at probe has edible non-root tissue; deterministic segment index based on counter+slot; bite reduces biomass and tissue, energy added per species formula capped; `ate=true`; counter++; Physiology Eat cost if survivor. | Diagnostic has only `ate=true`; no Plant id, segment, bite, nutrition, or later removal/regrowth; final Plant may be removed/regrown by Flora Update in same tick. | Need distinguish Plant consumption and later final Plant state from Food Eat; amount/granularity can be abstract behavior classes; don't expose internal species/segment implementation unless needed. | Interaction success; Flora Update follows before Gravity and may change Plant/Soil; need define if feedback reports interaction result or completed final state/both. |
| Eat command has no target | `consumed=false`, `ate=false`; counter increments; no item/Plant/world mutation from Eat; no Eat action cost; no Move; later normal Decay/Flora/Gravity/Physiology basal; diagnostic `ate=false` for survivor command Eat. | `ate=false` indistinguishable from Eat not requested, stale target, non-food/non-edible, zero-bite no Plant; no failure reason/attempt flag persisted. | Must distinguish attempted Eat failure vs Eat not requested if feedback should guide behavior; current state/energy/items may be identical to no action except counter (which also increments for attempts). | Interaction phase; attempt vs success distinct concept; no target resolution retry/Core direction selection. |
| Target became stale because another organism consumed it first | All decisions before mutations; Interaction ascending slots. Earlier organism may consume/decrement/remove ground Food/Plant tissue; later re-resolves at its turn. If zero quantity/removed/no edible tissue, later `ate=false` (unless carried Food/Plant fallback); if quantity remains >0/edible tissue remains, later may still succeed. Both sensed original target before mutation. Per-organism counters increment separately. | No stale/conflict marker; later `ate=false` ambiguous with never target; if earlier moved/changed body, target coordinates may differ from Sense; per-organism attribution only via processing order/commands. | Useful to distinguish attempted stale failure vs success and ensure per-organism result; may not need expose internal item consumption by other organism, just behaviorally relevant failure/attempt. | Order across organisms; target resolution in Interaction after all Move; feedback must be per-slot actual result, not global/initial sensor. |
| Target exists but consumption produces zero nutrition | Food valid but freshness0 or nutrition formula truncates to0; or Plant bite nutrition formula yields0; energy can also remain unchanged because already at max. Quantity still decremented/removed/Plant tissue reduced; `consumed=true` -> `ate=true`; counter++; Eat action cost charged if survivor (ate true); basal physiology still changes energy/health. | `ate=true` does not convey nutrition/energy delta; final item removal/tissue change normally reveals consumption but energy unchanged might be mistaken for no-op; final state alone cannot reveal nutrition amount or cap. | Distinguish consumption success from energy gain; zero-nutrition consumption is real behaviorally distinct from failure (target transformed) and from positive nutrition (may matter for survival). Exact value maybe future sensor/goal decision, not necessarily raw internal item fields. | Interaction consumes with pre-decay freshness; Food Decay later modifies remainder; Flora regrowth may alter Plant; action cost charged by `ate`; outcome spans phases. |
| Plant is depleted and removed during Flora Update | Interaction Eat reduces tissue/biomass possibly to 0 (sets `ate=true`); later `update_flora` removes non-Root zero-tissue segments, clears plant if no root/stem, removes overlay; if occupancy changed calls `stabilize()`; then Gravity may fall using changed Soil/occupancy. | Action diagnostic only interaction `ate=true`; no record of whether removal happened later in Flora, whether regrowth occurred, Soil/overlay stabilized; final absence can result from Eat or earlier state; transient `ate` lost on restore. | Need separate interaction consumption result from completed-tick Plant/Soil final outcome; removing exact internal segment details likely unnecessary; lifecycle/resource outcome and final physical context useful. | Interaction vs later Flora Update vs Gravity: distinct phase timing; contract must specify whether reports result at interaction or completed tick and whether both represented. |
| Eat is not requested | `command.action != Eat`; no Eat target resolution/counter increment; action could Move/Pickup/Drop/Rest; diagnostics different flag/command; no Eat action cost. | No persistent "last action not Eat" beyond transient command; `last_intent` may look None or prior Move while action was other; final state may match failed Eat/no-op. | Needed to distinguish no Eat attempt from attempted failed Eat; action kind/attempt component of feedback contract. | Action selection difference; no Eat event. |

### 6.3 Interaction contract conclusions

- Interaction success (`ate`/`picked`/`dropped`/`rested`) is not identical to
  action attempted or action kind; no-attempt vs attempt-failure vs success
  should be conceptually separable if behavior depends on it.
- Eat itself spans phases: interaction bite/consumption, then Food Decay of
  remainder, Flora Update removal/regrowth/Soil stabilization, then Gravity.
  A contract must define what is reported at interaction result vs final state
  rather than collapsing all into `ate`.
- Senior/internal disposal: raw item ids/species segment indices may be
  unnecessary implementation detail; behaviorally meaningful categories
  (succeeded/failed/no-target/stale/zero-nutrition/Plant consumed/removal) and
  final physical state should be evaluated by owner/C.2.4; no channels chosen
  here.
- Multi-organism ordering and stale resolution make per-organism actual result
  essential; first organism wins target/resource and diagnostics/sensors at
  Tick N+1 must not imply second organism succeeded just because both sensed
  target at Decision.

---

## 7. Pickup/Drop/Rest Audit

### 7.1 Production decoder and Core support (verified)

- `ActionKind` includes `Move=0`, `Eat=1`, `Pickup=2`, `Drop=3`, `Rest=4`
  (`core/include/neuralworld/controller.h:10-15`).
- `decode_action` (`core/src/neural_io.cpp`) maps output channels 9..13 to
  `ActionKind(channel - 9)` if that channel is the strict positive unique
  maximum among action channels; channels 11/12/13 correspond to Pickup/Drop/
  Rest. If no unique positive action channel, default command action is Move.
- `Simulation::tick` validation accepts all five ActionKinds; `move_phase` skips
  all non-Move; Interaction implements Pickup/Drop/Rest; Physiology applies
  respective costs/recovery.
- Current Factory ID0 (`core/src/neural_factory.cpp`) includes synapses to
  output action channel 10 (Eat) and movement channels 0..8; it has no positive
  action weights wired to Pickup/Drop/Rest channels 11..13. Thus Core/decoder
  support these actions and explicit `Controller` implementations/tests can
  command them, but built-in default neural behavior does not currently select
  them. No wiring/factory change is made in this phase.

### 7.2 Pickup audit

- **Request:** `ActionKind::Pickup`; requires `has_direction` true; no Move phase
  translation; target probe cell `(body.x+1+2*dx, body.y+1+2*dy)` using body
  position after all Move-phase moves (this organism itself did not move).
- **Success:** ground active non-carried item at target; inventory not full and
  does not already contain target; item total mass valid; load/capacity check
  passes (`item_mass <= base_carry_mass` and `current_mass <= base_carry_mass -
  item_mass`); inventory add succeeds; `World::set_item_carried` succeeds;
  `picked=1`; ground occupancy changed → Interaction-level `stabilize()`;
  Physiology charges pickup action cost when moved==0. Item retains id/value/
  quantity, now carried; item_at ground no longer finds it; future Drop/Eat/
  decay/carry costs affected.
- **No-op/failure:** no direction; no ground item at probe (including item
  carried already or target moved/removed by earlier organism); inventory full
  or already contains item; item mass invalid/overflow (via item_total_mass) or
  would exceed capacity; normal no-op paths continue without `picked` or pickup
  action cost. Unexpected inconsistent state (e.g., inventory add/world carried
  failure) can return errors; preflight invariants prevent normal occurrence.
- **Neural/feedback relevance:** state changes inventory/carry mass and ground
  item presence; action diagnostics `picked` boolean plus transient command,
  no failure reason/item id/capacity detail. A future general feedback contract
  should conceptually distinguish Pickup attempt/success/failure and carried vs
  ground changes if Pickup becomes network-selectable; exact failure detail
  exposure (full vs overload vs no target) is owner/C.2.4 decision. Avoid
  exposing internal inventory implementation beyond behaviorally useful
  categories.

### 7.3 Drop audit

- **Request:** `ActionKind::Drop`; requires `has_direction`; no Move translation;
  chooses first valid inventory slot in fixed order (does not try later slots if
  first chosen item cannot be placed at target).
- **Success:** target probe cell passes `World::can_place_item` (inside bounds,
  `CellType::Empty` i.e. not Soil, no active body at cell, no ground item, no
  Plant overlay); `World::place_item` sets item carried=false and x/y target;
  inventory remove succeeds; `dropped=1`; ground occupancy changed → Interaction
  `stabilize()`; Physiology charges drop action cost when moved==0. Item
  id/value/quantity preserved; may be picked up by a later organism in same
  tick (existing tests `drop_then_pickup_in_same_tick_decays_once`, conflict
  tests); may block later body/Gravity/Soil stabilization.
- **No-op/failure:** no direction; empty inventory; target out of bounds, Soil,
  body, ground item, Plant overlay; placement fails for first inventory slot
  (retains carried item, does not attempt later slots); no `dropped`, no drop
  action cost; state changes only from other simultaneous phases/organisms.
- **Feedback relevance:** `dropped` boolean/command transient only; no item
  identity/first-slot/target/failure reason; final state shows ground item
  possibly altered later by other organisms/decay/gravity. Future contract
  should conceptually distinguish Drop attempt/success/failure if Drop is
  network-selectable; exact failure-cause granularity owner decision; no
  channel/behavior changes here.

### 7.4 Rest audit

- **Request:** `ActionKind::Rest`; direction is not consulted; no Move
  translation; no world/inventory mutation; no position change.
- **Outcome:** Interaction sets `rested=1` iff `organism.phys.fatigue > 0`; if
  fatigue==0 `rested=0` (no rest action cost/recovery action branch). Physiology
  always runs basal/health/age; if `moved==0` and `rested==1`, charges
  `rest_energy_cost_per_tick` and applies `rest_recovery_per_tick` fatigue
  reduction instead of passive recovery; if `rested==0` (fatigue0 Rest or
  non-Rest), passive recovery branch runs. Existing tests verify fatigue
  recovery and energy costs, fatigue0 no-op without action cost, replacement of
  passive recovery, and no move costs.
- **Feedback relevance:** diagnostics only `rested` boolean/command transient;
  final physiology shows fatigue/energy but conflates basal/passive/rest and
  Rest vs other non-move actions; future general contract if Rest is
  network-selectable should distinguish Rest attempted/effective (fatigue>0) vs
  no-op (fatigue0) vs other actions. Exact representation/sensors owner
  decision; Core/decoder support exists, Factory ID0 does not select Rest.

### 7.5 Should Pickup/Drop/Rest be in a future general feedback contract?

Analysis: They are already implemented Core actions and decoder-mappable; if
future factory/network can select them, a general action feedback contract
should at least conceptually account for their outcomes and distinguish
non-Move actions, attempt vs success/failure/no-op, and final resource/
physiology state. Details likely needed only where behaviorally useful:
success/failure/attempt, action kind, whether world/inventory/body changed,
perhaps generic reason class (no target/overloaded/blocked/no direction) rather
than low-level ids/slots. No final inclusion decision, channel, schema, or
implementation is made in C.2.2; this is an open design question for later
stages. No missing behavior is implemented.

---

## 8. Feedback Timing Alternatives

Conceptual comparison only; no timing approach is selected.

| Criterion | A. Previous-tick feedback | B. Same-tick feedback | C. Split feedback | D. Derived-state-only |
|---|---|---|---|---|
| Definition | Tick N evaluates using feedback produced by N-1; outcomes from N become available only at N+1 neural evaluation. | Outcome from some phase in N is fed back during N; requires additional evaluation or reordered Decide. | One evaluation per tick; action and Gravity outcomes stored as persistent feedback state; next evaluation consumes previous completed tick's feedback. | No explicit outcome record; network observes current position/support/physiology/environmental sensors only. |
| Temporal clarity | High: one evaluation per tick; complete-tick boundary; no same-tick outcome available during decision. | Low under current pipeline: Decide precedes all mutation; feeding outcome back requires second evaluation or moving Decide after outcomes. | High: one evaluation; explicit action/physics dimensions; previous completed tick boundary. | Simple current snapshot but no causal history; outcome timing lost. |
| Causal correctness | Good for action vs Gravity if both dimensions captured separately across tick boundary. Must distinguish interaction at phase vs later Flora/Decay/Gravity final state. | Circularity/extra state transition risk: first decision already executed/collecting command; a second evaluation cannot change already executed tick N command without restructuring; two neural state updates per tick otherwise. | Good if action and Gravity result stored separately; preserves blocked vs Move+Gravity cancellation and attempt vs success; matches single-evaluation pipeline. | Weak: final state cannot reconstruct action attempted/succeeded vs no-op if net effect same, blocker reason, Gravity cause, Move+Gravity cancellation, stale Eat, zero-nutrition vs failure, Rest no-op, etc. |
| Implementation complexity | Moderate-high: explicit capture/storage/transition across ticks, lifecycle clearing, hashing/snapshot/input contract; no second evaluation or tick-order change. | High/prohibited: requires second neural evaluation or moving Decide after phases, changing tick semantics/cost/determinism/tests; no current hook after Interaction/Gravity. | Moderate-high: explicit separate outcome state/records and input contract if needed; no second evaluation; more dimensions to define than derived-only. | Lowest new Core feedback cost, but current encoder drops body coords/delta/outcomes; may need sensor/schema changes and still cannot meet all causal needs. |
| Determinism | High if fixed slot/phase ordering, integer flags/values, lifecycle reset, persistence/hash when not derivable. | Deterministic only with substantial redefinition; second evaluation/failed-tick ordering/state transitions must be specified; alters baseline expectations. | High with explicit action/Gravity split, fixed ordering, persistence/hashing; follows existing phase order. | High for existing state/derived sensors; adding encoded coordinates/fields needs schema/snapshot compatibility decision; limited semantics may cause hidden assumptions. |
| Persistent-state requirements | Needed for non-derivable prior outcomes; otherwise only existing saved state/neural state. | Next-tick/restore needs persistent state anyway; same-tick transient diagnostics cannot guarantee restore; plus evaluation count/semantics changes. | Needed for split outcomes not reconstructible from final state; can keep neural recurrent state separate in existing `output_q8_8`. | No explicit feedback record required if strictly derived; neural state still separately persisted; history/delta would require persistence or neural recurrence. |
| Snapshot/hash consequences | Any non-derivable new feedback record requires new snapshot format/version (v3 fixed layouts lack field) and state-hash inclusion; controller neural state remains existing v3. | Tick/evaluation/staging semantic change plus likely new state/hash/snapshot impacts; breaks old deterministic behavior assumptions unless explicit owner-approved redesign. | Same as A: new persistent record likely v4/extension + hash inclusion if needed; derived subset can remain v3-based but limited. | Underlying v3 state already serialized/hashed; diagnostic feedback excluded; adding new sensor inputs/schema channels may change network/schema/snapshot compatibility; no new feedback field for pure derived values. |
| Distinguish blocked Move vs successful Move+Gravity | Yes if action result and Gravity result stored separately, plus optional final delta; not via final position alone. | Possible only with second post-Gravity evaluation; not current. | Yes explicitly separates action outcome and physics outcome; can capture final delta separately. | No when final coordinate/status coincides or net delta zero; support0/fellfalse ambiguous; current sensors don't encode coordinates/delta. |
| Distinguish attempted Eat vs no Eat | Yes if prior command/action kind/attempt status is retained across tick; needs action dimension, not just neural state/current sensors. | Only with second evaluation or action history; interaction occurs after Decide; no current hook. | Yes with explicit command/action kind/attempt vs outcome dimensions; zero-nutrition and energy cap separately represented if needed. | Generally no: no action kind/attempt in persistent state/sensors; `uniform_attempt_counter` only counts Eat attempts cumulatively and lacks success/other actions; final state identical for no target/failure/no Eat. |

### 8.1 Timing analysis specifics

- **Single evaluation constraint:** `Simulation::tick` calls `controller.decide`
  once per living organism before Move. There is no post-Interaction or
  post-Gravity evaluation request in `Controller`. Feeding current-tick outcome
  into current-tick decision requires at least a second evaluation or phase
  reordering, neither present nor authorized.
- **Completed-tick boundary:** For next-tick feedback, a coherent observation
  point is after all phases/Removal (for surviving organisms), but a contract
  must still define whether it reports interaction success at Interaction time
  and/or later final Plant/Soil/energy state. For example, Eat may succeed in
  Interaction, then Food Decay changes remaining food freshness, Flora Update
  removes/regrows Plant and stabilizes Soil, and Gravity moves body. Treating
  `ate=true` as entire completed-tick outcome collapses these phases.
- **Final-state-only ambiguity examples:** blocked Move followed by Gravity fall
  vs successful diagonal/vertical Move followed by Gravity offset; Move N
  followed by Gravity S returning original coordinates; supported0 with
  obstacle blocking Gravity vs supported0 with free fall; Eat no target vs Eat
  zero nutrition energy cap vs Eat not requested; Rest at fatigue0 vs other
  non-Move action; Pickup/Drop failure vs never requested.
- **Temporal data needed for delta:** final body position alone does not give
  displacement without a stored prior position or separate movement/Gravity
  results. Current snapshot persists final World/body but not previous position
  history for comparison at next evaluation; `Sensors` carries body_x/y at
  Sense but `encode_sensors` does not expose them to network and would only
  provide current, not previous.
- **Diagnostics cannot enable previous-tick feedback:** they are cleared every
  tick, absent after restore, incomplete (no reasons/deltas/attempts), and
  specifically excluded from persistent state/hash. They may mirror same facts
  for Viewer/debugging only.
- **Recommendation (non-binding):** evaluate A/C-style previous-completed-tick
  feedback with action and Gravity outcomes independent as the primary causal
  architecture; derived-state-only (D) may be a lower-cost alternative only for
  behaviorally sufficient subset, accepting its ambiguity; same-tick (B) is
  inconsistent with current single evaluation/pipeline and would be a major
  redesign not authorized. No final approach/representation is selected.

---

## 9. Feedback versus Neural Internal State

### 9.1 Verified C.2.1 separation context

- Persistent neural state currently can reside in active Hidden/Output
  `Neuron::output_q8_8` Q8.8 fields; `Network::evaluate` reads previous non-Input
  source outputs and writes all next active Hidden/Output outputs. Controller
  state hashes include all neuron `output_q8_8`; Snapshot v3 controller records
  serialize/restore them. Factory ID0 currently has no Hidden/recurrent
  topology, but the representation exists.
- Feedback is a **Core observation about previous action/physics result**, not
  a neuron activation. It may need distinctions (attempt, blocked/soil/body,
  Move vs Gravity, stale/interaction, zero nutrition, lifecycle) that neural
  Q8.8 output values do not naturally encode/validate.
- `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` are transient
  read-only diagnostic structures in `Simulation`, reset each tick, not
  serialized and not in hashes. They are not persistent state.
- `Sensors`/`encode_sensors` are current-state/environment observations derived
  on next Sense; existing 80 inputs encode only a subset (no body coords/delta,
  alive/age, outcome/attempt/reason) and update before next Decide.

### 9.2 Where feedback should live — candidate options

No option selected:

1. **Direct neural inputs derived from persistent Core state.**
   - Concept: Core stores previous completed-tick execution outcome (or stores
     enough prior command/phase facts) in deterministic persistent state; next
     tick's Sense/encode exposes those outcomes as neural inputs (conceptually;
     no channels/indices selected).
   - Pros: retains Core as source of truth; preserves action vs Gravity
     dimensions; network treats feedback like other observations; keeps neural
     recurrent state separate in existing outputs.
   - Cons: persistent feedback record/format/hash/version decisions; must
     handle event/level/lifecycle/snapshot; input/schema contract C.2.4; if
     derived from final state only, causal ambiguity remains.
2. **Persistent Core feedback state encoded into existing or future inputs.**
   - Concept: explicit separate persistent feedback record (Simulation/
     Organism/controller-owned, tied to OrganismId generation and clearing
     rules), encoded into existing or future sensor/input contract on next
     tick.
   - Pros: can preserve all approved causal dimensions (attempt/success/reason/
     action vs Gravity/final delta); supports deterministic restoration;
     decouples from neural state.
   - Cons: new state likely Snapshot v4/extension and state-hash coverage; fixed
     memory/RAM/snapshot size/complexity; need lifecycle/event-vs-level
     contract; can't use existing v3 fixed format without version decision; no
     fields created now.
3. **Another explicitly justified architecture.**
   - Concept: e.g., a defined deterministic derivation algorithm combining
     saved state, prior action intent/history/neural memory under an approved
     contract, or a specific feedback phase/input contract that preserves
     action/Gravity distinction without hidden Core direction selection.
   - Requirements: deterministic, serialized/hashed if stateful, fixed-capacity/
     integer/no heap/RNG/clock, causal correctness or explicitly accepted
     limitations, tests across restore/replay, no diagnostics-only persistence,
     no Core alternative direction/exploration decision.
   - Any such option is owner-reviewed; not selected here.

### 9.3 Can existing `output_q8_8` preserve neural state while feedback is separate?

- **Representation feasibility (verified):** Yes, physically Snapshot v3
  already serializes/restores/hashes active Hidden/Output `output_q8_8`
  values; a future approved neural recurrent design can use those existing
  fields for neural state while a separate feedback representation (or derived
  inputs) supplies execution observations to next evaluation. No conflict in
  format for pure existing neural outputs within schema 3/capacities/factory
  identity, subject to factory/topology/initialization owner policy from C.2.1/
  C.2.2.
- **Do not co-opt output_q8_8 as authoritative feedback:** conceptually
  inappropriate; evaluation overwrites them; Q8.8 clipping/quantization loses
  causal bitfields; no independent validation/lifecycle/type for action vs
  Gravity/attempt/reason; snapshot would preserve only numeric neural dynamics,
  not a feedback contract; could mask/lose information and conflate layers.
  C.2.2 does not approve or design such encoding.
- **Do not repurpose `uniform_attempt_counter` / `intent` as general feedback:**
  existing semantics persisted in v3 and old snapshot/hash expectations; counter
  counts only Eat attempts, intent only last Move direction and is not updated
  by non-Move; changing semantics would be behavior/format/compatibility
  decision, cannot represent action result/Gravity.
- **Diagnostics cannot substitute:** no persistence/hash/serialization,
  incomplete fields, cleared at tick start; they may mirror feedback for
  Viewer but only persisted/derived state can support deterministic restore/
  replay.
- **Environment/sensors cannot automatically replace feedback:** they describe
  present conditions, not why action/Gravity outcome happened; derived-state-
  only is a candidate with explicit causal limitations, not equivalent to
  causal feedback.

---

## 10. Conceptual Feedback Information Contract

The following table is a semantic contract only. It does not define storage
layout, exact numeric channels, channel indices, or sensor schema, and does not
select persistence representation.

| Dimension | Required meaning | Source of truth | When known | Event-like or state-like | Persist until next evaluation? | Already in current neural sensors? | Needed to distinguish behaviorally meaningful outcomes? |
|---|---|---|---|---|---|---|---|
| Requested action | What network asked for: ActionCommand action kind + move direction (and distinction that move is locomotion only for ActionKind::Move; direction operand for Eat/Pickup/Drop) | Controller decision output (`ActionCommand`) at Decide | At Decide before validation/Move | Event-like per tick | Yes if next evaluation needs prior attempt/action kind; current `Organism::intent` only last Move direction, no action kind | Partially: `last_intent` one-hot reflects `Organism::intent`, updated only Move; not action kind or full request | Yes: distinguish Move vs non-Move/None/Eat attempt; interpret result; avoid treating direction operand as movement request |
| Validated command | What Core accepted for execution after validation (valid action kind/direction; command passed to execution) | ActionCommand validation in `Simulation::tick` / processed `commands[i]` | After validation before first world mutation | Event-like per tick | Yes if contract distinguishes accepted command/request vs execute; diagnostics transient only | No explicit validated command/action kind input; `intent` only Move side effect | Yes: invalid/rejected command failed tick vs valid blocked/no-op; command truth for interpreting result |
| Action execution | Whether requested action executed successfully (Move moved/blocked/None/non-locomotion; Eat/Pickup/Drop/Rest success/attempt/no-op/failure class; optional behaviorally relevant reason) | Move phase/Interaction output markers and logic; world/inventory/Plant/physiology effects; diagnostics booleans are transient summary | Move result during Move; Interaction result during Interaction; later phases can change final effects | Event-like outcome per tick; may be state-like if level retained | If next evaluation needs success/failure/attempt beyond derivable final state, yes; separate from Gravity | No: no encoded action result/attempt/failure reason; `ate` only transient diagnostic; `uniform_attempt_counter` only cumulative Eat attempts | Yes: blocked vs succeeded Move; Move None/non-Move; stagnation/failure; zero-nutrition vs no-op; Rest no-op; Pickup/Drop result |
| Movement result | Whether coordinates changed specifically due to Move; matched to requested direction/blocked status; distinct from Gravity and final net delta | `move_phase` `moved[i]`/body before-after Move; `ActionExecutionDiagnostics.moved` transient | Move phase | Event-like | If next evaluation needs Move result separate from final position/Gravity; yes if ambiguity matters | No (body coordinates not encoded; no previous/delta; `last_intent` not result) | Yes: causal attribution; blocked vs Move None/non-Move; successful Move later canceled by Gravity |
| Gravity result | Whether coordinates changed due specifically to Gravity; eligible/fell vs no-fall and optionally behaviorally relevant blocking/support class; independent from action command/result | `gravity_phase` `fell`; Gravity diagnostics transient; `can_place_body` geometry; `supported` derived sensor is not result | Gravity phase after Flora Update | Event-like physics outcome per tick | Yes if next evaluation needs Gravity result/reason; final support/position partial underdetermined | No Gravity result/reason input; `supported` input24 only current support condition; not `fell` | Yes: distinguish Gravity fall vs blocked/supported/fellfalse; Move vs Gravity; supported0 not fall proof; future airborne/physics semantics |
| Final displacement | Actual net coordinate delta over completed tick (Move + Gravity; for surviving organisms; removal/death lifecycle separate) | Compare body coordinates before tick vs after Gravity/final World state; not currently captured as feedback field/delta | After Gravity; final for survivors; removed dead have no final active body | State-like relative state (needs pre-tick position or per-phase deltas) | If next evaluation needs net delta, requires persistent previous position/delta or approved derivation; final position alone gives absolute not delta | No: `Sensors.body_x/y` exist at Sense but encoder drops them; no previous position/delta/channel | Yes: behavioral feedback and validation; distinguish blocked/no movement vs Move+Gravity cancellation; net delta zero is not no action |
| Interaction result | Eat/Pickup/Drop/Rest attempt/success/failure/no-op; behaviorally relevant target category/outcome (ground/carried/plant/zero nutrition/energy cap, Rest fatigue>0/0, Pickup/Drop success/failure, target stale) as approved; avoid necessarily exposing internal ids/segments if not behaviorally needed | Interaction phase consumed/picked/dropped/rested markers and World/Inventory/Plant/physiology mutations; diagnostics transient booleans; command action+direction | Interaction phase; some final effects later changed by Food Decay/Flora Update/Gravity/Physiology | Event-like outcome + state-like effects | Yes if next evaluation needs attempt/success/cause beyond final state; target stale/zero nutrition etc not reconstructible generally | No action outcome/attempt/target category; `Sensors` has current items/food/freshness/plants/energy ratios but no history/attempt; no carried-food content channel | Yes: attempted Eat vs no Eat; ground/carried/plant consumption vs no target/stale/zero-nutrition; Pickup/Drop failure vs success; Rest effective vs no-op; later Flora removal distinguishable |
| Lifecycle result | Whether organism remained alive/active/removal/died; generation/slot identity validity across tick; no next neural evaluation for dead/removed | Organism physiology alive, Death Marking/Removal, Active slot state/OrganismId generation | Death known after Physiology; removal after Death marking; survivors resolved at end tick | Event-like lifecycle event + state-like alive/Active | For surviving next evaluation, validity/active context; dead/removed no next evaluation, pending feedback must be cleared/invalidation; no leak across slots | No alive/age input (Sensors fields exist but encoder drops alive/age); neural evaluation only for living so current active context implicit; no death outcome record | Yes: lifecycle correctness, snapshot/lifecycle/slot reuse tests; no feedback for removed old organism; distinguish survived vs died/removed where behavior uses it |
| Current physical state | Current support and relevant physical context for next decision (position, supported, nearby obstacles/items/plants, physiology ratios, carried context) | `World`, `Plant`, `Organism`, `Sensors`/`encode_sensors` at next Sense; `supported` derived from Soil/OOB three-cell row | Derived/recomputed at next tick Sense from saved final state; available before next Decide | State-like | Derived from authoritative saved state; not a separate historical feedback record; if new fields needed for current state, schema/input contract decision | Partially: terrain/OOB/Soil, neighbor body, supported, last intent, ratios, item present/food/freshness, plant present/edible; no body coords/alive/age/carried food content/current action | Yes as current context, but cannot substitute for action/Gravity cause/attempt/delta; must not infer support from fellfalse or fall from supported0 |

### 10.1 Contract distinctions to preserve

1. **Action result vs Gravity result vs final displacement vs current state**
   are independent dimensions; do not collapse into `moved`/`fell` alone or net
   position alone.
2. **Request/attempt vs validated/accepted vs execution success/failure/no-op**
   are distinct; no-action requested must be distinguishable from attempted
   no-op/failure where behavior depends on it.
3. **No-Move command vs blocked Move** must be distinguishable at least by
   action kind/attempt; a non-locomotion command's direction operand is not a
   Move attempt and `organism.intent` is not updated by it.
4. **Interaction dimensions vs later phases:** Eat success at Interaction can
   be followed by Decay of remainder, Flora depletion/regrowth/Soil
   stabilization, and Gravity; temporal contract should state whether
   interaction result, final state/physical changes, or both are reported.
5. **Zero-effect vs consumed-zero-nutrition vs failure vs no-action:** final
   energy/item state alone can be ambiguous due zero nutrition/energy cap/no
   target/stale; target/world/Plant/inventory changes and action attempt help.
6. **Gravity support vs Gravity no-fall:** `supported` sensor is not `fell`;
   blocked reason/obstacle context vs Soil/OOB support must not be conflated.
7. **Lifecycle identity:** tie feedback to OrganismId `(slot,generation)`;
   creation/reset/rebind/new generation default invalidation; dead/removed
   feedback cannot leak to reused slot/living organism.
8. **No Core AI/direction selection:** feedback reports outcome and physical
   context; network chooses next ActionCommand; Core does not choose alternate
   direction/Wander; simultaneous Move+Eat is not approved.
9. **No exact channel/schema/field decisions here:** semantic dimensions above
   are not channel indices or storage layout; owner decisions later determine
   representation, persistence, event/level, reason granularity, and version.

---

## 11. Lifecycle and Deterministic Semantics

### 11.1 Deterministic ordering across organisms and phases (verified)

Fixed loops/orders current:

- Preflight/validation/Sense/Decide ascending Active organism slot.
- Move validation and apply ascending Active slot; earlier movement/Soil
  stabilization affects later movement geometry.
- Interaction ascending Active slot; earlier interaction mutates world/
  inventory/Plant; later sees changed state and may drop/pickup/consume
  remaining quantity/tissue; first valid actor wins target/cell; deferred item
  removals and one stabilize after if ground occupancy changed.
- Food Decay: ground Food ascending world item slot; carried Food ascending
  Active organism slot then inventory order.
- Flora Update ascending Plant slot; may remove/regrow Plant; stabilization if
  occupancy changed.
- Gravity entries sorted by pre-phase `body.y` descending, tie persistent
  organism slot ascending; each processed in current occupancy after prior
  movement/Soil stabilization; max one cell.
- Physiology/Death Marking/Removal ascending Active slot; removal returns
  carried items deterministically (footprint row-major, ring N..NW), one
  stabilize; free slot.
- Diagnostics action population ascending slot after Removal; Gravity
  diagnostics populated during Gravity for processed organisms.

Consequences for feedback implementation/later design:

- Feedback must be per-organism identity `(slot,generation)` or per-controller
  network slot tied to organism, with deterministic ascending/fixed ordering; no
  globals/unordered containers/pointer-order; no cross-organism bleeding.
- Multiple organisms in one tick may have different actual outcomes despite
  seeing same pre-mutation target at Sense (stale target conflict, moved body
  occupying destination, Soil stabilization, Gravity ordering). Contract must
  assign each organism its actual outcome; cannot derive all from one early
  sensor snapshot.
- Capture/update order must be explicit relative to phases; if stored as one
  record per organism, updates at end of tick or appropriate phases must not
  alter current tick's decisions (single evaluation precedes execution).
- Death/removal within tick: dead-at-start skipped for Gravity/movement;
  alive-at-Gravity dying in Physiology may Complete Gravity fall and then be
  removed; no next neural evaluation for dead; old ID stale; feedback pending
  for removed/dead must not be applied to new organism/slot/generation or
  surviving neighbor.

### 11.2 Lifecycle transitions

| Event | Verified current behavior | Required semantics for feedback contract (analysis; no implementation selected) |
|---|---|---|
| Organism creation / first neural evaluation | Spawn installs organism with valid physiology, `intent=None`, initial inventory/body; no prior completed-tick outcome exists. Controller decides lazily on first live Decide; slot may be Empty or rebuilt; Factory ID0 outputs zero currently. | Feedback default for new organism must be deterministic "no prior completed tick"/none, not stale global/slot/controller state. First neural evaluation must not see old generation's outcome. Creation path/rebind/snapshot timing must define whether any default/state is serialized; no fake feedback event before first completed tick. |
| Reset | `SimulationSession::reset` recreates Simulation and `controller_.reset`; `clear_state` resets controller/simulation/config/init flags; network clear preserves generation history but resets payload/schema to defaults; slots Empty. `Network::reset_state` is a utility not used by production controller lifecycle. | Clear feedback state/default no-outcome deterministically on reset along with reset semantics; no old pending feedback or neural state leaks; hashes/replay deterministic. Do not assume an unrelated network reset helper handles Core feedback. |
| Death / Removal | Dead-at-start excluded from Sense/Decide/Move/Interaction/Gravity/Physiology; remains Active/physical until Removal after Physiology. Alive at Gravity that dies in Physiology can fall first then be removed; Death Marking sets intent None; Removal drops carried items to ground/ring/possible loss, frees slot. Action diagnostics not populated for dead removed; Gravity diagnostic can transiently stay valid for old id. | No next neural evaluation for dead/removed organism; feedback for removed organism must be cleared/invalidated on removal/slot reuse; no stale diagnostic as persistent state; surviving organisms must not inherit its feedback. Lifecycle result (death/removal) if exposed should be semantically tied to identity/validity, not hidden Core direction; tests should cover death-at-start/dies-in-tick/removal. |
| Slot reuse / new generation | New organism allocated reused organism slot with new generation/id; old IDs stale; controller sees different organism on next decide and `clear()`/rebuilds fresh slot (preserving generation history). | Feedback record/state must be keyed/tied to OrganismId generation or cleared on new generation/rebind; stale ID/query must reject old outcome; old pending feedback must never influence new organism; deterministic reset/generation/hash consequences. If future feedback stored in controller slot, align clearing with organism binding/slot reuse. |
| Reset/replay/snapshot after tick N (immediate boundary) | Snapshot v3 saves final World/body/items/Plants/organism physiology/intent/uniform counter/inventory/controller network outputs; no diagnostics/outcome record. Action/Gravity diagnostics arrays exist in memory only; cleared at next tick; not restored. | Save immediately after tick N must preserve all pending feedback needed for tick N+1 (or state sufficient for deterministic derivation); if event semantics consumed at next evaluation, pending/consumed status must be preserved; snapshot restore must not reinitialize feedback over saved state. If feedback record needed and unrepresented, v3 restore cannot guarantee equivalent continuation; requires new format/version owner decision. |
| Deterministic replay | Fixed tick/phase/slot/integer/network order, no RNG/clock/float/heap hot-path; state hashes cover persisted simulation/controller; diagnostics excluded and transient. | Same initial conditions/config/seed/commands/feedback contract must produce identical feedback outcomes, neural state, Intent/CoreCommand/action results/Gravity results/final state/snapshot bytes/hashes; no diagnostic dependence; pending/consumed/event semantics deterministic; reset/reuse clearing deterministic; any feedback state affecting future decisions included in deterministic hash/serialization. |

### 11.3 Event (consume once) versus level (retain until replaced) semantics

No selection; analysis of consequences:

**Event semantics (consumed exactly once at next neural evaluation):**

- Meaning: each completed tick's outcome for each living organism is a pending
  event; the next neural evaluation for that organism consumes it once and
  transitions to consumed/none. In normal production one Decide per living
  organism per tick, so each completed tick produces at most one consumption at
  next tick; direct Controller `decide` calls or custom controllers can call
  more times, so contract must define whether consumption is per controller
  evaluation, per organism per simulation tick, or marked during a tick.
- Pros: clear one-shot causal feedback; avoids stale event repeated across
  multiple evaluations/ticks; natural match to "outcome of previous tick";
  discarded/invalidated for dead/removed/no next eval.
- Consequences/risks: requires explicit pending/consumed state; if consume
  occurs during `decide` and later tick fails (e.g., invalid custom command
  validation), consumption/state update already happened and cannot rollback;
  snapshot save after next evaluation vs before must represent consumed status;
  hash/serialization must include pending/consumed state if behavioral; tests
  must verify exactly-once and no stale carry; direct multi-decide tests need
  defined consumption semantics; default none must be distinct from valid
  outcome.

**Level semantics (visible until replaced/cleared):**

- Meaning: feedback state represents last known previous-tick outcome/level and
  remains readable on subsequent evaluations until replaced by a newer
  completed-tick outcome or cleared by lifecycle/reset. Usually every completed
  tick supplies a new level, but if organism did not evaluate/decide or no new
  outcome, old level stays visible.
- Pros: simpler read state/update at tick boundaries; snapshot stores latest
  level; useful if feedback is treated as "last known outcome" current belief
  rather than one-shot signal; no consume transition.
- Consequences/risks: repeated neural evaluations (custom/direct/external
  calls, or no new tick) can see old outcome repeatedly, causing stale/repeated
  behavioral response or trivial loops; must define clearing/replacement on
  creation/reset/death/slot reuse; temporal meaning of "last completed tick"
  needs explicit tick/identity matching; tests must check old outcome does not
  persist indefinitely if event-like behavior intended; hash/serialization
  includes level state; no final choice here.

**Shared lifecycle requirements:** tie to OrganismId/slot generation; explicit
none/default before first feedback; clear/invalidate on reset/death/removal/
slot reuse as appropriate; save/restore preserves event pending/consumed or
level; deterministic ordering across multiple organisms; no diagnostic-only
state; hash inclusion if it affects future behavior; no Core hidden AI/direction
selection.

---

## 12. Snapshot v3 and State Hash Implications

Snapshot v3 and `state_hash_v3` are unchanged during C.2.2. This section
separates verified behavior, possible reuse, and open owner decisions.

### 12.1 Mandatory questions

1. **Can any proposed feedback be derived entirely from current state and
   existing sensors?**
   - **Verified partial derivation only:** Current snapshot saves World cells/
     body positions/dimensions, items/inventory/carried flags/values, Plants/
     overlay/tuning, organism physiology/age/alive, `intent`,
     `uniform_attempt_counter`, and controller neural state/outputs. Next Sense
     can recompute terrain/OOB/Soil, neighbor body, `supported`, energy/health/
     fatigue/carried ratios, item_present/food/freshness, Plant present/edible.
     Thus current physical/environmental context and some final effects are
     derivable from saved state, and any strictly derived-state-only feedback
     would need no new feedback field for those values (though current neural
     encoder exposes only a subset and omits body coords/alive/age).
   - **Not derivable:** Causal action/Gravity execution results and attempt vs
     no-op distinctions (blocked Move vs Move None/non-Move; successful Move
     canceled by Gravity; Gravity blocked by obstacle vs supported vs bounds;
     interaction attempt/no-target/stale/zero-nutrition/energy-cap vs no Eat;
     Pickup/Drop/Rest attempt/failure/success; per-organism conflict/order;
     death-in-tick participation). Current diagnostics are not serialized; final
     state cannot reconstruct these when effects are unchanged/ambiguous.

2. **Which feedback information cannot be reconstructed from final state
   alone?** Attempted requested action/action kind for non-Move/non-persisted
   actions; whether a Move was attempted and blocked vs not attempted/non-Move;
   independent Move and Gravity success; net coordinate delta when Move+Gravity
   offset/cancel; Gravity no-fall reason (support Soil/OOB vs body/item/Plant/
   bounds vs ineligibility); interaction attempt/failure/stale/zero-nutrition
   vs successful positive consumption (when energy cap/state unchanged); target
   ownership/consumer attribution; Pickup/Drop failure/success reason/first-
   slot placement; Rest effective vs fatigue0 no-op vs no Rest; complete
   lifecycle/death/removal attribution for same-tick dead. Some final effects
   (item removed, Plant removed, inventory changed, body moved) are observable
   but not cause/attempt/phase-separated.

3. **Must pending feedback be serialized between ticks?**
   - **Yes** if feedback required by tick N+1 evaluation is not deterministically
     derivable from Snapshot v3-saved state and snapshots can be taken after
     tick N before N+1; pending/level/consumed status and organism identity
     must survive save/restore. This requires a persistent feedback record in a
     future approved format/version (v3 has no such designated field).
   - **No new feedback serialization** only if approved feedback is strictly
     derived from saved authoritative state under a deterministic rule, with
     causal limitations accepted; diagnostics still cannot be used between
     ticks/restore. Existing neural recurrent outputs are serialized separately
     and are not a substitute for causal outcome state.

4. **Can current controller neuron outputs encode feedback without losing
   causal clarity?**
   - Not suitable: Q8.8 `output_q8_8` values are neural state overwritten every
     evaluation, clipped/rounded, not typed/validated for action/Gravity/attempt/
     failure/reason dimensions; using them would conflate layers and lose
     lossless causal semantics; snapshot preserves numeric neural state only,
     not an independent feedback contract. Existing `intent`/counter similarly
     insufficient/defined differently. Not recommended/not selected. Neural
     state can still be preserved separately in existing fields if C.2.1
     future design approved.

5. **Would a separate persistent feedback record require Snapshot v4?**
   - Current v3 formats are fixed: controller slot 4637 bytes/controller
     section 148384 bytes; simulation/organism sections have fixed layouts,
     currently no action/Gravity outcome record; diagnostics are not
     serialized. Adding a new persistent feedback record changes section
     layout/size and requires a new snapshot format version (likely **Snapshot
     v4**) or an explicitly versioned compatible extension, with validation,
     compatibility/old-snapshot restore policy, and owner architecture
     checkpoint. Repurposing existing serialized fields (`uniform_attempt_counter`,
     `intent`, neural outputs) changes defined semantics/old behavior/hash and
     is not authorized. No v4/extension is created or approved in C.2.2.

6. **Must `state_hash_v3` include that record?**
   - If persisted feedback can affect future deterministic decisions/replay,
     it must be included in deterministic state identity/hash. Current session
     state hash composes simulation + controller hashes; simulation hash covers
     world/body/organism state/tuning/tick count; controller hashes cover all
     neuron `output_q8_8`/synapse records and bindings. A new feedback record in
     Simulation must be covered by update to simulation/state hash and snapshot
     hash schema; in Controller/network record must be covered by controller
     hash; a new v4/extension must define hash composition/domain/version. Two
     snapshots with identical hashes but different pending feedback that yields
     different next actions would violate deterministic continuation. Leaving
     diagnostics out remains correct; persistent feedback cannot be omitted
     from hash. No `state_hash_v3` change in C.2.2.

7. **Does save/restore immediately after tick N preserve exactly feedback needed
   by tick N+1?**
   - **Verified current:** No explicit feedback record exists. Snapshot v3
     saves/restores final World/body/items/Plants/organisms/physiology/intent/
     uniform counter/inventory/controller neural outputs; diagnostics are not
     saved/restored. It can preserve behavior only if next evaluation uses
     derivable final state/neural state (limited semantics) or explicit
     feedback doesn't require distinctions current state cannot reconstruct.
     For full causal feedback (e.g., blocked Move vs successful Move+Gravity
     cancellation; attempted Eat vs no Eat/zero nutrition; Gravity reason),
     current v3 lacks required history and cannot guarantee tick N+1 identical
     continuation across restore.
   - **Future required:** any approved pending feedback must be saved after tick
     N and restored before tick N+1 (including event consumption/level/default/
     identity), tested continuous vs save/restore bytes/action/world/hash;
     old v3 snapshots/old schema3 empty networks must remain restorable without
     implicit migration under owner compatibility policy.

8. **Do transient diagnostics remain excluded from persistent state and hash?**
   - Verified current and required: both diagnostic structs are non-serialized,
     non-hashed, cleared at tick start, read-only host outputs. Future design
     may display same facts in Viewer/tests but must not rely on them as source
     of truth for deterministic continuation; persistent feedback must be
     independently represented/serialized/hashed or deterministically derived.

### 12.2 Separation summary

- **Verified existing behavior:** v3 restores final world/body/item/plant/
  organism/controller state and old zero-synapse schema3 snapshots without
  migration; diagnostics are excluded transient arrays; neural `output_q8_8`
  records are serialized/hashed; no action/Gravity feedback record exists.
- **Possible reuse (not approved):** derived-state-only current physical/
  environmental facts from existing v3 state; existing controller `output_q8_8`
  for neural recurrent state separate from feedback; existing `intent`/counter
  only for their defined meanings, not general feedback. New sensor encoding
  for body coords/delta/current fields would require schema/encoder/
  compatibility decision even though underlying coordinates already exist in
  v3 world/body records.
- **Unresolved owner decisions:** whether full causal feedback is required or
  derived-only limitations accepted; dimensions/reason granularity; event vs
  level/consumption; record ownership/location and fixed layout/capacity;
  Snapshot v4 vs compatible extension/schema; state hash composition/version;
  old snapshot compatibility/migration policy; factory/sensor/input contract
  interaction; embedded budget. No v3/state-hash change in C.2.2.

---

## 13. Embedded Cost Analysis

### 13.1 Verified baseline constraints and fixed-cost structure

- C++17, fixed-capacity data structures, ESP32-C6 minimum target, integer-only
  deterministic Core, no heap allocation in hot path, no floating point, no RNG,
  no wall clock, bounded/predictable execution cost; capacities are not increased.
- `Simulation::tick` uses fixed stack arrays sized by `kMaxOrganisms`/existing
  capacities (`Sensors`, `ActionCommand`, presence/moved/outcome flags, Gravity
  entries), fixed organism/item/body/plant/controller slots, and fixed loops;
  diagnostic arrays are fixed 32-slot arrays. Tick history/staging and Movement,
  Interaction, Decay, Flora, Gravity, Physiology, Removal run in fixed order.
- `Network::evaluate` uses fixed arrays 128/192 and bounded ascending slot loops
  with integer Q8.8 operations; controller slots 32 fixed arrays. Snapshot v3
  fixed layouts include controller slot 4637 bytes/section 148384 bytes; other
  section sizes fixed.
- No measurements of ESP32-C6 timing/RAM/flash were made in C.2.2 (no builds or
  tests performed). Benefits/costs below are structural estimates, not measured
  claims.

### 13.2 Cost comparison

| Feedback candidate | Per-tick cost impact | Persistent memory/snapshot cost | Determinism/embedded notes |
|---|---|---|---|
| Explicit previous-completed-tick feedback record (action + Gravity separate) | Fixed capture work during Move/Interaction/Gravity and per-organism lookup/clear; bounded O(kMaxOrganisms ≤32) per tick; no second neural evaluation; if feedback becomes neural input, existing/new encoder fixed work | Compact flags/codes/coords/delta per slot can be a few bytes each; illustrative not-design estimate: ~4–16 bytes per organism slot if bit-packed (32 slots ~128–512 bytes raw + alignment/validity metadata); full id/reason/detail larger. New Snapshot v4/extension fields add serialized/section bytes and hash/serialize parse cost | High determinism if fixed integer fields/order; no heap/float/RNG/clock; snapshot/hash/version/embedded budget must be explicitly designed, ESP32-C6 memory/alignment measured later |
| Same-tick feedback | Requires second neural evaluation or reordered phase: additional bounded network evaluation (128 neuron/192 synapse scan per affected organism) and extra encoder/state transition work; ticks become heavier/unpredictable semantics | Extra evaluation state/pending capture/snapshot semantics; may require new persistent fields/version too | Determinism possible but extensive semantic changes; extra CPU/state transitions and failure ordering; not naturally supported/authorized |
| Split feedback with explicit action and Gravity state | Similar fixed capture O(≤32) as previous-tick; one neural evaluation; phase code already separates `moved`/`fell` markers, but must promote approved facts into persistent state | If not derivable, separate fixed record likely v4/extension + hash; compact bit/byte representation may fit small fixed budget but exact fields/layout owner decision; neural recurrent state remains existing output fields | Best causal fit with bounded deterministic work; persistence/lifecycle/clear/hash/version overhead; no second eval; needs ESP32-C6 verification |
| Derived-state-only feedback | No extra per-tick feedback bookkeeping; next Sense/encode already runs; if encoding body coords/alive/age/deltas added, fixed integer encoding per organism (bounded, no heap) | No new feedback field for pure derived values; current v3 saves underlying state; adding neural sensor channels/fields changes encoder/schema/network/snapshot compatibility and may require version | Good embedded cost/no state version for pure state; semantic limitations + schema/version decision for expanded observables; cannot meet causal distinctions without history |
| Storing feedback in `output_q8_8`/`uniform_attempt_counter`/`intent` (not recommended) | No new struct bytes nominally, but network/counter encoding/decoding and behavior overhead; overwrite/quantization loses information | Nominal v3 field reuse, but changes semantics/hash/old behavior/snapshots; no clean separate validation; not a suitable budget solution | Coupling risks/clipping/saturation; existing fields have current meanings; not selected/allowed |

### 13.3 Estimate assumptions and limits

- Illustrative 4–16 bytes/slot assumes compact binary flags/action kind/direction/
  coarse outcomes and maybe small coordinate delta, excluding alignment/padding,
  validity/generation/event/level metadata, full reason ids, previous positions,
  snapshot header/section changes, or future expanded fields. It is **not** a
  proposed layout or measurement and must not be treated as committed RAM.
- 32-organism fixed slots => illustrative 128–512 bytes raw; adding one record
  to Simulation/controller slot arrays increases RAM by fixed bytes for every
  slot; snapshot serialized size increases by corresponding fixed record bytes
  and hashing/serialization cost linearly. Exact memory/compile layout/size
  requires later approved implementation and ESP32-C6 measurement.
- CPU overhead of fixed feedback capture/clear/shift is bounded by max organism
  slots and phase loops; no allocation/world scans/new world structures needed
  if compact record. Any new snapshot fields increase save/parse/hash work
  linearly in bytes; new sensor inputs increase fixed encode/validation/network
  work only if channels added (no channel increase assumed).
- Event-vs-level/consumption metadata adds a few bits/fields but can add
  semantic/version complexity; persistent state must be hashed if behavior-
  affecting. No claim about ESP32 timing/RAM without later measurement.

---

## 14. Deterministic Test Matrix (Test Designs Only)

No tests are added or changed in C.2.2. Each future authorized test should
compare, where applicable: Neural Intent (approved controller/network request),
Core Command (validated processed ActionCommand), Action Result, Gravity Result,
final state (body position/world/Plant/item/inventory/organism physiology and
lifecycle), and feedback visible to next neural evaluation. Tests marked
**future** require an owner-approved feedback contract/representation; current
core diagnostics are transient host data and not network-visible feedback.

| # | Scenario | Setup / stimulus | Expected Neural Intent & Core Command | Action Result | Gravity Result | Final state | Feedback visible to next evaluation / status |
|---|---|---|---|---|---|---|---|
| 1 | Successful Move without Gravity displacement | Supported floor; body open destination E; explicit/network requests `ActionCommand{Move,E,Move}` | Intent/command Move E; valid/accepted; organism.intent E | Move succeeds `moved=true`; body `(x+1,y)`; no Move failure; Move cost applied | `fell=false`; gravity diag valid/false; no Gravity displacement | Body shifted x+1, supported unchanged; floor/world stable; intent E; physiology Move cost | Next eval must see Move success and no Gravity fall if causal feedback contract; current host diag transient only; persistent feedback **future** |
| 2 | Blocked Move due to Soil | Supported body; Soil in Move E destination footprint | Move E accepted; intent E | `moved=false`; no Move displacement/cost; Soil block | Gravity may be false/independent depending setup; isolate with supported floor | Body unchanged; intent E; Soil/world unchanged | Must distinguish blocked Move/geometry failure from Move None/non-Move; no alternative direction; reason/feedback **future** |
| 3 | Blocked Move due to body collision | Another Active body occupies destination; account ascending slot order (earlier may move first) | Move direction into body accepted; organism intent set | Blocked actor `moved=false`; no alternate direction; earlier actor outcome per ordering | Gravity independently for each; use supported floor to isolate | Bodies remain non-overlapping; deterministic ordering; no Core direction choice | Next eval must see per-organism blocked result; test conflict/order; persistent feedback **future** |
| 4 | Successful Move followed by Gravity fall | Supported start body; Move E to unsupported destination with no blocker | Move E accepted; intent E | Move succeeds `moved=true`; `(x+1,y)`; Move cost/fatigue | Gravity `fell=true`; moves `(x+1,y+1)`; no Gravity energy/fatigue | Final `(x+1,y+1)`; support may0; action/Gravity facts distinct | Next eval must see Move success AND independent Gravity fall; current transient diagnostics separate; persistent feedback **future** |
| 5 | Move followed by Gravity returning to original coordinates | Body `(x,y)`; open N move to `(x,y-1)`; original/unsupported below allows Gravity S back to `(x,y)`; no obstacle in original footprint | Move N accepted; intent N | Move succeeds `moved=true`; Move cost/fatigue; net Move displacement `(0,-1)` | Gravity `fell=true`; moves `(0,+1)` back to `(x,y)`; no Gravity cost | Final body equals original `(x,y)`, net delta `(0,0)`; support may equal pre-tick | Must see both Move success and Gravity fall despite unchanged final coordinate; final-state-only fails; **future** causal feedback |
| 6 | Gravity blocked by physical obstacle | Body `supported=0`; item/Plant/another body blocks destination 3x3 (or Soil blocks candidate while support row not all Soil/OOB) | No Move/Eat; selected command/intent idle/Move None; accepted | `moved=false`/no action movement | `fell=false`; gravity valid/false; obstacle blocks; no fall | Body unchanged; `supported` may0; blocker item/Plant/body remains; world stable | Must not equate no-fall with support; needs supported0 + no-fall/block context if behavioral; host diag only fellfalse, **future** feedback/reason |
| 7 | Supported organism with no fall | Three cells below all Soil or OOB; no Move/blocked idle | No Move or Move None/blocked as specified; accepted | `moved=false`; no Move cost | `fell=false`; gravity valid/false; no fall; `supported=1` derived next Sense | Body unchanged; supported1; no Gravity energy/fatigue; basal/physiology normal | Next eval can observe current supported1/no fall; separate from Gravity history; derived sensor partial, persistent feedback **future** if required |
| 8 | `supported == 0` but Gravity does not move organism | Unsupported body with ground Material/item (or Plant/other body) blocking destination; existing `b2_4_supported_zero_vs_gravity_obstacle_difference` pattern | Idle/Move None accepted; no movement | `moved=false`; no Move cost | `fell=false`; gravity valid/false; blocked obstacle; `supported=0` | Body unchanged `(x,y)`; blocker intact; `supported=0` | Must see supported0 does not imply fall; needs blocker/support/Gravity result distinction; **future** feedback beyond current diag |
| 9 | Successful Eat on ground Food | Supported floor; ground Food at directional probe; Eat command with direction; no carried competition | Command Eat + direction accepted; no physical Move; intent remains prior/None | `ate=true`; Food quantity-- or removed; nutrition added capped; Eat cost charged; no moved; uniform counter++ | `fell=false` isolated supported floor; independent | Ground Food reduced/removed; energy increased then physiology; body unchanged; inventory unchanged | Next eval must see ground Food consumption success/target context; current `ate` transient; persistent/content feedback **future** |
| 10 | Successful Eat on carried Food | No valid ground Food at target; carried Food in inventory; Eat with direction or MoveDir::None (carried fallback works without direction) | Command Eat accepted; no Move; direction may be None | `ate=true`; carried Food quantity--/removed from inventory/world; energy added capped; Eat cost; counter++ | `fell=false` supported floor; no Gravity cost | Carried inventory/mass changed; ground food absent; body unchanged; energy/physiology updated | Must distinguish carried Food Eat success from ground/no Eat; current neural sensors omit carried food content/cause; **future** |
| 11 | Successful Plant Eat | Edible non-root Plant tissue at directional probe; no Food; supported floor; deterministic counter/slot selects segment | Command Eat + direction accepted; no Move | `ate=true`; biomass/segment tissue reduced by bite; Plant nutrition added capped; counter++; Eat cost | `fell=false` supported floor; later Flora may remove/regrow/Soil stabilize before Gravity | Plant reduced; Flora Update may clear/trim/regrow overlay/Soil; body unchanged if supported | Must report Plant Eat success separately from later final Plant state; current only transient `ate`; **future** persistent outcome/final state split |
| 12 | Eat no-op with no target | Empty directional probe; no ground/carried Food; no Plant; supported floor | Command Eat + direction accepted; no Move; intent unchanged | `ate=false`; no energy/action cost/item/world mutation; counter++ | `fell=false` supported floor | Body/world unchanged; only counter/per physiology basal updated | Must distinguish attempted failed Eat vs no Eat request and zero-nutrition success; current `ate=false`/command transient; **future** persistent attempt/result |
| 13 | Stale target after another organism consumes it | Slots 0/1 both sense same single-quantity ground Food/Plant target; slot0 Eat resolves/removes first; slot1 Eat later; supported setup | Both commands Eat toward target accepted; decisions pre-mutation | Slot0 `ate=true`, removes/decrements to zero; slot1 re-resolves no target/fallback -> `ate=false` generally; per-organism Eat costs/counters | Gravity independently per organism; isolated supported floor | Food absent/reduced; slot0 energy/physiology changed; slot1 basal only; final world per deterministic order | Must see per-organism actual/stale failure/order; current `ate` transient lacks conflict reason; **future** per-organism feedback |
| 14 | Zero-nutrition Food consumption | Valid Food with freshness0 (or nutrition formula truncates to0); ground/carried; Eat; supported floor | Command Eat accepted; no Move | `ate=true` consumed; quantity--/removed; nutrition delta0; Eat cost charged; counter++ (energy may change via basal/cost despite zero nutrition) | `fell=false` supported floor | Item removed/decremented or carried inventory changed; energy differs from no Eat via physiology action cost; world state changed | Must distinguish consumed-zero-nutrition success from no-op/failure and positive nutrition; current `ate` only; **future** outcome detail |
| 15 | Plant depletion and removal during Flora Update | Plant low tissue/biomass; Eat bite exhausts segment/plant; setup supported floor or unsupported to isolate; Flora Update follows | Command Eat + direction accepted | Interaction `ate=true`; biomass/tissue to0; nutrition/Eat cost/counter | Flora removes segments/clears plant/no root/stem, updates overlay, stabilizes Soil if occupancy changed; Gravity then tests current support (`fell` per setup) | Final Plant possibly absent/overlay clear; Soil may shift; body final per Gravity; interaction success occurred before Flora removal | Must preserve Eat success and final Plant/lifecycle outcome separately (phase timing); current transient `ate` no Flora detail; **future** feedback timing/state |
| 16 | Rest execution and outcome | Two cases fatigue>0 Rest vs fatigue==0 Rest; supported floor; no Move/interactions | Command Rest accepted; no physical Move/intent update | Fatigue>0: `rested=true`, rest recovery/rest cost/basal; fatigue0: `rested=false`, no rest cost, passive branch/basal; no world mutation | `fell=false` supported floor; Rest doesn't affect Gravity | Fatigue>0 reduced/energy changed; fatigue0 no rest effect/energy basal only; body/world unchanged | Must distinguish effective Rest vs fatigue0 no-op vs non-Rest if Network-use; current `rested` transient only; Factory ID0 doesn't select Rest currently; **future** |
| 17 | Pickup/Drop behavior as currently implemented | Explicit controller tests: Pickup success ground Food/Material, no-target/no-direction/full/contains/overload; Drop success first inventory slot, no inventory/no direction/Soil/body/item/Plant/OOB blocked; include same-tick Drop+later Pickup; supported floor for gravity isolation | Commands Pickup/Drop with direction accepted; no physical Move; intent unchanged from prior Move | Pickup success `picked=true`, inventory add/carried true/ground removed; failure no `picked`; Drop success `dropped=true`, first valid inventory item to valid target ground, failure no `dropped` retaining item; costs only success | Gravity independent/supported floor; dropped item can block later Gravity/body; soil stabilization if occupancy changed | Inventory/ground item positions/carried flags/values consistent; failures no change; world stable; final body per Gravity | Next eval must distinguish Pickup/Drop outcome/failure if in general contract; Core/decoder support exist but Factory ID0 doesn't select them; current diagnostics boolean transient; **future** feedback contract |
| 18 | Multiple organisms producing feedback in one tick | ≥2 organisms: conflicting Eat target, blocking Move/ordering, Drop→Pickup, multiple Gravity falls with soil stabilization/dead body block | All living commands collected before mutation; valid per-organism commands accepted | Per-slot outcomes reflect ascending Interaction/Move order: first target winner succeeds, later sees mutated world; blocked moves per current occupancy; deterministic; no cross-slot outcome bleed | Gravity entries order by body.y desc then slot asc; earlier fall/stabilization affects later current occupancy; `fell` per slot actual | Final bodies/items/plants/Soil/physiology/inventory satisfy invariants; ownership consistent; deterministic | Feedback must be per-organism by ID/generation and deterministic phase/order; no global summary; **future** persistent feedback test |
| 19 | Feedback consumed on next neural evaluation | Tick N produces distinguishable outcome(s); network/tick N+1 decision should see prior outcome; compare with N evaluation and following tick; no second evaluation in N | Commands from approved feedback-aware controller/network; tick N command precedes outcome; tick N+1 uses prior result | Tick N action outcome physically executed; tick N+1 command may change only via network according to approved feedback, not Core side channel | Tick N Gravity result separate; included/observed per contract | Two-tick world/body/physiology/hashes match deterministic oracle; N evaluation did not see N outcome; event/level semantics verified | **Future C.2.3/C.2.4/C.2.5**: current single eval pre-mutation/no network feedback hook; diagnostics not consumed/persistent; test consumption exactly once vs level per owner decision |
| 20 | Snapshot save/restore continuation with pending feedback | Choose ambiguous/distinguishable outcome at tick N (blocked Soil vs Move+Gravity cancel; Eat success/stale/no target; Gravity blocked/support), save immediately after N, restore into fresh session, compare pending feedback/state/hashes, run N+1 and save again; include tick0/unbound and old v3 snapshot cases | Restored next-tick Intent/Command identical to continuous reference; no reinitialization over pending feedback | N+1 action result identical to continuous; world/inventory/Plant/physiology match | N+1 Gravity result identical; no stale/reapplied feedback | All restored v3 existing state exact; next-tick body/world/hash/snapshot bytes identical; old schema3 empty network restore no migration | **Future** for explicit feedback: current v3 preserves final state/controller neural outputs but not diagnostics/outcome history; full causal feedback needs approved persistent record/v4/extension or limited derived contract; test save/restore boundaries |
| 21 | Reset and slot reuse | Create/organism with pending feedback and nonzero neural/slot state; run reset; create new organism in reused slot/new generation; test dead/removal/or stale ID query; compare no prior leak | New organism starts approved default/no previous outcome; old organism/ID not valid for future command | No old `moved/ate/picked/dropped/rested` result or command carried to new generation; Reset/rebind clears; current controller generation change clears old network | Gravity outcome only new organism's actual tick; dead/removed old outcome not reused | Slot/generation histories deterministic per existing snapshot rules; old ID stale; new action/world/hash deterministic | **Future** for explicit feedback: define/clear/rebind/removal lifecycle; current controller clears networks on new generation/reset but no Core feedback record; no old diag/state leak |
| 22 | Deterministic replay | Scripted multi-organism scenario covering Move success/block/None/non-Move, Eat ground/carried/Plant/no-target/stale/zero-nutrition, Pickup/Drop/Rest, Gravity fall/blocked/supported, death/removal/slot reuse; repeat runs, continuous vs reset/replay vs save/restore multiple ticks | Identical Intent/CoreCommand sequence per organism/tick across runs/restore/replay; no RNG/diagnostic dependency | Identical Action Results/order/inventory/body/world/physiology each tick | Identical Gravity results/order; no timing/RNG/clock differences | Identical final world/organism/controller state, state hashes (including any approved feedback), snapshot bytes; old v3 compatibility preserved | **Future** for feedback persistence replay: diagnostics excluded from hash and must not affect behavior; deterministic fixed integer serialization/consumption required; no Desktop-only state |

### 14.1 Additional targeted test designs

- **T23 No-locomotion/non-Move distinction:** Compare Move E blocked, Move None,
  and Eat E no-target on same supported floor; all final bodies unchanged, but
  Move updates `intent` E/None while Eat leaves prior intent unchanged, action
  diagnostics flags/commands differ transiently, no action cost for failed Move
  / Eat no-target, and future feedback contract can distinguish them. Future
  feedback test.
- **T24 Invalid command / failed tick:** Custom controller returns invalid
  ActionKind or MoveDir; verify error before Move, TickCount unchanged, world/
  physics unchanged, action diagnostics invalid; controller state may have
  advanced; ensure invalid command is validation failure/not completed action
  feedback and no Core direction choice. Future contract definition.
- **T25 Dead-at-start / dies-in-tick Gravity lifecycle:** Dead-at-start body
  blocks living Gravity but is skipped diagnostic; living organism dying in
  Physiology can fall in Gravity before removal; no next evaluation for dead;
  old ID not leak feedback into slot reuse; verify transient diagnostics not
  persistent across snapshot. Existing core tests plus future feedback lifecycle
  assertions.
- **T26 Decay/Flora timing separation:** Eat Food quantity>1 with decay>0:
  consumption uses pre-decay freshness, remainder decays once after; Eat Plant
  may cause Flora removal/regrowth/Soil stabilization before Gravity; contract
  test must compare interaction result vs final state and next-tick feedback
  without treating `ate` as final Plant/energy state.
- **T27 Multi-organism order/conflict feedback:** Earlier Move changes later
  Move/Gravity geometry; earlier Drop creates item later Pickup succeeds;
  earlier Eat removes obstacle later Gravity falls; earlier Eat consumes target
  later Eat stale-fails; verify per-slot actual feedback/order, not initial
  sensor snapshot or global success. Future feedback test.
- **T28 Event/level consumption semantics:** Direct controller/evaluation or
  multiple-evaluation scenario tests whether pending feedback is consumed once
  or remains level until replaced; snapshot before/after consumption/replacement;
  reset/death/slot reuse clearing; no stale repeated response if event chosen;
  owner contract decision required before test expectation finalized.

---

## 15. Risks and Unresolved Questions

### 15.1 Risks

1. **Conflating action and physics:** collapsing Move, Gravity, support, final
   position into one `moved`/`fell`/delta loses blocked-vs-success, Move+Gravity
   cancellation, supported0/obstacle differences, and makes deterministic
   behavioral feedback cause ambiguous.
2. **Same-tick causal assumption:** current pipeline evaluates before mutations;
   trying to use same-tick outcomes would require second evaluation/phase
   reordering, changing tick semantics/cost/state transitions and breaking
   baseline expectations. Not implemented/approved.
3. **Diagnostics as state:** using `ActionExecutionDiagnostics`/
   `GravityExecutionDiagnostics` or Desktop/viewer storage as required feedback
   loses information on save/restore/reset/replay; diagnostics are incomplete,
   transient, non-serialized/non-hashed, and timing differs for action/gravity/
   dead organisms.
4. **Snapshot/hash compatibility:** adding feedback fields to fixed v3
   simulation/controller/organism sections or repurposing `intent`/
   `uniform_attempt_counter`/neural outputs changes format/semantics/hash/old
   snapshot behavior; likely requires Snapshot v4/extension/version decision.
   Changing `state_hash_v3` without owner checkpoint is prohibited.
5. **Interaction causality/timing:** Interaction success may be followed by
   Food Decay, Flora Update removal/regrowth/Soil stabilization, Gravity, and
   Physiology cost/energy cap; `ate`/flag alone cannot represent final state or
   zero-nutrition/energy-cap/stale/target differences. Multi-organism ordering
   means early sensor snapshot doesn't determine per-organism outcomes.
6. **Action kind/attempt loss:** `ate=false`/`picked=false`/`dropped=false`/
   `rested=false` conflate no request vs attempted failure/no-op; current
   sensors/state don't persist last action kind; `last_intent` only Move
   direction (and stale for non-Move); `uniform_attempt_counter` only cumulative
   Eat attempts. General action contract needs attempt/action dimension owner
   decision.
7. **Non-locomotion `move` operand:** Eat/Pickup/Drop use `command.move` as
   direction for interaction, not locomotion; tests/feedback must not treat any
   non-None move field as Move attempt or approve simultaneous Move+Eat.
8. **Gravity/support misuse:** `supported` checks only Soil/OOB below; bodies/
   items/Plants block `can_place_body` but make supported0, so supported0 may
   mean free fall next tick or no-fall due obstacle. `fell=false` does not prove
   support; Gravity eligibility condition at phase start differs from final.
9. **Deterministic state/lifecycle gaps:** pending feedback before/after consume,
   reset/creation defaults, death/removal transient Gravity diagnostic, slot
   reuse/generation stale leakage, and save/restore after tick N need explicit
   semantics; diagnostics not enough. Replay/hash must include persistent
   feedback if behavior-affecting.
10. **Embedded/format cost and scope:** new records/fields/schema/snapshot
    version/hash/serializer/validation/test burden consume fixed RAM/flash/time;
    no capacity increase assumed; measurements on ESP32-C6 required later.
    Derived-only encoding may still require new sensor schema/channel changes.
11. **Hidden Core AI/Wander:** using feedback to let Core choose alternative
    direction or initiate exploration would violate architecture; Core reports/
    executes/rejects and feedback, network decides. No simultaneous Move+Eat.
12. **Pickup/Drop/Rest scope:** Core implements and decoder maps them but
    built-in Factory ID0 does not select them currently; future general feedback
    contract should not assume current neural network can command them without
    factory/topology policy decision. No changes to decoder/Factory now.

### 15.2 Unresolved questions requiring owner decisions

1. **Feedback timing and state model:** Select previous-tick/completed-tick
   single-evaluation semantics, timing of capture each phase vs end-of-tick,
   event-consume-once vs level-until-replaced, and whether any same-tick notion
   is ever allowed (current not supported). No choice in C.2.2.
2. **Required outcome dimensions/granularity:** Which action result/Gravity/
   interaction/lifecycle distinctions must be visible to network behavior versus
   derivable from state/sensors? Failure reason classes (geometry/blocker,
   no-target/stale/zero-nutrition/energy-cap, Rest no-op, Pickup/Drop reasons)
   and whether raw target/item/Plant details are unnecessary implementation
   detail. Contract dimensions table in §10 is conceptual only.
3. **Persistence placement and format:** Feedback stored in Simulation vs
   Organism record vs Controller/network slot; separate persistent record;
   fixed layout/capacity/generation/validity/consumption state; Snapshot v4 vs
   explicitly versioned extension; state hash composition/version; old
   snapshot compatibility/migration policy. No new fields/v4/hash change now.
4. **Derived-state-only acceptance:** Whether lower-cost derived-state-only
   feedback with causal limitations is acceptable for initial neural behavior
   (cannot distinguish Move+Gravity cancellation, blocked vs no action, Eat
   attempts/zero-nutrition generally) or full causal persistent feedback is
   required. Related whether to encode body coords/delta/alive/age etc in future
   sensor contract.
5. **Lifetime/clearing semantics:** Pending feedback on new organism creation,
   reset, death/removal, slot reuse/new generation, dead-in-tick Gravity
   transient, snapshot save immediately after tick vs after consumption,
   restore/rebind behavior; stale ID query invalidation; whether dead slots
   clear immediately or remain ignored until reuse (current controllers keep
   bound slot state until clear).
6. **Factory/network/sensor policy (defer to later stages):** Exact feedback
   input channels/indices/schema; interaction/action output channels/decoder;
   simultaneous Move+Eat remains unapproved; Factory ID0 vs new factory id/
   version/compatibility; deployed default network behavior; whether Pickup/
   Drop/Rest become network-selectable; no exact channel/schema decision here.
7. **Lifecycle/action composition:** Whether `Organism::intent` should remain
   last-Move only or contract exposes full last command/action kind separately;
   whether `uniform_attempt_counter` stays Eat-only selection mechanism or needs
   any accompanying feedback semantics; whether failed/invalid custom commands
   have any defined feedback/failed-tick state; no implementation.
8. **Snapshot/version baseline updates:** Whether existing old snapshots with
   old network topology/semantics restore without migration; how new feedback
   fields/state hashes/known vectors/tests/Viewer diagnostics are approved;
   what compatibility tests/baseline updates are required before implementation.
9. **Embedded budget and measurement:** Fixed RAM/flash/CPU/snapshot size budget
   for feedback records/input changes; ESP32-C6 alignment/serialization/timing
   measurements before capacity/spatial layout commitment; capacities not
   automatically increased.
10. **Behavioral acceptance scenarios:** Concrete future scenarios defining
    when network should adapt after blocked/successful Move, Gravity fall/block/
    cancellation, Eat/Plant/Pickup/Drop/Rest zero-effect, stale/multi-organism
    conflicts, and how feedback should influence Intent without hidden Core AI.
11. **Airborne/locomotion policy remains open from C.1** (G1/G2/G3); C.2.2
    records Gravity result semantics but does not change Gravity, tick order,
    or approve horizontal movement during actual falling.
12. **Viewer/diagnostics integration:** Whether Viewer should display same new
    feedback facts via transient diagnostics or only persisted state; must not
    become persistent state dependency; no Desktop/scene changes authorized.

---

## 16. Recommendations for Later Stages (Non-Binding)

These are recommendations only, not approved architecture/implementation
decisions. They do not select input channels/indices, sensor schema, output
channels, decoder, simultaneous Move+Eat, feedback persistence representation,
Snapshot v4, factory identity/version policy, or exact tests/implementation.

### 16.1 For C.2.3 — locomotion/interaction separation

- Define the semantic timeline and contract first: single neural evaluation per
  tick; action outcomes produced during Move/Interaction and Gravity outcomes
  produced during Gravity; no same-tick feedback via current pipeline; next
  evaluation uses completed prior-tick/no-previous default per owner direction.
- Maintain distinct layers: requested Neural Intent -> validated Core Command ->
  action execution result -> Gravity result -> final physical state; no collapsed
  `moved` boolean; no Core direction selection/Wander; no simultaneous Move+Eat.
- Decide event-consume-once vs level-until-replaced, ownership/lifecycle clearing
  (creation/reset/death/removal/slot reuse/restore), and failed/invalid command
  treatment (failed tick no completed outcome; controller state caveat).
- Specify behaviorally meaningful attempt/success/failure categories for Move,
  Eat (ground/carried/Plant/stale/zero-nutrition/energy cap/Flora removal),
  Pickup/Drop/Rest, and Gravity fell/no-fall/support/obstacle/bounds/ineligible;
  avoid exposing internal details unless useful; preserve action vs Gravity
  separation and supported0!=fell rules.
- Do not implement feedback state/channel changes in C.2.3 without separate
  owner approval of persistence/version/factory/sensor decisions.

### 16.2 For C.2.4 — sensor/input contract

- Determine which required dimensions already derivable from existing Sensors/
  saved state and which need explicit persistent feedback state/encoded inputs;
  explicitly document that current encoder omits body coordinates/delta, alive,
  age, action outcome/attempt, Gravity outcome/reason and that current Sensors
  body_x/y etc are not encoded into neural inputs.
- Define future sensor/input semantics without choosing exact channel counts/
  indices here: distinguish current physical state (support, blockers, food/
  plant) from prior execution outcomes and attempt/failure/lifecycle; provide
  deterministic defaults/none at creation/reset/first tick and restored state;
  avoid diagnostics-only/non-deterministic data and no hidden Core direction.
- Evaluate whether derived-state-only suffices for intended behavior; if not,
  recommend approved persistent feedback record and input mapping, including
  action/Gravity separation and final delta semantics; identify schema/snapshot/
  compatibility consequences for owner decision.
- Preserve current 80-input/14-output schema and Snapshot v3 until separately
  authorized; no channel/index reserved in C.2.2.

### 16.3 For C.2.5 — factory/version/compatibility policy

- Leave Factory ID0/ID1, weights, topology, outputs/decoder unchanged in
  C.2.2; later explicitly decide factory policy if new feedback inputs/outputs
  or recurrent topology require changes: evolve current ID0 in place vs new
  factory identity vs legacy split; v3 accepts only factory kinds 0/1 and fixed
  schemas, so any new identity/channel/schema/feedback serialization requires
  version/compatibility checkpoint.
- Preserve old snapshot restore semantics (old saved schema3 empty networks no
  migration; old saved topology state bytes) under approved policy; define old
  vs new behavior test/compatibility matrix and known vector/hash baseline
  changes before implementation.
- Keep feedback persistence/representation decision separate from neural
  topology/weights; existing neural `output_q8_8` can preserve neural state in
  v3 while feedback remains separate or derived, subject to approvals.

### 16.4 Future implementation planning

- Do not start implementation/C.2.3+ until owner resolves open decisions and
  approves a contract/format. Prepare deterministic tests (matrix §14) before
  or alongside implementation under explicit approval; compare neural state,
  Intent, CoreCommand, results, final state, feedback, hashes/snapshots.
- Keep fixed-capacity integer-only allocation-free/no heap/no float/RNG/clock
  hot path; measure ESP32-C6 RAM/flash/timing and snapshot size before final
  layout/capacity decisions; no capacity increase automatic.
- Keep diagnostics transient/display-only; persist feedback only through
  approved serialization/derivation; include behavior-affecting feedback in
  hashes; preserve old snapshot compatibility/version rules.
- Stage owner decisions: C.2.3 semantic contract/timing/lifecycle, C.2.4
  sensor/persistence contract, C.2.5 factory/schema/snapshot compatibility, then
  implementation with test-first validation. Label every recommendation as
  non-binding.

---

## 17. Explicit Non-Decisions Requiring Owner Approval

C.2.2 makes none of the following decisions and implements none:

1. **No exact feedback channels/indices/schema selected:** no new input channels,
   no reserved input 39 repurpose, no sensor encoding fields/channel indices.
2. **No output channels or decoder changes selected:** no new action mapping,
   no simultaneous Move+Eat approval, no ActionCommand semantic change beyond
   documenting current behavior.
3. **No feedback timing/persistence representation selected:** previous-tick vs
   same-tick vs split vs derived-only remains open; event-once vs level remains
   open; no persistent feedback record/fields/placement/ownership selected.
4. **No Snapshot v4/extension or state-hash change approved:** Snapshot v3 format,
   section sizes, `state_hash_v3`, hashes, and old snapshot behavior remain
   unchanged in this phase.
5. **No Factory ID0/ID1/topology/weights/activation changes approved:** no
   recurrent topology, weights, biases, input/output wiring, or Pickup/Drop/Rest
   selection changes; no factory identity/version policy selected.
6. **No Gravity/tick-order/airborne policy change approved:** tick order,
   Gravity behavior, `supported` semantics, physiology, and C.1 open
   airborne/locomotion policy unchanged.
7. **No Core AI/Wander selected:** no Core alternate-direction selection, no
   fallback exploration/Wander, no hidden deterministic policy outside neural
   network; feedback/reporting only.
8. **No tests, implementation, evidence, or additional documents created:** no
   production/header/test/Desktop/CMake/evidence changes; no builds/tests run;
   no C.2.3 or later stage started.
9. **No exact failure-reason taxonomy or Pickup/Drop/Rest inclusion selected:**
   those are conceptual dimensions/open questions for C.2.3/C.2.4 and owner
   review; no behavior newly implemented.
10. **No claim of actual ESP32-C6 timing/RAM measurement:** all size estimates
    illustrative, assumptions labeled, no committed capacity/layout.

---

## 18. Source References

### Primary implementation sources verified in this phase

- `core/src/simulation.cpp`:
  - `Simulation::tick` starts line 1492; diagnostics reset 1493-1501;
    preflight/validation 1504-1547; Environment derivation 1537 area; Sense
    1551-1565; Decide 1567-1575; ActionCommand validation next; Move call
    around 1596 (`move_phase`); Interaction block around 1603-1884; Food Decay
    call/Flora Update/Gravity/Physiology/Death/Removal/Diagnostics through
    ~1974; `last_action_diagnostics` line 1975; `last_gravity_diagnostics`
    line 1989.
  - `Simulation::move_phase` line 1052-1184; `Simulation::gravity_phase`
    line 1422-1490; `Simulation::decay_items`, `update_flora`; `Simulation::
    remove_organism` / `find_death_drop_cell` lines 867-935; `Simulation::
    state_hash` below diagnostics (excludes diagnostic arrays).
- `core/include/neuralworld/simulation.h`:
  - `ActionExecutionDiagnostics` lines 19-30; `GravityExecutionDiagnostics`
    lines 31-38; `last_action_diagnostics`/`last_gravity_diagnostics`
    declarations; fixed diagnostic slot arrays lines ~149-151; tick doc
    comments.
- `core/include/neuralworld/controller.h`: `ActionKind`, `ActionCommand`
  fields/defaults, `Controller` read-only interface/no World access.
- `core/src/neural_io.cpp`: `encode_sensors` channel mapping (0..79 including
  `supported`, one-hot `last_intent`, ratios, item/food/freshness/plant/
  edible, reserved 39=0); `decode_action` Move channels 0..8/action channels
  9..13 strict positive unique maximum/default Move.
- `core/src/neural_controller.cpp`: `NeuralController::decide`, `evaluate`,
  slot binding/clearing/generation transitions, `state_hash`/`state_hash_v3`/
  `state_hash_impl` including neuron outputs/synapse records.
- `core/src/world.cpp`: `is_solid`, `body_at`, `can_place_body` (line 541),
  `move_body` (line 626), `place_item`, `can_place_item`, `blocks_soil`,
  `remove_body_deferred`, `remove_item_deferred`, `stabilize`; movement/gravity
  geometry and Soil/body/item/Plant/bounds blocking.
- `core/src/sensors.cpp` / `core/include/neuralworld/sensors.h`: `gather_sensors`
  fields and `supported` formula (three cells below `(x..x+2,y+3)` `is_solid`);
  full Sensor fields including body_x/y, alive, age not all encoded.
- `core/src/organism.cpp`: `initialize_organism`, `physiology_is_valid`,
  `advance_physiology` line 111-183 (basal/move/action/rest costs, fatigue
  recovery, health/starvation, age, death).
- `core/src/item.cpp`: `item_value_is_valid` (Food unit_nutrition>0, freshness
  allowed0..1000); item structures semantics.
- `core/src/neural_factory.cpp`: Factory ID0 schema3 topology and action output
  wiring (channels 0..8 movement, channel10 Eat etc; no positive Pickup/Drop/
  Rest action output wiring); Factory ID1 schema2 unchanged.
- `core/src/neural_network.cpp` / `core/include/neuralworld/neural_network.h`:
  `Network::evaluate` one-evaluation Q8.8/delay semantics, `reset_state`,
  `clear`, capacities 128/192, output_q8_8 persistence.
- `core/src/snapshot.cpp` / `core/include/neuralworld/snapshot.h`: Snapshot v3
  fixed controller/organism/world/Plant/Simulation sections, neuron output
  serialization/restore, canonical inactive validation, no diagnostics
  serialization, state hash composition/restore checks; `kV3ControllerSlotSize`
  (4637)/`kV3ControllerSectionSize` (148384) and organism fields including
  `intent`/`uniform_attempt_counter`.
- `core/src/simulation_session.cpp` / `core/include/neuralworld/
  simulation_session.h`: `create`/`reset`/`clear_state`, controller reset,
  session hashes.
- `docs/architecture/SIMULATION.md`: documented phase order, snapshot/
  diagnostic exclusions, Gravity/output/Sensor staging notes (source primary
  implementation above).

### Existing tests documenting verified current behavior

- `tests/test_simulation.cpp`: action/gravity diagnostics, invalid action,
  eat ground/carried/freshness/energy cap/conflict, Gravity supported/fall/
  blocked/dead-at-start/dying-in-physiology/action-diagnostic separation/energy-
  fatigue independence, soil stabilization.
- `tests/test_simulation_session.cpp`: production network/tick continuation,
  Gravity snapshot restore, B2 supported0-vs-Gravity-obstacle difference, stale
  target between Sense/Interaction, deterministic snapshot/restore cases.
- `tests/test_carry.cpp`: Pickup/Drop success/failure/full/overload/no
  direction/blocked targets/first inventory slot/conflict/death drop.
- `tests/test_decay_rest.cpp`: Food Decay/Eat freshness timing/zero freshness/
  rest recovery/fatigue0 no-op/passive recovery/movement cost/blocked move no
  cost/death inventory decay.
- `tests/test_plant_eat.cpp`: Plant eat formula/priority/counter/segment
  selection/no-bite no cost/marks segment/Flora removal/determinism/lifecycle.
- `tests/test_movement.cpp`: all directions, None intent, blocked Soil/bounds/
  body/diagonal/order/swap/follow/vacated, validation/stale/dead, movement
  outcomes and determinism.
- `tests/test_neural_controller.cpp`, `tests/test_neural_factory.cpp`,
  `tests/test_neural_io.cpp`: decoder action kinds/channels/defaults, production
  connectivity, recurrent controller state/hash.
- `tests/test_snapshot_v3_behavioral.cpp`, `tests/test_snapshot_v3_controller.cpp`,
  `tests/test_snapshot_v3_hash.cpp`, `tests/test_snapshot_v3_plants.cpp`: snapshot
  v3 restore/hash/old schema3 compatibility (existing baseline).

### Prior design context (read-only, not modified)

- `docs/analysis/stage06_3_c2_1_recurrent_research/RECURRENT_INITIALIZATION_RESEARCH.md`
- `docs/analysis/stage06_3_c1_owner_decisions/ARCHITECTURE_DECISIONS.md`
- `docs/analysis/stage06_3_c_neural_locomotion_design/NEURAL_LOCOMOTION_DESIGN.md`

### Verification boundary

Read-only source/test inspection was used for this design/research document; no
tests were added or run, no builds were performed, no production/header/test/
Desktop/CMake/evidence files were modified, and no exact feedback channel/
schema/persistence/version decision was made or implemented.


