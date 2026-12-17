# Stage 06.3-C.2.3.1 — Owner Architecture Decision Record
## Locomotion / Interaction Separation

Status: **OWNER ARCHITECTURE DIRECTION RECORDED — DESIGN ONLY — NO
IMPLEMENTATION AUTHORIZED**.

Baseline: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40`. No production code, headers, tests,
Desktop/Viewer, CMake, Factory ID0/ID1, topology, weights, decoder, sensors,
ActionCommand, tick order, Gravity, Snapshot v3, state hash, or existing
evidence were changed. All pre-existing modified and untracked files were
preserved.

This document records that the owner approved **Option D — Independent Intent
with Independent Core Validation** from Stage 06.3-C.2.3 as the architectural
direction. It records already-approved principles separately from open
decisions; it does **not** answer open questions on the owner's behalf and does
not authorize implementation.

### Sources studied / cross-checked

- `docs/analysis/stage06_3_c1_owner_decisions/ARCHITECTURE_DECISIONS.md`
- `docs/analysis/stage06_3_c2_1_recurrent_research/RECURRENT_INITIALIZATION_RESEARCH.md`
- `docs/analysis/stage06_3_c2_2_execution_feedback/EXECUTION_FEEDBACK_RESEARCH.md`
- `docs/analysis/stage06_3_c2_3_locomotion_interaction/LOCOMOTION_INTERACTION_CONTRACT.md`
- `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md`
- Current production source verified for physiology, tick order, decoder,
  Factory ID0/ID1, and Snapshot v3 facts cited below.

---

## 1. Approved Architectural Direction

### 1.1 Option D — Independent Intent with Independent Core Validation

The owner approves the architectural direction **Option D**:

The Neural Network forms two independent intentions:

1. **Locomotion Intent** — whether/where to move.
2. **Interaction Intent** — what interaction to perform, if any, with its own
   parameters.

Core independently validates and executes both commands (subject to the
combination/exception decisions still open below). Move and Interaction results
are distinct and must not be collapsed into a single `action_success` or
`moved` flag. Gravity remains an independent Core phase.

### 1.2 What this approval does NOT authorize

Approval of Option D fixes the architectural separation direction, but does
**not** approve or select:

- exact neural output channels or channel indices;
- number of output neurons;
- a new network schema;
- topology, weights, biases, or activation choices;
- a concrete `ActionCommand` field layout/format;
- a concrete decoder implementation, thresholds, or tie rules;
- permission to execute every possible Locomotion/Interaction combination
  simultaneously;
- Snapshot v4 or migration;
- state hash changes;
- new persistent fields/records;
- tick order changes;
- any implementation, Factory change, test, or evidence change.

The detailed combination policy, physiology, decoder thresholds/channels,
persistence/feedback format, Factory/schema/versioning, and old-controller
compatibility remain open in the Owner Decision Register (§10).

---

## 2. Separation of Intentions (Approved Semantics)

### 2.1 Locomotion Intent (approved architecture)

- Contains a movement direction **or `NoMove`**.
- Does **not** contain the Interaction direction.
- Core validates physical feasibility/geometry and executes/rejects the
  requested movement; Core does **not** choose an alternative direction on
  behalf of the network (ADR-01/ADR-07).
- A blocked Move must not be silently replaced by a different direction or
  Core Wander/fallback.

### 2.2 Interaction Intent (approved architecture)

- Contains an interaction type **or `NoInteraction`**.
- Contains its **own direction** when the selected operation is directional.
- Non-directional operations (Rest and any other non-directional interaction)
  must not be assigned an artificial/fake direction merely because current
  encoding has one `move` field.
- Interaction direction is architecturally independent of Locomotion direction.

### 2.3 Directional independence and named combinations

Locomotion direction and Interaction direction are architecturally independent.
The following named behaviors must be expressible/researchable semantically
(their actual simultaneous combination permission remains governed by §3/§5
where marked open):

| Named semantics | Architectural meaning | Status / notes |
|---|---|---|
| **NoMove + directional Interaction** | Locomotion intent explicitly NoMove; Interaction intent selects a direction-requiring operation with its own direction (e.g., directional Eat/Pickup/Drop). No artificial locomotion direction; Interaction direction must not be invented from a shared field or from Core choice. | Directions architecture approved; specific combinations `NoMove + Eat/Pickup/Drop` still **require separate confirmation** per §3. Interaction target/position/cost/Gravity semantics to be confirmed. |
| **Move + NoInteraction** | Locomotion intent Move(direction); Interaction intent explicitly NoInteraction. No Interaction result should be expected; Movement can succeed/block independently. | **Admissibility confirmed** per §3 (independent intent). Details of energy/feedback still per existing/open rules. |
| **Move East + Interaction West** | Independent directions: locomotion E and interaction direction W (for a directional Interaction). Must not be impossible solely because one encoder field was shared; actual combination permission depends on selected Interaction operation (Move+Eat/Pickup/Drop are still open combinations). | Architectural directional independence approved; concrete combination remains **open** where §3 marks it requiring confirmation. Target relative post-Move position/phase order per §4. |
| **NoMove + NoInteraction** | Explicit Locomotion NoMove and explicit Interaction NoInteraction; no Move attempt and no Interaction attempt. | **Permitted** per §3. Still subject to independent Gravity phase/current state; absence representation/decoder details remain open. |

Additional separation requirements from C.2.3 that remain architectural goals:
Locomotion and Interaction must not be conflated via a single default/fallback
action kind; absence of one must not silently create the other; Interaction
must not be approved merely by inference from Option D for combinations marked
open.

---

## 3. Combination Decision Register (Statuses as Approved/Open)

The owner-issued statuses below are authoritative for this checkpoint. Option D
approval does **not** automatically authorize all combinations; each row keeps
its explicit status.

| Combination | Owner status |
|---|---|
| Move + NoInteraction | **Independent intent; admissibility confirmed** |
| NoMove + NoInteraction | **Permitted** |
| NoMove + Eat | **Requires separate confirmation** |
| Move + Eat | **Requires separate confirmation** |
| Move + Pickup | **Requires separate confirmation** |
| Move + Drop | **Requires separate confirmation** |
| Move + Rest | **Requires separate confirmation** |
| NoMove + Pickup | **Requires separate confirmation** |
| NoMove + Drop | **Requires separate confirmation** |
| NoMove + Rest | **Requires separate confirmation** |

### 3.1 Per-combination analysis (no automatic permission)

For each row, "possible order" follows the unchanged phase order discussed in
§4 only if the combination is eventually approved; current implementation facts
are identified; energy/fatigue policies are **not** newly approved.

| Combination | Possible execution order (if approved; current order preserved) | Target position searched relative to | Energy / fatigue implications (current facts + open) | Interaction with Gravity | Required feedback (conceptual; exact fields open) |
|---|---|---|---|---|---|
| **Move + NoInteraction** (confirmed admissibility) | Locomotion/Move phase attempts requested Move; Interaction phase has no interaction operation. Current Core can express this via ActionKind Move + no interaction. | No Interaction target exists. | Current: Move cost/fatigue only on actual displacement; blocked Move no Move cost; basal always. No Interaction action cost since none. | Gravity independent after Flora Update/Physiology order; may move/return/cancel body independent of Move success/block. | Locomotion requested/accepted/Move result (success/blocked/NoMove distinction), explicit NoInteraction, Gravity result, final position/state. |
| **NoMove + NoInteraction** (permitted) | Neither Move nor Interaction operation executes; Sense/Decide/validation may accept explicit NoMove/NoInteraction; basal physiology continues; Gravity still runs. Current de facto equivalent `{MoveDir::None, ActionKind::Move}` is not an explicit contract representation. | No target. | Current: no Move/Interaction action cost; basal cost/health/age/passive fatigue recovery remain. Exact decoder absence/default semantics open. | Gravity independent; an unsupported body may still fall; `supported=0` is not fall proof; final body can change despite no Move/Interaction. | Explicit NoMove and NoInteraction (not accidental tie/default/Move), Gravity result, final state; feedback must not confuse absence with failed/blocked attempt. |
| **NoMove + Eat** (requires separate confirmation) | If approved: no Move phase translation; Interaction phase Eat executes using its own Interaction direction (or no direction for carried-Food fallback). Current ActionCommand `{move=E, action=Eat}` executes Eat East without physical Move, but does not represent independent NoMove Intent. | If directional: relative to current body center at Interaction phase (body did not translate); no Move shift. Carried-Food Eat can work without direction; ground Food priority/Plant probing semantics current. | Current if accepted as Eat-only: Eat action cost charged on successful consumption when `moved==0`, basal always; counter increments on all Eat attempts; zero nutrition/energy cap still consumption. Whether Interaction-only from explicit NoMove changes costs/fatigue is open; no new physiological rule approved. | Gravity independent after Interaction/Decay/Flora; could move unsupported body after Eat; plant/soil changes from Eat/Flora can affect Gravity. | NoMove distinct from blocked/absent; Interaction Eat requested/accepted/result (ground/carried/Plant/no target/stale/zero nutrition/Plant depletion as owner chooses), Gravity result, final state. |
| **Move + Eat** (requires separate confirmation) | If approved: Move phase (direction) then Interaction phase Eat (own direction) per fixed order; current Core does not execute both because action Eat skips Move; current Factory ID0 food/Plant behavior eats without locomotion. | If directional: relative to **post-Move** body position (current phase order); result can differ from pre-Move target; if Move blocked, relative to unchanged body. Carried Food fallback independent of direction. | Current code has no simultaneous policy: if both executed hypothetically, current physiology cost selection would apply Move cost/fatigue because `moved!=0` and suppress Eat action cost; whether both costs should apply, or Move+Eat allowed, is an explicit owner decision. | Interaction runs before Gravity; successful Move may change body/support/Soil; Eat may remove Food/Plant/alter Soil stabilization before Gravity; Gravity independent after both. | Separate Locomotion request/result and Interaction request/result; Eat attempt/target category/value distinct from Move; Gravity result/final displacement; no single success flag; cost/fatigue feedback per approved physiology. |
| **Move + Pickup** (requires separate confirmation) | If approved: Move phase (direction) then Interaction Pickup (direction) per fixed order; current ActionKind Pickup skips Move. | Pickup target relative to post-Move body center + own Interaction direction; Move can change/reveal/block/item/carry context; earlier slots' moves also relevant; no direction → valid no-op current. | Current simultaneous policy absent; hypothetical Move cost applies; current code would suppress Pickup cost when moved; Pickup requires ground item, inventory room/mass capacity; success when not moved currently charges pickup action cost. Cost/fatigue when both attempted/succeed/one fails is owner decision. | Pickup changes ground occupancy/Soil stabilization before Gravity; picked item carried mass affects later physiology/cost; Gravity after may move body independently. | Separate Move result and Pickup requested/accepted/result (success/no target/full/overload/no direction/etc as approved), carried/inventory effect, Gravity/final; no `picked` alone as generic action success. |
| **Move + Drop** (requires separate confirmation) | If approved: Move phase, then Interaction Drop with own direction per fixed order; current Drop skips Move. | Drop target relative to post-Move current body + Interaction direction (may target vacated/other cell); Move stabilization can change target cell/Soil; earlier organisms can alter; first valid inventory slot current selection. | Hypothetical Move cost applies; current code would suppress Drop cost when moved; Drop success currently costs drop action cost only when `moved==0`; moved target placement does not cost by itself. Both-cost/fatigue policy and first-slot/failure handling owner decision. | Drop ground item may block later Gravity/Soil or be picked later; Interaction stabilization before Gravity; Gravity independent may move body. | Separate Move outcome, Drop requested/accepted/result/first-slot/target/placement failure, item ground/inventory state, Gravity/final; no Core alternative target/direction. |
| **Move + Rest** (requires separate confirmation) | If approved: Move phase could attempt translation; Rest has no direction/target and Interaction sets rested iff fatigue>0; current Rest skips Move (ActionKind non-Move). | No Interaction target; Rest cannot receive artificial direction. | **Critical current fact:** if both moved and rested were ever true, tick Physiology sets action_cost only when `moved==0`, then `advance_physiology` uses `if (moved)` branch for fatigue increase and ignores `else if (resting)` recovery; `rested` flag could be true from Interaction fatigue>0 before Movement cost/fatigue applied. Whether Move+Rest allowed, Rest blocks Move, Move cancels Rest, recovery/cost/fatigue combination is open; no new physiological rule approved. | Gravity independent; Rest does not affect Gravity; if Move succeeds and unsupported, Gravity may still move/return; final position not determined by Rest. | Separate Move requested/result and Rest requested/effective/no-op/suppressed; no `rested` + `moved` contradiction hidden; cost/fatigue outcome per owner-approved physiology; Gravity/final. |
| **NoMove + Pickup** (requires separate confirmation) | If approved: no Move translation; Pickup Interaction phase with own required direction; current ActionKind Pickup already executes without physical Move. | Relative to current body center + Pickup direction; no Move shift. | Current Pickup-only: success charges pickup action cost if `moved==0`, basal always; failure/no direction/overload no pickup cost; inventory/carried mass changes affect future carry costs. Confirmation needed for explicit NoMove+Pickup semantics/direction/cost and no artificial locomotion; no new rule approved. | Pickup changes ground occupancy/Soil stabilization/carry mass; Gravity independent after. | Explicit NoMove vs blocked/absent; Pickup requested/accepted/result (success/failure category), direction/target if approved, inventory/ground effect, Gravity/final. |
| **NoMove + Drop** (requires separate confirmation) | If approved: no Move translation; Drop Interaction phase with own required direction; current ActionKind Drop already executes without physical Move. | Relative to current body center + Drop direction; no Move shift. | Current Drop-only: success charges drop action cost if `moved==0`, failure no drop cost, basal always; inventory/carried mass changes; first valid inventory slot/no target fallback current. Confirmation needed for NoMove+Drop semantics/cost; no new rule approved. | Ground item placement can affect later Gravity/soil or later organisms; Interaction stabilization before Gravity; Gravity independent. | Explicit NoMove, Drop requested/accepted/result/placement reason if approved, item ground/inventory effect, Gravity/final. |
| **NoMove + Rest** (requires separate confirmation) | If approved: no Move; Rest has no direction/target; Interaction sets rested iff fatigue>0, Physiology recovery/cost; current `{None,Rest}` works as Rest-only. | No target/direction; must not require artificial direction. | Current Rest-only: fatigue>0 -> `rested=true`, rest action energy cost + rest recovery; fatigue0 -> `rested=false`, no rest cost, passive branch; basal/health/age normal. Confirmation needed for explicit NoMove+Rest coupling/cost/fatigue/absence feedback; no new rule approved. | Gravity independent after; unsupported body may still fall even with NoMove+Rest; Rest does not alter Gravity. | NoMove and Rest explicit; Rest requested/effective vs fatigue0 no-op vs suppressed; cost/fatigue outcome per approved policy; Gravity/final; no artificial direction. |

**Status discipline:** Move+NoInteraction and NoMove+NoInteraction are the only
combination rows with confirmed admissibility/permitted status in this
checkpoint. All other rows remain explicitly **requires separate
confirmation**; Option D approval must not be cited as implicit permission.

---

## 4. Independent Core Validation (Approved Principles + Open Edges)

### 4.1 Approved architecture

- Core receives two independent intentions: Locomotion Intent and Interaction
  Intent.
- Core validates Locomotion and Interaction independently.
- The result of one operation must not automatically substitute/replace the
  intent or outcome of the other.
- Core does not choose a direction on behalf of the neural network.
- Failure of one operation must not, by itself, automatically cancel the second
  operation.
- These are architectural principles for future contracts; they do not by
  themselves approve specific simultaneous combinations (§3), modify tick
  order, change physiology, or implement mechanics.

### 4.2 Concrete exceptions / physical constraints to research (open)

The "failure of one does not automatically cancel the other" principle is
architectural; the following concrete cases must be explicitly resolved by
owner/design research before implementation and must not be assumed away:

- Whether a blocked/rejected Move leaves Interaction target position/semantics
  unchanged (current phase order would use unchanged body position) or whether
  any combination is prohibited when Move fails.
- Whether a successful Move changing position/occupancy/Soil affects the
  availability/position of Interaction target and how this is represented.
- Physical dependence between operations on the same body: Move collision with
  target/Item/Plant/body, Interaction dropping/picking items affecting Gravity
  or Soil, Move stabilization altering Drop target, Rest/fatigue/movement
  interaction, death/removal/lifecycle.
- Whether a failed Interaction (no target/stale/overload/blocked target) should
  leave successful Move result/feedback intact and costs/fatigue per approved
  policy.
- Invalid command validation (failed tick) vs valid command with blocked/no-op
  result; what happens when only one of two commands is invalid (owner decision;
  current ActionCommand validation is single command and fails whole tick).
- Which combinations are allowed to execute simultaneously at all (§3); Core
  independent validation must not be interpreted as automatic simultaneous
  execution of all rows.
- Interaction target re-resolution when earlier organisms/operations change
  World; order/determinism/feedback reporting across both intents.

Core must not invent new mechanics to resolve these; any new behavior requires
explicit owner approval/design in later stages.

---

## 5. Phase Order and Target Semantics

### 5.1 Unchanged base phase order

The current tick phase order is preserved as the baseline for further research
and is **not changed** by this ADR:

`Preflight → Environment derivation → Sense → Decide → ActionCommand
validation/command acceptance → Move → Interaction → Food Decay → Flora Update
→ Gravity → Physiology → Death Marking → Removal → Diagnostics →
tick_count++`.

In particular the relative order **Move → Interaction → Gravity** is retained.
No tick reorder, no second evaluation, no interaction after Gravity, and no
other phase-order change is authorized.

### 5.2 Verified current target/position behavior (fact, not blanket approval of all combinations)

- `Interaction` currently runs after `Move` and before `Food Decay`, `Flora
  Update`, `Gravity`, `Physiology`, `Death`, `Removal`.
- Current Interaction directional probes use the **current body position at
  Interaction time** (`body center + 2*Interaction direction`), i.e., after Move
  phase has applied any successful Move and after earlier organisms' Move/Soil
  stabilization; if Move was blocked/NoMove/NoInteraction, current body is
  unchanged.
- Current Interaction re-resolves targets live from World/Inventory/Plant
  (not from Sense-time snapshot or saved target id); earlier organisms' slots
  can consume/move/change targets first. Cell occupancy/Plant/Soil conditions
  checked by Interaction are current at that phase.
- Current Core distinguishes invalid command validation error (failed tick) from
  valid blocked/no-target/no-op result; current `ActionExecutionDiagnostics`
  only reports booleans for survivors and is transient/not persistent.
- Current `Organism::intent` is updated only by `ActionKind::Move` in current
  single-command semantics; how independent Locomotion/Interaction intents affect
  persisted intent/sensors is open (see §10).

### 5.3 Phase-order/target questions explicitly left open

These questions are recorded for resolution/confirmation; current verified
behavior is not itself the final independent-intent contract:

1. **Interaction target relative to Move:** Should Interaction target/probe be
   resolved relative to the **post-Move** body position (verified current phase
   order) for all approved simultaneous combinations, or any exception/priority
   policy? This must be explicitly confirmed before implementation of approved
   Move+Interaction combos.
2. **Blocked Move:** If Move is blocked, Interaction uses unchanged body
   position under current order; should this remain per-combination, and what
   feedback/reporting explains Move failure vs Interaction execution?
3. **Successful Move changes target availability:** Success may open/block
   cells/Soil, change object target position, pick/drop/drop targets relative
   new body; what contract/feedback must expose target validity/availability and
   stale outcomes?
4. **Target became unavailable/stale:** How should current live re-resolution
   and deterministic no-op behavior be exposed/classified for independent
   intents? Is stale/no-target/failure reason required in feedback; does
   Interaction still execute after Move failure (principle vs exceptions)?
5. **Gravity after Interaction:** Gravity remains independent after Interaction
   and may move/return/cancel body position; final position may change after
   Interaction result. How are Move Result, Interaction Result, Gravity Result,
   final displacement kept separate and fed back next tick?
6. **Result separation:** Confirm contract for requested Locomotion/Interaction
   vs validated/accepted commands vs executed results vs Gravity/final state, no
   single `action_success`; exact fields/channels/reasons remain open per §5/§6
   and C.2.2/C.2.3.

No phase reorder is proposed; any future change would require separate explicit
justification and owner approval.

---

## 6. Physiology — Verified Current Facts and Owner Decisions

### 6.1 Verified current implementation

`core/src/simulation.cpp` Physiology block (around lines 1902–1926) and
`core/src/organism.cpp` `advance_physiology` (lines 111–183):

- Tick computes `action_cost = 0`; **only when `moved[i] == 0`** does it select
  one successful Interaction/Rest cost in precedence order:
  `ate ? eat_action_cost : picked ? pickup_action_cost : dropped ?
  drop_action_cost : rested ? rest_energy_cost_per_tick : 0`.
- If `moved[i] != 0`, `action_cost` remains 0 for Interaction in current tick
  code; then `advance_physiology(phys, tuning_, action_cost, carried_mass,
  moved, resting)` is called.
- `advance_physiology`:
  - cost = `basal_cost_per_tick + activity_cost_milli` + (if `moved`)
    `movement_energy_cost(phys,tuning,carried_mass)` (base move cost + carry mass
    cost + fatigue-dependent cost calculated from pre-increment fatigue);
  - subtract cost from energy clamped `[0,max_energy]`;
  - health: if energy==0 subtract starvation damage else add regeneration,
    clamped `[0,max_health]`; if health==0 set `alive=false`;
  - fatigue: if `moved` increase by `fatigue_per_move` + carried-mass term
    clamped max_fatigue; `else if (resting)` decrease by
    `rest_recovery_per_tick` (clamp0); `else` decrease by
    `fatigue_recovery_per_tick` (clamp0); `age_ticks++` saturating.
- Current Interaction Rest sets `rested[i]=1` iff `phys.fatigue > 0` at
  Interaction time (after Move phase but before Physiology movement/fatigue
  update).
- Current single-command `ActionKind` gate means `moved` and any Interaction
  action cannot coexist now, except in hypothetical independent Option D
  combinations. If both `moved==true` and `resting==true` were supplied to
  `advance_physiology` under future simultaneous behavior, the `if (moved)`
  branch would take precedence: rest recovery and rest energy cost branch would
  not apply, while the `rested` flag might still be true from Interaction. This
  is a currently unhandled policy interaction, not an approved rule.
- Current failed/blocked Move (`moved==false`) charges no movement cost/fatigue;
  blocked Move does not prevent Interaction under current ActionKind non-Move
  semantics only because a non-Move action never attempted Move; independent
  simultaneous behavior would require explicit policy. Successful Interaction
  currently costs Eat/Pickup/Drop when moved==0; no-op/zero-result failed
  Interaction charges no action cost; basal always applies.

### 6.2 Owner decisions required (not decided here)

- **Independent costs:** Should Move and Interaction be paid independently when
  both are requested/executed (including successful Move + successful
  Interaction), or should current suppression of Interaction action cost when
  `moved==true` be retained/modified?
- **Move + Eat:** If Move+Eat is separately approved, may both Move and Eat
  costs apply? What about Eat failure/success with successful Move, and Eat
  consumption with zero nutrition/energy cap?
- **Move + Rest:** Is Move+Rest allowed? Should Rest block Move, should Move
  cancel/suppress Rest with explicit reporting, or may both effects/cost apply?
- **Rest/Move fatigue interaction:** How are fatigue increase (Move) and rest
  recovery (Rest) computed when both occur; does current moved-branch precedence
  stand or change; can `rested` be true when moved?
- **Successful Move + failed Interaction:** What cost/fatigue applies to each
  attempted/succeeded operation; does Interaction failure still incur any cost;
  does Move result remain unaffected?
- **Blocked Move + successful Interaction:** Confirm no Move cost, Interaction
  cost/fatigue/result behavior (current moved0 would apply Interaction action
  cost if successful and not otherwise changed), and whether Interaction target
  position remains current body position.
- **Pickup/Drop/Rest simultaneous cost/effect rules:** If any combinations are
  approved, define success/no-op/failure cost and fatigue/recovery semantics;
  no automatic application of new physiology.
- **Health/energy/death edge interactions:** Whether combined costs can cause
  starvation/death in same tick and how death marking/removal/feedback treat
  combined results.
- **Intent persistence:** How Locomotion/Interaction intents affect persisted
  `Organism::intent`/sensors/`uniform_attempt_counter` when both exist; no
  semantic repurposing approved.

No new physiological rule is approved by Option D; existing behavior is
recorded as verified fact only. No timing/cost tuning/values/topology changes.

---

## 7. Decoder and Tie Semantics — Architectural Requirements

### 7.1 Approved architectural requirements

- **Independent Locomotion decoder** conceptually selects Locomotion Intent
  (direction or NoMove) from its own semantic group/rule.
- **Independent Interaction decoder** conceptually selects Interaction Intent
  (type or NoInteraction plus its own direction where required) from its own
  semantic group/rule.
- **Absence of intent must be an explicit semantic result**: NoMove and
  NoInteraction must be distinguishable from failed/blocked attempt, from an
  invalid command, and from accidental default/fallback of another group.
- **Tie one group must not accidentally choose action of another group**:
  Locomotion tie/ambiguity must not trigger Interaction selection; Interaction
  tie/ambiguity must not trigger/force Move or replace Locomotion except an
  explicitly documented owner rule (not default assumption).
- **No Interaction must not automatically mean Move**: absence of Interaction
  Intent is not permission/command to move; Locomotion group alone determines
  Move/no-move.
- **No Locomotion must not block Interaction** by encoding/default: with
  Locomotion NoMove/absent, a valid Interaction intent (if its combination is
  separately approved) must be representable without artificial direction from
  Locomotion.
- Directions of Locomotion and Interaction are independent architectural
  parameters; non-directional Interaction (e.g., Rest) must not get artificial
  direction.
- **Open:** exact channels, indices, thresholds, tie values, absence encoding/
  enum/default, decoder function/API, output channel count, output neuron count,
  network schema, weights/topology, invalid-combination treatment, whether
  thresholds reuse `kActionThresholdQ8_8`/strict `>0` etc.
- Current decoder facts are historical baseline only: channels 0..8 movement
  (unique positive max, None channel8, tie/nonpositive -> None); channels 9..13
  ActionKind (unique positive max; tie/nonpositive -> default Move); action gate
  suppresses Move; current global decoder has no schema/factory/version argument.
  None of these current behaviors is approved as the future independent decoder
  contract.

### 7.2 Decoder open questions

Exact Q8.8 threshold policy (strict positive vs offset/threshold), tie semantics
inside each independent group, handling of equal maxima across electrodes,
absence representation (`NoMove`/`NoInteraction`/NoCommand) at output/API level,
whether outputs can express all independent combinations or only owner-approved
subset, invalid combination handling (decoder validity vs Core validation
error), and backward compatibility/versioning for old network outputs. No
values/indices/channels selected here.

---

## 8. Feedback Contract — Approved Separation and Open Details

### 8.1 Approved separation

Future feedback must keep separate dimensions (building on ADR-02 and C.2.2):

- **Locomotion requested** (direction/NoMove), **accepted/validated Core
  command**, **executed result** (succeeded/blocked/not-executed/suppressed/
  failure class if approved);
- **Interaction requested** (type/NoInteraction/own direction), **accepted/
  validated Core command**, **executed result** (success/failure/no-op/stale/
  zero-nutrition/Plant fate/Pickup/Drop/Rest effective/absent/suppressed as
  approved);
- **Gravity result** (fell/no-fall/blocking/support context as approved);
- **final state** and final displacement/current physical state;
- never collapse into a single `action_success`/`moved` flag; no explicit
  outcome reported as if another operation's failure/success.

### 8.2 Timing and source principles (from C.2.2 / C.2.3)

- Current pipeline one neural evaluation per living organism per tick before
  Move/Interaction/Gravity; next neural evaluation can consume outcomes from
  previous completed tick only if represented/derived and approved; no
  same-tick feedback/second evaluation authorized.
- `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` are transient host
  read-only, cleared at tick start, not serialized/hashed, incomplete; cannot be
  sole persistent feedback across snapshot/reset/restore/replay.
- Environmental Sensors are current-state observations, not causal execution
  history; sensors/encoder currently omit outcome/attempt/reason/body delta/
  alive/age; cannot substitute for causal feedback.
- Diagnostics may expose same facts to Viewer but not be required state.
- Required feedback timing/format/encoding/persistence, event-consume-once vs
  level, failure-reason granularity, channels, indices, Snapshot v3/v4 changes,
  hash inclusion, old snapshot restore policy, and lifecycle clearing all
  remain **open** (see C.2.2; no fields/format/channels approved here).

---

## 9. Factory, Schema, Decoder Versioning, Snapshot Compatibility

### 9.1 Verified current facts

- **Factory ID0** (`build_default_network`): schema3, 80 inputs/14 outputs,
  94 neurons (80 Input +14 Output), 50 enabled synapses, Identity activation,
  biases0, no Hidden/recurrent topology. Output channels currently all used:
  0..8 movement directions incl None, 9..13 ActionKind (Move/Eat/Pickup/Drop/
  Rest). Food/Plant inputs drive both movement channels and Eat channel10;
  current single-command semantics yield Eat with no locomotion.
- **Factory ID1** (`build_default_network_schema2`): schema2, 64 inputs/14
  outputs, 78 neurons (64 Input +14 Output), 0 synapses. It is a historical
  baseline and **must not be changed without separate owner decision**.
- **Current output channels are not approved as the future independent decoder
  contract.** Schema3 output channel count is14 (`channel <
  output_channel_count(3)`), current constants and validation; no channel
  index/count/topology is selected for independent Locomotion + Interaction.
- **Snapshot v3:** controller slot fixed4637 bytes, section148384 bytes
  (32 slots); every neuron/synapse record fixed; bound controller factory kinds
  accepted only0/1; bound schema accepted2/2 or3/3; old saved schema3 networks
  restore as stored without migration; inactive neuron/synapse canonical rules;
  diagnostics not serialized/hashed; `state_hash_v3`/controller hash includes
  factory kind/seed, slot binding, active counts/revision/schema, all neuron
  records/output_q8_8 and all synapse records.
- **Global decoder:** `decode_action(NeuralOutputs)` has no schema/factory/
  version argument. Restored Bound controllers are evaluated directly on next
  tick under current global decoder code; changing decoder/ActionCommand/Core
  semantics can change behavior of old restored controllers even when their
  saved topology/output bytes are preserved.

### 9.2 Required research / open future decisions (not decided here)

- **Changing Factory ID0:** evolve ID0 in place (same factory kind0, new
  topology/outputs/weights; old snapshots restore old topology but new global
  decoder may reinterpret it) vs new Factory ID/legacy baseline split vs
  preserving ID0 untouched and using a separate approved factory. No choice.
- **Schema4/versioning:** whether independent intents require new output channel
  count/schema (e.g., schema4), new input/feedback channels, new factory/network
  validation/serialization, and how new behavior version is identified. No
  schema4/snapshot version decision.
- **Old Bound Controllers restored from Snapshot v3:** how they retain legacy
  decoder/Core interpretation and/or topology/weights/outputs. Need explicit
  compatibility policy; current restore keeps old topology but global semantics
  could change. No migration/version choice.
- **Old Snapshot v3 and state hash:** preserve old v3 snapshots/reset/restore
  behavior; decide baseline update/known vectors/evidence and whether new
  persistent fields/feedback require new version and hash composition. No v4,
  migration, or hash change approved.
- **Replay/determinism:** deterministic replay across old/new network/factory/
  decoder semantics, state hash composition, snapshot bytes, multi-tick feedback
  and restores; define owner-approved acceptance/evidence baselines before
  implementation.
- **Decoder versioning:** factory kind/schema vs explicit decoder version/model
  identity; how old Bound controller decode semantics are preserved while new
  independent decoder introduced; no implementation/format chosen.
- **Embedded capacity:** output neuron/synapse count, schema arrays, snapshot
  section sizes, fixed RAM/flash/runtime; fixed capacities128/192/32 slots and
  Factory ID0 94/50; free slots not automatic permission; no capacity increase
  approved; ESP32-C6 measurements later if implementation approved.

---

## 10. Gravity and ADR-06

- Gravity remains an independent Core phase; no tick order change; no Gravity
  change in this decision.
- Locomotion/Interaction separation does **not** authorize horizontal movement
  during actual falling; `supported=0` is not proof of free fall; `supported`
  is not `fell`; blocked/no-fall vs actual fall must remain distinguishable.
- ADR-06 remains **OPEN** from C.1: G1 (locomotion every tick then Gravity), G2
  (suppress locomotion only on actual fall), G3 (explicit airborne policy)
  alternatives and consequences for tick order, energy/fatigue, collisions,
  deterministic replay, diagnostics are not decided here.
- Future architecture must separately analyze and represent:
  1. **Locomotion Intent** (network request including NoMove);
  2. **Core Move Result** (accepted, succeeded/blocked/no move/failed/exceptions);
  3. **Gravity Result** (independent physics fall/no-fall and context);
  4. **Final State** (net position/displacement and world/physiology/lifecycle).
- No Core alternative direction/Wander/hidden AI; Gravity result separate from
  Move result and Interaction result; Interaction target/feedback remains
  separate from Gravity.

---

## 11. Owner Decision Register

### 11.1 Already approved decisions (this checkpoint / prior accepted ADRs)

1. **Option D architectural direction:** Independent Intent with Independent
   Core Validation approved as direction; Locomotion Intent and Interaction
   Intent are independent, each with own semantics/parameters; Core independently
   validates both; Move and Interaction results distinct (no single
   `action_success`); Gravity remains independent phase.
2. **Locomotion Intent semantics:** direction or NoMove; no Interaction
   direction inside Locomotion Intent; Core does not choose alternative
   direction/Wander.
3. **Interaction Intent semantics:** interaction type or NoInteraction; own
   direction when directional; Rest/non-directional interactions must not get
   artificial direction.
4. **Directional independence:** Locomotion direction and Interaction direction
   are architecturally independent (NoMove+directional Interaction, Move+own
   Interaction direction, etc. must be expressible semantically as applicable
   to approved combos); Channel/encoding details open.
5. **Core independent validation principles:** Core receives two independent
   intents, independently validates them; result of one does not automatically
   substitute for other's intent; does not choose direction; failure of one does
   not by itself automatically cancel the second (architectural principle;
   concrete exceptions/physical constraints still open).
6. **Combination statuses in §3:** Move+NoInteraction admissibility confirmed;
   NoMove+NoInteraction permitted; all other listed combinations require
   separate confirmation. No automatic permission inferred from Option D.
7. **Phase order preserved:** Move → Interaction → Food Decay → Flora Update →
   Gravity → Physiology → Death/Removal unchanged as baseline; no tick-order
   change.
8. **Decoder architectural requirements:** independent Locomotion and
   Interaction decoders; absence explicit semantic result; tie of one group must
   not accidentally pick action of other; no Interaction must not automatically
   mean Move; no Locomotion must not block Interaction; thresholds/channels/
   indices/schemes/weights open.
9. **Feedback separation requirement:** separate Locomotion
   requested/accepted/executed/result; Interaction requested/accepted/executed/
   result; Gravity result; final state; no single action-success flag; causal
   feedback must not be replaced by environmental sensors/transient diagnostics;
   persistence/Snapshot details open.
10. **Factory facts and ID1 protection:** Factory ID0 schema3 94 neurons/50
    synapses; Factory ID1 schema2 78 neurons/0 synapses; ID1 unchanged without
    separate decision; current output channels not approved future decoder
    contract.
11. **Gravity/ADR-06:** Gravity independent; separation does not allow
    horizontal movement during actual falling; ADR-06 open preserved;
    Locomotion Intent/Core Move Result/Gravity Result/Final State separately
    analyzable.
12. **No implementation authorized:** all code/tests/Factory/topology/decoder/
    sensor/ActionCommand/tick order/Gravity/Snapshot/hash/evidence changes
    require later owner-approved stages.

### 11.2 Open owner decisions (all unresolved; not answered here)

1. **All §3 combinations requiring separate confirmation:** NoMove+Eat,
   Move+Eat, Move+Pickup, Move+Drop, Move+Rest, NoMove+Pickup, NoMove+Drop,
   NoMove+Rest — allowed/prohibited/conditional/priority? Exceptions to
   "failure one does not automatically cancel other"? Exact physical constraints?
2. **Target/phase semantics for approved combinations:** Confirm Interaction
   target relative post-Move current body (current code) vs any exception;
   blocked Move behavior; successful Move changing target availability; stale/
   unavailable target treatment; Gravity after Interaction; separate results
   (all detailed questions §4.2/§5.3).
3. **Core two-command validation/API/ActionCommand:** concrete independent
   command/result representation, single invalid part behavior (whole tick error
   vs per-intent reject), validation ordering, result semantics, error vs valid
   no-op; no format chosen.
4. **Decoder details:** exact Locomotion/Interaction output channels/indices/
   counts, output neuron allocation, thresholds/tie/absence/default/invalid
   rules, whether `kActionThresholdQ8_8`/strict-positive semantics retained;
   no values/channels/weights selected.
5. **Physiology decisions §6.2:** independent Move/Interaction costs; Move+Eat
   both costs; Move+Rest allowed/Rest blocks Move; fatigue/recovery/precedence;
   successful Move+failed Interaction; blocked Move+successful Interaction;
   Pickup/Drop/Rest costs; energy/health/death edge interactions; no new rules
   approved.
6. **Intent persistence/legacy fields:** meaning of `Organism::intent`/
   `Sensors.last_intent` when both intents exist; `uniform_attempt_counter`
   semantics preservation; no repurposing approved.
7. **Feedback details:** exact fields/reason granularity/absence/suppressed/
   attempt-vs-success categories, feedback encoding/input channels, persistent
   Core feedback vs derived state, event-once vs level, lifecycle reset/death/
   slot-reuse clearing, timing exact contract, C.2.2/C.2.4 decisions; no
   channels/fields selected.
8. **Factory ID0 policy and schema:** evolve ID0 in place vs new factory ID vs
   legacy baseline; output channel count/schema4?; topology/weights/output
   neurons/synapses; whether old ID0 behavior is changed/frozen; ID1 preservation
   policy; no changes selected.
9. **Snapshot/state hash/migration:** Snapshot v3 compatibility for old/new
   controllers, decoder versioning/factory kind, state hash updates/known vectors/
   baseline evidence, persistent feedback fields/version, Snapshot v4/migration;
   no v4 or migration decision.
10. **Old Bound Controller restored from Snapshot v3:** compatibility/legacy
    decoding policy for old topology/outputs under future global decoder/Core;
    whether legacy behavior preserved and how identified; old snapshots no
    migration now.
11. **Replay/acceptance/Viewer:** deterministic replay/evidence expectations,
    Viewer diagnostics for separate intents/results, old/new baseline acceptance
    comparisons; no Viewer changes.
12. **Combination-specific interaction with Gravity/ADR-06:** how approved
    Locomotion+Interaction combinations work under actual falling/airborne policy
    G1/G2/G3; `supported=0` vs fall; cost/collision/feedback; no decision.
13. **Embedded capacity/budget:** output neuron/synapse/schema/snapshot RAM/code
    costs, fixed capacity usage, ESP32-C6 measurements, performance budgets; no
    capacity increase/measurements claimed.
14. **Mandatory behavioral acceptance scenario list:** which §15 C.2.3 matrix
    cases (and combinations/tie/absence/cost/old-new replay/snapshot) are
    mandatory acceptance before implementation; no list approved here except
    general principles in prior ADRs.

### 11.3 Questions requiring experimental validation (design/research later; no experiments authorized now)

These require controlled future experiments/measurements only after owner
approval; no code/tests were run in this phase:

- Behavioral consequences of each approved combination (if owner approves):
  post-Move target availability/soil stabilization/earlier-organism conflict,
  stale target/Plant depletion, Move+Gravity cancellation with Interaction
  effect, multi-organism ordering.
- Cost/fatigue/health/death trade-offs for simultaneous independent actions,
  including current moved-suppresses-action-cost/Rest branch behavior and
  proposed policy alternatives; observable energy/fatigue trajectories.
- Independent decoder tie/absence behavior and network output distribution near
  Q8.8 saturation/ties/thresholds; how absence vs tie vs failure affects
  behavior.
- Old vs new Factory ID/decoder behavior under restored v3 Bound controllers,
  old snapshots/reset/rebind/known vectors/replay/evidence differences.
- Persistent feedback alternatives (derived-state-only vs persistent record)
  under snapshot/restore/multi-tick continuation/lifecycle/replay; C.2.2 matrix
  validation.
- Embedded ESP32-C6 RAM/flash/CPU/snapshot-size measurements for any approved
  output/feedback/schema/topology changes; no numbers without measurement.
- Acceptance behavior evidence for continuous exploration, blocked/success/
  Gravity/Interaction adaptation without hidden Core AI; Viewer diagnostics
  usefulness without making diagnostics state.

### 11.4 Questions dependent on future Snapshot/Factory decisions

- Whether independent intents require new output schema/channel count/output
  neurons/synapses/factory identity/factory kind; whether schema4 is needed;
  whether ID0 is evolved or new factory used; whether ID1 legacy path decodes
  under old semantics; decoder versioning identity.
- How old Snapshot v3 Bound Controller topologies/outputs are interpreted after
  global decoder/Core contract change; compatibility/legacy policy; migration or
  accepted behavior change; old empty schema3 restore/no-migration policy.
- Whether pending feedback/intent needs persistent serialized fields/records;
  Snapshot version (v4/extension) and fixed section sizes; `state_hash_v3`
  unchanged or future hash composition; known vectors/evidence/replay updates;
  validation/canonical inactive records; old snapshot round-trip tests.
- Capacity/snapshot size/output neuron allocation and embedded resource budget
  decisions tied to factory/schema/version plan.
- Whether feedback is stored in existing `output_q8_8`/state with new semantics
  (not permitted without decision) or separate serialized record; factory/
  controller ownership and clearing/generation binding.
- Any migration/legacy feature flags or factory-version routing without changing
  old snapshots/hashes; implementation planning only after these decisions.

---

## 12. Next Stages (Sequence and Dependencies; Not Started)

No next stage is started by this document.

1. **C.2.4 — Sensor / Feedback Input Contract (design only, after owner
   review):**
   - Depends on open decisions: approved Locomotion+Interaction combinations;
     target/phase semantics for Move vs Interaction; independent direction/
     absence/tie semantics; feedback dimensions (Locomotion/Interaction/Gravity/
     final; requested/accepted/executed/result; failure reasons); whether feedback
     is derived or persistent; ownership/lifecycle/event-vs-level; cost/fatigue
     rules where they affect feedback; current sensors vs missing information.
   - Deliverable should define conceptual sensor/feedback contract, required
     input/feedback dimensions, timing/causal boundaries, persistence vs derived
     analysis, failure-reason granularity, and open owner decisions; must not
     choose channels/indices until approved (no exact channels/schema here).
2. **C.2.5 — Factory / Version / Compatibility Contract (design only, after
   C.2.4 or coordinated with it):**
   - Depends on open decisions: output channel count/indices/schema4?; Factory
     ID0 evolution vs new Factory ID vs legacy; Factory ID1 preservation;
     decoder versioning/global decoder semantics; output neuron/synapse capacity
     and embedded budget; old Bound Controller restore behavior; Snapshot v3
     compatibility/Snapshot v4/migration decision; state hash/known vectors/
     replay/evidence; persistent feedback fields/serialization/ownership;
     validation/factory kind/header policy.
   - Deliverable should define factory/schema/decoder/version compatibility
     policy and owner decision options/impacts; no implementation/Napshot v4
     change without explicit separate approval.
3. **Only after C.2.4 and C.2.5 are owner-approved:** separate implementation
   planning (scope, tests, baseline/evidence updates, ESP32-C6 validation,
   old/new compatibility tests, deterministic matrices including C.2.1/C.2.2/
   C.2.3 test designs). No implementation, tests, builds, or production changes
   now. The sequence depends on unresolved items in §11.2/§11.4; C.2.4/C.2.5
   must not infer approvals for combinations/phases/costs/schema/snapshot from
   Option D.

---

## 13. Sources and Verification Boundary

### Verified current source files/functions cross-checked

- `core/include/neuralworld/controller.h`: `ActionKind`, `ActionCommand`,
  single `Controller::decide` interface/no World access.
- `core/include/neuralworld/organism.h` / `core/src/organism.cpp`:
  `MoveDir`, `Organism::intent`, `uniform_attempt_counter`, `Physiology`,
  `advance_physiology` (lines111–183 cost/fatigue/rest/health/age/death).
- `core/include/neuralworld/neural_network.h` / `core/src/neural_network.cpp`:
  capacities128/192, schema2/3 output14, Q8.8 evaluate, `output_q8_8`,
  output channel validation.
- `core/src/neural_factory.cpp`: Factory ID0 schema3 wiring (94 neurons/50
  synapses, movement channels0–8/Eat10), Factory ID1 schema2 (78 neurons/0
  synapses), ignored build context.
- `core/src/neural_io.cpp`: `encode_sensors` current 80 inputs; `decode_action`
  current channels0–8/9–13, unique positive max/tie/default Move semantics, no
  schema/factory/version parameter; `kActionThresholdQ8_8` declared but unused
  currently.
- `core/src/neural_controller.cpp`: decide/evaluate/bind/rebind/clear,
  default `ActionCommand{}` on failure/dead, state hashes.
- `core/src/simulation.cpp`: `Simulation::tick` line1492 full order, Move
  helper line1052, Interaction block around1601–1885, Gravity line1422,
  Physiology block around1902–1926, diagnostics population/diagnostic APIs
  lines1950–2000, Death/Removal; current `if (moved[i]==0)` action-cost
  selection and `advance_physiology` arguments.
- `core/src/sensors.cpp` / `core/include/neuralworld/sensors.h`:
  `Sensors` fields and `gather_sensors` current probes/support.
- `core/src/world.cpp`: `can_place_body`/`move_body`, item/body/Plant/Soil
  placement/stabilization mechanics relevant to target/phase semantics.
- `core/src/snapshot.cpp` / `core/include/neuralworld/snapshot.h`: v3 fixed
  controller slot4637/section148384, factory kinds0/1 acceptance, schema2/3,
  canonical neuron/synapse validation, old network restore no migration,
  diagnostics excluded, hash composition/verification.
- `core/src/simulation_session.cpp`: session create/reset/controller reset,
  hashes/factory allowlist.
- Existing tests read for verified baseline behavior: decoder tie/kind tests,
  simulation action/gravity diagnostics/movement/eat/rest/carry tests,
  simulation_session B1/B2 production/snapshot/Gravity tests, snapshot v3 tests.

### Documents studied (read-only; not modified)

- `docs/analysis/stage06_3_c1_owner_decisions/ARCHITECTURE_DECISIONS.md`
- `docs/analysis/stage06_3_c2_1_recurrent_research/RECURRENT_INITIALIZATION_RESEARCH.md`
- `docs/analysis/stage06_3_c2_2_execution_feedback/EXECUTION_FEEDBACK_RESEARCH.md`
- `docs/analysis/stage06_3_c2_3_locomotion_interaction/LOCOMOTION_INTERACTION_CONTRACT.md`
- `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md`

### Verification boundary

This phase used read-only source/test/document inspection. No tests were added
or run, no builds/CMake/compiler were executed, no production/header/test/
Desktop/Viewer/CMake/Factory/topology/weight/sensor/decoder/ActionCommand/
tick-order/Gravity/Snapshot/state-hash/evidence files were modified, and no
staging/commit/push/reset/rebase/stash/amend/checkout/switch/clean/delete/move/
rename/revert operations were performed. Only the new owner-decision directory
and this single document were created.

