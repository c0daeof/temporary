# Stage 06.3-C.2.4.1 — Sensor / Feedback Owner Decision Record

Status: **SELECTED DESIGN DIRECTION RECORDED — DESIGN ONLY — NO
IMPLEMENTATION AUTHORIZED**.

Baseline verified directly against the repository: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40`. All pre-existing modified and
untracked files were preserved. No source, header, test, CMake, Viewer,
Factory, topology, weights, decoder, sensor, ActionCommand, tick-order,
Gravity, physiology, Snapshot v3, state hash, or evidence change was made.

The project owner delegated technical feedback-architecture recommendations to
ChatGPT; the selections below record the resulting selected design direction
for owner review. They are **design decisions only**, do not authorize
implementation, and must be distinguished from verified current-code facts and
open decisions.

Labels:

- **Verified:** directly observed in current repository source/tests.
- **Selected:** selected design direction in this record (owner-review).
- **Open / owner decision:** requires later explicit design/approval.
- **Former open item superseded only where stated:** see §8 combination update.

---

## 1. Executive Summary

1. **Model A (previous-tick feedback) is selected.** Each living organism gets
   exactly one normal neural evaluation per tick, using current observations
   plus feedback from the preceding completed tick. There is no second
   evaluation between Move and Interaction, no same-tick feedback injection into
   an already completed evaluation, and no Core behavioral replacement.
   Outcomes from tick N are delivered at tick N+1, preserving the current
   phase order and Option D independent-intent architecture.
2. **Four feedback information groups remain distinct:** Locomotion feedback,
   Interaction feedback (operation-specific Eat/Pickup/Drop/Rest semantics),
   Gravity feedback (independent of neural Locomotion), and final-state
   observations (current state, separate from causal feedback). No single
   `moved`/`success` flag may merge them; Gravity displacement is not neural
   Locomotion; `supported == 0` does not prove falling.
3. **Neural feedback is a compact, behaviorally meaningful categorical
   interface; diagnostic detail is richer and separate.** At minimum the network
   must distinguish no intent, operation not attempted, accepted-and-executed,
   blocked/unsuccessful, and meaningful state change (with operation-specific
   differences retained). Viewer/Core diagnostics may expose richer rejection/
   target/blocker/capacity/effect/cost/coordinate detail without requiring every
   diagnostic field as a neural input. No input indices, Q8.8 values, schema
   numbers, neuron counts, or synapse weights are prescribed.
4. **Feedback from the preceding completed tick must remain available to the
   next neural decision, including across a Snapshot save/restore boundary.**
   The storage mechanism is not selected here. The record rejects as
   unapproved shortcuts storing arbitrary feedback in existing
   `Neuron::output_q8_8`, overloading `Organism::intent`, treating transient
   Desktop diagnostics as authoritative feedback, or silently changing Snapshot
   v3. Dedicated persistent feedback state, versioned Snapshot extension/new
   version, and a carefully bounded causally sufficient alternative are
   compared; the likely need for persistent feedback creates a Snapshot
   compatibility dependency and a later owner decision.
5. **Initial combination policy is selected as a conservative first behavioral
   set:** Allowed — NoMove+NoInteraction, Move+NoInteraction, NoMove+Eat,
   Move+Eat, NoMove+Rest; Not authorized — NoMove/Move+Pickup, NoMove/Move+Drop,
   Move+Rest. This updates the C.2.3.1 open statuses for NoMove+Eat, Move+Eat,
   and NoMove+Rest into this initial policy and explicitly denies Pickup/Drop
   and Move+Rest in the initial contract. It does not authorize implementation.
6. **Move+Eat requires major future contract work and has verified source-level
   obstacles.** Current Core uses one ActionCommand with an ActionKind gate
   that makes Eat suppress physical Move, uses one shared direction field for
   Locomotion/Interaction, and Current Physiology suppresses Interaction action
   cost whenever `moved == true`. Selected semantics require independent
   directions, Move before Interaction, post-Move target resolution, blocked
   Move not auto-cancelling valid Eat, successful Move not guaranteeing Eat
   success, no replacement target/direction, independent outcome reporting,
   Gravity separate, and separate physiological accounting (Move+Eat must not
   suppress Eat's applicable action cost merely because Move succeeded). These
   require later decoder/Core/feedback/persistence/physiology contracts; no code
   changes are made now.
7. **Physiological accounting must be independent of a shared `moved` flag.**
   Verified current code selects Eat/Pickup/Drop/Rest action cost only when
   `moved==0` and applies movement cost/fatigue in `advance_physiology` when
   `moved`; those are implementation facts, not the future independent-accounting
   contract. Exact cost values/triggers for unsuccessful attempts, fatigue
   precedence, basal, caps, starvation, health, death remain open and require a
   source-grounded physiology contract before implementation.
8. **Gravity remains an independent phase and separate result.** A compact
   previous-tick Gravity outcome may become a neural input if later sensor
   allocation approves; this does not authorize horizontal locomotion during
   falling, neural falling velocity, persistent falling state, Core replacement
   behavior, Gravity rule/order changes, or resolution of open ADR-06 G1/G2/G3.
9. **Lifecycle is deterministic and identity-scoped:** first decision after
   creation has neutral/no-previous-feedback; normal tick-to-tick feedback is
   from the immediately preceding completed tick; reset clears to neutral; a
   failed/aborted tick publishes no partial/new completed feedback; death/
   removal discard feedback and no removed-organism feedback leaks; slot reuse/
   generation changes start neutral and reject old generation feedback; Snapshot
   save/restore preserves pending feedback needed for continuation. Existing
   `OrganismId` slot/generation mechanism already exists in Simulation/Snapshot/
   Controller identity and must be audited/sufficient rather than inventing a
   new persistent generation field.
10. **Factory/legacy principles are selected without choosing the Factory
    strategy:** old Bound Controllers must not silently receive reinterpreted
    feedback semantics; new feedback input contract must be version-identifiable;
    old schema2/schema3 networks retain defined legacy behavior; ID1 is not
    modified incidentally; old Snapshot v3 network outputs are not silently
    reinterpreted under a new decoder. Factory ID0 evolution/new ID, schema4
    layout, output count/topology, decoder version representation, and legacy
    implementation are mandatory C.2.5 decisions and remain open.
11. **Viewer remains read-only diagnostics, not behavioral state.** The future
    presentation should separate Neural Locomotion Intent, Neural Interaction
    Intent, Core acceptance per intent, Core execution results per intent,
    Gravity result, final position/support, physiology consequences, and
    feedback delivered to next neural evaluation. The current `Position changed`
    OR calculation (`moved || fell`) must be corrected conceptually so it does
    not claim net position change when Move/Gravity cancel; no Viewer changes
    are authorized now.
12. **No implementation, C.2.5, tests, builds, or persistent format decisions
    are made here.** The next sequence is C.2.4.1 owner review → C.2.5 Factory/
    Version/Compatibility Contract → dedicated Snapshot persistence design if
    needed → detailed physiology/simultaneous-action contract if needed →
    separate implementation planning → implementation only after explicit owner
    approval.

---

## 2. Authority and Scope

### 2.1 Required documents studied / source-audited

- `docs/analysis/stage06_3_c1_owner_decisions/ARCHITECTURE_DECISIONS.md`
- `docs/analysis/stage06_3_c2_1_recurrent_research/RECURRENT_INITIALIZATION_RESEARCH.md`
- `docs/analysis/stage06_3_c2_2_execution_feedback/EXECUTION_FEEDBACK_RESEARCH.md`
- `docs/analysis/stage06_3_c2_3_locomotion_interaction/LOCOMOTION_INTERACTION_CONTRACT.md`
- `docs/analysis/stage06_3_c2_3_1_owner_decisions/LOCOMOTION_INTERACTION_DECISIONS.md`
- `docs/analysis/stage06_3_c2_4_sensor_feedback/SENSOR_FEEDBACK_INPUT_CONTRACT.md`
- `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md`
- Current production source audited directly (see §18): `Simulation::tick`,
  `gather_sensors`/`encode_sensors`, `NeuralController::decide`/`evaluate`,
  `Network::evaluate`, Move/Interaction/Gravity phases, `advance_physiology`,
  Action/Gravity diagnostics, Snapshot v3 serialization/restore/hash,
  Factory ID0/ID1, Desktop Viewer diagnostics, and relevant tests.

### 2.2 Document authority and non-goals

- This record selects design directions for owner review **only**. It does not
  modify Source/Factory/Snapshot/decoder/physiology/Viewer/tests or authorize
  implementation.
- Selected directions are not implementation approvals. Unresolved items remain
  open and must not be inferred from selected principles (e.g., Move+Eat
  allowed policy does not approve a channel layout, decoder, schema4, Factory
  modification, or physiology values; persistent-feedback requirement does not
  approve Snapshot v4 or specific fields).
- Current implementation facts are labeled **Verified** and are distinct from
  **Selected** future direction; current code is not retroactively compliant
  with selected future principles (notably Move+Eat simultaneous execution,
  independent physiology accounting, persistent feedback restore, and Viewer
  position-change semantics).

---

## 3. Frozen Architectural Decisions

### 3.1 Inherited approved principles

- **ADR-01 Neural authority:** Neural network remains sole behavioral decision
  source. Core gathers observations, validates intents, executes permitted
  operations, applies physical constraints, produces results/feedback. No Core
  behavioral replacement, hidden Wander fallback, automatic movement on NoMove,
  replacement direction, or hidden AI state machine.
- **ADR-02** perception/decision/execution feedback three-part separation with
  requested direction/action, Move result, Gravity result, final delta separate.
- **ADR-03** continuous neural exploration intent generation independent of Food
  presence/`supported==1`; no Core execution authority/falling permission.
- **ADR-04** Locomotion/Interaction separation; **Option D** selected in C.2.3.1:
  independent Locomotion and Interaction intents, independent directions,
  independent Core validation/execution, separate results.
- **ADR-05** stateful neural behavior primary direction; recurrent topology/
  initialization/weights open; neural state separate from Core feedback.
- **ADR-06** Gravity independent physical phase; `supported==0` not proof of
  falling; horizontal locomotion during actual falling remains OPEN (G1/G2/G3);
  Core no alternative movement direction.
- **ADR-07** Core geometry validation only; no hidden deterministic direction/
  exploration support; any support requires separate approval.
- **ADR-08** C++17, fixed-capacity, deterministic integer-oriented Core hot path,
  no heap allocation/floating point/random behavior/wall-clock dependency in
  Core hot path; capacities128 neurons/192 synapses/32 controller slots remain;
  current Factory ID0 94 neurons/50 synapses; free slots are constraints, not
  automatic permission for capacity increase.
- **C.2.3.1 Option D owner record:** Locomotion Intent (direction/NoMove, no
  Interaction direction); Interaction Intent (type/NoInteraction, own direction
  when directional, no artificial direction for Rest/non-directional); unless
  separately updated, Core independently validates both intents; result of one
  does not substitute for other's intent; Core does not choose direction;
  failure of one does not by itself auto-cancel second (exceptions/physical
  constraints to research); current tick phase order preserved baseline;
  Snapshot v3 untouched; no implementation authorized.

### 3.2 Current tick baseline preserved (verified)

`Preflight → Environment derivation → Sense → Decide → Validate ActionCommand →
Move (`move_phase`) → Interaction → Food Decay → Flora Update → Gravity
(`gravity_phase`) → Physiology → Death Marking → Removal → Diagnostics →
tick_count++`.

No phase reorder, no second Move/Interaction evaluation, no Gravity reorder is
authorized by this record.

### 3.3 Amendment to combination statuses

C.2.3.1 had only Move+NoInteraction (admissibility confirmed) and
NoMove+NoInteraction (permitted), with NoMove+Eat, Move+Eat, NoMove+Rest,
Move+Rest, Pickup/Drop combinations requiring separate confirmation. This record
supplies the initial selected policy in §8:

- **Allowed initial policy:** Move+NoInteraction, NoMove+NoInteraction,
  NoMove+Eat, Move+Eat, NoMove+Rest.
- **Not authorized initially:** NoMove+Pickup, Move+Pickup, NoMove+Drop,
  Move+Drop, Move+Rest.

This only updates those combination statuses for the next implementation design;
it does not authorize implementation or alter other open C.2.3.1/C.2.4 items.

---

## 4. Selected Timing Model

### 4.1 Selected Model A — previous-tick feedback

**Selected design direction:** Feedback from a preceding **completed** tick is
available to the next neural evaluation; exactly one normal neural evaluation
per organism per simulation tick.

Intended causal sequence:

1. At tick N, Core gathers current world/organism observations (Sense) and the
   neural evaluation receives those observations plus feedback produced by the
   preceding completed tick (N-1).
2. Network evaluates once and produces independent Locomotion and Interaction
   intents (Option D; exact decoder/API pending).
3. Core validates and executes the permitted intents under approved phase order
   and combination policy.
4. Gravity executes independently.
5. Physiology and lifecycle processing complete.
6. Core produces feedback for the next neural decision (for surviving organisms
   with a next decision; see lifecycle).
7. At tick N+1, the network receives that feedback with current observations.

**Selected timing requirements:**

- Exactly **one** normal neural evaluation per living organism per simulation
  tick.
- **No second evaluation** between Move and Interaction or elsewhere in the
  tick.
- **No same-tick feedback injection** into an evaluation already completed.
- **No Core-generated behavioral replacement** (no direction choice, no
  automatic exploration/Wander, no fallback action).
- Deterministic ordering and explicit feedback lifecycle/ownership (§11).
- Feedback associated with the correct organism identity/generation
  (`OrganismId` slot+generation; no leakage across reuse; §11).
- No tick order changes (Move before Interaction before Food Decay/Flora/Gravity
  etc. preserved).

### 4.2 Rationale against same-tick/split alternatives

- Current verified `Simulation::tick` calls `controller.decide` once per living
  organism before any Move/Interaction/Gravity mutation; `NeuralController::
  evaluate` does `encode_sensors → Network::evaluate → decode_action`; no
  post-execution neural callback exists. One evaluation per tick matches current
  architecture and deterministic snapshot/tick assumptions.
- Same-tick feedback would require a second neural evaluation or phase
  reordering, increasing fixed cost/state transitions, changing which command
  is actionable in a tick, complicating invalid-command/failure ordering and
  Snapshot/hash timing, and risking Core orchestration becoming behavioral
  authority; Option D does not authorize it.
- Split execution with a possible second evaluation (e.g., Interaction evaluated
  after Move result) changes tick semantics/evaluation count, could let one
  phase's result affect another evaluation, adds state/cost/complexity, and
  requires explicit schedule/authority decisions; current phase baseline and
  single evaluation are preserved instead.
- Previous-tick Model A cleanly separates causal outcomes (requested/accepted/
  attempted/result/Gravity/final) across tick boundary while preserving Core
  validation/execution and neural decision authority. It requires explicit
  feedback persistence/derivation to avoid relying on transient diagnostics.

### 4.3 Current verified facts relevant to timing

- `Simulation::tick` (core/src/simulation.cpp line1492) resets diagnostics at
  start, performs Preflight, derives Environment, Sense all living organisms
  ascending slots, Decide all living organisms ascending slots before mutation,
  validates commands, Move (`move_phase` line1052), Interaction, Food Decay,
  Flora Update, `gravity_phase` (line1422), Physiology (lines ~1902–1926),
  Death marking/Removal, diagnostics population (lines1950–1972), tick_count
  increment; failures can abort with no rollback of earlier controller state
  changed during Decide.
- `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` are transient,
  non-serialized, non-hashed host diagnostics, not feedback passed to
  `NeuralController::decide`; current encoded inputs do not contain previous
  operation results. Thus future Model A feedback needs explicit approved
  representation/inputs/persistence; current diagnostics cannot implement it.
- Deterministic ordering: organism slots ascending for Sense/Decide/Move/
  Interaction/Physiology/Removal; Gravity pre-phase y descending/slot ascending;
  feedback capture/delivery must preserve deterministic ordering and never use
  heap/random/wall-clock in Core hot path.

---

## 5. Feedback Dimensions

**Selected design direction:** Keep four distinct information groups; do not
collapse into a single success/moved flag; operation-specific differences
retained; diagnostic richness may exceed minimal neural interface.

### 5.1 Group A — Locomotion feedback

At minimum conceptually distinguish:

- **NoMove** (no locomotion intent requested);
- **requested direction** (direction requested by Locomotion Intent; independent
  of Interaction direction);
- **accepted/rejected** (Core validation acceptance vs invalid/rejected command);
- **not attempted** (intent exists but operation not attempted/suppressed per
  contract/rejected combination policy);
- **attempted and blocked** (valid Move attempted but geometry prevents
  displacement; optional reason detail diagnostics);
- **executed displacement** (successful Move changes body coordinates by one
  cell in requested direction; no Gravity merging).

**Do not merge Gravity displacement into Locomotion success.** Move result and
Gravity result are separate; final position/delta is a separate observation.

### 5.2 Group B — Interaction feedback (operation-specific)

At minimum conceptually distinguish:

- **NoInteraction**;
- **requested operation** (Eat/Pickup/Drop/Rest, own direction when directional;
  no artificial direction for Rest);
- **accepted/rejected**;
- **not attempted**;
- **attempted without a target** (where applicable);
- **attempted but unsuccessful** (operation-specific failure classes; e.g.,
  Eat no target/stale/non-edible, Pickup overload/capacity/blocked target,
  Drop blocked target/empty, etc. as approved);
- **successful state change**;
- **partial or zero-value result where meaningful** (quantity decrement/Plant
  bite/partial, zero nutrition/energy-cap consumption with state mutation).
- Eat, Pickup, Drop, and Rest must **not** be forced into an identical result
  vocabulary: Eat has target/consumption/zero-nutrition/Plant depletion; Pickup
  has inventory capacity/load/carried state; Drop has placement/first inventory
  slot/ground state; Rest has fatigue effectiveness/no world mutation/no
  direction.

### 5.3 Group C — Gravity feedback

Keep separate from neural Locomotion:

- **Gravity attempted / not applicable** (eligibility/attempt concept; details
  owner/contract pending);
- **displacement** (Gravity moved body one cell downward);
- **blocked / no displacement where distinguishable** (support/obstacle/bounds/
  ineligible distinction as approved; current diagnostic only fell boolean);
- **final support observation** (current support state after tick; final state,
  not proof of fall).

Do not infer a falling state from `supported == 0`; no neural falling velocity,
persistent falling state, horizontal movement while falling, Core direction
choice, or Gravity rule/order changes. Gravity result separate from Move.

### 5.4 Group D — Final-state observations

Keep current-state observations separate from causal feedback:

- final position or position delta if approved later (delta requires previous
  position capture/encoding decision; current body coords in Core but not encoded
  neural input);
- supported (current derived three-cell Soil/OOB condition; not Gravity result);
- energy, health, fatigue (current ratios encoded; cumulative, not cost cause);
- inventory/carry state (current counts/mass ratios; identity/outcome absent);
- relevant local environment (terrain/neighbors/items/food/freshness/Plant/
  edible current sensors);
- lifecycle status where meaningful (active/dead/removed; dead/removed no next
  decision).

Do not duplicate every diagnostic field as a neural input. Final state is
state-like current observation; causal feedback is previous-tick event/result;
they must not substitute without demonstrating causal sufficiency.

---

## 6. Neural Inputs versus Diagnostics

### 6.1 Selected minimal behaviorally meaningful neural interface

The network should be able to distinguish at least:

1. **No intent** (explicit absence/NoMove/NoInteraction semantics);
2. **Operation not attempted** (intent exists but not attempted/suppressed/
   unauthorized combination policy);
3. **Operation accepted and executed** (accepted Core command and execution
   outcome);
4. **Operation blocked or unsuccessful** (valid attempt/geometry/target failure
   etc., with operation-specific meaning retained where it matters);
5. **Operation completed with a meaningful state change** (displacement/
   consumption/inventory/ground/fatigue/energy etc.; partial/zero-value
   distinction where meaningful).

- Where **operation-specific differences matter**, retain them (Locomotion
  NoMove/direction/blocked/displacement; Eat target/zero-value/partial/
  Plant-depletion/Flora; Pickup capacity/carried; Drop blocked target/first
  slot; Rest effective/no-op; Gravity fell/blocked/support).
- Prefer **compact categorical feedback** over a large collection of raw
  numerical diagnostic values for neural inputs.
- Preserve separation between Locomotion feedback, Interaction feedback,
  Gravity feedback, and final-state observations; do not require all
  diagnostics as neural input.
- Do **not** prescribe exact input indices, Q8.8 encodings, schema numbers,
  neuron counts, synapse weights, thresholds, or vocabulary enum layout here;
  those belong to later design/owner decisions.

### 6.2 Viewer/Core diagnostics may expose richer detail

Diagnostic presentation may include (non-authoritative for deterministic
continuation): exact rejection reason; geometry blocker category; target
category; target disappearance/staleness; capacity failure; nutrition/biomass
effects; Gravity blockage details; actual coordinate changes; physiological
cost/recovery; differentiation of accepted/attempted/blocked/no-target/etc.
Rich details need not all be encoded as neural inputs. Diagnostics remain
host-side/read-only unless an approved persistent feedback representation
explicitly stores a selected subset.

---

## 7. Persistence Requirement

### 7.1 Selected semantic requirement

**Selected:** Feedback from the preceding **completed** tick must remain
available to the next neural decision, **including after a Snapshot
save/restore boundary**.

Rationale:

- Feedback carries causal information (e.g., accepted/blocked/stale/
  zero-value/partial/attempt/Gravity/physiology cost distinctions) that cannot
  always be reconstructed from final world/organism state.
- A restored session must continue deterministically identically to continuous
  execution.
- Snapshot continuation must not silently lose information the next neural
  decision expects.

**Storage mechanism is NOT selected by this task.** The record does not approve
a buffer layout, field placement, serialization format, Snapshot version,
migration policy, or hash composition.

### 7.2 Explicitly rejected unapproved shortcuts

- **Storing arbitrary feedback in existing `Neuron::output_q8_8`:** verified
  persistent/serialized neural state exists but `output_q8_8` is overwritten by
  network evaluation, Q8.8 clipped/quantized, lacks independent Core feedback
  validation/lifecycle, conflates neural computation with feedback truth, and
  cannot losslessly preserve categorical causal semantics. Not approved.
- **Overloading `Organism::intent`:** current `intent` is last Move intent only
  (updated only by ActionKind::Move, used by `last_intent` sensor), persists in
  Snapshot v3 with existing semantics; cannot encode independent Locomotion/
  Interaction/Gravity/result feedback without semantic break. Not approved.
- **Treating transient Desktop diagnostics as authoritative feedback:**
  `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` are transient,
  cleared at tick start, not serialized/hashed, incomplete; Desktop/Viewer is
  read-only display, not persistent feedback authority.
- **Silently modifying Snapshot v3:** v3 has fixed layouts/static sizes/
  factory kinds/schema restrictions/hash composition; changing fields/hash/
  old-snapshot semantics silently is prohibited. No Snapshot v3 modification.

### 7.3 Possible future mechanisms (compared, none selected here)

| Mechanism | Determinism/replay/restore | Hash/version/atomic restore | Fixed memory/legacy/compatibility |
|---|---|---|---|
| **1. Dedicated persistent feedback state** (Core/Simulation/organism/controller-owned fixed records, separate from neural state) | High if fixed deterministic capture/order/ownership/clearing/event-level semantics; survives replay/restore because serialized/hash-covered | Requires deterministic state hash coverage and Snapshot layout/version/validation; fixed records increase snapshot/memory; atomic restore needs validate/canonical checks; likely Snapshot extension/new version decision | Fixed quantifiable per-slot/per-organism cost (no heap/FP/RNG); old v3 snapshots lack fields -> compatibility/default/version policy; old Bound Controllers/legacy behavior; no capacity increase automatic |
| **2. Versioned Snapshot extension / new Snapshot version** (explicit versioned serialization of pending feedback/state) | High if version/schema/layout/update/consumption/restore fully defined; replay version-specific | New format/version/hash composition/validation/atomic staging; old v3 preserved under compatibility policy; no `state_hash_v3` silent change | Additional fixed snapshot size/RAM/code/validation; version dispatch/legacy; embedded budget/ESP32-C6 measurement; owner architecture decision required (no v4 approved) |
| **3. Carefully bounded alternative** (e.g., deterministic derivation from existing persisted state/approved history sufficient to prove exact causal semantics and restore continuation, or narrowly scoped extra state ratcheted to existing version only if proven) | Only if it provably preserves all required causal distinctions and exact restore/replay equivalence; derived-final-state-only fails many distinctions; ad hoc hidden history fails determinism/restore | Must still define hash/restore/atomic semantics; if new state needed returns to mechanism 1/2; no silent v3 semantics changes | Avoids new fields only for provably derivable subset; may require schema/sensor changes; must not overload existing fields/neural state; bounded/embedded proof and legacy compatibility required |
| **Transient/derived feedback only** (for comparison) | No persistent feedback; only final-state derivable facts; restore continuation loses causal event history/attempt/stale/block reasons not in saved state; cannot satisfy full selected persistence requirement | No new feedback hash; existing v3 state/sensors; new schema/encoding changes separate; atomic restore existing | Lowest memory but insufficient for causal persistence/restore where outcomes differ with same final state; may be supplemental not full solution |

The likely need for persistent feedback creates a **Snapshot compatibility
dependency**: fixed v3 layout/schema/factory/hash rules do not include feedback
records; any new persistent feedback record must be versioned/serialized/hashed
and old snapshots/old Bound Controllers must have defined behavior. No Snapshot
v4 layout, migration, hash composition, or serialization implementation is
approved in this record.

---

## 8. Simultaneous Action Policy

### 8.1 Selected initial combination policy (for next implementation design)

| Locomotion | Interaction | Initial policy |
|---|---|---|
| NoMove | NoInteraction | **Allowed** |
| Move | NoInteraction | **Allowed** |
| NoMove | Eat | **Allowed** |
| Move | Eat | **Allowed** |
| NoMove | Pickup | **Not authorized** |
| Move | Pickup | **Not authorized** |
| NoMove | Drop | **Not authorized** |
| Move | Drop | **Not authorized** |
| NoMove | Rest | **Allowed** |
| Move | Rest | **Not authorized** |

This is a conservative first behavioral combination set. It updates the C.2.3.1
open combination register for these rows as noted in §3.3; it does not
authorize implementation or any other combination outside this table. In
particular all Pickup and Drop combinations listed are not authorized in this
initial contract, and Move+Rest is not authorized; NoMove+Rest is allowed.

### 8.2 Rationale recorded

- Move+Eat is essential for useful locomotion toward Food and while moving
  performing Interaction without forcing Eat to suppress movement.
- NoMove+Eat preserves stationary feeding.
- Pickup/Drop introduce inventory/target/placement semantics requiring separate
  design; not authorized in initial policy.
- Rest is non-directional and should not combine with locomotion in initial
  contract; NoMove+Rest remains standalone available.
- Move+NoInteraction and NoMove+NoInteraction continue allowed as previously
  confirmed/permitted.

### 8.3 Execution semantics to investigate and specify (selected direction, implementation open)

- Locomotion and Interaction directions are independent (Locomotion direction/
  NoMove independent of Interaction operation/direction).
- **Move is processed before Interaction** under existing phase order.
- Interaction target resolution uses the **actual post-Move position** (current
  phase order applies Move first; target is resolved live at Interaction phase).
- A **blocked Move does not automatically cancel** an otherwise valid Eat
  (architectural decoupling; concrete exceptions/physical constraints still
  require contract specification).
- A **successful Move does not guarantee Eat success**; Eat may have no target/
  stale/invalid/etc independent of Move.
- Interaction must not choose a replacement target or direction; Core does not
  choose alternative direction/behavior.
- Gravity remains after Interaction and Flora Update, independent; final
  position must distinguish Move displacement from subsequent Gravity
  displacement, plus Interaction result (which does not translate body
  directly).
- Exact decoder/ActionCommand/Core validation/API for two independent intents
  and enforcement of allowed/unauthorized combinations remain open design work;
  no implementation authorized.

### 8.4 Verified source-level obstacles/inconsistencies to address later (facts, not changes)

- **Single ActionCommand/action gate:** current `ActionCommand{MoveDir move;
  ActionKind action}` and `move_phase` translate only when `action ==
  ActionKind::Move`; Eat/Pickup/Drop/Rest skip Move and use `command.move` as
  Interaction direction; Rest ignores direction. Current decoder can populate
  both groups (Factory ID0 Food/Plant drives movement and Eat channel), but Core
  current behavior is Eat-only when action Eat—no simultaneous Move+Eat. Future
  selected Move+Eat/Eating-at-move requires independent command/API/decoder/
  Core phase semantics not present today.
- **Shared direction field:** one `move` field cannot express independent
  Locomotion/Eat directions (e.g., Move E + Eat W) or separate explicit NoMove
  + directional Eat identity; current `{E,Eat}` means Eat East no Move. Future
  selected independent directions require representation/decoder/API changes;
  no channels/indices selected.
- **Interaction target/phase:** current Interaction runs after Move for all
  living organisms; target probe uses current body center+2*Interaction
  direction and live World/Inventory/Plant; earlier slots Move/Interaction alter
  occupancy/target; stale/no-target/fallback behavior current; no target
  replacement by Core. Current single-command path cannot execute Move+Eat, so
  post-Move Eat semantics are a future contract requirement, not current
  behavior.
- **Physiology moved suppression:** current Physiology action-cost selection
  happens only if `moved[i]==0`, choosing Eat/Pickup/Drop/Rest cost; if `moved`
  non-zero, `action_cost` remains0; `advance_physiology` adds movement cost/
  fatigue if moved and applies `else if (resting)` recovery only when not moved.
  This verified code conflicts with selected independent physiology accounting
  for Move+Eat (Move+Eat must not accidentally suppress Eat's applicable action
  cost merely because Move succeeded) and Move+Rest policy; later physiology
  contract/implementation required; no physiology change now.
- **Gravity/position reporting:** current Gravity runs after Interaction/Flora;
  `moved`/`fell` are separate transient diagnostics; final Move+Gravity net
  position can cancel/offset; current Viewer `Position changed = moved || fell`
  is not net position change. Future separate result/delta/feedback needed;
  selected Gravity rule unchanged.
- **Unauthorized combinations:** current Core does not enforce an initial
  allowlist for Pickup/Drop/Move+Rest because single-action model has no
  simultaneous intents; future contract must enforce selected policy without
  hidden Core replacement/behavior—exact decoder/validation behavior for
  unauthorized combinations is open (reject/never emit/Core error semantics),
  no implementation approved.
- **Decoder/Factory/Snapshot compatibility:** current global decoder, Factory
  ID0 94/50 schema3, ID1 78/0 schema2, Snapshot v3 fixed factory kinds0/1/
  schemas2/3; changing to independent intents/feedback inputs/decoder may
  require C.2.5 version/factory/schema/snapshot decisions; old Bound Controllers
  cannot silently receive new feedback semantics/inputs. No changes now.

---

## 9. Physiology Principles

### 9.1 Selected physiological independence principles

**Selected design direction:** The future contract must **not** use a shared
`moved` flag as a substitute for independent action accounting.

- **Locomotion cost** is associated with actual successful Locomotion execution
  according to Locomotion's own rule.
- **Interaction cost/recovery** is associated with the relevant Interaction
  operation according to its own rule.
- **Failure in one intent does not automatically suppress the other intent's
  physiological accounting** (architectural principle; exact failure-cost
  triggers still open).
- **Gravity displacement is not neural Locomotion** and must not incur neural
  Move cost.
- **Rest remains non-directional**; no artificial direction. Move+Rest is not
  authorized in the initial combination policy (§8).
- **Move+Eat must not accidentally suppress Eat's applicable action cost merely
  because Move succeeded.** Both operations' costs/effects must be accounted
  independently per their own rules.
- **Exact cost values, cost triggers for unsuccessful attempts, fatigue
  precedence, basal cost, energy caps, starvation, health, and death semantics
  require a source-grounded physiology contract before implementation.** No new
  values/formulas/triggers are approved in this record.

### 9.2 Verified current `moved`-dependent behavior (source-grounded)

From `core/src/simulation.cpp` Physiology block (lines ~1902–1926) and
`core/src/organism.cpp` `advance_physiology` (lines111–183):

- Tick computes `action_cost = 0`; **only when `moved[i] == 0`** it selects one
  successful action cost in precedence:
  `ate -> eat_action_cost; else picked -> pickup_action_cost; else dropped ->
  drop_action_cost; else rested -> rest_energy_cost_per_tick`. If `moved[i] !=
  0`, `action_cost` remains0 (Interaction action cost currently suppressed).
- `advance_physiology(phys, tuning_, activity_cost_milli, carried_mass_milli,
  moved, resting)`:
  - if `!alive` return;
  - cost = basal + activity_cost + (if moved) `movement_energy_cost(phys,
    tuning, carried_mass)` (move base + carry energy + fatigue-dependent cost
    computed from pre-move fatigue);
  - energy subtract cost clamp `[0,max_energy]`;
  - health: energy==0 subtract starvation damage else add regeneration clamp
    `[0,max_health]`; health==0 -> alive=false;
  - fatigue: if moved increase `fatigue_per_move` + carried-mass term clamp
    max_fatigue; `else if (resting)` decrease `rest_recovery_per_tick` clamp0;
    `else` decrease `fatigue_recovery_per_tick` clamp0;
  - age_ticks increment saturating; health0 -> alive=false.
- Current Interaction Rest sets `rested=true` iff fatigue>0 at Interaction time
  (after Move phase, before Physiology updates fatigue); no direction required.
- Current single ActionCommand/action gate means `moved` and Interaction action
  execution do not coexist today (except hypothetical future selected Move+Eat
  combinations). Current code **would** see `moved=1` and suppress Eat action
  cost if Move+Eat were naively combined; this is the verified source-level
  incompatibility requiring the selected independent-accounting physiology
  contract before implementation. Hypothetical `moved && resting` current
  `advance_physiology` would take moved branch and ignore Rest recovery/cost;
  Move+Rest is not authorized initial policy anyway.
- Basal cost applies every living tick; Gravity adds no energy/fatigue cost.

### 9.3 Source-grounded contract questions to resolve before implementation

- Exact cost triggers/values for Locomotion (successful Move vs blocked/not
  moved/NoMove), Interaction (success/partial/zero-value/failure/not attempted/
  NoInteraction per Eat/Pickup/Drop/Rest), fixed cost precedence replacement,
  and whether both Move+Eat costs apply independently.
- Whether interaction action cost applies to successful Move+Eat, zero-nutrition/
  partial Eat, failed Eat with successful Move, blocked Move+successful Eat,
  NoMove+Eat, successful/fail Eat; explicit accounting independent of `moved`.
- Energy cap ordering (Move cost then Eat cost vs combined vs tuning truncation),
  starvation/regeneration/health/death thresholds when combined costs deplete
  energy; fatigue increase from Move and recovery/action effects; basal cost;
  Rest recovery when NoMove+Rest and fatigue0 no-op.
- How physiological consequences are reported to neural feedback (minimal
  categorical success/state-change vs diagnostic rich cost/recovery detail) and
  how final physiology observations relate to causal accounting; no exact input
  encoding/cost values selected here.
- No physiology code/formula/tuning/json/test changes authorized in this record.

---

## 10. Gravity Contract

### 10.1 Selected design direction

- **Gravity remains an independent Core phase.**
- **Gravity result must be separately observable from Locomotion** and from
  Interaction.
- **The neural network may receive a compact previous-tick Gravity outcome if
  the later sensor allocation approves it.** This is permission to consider
  selected Gravity feedback in later input allocation, not approval of exact
  channels/values/schema or of every Gravity diagnostic detail.
- The selected contract does **not** authorize:
  - horizontal movement while actually falling;
  - a neural falling velocity or persistent falling state;
  - Core-selected alternative movement;
  - changing Gravity ordering or physical rules;
  - inferring fall from `supported == 0` or support from `fell == false`.
- **ADR-06 airborne locomotion remains unresolved** and must be preserved as a
  separate owner decision (G1/G2/G3 alternatives still open).

### 10.2 Verified current Gravity behavior/diagnostics

- `gravity_phase` (core/src/simulation.cpp:1422–1490) executes after
  Interaction/Food Decay/Flora Update and before Physiology; eligible Active
  living organisms with valid3x3 bodies; fixed stack entries sorted by pre-phase
  `body.y` descending then persistent slot ascending; candidate
  `Body{x,y+1,3,3}` must pass `World::can_place_body` (bounds, Empty not Soil, no
  item_at, no Plant overlay, no overlapping active body); success moves one
  cell down with `stabilize()`; no slide/velocity/acceleration/falling state;
  max1 cell/tick; no energy/fatigue/intent/ActionCommand/ActionDiagnostics
  change.
- `GravityExecutionDiagnostics` (`valid`, `fell`) transient host diagnostic
  only; populated during Gravity for processed organisms; dead-at-start invalid;
  alive-at-Gravity dying in Physiology can transiently remain valid/fell after
  same-tick removal; not serialized/hashed; no eligibility/no-fall reason/
  support/coordinates/delta.
- `supported` in `gather_sensors` is current derived condition:1 iff three cells
  `(body.x..body.x+2, body.y+3)` all `is_solid` (Soil/OOB); bodies/items/Plants
  not solid; `supported=0` may coexist with fall or no-fall blocked; final
  support is recomputed next Sense; not Gravity result.
- Gravity displacement no neural Move cost; final position after Gravity can
  cancel/offset Move displacement; final position/delta separate from Move/
  Gravity results.

### 10.3 Gravity feedback semantics/open details

Selected minimum distinct dimensions from C.2.4 remain conceptual: Gravity
attempted/not applicable, displacement, blocked/no displacement where
distinguishable, final support observation. Exact selection of which Gravity
outcome/reason fields become neural inputs (compact previous-tick Gravity
outcome), vocabulary, failure/block granularity, persistence, and final support
encoding are later design/C.2.5 decisions; no velocity/persistent falling state.
Gravity feedback/result must never merge into Locomotion success/Move cost.
Final position delta must distinguish Move displacement from subsequent Gravity
displacement. No Gravity/tick-order/physiology changes now.

---

## 11. Lifecycle Contract

### 11.1 Selected deterministic lifecycle contract for future feedback state

| Event | Selected deterministic feedback lifecycle semantics |
|---|---|
| **First decision after organism creation** | Start with a defined **neutral / no-previous-feedback** state, distinct from a completed-tick outcome and not interpreted as blocked/success/NoIntent result. No stale data from prior slot/controller/uninitialized memory. The first neural evaluation receives current observations and neutral previous feedback; no fake completed-tick outcome. |
| **Normal tick-to-tick feedback** | Feedback produced by the preceding **completed** tick is available to the next neural evaluation (one tick later per Model A). Exactly one normal neural evaluation per organism per tick; no same-tick injection; feedback associated with exact organism identity/generation; deterministic ordering across slots/organisms. |
| **Reset** | Feedback state cleared to the defined neutral/no-previous-feedback default across all organisms/controller slots; no old pending/outcomes leak; reset lifecycle remains deterministic (Simulation reset/controller reset). |
| **Failed / aborted tick** | Only **successfully completed** ticks produce/commit new feedback. A failed/aborted tick must not publish partial/new completed-tick feedback or leave mixed outcomes; feedback updates must be all-or-nothing per completed tick. Current verified caveat: Decide runs before ActionCommand validation and controller neural state may already change before a later tick error with no rollback; future feedback design must make failed-tick consumption/update behavior deterministic and not present a failed tick as a completed outcome. Exact pending/consumed/failed-tick transaction implementation remains open. |
| **Organism death** | Dead organism has no next neural decision; any pending feedback for it is discarded/not delivered as if alive; no feedback record emitted for next evaluation of dead organism. Organism alive at Gravity dying in Physiology may have participated in Gravity/Interaction before death; that must not leak as live-organism feedback. |
| **Removal** | Feedback associated with removed organism is invalidated/discarded; removal frees body/slot/inventory deterministically; feedback from removed organism must never leak to survivors or reused slots. World/item changes remain final state. |
| **Slot reuse** | New organism in reused slot starts neutral/no-previous-feedback; feedback is tied to identity slot+generation, not slot alone; old slot feedback rejected/cleared. Current existing `OrganismId` mechanism provides runtime identity; no new persistent generation field invented. |
| **Generation changes** | Feedback for old generation becomes stale/invalid; new generation starts neutral; controller network binding/rebind clears/uses new OrganismId; feedback ownership/consumption must reject mismatched generation; existing generation mechanism audited as sufficient. |
| **Snapshot save/restore** | Feedback from preceding completed tick that is needed by the next neural decision must survive Snapshot save/restore boundary (selected persistence requirement §7): save after tick N preserves pending/available feedback for tick N+1; restore before tick N+1 makes that exact feedback available; restore must not silently replace pending feedback with neutral or lose causal info; restore of no-pending/new organism remains neutral; old v3 snapshots/legacy behavior handled by C.2.5 compatibility policy. Storage mechanism/version/layout/hash not selected here. |

### 11.2 Audit of existing identity mechanism (verified)

- `OrganismId` carries `{slot, generation}`; `Simulation::OrganismSlot` stores
  `organism`, `generation`, state (Free/Active/Retired); `Simulation::allocate_slot`
  increments generation and refuses exhausted generation; `find_slot`/
  `organism(id)` validate Active state and id generation; `remove_organism`
  resets slot to Free/Organism{}; organism `Organism.id` carries its id.
- `NeuralController` stores per-slot `NetworkSlot{network, organism,
  state}`; `same_organism` compares slot+generation; `NeuralController::decide`
  clears/rebuilds network when organism identity differs; invalid slot/generation0
  returns default ActionCommand; `network(organism)` checks Bound and same id.
- Snapshot v3 simulation organism records include `organism.id.slot/generation`
  and body id/generation; controller slots serialize `organism.slot/generation`
  and binding state; restore validates id/generation/state; old schema3 networks
  restore; `OrganismId` generations are persisted in controller/simulation
  records.
- `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` arrays already
  store `organism` id per slot and lookup rejects mismatched generation, but
  they are transient/non-serialized; future persistent feedback should reuse
  existing `OrganismId` identity/generation association rather than inventing a
  new persistent generation field. No new identity field or layout is approved
  or added here.

### 11.3 Open lifecycle details

Exact neutral representation/default values; event vs level/consume-once
semantics; where feedback ownership lives (Simulation/Organism/Controller
record); failed-tick pending/consumed transaction behavior; snapshot version/
layout/hash for persistent feedback; lifetime cleanup timing; whether feedback
for a surviving organism carries identity/tick epoch in record; compatibility
with old v3 snapshots/controllers; exact persistence of pending feedback across
save/restore. No implementation decisions made.

---

## 12. Factory and Legacy Compatibility

### 12.1 Verified baseline facts

- **Factory ID0** (`build_default_network`): schema3, 80 inputs/14 outputs,
  94 neurons (80 Input+14 Output), 50 synapses, Identity/bias0, no Hidden/
  recurrent topology; current outputs channels0..8 movement directions,
  9..13 ActionKind; Food/edible Plant inputs drive movement channels + Eat
  channel10; current gate yields Eat-only. Build context ignored.
- **Factory ID1** (`build_default_network_schema2`): schema2, 64 inputs/14
  outputs, 78 neurons (64 Input+14 Output), 0 synapses. Historical baseline.
- **Snapshot v3:** controller slot fixed4637 bytes, section148384 bytes
  (32 slots); bound controller schema accepted2/2 or3/3; factory kinds accepted
  only0/1; all neuron records including `output_q8_8` persisted; old saved
  topology restores as stored without migration; inactive canonical rules;
  hashes cover controller network records/outputs/factory/binding and session
  composes simulation+controller; diagnostics not serialized/hashed; global
  `decode_action` has no schema/factory/version argument; restored Bound
  controllers evaluated directly next tick under current global decoder code.
- Current capacities128 neurons/192 synapses/32 controller slots; Factory ID0
  94/50 and ID1 78/0; no capacity increase automatic.
- Current selected Move+Eat/NoMove+Eat/NoMove+Rest/Operation-feedback contract
  is **not** implemented in current Core/decoder/physiology; current source is
  baseline for future change only.

### 12.2 Selected Factory/legacy principles

- **Old Bound Controllers must not silently receive reinterpreted feedback
  semantics.** Restored saved networks have old topology/outputs/schema; new
  feedback inputs/decoder semantics must not be injected into them silently or
  reinterpret their old output values under a changed decoder without explicit
  legacy policy.
- **A new feedback input contract must be version-identifiable.** Schema/factory/
  decoder/feedback semantics changes must be distinguishable so generated and
  restored networks can be handled deterministically.
- **Old schema2/schema3 networks must retain defined legacy behavior.** They
  cannot automatically accept new feedback input channels/topology; their
  behavior under old/new code must be explicitly defined/preserved.
- **ID1 must not be modified as an incidental consequence of ID0 work.**
- **Do not silently reinterpret old Snapshot v3 network outputs under a new
  decoder.**
- No implementation of legacy compatibility/factory routing is authorized.

### 12.3 Mandatory C.2.5 decisions (NOT decided here)

- Factory ID0 evolution in place vs new Factory ID vs legacy baseline split.
- Schema4 exact layout/input/output channel counts/input/output neuron counts/
  topology/weights/synapses.
- Decoder version representation, identification/routing, tie/absence/NoMove/
  NoInteraction semantics and independent Locomotion/Interaction output
  contract (exact channels/indices/thresholds open).
- Legacy compatibility implementation for old schema2/3 Bound controllers
  restored from Snapshot v3; old/new factory/product coexist; old snapshot
  behavior/no migration policy.
- Persistent feedback storage/form/version/hash/snapshot compatibility with
  old v3; optional vs required feedback inputs; Factory network validation/
  encoder/decoder for feedback contract.
- Fixed capacity/embedded budget/measurement plan and deterministic replay/
  baseline/evidence updates; no capacity increase automatic.
- C.2.5 has not been started.

---

## 13. Viewer Diagnostics

### 13.1 Selected future read-only presentation (no Viewer changes now)

Recommend future read-only presentation keeping separate:

1. **Neural Locomotion Intent** (requested direction/NoMove; independent intent
   identity).
2. **Neural Interaction Intent** (operation/NoInteraction; own direction where
   applicable; no artificial Rest direction).
3. **Core acceptance for each** (accepted/rejected/validation status separately
   per intent; rejected/error distinct from valid no-op/blocked).
4. **Core execution result for each** (Locomotion succeeded/blocked/NoMove/not
   attempted/etc; operation-specific Interaction result/attempt/no target/
   stale/capacity/invalid/partial/zero-value/Plant fate/etc as approved).
5. **Gravity result** (eligibility/attempt/displacement/blocked/no displacement/
   final support context if approved; separate from Move result and current
   support; no velocity/persistent falling state).
6. **Final position and support** (actual before/after position or true net
   coordinate delta, not OR of individual moved/fell flags; final support
   observation; distinct from operation results/cause).
7. **Physiological consequences** (energy/fatigue/health/age/lifecycle effects,
   cost/recovery detail if known/approved; distinguish current values from
   causal action accounting).
8. **Feedback delivered to next neural evaluation** (pending/last selected
   compact feedback/availability/source tick/generation; distinct from rich
   diagnostic detail; N/A/unknown distinct from false/zero; diagnostics remain
   transient/read-only unless approved persistence).

### 13.2 Current Viewer weakness to correct conceptually

- Verified `desktop/src/desktop_main.cpp:407-470` panel currently reads single
  output-based `NeuralIntentDiagnostics` action/dir + raw14 outputs,
  `ActionExecutionDiagnostics` command/result labels, `GravityExecutionDiagnostics`
  `fell`, and computes `Position changed = execution.moved || (gravity.valid &&
  gravity.fell)`. This **does not compute actual net position change** and can
  falsely claim yes when Move/Gravity cancel or hide blocked/offset cases; it
  cannot show final support, separate accept/reject, independent
  Locomotion/Interaction intents/results, compact next feedback, or physiology
  causes. Labels like "Eat no-op (no target or consumed)" and "Move blocked /
  not moved" conflate distinct outcomes.
- **Selected conceptual correction:** Viewer must show actual final position and
  true net coordinate delta from authoritative state or approved capture, not
  `moved || fell`; clearly separate per-intent acceptance/result/Gravity/final/
  physiology/feedback; use N/A/unknown appropriately.
- Viewer/Desktop must remain read-only diagnostic representation of actual Core
  state, not second behavior implementation, not persistent feedback authority,
  no Desktop-only state affecting production behavior; no Desktop/Viewer changes
  authorized in this record.

---

## 14. Deterministic Acceptance Scenarios (Design Only)

No tests are implemented or run. These future deterministic scenarios are
design acceptance targets for later authorized stages; expected behavior is
subject to selected contracts and unresolved owner decisions. "Must differ"
identifies feedback/execution distinctions; "may remain equal" identifies final
state/values that can or must be distinguished through feedback/contract rather
than final state alone. All scenarios must be deterministic integer/fixed-
capacity Core, no heap/FP/RNG/wall-clock in hot path, process deterministic slot/
phase order, and compare neural state, Intent/Core acceptance/execution/
Gravity/final/feedback dimensions, Viewer diagnostic consistency, hashes/
Snapshots where applicable.

| # | Scenario | Setup / conditions | Feedback/result dimensions that must differ | May remain equal / notes |
|---|---|---|---|---|
| 1 | **NoMove + NoInteraction** | Supported body; explicit neutral/no-intent valid policy; no Move/Eat/Pickup/Drop/Rest. | No previous/tick neutral vs NoMove/NoInteraction vs accepted/blocked/failure; no Move/Interaction attempt/result; Gravity not applicable/no fall/final support. | Final body/world/basal physiology may equal no-action/no-op; Gravity independent supported/no-fall; explicit absence must be semantic, not default ambiguity. |
| 2 | **Move accepted and executed** (Move+NoInteraction allowed) | Supported floor; open E Move; NoInteraction. | Requested E/accepted/attempted/executed Move displacement vs blocked/not attempted/rejected; Interaction NoInteraction; Gravity result separate; final delta from Move. | Final body/position may match predictable Move; support/terrain as expected; Gravity no fall may equal other supported states. |
| 3 | **Move blocked by geometry** (Move+NoInteraction allowed) | Move E blocked by Soil/body/item/Plant/OOB fixture(s); NoInteraction. | Valid accepted+attempted Move blocked/no displacement vs NoMove/not attempted/rejected/invalid; optional geometry blocker diagnostic category; Gravity result separate; final position unchanged. | Final body/world and basal energy/fatigue may equal NoMove/no-op (no Move cost); blocker category may be diagnostics detail if not neural input; Gravity may still fall/no-fall depending world. |
| 4 | **Move+Eat: successful Move + successful Eat** | Supported floor; open E Move destination; Eat target at post-Move directional target (ground/carried/Plant fixture); allowed initial policy Move+Eat. | Independent Locomotion requested/accepted/executed displacement; Interaction Eat requested/accepted/executed success/state change/partial/zero-value as applicable; separate result/physiology accounting (Move cost + Eat applicable cost not suppressed); Gravity result; final delta. | Final body/position may be Move-only position absent Gravity; energy/fatigue final values are cumulative and may overlap other cases without cost contract; Food/Plant/world effect visible but target/attempt cause requires feedback; no single action success. |
| 5 | **Move+Eat: blocked Move + successful Eat** | Move E destination blocked by geometry; Eat target valid at unchanged body/direction; Move+Eat allowed. | Move accepted+attempted+blocked/no displacement vs successful Move/NoMove; Eat requested/accepted+successful state change independent of Move failure; both results/accounting separate; Gravity result/final. | Final body unchanged by Move, Eat world/target change visible; final physiology cumulative; blocked Move failure does not auto-cancel Eat per selected principle; no Core alternative Move/direction. |
| 6 | **Move+Eat: successful Move + no target (failed Eat)** | Open E Move succeeds; no valid Eat target at post-Move position (or non-edible/out-of-range fixture); Move+Eat allowed. | Move success/displacement independent of Interaction Eat attempted/no target/unsuccessful; Interaction failure vs NoInteraction; accounting Move cost only for Move, failed Eat cost per approved physiology policy; Gravity/final. | Final body moved; unchanged Eat world may look same as NoInteraction; explicit feedback/attempt distinguishes; no replacement target/direction; no automatic Eat suppression of Move. |
| 7 | **Move+Eat: Gravity cancellation** | Move N succeeds to `(x,y-1)`, then Gravity S returns body `(x,y)`; Eat target relative post-Move position/Interaction result variant (e.g., target reachable at intermediate probe/ground/carried); Move+Eat allowed. | Move success/displacement; Interaction Eat result at post-Move/pre-Gravity position; Gravity fall; net final delta0; separate Move/Gravity/Interaction results; costs distinct. | Final position/support may equal pre-tick/no-Move; world/Plant/Inventory/energy effects from Eat may remain at intermediate target; final state alone cannot reconstruct; must not report `Position changed` merely from OR flags. |
| 8 | **Move+Eat: independent directions** | Move E + Eat W/N with independent Interaction direction; fixture with carried Food fallback or target at post-Move target; compare Move E + Eat E; allowed initial policy. | Locomotion direction E independent of Interaction direction W/N; post-Move target/result differs from single-direction assumption; requested/accepted/executed results separate; target resolution actual post-Move body; no Core replacement. | Final body Move position may equal other Move E cases; target selection/result must differ via feedback/intent if target exists; single shared direction field current cannot express—future decoder/API required. |
| 9 | **NoMove + Eat** (allowed initial policy) | Supported floor; ground Food positive nutrition; carried Food/Plant/zero-nutrition/partial/Plant depletion fixtures; Locomotion NoMove, Interaction Eat own direction/no direction fallback. | NoMove vs blocked Move vs absent; explicit Interaction direction/no direction/own intent; Eat requested/accepted/attempted+result (positive nutrition vs zero-value state mutation vs partial/Plant category vs no target/stale/invalid); action cost/physiology accounting independent of Move; Gravity/final support. | Final body/body support unchanged by Move; world/item/Plant/energy effects visible; zero-value vs no-target final energy may overlap; feedback must distinguish attempt/target/category; no artificial direction/Rest issues. |
| 10 | **Eat zero nutrition but state mutation** | Food freshness0/nutrition truncates0 or energy cap positive nutrition; Eat consumes item/quantity or Plant tissue under allowed NoMove+Eat/Move+Eat policy. | Eat requested/accepted/attempted/zero-value or energy-cap result WITH state mutation vs no-target/failure/NoInteraction; state change vs no state change; actor cost/physiology trigger per approved contract; target category as relevant. | Final item may be removed in positive and zero-nutrition cases; energy may equal no Eat except cost/basal; zero-nutrition consumption not failure/no-op; final feedback must distinguish. |
| 11 | **Stale / no-target / blocked cases** | Two organisms same tick target same ground Food/Plant; earlier consumes/removes before later Interaction; also empty target, non-edible, blocked Move + valid Eat, blocked Eat target/capacity fixture as applicable. | Per-organism requested/accepted/attempted/no target/stale/unavailable/blocked/failure vs success/partial; earlier success vs later failure; Move blocked vs Eat success independent; no replacement target/direction; per-organism identity/order feedback. | Global world may show target absent/reduced; later final physiology/energy may equal no Eat/no target except feedback/counter; final state alone cannot attribute; unauthorized Pickup/Drop cases not assumed allowed. |
| 12 | **NoMove + Rest** (allowed initial policy) | Supported floor; fatigue>0 Rest vs fatigue==0 Rest; NoMove+Rest; compare no Rest/NoInteraction. | NoMove+Rest requested/accepted/attempted/effective recovery/cost vs fatigue0 no-op/not attempted/suppressed/NoInteraction; no artificial direction; no Move cost; Gravity result/final support. | Final body/world unchanged; fatigue/energy final values may overlap passive/no-rest/other scenarios; exact cost/recovery contract pending; feedback/attempt/effective distinction required. |
| 13 | **Unauthorized combinations policy** | Fixture for Pickup/Drop combinations (NoMove/Move+Pickup/Drop) and Move+Rest; attempt to test selected initial policy enforcement, not implementation. | Selected policy marks these **Not authorized**; tests must verify no silent permission/automatic Core behavior/direction replacement; requested combination vs policy rejection/unsupported outcome semantics as later defined; NoMove+NoInteraction/Move+NoInteraction/NoMove+Eat/Move+Eat/NoMove+Rest allowed remain distinct. | Final world/body must not unexpectedly change for unauthorized behaviors; exact rejection/decoder/Core representation open; no Pickup/Drop/Rest mechanics changed; no implementation in this record. |
| 14 | **Gravity displacement without neural Move / Gravity blocked / support** | NoMove/Move blocked body unsupported: Gravity falls one cell vs supported no-fall vs unsupported blocked by item/Plant/body/bounds; compare `supported` values. | Gravity attempted/not applicable, displacement vs blocked/no displacement, final support; separate from Move result/NoMove/blocked; no fall proof from `supported==0`, no support proof from `fell==false`; no neural Move cost for Gravity. | Final position may match patterns from Move/Gravity; support0 may occur with/without fall; final state alone cannot reconstruct eligibility/block reason; Gravity rules/order unchanged; ADR-06 falling locomotion unresolved. |
| 15 | **Independent physiological accounting** | Owner-approved future fixtures combining successful/failed/blocked Moves and Eat/NoMove+Rest: Move+Eat both success; blocked Move+successful Eat; successful Move+failed Eat; NoMove+successful Eat; NoMove+Rest fatigue/no fatigue; compare energy/fatigue/health/age over ticks. | Move cost associated with actual successful Locomotion; Eat/Rest cost/recovery with operation's own rule; failure one does not auto-suppress other accounting; Move+Eat must not suppress Eat cost due moved; Gravity no neural Move cost; cost/recovery/fatigue/health consequences vs final cumulative ratios. | Final energy/fatigue/health can coincide due caps/starvation/clamps/passive/rest; exact cost values/triggers not approved yet—expected numeric values require physiology contract; final physiology alone cannot attribute cause. |
| 16 | **Lifecycle and slot reuse** | Create first decision neutral; normal tick feedback; reset; failed/aborted tick (including controller Decide before validation error); organism death/removal; slot reuse new generation; compare repeated IDs/old generation lookups; Snapshot save/restore at tick boundaries including pending feedback. | Neutral/no previous feedback at creation/reset/new generation vs normal previous completed feedback vs failed tick no partial/new feedback; pending feedback survives save/restore; old generation/removed feedback rejected; no leak to survivor/new occupant; identity uses existing OrganismId slot/generation; deterministic ordering. | Final world/slot free/reused body may look similar across generations; feedback/neural/Intent actions must differ exactly per lifecycle; old generation feedback no effect; old v3 snapshot fields/no feedback compatibility policy open. |
| 17 | **Snapshot continuation with pending feedback** | Run to tick N with selected allowed scenarios (Move+Eat success/blocked/no-target/Gravity cancellation/Eat zero-value/NoMove+Rest) producing feedback needed by N+1; save Snapshot immediately; restore fresh; compare continuous vs restored next decision/actions/results/world/physiology/hash/Snapshot bytes several ticks; include save/restore at neutral creation/reset and old v3 controller cases. | Pending feedback/neutral status and feedback dimensions must be identical between reference/restored next evaluation; causal distinctions preserved; no silent loss/reinitialization; same final state with different prior outcomes remains distinguished; old v3 compatibility/legacy behavior. | Authoritative world/body/controller final state restores exact under v3 existing fields; new persistent feedback representation/version/hash not selected—if not serialized test detects continuation loss; no Snapshot v4 layout/migration assumed/approved. |
| 18 | **Old Snapshot v3 Bound Controller behavior** | Save v3 with old Factory ID0/ID1 Bound Controller topology/outputs/schema2/3; restore under future code/factory/decoder/feedback policy; continue ticks; compare old saved network behavior/hashes/snapshot bytes. | Old Bound Controller topology/outputs byte/hash restore vs new factory bindings; old schema2/3 legacy behavior defined; no silently reinterpreted outputs under new decoder/new feedback semantics/new input fields; old snapshot no migration or explicit approved compatibility path. | Existing v3 world/body/organism/controller fields restore exact; old zero-synapse schema3 restores structurally; future behavior must match approved legacy policy; no old controller should receive new feedback inputs/topology; no v4/migration decided. |
| 19 | **Deterministic replay across GCC/Clang and sanitizer builds** | Future authorized deterministic harness runs selected scenarios repeatedly across GCC, Clang, ASan/UBSan builds; compare neural state/Intent/acceptance/results/Gravity/final/feedback/hashes/Snapshot bytes. | Same deterministic feedback lifecycle/results/Intent/actions/hashes/snapshot bytes; no UB/overflow/uninitialized/stale data; lifecycle/reset/reuse/restore identical; no heap/FP/RNG/wall-clock hot-path differences. | Debug/sanitizer logs/timing may differ; must not affect simulation/feedback; no tests/builds/runs in C.2.4.1; concrete expected numeric results require approved contract. |
| 20 | **Viewer diagnostic separation and Position changed correction** | Future UI/desktop capture fixture displaying selected organism with Move+NoInteraction, NoMove+Eat, Move+Eat, blocked/success, Gravity cancellation, allowed/unauthorized states. | Viewer shows Neural Locomotion Intent and Interaction Intent separately; Core acceptance per intent; execution result per intent; Gravity result; final position/support; physiology consequences; feedback delivered next evaluation; `Position changed` true net delta not `moved || fell` OR; ambiguous labels clarified/N/A distinct. | Viewer is read-only diagnostic, not behavior/persistent feedback authority; desktop demo/manual Wander remains explicit test-only, no production fallback; no Viewer changes in this task; actual underlying Core state/feedback contract approved later. |

**Required experiment coverage check:** these scenarios cover the required
C.2.4.1 deterministic experiments: Move+Eat successful/successful (#4),
blocked Move+successful Eat (#5), successful Move+no target (#6), Move+Eat
Gravity cancellation (#7), Eat zero nutrition state mutation (#10), stale/no-
target/blocked cases (#11), independent physiological accounting (#15), snapshot
continuation with pending feedback (#17), lifecycle/slot reuse (#16), and old
Snapshot v3 Bound Controller behavior (#18). No experiments/tests are run or
authorized now.

---

## 15. Owner Decision Register

### A. Selected design directions in this record

1. **Model A previous-tick feedback selected:** exactly one normal neural
   evaluation per organism per tick; feedback from preceding completed tick
   available next decision; no second evaluation between Move and Interaction;
   no same-tick injection; no Core behavioral replacement; deterministic
   ordering/lifecycle; identity/generation association; tick order unchanged
   (§4).
2. **Four feedback dimension groups selected:** Locomotion feedback (NoMove/
   direction/accepted-rejected/not attempted/blocked/executed displacement),
   Interaction operation-specific feedback (NoInteraction/request/accept/
   reject/not attempted/no target/unsuccessful/state change/partial-zero-value;
   Eat/Pickup/Drop/Rest not identical vocabulary), Gravity feedback separate
   from Locomotion (attempted/not applicable/displacement/blocked-no displacement/
   final support; `supported==0` not fall), final-state observations separate
   from causal feedback (§5).
3. **Minimal neural interface vs richer diagnostics selected:** network can
   distinguish no intent/not attempted/accepted-and-executed/blocked-unsuccessful/
   completed meaningful state change with operation-specific differences
   retained; compact categorical preferred; Viewer/Core diagnostics may expose
   richer rejection/blocker/target/staleness/capacity/effect/cost/coordinate
   detail without requiring all as neural inputs; no indices/Q8.8/schema/neuron/
   weights selected (§6).
4. **Persistence semantic requirement selected:** feedback from preceding
   completed tick must remain available to next neural decision including
   Snapshot save/restore boundary; storage mechanism NOT selected; shortcuts
   rejected (feedback in existing `output_q8_8`, overloaded `Organism::intent`,
   transient Desktop diagnostics, silent Snapshot v3 edit); candidate mechanisms
   dedicated persistent feedback state, versioned Snapshot extension/new
   version, carefully bounded causally sufficient alternative compared; likely
   Snapshot compatibility dependency recorded; no Snapshot v4/layout/migration/
   hash implementation approved (§7).
5. **Initial simultaneous combination policy selected (for next implementation
   design):** Allowed — NoMove+NoInteraction, Move+NoInteraction, NoMove+Eat,
   Move+Eat, NoMove+Rest; Not authorized — NoMove/Move+Pickup, NoMove/Move+Drop,
   Move+Rest; conservative rationale recorded; updates C.2.3.1 open statuses only
   for these initial-policy rows; no implementation authorization (§8).
6. **Move+Eat/Interaction execution semantics selected direction:** independent
   Locomotion/Interaction directions; Move before Interaction under fixed order;
   Interaction target resolution at actual post-Move position; blocked Move not
   automatically cancelling valid Eat; successful Move does not guarantee Eat
   success; no replacement target/direction; Gravity after Interaction/Flora;
   final position distinguishes Move displacement and later Gravity
   displacement; exact API/decoder/Core implementation open (§8.3). Major
   source obstacles documented (§8.4) are not resolved by this decision.
7. **Physiological independence principles selected:** no shared `moved` flag as
   substitute for independent accounting; Locomotion cost tied to actual
   successful Locomotion rule; Interaction cost/recovery tied to relevant
   operation rule; failure one does not automatically suppress other's
   accounting; Gravity displacement not neural Move/no Move cost; Rest
   non-directional; Move+Rest not authorized initial; Move+Eat must not
   suppress Eat applicable action cost merely because Move succeeded; exact
   values/triggers/fatigue precedence/basal/caps/starvation/health/death need
   source-grounded physiology contract before implementation; no physiology
   changes (§9).
8. **Gravity contract principles selected:** Gravity remains independent Core
   phase/result separately observable; network may receive compact previous-tick
   Gravity outcome if later sensor allocation approves; does not authorize
   horizontal falling movement, neural falling velocity, persistent falling
   state, Core alternative movement, Gravity rule/order change; ADR-06 airborne
   locomotion remains unresolved; `supported==0` not fall proof (§10).
9. **Lifecycle contract selected in principle:** creation/reset/new generation
   neutral/no-previous-feedback; normal tick feedback from preceding completed
   tick; failed/aborted tick publishes no partial/new completed feedback and
   must be deterministic/all-or-nothing (current Decide-before-validation
   controller-state caveat noted); death/removal discard/no leak; slot reuse/
   generation change reject old feedback/start neutral; Snapshot save/restore
   preserves pending feedback needed for continuation; existing `OrganismId`
   slot/generation mechanism audited sufficient—no new persistent generation
   field invented (§11).
10. **Factory/legacy compatibility principles selected:** old Bound Controllers
    must not silently receive reinterpreted feedback semantics; new feedback
    input contract version-identifiable; old schema2/3 networks retain defined
    legacy behavior; ID1 not modified incidentally; old Snapshot v3 network
    outputs not silently reinterpreted under new decoder; Factory ID0 evolution/
    new ID/schema4/topology/output count/decoder version representation/legacy
    implementation left to mandatory C.2.5 decisions (§12).
11. **Viewer future presentation selected:** separate read-only presentation of
    Neural Locomotion Intent, Neural Interaction Intent, Core acceptance per
    intent, Core execution result per intent, Gravity result, final position/
    support, physiological consequences, feedback delivered next evaluation;
    conceptually correct current `Position changed` OR flag so net position
    change is not claimed from individual Move/Gravity flags; Viewer not second
    behavior/persistent feedback authority; no Viewer changes now (§13).
12. **No implementation/C2.5/tests/builds/Snapshot v3/hash changes authorized**
    by this record; frozen C.1/C.2.3.1 principles preserved; open items below
    remain open and are not answered by implication.

### B. Still unresolved decisions requiring later design

- Exact feedback vocabulary/enumerations/flag schemes/bit widths/semantics,
  event-consume-once vs level/hybrid, consumption/evaluation ownership and
  failed-tick pending/consumed transaction behavior.
- Exact neural input allocation: which minimal categorical feedback dimensions
  become neural inputs vs stay diagnostics/internal Core state; compact encoding
  values, channel indices/counts, input schema/schema4, Q8.8 thresholds/values,
  optional vs required feedback sensors; final-state observations to encode
  (position/delta/support/alive/age/carried context) vs feedback; avoid
  duplicating existing sensors/diagnostics unnecessarily.
- Exact persistent feedback data representation/storage mechanism/ownership
  (Simulation/Organism/Controller), field layout/bit width, lifecycle neutral/
  pending/consumed state, generation identity association details, fixed memory
  budget; Snapshot version/layout/validation/hash composition/migration/
  compatibility policy (no v4 layout/migration approved here).
- Exact feedback failure-reason granularity/exposed behavioral distinctions vs
  diagnostic-only richness; operation-specific Eat/Pickup/Drop/Rest/Gravity
  vocabularies/partial/zero-value/Plant-depletion/support/block categories.
- Detailed physiology cost triggers/values: Move/Interaction success/failure/
  partial/zero-value cost rules, independent accounting when both execute,
  Move+Eat both costs, whether failed attempts cost, fatigue precedence/
  recovery, basal, energy cap/cost ordering, starvation/health/death, Rest
  recovery/no-op, physiological feedback detail; source-grounded physiology
  contract required before implementation.
- Enforcement semantics for unauthorized combinations (Pickup/Drop rows and
  Move+Rest): decoder never emits vs Core rejects/error vs unsupported intent
  result; no hidden Core replacement; exact integration of selected allowed
  combinations with independent intents/ActionCommand/Core validation open.
- Exact Move+Eat target/direction resolution details (post-Move target live
  re-resolution/stale/earlier-organism effects; independent directions
  representation; blocked Move/Eat interactions; target category/fallback/food/
  Plant priority) beyond selected principles; no index/channel/API layout chosen.
- ADR-06 airborne locomotion policy (G1/G2/G3) unresolved; whether/how
  horizontal movement during actual falling permitted; consequences for
  combinations/costs/collisions/replay/diagnostics; Gravity feedback details.
- Factory ID0 evolution vs new ID vs legacy split; schema4 exact layout;
  output channel/decoder/neuron/synapse/output count/topology/weights; decoder
  versioning/identification; old Bound Controllers from Snapshot v3 legacy
  compatibility; generated/restored networks coexistence; ID1 preservation;
  old snapshots/hash/known vectors/evidence/replay policy.
- Embedded RAM/CPU/flash/snapshot-size measurements and budget allocation;
  capacity use decisions; no exact CPU/RAM/timing claim or capacity increase;
  embedded test plan.
- Final deterministic acceptance thresholds/exact expected numeric results/
  cross-compiler-sanitizer/ESP32-C6 validation requirements; Viewer UI exact
  presentation/read-only diagnostic detail; acceptance evidence criteria.
- Lifecycle implementation details (failed-tick feedback transaction, neutral
  representation, ownership clearing/Snapshot restore behavior for old v3
  snapshots, stale feedback query/identity association).
- C.2.4.1 owner review itself and any changes to selected direction before C.2.5.

### C. Experimentally testable questions (deterministic Core experiments; none authorized/run now)

- **Move+Eat successful Move + successful Eat:** evaluate target resolution at
  actual post-Move position, independent directions, result separation, both
  costs/energy/fatigue/final state, and behavior vs Move-only/Eat-only.
- **Move+Eat blocked Move + successful Eat:** confirm Move failure does not
  suppress Eat result/accounting; target relative unchanged body; Gravity
  independent; feedback distinguishes both.
- **Move+Eat successful Move + no target/Eat failure:** confirm interaction
  target/stale/failure independent of Move success; no automatic target/direction
  replacement; feedback separates Move success/Eat failure; accounting policy.
- **Move+Eat Gravity cancellation:** evaluate Interaction at intermediate
  post-Move/pre-Gravity position, world/Plant/Inventory effects, final net
  position cancellation for vertical Move, separate Move/Eat/Gravity results/
  final delta.
- **Eat zero nutrition with state mutation:** compare positive/zero nutrition/
  energy-cap/target absent/no Eat; confirm state mutation vs failure/no-op, cost/
  energy/fatigue behavior, feedback category; final energy ambiguity.
- **Stale/no-target/blocked cases:** deterministic multi-organism same-tick
  ordering/conflicts, Ear target consumed/removed, blocked Move+Eat, no target,
  non-edible/Plant/partial/depletion, later final state vs interaction result.
- **Independent directions / target after Move:** Move E + Eat W/N vs Move E +
  Eat E, NoMove+Eat directional, post-Move target absolute position changes/
  vacated/blocking geometry; expressibility requires future decoder/API.
- **Independent physiological accounting:** compare successful Move+Eat,
  blocked Move+successful Eat, successful Move+failed Eat, NoMove+Eat,
  NoMove+Rest fatigue>0/0, eating zero-value/partial; exact cost/fatigue/
  energy/health/death outcomes when physiology contract is later defined;
  distinguish final cumulative physiology from causal costs.
- **Gravity behavior:** Gravity displacement without Move/with Move, Gravity
  blocked/no displacement vs supported, support0 vs fall, Move+Gravity
  cancellation and final delta; verify `supported` not fall proof; no velocity/
  persistent falling state; ADR06 policy experiments only after owner approves.
- **Snapshot continuation with pending feedback:** save immediately after tick
  with selected allowed scenarios requiring causal feedback for next decision,
  restore fresh, compare continuous vs restored multiple ticks/actions/results/
  world/physiology/hash/snapshot bytes; test neutral creation/reset and old v3
  snapshots; verify storage mechanism preserves exact causal continuation.
- **Lifecycle and slot reuse:** first decision neutral, normal tick feedback,
  reset clear, failed/aborted tick no partial feedback (including Decide
  controller state caveat), death/removal no leak, slot reuse/new generation
  neutral/old feedback rejected, existing OrganismId generation guarantee,
  determinism across reset/replay.
- **Old Snapshot v3 Bound Controller behavior:** restore old Factory ID0/ID1
  Bound network under future decoder/feedback/factory policy; compare old
  topology/output/hash/behavior/legacy semantics; no silent new feedback input/
  reinterpretation; old zero-synapse schema3 restore no migration.
- **Deterministic replay / Viewer / diagnostics:** GCC/Clang/ASan/UBSan
  deterministic replay of feedback/actions/lifecycle/snapshot; compact neural
  feedback vs rich diagnostic detail consistency; Viewer OR position-change
  correction/actual net delta/separate intent/acceptance/results/Gravity/final/
  physiology/next feedback read-only presentation; no behavior from Viewer.
- **Embedded/memory experiments (later authorized):** measure fixed feedback
  buffer/snapshot/input/output/schema costs and CPU on ESP32-C6; compare
  persistent vs derived-only approaches; no capacity increase without owner
  decision; no measurements claimed now.

### D. Decisions dependent on Snapshot/Factory/dedicated persistence design (cannot be safely finalized until C.2.5 and/or Snapshot decision)

- Exact persistent feedback representation/fields/ownership/bit widths/versioned
  layout; whether Snapshot v4/new version or extension required; state hash
  composition/changes; atomic restore/validation/canonical defaults; migration
  vs no-migration/old snapshot compatibility; pending feedback save/restore/
  event-level/hash.
- New neural input schema4/channel count/input neuron count/topology/output
  channel count/output neurons/synapses/weights; whether feedback inputs
  optional or required; Factory ID0 evolve/new ID/legacy split; Factory ID1
  preservation; Factory network validation/encoder/network hash changes.
- Decoder versioning/representation/routing and legacy behavior for restored
  old schema2/3 Bound Controllers from Snapshot v3; old output values not
  silently reinterpreted under new decoder; generated/restored network
  coexistence; old snapshot/factory kind/header/version compatibility; known
  vectors/evidence/replay baselines.
- Snapshot/Factory-dependent physical capacities and embedded memory/CPU/
  snapshot-size plan; fixed capacity usage/budget; capacity increase decisions
  (not automatic); ESP32-C6 validation.
- Whether causal feedback required by selected lifecycle/persistence can be
  derived/encoded within current schema/state vs requires new persistent
  records/inputs; this determines C.2.5/Snapshot scope.
- Exact C.2.5 boundary for feedback persistence, schema/factory versioning,
  old Bound controller legacy policy, and implementation authorization; no
  decisions in these areas are made in this record.

---

## 16. Risks and Dependencies

### 16.1 Risks

- **Move+Eat implementation gap:** selected policy allows Move+Eat/NoMove+Eat/
  NoMove+Rest, but current single ActionCommand/action gate/shared direction
  field cannot execute independent Locomotion+Interaction or directions; future
  decoder/API/Core/feedback/contract changes substantial, with target/stale/
  multi-organism/Gravity/cost edge cases.
- **Passive physiological accounting regression:** current Physiology `moved`
  suppression means naive Move+Eat would suppress Eat action cost; selected
  independent accounting requires careful cost triggers/values/energy cap/
  fatigue/health/death contract before implementation; incorrect rules can
  change survival/behavior/baselines.
- **Unintended authorization of Pickup/Drop/Move+Rest:** selected table marks
  them not authorized; future decoder/Core validation must enforce policy
  without hidden replacement; tests must verify no accidental enablement.
- **Persistence/Snapshot incompatibility:** feedback requirement across save/
  restore likely needs new persistent serialization/layout/hash/version;
  shortcuts via output_q8_8/intent/diagnostics/v3 silent changes are semantically
  unsafe; old v3 snapshots/old Bound Controllers/legacy behavior/migration
  policy unresolved; atomic restore/determinism/replay risk.
- **Decoder/Factory/schema/versioning:** global decoder no schema/factory/
  version parameter; old Bound Controllers restore old topology/outputs under
  current decoder; new feedback inputs/topology/schema4/factory ID/versioning
  could silently reinterpret old behavior, consume fixed capacities, or break
  replay/known vectors/evidence; C.2.5 decisions required.
- **Feedback vocabulary/input adequacy vs diagnostic overload:** minimal
  categorical interface too coarse (cannot distinguish operation-specific
  failure/partial/zero-value) or too detailed (adds input channels/topology/
  memory/latency and requires consuming diagnostics); exact vocabulary/encoding/
  optional vs required inputs open; don't force all diagnostics into network.
- **Timing/lifecycle edge cases:** one evaluation per tick/Model A feedback
  latency, neutral first decision/reset/slot reuse/generation/death/removal,
  failed/aborted tick with current Decide controller-state advance/no rollback,
  event-vs-level consumption, snapshot boundary; nondeterministic/stale feedback
  leak risks.
- **Gravity/support misread:** treating Gravity displacement as neural Move,
  `supported==0` as fall proof, inventing falling velocity/persistent state, or
  allowing horizontal falling movement violates ADR-06/frozen constraints.
- **Viewer diagnostic confusion:** current `Position changed = moved || fell`
  OR formula and ambiguous labels can misreport net position/cause; future
  Viewer must reflect actual separate intents/acceptance/results/Gravity/final/
  physiology/feedback, not become behavior/state authority.
- **Embedded cost/test scope:** fixed capacities128/192/32, Factory ID0 94/50;
  new inputs/outputs/feedback records/schema/snapshot fields consume fixed
  memory/compute; no heap/FP/RNG/clock in Core hot path; deterministic multi-
  compiler/sanitizer/old-new snapshot/replay/embedded test plan needed before
  implementation; no measurements now.
- **Regression to prior behavior/evidence:** decoder/Factory/physiology changes
  can alter current Eat-suppresses-Move production behavior, known vectors,
  B1/B2/B3 evidence/snapshot expectations; updates must be explicit owner-
  approved baselines, not incidental.

### 16.2 Dependencies

- C.1 Owner ADR-01..08/C.1.1 clarifications (authority/feedback/continuous
  exploration/Gravity/open ADR06/embedded/Snapshot policy).
- C.2.1 recurrent research (output_q8_8 neural state, zero-state/quantization,
  lifecycle; feedback separate from neural state; Snapshot v3 neuron state).
- C.2.2 execution feedback research (verified tick timing/diagnostics limits,
  Model A-D comparison, feedback taxonomy, snapshot/persistence/embedded issues,
  test matrix, open decisions).
- C.2.3 Locomotion/Interaction contract + C.2.3.1 Option D owner decisions
  (independent intents/directions, Core validation/results, open combinations/
  physiology/decoder/factory/snapshot/feedback/ADR06).
- C.2.4 Sensor/Feedback Input Contract (source audit, dimensions/vocabulary/
  timing/persistence/compatibility/physiology/Viewer/test design/open register).
- Current source code facts for baseline/obstacles (see §18); C.2.5 Factory/
  Version/Compatibility Contract and dedicated Snapshot persistence design
  needed for unresolved persistence/factory/legacy decisions; owner approval
  gates before implementation.

---

## 17. Recommended Next Sequence

Recommended sequence (no next stage started by this record):

1. **C.2.4.1 Owner Decision Record review:** owner reviews the selected design
   directions in §15.A, confirms or amends Model A, feedback dimensions,
   neural-vs-diagnostic separation, persistence requirement, initial combination
   policy (NoMove+Eat/Move+Eat/NoMove+Rest allowed; Pickup/Drop/Move+Rest
   not authorized), physiology principles, Gravity/ADR06 separation, lifecycle,
   Factory/legacy principles, Viewing expectations. No implementation.
2. **C.2.5 Factory / Version / Compatibility Contract (design only, not
   started here):** determine Factory ID0 evolution/new ID/legacy split, ID1
   preservation, feedback input schema4/channel counts/input/output neuron
   topology/decoder version representation/identification, old schema2/3 Bound
   Controller legacy behavior, old Snapshot v3 network outputs/no-silent-
   reinterpretation, feedback input optional/required/coexistence, state hash/
   known vectors/evidence/replay compatibility, embedded fixed capacity budget,
   schema/factory versioning. C.2.5 depends on C.2.4.1 persistence/timing/
   vocabulary/factory choices; some persistence/Snapshot questions may require
   step 3.
3. **Dedicated Snapshot persistence design decision if C.2.5 identifies the
   need:** select/approve dedicated persistent feedback state vs versioned
   Snapshot extension/new version vs bounded alternative; define serialization/
   ownership/layout/hash/validation/atomic restore/lifecycle neutral/pending/
   consumed/event-level/old snapshot compatibility/migration policy; no v4/layout/
   hash/migration implementation approved in C.2.4.1.
4. **Detailed physiology and simultaneous-action contract if required:** before
   implementation of Move+Eat/NoMove+Eat/NoMove+Rest (and allowed Move/Eat
   combinations), specify cost triggers/values, independent Move+Eat accounting,
   failed/blocked/partial/zero-value handling, energy caps/fatigue/basal/
   starvation/health/death ordering, target resolution/execution semantics,
   unauthorized combination enforcement (Pickup/Drop/Move+Rest), deterministic
   acceptance expected values/test plan. ADR-06 airborne remains separate owner
   decision.
5. **Separate implementation planning:** only after owner approves C.2.5 and
   required Snapshot/physiology/contract decisions; define tests/evidence/
   baseline updates, GCC/Clang/sanitizer/ESP32-C6 validation, old/new snapshot/
   replay compatibility, Phased scope; no implementation before explicit owner
   authorization.
6. **Implementation only after explicit owner authorization** (not started by
   this record; no tests/builds/production/commit/push now).

C.2.5 and implementation are **not started** by this record; await owner review.

---

## 18. Source Audit References

### 18.1 Verified current source files / symbols

- `core/src/simulation.cpp`:
  - `Simulation::tick` line1492: diagnostics reset1493–1501; preflight
    1504–1547; Environment derivation ; Sense1551–1565; Decide1567–1575; command
    validation after; Move call1595–1596; Interaction block ~1601–1885;
    Food Decay/Flora; Gravity line1422; Physiology block ~1902–1926; Death
    marking/Removal ~1928–1948 (`remove_organism` line867); Action diagnostics
    population1950–1972; `last_action_diagnostics`1975,
    `last_gravity_diagnostics`1989; `state_hash`2003; `state_hash_v3`2060.
  - `Simulation::move_phase` line1052–1165 validation/apply; Move only
    ActionKind::Move; `World::can_place_body`/`move_body` call; `moved` flag.
  - Interaction Eat/Pickup/Drop/Rest conditions/outcomes (~1601–1885).
  - `Simulation::decay_items`, `update_flora`, `gravity_phase` line1422–1490.
  - Physiology `moved[i]==0` action-cost selection and `advance_physiology`
    arguments.
- `core/include/neuralworld/simulation.h`:
  - `ActionExecutionDiagnostics` lines19–30 (valid, command,
    moved/ate/picked/dropped/rested); `GravityExecutionDiagnostics` lines31–38
    (valid/fell); diagnostic accessors; fixed arrays ~138–151; comments
    non-serialized/not state hash; fixed capacities/fields.
- `core/include/neuralworld/simulation_session.h` /
  `core/src/simulation_session.cpp`: create/reset/tick lifecycle,
  `simulation_hash`/`controller_hash`/`state_hash`, controller reset/factory
  allowlist, snapshot/session diagnostics state.
- `core/src/organism.cpp` / `core/include/neuralworld/organism.h`:
  `advance_physiology` lines111–183 (basal/activity/movement costs, energy/
  health/starvation/regeneration, fatigue moved/resting/passive branches,
  age/death), `Physiology`, `Organism::intent`, `uniform_attempt_counter`,
  `OrganismId`/MoveDir related types.
- `core/src/neural_controller.cpp`: `NeuralController::evaluate/decide`
  (~135–215): encode_sensors → Network::evaluate → decode_action; default
  ActionCommand returns; slot binding/clear/rebuild; `same_organism` slot/
  generation; factory context; state hash_v3 including controller outputs.
- `core/src/neural_io.cpp`: `encode_sensors` channels 0..79 (terrain OOB/Soil,
  neighbor, supported24, last_intent25–33, ratios34–38, reserved39=0, item/
  food/freshness/plants40–79); `decode_action` line127 current channels0..8/
  9..13, strict positive unique max, tie/nonpositive default Move; no schema/
  factory/version parameter.
- `core/include/neuralworld/neural_network.h` / `core/src/neural_network.cpp`:
  capacities128/192, schema1 40/9, schema2 64/14, schema3 80/14, Q8.8
  `Network::evaluate` fixed integer/one-evaluation delay, `NeuralInputs`80,
  `NeuralOutputs`14, `output_q8_8` persistent, validation/output channel rules.
- `core/src/neural_factory.cpp`: `build_default_network` schema3 94 neurons
  (80+14), 50 synapses, movement0–8/Eat10/blocker wiring/no positive Pickup/
  Drop/Rest; `build_default_network_schema2` schema2 78 neurons (64+14), 0
  synapses; `build_default_network_for_schema`/`add_default_schema3_synapses`;
  build context ignored.
- `core/include/neuralworld/sensors.h` / `core/src/sensors.cpp`:
  `Sensors` fields (terrain, neighbor_body, item present/food/freshness, Plant
  present/edible, body_x/y, supported, last_intent, energy/health/fatigue/
  carried mass/count/max, age_ticks/alive); `gather_sensors` direction probes
  center+2*dir, `supported` three below cells Soil/OOB, no encoding of body_x/y/
  alive/age.
- `core/src/world.cpp`: `is_solid`, `can_place_body` line541, `move_body` line626,
  item/body/Plant placement APIs, `stabilize`, removed item/body helpers;
  Gravity/Move geometry and Soil/body/item/Plant/bounds blocking.
- `core/src/simulation.cpp` / `core/include/neuralworld/simulation.h`:
  `ActionExecutionDiagnostics`/`GravityExecutionDiagnostics` as above.
- `core/src/snapshot.cpp` / `core/include/neuralworld/snapshot.h`:
  `kV3ControllerSlotSize=4637`/`kV3ControllerSectionSize=148384` lines454–460;
  `empty_neuron_is_canonical` line1017; controller factory kind validation
  `controller_factory_kind_v3` line3874/parse >1 line4026; neuron record
  output_q8_8 write/read; bound schema2/2 or3/3; old schema3 restore no
  migration; canonical inactive neuron/synapse validation; hash verification/
  staging swap; diagnostics not serialized.
- `desktop/src/sim_runner.h:35-140`, `desktop/src/sim_runner.cpp:464-522`:
  NeuralIntentDiagnostics from last production neural tick output neurons,
  action/gravity diagnostics wrappers, snapshot measure diagnostics.
- `desktop/src/desktop_main.cpp:130-160` action result labels, `407-470`
  diagnostics panel (`Position changed = execution.moved || (gravity.valid &&
  gravity.fell)`), `730-755` selected organism state/panel.

### 18.2 Prior documents studied (read-only; not modified)

- `docs/analysis/stage06_3_c1_owner_decisions/ARCHITECTURE_DECISIONS.md`
- `docs/analysis/stage06_3_c2_1_recurrent_research/RECURRENT_INITIALIZATION_RESEARCH.md`
- `docs/analysis/stage06_3_c2_2_execution_feedback/EXECUTION_FEEDBACK_RESEARCH.md`
- `docs/analysis/stage06_3_c2_3_locomotion_interaction/LOCOMOTION_INTERACTION_CONTRACT.md`
- `docs/analysis/stage06_3_c2_3_1_owner_decisions/LOCOMOTION_INTERACTION_DECISIONS.md`
- `docs/analysis/stage06_3_c2_4_sensor_feedback/SENSOR_FEEDBACK_INPUT_CONTRACT.md`
- `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md`

### 18.3 Existing tests referenced for verified behavior (read-only; not run)

- Sensor/io/decoder: `tests/test_sensors.cpp`, `tests/test_plant_sensors.cpp`,
  `tests/test_neural_io.cpp`.
- Neural controller/network/factory: `tests/test_neural_controller.cpp`,
  `tests/test_neural_network.cpp`, `tests/test_neural_factory.cpp`.
- Simulation/actions/Gravity/physiology: `tests/test_simulation.cpp`,
  `tests/test_simulation_session.cpp` (B1/B2 production/Gravity/snapshot/stale
  scenarios), `tests/test_movement.cpp`, `tests/test_carry.cpp`,
  `tests/test_decay_rest.cpp`, `tests/test_plant_eat.cpp`,
  `tests/test_organism.cpp`.
- Snapshot v3/restore/hash: `tests/test_snapshot_v3_controller.cpp`,
  `tests/test_snapshot_v3_hash.cpp`, `tests/test_snapshot_v3_behavioral.cpp`,
  `tests/test_snapshot_v3_plants.cpp`.
- Desktop diagnostics/baseline: `desktop/tests/test_sim_runner.cpp`, prior B3
  evidence reports (read-only reference).

### 18.4 Verification boundary

This phase used read-only source/test/document inspection. No tests were added
or run, no builds/CMake/compiler/sanitizers were executed, no production/header/
test/Desktop/Viewer/CMake/Factory/topology/weight/sensor/decoder/ActionCommand/
tick-order/Gravity/physiology/Snapshot/state-hash/evidence files were modified,
and no staging/commit/push/reset/rebase/stash/amend/checkout/branch-switch/clean/
delete/move/rename/revert operations were performed. Only the new owner-decision
directory and this single document were created.


