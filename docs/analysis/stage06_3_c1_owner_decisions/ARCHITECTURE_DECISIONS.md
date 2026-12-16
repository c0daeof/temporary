# Stage 06.3-C.1 — Owner Architecture Decision Record

Status: **ARCHITECTURE PRINCIPLES RECORDED — DESIGN ONLY — AWAITING C.2
RESEARCH AND OWNER REVIEW**.
Baseline: branch `main`, HEAD
`8501debd7c1ed1c3336169028b54204286178a40`.

This document records the owner-issued architectural decision principles for
Stage 06 Neural Behavior following `NEURAL_LOCOMOTION_DESIGN.md` (Stage
06.3-C). It authorizes no implementation, no weight/topology/schema/Snapshot
change, and no use of new slots merely because they are free. It separates
accepted principles from items explicitly left open for Stage 06.3-C.2.

No production code, tests, Desktop/Viewer, CMake, Factory ID0/ID1, weights,
topology, sensors/schema, ActionCommand, tick order, Gravity, Snapshot v3 or
state hash was changed for this record.

---

## 1. Decision summary

| ADR | Decision area | Status in C.1 | Key recorded principle |
|---|---|---|---|
| ADR-01 | Neural authority | **Accepted architectural principle** | Neural Network remains the sole source of behavioral decisions (locomotion direction, behavioral intent, Food/Plant interaction, Rest/other actions when applicable). Core provides sensors, validates physical feasibility, executes commands, runs Gravity/other physics, and reports execution results. Core never chooses an alternative direction on behalf of the network. Hidden Wander, automatic movement on `Neural Intent=None`, undocumented fallback, and hidden state machines replacing neural decisions are forbidden. Blocked direction is reported; next decision belongs to the Network. |
| ADR-02 | Perception / Decision / Execution Feedback | **Accepted three-part contract principle**; exact fields/indices/format **open in C.2** | Perception supplies current Food/Plant, obstacles, accessible-space geometry, support/fall state, physiology and previous-action results. Decision emits locomotion intent, interaction intent, and additional behavioral signals if needed. Execution Feedback reports previous tick's requested direction, action executed, movement succeeded/blocked, Gravity fall, final position delta, interaction success/failure. `Action moved`, `Gravity fell`, and net coordinate change are separate facts and must not be merged. |
| ADR-03 | Neural exploration intent | **Accepted architectural principle (intent generation)** | Neural exploration intent generation must not depend exclusively on Food presence or `supported=1`. The network must be able to continue producing exploration intent without probe Food, after Food disappears, and after landing; intent generation must not be silently disabled merely because `supported=0`. This is a principle about neural intent generation, not a decision that every requested movement must execute or that horizontal movement during falling is approved (physical execution policy is ADR-06, open in C.2). Reasonable stops are allowed for complete physical enclosure/no available motion and physiological Rest if chosen by the network. Full food search beyond the sensory area is not required by this stage. |
| ADR-04 | Locomotion vs Interaction | **Accepted separation principle; mechanism open in C.2** | Locomotion intent and interaction intent are architecturally separated. Eat must not automatically suppress movement solely because of the current ActionCommand encoding. Exact separate output channels, decoder scheme, whether Move+Eat may occur in one tick, and simultaneous-action priority are **not decided here** and must be researched in C.2. |
| ADR-05 | Stateful neural behavior | **Option B accepted as primary direction; mechanism open in C.2** | Internal memory is permitted and preferred for preserving exploration direction, reacting to repeated failed Moves, strategy switching, and short-term context. Recurrent state is not assumed useful merely because hidden neurons exist. Required research: initialization, initial exploration drive, activity at zero external input, stopping/switching, Move success/failure response, death/reset/new organism, Snapshot/restore, determinism. A zero recurrent state + zero bias + inactive inputs must not leave the network permanently at zero if target policy requires exploration. Exact mechanism not approved. |
| ADR-06 | Gravity and air movement | **Gravity principle accepted; physical airborne execution policy open in C.2** | Gravity remains an independent physical Core phase. `supported=0` is not proof of free fall. Must distinguish actual falling, no-full-support-but-blocked, in-air, and Gravity blocked by obstacle. Core may validate geometry and execute or reject a requested movement according to the approved physics contract; Core still does not choose an alternative direction or initiate exploration. Whether horizontal movement is permitted during actual falling remains **OPEN**; C.2 must compare three policy alternatives with consequences for tick order, energy/fatigue, collisions, deterministic replay, and diagnostics. |
| ADR-07 | Deterministic locomotion support | **Boundary principle accepted; any support logic requires separate approval** | Core may use World geometry to validate movement feasibility, but must not choose an alternative direction, independently initiate exploration, replace Neural Intent, or become a hidden AI controller. Any future deterministic support logic requires separate explicit approval, narrow responsibility, and separate requested-vs-executed command diagnostics. |
| ADR-08 | Embedded-first constraints | **Accepted constraint set** | Keep C++17, fixed-capacity, integer-only Core hot path, no heap allocation, no floating point, no RNG/wall-clock in Core, deterministic evaluation order, ESP32-C6 compatibility. Current capacities 128 neurons / 192 synapses / 32 organism-controller slots / Factory ID0 94 neurons-50 synapses are constraints, not automatic permission to consume free slots; capacity increases require separate justification. |

The details explicitly marked **open** are not approved decisions and must not
be treated as settled by this ADR.

---

## 2. ADR-01 — Neural authority

### Decision

**Accepted architectural principle.** The Neural Network remains the source
of behavioral decisions. It selects:

- locomotion direction;
- behavioral intent;
- interaction with Food/Plant;
- Rest or other actions when applicable.

Core responsibilities:

- provide sensory data (Perception contract);
- validate physical feasibility of the requested movement/action;
- execute the command;
- execute Gravity and other physics phases;
- return execution results (Execution Feedback contract).

Core **does not** choose an alternative direction on behalf of the Neural
Network. If a direction is blocked, Core reports the blocked outcome and the
next behavioral decision is made by the Neural Network.

### Forbidden

- hidden Wander / scripted movement source;
- automatic movement when Neural Intent is `None`;
- undocumented or implicit fallback;
- hidden Core state machine replacing neural decisions.

### Consequences / boundaries

- Core remains a deterministic physical/simulation authority, not a hidden
  behavioral AI controller.
- Any future deterministic support/fallback mechanism requires separate owner
  approval under ADR-07 and must not silently override this authority.
- Changing weights/topology to achieve behavior remains subject to separate
  design/approval/test evidence; ADR-01 alone does not choose any weights,
  hidden count, or activation.

### Not decided here

- Exact perception and feedback channels/timing/format (ADR-02 and C.2).
- How Explorations/Bias/initial drive are represented inside the network
  (ADR-05 and C.2).
- Factory identity / schema / Snapshot policy (C.2 and owner decisions).

---

## 3. ADR-02 — Perception / Decision / Execution Feedback contract

### Decision

**Accepted principle: three-part contract**, with exact field names, channel
indices, encodings, and structures deferred to C.2.

#### Perception

The Neural Network must receive current information about:

- surrounding Food and Plant;
- obstacles;
- geometry of accessible space;
- support and fall state;
- physiology;
- results of previous actions.

#### Decision

The Neural Network produces:

- locomotion intent;
- interaction intent;
- additional behavioral signals when needed.

#### Execution Feedback

Core reports the result of previous execution:

- requested direction;
- action executed;
- movement succeeded;
- movement blocked;
- Gravity fall;
- final position delta;
- interaction succeeded/failed.

### Mandatory non-merging rule

The following are distinct facts and must not be collapsed into one flag:

- `ActionExecutionDiagnostics.moved` (Move-phase success);
- `GravityExecutionDiagnostics.fell` (Gravity-phase movement);
- actual final coordinate delta (net position change, which may be zero even
  when both Move and Gravity acted).

Similarly, interaction success cannot be inferred from Neural Intent or an Eat
command alone; Core interaction/World/physiology outcomes must be checked.

### Timing principle for later C.2 design

Execution Feedback for tick T is intended to be available as part of the
next neural evaluation (tick T+1 Perception/Decision), consistent with the
existing tick flow where Sense/Decide happen before Move/Interaction/Gravity
of the current tick. Exact delivery encoding and buffering are open in C.2.

### Explicitly not fixed here

- Exact sensor indices or new schema;
- exact feedback fields/structures/bit widths;
- exact output/intent channel layout;
- whether feedback lives in Sensors, a separate Core feedback API, network
  internal state, or a combination;
- serialization/Snapshot implications of any new persistent state.

---

## 4. ADR-03 — Neural exploration intent (continuous exploration)

### Decision

**Accepted architectural principle (intent generation).** Neural exploration
intent generation must not depend exclusively on Food presence or
`supported=1`.

**Neural exploration intent layer (ADR-03)** and **locomotion execution policy
(ADR-06)** are separate architectural layers. ADR-03 requires that the
network continue producing exploration intent; it neither guarantees that
every requested movement is executed nor approves horizontal execution during
actual falling. Physical validation/execution of a requested movement follows
the approved Core physics contract and the C.2 airborne-policy decision in
ADR-06.

The network must be able to:

- continue producing exploration intent without Food in the probe;
- not have exploration intent silently disabled merely because the Food signal
  is lost or because `supported=0`;
- continue producing exploration intent after landing;
- choose available directions according to the approved policy;
- not loop forever on a blocked direction.

### Allowed / justified stops

- physically completely enclosed space;
- no available movement;
- physiological necessity for Rest if the network chooses Rest as the
  behavioral decision.

### Scope boundary

Full food search/navigation outside the sensory area is **not** required by
this stage. The immediate objective is stable, deterministic neural
exploration/locomotion plus local Food/Plant reactivity and avoidance of
unconditional stopping/failed-action loops. This principle does not itself
decide whether a requested horizontal Move executes during actual falling
(see ADR-06).

### Consequences

- Current dependence of exploration intent generation on `supported` and
  unconditional absence of intent at `supported=0` must be replaced by an
  approved mechanism that preserves ADR-01 (network source of decision).
  `supported=0` must not silently disable neural intent generation; Core may
  still execute or reject a requested movement only according to the approved
  physics contract and ADR-06 policy.
- Exploration/intent still operates through Core's physical validation; Core
  does not silently choose an alternative direction.
- Continuous exploration does not imply unbounded memory growth, non-fixed
  search, or pathfinding beyond the approved scope.
- Exact behavior for blocked/asymmetric directions, air/fall execution, and
  exploration direction selection remains open to C.2 and later owner
  approval.

---

## 5. ADR-04 — Locomotion and Interaction

### Decision

**Accepted architectural principle: architecturally separate locomotion
intent and interaction intent.** Eat must not automatically suppress the
possibility of movement solely because of the current single-ActionCommand
encoding.

### Explicitly not decided at C.1

- whether there are two independent output channels or another encoding;
- exact decoder design/semantics;
- whether Move + Eat (or Move + other interaction) can execute in the same
  tick;
- priority/order of simultaneous actions;
- how interaction intent selects targets/directions independently of
  locomotion direction;
- how existing `ActionCommand`, `decode_action`, Move phase, Interaction
  phase, and diagnostics would change.

These are mandatory C.2 research questions (§5.3). Existing `ActionCommand`,
decoder, tick order and interaction rules are not changed by C.1.

---

## 6. ADR-05 — Stateful neural behavior

### Decision

**Option B, Stateful Neural Behavior, is accepted as the primary architecture
direction.** Internal memory is allowed and preferred for:

- preserving exploration direction;
- responding to repeated unsuccessful Moves;
- switching strategy;
- short-term retention of context.

Recurrent state is **not** automatically assumed useful or sufficient merely
because Hidden neurons are added. C.1 does not approve hidden count, topology,
weights, activation selection, bias values, or initialization constants.

### Mandatory investigations for C.2 / future design

1. Initialization of state for a newly created organism.
2. Source of initial exploration drive.
3. Maintaining activity when external inputs are zero/inactive.
4. Conditions for terminating and switching activity.
5. Response to successful/unsuccessful Move execution feedback.
6. State reset on death and creation of a new organism.
7. Snapshot/restore of all persistent state.
8. Determinism after restore and future identical behavior.

### Explicit ant-zero-state requirement

If recurrent state and biases are zero and external inputs are inactive, the
Network must not stay permanently in zero state when the approved target policy
requires exploration. The concrete mechanism (e.g., initialization, persistent
drive/bias, self-sustaining recurrent circuit, execution-feedback-driven
activity, or combination) is **not approved at C.1** and must be studied in
C.2 among the alternatives in §5.1.

### Consequences / boundaries

- Core executes only the network's decision; Core must not wake or steer a
  zero-output network on its behalf (ADR-01/ADR-07).
- Any persistent hidden/output state must obey the Snapshot/hash rules in §6
  (serializable, deterministic restore).
- Factory ID0/ID1, topology, weights, schema and Snapshot are unchanged at
  C.1; the factory identity policy is an open C.2 question (§5.5).
- Existing delayed feedback semantics of `Network::evaluate` (non-input
  sources read previous persistent `output_q8_8`, no topological ordering) must
  be respected/analyzed explicitly by C.2 rather than assumed to be same-tick
  feed-forward hidden propagation.

---

## 7. ADR-06 — Gravity and movement in air (physical execution policy)

### Decision

**Accepted principles:**

- Gravity remains an independent physical Core phase.
- `supported=0` is **not** proof of free fall.

**Layer separation:** Neural exploration intent generation is governed by
ADR-03 and must not depend on Food presence or `supported=1`. ADR-06 governs
the separate physical locomotion execution policy for requested movement
relative to Gravity and actual falling. Core may validate geometry and
execute or reject a requested movement according to the approved physics
contract, while Core still does not choose an alternative direction or
initiate exploration (ADR-01/ADR-07). ADR-03 does not approve horizontal
movement during actual falling; ADR-06 does not weaken exploration-intent
generation to require `supported=1`.

C.2/design must distinguish at least:

1. organism physically falling;
2. organism lacks full support but is blocked (e.g., partial Soil/Body/Item/
   Plant obstructs Gravity candidate);
3. organism is in open air;
4. Gravity cannot move because of an obstacle.

### Explicitly open

Whether horizontal movement is permitted during actual falling remains
**OPEN for C.2**. C.2 must compare at least:

- **Option G1 — locomotion every tick, followed by Gravity:**
  Network can issue directional intent every tick; Move phase validates full
  footprint; Gravity runs after; if Move succeeds/falls, both facts are
  reported separately. Consequences: possible air drift, Move+Gravity net
  cancellation, energy/fatigue costs for air moves, collision validation uses
  current occupancy, deterministic replay implications for per-tick
  Move/Gravity ordering, diagnostics must preserve Move vs Gravity vs net
  delta.
- **Option G2 — suppress locomotion only when an actual fall occurs:**
  Core/network feedback identifies actual fall state; behavior during fall
  may be Gravity-only or restricted; after landing exploration intent
  resumes. Consequences: need reliable fall/blocked distinction in
  Perception/Feedback; tick order implications for when fall state is known;
  energy/fatigue, collisions, deterministic replay/diagnostics must specify
  transition semantics; risk of conflating `supported=0` with falling unless
  explicit `fell`/blocked state is provided.
- **Option G3 — explicit airborne locomotion policy:**
  Air movement has its own rules/commands or state (e.g., limited horizontal
  drift or deliberate air control), separate from ground exploration.
  Consequences: more explicit perception/decision state and diagnostics;
  possible new intent channels/state; tick order, energy/fatigue, collision
  rules and deterministic replay need full specification; increasing
  complexity/embedded and Snapshot consequences.

No wording in ADR-03 or ADR-06 selects one of G1/G2/G3 or approves horizontal
movement during actual falling. All variants must keep Gravity deterministic
and independent (it must not be disabled/bypassed by network authorization),
preserve Core collision checks, and report Move result, Gravity result, and
final coordinate delta separately. For every alternative C.2 must evaluate
consequences for tick order, energy/fatigue, collisions, deterministic replay,
and diagnostics.

---

## 8. ADR-07 — Deterministic locomotion support

### Decision

**Accepted boundary principle.** Core may use World geometry (including full
3x3 `can_place_body`-style checks) to validate whether a requested movement is
physically admissible. Core **must not**:

- choose an alternative direction;
- independently initiate exploration;
- replace Neural Intent;
- become a hidden AI controller.

If deterministic support logic is needed in the future, it requires separate
explicit owner approval, must have a narrow single responsibility, and must
show requested vs executed command separately in diagnostics. It must not
silently contradict ADR-01 or create an undocumented Wander/fallback path.

At C.1, Option D deterministic fallback logic is **not approved**. Any use of
Core geometry beyond validation must be proposed and approved separately.

---

## 9. ADR-08 — Embedded-first constraints

### Accepted constraints

Keep:

- C++17;
- fixed-capacity data structures;
- integer-only Core hot path;
- no heap allocation in Core hot path;
- no floating point;
- no RNG, no wall-clock in Core;
- deterministic evaluation/processing order;
- ESP32-C6 compatibility as minimum target profile.

Current capacities/limits that constrain future design:

- max neurons per network: **128**;
- max synapses per network: **192**;
- organism/controller slots: **32**;
- Factory ID0 current use: **94 neurons / 50 synapses**;
- Factory ID1: schema2, **78 neurons / 0 synapses** (unchanged historical
  baseline).

Free neuron/synapse slots are **not** an automatic permission to use them;
adding hidden nodes/synapses, changing capacity, or increasing per-tick cost
requires separate justification and approval. C.2 must provide fixed-capacity,
no-heap/no-FP estimates and deterministic-order analysis for any proposed
mechanism; no unmeasured MCU performance claims.

---

## 10. Snapshot v3 and state hash policy

### Accepted principles

1. Snapshot v3 and state hash are **not changed in Stage 06.3-C.1**.
2. Any new **persistent neural state** must be serializable.
3. Restore must reconstruct identical future behavior.
4. State required for determinism must not exist only in transient diagnostics;
   transient diagnostics cannot substitute for serialized state.
5. If a future architecture requires Snapshot changes, a separate explicit
   decision must define:
   - new Snapshot version (or approved format extension);
   - explicit policy for reading old files;
   - migration/no-migration policy;
   - new state hash semantics;
   - known vectors;
   - atomic restore tests.

### Open analysis for C.2

- Determine whether a first Stateful Neural Behavior version can be implemented
  within existing fixed neuron records and persistent `output_q8_8` **without**
  extending persistent data. Current source facts to validate in C.2:
  Snapshot v3 controller section is fixed capacity for 32 slots with 128
  neuron records (including persistent `output_q8_8`) and 192 synapse records;
  header factory kind currently accepts only 0/1; old saved schema3 networks
  restore as stored without automatic migration.
- **Do not treat "can fit in existing fixed records" as proven/approved until
  C.2 analyzes Snapshot/state hash/factory identity/old-saved-network
  consequences and owner approves.** If new persistent fields, new factory
  kind, or new schema are needed, follow principle 5 before implementation.
- Current Snapshot/hash/Factory ID/weights/schema remain unchanged in C.1.

---

## 11. What is accepted as architectural principle

1. Neural Network remains source of behavioral decision; Core does not choose
   alternative directions, auto-explore, or hide Wander/state-machine
   decisions (ADR-01).
2. Perception / Decision / Execution Feedback three-part contract is required;
   Move result, Gravity result, and final position delta are separate facts
   (ADR-02).
3. Neural exploration intent generation is an independent behavioral process,
   not solely dependent on Food or `supported=1`; intent generation must not be
   silently disabled at `supported=0`; this is separate from physical
   execution policy, including the open airborne-policy question (ADR-03 /
   ADR-06); justified stops only for complete physical block/no available
   movement or network-chosen physiological Rest; no full pathfinding
   requirement in this stage (ADR-03).
4. Locomotion intent and interaction intent are architecturally separated;
   Eat must not automatically suppress movement due only to current
   ActionCommand encoding (ADR-04 principle; mechanism not fixed).
5. Option B Stateful Neural Behavior is the primary direction; memory is
   allowed/preferred for direction maintenance, failed-Move response, strategy
   switching, short-term context; zero-state must not trap required
   exploration (ADR-05 principle; mechanism not fixed).
6. Gravity remains independent; `supported=0` is not proof of free fall;
   fall/blocked/air/Gravity-obstacle cases must be distinguished; Core may
   validate/execute/reject a requested movement under approved physics but
   does not choose alternatives/initiate exploration; whether horizontal
   movement is permitted during actual falling remains open with G1/G2/G3
   alternatives (ADR-06 principle; airborne execution policy not fixed).
7. Core may validate geometry but must not choose alternatives/initiate
   exploration/replace intent; any deterministic support logic needs separate
   approval with requested-vs-executed diagnostics (ADR-07).
8. Embedded-first constraints and current fixed capacities remain;
   free slots are not permission (ADR-08).
9. Snapshot v3/state hash unchanged in C.1; persistent state must serialize
   and restore deterministic future behavior; any Snapshot change needs a
   separate explicit decision (see §10).

---

## 12. What is explicitly left open

The following are **open technical/owner decisions** and are not approved by
this record:

1. Exact state initialization mechanism, initial exploration drive, recurrent
   topology/weighting/activation, and zero-state prevention (ADR-05 / §5.1).
2. Air/fall locomotion execution policy among G1/G2/G3 and its tick-order,
   energy/fatigue, collision, deterministic-replay and diagnostics
   consequences (ADR-06).
3. Locomotion/interaction encoding: separate output channels vs other design,
   decoder changes, possible Move+Eat in same tick, simultaneous action
   priority, Eat/approach semantics (ADR-04 / §5.3).
4. Exact Perception sensor contract and whether new schema/channels or
   existing channels/feedback are required; no index assignment without
   checking existing schema table (ADR-02 / §5.4).
5. Exact Execution Feedback fields, timing, storage/delivery, and
   serialization implications (ADR-02 / §5.2).
6. Factory policy: evolve Factory ID0 in place, introduce a new Factory ID, or
   retain ID0 as legacy baseline; compatibility with old schema3 networks and
   Snapshot v3 (ADR-05 / §5.5).
7. Whether first Stateful Neural Behavior can fit existing fixed neuron
   records/persistent `output_q8_8` without persistent-data extension; any
   Snapshot version/hash/migration/known-vector decision (Snapshot policy).
8. Whether any future deterministic locomotion support is approved at all; if
   yes, exact narrow scope and diagnostics (ADR-07).
9. Diagnostics/Viewer changes (requested vs executed command, fall/support
   observability, host hidden/state summary, fixing known `Position changed`
   OR semantics, explicit `supported` field) — no Viewer changes approved here.
10. Exact hidden-neuron/synapse counts, weights, biases, capacity changes,
    initialization constants, and performance budgets — no values fixed here;
    any use of free slots needs separate approval/justification.
11. New schema version or input/output channel assignments, old network
    compatibility/migration policy, and factory identity header/Snapshot
    consequences.
12. Future behavior contract thresholds for acceptance (e.g., exact
    exploration direction pattern, stopping conditions, failure retry count,
    air-motion rules).

---

## 13. Technical questions for Stage 06.3-C.2

C.2 must deliver an evidence-backed design decision for each item below; none
of these is to be treated as already approved.

### 13.1 Recurrent state initialization

Compare at least:

- deterministic non-zero initialization of Hidden outputs;
- constant bias / persistent drive input;
- self-sustaining recurrent circuit;
- feedback from execution diagnostics (e.g., previous Move/Gravity result);
- combination of the above.

For each evaluate:

- start-up behavior for a newly created organism;
- stability over long runs and attractors/oscillations;
- ability to stop when no movement is physically available or network chooses
  Rest;
- response to external Food/Plant/obstacle signals;
- avoidance of permanent zero state under zero inputs when exploration is
  required;
- Snapshot/state-hash consequences (persistent init/state serialization);
- deterministic ordering and embedded cost;
- fixed-capacity/no-heap/no-FP viability.

### 13.2 Execution feedback

Define minimal contract and temporal semantics:

- Move requested (requested direction/action);
- Move succeeded;
- Move blocked (and reason if proposed, e.g., Soil/body/item/plant/bounds/other);
- Gravity fell;
- final position delta;
- Eat succeeded;
- interaction failed/no-op.

Confirm previous-tick feedback is available in next tick's neural evaluation,
and specify what happens on first tick after creation/restore, failed ticks,
multiple simultaneous actions, and death/removal. Do not merge Move result,
Gravity result, and net coordinate delta.

### 13.3 Locomotion / Interaction

Compare:

- current single ActionCommand;
- independent intent channels (`locomotion intent` + `interaction intent`);
- simultaneous Move + Interaction;
- sequential execution in different tick phases.

Analyze impact on tick order, energy, Gravity, Eat/counter behavior,
collision, diagnostics, deterministic replay, Snapshot/hash and Viewer
diagnostics. No decoder/channel/priority decision is approved before C.2.

### 13.4 Sensor contract

Define minimal sufficient information for:

- direction selection;
- obstacle detection (including full 3x3 footprint vs single probes);
- full vs partial support;
- falling vs blocked Gravity;
- evaluating previous movement outcome;
- local Food/Plant accessibility/approach context if applicable.

Do not assign schema3 indices without checking the existing 80-input table;
identify existing unused/wired inputs vs genuinely missing information, need
for new schema/feedback API, and Snapshot/hash consequences. C.2 must not
invent free indices or assume input39 may be repurposed.

### 13.5 Factory policy

Compare:

- evolve Factory ID0 (`build_default_network`) in place;
- introduce a new Factory ID;
- keep ID0 as legacy baseline (new factory for new behavior).

Evaluate compatibility with old saved schema3 networks, Factory ID1,
Snapshot v3 header/factory kind restriction (currently only 0/1 supported),
state hash/known vectors, old-snapshot behavior/migration policy, and how
C.2/C.3 acceptance evidence would distinguish baseline vs new behavior. C.1
does not select the policy.

---

## 14. Future acceptance principles (mandatory for subsequent stages)

All future implementation acceptance must include real Core/Desktop/Windows
verification of the following:

1. Real exploration without Food.
2. Continuation after Eat.
3. Continuation after Food disappears from probe.
4. Movement and physically correct falling.
5. Continuation after landing.
6. Reaction to obstacles.
7. Alternative after blocked Move.
8. No infinite repetition of unsuccessful command.
9. Separate validation of Move / Eat / Gravity results.
10. Snapshot continuation.
11. Two identical organisms under identical conditions.
12. Deterministic run of at least 300–500 ticks.
13. Core tests through production `SimulationSession::tick()`.
14. Viewer evidence from real Core state.
15. Windows runtime acceptance (owner-executed; not claimed by Linux
    cross-build).

Every future test must verify, not only Neural Intent, but also:

- Core Command;
- Action Result (`ActionExecutionDiagnostics` outcome);
- Gravity Result (`GravityExecutionDiagnostics`);
- final body coordinates;
- World state (bodies/Items/Plants/overlay);
- physiology (`energy/fatigue/health/age/alive`);
- Snapshot/hash continuation (and uniform counter/inventory where relevant).

Move result, Gravity result, and final coordinate change must be asserted
separately. `moved=true` is not final-coordinate proof; `supported=0` is not
fall proof; successful Eat cannot be inferred from Intent alone; Plant change
cannot be inferred from overlay visuals without Core state checks.

Existing B1/B2/B3 baseline evidence and tests remain historical regression
coverage; only tests whose expected behavior is explicitly superseded by an
owner-approved new contract may be updated, with new exact coverage added.

---

## 15. Proposed Stage 06.3-C.2 scope

C.2 is **design/research only unless owner separately approves a test-only
prototype**. Proposed scope:

1. **State/initialization design** — compare mechanisms in §13.1; specify
   deterministic initialization, exploration drive, termination/switching,
   success/failure feedback response, reset on death/new organism, Snapshot
   restore and long-run stability; demonstrate zero-state non-trapping by
   proposed design; produce fixed-capacity/no-heap/no-FP/embedded estimates.
2. **Execution feedback contract** — exact minimal fields/timing/availability
   in next Sense/Decide, requested-vs-executed semantics, no merging of Move/
   Gravity/net-delta; define interactions with dead/removed/new organisms.
3. **Locomotion/interaction architecture** — compare ActionCommand vs separate
   intent channels vs simultaneous/sequential phase execution; analyze tick
   order, energy, Gravity, Eat/counter, diagnostics, deterministic replay and
   Snapshot/hash implications.
4. **Sensor/perception contract** — map required information to existing
   schema3 inputs vs missing info; decide whether new schema/feedback API is
   required; never invent indices; specify full-footprint/partial-support/fall/
   blocked-Move observation semantics and compatibility consequences.
5. **Factory & Snapshot/hash decision proposal** — compare in-place Factory ID0
   vs new Factory ID vs legacy split; analyze Snapshot v3 controller/factory
   header restrictions, whether first stateful version fits existing fixed
   neuron records/persistent `output_q8_8`, old-saved-network compatibility,
   migration/no-migration, known vectors, version policy; prepare owner
   decision gate.
6. **Acceptance plan mapping** — map the 15 acceptance principles and the 17
   future behavioral scenarios from `NEURAL_LOCOMOTION_DESIGN.md` to exact
   proposed tests/diagnostics/determinism/Snapshot/Viewer/Windows acceptance;
   define what is proposed vs still open.

**C.2 exit gate:** owner-approved technical decisions for each §13 question +
explicit approval/rejection of any persistent-state/Snapshot/schema/factory
change + explicit scope for C.3 implementation. No weights/topology are
approved by C.2 unless separately decided by owner after the design analysis.
No production/Desktop/Viewer/test changes are authorized by this C.1 record.

## 16. Git baseline audit correction (Stage 06.3-C.1.1)

The earlier C.1 final report stated "22 modified tracked files". That count was
a reporting error. Verification against the original complete
`git status --short` output captured before C.1 edits (preserved in the C.1
session audit output) confirms **26** modified tracked-file entries (`M`) at
the C.1 baseline. No tracked file was added, deleted, or modified by C.1 or by
this C.1.1 correction; the current `git status --short` still contains the
same **26** modified tracked-file entries, matching the original baseline
output. The count was not reconstructed from unrelated state or guessed.

Disaggregated audit counts:

- **Modified tracked files at C.1 baseline and after C.1/C.1.1:** **26**
  (6 under `core/`: `simulation.h`, `simulation_session.h`,
  `neural_factory.cpp`, `simulation.cpp`, `simulation_session.cpp`,
  `snapshot.cpp`; 4 under `desktop/`: `desktop_main.cpp`, `sim_runner.cpp`,
  `sim_runner.h`, `tests/test_sim_runner.cpp`; 5 under `docs/`:
  `PROJECT_ROADMAP.md`, `architecture/SIMULATION.md`,
  `architecture/SIMULATION_SESSION.md`, `stages/README.md`,
  `stages/STAGE_03_DESIGN.md`; 11 under `tests/`: `test_carry.cpp`,
  `test_decay_rest.cpp`, `test_neural_controller.cpp`,
  `test_neural_factory.cpp`, `test_simulation.cpp`,
  `test_simulation_session.cpp`, `test_snapshot_v3_behavioral.cpp`,
  `test_snapshot_v3_controller.cpp`, `test_snapshot_v3_hash.cpp`,
  `test_stage05_types.cpp`, `test_tick.cpp`).
- **Untracked paths/directories at C.1 baseline (before C.1 document
  creation):** **7**: `docs/analysis/stage06_1_neural_execution_audit/`,
  `docs/analysis/stage06_2_a_network_design/`,
  `docs/analysis/stage06_2_f_gravity_design/`,
  `docs/analysis/stage06_3_c_neural_locomotion_design/`,
  `docs/analysis/stage06_roadmap_revision/`,
  `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md`, and `evidence/stage-06/`.
- **New C.1 document directory added by this phase:** exactly **1** untracked
  directory, `docs/analysis/stage06_3_c1_owner_decisions/`, containing only
  `ARCHITECTURE_DECISIONS.md`.
- **Untracked paths/directories after C.1/C.1.1:** **8** total (the 7 baseline
  entries plus the one new C.1 directory). The C.1.1 correction modifies only
  the existing `ARCHITECTURE_DECISIONS.md` inside that directory and adds no
  new files or directories, so the counts remain **26 modified tracked files**
  and **8 untracked paths/directories**.

Branch/HEAD remain `main` /
`8501debd7c1ed1c3336169028b54204286178a40`; no commit, staging, push, or
prohibited Git operations were performed. All pre-existing modified and
untracked files were preserved.
