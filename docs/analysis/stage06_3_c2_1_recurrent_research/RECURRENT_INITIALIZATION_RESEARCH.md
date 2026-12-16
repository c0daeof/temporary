# Stage 06.3-C.2.1 — Recurrent Initialization and Persistent Neural Activity

Status: **DESIGN ONLY / RESEARCH ONLY**. No implementation is authorized.

Baseline repository facts in this document were verified against branch `main`,
HEAD `8501debd7c1ed1c3336169028b54204286178a40`. This phase makes no changes to
production code, headers, tests, Desktop/Viewer, CMake, Factory ID0/ID1, weights,
topology, sensors, schema, ActionCommand, tick order, Gravity, Snapshot v3,
`state_hash_v3`, or existing evidence.

Notation used below:

- **Verified:** behavior observed in the current repository source and existing
  tests.
- **Analysis:** a consequence derived from the verified implementation.
- **Hypothesis / candidate:** an option to investigate, not an approved design.
- **Recommendation:** a non-binding process or evaluation suggestion.
- **Open / owner decision:** a question that requires explicit owner approval.

No final recurrent topology, weights, activation function, sensor channel,
persistent field, snapshot version, execution feedback channel, or behavioral
policy is selected in this document.

---

## 1. Executive Summary

This investigation confirms that the existing production neural subsystem is a
fixed-capacity, integer, deterministic evaluator that can **physically** store
recurrent state in active `Hidden` and `Output` neuron `output_q8_8` fields. It
does **not** currently create or maintain persistent activity because Factory
ID0 contains no Hidden neurons, no recurrent synapses, and all biases are zero.

The central findings are:

1. **Recurrence alone does not start from zero.** In the current evaluator, if
   every non-input neuron has initial `output_q8_8 == 0`, every neuron has bias
   zero, and every external input is zero, every new output is exactly zero on
   every evaluation. This is an inductive zero fixed point for any recurrent
   topology, including self-loops, reciprocal loops, and cycles. A recurrent
   topology needs a nonzero initial state, nonzero bias/tonic drive, nonzero
   external input, or an execution-driven state transition that supplies a
   nonzero value.
2. **A nonzero initial state is not automatically useful behavior.** The
   evaluator overwrites active Hidden/Output outputs on each evaluation from
   current inputs, biases, and previous outputs of synaptic sources. An initial
   value survives only if the topology feeds it forward/back in a way that
   affects a later evaluation. Without recurrence, an initialized Output is
   overwritten before the first decoded action can use it; an initialized
   Hidden without a path to an Output has no behavioral effect.
3. **Integer Q8.8 quantization changes the intuitive dynamics.** Rounding in
   `q8_mul` means small nonzero values can persist as small fixed points rather
   than always decaying to zero; conversely, other values/configurations decay,
   oscillate, lock into short cycles, or saturate. Accumulation saturation and
   output clamps are real behavioral boundaries, not merely implementation
   details. A candidate mechanism must be evaluated over actual reachable Q8.8
   values and fixed-point/limit-cycle behavior, not only real-valued intuition.
4. **Existing serialized neuron records can represent recurrent values.** Active
   Hidden and Output `output_q8_8` values are already written, read, validated,
   and hashed by Snapshot v3. Within the current schemas, fixed capacities, and
   factory identities, a solution that stores its persistent state only in
   those existing neuron output fields does not require a new Snapshot v3 field
   or a new serialization format. Topology/weight/bias/initialization changes
   still alter controller hashes, snapshot bytes, existing known vectors, and
   Factory ID0 behavior, and therefore require owner authorization.
5. **Snapshot v3 already protects inactive slots.** Inactive neuron records are
   required to be canonical and have `output_q8_8 == 0`; inactive synapse records
   are canonical; controller reset and generation-change rebinding clear network
   payloads while preserving generation history. A future initializer must be
   applied on organism creation/rebind/reset but must not overwrite restored
   state during Snapshot restore.
6. **Transient diagnostics cannot supply deterministic continuation state.**
   `ActionExecutionDiagnostics` and `GravityExecutionDiagnostics` are not
   serialized persistent controller state. Any execution feedback that changes
   future deterministic behavior must be represented through an approved,
   deterministic, serialized/derivable contract, not through diagnostics or
   Desktop-only objects.
7. **There is no selected mechanism.** Deterministic nonzero initial state,
   deterministic bias/tonic drive, external tonic input, recurrent feedback,
   explicit oscillator-like topology, state-dependent activation/decay, and
   execution-feedback-driven transitions all have materially different
   trade-offs. This phase documents those trade-offs and test requirements only.

---

## 2. Verified Current Implementation

### 2.1 Source-of-truth summary

| Verified fact | Source reference | Consequence for this research |
|---|---|---|
| Fixed network capacities are 128 neurons and 192 synapses per network. | `core/include/neuralworld/neural_network.h` (`kMaxNeuronsPerNetwork = 128`, `kMaxSynapsesPerNetwork = 192`) | Recurrent state/topology must fit fixed arrays; capacities are not increased in this phase. |
| Schemas are fixed channel counts: schema 1 = 40/9, schema 2 = 64/14, schema 3 = 80/14. | `neural_network.h` (`kSchema1InputChannels`, `kSchema2InputChannels`, `kSchema3InputChannels`, `kSchema3OutputChannels`) | Existing input/output channel space is fixed; new channels require an owner schema decision. |
| Factory ID0 is schema 3: 80 Input neurons + 14 Output neurons = 94 neurons, 50 enabled synapses, all Identity activation, all biases zero, no Hidden neurons, no recurrent topology. | `core/src/neural_factory.cpp` (`build_default_network_for_schema`, `add_default_schema3_synapses`, `build_default_network`); `add_synapse` enables the created synapse | Current production network has no internal recurrent state capacity in use. |
| Factory ID1 (`build_default_network_schema2`) is schema 2: 64 Input + 14 Output = 78 neurons, 0 synapses, and is kept as the historical default. | `core/src/neural_factory.cpp` (`build_default_network_schema2`) | ID1 is not the production schema-3 default and must remain unchanged in this phase. |
| Factory ID0 ignores `NetworkBuildContext` (`seed`, `organism`). | `neural_factory.cpp` begins `build_default_network_for_schema` with `(void)context;` | Current identical factory output is independent of organism id/generation; per-organism context variation is not current behavior. |
| `Neuron` has `bias_q8_8`, `output_q8_8`, `kind`, `activation`, `channel`, and `flags`; `Synapse` has endpoint ids, `weight_q8_8`, `flags`, `reserved`. | `neural_network.h` | Existing records are the only serialized per-neuron/per-synapse storage in the network model. |
| `Neuron::output_q8_8` is an `int16_t` Q8.8 value and is the state read for non-Input sources. | `neural_network.h`; `core/src/neural_network.cpp` (`Network::evaluate`) | Persistent activity can physically live in active Hidden/Output `output_q8_8` fields, subject to quantization/activation limits. |
| `Network::evaluate` validates all 80 input values against `[-256, 256]`, accumulates active non-input neurons in fixed stack arrays, uses current Input values for Input sources, and uses previously stored `output_q8_8` for non-Input sources. | `neural_network.cpp` (`Network::evaluate`) | The evaluator is fixed capacity, allocation-free in the hot loop, integer-only, and inherently one-evaluation delayed for non-Input sources. |
| Evaluation has no topological ordering: all non-Input source reads use the stored value from the previous evaluation; all next outputs are computed before being committed. | `neural_network.cpp` (`Network::evaluate`) | Cycles are legal and cause delay rather than recursion; direct Input-to-Hidden can respond in the current evaluation, but Hidden-to-Output reads the previous Hidden value. |
| Arithmetic uses Q8.8 helper functions: `q8_mul`, saturating accumulation `q8_add_sat`, `clamp_accum`, and `activate`. | `neural_network.cpp` (`q8_mul`, `q8_add_sat`, `clamp_accum`, `activate`) | Quantization, rounding, accumulation saturation, and activation clamping determine zero behavior/decay/cycles. |
| Only `Identity` and `Relu` activations pass `valid_activation`; `TanhApprox` and `SigmoidApprox` are rejected. | `neural_network.cpp` (`valid_activation`, `add_neuron`, `validate`) | No new nonlinear saturation/decay activation is currently approved by the format. |
| Bias and weight bounds are `[-1024, 1024]`; value/output range is `[-256, 256]`. `kActionThresholdQ8_8 = 64` is declared, while `decode_action` currently uses strict `> 0` unique-positive maxima. | `neural_network.h` (`kMaxWeightQ8_8`, `kMaxBiasQ8_8`, `kActionThresholdQ8_8`); `neural_io.cpp` (`decode_action`) | Integer state has finite bounds and many saturation/quantization thresholds; decoder semantics are strict-positive, not threshold-64 based in current code. |
| Hidden neurons require channel `0`; Input/Output channel uniqueness is validated; Output channels use schema 3 `0..13`; target Input neurons cannot receive synapses; duplicate `(from,to)` connections are rejected; self/recurrent cycles are not otherwise prohibited. | `neural_network.cpp` (`valid_channel`, `validate`, `add_synapse`) | Hidden/recurrent topology is representable in the existing schema/model, but exact topology selection remains an owner decision. |
| Input neuron `output_q8_8` is not updated by `Network::evaluate` and Input sources read `inputs.values[source.channel]`; `reset_state` only clears active Hidden/Output outputs. | `neural_network.cpp` (`Network::evaluate`, `Network::reset_state`) | Persistent recurrent state must reside in active Hidden/Output neurons; Input `output_q8_8` is not a reliable recurrent state field. |
| Output values are decoded by `decode_action`: lowest indexed strictly positive unique maximum among channels 0..8 for Move; strictly positive unique maximum among channels 9..13 for action. Ties/zero yield no selection for that part. | `core/src/neural_io.cpp` (`decode_action`) | Internal activity does not automatically imply movement; decoded behavior also depends on output sign, strict uniqueness, and thresholds. |
| `encode_sensors` encodes 80 schema-3 inputs; input 25..33 is a one-hot `last_intent` value (`None`/`N`..`NW`), input 34..38 are ratios, input 39 is forced 0, and directional present/food/freshness/plant/edible channels occupy 0..23 and 40..79. | `core/src/neural_io.cpp` (`encode_sensors`); `core/src/sensors.cpp` (`gather_sensors`) | There is no existing always-on general activation channel; `last_intent` is the existing encoded field that is always nonzero on one of nine channels under valid encoding. |
| `Network::evaluate` commits state only after validating output channels; accumulator saturation uses `q8_add_sat` in ascending synapse slot order. | `neural_network.cpp` (`Network::evaluate`) | Synapse ordering is part of deterministic behavior especially near accumulation saturation; snapshots preserve slot arrays/order. |
| Controller state hash and `state_hash_v3` include factory kind/seed, each slot state/organism, active counters/revision/schemas, **all** neuron records including `output_q8_8`, and all synapse records. | `core/src/neural_controller.cpp` (`state_hash`, `state_hash_v3`, `state_hash_impl`) | Persistent recurrent outputs already influence controller/session hashes; adding new persistent state without hashing it would break deterministic identity/continuation guarantees. |
| Snapshot v3 controller section is fixed: each slot record is 29 bytes + 128 × 12-byte neuron records + 192 × 16-byte synapse records = 4637 bytes; 32 slots = 148384 bytes. | `core/src/snapshot.cpp` (`kV3ControllerSlotSize`, `kV3ControllerSectionSize`, `write_controller_section_v3`, `parse_controller_section_v3`) | Adding a required persistent field changes the fixed format size and requires a version/format decision. |
| Snapshot v3 serializes and restores neuron `output_q8_8` for every neuron record, all synapse records, controller slot binding state, IDs, schemas, and revisions. Restore validates networks and enforces canonical empty neuron/synapse records. | `snapshot.cpp` (`write_controller_section_v3`, `parse_controller_section_v3`, `validate_controller_state_v3`, `empty_neuron_is_canonical`) | Active Hidden/Output recurrent values are already restored exactly as saved; inactive records must be canonical with zero output. |
| Empty neuron canonical form requires `id.slot == kInvalidNetworkSlot`, bias 0, `output_q8_8 == 0`, kind Hidden, activation Identity, channel 0, flags 0. | `snapshot.cpp` (`empty_neuron_is_canonical`) | Stale inactive neuron output cannot silently be serialized/restored as valid persistent state. |
| Snapshot v3 factory kind accepts only 0 (`build_default_network`) and 1 (`build_default_network_schema2`); any other factory kind is rejected with `UnsupportedFactory`. | `snapshot.cpp` (`controller_factory_kind_v3`, `parse_controller_section_v3`); `neural_controller.cpp` (`v3_factory_kind`) | A new production factory pointer/id requires an owner-approved snapshot/factory compatibility extension, not an implicit cast. |
| `SimulationSession::create` currently accepts only the two default factory functions; production default is the schema-3 ID0 factory. `SimulationSession::reset` recreates simulation and calls `controller_.reset()`. | `core/src/simulation_session.cpp` (`create`, `reset`, `clear_state`) | Lifecycle state clearing is defined at session level; initialization hooks for new state must be integrated here or in binding semantics, not Desktop-only code. |
| `NeuralController::decide` binds a slot lazily: for a new/different organism it calls `slot.network.clear()`, builds the factory network, validates it, marks Bound, then evaluates. Same organism with an existing Bound slot reuses it and its recurrent state. A generation/organism change clears/rebuilds. A dead organism returns default action without evaluation; a failed binding stays Failed for the same organism. | `core/src/neural_controller.cpp` (`decide`, `evaluate`, `reset`); tests `tests/test_neural_controller.cpp` | Slot reuse and organism generation transitions reset network payload; dead-slot behavior and future initialization timing need explicit lifecycle design. |
| `Network::clear()` resets payloads/counters/revision/schema to defaults while preserving neuron/synapse generation histories; `add_neuron` creates `Neuron{}` (zero output) and increments generation on slot reuse; `remove_neuron` clears payload preserving generation. | `core/src/neural_network.cpp` (`clear`, `add_neuron`, `remove_neuron`) | Reused neuron/synapse slots do not carry stale output values; generation history remains part of deterministic serialization. |
| Existing tests verify recurrent state reuse for repeated organism id, reset on generation change, determinism across recurrent sequences, and hash sensitivity to `output_q8_8`. | `tests/test_neural_controller.cpp` (`neural_controller_repeated_id_reuses_recurrent_state`, `neural_controller_generation_change_resets_recurrent_state`, `neural_controller_is_deterministic_for_same_recurrent_sequence`, `neural_controller_state_hash_recurrent_output_sensitivity`, `neural_controller_state_hash_neuron_sensitivity`) | The architecture already anticipates persistent neuron state and has determinism/hash expectations around it. Existing tests do not select an exploration mechanism. |
| Snapshot v3 behavior tests include restoration continuation and old zero-synapse schema-3 network restore without migration. | `tests/test_snapshot_v3_behavioral.cpp` | Snapshot v3 can carry saved network outputs/topology as records; old networks remain old networks on restore. |
| Simulation tick diagnostics are separate ephemeral structures; Gravity has its own non-serialized `GravityExecutionDiagnostics`/`last_gravity_diagnostics`, and action execution diagnostics are separate. | `core/src/simulation.cpp`, `core/include/neuralworld/simulation.h`, relevant F2 tests | Diagnostics cannot be the sole carrier of state required for deterministic restore/replay. |

### 2.2 Evaluation semantics in exact form

For the current `Network::evaluate` implementation:

1. All 80 schema-3 input entries are range-checked against `[-256, 256]`.
2. Local fixed arrays `accum[128]` and `next_output[128]` are zero-initialized.
3. For every active non-Input neuron slot, the accumulator starts at the
   neuron's `bias_q8_8`.
4. Synapse slots are scanned in ascending slot order. Disabled synapses are
   skipped. Each enabled synapse validates endpoint ids and that the target is
   not Input.
5. The source value is:
   - current `inputs.values[source.channel]` for an Input source,
   - previously stored `source.output_q8_8` for a Hidden or Output source.
6. The weighted contribution is added with saturating arithmetic:
   `accum[to] = q8_add_sat(accum[to], q8_mul(weight, source_value))`.
7. For every active non-Input neuron:
   `next_output[slot] = activate(neuron.activation, clamp_accum(accum[slot]))`.
8. All Output neuron channels are checked before any persistent state is
   committed.
9. All active non-Input neuron `output_q8_8` fields are assigned
   `next_output[slot]` simultaneously.
10. The returned `outputs.values` array is cleared and filled from active Output
    neurons; an output channel without an active Output neuron remains zero.

Let `x_i(t)` denote the stored `output_q8_8` of active Hidden/Output neuron `i`
after evaluation `t`, and let `I(t)` be the input vector at evaluation `t`.
For every non-Input neuron `i`:

```text
x_i(t) = activate_i(clamp_accum(bias_i + sum over enabled synapses j->i of
                                q8_mul(w_ji, s_j(t))))

where s_j(t) = I_j(t)               if j is Input
              = x_j(t - 1)           if j is Hidden or Output.
```

Because Input neurons are not in the non-Input update set, Input `output_q8_8`
values are not read into `s_j(t)` and are not written by evaluation. Active
Hidden/Output state is therefore the only neural state with recurrent effect in
the current evaluator. The fixed array iteration and ascending synapse scan
make evaluation deterministic; the accumulator is local and no heap allocation,
floating point, RNG, or wall clock is involved in the evaluator.

### 2.3 Q8.8 arithmetic and activation facts

Verified helper behavior in `core/src/neural_network.cpp`:

- `q8_mul(a, b) = (a*b + 128) / 256` when `a*b >= 0`, and
  `(a*b - 128) / 256` when `a*b < 0`, with C++ integer division and 32-bit
  product arithmetic.
- `q8_add_sat` and `clamp_accum` bound accumulators to `[-1048576, 1048576]`.
- `activate(Activation::Identity, v)` clamps to `[-256, 256]`.
- `activate(Activation::Relu, v)` maps negative values to `0` and clamps
  positive values to `256`.
- `valid_activation` accepts only Identity and Relu; the other activation enum
  values are rejected by neuron creation/validation and defensively return 0 in
  the switch.

These facts have direct consequences for persistent activity:

- The only representable neuron output values are integers in `[-256, 256]`
  (and `[0, 256]` for Relu).
- Weighted contributions are integer-rounded, so statements such as "a positive
  self-feedback weight below 1.0 always decays to zero" are not valid in
  general. Exact reachable dynamics must be analyzed with the actual integer
  formulas.
- Activation clamps can hide large accumulator differences; once an output is
  at `+256` or `-256` (or Relu 0/256), further input changes may not affect the
  stored output unless the net accumulator changes enough to leave saturation.
- Relu permanently removes negative internal values; a negative-only state
  cannot persist through a Relu node.

### 2.4 Differences from the provided baseline summary

No contradicting difference was found. One nuance worth documenting rather than
treating as an assumption: the summary says "Neuron records persist
`output_q8_8`" and "non-Input sources use previously stored output values." That
is verified, with the important qualification that **Input** neuron records also
have an `output_q8_8` field serialized/hashable in the record, but evaluation
does not read or update that field for Input sources. The recurrent state field
that matters for evaluation is the active Hidden/Output `output_q8_8` field.
Also, Snapshot v3 accepts schema 2 and schema 3 bound networks, not only schema
3; Factory ID0 is the current schema-3 production default.

---

## 3. Initial Activation Approaches

The question "how does an organism begin exploring immediately after creation?"
must be separated from "the organism has a recurrent network." At creation time
the factory builds a network whose active Hidden/Output outputs are currently
zero. The first `decide` call constructs inputs and immediately evaluates:
initial state can influence that evaluation only through stored source outputs
of non-Input neurons and through biases/weights. There is no spontaneous source
inside `Network::evaluate`.

### 3.1 Approach A — deterministic nonzero initial neural state

**Candidate description:** At organism/controller network creation, assign
deterministic nonzero `output_q8_8` values to selected active Hidden (and
possibly Output) neurons before the first evaluation.

- **Where the signal originates:** initializer logic in factory build or
  controller binding/creation path; source value would be an explicit fixed
  table, a deterministic function of an approved context field (seed/organism
  id/generation), or an approved lifecycle event. It does not currently exist:
  Factory ID0 builds zero-output neurons and ignores `NetworkBuildContext`.
- **New input channel required:** No, if the initialization is purely internal
  neuron state. If nonzero behavior depends on a new external trigger later,
  that is a separate input-channel question.
- **Persistent state required:** Yes, the nonzero output values are persistent
  neural state if they must affect later evaluations. Existing active
  Hidden/Output `output_q8_8` fields can hold them; the controller hash and
  snapshot v3 already serialize those fields.
- **Creation/reset impact:** Creation and reset/rebinding must define exactly
  when initialization occurs. Restoring a Snapshot must restore the saved state,
  not call the creation initializer over it. Dead slots and slot reuse must not
  inherit old initial values. A one-time initialization can be overwritten by
  the first evaluation if no topology/path preserves it.
- **Snapshot v3 / state hash impact:** If state is stored only in existing
  active Hidden/Output `output_q8_8` fields, the fixed v3 record format can carry
  it without a new field; however, nonzero values change snapshot controller
  bytes and already change `state_hash_v3`/session hashes. Factory topology
  changes needed to use that state also change topology/hash and require owner
  approval. A snapshot taken before initializer execution versus after binding
  needs explicit semantics.
- **Fixed-capacity feasibility:** Physically feasible within 128 neurons/192
  synapses if the chosen topology uses existing slots. No new array capacity is
  implied by initialization itself. Current ID0 has only 34 unused neuron slots
  and 142 unused synapse slots if existing 94/50 are preserved.
- **Identical behavior risk:** A fixed constant initializer makes every
  identically constructed organism start with identical state and, under
  identical initial inputs/conditions, identical behavior. Deterministic
  variation based on organism id/slot/generation/seed would require owner
  approval and deterministic context policy; current Factory ID0 ignores
  context and no RNG is allowed.
- **Usefulness caveat:** A nonzero initial Hidden value only matters if its
  activation/connections feed a target on a later evaluation and the target is
  read by Output. An initial nonzero Output is overwritten during its first
  evaluation unless it has recurrent input or influences a recurrent path. A
  nonzero initial value may decay, saturate, or cause an immediate constant
  action depending on the topology; it is not by itself useful exploration.

### 3.2 Approach B — dedicated external activation input derived from existing organism/world state

**Candidate description:** Provide a continuing external input signal from
existing organism/world state to the network, either by routing an existing
encoded channel or by adding a new dedicated activation input.

- **Where the initial signal originates:** `gather_sensors` /
  `encode_sensors` from organism/world state. Existing schema-3 inputs include
  terrain/blockers, `supported`, the one-hot `last_intent` channels 25..33,
  energy/health/fatigue/mass/count ratios 34..38, reserved input 39 = 0, and
  item/food/freshness/plant/edible directional channels. Exact state fields such
  as body position, age, and alive are present in Sensor/Organism state but are
  not encoded as dedicated neural input channels in schema 3.
- **New input channel required:** A truly dedicated activation channel would
  require a new schema input channel (or repurposing the currently reserved
  input 39), which is not authorized and would affect input encoding, network
  validation, snapshots, factory weights, and schema compatibility. A narrower
  candidate can use an **existing** encoded channel or combination without a new
  channel; for example, `last_intent` is always exactly one-hot with value 256
  on one of nine channels for valid sensor encoding, so connecting all nine
  intent channels with appropriate existing synapse weights would be a constant
  tonic sum, while using fewer channels ties the drive to the last movement
  intent. That is a topology/weight behavior decision, not currently present in
  Factory ID0, and it is not selected here.
- **Persistent state required:** The external input mechanism itself does not
  require additional neural persistence if the source is recomputed every tick
  from existing Simulation/Organism/World state. The network's response may
  still need persistent Hidden/Output outputs if behavior depends on history
  beyond the current input.
- **Creation/reset impact:** Sensor/state values are rebuilt deterministically
  at creation/reset; the encoding/input contract must define first-tick values.
  If a new channel or encoding rule is introduced, schema and lifecycle tests
  must define defaults and reset behavior. If using existing channels, no new
  creation state is needed beyond current Simulation/Organism defaults, but
  exact first-tick values still matter.
- **Snapshot v3 / state hash impact:** Using existing sensor fields with existing
  schema 3 and existing factory kind can avoid a Snapshot v3 format change; the
  snapshot already serializes simulation/controller state and the snapshot hash
  covers both. Adding/repurposing an input channel changes the schema
  encoding/factory contract and requires a snapshot/schema compatibility
  decision (not v3 unchanged in practice unless owner explicitly defines a
  compatible encoding extension; no such extension is approved). New weights or
  wiring change controller snapshot bytes/hashes in new sessions regardless.
- **Fixed-capacity feasibility:** Uses existing 80 input channels if an existing
  channel is selected; no new input array storage is needed. Synapses still
  consume fixed 192-synapse capacity. A new channel would require explicit
  capacity/schema review and is not automatically allowed just because arrays
  have spare internal elements.
- **Identical behavior risk:** Organisms in identical world/state conditions can
  receive identical inputs and still behave identically. Diversity arises only
  from actual state/world/sensor differences or an approved organism-specific
  deterministic context (not current ID0 context behavior). Some existing
  channels are not guaranteed nonzero in all conditions; the only always
  nonzero existing direction encoding is the one-hot `last_intent` group (with
  its encoding default also selecting channel 25), and its values change with
  movement intent/actions.

### 3.3 Approach C — explicit deterministic initial drive during organism creation

**Candidate description:** Give each newly created organism a bounded initial
drive event, for example a one-time creation pulse or explicitly initialized
neural activity performed as part of organism creation/binding.

- **Where the initial signal originates:** The organism creation path and/or
  controller binding/factory initialization. Today, creation installs organism
  physiology/body; `NeuralController::decide` lazily binds a slot and builds a
  Factory network with zero outputs. There is no separate creation-drive field
  or hook in the current production path.
- **New input channel required:** Not necessarily: the drive can be internal
  neuron output state or an initial evaluation/bias setup. If it is delivered
  as a temporal external input pulse, a channel or encoded state signal is
  needed; if it is represented by `age_ticks`/creation time, those values are
  currently not encoded into neural inputs and would require an encoding/schema
  decision to use in the network.
- **Persistent state required:** To affect behavior after the creation moment,
  the drive or its resulting neural activity must persist in existing neuron
  state (Hidden/Output `output_q8_8`), or otherwise be deterministically
  recomputable from serialized organism/session state. A pseudo-drive held only
  in transient controller/Desktop variables is not valid for deterministic
  restore and is not permitted as persistent state. A one-time creation pulse
  requires an explicit definition of whether it occurs before/after the first
  snapshot, on a restored session at tick 0, or on slot rebinding after reset.
- **Creation/reset impact:** This approach directly changes creation, reset,
  death/slot reuse, and restore semantics. Reset must reproduce the same
  initial drive deterministically; slot reuse by a new organism must restart
  the approved creation semantics; restoring an already-ticked snapshot must not
  re-trigger creation drive. Existing Factory ID0 ignores seed/organism context,
  so any per-organism drive value would require an owner decision on
  deterministic inputs and non-RNG generation.
- **Snapshot v3 / state hash impact:** If the drive is materialized into existing
  Hidden/Output `output_q8_8` before the first snapshot/evaluation, existing v3
  can serialize the resulting state; if it is a new persistent creation flag or
  drive counter not representable in existing fields, Snapshot v4/new format
  would be required. Even when using existing output fields, initial values
  change controller/session hashes and known vectors. Exact snapshot timing at
  tick 0 before/after lazy binding must be designed and tested.
- **Fixed-capacity feasibility:** Existing neuron capacity can hold materialized
  state, but topology/connections must fit fixed slots. A separate per-slot
  persistent creation-drive field would consume new fixed storage and trigger
  format/capacity review; it cannot be stored in transient diagnostics.
- **Identical behavior risk:** A constant creation drive makes all organisms
  start identically unless their world/sensors differ; deterministic context
  variation is possible only with an approved initialization contract and
  currently unused factory context. Do not assume a drive, once created, yields
  useful or non-repetitive movement.

### 3.4 Approach D — recurrent topology receiving a continuing drive from existing sensory inputs

**Candidate description:** Add recurrent Hidden topology that receives ongoing
current sensory input through existing input channels, so activity is driven by
the environment rather than only an initializer.

- **Where the initial signal originates:** Current encoded sensor values from
  `encode_sensors`: terrain/blockers/neighbors, `supported`, current
  `last_intent` one-hot, energy/health/fatigue/mass/carried ratios, item/food/
  freshness/plant/edible channels. There is no hidden topology in Factory ID0
  today; building such topology requires factory/topology/weight changes.
- **New input channel required:** No if existing schema-3 channels are used. A
  dedicated new activation/sensor channel would be a new schema decision and is
  not authorized.
- **Persistent state required:** Yes for recurrent feedback state: active Hidden
  outputs (and/or Output feedback fields) are stored in `output_q8_8` and read
  on the next evaluation. A network that routes sensory input directly to
  Output without recurrence has no persistent internal state beyond the
  last-evaluated output values and is not recurrent exploration memory.
- **Creation/reset impact:** Network topology is built/validated on slot bind;
  initial Hidden/Output values are currently zero after `clear`/build. If all
  connected sensory inputs are zero at creation and no bias/init exists, this
  approach stays at the exact zero fixed point. If an always-active existing
  channel is wired (for example the one-hot `last_intent` group), current input
  can start activity without nonzero init, but this requires explicit topology/
  weight decisions and must be verified against first-tick sensor values.
- **Snapshot v3 / state hash impact:** Hidden outputs are already serialized/
  hashed by existing v3 records if network stays schema 3 within capacity and
  Factory ID0/approved factory identity. Changing Factory ID0 topology/weights
  changes new-session hashes and old-snapshot behavior comparison; new factory
  identity beyond accepted kinds requires compatibility decision. No new field
  is needed for pure existing-output recurrence.
- **Fixed-capacity feasibility:** Physically representable within 128
  neurons and 192 synapses; current ID0 uses 94/50, leaving 34 neuron and 142
  synapse slots if all existing neurons/synapses are retained. Hidden neurons
  require channel 0 and valid activation; connections may be recurrent because
  cycles are not forbidden. No capacity increase is implied.
- **Identical behavior risk:** Identical networks receiving identical sensor
  sequences in identical deterministic conditions produce identical behavior.
  Environmental/world differences can create different input sequences and
  trajectories. Recurrence can amplify small differences into different paths,
  but deterministic identical conditions remain identical; no RNG or hidden Core
  choice is introduced. A continuing drive from existing sensors is not
  guaranteed if the wired inputs are zero (e.g. unsupported, no food/plant/
  blockers, zero ratios), so its zero-input behavior must be explicitly analyzed.

### 3.5 Initial activation comparison summary

| Approach | Initial signal origin | New input channel? | Persistent state? | Affects creation/reset? | v3 format / hash implication | Fixed capacity | Identical-organism risk |
|---|---|---|---|---|---|---|---|
| A deterministic nonzero initial state | Factory/bind initializer in active Hidden/Output outputs | No | Yes, existing neuron outputs | Yes: define init vs restore vs rebind | Existing fields fit v3 format; hashes/bytes change; factory topology also owner decision | Yes within existing slots, topology needed to use state | High if constant; context variation needs owner policy |
| B dedicated external activation input | Existing organism/world sensor state or new channel | Yes if truly new; existing channel reuse avoids schema change | Not for drive itself; may for network response | Yes: first-tick/encoding/reset semantics | Existing channel avoids v3 format change; new channel/schema requires decision | Existing channels yes; new channel needs explicit schema/capacity review | High under identical conditions; existing state differences can diversify |
| C explicit creation drive | Organism creation/controller creation path | Not necessarily; temporal pulse may need input/encoding | Yes to persist after creation moment | Strongly yes: creation/reset/rebind/restore timing | Existing output fields can materialize; extra flag/counter requires v4 decision | Existing neuron storage only if materialized; new field otherwise | High if constant; deterministic context needs owner approval |
| D input-driven recurrent topology | Current existing sensor inputs into Hidden recurrence | No for existing channels | Yes, Hidden/Output outputs | Zero-init/rebind; need all-zero input analysis | Existing v3 records fit if schema/capacity/factory approved; topology changes hash | Yes: up to 34 spare neuron/142 synapse slots under current ID0 | Identical if sensors/conditions identical; input-driven differences possible |

---

## 4. Zero-Input and Persistent Activity Analysis

### 4.1 Zero initial state with zero external input

**Verified consequence:** Suppose all active Hidden/Output `output_q8_8` values
are zero, all biases are zero, and every external input value is zero. Then:

- For every Input source, `source_value = 0`.
- For every non-Input source, the previous `output_q8_8` is zero.
- Every synapse contribution `q8_mul(weight, 0)` is exactly zero.
- Every accumulator remains `bias + 0 = 0`.
- `activate(Identity, 0) == 0`, `activate(Relu, 0) == 0`.
- Every next output is zero and is committed as zero.

By induction over evaluations, the state remains exactly zero forever, for any
number or arrangement of recurrent edges, including self-loops, reciprocal
cycles, and rings. **Recurrence alone cannot bootstrap a network out of a zero
state.** Nonzero weights are irrelevant when their source values are zero.

Factory ID0 currently has all biases zero, all neuron outputs initialized to
zero, and no Hidden/recurrent topology, so this fixed point describes its
initial internal state and its behavior under all-zero inputs (its output action
is determined by direct input-driven contributions, mostly none under all-zero
inputs).

### 4.2 Recurrent connections with zero initial state

Even with recurrent topology, zero initial Hidden/Output values remain zero
under zero biases and zero inputs. A nonzero external input pulse can move the
network off zero if it reaches a neuron through a synapse (directly or via
current Input sources). After that pulse is removed, the future trajectory
depends on whether the resulting nonzero Hidden/Output values persist through
recurrent weights. If the network has a recurrent path from a state back to
itself, a pulse may leave lingering activity, a fixed state, an oscillation, or
saturated output; if it has no such path, the pulse can vanish after it affects
a non-recurrent downstream neuron once.

Crucially, an input that is always zero at creation (for example unsupported
organism, no items/plants/blockers, zero ratios) cannot create the first
nonzero Hidden value. Thus "recurrent topology plus existing sensory inputs"
does not guarantee immediate exploration in the all-zero sensor case unless an
existing always-active input channel or a nonzero bias/initial state is also
used.

### 4.3 Recurrent connections with nonzero initial state

A nonzero initial Hidden/Output state can influence the first evaluation
through non-Input source reads. Its subsequent behavior is entirely determined
by topology, weights, biases, activation, inputs, and Q8.8 arithmetic. Possible
qualitative outcomes include:

- **Decay toward zero or a small quantized fixed point:** repeated positive
  contraction can reduce magnitude, but integer rounding can also stop at a
  small nonzero fixed point rather than reaching zero.
- **Stable persistent fixed point / latch:** a recurrent loop can hold a nonzero
  state while external input is gone. Positive self-feedback can maintain a
  state; high gain may instead clamp at saturation. This supports continued
  internal activity but may yield constant action or a locked state.
- **Oscillation / periodic cycle:** sign-inverting or delayed loops can produce
  alternating signs or multi-neuron periodic patterns. Quantization and
  saturation can shorten or stabilize these cycles; the period/phase is a
  property of initialized state and topology.
- **Growth to saturation:** large positive feedback can drive Identity outputs
  to `+256/-256` (or Relu to 0/256). Once saturated, the network can remain
  constant even if weak inputs change, and it can mask sensory responsiveness.
- **Zero after one or more steps:** if state has no recurrent path to a neuron
  that persists it, or Relu/inputs cancel it, nonzero initialization can be
  transient and disappear, leaving zero fixed point behavior.

"Nonzero initial state" therefore requires an analysis of the actual reachable
trajectory; it does not imply useful exploration, non-repetitive movement, or
even any decoded action at all.

### 4.4 Activation functions, quantization, saturation, decay, cycles

The exact formulas create several non-real-valued effects that matter for
candidate selection and tests:

**Q8.8 rounding and small values.** Let `r(v) = round_away_symmetric(v * 256)`
in integer Q8.8; the implemented `q8_mul` is integer division with sign-dependent
rounding. For example, with a values/weights range compatible with Q8.8:

- `w = 128` (0.5), `v = 1`: product 128, `(128+128)/256 = 1`; a small positive
  value can survive a pass through weight 0.5 under rounding.
- `w = 127`, `v = 1`: product 127, `(127+128)/256 = 0`; a similar small value
  disappears.
- `w = 256` (1.0), positive self-loop and no other input/bias clamps a value to
  remain at its current non-saturating magnitude (assuming accumulator range
  remains within clamp); `w > 256` drives magnitude upward toward saturation;
  `w < 256` can decay or settle at a quantized fixed point depending on value.

Thus sub-unit weights are not a continuous exponential decay in this integer
implementation. Small weights can produce dead zones, tiny limit cycles, or
unexpected persistent values. Any decay assumption must be tested across actual
reachable integer values.

**Accumulator and activation bounds.** Accumulators saturate at
`±1,048,576` during addition/clamping. A single maximal synapse contribution can
be `1024 * 256 = 262,144`; four or more max-magnitude same-sign contributions
can reach accumulator saturation. Output activation is much tighter:
Identity clamps `[-256, 256]`, Relu clamps `[0, 256]`. Large states therefore
lose information at the output clamp long before the accumulator limit.
Moreover, `q8_add_sat` is applied in synapse slot order; saturating addition is
not associative in general when mixed positive/negative contributions cross the
accumulator bound. Deterministic order is preserved by fixed slot iteration
and snapshot slot arrays, but topology slot order is part of the arithmetic
contract near saturation.

**State decay.** There is no built-in decay constant or decay phase in the
current network. A state is overwritten by the new evaluation result; what looks
like decay is a property of weights, recurrent cancellation, activation, and
quantization. An isolated Hidden/Output neuron with no incoming synapse and zero
bias computes `0` each evaluation and loses any prior value; a positive
self-loop can preserve or grow it; opposing recurrent paths can alternate or
cancel it. If a future design wants explicit decay, it must be represented by
weights/topology or require a separate approved state/activation/rule change; no
decay parameter currently exists.

**Oscillation and stable cycles.** Non-topological evaluation with a one-step
delay for non-Input sources naturally supports delayed feedback cycles. A
negative feedback path can produce sign alternation; reciprocal or ring loops
can produce multi-step periodic state sequences. In finite Q8.8 state with
clamps, any sustained deterministic trajectory eventually enters a fixed point
or periodic orbit (finite state space). "Oscillation" is not guaranteed to be
useful: cycles can be trivial, can lock to constant direction/action patterns,
or can alias with Core tick/action semantics. Sensitivity to quantization is
high for low-amplitude cycles because rounding may collapse them to zero/fixed
small values or jump to saturation.

**Behavior after inputs disappear.** Hidden/Output state persists only through
the network's own recurrence. If a closed recurrent loop stores a nonzero state,
activity can continue after external input returns to zero; whether it produces
a distinct decoded Move/Eat depends on output channels crossing strict positive
unique argmax logic. If every output is zero/negative or tied, the organism can
have internal nonzero state yet emit `ActionCommand{}` (no movement/action). If
a recurrent loop is not self-sustaining, the last input can disappear and state
can decay to zero or a trivial fixed point. There is no Core-side exploration
fallback to keep moving.

**Behavior under constant sensory inputs.** Constant inputs drive the network
toward a fixed point, periodic orbit, or saturation depending on initial state
and topology. A stable fixed point can produce a constant output/direction;
repeated Move in that direction can be blocked by terrain/body or be a trivial
loop (for example moving into a wall and repeatedly requesting the same
blocked direction, or no-op with no feedback). Constant sensory input does not
guarantee non-repetitive exploration. Changing behavior requires either the
environment/sensor sequence changing, recurrent phase/state evolving into a new
decoded output, execution feedback altering state, or a different approved
mechanism.

### 4.5 Mechanisms for maintaining activity

These are candidate mechanisms, none selected:

1. **Persistent recurrent feedback.** Store state in Hidden/Output outputs and
   feed it back through synapses. It is native to the evaluator and uses
   existing records; zero state remains zero without seed/bias/input; dynamics
   can latch, decay, oscillate, or saturate; topology/weights/initialization
   must be designed and tested.
2. **Deterministic bias or tonic drive.** Nonzero Hidden/Output bias starts
   activity from zero state without external input. Bias is an existing
   serialized field; Factory ID0 biases are zero. Constant drive can cause
   saturation or constant decoded action; combining bias with recurrent
   inhibition/oscillator topology can produce changing output, but that is a
   topology/weight design choice. Input neuron bias has no effect in the current
   evaluator because Input neurons are skipped in accumulation/update.
3. **Explicit oscillator-like topology.** A reciprocal/ring recurrent structure
   with suitable initial state or bias cycles state over time. It can produce
   changing outputs, but from zero without drive/init it remains zero; periodic
   loops may be trivial/repetitive, phase-lock, saturate, or fail to respond to
   sensory changes; state/phase must be serialized/restored; resource and
   interpretability vary with cycle size.
4. **State-dependent activation or decay.** Current activation choices are only
   Identity and Relu; neither is an oscillator/decay rule. Relu clips negatives
   and Identity clips symmetric range. Approximating decay with inhibitory
   recurrent weights is topology/weight dependent; introducing a decay
   coefficient, custom activation, or age-dependent multiplier would be a new
   network semantics/format/validation decision and cannot be assumed.
5. **Feedback from previous execution outcomes.** Core could report whether a
   requested Move was blocked/succeeded or whether Gravity moved the organism,
   and the network could alter recurrent state on a later evaluation. This could
   help change direction after a blocked/successful move, but the current
   schema has no execution-outcome input channels and diagnostics are transient.
   It also needs an explicit persistence/timing contract; feedback pulse/state
   must be serialized or deterministically derivable, and cannot be hidden Core
   direction selection. This is an open C.2.2/C.2.1-hand-off design question.

### 4.6 Why zero activity is a real risk even with plausible recurrence

The evaluator's zero fixed point is exact, not an approximation. If a candidate
solution uses only recurrent synapses and relies on initial zero state with all
sensors zero (or sensors that happen to be no food/no plant/no blockers/
unsupported), the network will never start. Conversely, a nonzero bias or
initializer can create a nonzero fixed point or saturation that never changes,
which may look like "persistent activity" internally while producing a trivial
repeated action, no valid Move, or blocked requests. Avoiding both permanent
zero and trivial repetition requires an explicit analysis of seed/drive,
topology, quantization, output decoding, execution feedback, and actual world
interaction; neither recurrence nor a nonzero initial state is sufficient by
assertion.

---

## 5. Recurrent Topology Comparison

No topology is selected. The following patterns are evaluated for the factors
required by this research. Counts below are minimum **internal** neurons/
synapses for the pattern; any Input-to-Hidden or Hidden-to-Output connections
and biases add to those counts. All patterns require active Hidden neurons with
channel 0 and valid activation, and all recurrent synapses are legal in the
current evaluator because there is no cycle ban or topological sort.

### 5.1 Self-recurrent neuron

- **Structure:** One active Hidden (or Output) neuron with a self-synapse
  `neuron -> neuron`, optionally plus input/output wiring.
- **Minimum internal resource:** 1 neuron, 1 synapse.
- **State initialization:** Existing zero default; nonzero only if an approved
  initializer, bias, or external input pulse arrives. A self-loop with zero
  state and zero bias/input stays exactly zero.
- **Evaluation delay:** The neuron reads its own previous `output_q8_8`; update
  is one evaluation delayed from its prior value.
- **Likely dynamics:** Positive self-weight around identity can hold a state;
  lower/higher weights interact with rounding to decay, settle at a small
  fixed point, or saturate; negative self-weight tends to sign-alternate,
  decay, or cycle; Relu can destroy negative states. Inputs can inject or shift
  state, but self-feedback alone may latch a constant.
- **Responsiveness to current sensory input:** Yes if input synapses feed the
  neuron and bias/weights allow changes; self-loop can create hysteresis/latch
  that reduces responsiveness or causes saturation masking.
- **Risks:** Stable zero without drive/init; constant latch; trivial repeated
  state; saturation; quantization small fixed points; Output self-loop couples
  previous action output directly into future action computation, potentially
  re-requesting a blocked action; action decode may be zero/constant even with
  nonzero internal state.
- **Interpretability/testability:** High; tiny state space, easy to compare
  exact trajectory and test quantization boundaries, though saturation and
  latch/staleness must be tested. Easy to understand resource cost.

### 5.2 Two-neuron reciprocal loop

- **Structure:** Two Hidden neurons with reciprocal connections (`A -> B`,
  `B -> A`), optionally input/output synapses.
- **Minimum internal resource:** 2 neurons, 2 internal synapses.
- **State initialization:** Both outputs currently zero; nonzero requires
  approved init, bias, or input pulse. From zero with zero bias/inputs, both
  remain zero regardless of reciprocal weights.
- **Evaluation delay:** Each neuron reads the other's previous output; a full
  loop traversal spans multiple evaluations (one edge per evaluation delay).
- **Likely dynamics:** Depending on signs/weights, can support mutual
  excitation/latch, alternating/oscillatory patterns, delayed decay, or
  saturation. With Relu, negative-side states can be erased, reducing oscillator
  options unless states stay nonnegative and weights create phase patterns.
- **Responsiveness to current sensory input:** Can be wired to current sensors
  and output; ability to respond depends on whether input wins against
  recurrent state and whether outputs are saturated. A strong reciprocal latch
  can ignore later sensory changes.
- **Risks:** Zero fixed point/common dead state; saturation; quantization
  collapse of small cycles; periodic but behaviorally trivial action loops;
  harder to reason about than one neuron; phase/state persistence on restore
  required.
- **Interpretability/testability:** Medium; still small enough for exhaustive
  unit tests over representative bounded states and multi-tick sequences, but
  more state combinations and polarity/quantization cases.

### 5.3 Small recurrent cycle

- **Structure:** A ring/cycle of `k` Hidden neurons with cycle synapses (for
  example `H0->H1->...->H{k-1}->H0`), plus optional input/output connections.
- **Minimum internal resource:** `k` neurons, `k` cycle synapses.
- **State initialization:** Zero default; a nonzero pattern requires approved
  init, bias, or input injection; zero state remains zero under zero drive.
- **Evaluation delay:** Each hop reads previous output; one evaluation per hop
  means a state pattern can rotate/evolve over ticks with deterministic phase.
- **Likely dynamics:** Can implement traveling pulses, phase/ring counter-like
  sequences, delayed propagation, or periodic state patterns if gain/sign and
  activation permit. Inputs can inject pulses or perturb phase; saturation and
  rounding can pin a pulse or kill it.
- **Responsiveness to current sensory input:** Possible via input-to-hidden
  synapses; recurrent ring may compete with or overwrite input, and a
  self-sustaining ring can be insensitive until perturbed/cancelled.
- **Risks:** Trivial deterministic periodic loops that cause repetitive action
  sequences without exploration; all-zero fixed point; saturation; quantization
  kills low-amplitude patterns; phase ambiguity after reset/snapshot restore if
  initialization timing differs; more resource/testing surface than small
  self/reciprocal patterns.
- **Interpretability/testability:** Medium to lower as `k` grows; phase/period
  can be instrumented, but exhaustive testing grows; must test input
  injection, phase persistence across snapshot, and action-result coupling.

### 5.4 Recurrent Hidden layer

- **Structure:** `m` Hidden neurons with Input->Hidden, Hidden->Hidden
  (including cycles), and Hidden->Output connections; no topology constraints
  beyond capacity.
- **Minimum internal resource:** `m` Hidden neurons plus all input/hidden/
  output edges; can be many synapses.
- **State initialization:** Hidden outputs default zero; zero weights/bias input
  leaves zero fixed point. A nonzero init/bias/sensor drive is needed to start.
- **Evaluation delay:** Input->Hidden uses current external inputs, so Hidden
  can update in the same evaluation; Hidden->Output reads previous Hidden, so
  an input change visible in Hidden at `t` first affects an Output through the
  Hidden path at `t+1`. Direct Input->Output paths, if present, can act at the
  same evaluation, creating mixed immediate/delayed paths.
- **Likely dynamics:** Richest candidate class: integration/maintenance of
  sensory history, recurrent state, nonlinear thresholds, multiple internal
  modes, sensory-dependent trajectories; also most vulnerable to unintended
  cycles, saturation, quantization sensitivity, and difficult-to-interpret
  behavior. No topological ordering is needed in current evaluator.
- **Responsiveness to current sensory input:** Capable of responding to current
  inputs and retaining context; actual responsiveness depends on gains,
  saturation, and whether recurrent input dominates. Can feed both immediate
  direct output paths and delayed Hidden paths (ownership/arbitration is a
  topology/weight decision, not currently designed).
- **Risks:** Large weight/topology state space; stable zero; saturation;
  periodic loops; hidden mode masking sensory changes; quantization boundary
  sensitivity; accumulation saturation ordering; harder to establish intended
  behavior and deterministic acceptance tests; capacity use may consume much of
  the 34 neuron/142 synapse headroom under ID0 and increase embedded cost/test
  burden.
- **Interpretability/testability:** Lower for arbitrary recurrences; requires
  structured unit tests, exact state/oracle comparisons, targeted invariant
  tests, and behavioral tests through Intent/Core Command/world. Without
  constraints, testability is not comparable to a single self-loop.

### 5.5 Output-to-Hidden feedback

- **Structure:** Hidden neurons receive previous Output neuron `output_q8_8`
  values through Output->Hidden synapses; Hidden can feed Output (or direct
  pathways); Output values remain the decoded action channels.
- **Minimum internal resource:** At least one Hidden neuron plus Output->Hidden
  and usually Hidden->Output feedback paths; 2+ synapses.
- **State initialization:** Hidden and Output default zero; no separate
  Output state field—Output `output_q8_8` is also the previous action-channel
  value stored after evaluation. Zero state remains zero without drive/init/
  input. A nonzero initial Output is overwritten by the first evaluation unless
  recurrently restored.
- **Evaluation delay:** Output at `t` is source-available to Hidden at `t+1`
  (non-Input source uses previous output); Hidden at `t+1` is readable by
  Output at `t+2`. This creates a multi-evaluation action-feedback loop and
  couples action history to internal state.
- **Likely dynamics:** Can make future actions depend on previous action output
  values (momentum, reversal, alternating direction, feedback-driven state
  changes). Because Output values are decoded actions (positive unique max/threshold
  rules), feedback has semantic coupling to what the organism actually tried,
  not just abstract memory; negative/zero outputs feedback differently than
  positive channels.
- **Responsiveness to current sensory input:** Yes if Hidden/Output receive
  current sensors, but action-feedback can dominate, create self-reinforcing
  repeated directions, or oscillate; direct output feedback may be hard to
  separate from action decoding.
- **Risks:** Action-output coupling makes internal state less independent of
  decoder rules; repeated same action/deadlock, oscillation between actions,
  clamped action output at ±256/0, unintended output bias/negative values,
  Hidden/Output feedback loops (two+ delay) causing periodic cycles; harder
  interpretation because `output_q8_8` serves both action signal and feedback
  state; snapshot restores action-channel outputs and could cause continuity
  differences if designer expects action to be purely readout.
- **Interpretability/testability:** Medium-low unless structure is heavily
  constrained; tests must compare neural state, decoded action, Core execution
  and world result, because same hidden state may produce different action due
  to output saturation/decoder thresholds.

### 5.6 Direct Input-to-Hidden plus recurrent Hidden connections

- **Structure:** Hidden neurons receive current Input channels and recurrent
  Hidden synapses (Hidden->Hidden), with Hidden->Output readout; direct
  Input->Output paths may or may not coexist. Requires Hidden neuron and
  recurrent Hidden synapses; no new input channels if existing schema inputs are
  used.
- **Minimum internal resource:** At least 1 Hidden neuron with input and
  recurrent hidden synapses (plus readout); grows with number of hidden neurons
  and connections.
- **State initialization:** Current Hidden outputs are zero at build; depending
  on connected input values, first evaluation can create nonzero Hidden output
  from current Input. If no connected input is nonzero and bias/init zero, it
  remains zero. A nonzero initial state can seed activity if approved.
- **Evaluation delay:** Current Input affects Hidden in the same evaluation;
  Hidden->Output uses previous Hidden, so output sees the updated Hidden one
  evaluation later (a one-tick latency relative to direct Input->Output). The
  recurrent hidden self/cycle reads previous Hidden values and adds one
  evaluation per recurrent edge.
- **Likely dynamics:** Supports sensory-driven state integration and memory of
  recent observations, context-dependent responses, persistent activity after
  input changes if hidden recurrence sustains it. Can also produce stable zero,
  saturation, oscillations, and multi-state behavior depending on structure.
- **Responsiveness to current sensory input:** Strong candidate for direct
  ongoing drive from existing sensors; actual sensitivity depends on whether
  inputs are connected and gains permit changes, and whether state is latched
  or saturated. Direct bypass vs delayed Hidden path can cause conflicting
  output signals; their combination needs explicit design not present today.
- **Risks:** Still zero fixed point under all-zero inputs/zero bias/zero init;
  saturation can mask input; recurrent weights may create trivial loops;
  quantization can create small fixed points or unstable/periodic cycles;
  synapse count grows quickly; multiple hidden outputs timing/readout; test
  matrix must cover input pulse, input disappearance, constant input, blocked/
  successful outcomes, and snapshot continuation.
- **Interpretability/testability:** Medium for small structured hidden state,
  lower for arbitrary recurrent network; straightforward to test input-to-
  hidden timing and persistence at unit level; require deterministic exact
  output/state sequence tests and world-level behavior tests.

### 5.7 Topology comparison summary

| Pattern | Min neurons / internal synapses | State init today | Evaluation delay | Main dynamics/risk | Input response | Interpretability/testability | Capacity note |
|---|---|---|---|---|---|---|---|
| Self-recurrent neuron | 1 / 1 | zero default; needs init/bias/input pulse | self source previous output (1 eval) | latch, decay/small fixed point, saturation; action self-loop risk | Yes if wired; latch can mask | High; small state space | Minimal |
| Two-neuron reciprocal loop | 2 / 2 | zero default; needs drive/init | one edge per eval, multi-eval loop | excitation/latch or alternation/cycles; saturation/quantization | Possible; may ignore later input | Medium | Small |
| Small recurrent cycle (k) | k / k | zero default; needs injection/init | one eval per hop; rotating/periodic phase | traveling pulse, period/phase locks, trivial loops | Possible injection; may be phase-locked | Medium → lower with k | Linear |
| Recurrent Hidden layer | m Hidden + edges | zero default; needs drive/init | Input->Hidden same eval; Hidden->Output delayed one eval | rich state/context; saturation/periodic/quantization & test complexity | Good if wired/gains permit | Lower for arbitrary size | Can consume 34 neuron/142 synapse headroom |
| Output-to-Hidden feedback | >=1 Hidden + Output/Hidden edges | zero default; Output overwritten first eval unless loop | Output(t)->Hidden(t+1)->Output(t+2) loop | action-history coupling, self-reinforcement, periodic action loops | Possible but action-dominated | Medium-low; decoder entanglement | Small to medium |
| Input->Hidden + recurrent Hidden | >=1 Hidden + recurrent edges | zero default; first eval can be driven by current inputs | Input current eval; Hidden->Output one eval latency; +1 per recurrent edge | sensory integration/memory; zero fixed point; saturation/cycles/quantization | Direct and context-capable when wired | Medium (structured); lower if arbitrary | Linear; within fixed limits |

No pattern is selected, and resource counts are not a proposal to add neurons
or synapses to any factory.

---

## 6. Exploration and Behavioral Diversity

### 6.1 Layer separation without hidden Core AI

Persistent exploration must be kept distinct from Core decision-making:

- **Neural internal state:** Active Hidden/Output `output_q8_8` values (and any
  approved future persistent controller state) belong to the organism's
  controller slot network. They are deterministic, integer, serialized, and
  evaluated by `Network::evaluate`.
- **Environmental sensory input:** Values gathered from World/Organism state
  through `gather_sensors` and encoded by `encode_sensors` into the fixed input
  channels. They characterize the current body/world situation, not an
  exploration policy.
- **Execution feedback:** Outcome knowledge about requested action execution
  (blocked, moved, interacted, Gravity result, etc.). It is a distinct channel/
  contract from raw environment sensing and is not currently encoded as a
  schema-3 input channel; diagnostics are transient. If used, feedback must be
  delivered deterministically without diagnostics carrying restore-critical
  state and without Core choosing an alternative direction.
- **Physical movement and Gravity:** Core validates/executes/rejects an
  `ActionCommand` and applies physics, interaction, decay, Gravity, and
  lifecycle rules in fixed tick order. Core reports/performs physical outcomes;
  it does not choose alternative exploration directions or initiate exploration
  on the network's behalf. Gravity remains independent of neural intent and
  `supported == 0` is not proof of free fall (C.1 ADR-06 clarification).

No Wander fallback, Core-selected alternative direction, Desktop-only
behavior, or hidden deterministic AI is introduced by any candidate in this
document.

### 6.2 Can recurrent state support continued exploration after Food disappears?

Potentially yes, in the limited sense that nonzero Hidden/Output persistent
state can remain active when food-related input channels return to zero if the
network's own recurrence sustains it (nonzero recurrent fixed point, oscillation,
or lasting trace). Whether that produces "exploration" depends on more than
persistence:

- A recurrent loop with no Food dependence can output a movement direction even
  after Food disappears, if its output channels cross decoder thresholds with a
  unique positive maximum.
- A network may instead persist in a constant direction, an internal-only state
  that decodes to no Move (zero/negative/tied outputs), a saturated output, or a
  trivial periodic loop. The organism could keep requesting a blocked
  direction, repeatedly move into a wall, or do nothing.
- Without a starting seed (nonzero init/bias/tonic input/prior nonzero input
  history), zero-state recurrence cannot start at all. Recurrence alone does
  not guarantee "continue exploring after Food disappears"; it only provides a
  mechanism for state to persist if correctly initialized and structured.
- Food disappearance removes Food inputs but may leave other existing sensors
  (terrain, blockers, supported, last intent, energy ratios) active; a design
  using those inputs would need to analyze which drive remains and whether it
  is meaningful.

### 6.3 Can recurrent state support changing direction after a blocked movement?

Changing direction requires either (a) the requested movement has a
deterministic effect on subsequent neural input/state, or (b) current sensors
already expose the blocking condition and the network's recurrent state reacts
to those sensor changes. Current blockers (`terrain` OOB/Soil, neighbour_body
if another body occupies adjacent cell) are existing sensor inputs, so some
reflex-like direction change is already representable by direct sensor-to-output
weights; Factory ID0 currently only has limited blocker suppression on N/E/W
preferences and no hidden state. Explicit "last movement was blocked" outcome
is **not** an existing schema-3 input; execution diagnostics are transient and
must not be used as a hidden feedback channel.

If execution-feedback-driven state transitions were approved, a blocked event
could toggle/inhibit a recurrent state so the next requested direction changes.
That design must satisfy:

- the blocked outcome is deterministic and available at a defined evaluation/
  tick point;
- the feedback is represented through approved sensor/channel/state semantics,
  not transient diagnostics or Desktop UI state;
- restoring a snapshot after the blocked event reproduces the same next state and
  action;
- Core still validates the requested Move and rejects blocked movement; the
  network, not Core, chooses the next requested direction;
- feedback may still produce an invalid/blocked repeated direction; there is no
  Core guarantee of a valid alternative.

No final feedback channel or blocked-state mechanism is selected in C.2.1.

### 6.4 Can recurrent state support changing direction after successful movement?

Successful movement could change future behavior through:

- current sensory changes caused by movement (neighbor/terrain/items/food/plant
  differences, `supported` changes, items entering/leaving direction ranges),
  which feed the network deterministically;
- an execution-outcome feedback pulse/state transition if future C.2.2 defines
  and approves such a contract (e.g., remembering that last requested movement
  succeeded, advancing phase, toggling direction);
- internal recurrence/oscillator dynamics that naturally evolve state each tick
  independently of explicit success feedback, though that is not proof of
  success-driven adaptation and may produce trivial loops.

Explicit success feedback is not currently in schema 3 and cannot be carried by
diagnostics as continuation state. It requires an owner-approved feedback
contract and state/timing design. A recurrent network could also become
structurally stuck (constant action/blocked) after success if feedback/output
saturation reinforces the same direction; success itself does not guarantee
adaptive changes.

### 6.5 Can recurrent state support behavior that does not become permanently stationary?

Internally, nonzero fixed points, cycles, or state driven by ongoing inputs can
prevent the **neural state** from becoming permanently zero. Behaviorally, this
is weaker:

- The network might be persistently internally active but output zero/negative/
  tied values that decode to `ActionCommand{}`.
- The network might output a constant requested Move/Eat that is repeatedly
  blocked, fails application, or targets unavailable resources.
- Saturation or stable cycles can produce trivial repetitive requests.
- Death, starvation, energy limits, or physics can make the organism unable to
  act regardless of network state; the network cannot override Core rules.
- A properly structured recurrent oscillator/feedback loop can produce changing
  outputs, but avoiding permanent stationary behavior is an empirical/behavioral
  property requiring analysis and tests of decoded Intent, Core Command,
  execution outcome, and world state, not merely nonzero `output_q8_8`.

### 6.6 Deterministic but non-identical organism behavior without RNG

Under the verified deterministic rules:

- Two organisms with identical network topology, weights, biases, initial neural
  state, identical sensor sequences, and identical deterministic processing
  context produce identical evaluations, Intents, ActionCommands, and physical
  outcomes (assuming Core's fixed order/state is identical).
- Deterministic non-identical behavior can arise from different **initial
  conditions** (body positions, surrounding terrain/items/plants, slot/
  generation/context if approved), different **sensory histories**, different
  **execution feedback** outcomes, or different **world interactions** (for
  example one is blocked by a neighbor body while another is not). Existing
  `NetworkBuildContext` carries seed and OrganismId, but Factory ID0 currently
  ignores it and produces identical topology/weights/zero outputs for every
  organism; using context for deterministic individualization is an owner
  decision, not current behavior.
- Recurrent dynamics can amplify small deterministic differences (sensitive
  dependence) into different trajectories, but cannot make identical initial
  states in identical conditions differ without an external difference. That
  amplification is not guaranteed to be desirable, stable, or behaviorally
  meaningful; quantization/clamping can instead erase small differences or
  synchronize outputs.
- No RNG, wall clock, floating-point perturbation, or uninitialized memory is
  allowed to create diversity. No genetic differences or organism-specific
  initial state are currently implemented for production Factory ID0. A future
  deterministic per-organism initialization derived from an approved context
  would be a deliberate policy change requiring owner approval, not an implicit
  consequence of recurrence.
- Deterministic identical behavior for identical conditions is a useful oracle
  property for tests; behavioral diversity cannot be claimed universally
  without defined initial/environmental differences.

---

## 7. Lifecycle and State Persistence

Persistent recurrent state must reside in the organism's controller-bound
network (active Hidden/Output `output_q8_8`, plus any approved new serialized
state); it must not be stored only in diagnostics, Desktop objects, Viewer
capture state, or static/global test data.

### 7.1 Lifecycle event matrix

| Event | Verified current behavior | Requirements/questions for approved persistent state |
|---|---|---|
| Initial organism creation | Simulation installs organism state/body; `NeuralController` slots are not eagerly bound at session create. On first live `decide` for the organism, slot state is Empty/Failed/previous: it calls `slot.network.clear()`, sets organism, factory `build` builds schema3 ID0: 80 Input +14 Output, 50 synapses, all zero outputs/bias0; validates; marks Bound; evaluates. Factory ID0 ignores build context. All neuron outputs start at zero; there are no Hidden neurons. | If a nonzero initial state/drive is approved, define whether it is produced by a factory initializer, bind hook, or lifecycle hook; ensure every creation path (`spawn_in_cave`, `spawn_initial_group`, `spawn_organism_at`, test/install paths, any restored/bound insertion) follows the same deterministic semantics. Must not rely on transient diagnostics/Desktop state. |
| Reset | `SimulationSession::reset` recreates simulation and calls `controller_.reset()`. `NeuralController::reset` loops all slots: `slot.network.clear()`, organism `{0,0}`, state Empty. `Network::clear()` resets all neuron/synapse payloads to defaults (output 0, bias 0, etc.), counters/revision 0, schema 1/1, while preserving generation histories. `clear_state()` also resets controller, simulation config/tuning/initialized/scene flags. | Approved initial state must be recreated identically after reset, with deterministic generation/hash consequences. Reset must not inherit old state. `Network::reset_state` only zeros active Hidden/Output outputs and is not currently called by controller/session production code; do not assume it is a lifecycle hook without explicit design/tests. |
| Organism death | Dead organisms do not receive a live `decide`: `decide` returns default ActionCommand for `!self.phys.alive`. A bound controller slot is not automatically cleared merely by death; Simulation death/removal rules and tests determine what remains serialized. Dead slot state may remain in controller records/hash until slot reuse/reset/restore. | Dead state must not affect living organisms or be mistaken for new creation state. Decide whether dead slot state should remain serialized (current snapshot behavior if bound) or be treated/cleared explicitly; any change requires approval because it affects snapshots/hashes/old behavior. For deterministic continuation, state must be well-defined whether organism is dead and later removed/reused. |
| Slot reuse / generation change | Organisms and controller slots are uniquely identified by `(slot, generation)`. When a new organism with a different generation (or otherwise different `OrganismId`) uses the same slot, `decide` sees Bound-but-not-same organism (or Failed/Empty) and calls `slot.network.clear()`, rebuilds factory, validates, and binds. Existing test `neural_controller_generation_change_resets_recurrent_state` shows old recurrent response does not leak to the new generation; repeated same organism id reuses recurrent state. `Network::clear` preserves old neuron/synapse ID generation history, so newly added neurons/synapses get incremented generations; old IDs remain invalid. | Explicit initializer must run for new organism even when rebuilding a previously used slot; generation history/IDs must remain deterministic. Old recurrent state must be cleared or deliberately initialized, never silently copied. Slot reuse must preserve per-organism independence and snapshot canonical/reference rules. |
| Snapshot save | Snapshot v3 validates controller state, then writes 32 fixed controller slots (state/organism ID/counters/revision/schema + all 128 neuron records + all 192 synapse records). Each neuron record includes id slot/generation, bias, `output_q8_8`, kind, activation, channel, flags. All neuron outputs, including active Hidden/Output recurrent state and active Input unused output field, are serialized. Inactive neurons must be canonical (`empty_neuron_is_canonical`, output 0). | Existing neuron output records are sufficient to save pure output-based recurrent state for active Hidden/Output networks within current schema/capacity/factory. Any extra persistent state concept must be serialized (likely v4/new section) and hashed; diagnostics cannot substitute. Snapshot at tick 0 before lazy binding has Empty controller slot; after binding it has saved network outputs; semantics must be clear. |
| Snapshot restore | `parse_controller_section_v3` validates exact section size, accepts factory kind 0/1, reconstructs controller factory kind/seed, slots, all neuron/synapse fields/IDs, schemas/revision, validates each network and canonical inactive records, validates controller state. Restore verifies Simulation, controller (`state_hash_v3`), and full session v3 hashes before swapping. `SimulationSession` restored Bound networks are not lazily rebuilt; next tick evaluates with restored stored outputs. Old saved schema3 empty networks restore without migration. | Restore must set exact state needed by next evaluation, including recurrent Hidden/Output outputs; do not overwrite restored state with a creation initializer. If a future factory/network uses new fields or factory kind, snapshot version/factory compatibility/owner decision required. Restoration into an existing session must replace old state deterministically (existing parse swaps staging session); restore of Empty slot later binds fresh factory state, not saved state. |
| Deterministic replay | Fixed array iteration/order, integer arithmetic, deterministic bind/build/evaluate, and serialized state define identical trajectories for identical inputs/factory/initial state/config. `controller_hash`/`state_hash_v3` include network output state; session hashes include controller + simulation. | Every persistent field that can affect future behavior must be deterministic and included in state identity/hashing/equality/replay. Initial state, feedback timing, session slot order, and factory context must be deterministic and free of RNG/wall-clock/heap nondeterminism. Tests must compare full neural state, Intent, Core Command, execution outcome, world state, and snapshot bytes. |

### 7.2 Serialized neuron records and controller rebinding specifics

Verified details from `snapshot.cpp` and `neural_network.cpp`:

- All 32 controller slots are serialized, including Empty/Failed/Bound slots.
  Empty/Failed slots require zero active neurons/synapses, revision 0, schema
  1/1; Bound slots require schema 2/2 or 3/3 and a valid network. Slot
  state/organism is part of controller validation/hash.
- A network's fixed arrays are written directly slot-by-slot: every neuron slot
  (active or inactive) contributes a 12-byte record; every synapse slot (active
  or inactive) contributes a 16-byte record. Inactive neuron records must satisfy
  canonical fields and `output_q8_8 == 0`. Inactive synapse records require
  invalid slot ids, zero generations/endpoints/weight/flags/reserved.
- Reading restores ids, bias, `output_q8_8`, kind, activation, channel, flags,
  synapse endpoints/weight/flags/reserved directly, then `Network::validate()`
  and `validate_controller_state_v3()` run. `Network::validate()` accepts Hidden
  neurons with channel 0 within capacities and valid activation; it does not
  require every Input/Output channel to exist or require Hidden neurons to be
  absent. Thus Snapshot v3 already has a representation for active Hidden
  neurons and their outputs within schema 3 capacities, subject to factory
  identity/compatibility policy.
- Restored Bound networks are not rebuilt by `SimulationSession::parse_full`
  before the next tick; the next `decide` sees Bound with matching organism id
  and evaluates the restored network directly. Its previous Hidden/Output
  `output_q8_8` values are therefore the state for the next evaluation.
  Restoring into an Empty slot leaves no network until a later bind builds fresh
  factory output (zero unless future initializer applies at bind).
- Controller `state_hash_v3` includes all neuron records including
  `output_q8_8` for every slot (active and inactive), all synapse records,
  active counters/revision/schema, factory kind/seed, and slot bindings. Snapshot
  restore checks controller hash, simulation hash, and session hash; the
  session v3 hash combines simulation and controller hashes. Thus changes in
  recurrent outputs alter snapshot state/hash identity even without any new
  format field.
- `SimulationSession::parse_full` uses a staging session and swaps only after
  validation/hash success; restore replaces controller state rather than merging
  old recurrent state. Existing behavior tests confirm restored continuation
  matches reference bytes/behavior and old empty schema-3 networks restore
  without migration.
- `Network::reset_state()` zeros only active Hidden/Output output fields, not
  Input outputs, and does not reset topology/counters/generations; it is not
  invoked by `NeuralController`/`SimulationSession` production paths in current
  source. It is therefore a potential test/utility semantic but not an existing
  production lifecycle guarantee.

---

## 8. Snapshot v3 Compatibility Analysis

Snapshot v3 and `state_hash_v3` remain unchanged during C.2.1. This section
separates verified existing behavior, possible reuse, and unresolved future
questions.

### 8.1 Verified existing behavior

1. **`output_q8_8` records exist, serialize, and restore.** Every `Neuron`
   record in a controller-bound network has `output_q8_8` as a serialized Q8.8
   integer field. `Network::evaluate` reads previous non-Input source
   `output_q8_8` values and writes new active Hidden/Output values after output
   channel validation. Therefore active Hidden/Output `output_q8_8` is an
   existing persistent recurrent-state representation in the data model.
2. **All controller slots are serialized.** The fixed v3 controller section has
   records for all 32 slots, including each slot's binding state/organism,
   active counters/revision/schema, all 128 neuron slots, and all 192 synapse
   slots. A Bound slot's active Hidden/Output state is included; an Empty slot
   has zero active network state. There is no separate "only active slot"
   variable-length serialization that would omit state.
3. **Restore reconstructs the state needed by the next evaluation for an
   existing output-based network.** Parsing restores neuron ids, bias,
   `output_q8_8`, kind, activation, channel, flags, synapse ids/endpoints/
   weights/flags, active counts, schemas/revision, and slot binding state;
   validation checks network/node/synapse canonical rules; the restored Bound
   network is evaluated directly on the next tick without an intervening reset
   or factory rebuild. Existing continuation/old-empty tests confirm exact
   restored behavior for tested schemas. The exact next-evaluation state is
   the restored active Hidden/Output `output_q8_8` values plus restored
   topology/weights/biases and derived current inputs.
4. **Inactive neuron state is canonical, not silently retained.** Empty neuron
   slots must have invalid id slot, zero bias, `output_q8_8 == 0`, kind Hidden,
   activation Identity, channel 0, flags 0; validation applies when writing and
   parsing controller state. `Network::clear()` resets every neuron/synapse
   payload to default values (preserving generation history);
   `add_neuron`/`remove_neuron` construct default payloads (zero output) and
   manipulate generations. Thus inactive stale outputs are rejected/cleared
   rather than treated as persistent behavior. Caveat: active **Input** neuron
   `output_q8_8` is not updated or read by evaluation, though it is present in
   the record/hash and can be noncanonical if manually set; it must not be
   repurposed as recurrent state.
5. **Lifecycle clearing/initialization is deterministic today at zero-state
   level.** Session reset clears all controller slots/network payloads/topology;
   organism/slot rebind with a different organism id calls `clear` and rebuilds
   Factory ID0, producing zero outputs; same organism bound slot retains state
   across ticks. Death returns default decision without evaluation and does not
   automatically clear a previously bound slot; slot reuse clears on rebind.
   Current Factory ID0 has no nonzero initial state hook, so "initialization"
   is currently simply zero output/zero-bias construction.
6. **v3 fixed format and identity constraints are real.** Controller slot size
   is statically fixed at 4637 bytes and controller section at 148384 bytes;
   adding a serialized field requires changing these layouts. Snapshot v3
   accepts factory kinds only 0 and 1; other factory identities are rejected.
   Bound network schemas accepted by controller validation are 2/2 and 3/3;
   schema encoding is fixed. The controller hash/state hash includes existing
   neuron `output_q8_8` and all neuron/synapse fields; session v3 hash combines
   simulation and controller hashes.

### 8.2 Possible reuse of existing fields (not a decision)

Subject to owner approval of topology/weights/initialization/factory policy,
the existing v3 record format could carry recurrent activity **without a new
persistent field** if all of these hold:

- state is represented solely by active Hidden/Output `output_q8_8` values
  (and existing bias/weight/topology fields) within schema 3 and fixed 128/192
  capacities;
- factory identity remains one of the v3-approved kinds (0 or 1) or an approved
  compatibility strategy is defined for any new topology/behavior; current
  Factory ID0 pointer builds schema3 ID0 and has no Hidden/recurrent synapses,
  so a behaviorally different production network requires explicit owner
  authorization even if it still uses kind 0's snapshot bytes;
- no separate per-neuron age/trace/decay/phase/feedback latch or per-slot
  creation-drive field is required beyond values storable in existing fields;
- initialization/lifecycle semantics are defined such that saved restored
  state is not overwritten and new organisms always get approved deterministic
  initial state;
- existing hashes/known vectors/snapshot incompatibility expectations are
  accepted/updated under owner control (saved old networks remain saved bytes;
  no implicit migration is assumed).

Existing bias fields could in principle encode tonic drive, and existing
existing schema input channels (notably the always one-hot `last_intent` group
if wired appropriately) could provide external drive without a new input
channel. Both are behavior/topology/weight policy changes, not current Factory
ID0 behavior, and are not selected here.

### 8.3 If existing format is insufficient: minimum format change consequences

If a future approved design needs persistent state that cannot be represented
in existing active Hidden/Output `output_q8_8`/bias/weight/record fields—for
example per-neuron traces/decay counters, per-slot creation-drive flags not
materializable into neuron outputs, execution-feedback history/latches, or
new schema channels—the minimum consequence is:

- add the required fixed-size serialized field(s) to the controller/network
  format, changing the fixed controller slot size (currently 4637 bytes) and
  controller section size (currently 148384 bytes), and possibly snapshot
  encoding/static assertions;
- likely require **Snapshot v4** (or an explicitly versioned incompatible
  extension): Snapshot v3 has fixed sizes, schema checks, factory kinds 0/1,
  and old-binary restore/hash contracts that should not be silently altered;
- if new input/output schema channels are involved, expand schema channel
  counts/encoding/factory capability, with snapshot/factory/version changes;
- include new fields in deterministic state hashing (and define how
  `state_hash_v3` remains unchanged for existing v3 content versus a future
  version's hash) and in restore/equality tests;
- account for fixed memory/capacity/embedded cost on ESP32-C6 and preserve
  allocation-free integer deterministic hot path;
- define compatibility/migration policy for existing snapshots: v3 parse must
  remain able to restore old saved networks without silently inventing new
  state; any new behavior requires explicit owner decision on old-vs-new
  factory/network handling.

This is recorded as an owner decision for a separate architecture checkpoint;
no new field, v4, schema change, or hash change is approved by this document.

### 8.4 Unresolved Snapshot/lifecycle questions

- Where should approved nonzero initial state be created: during factory
  `build`, controller bind (`decide` first bind), or session/organism creation?
  What is the deterministic result of snapshotting an organism before its
  first `decide` (unbound Empty slot) versus after binding?
- How should deterministic per-organism differentiation be computed if wanted,
  given Factory ID0 currently ignores `NetworkBuildContext` and no RNG/random
  initial state is allowed? Should it derive from organism slot/generation/
  seed, and how are collisions/behavioral symmetry handled?
- Should a new production topology evolve the existing Factory ID0 function
  directly (same snapshot factory kind 0; old snapshots restore old topology,
  new sessions build new topology), introduce a new factory identity (v3 rejects
  kinds >1; requires snapshot/compatibility change), or keep a legacy split?
  No choice is made here.
- If execution feedback is used, is it an existing/new sensor channel,
  deterministic derived state, or persistent controller state? Diagnostics are
  transient and cannot be the carrier. How does restore after a feedback event
  reproduce the event/next state?
- What is the desired semantics for dead Bound slots (currently state stays in
  slot record/hash until reuse/reset/restore)? Any lifecycle clearing policy
  must be tested and hash/snapshot consistent.
- How should active Input `output_q8_8` (serialized/hashable but unused by
  evaluation) be handled if future tooling manipulates it? It is not a
  substitute for approved persistent state.
- Do existing known state hash/vector tests, old saved snapshot behavior, and
  Desktop/Viewer diagnostics need explicit owner-approved baseline updates
  when a behavior-changing production network is later introduced?

---

## 9. Embedded Cost Analysis

All candidates must satisfy the Core/embedded constraints: C++17, ESP32-C6
minimum target, fixed-capacity storage, integer Q8.8 arithmetic, deterministic
iteration order, no heap allocation in the Core hot path, no floating point, no
RNG, no wall-clock dependency, and bounded/predictable execution cost. No
solution may depend on Desktop-only behavior or Desktop-only storage. Neuron
and synapse capacities are not increased automatically.

### 9.1 Baseline verified cost structure

- `Network` stores fixed arrays: 128 `Neuron` records and 192 `Synapse` records
  plus counters/metadata; `NeuralController` stores 32 fixed `NetworkSlot`
  records. Serialized snapshot record sizes are verified as 12 bytes/neuron and
  16 bytes/synapse; controller slot record 4637 bytes; full controller section
  148384 bytes. In-memory struct layout may include alignment/padding beyond
  serialized bytes and must be checked on target separately before any capacity
  change; this document does not assert a total RAM figure.
- `Network::evaluate` uses fixed stack-local arrays (`accum[128]` and
  `next_output[128]` plus outputs/input handling) and bounded loops over 128
  neuron slots and 192 synapse slots. It performs integer q8 operations,
  saturating accumulation, activation clamp, and output channel validation; no
  heap allocation, floating point, RNG, or clock calls occur in the evaluator.
- Evaluation cost is bounded by active fixed capacities and is deterministic;
  synapse order and activation/neuron loops are fixed ascending slot scans.
- `NeuralController::decide` performs encoding into fixed arrays, bound-network
  evaluation, and decoding; binding/build is a bounded factory construction path
  over fixed records and validation, occurring lazily when an organism requires
  a slot bind/rebuild.
- Snapshot save/parse operate over fixed-size records with bounded loops; hashes
  cover fixed arrays deterministically.

### 9.2 Per-mechanism cost and embedded implications

| Mechanism | Added runtime/storage cost if using existing fields | Fixed-capacity impact | Determinism/embedded notes |
|---|---|---|---|
| Deterministic nonzero initial state | Initialization loop over active neurons at creation/bind is bounded (≤128); no per-tick evaluator cost beyond existing neurons/synapses; values stored in already-existing output fields | Existing neuron slots; topology (if recurrent) consumes spare 34 neuron/142 synapse slots under ID0; no capacity increase implied | Integer constants/context; no RNG/clock/heap. Must run deterministically on creation/rebind/reset and be skipped on restore |
| External tonic input (existing channel or new) | If existing schema channel: encoder work already bounded; additional synapses consume fixed slots, evaluator loops over enabled synapses ≤192; no new storage | Existing channels avoid input array growth; new channel/schema would increase schema fixed representation/snapshot/factory cost and needs decision | Drive depends on source state; integer deterministic. New channel cannot be assumed free just because arrays have indices |
| Recurrent feedback (topology via existing synapses) | Evaluator already supports cyclic synapses without topological sort; long as synapse count ≤192, runtime bounded by existing slot scan; no extra state beyond output fields | Consumes neuron/synapse slots; topology/weights factor into hash/snapshot; no dynamic memory | Cycles legal; deterministic slot order; synthesis of topology/validation bounded. Be mindful of accumulator saturation slot-order sensitivity |
| Explicit oscillator-like topology | Similar bounded fixed scan cost as recurrence; no special runtime engine if encoded in neuron/synapse records; if separate oscillator phase rule/fields were added, extra state/logic/format cost | Consumes nodes/synapses proportional to k; no capacity increase; state must be serializable | Deterministic periodic dynamics, phase persistence matters; no wall-clock phase; quantization/clamping bounded integer |
| State-dependent activation/decay | Current Identity/Relu already branch/saturate O(active neurons); custom decay coefficient/activation would require new semantics/fields/validation and per-neuron state/operation, not free | New persistent field/custom activation likely snapshot format/version/state-hash impact | No float/exponential decay allowed; integer approximation must be bounded/deterministic and approved; new activation not selected |
| Execution-feedback-driven state transitions | If delivered through existing sensor/encoded channel or existing neuron state, main evaluator cost remains bounded fixed loops; Core feedback contract and tests add implementation complexity; if new feedback channels/state/latches, storage/encoding/snapshot cost increases | Existing state fields only for pure state transitions; new feedback channel/persistent field requires schema/format/capacity decision | Must be deterministic/tick-order-defined; no diagnostics as state; restore must reproduce pending outcome; no Core direction selection |

### 9.3 Capacity and complexity cautions

- Current Factory ID0 occupies 94 of 128 neuron slots and 50 of 192 synapse
  slots. That leaves at most 34 neuron slots and 142 synapse slots if all
  existing ID0 neurons/synapses remain and capacities stay fixed. Any recurrent
  Hidden design, oscillator ring, or multi-neuron layer must fit this headroom
  without assuming capacities will be raised. The exact factory topology/weight
  change is an owner decision.
- All candidate mechanisms should be evaluated for worst-case fixed work per
  living organism per tick: bounded neuron count/computation, synapse scan,
  encoder/decoder fixed work, no unbounded loops/allocation, no recursion/path
  search in evaluator. The current evaluator's fixed slot scan is a useful
  baseline constraint; adding separate per-neuron state or feedback phases
  increases code/storage and must remain bounded and deterministic.
- Testing and embedded validation cost increases with recurrent complexity and
  hidden state. Structured small topologies have smaller state spaces and
  simpler oracles; arbitrary recurrent Hidden layers require broader targeted
  state/sequence tests and more careful code-size/RAM review. This is a design
  trade-off, not a reason to skip required tests.
- Desktop-only feedback/render/diagnostics cannot be part of Core hot path or
  persistent state; Viewer may display approved diagnostics but deterministic
  replay/restore must be reproducible from Core/controller/session state.

---

## 10. Candidate Mechanism Comparison Matrix

No winner is declared. Ratings below are qualitative comparisons derived from
the verified architecture; they describe trade-offs, not approved decisions.

Legend:
- **Start from zero input:** whether mechanism can cause nonzero state/activity
  when all external inputs are zero and initial state is zero (without hidden
  Core behavior). Initialization approaches assume their own valid creation
  condition is present.
- **Persistence:** ability to retain internal state when external inputs return
  to zero/unchanged (given suitable topology/values; not guaranteed useful).
- **Sensory responsiveness:** ability to respond to current/changed external
  sensory inputs when appropriately wired.
- **Diversity:** per-organism behavioral non-identity achievable without RNG,
  genetic differences, or organism-specific initial state. "Conditional" means
  only through environmental/state differences or an approved deterministic
  context policy, not guaranteed.
- **Snapshot v3 compatibility:** compatibility of format with existing v3 if
  implementation uses existing fields/topology within approved schema/factory
  constraints; topology/weights/hash changes still require owner approval.

| Candidate mechanism | Start from zero input | Persistence | Sensory responsiveness | Deterministic behavior | Per-organism diversity without RNG/genetics/own state | Snapshot v3 compatibility | Fixed-capacity cost | Implementation complexity | Major failure modes |
|---|---|---|---|---|---|---|---|---|
| Deterministic nonzero initial state | Yes once applied (nonzero initial state overrides zero fixed point; may still be overwritten if topology doesn't use it) | Conditional: only if recurrent topology/path preserves state | Conditional: can bias/seed response if wired, otherwise initial state may vanish | High (integer constants/context deterministic) | Constant init: none (identical); context-derived init would require approved policy and current ID0 ignores context | Existing `output_q8_8` fields can store init state without new field; hashes/snapshots/topology change with approval | Low: bounded init loop, existing neuron slots | Medium: creation/rebind/reset/restore timing + topology to use state | Overwritten before effect; constant identical behavior; initial value decays/saturates; reset/restore mismatch; requires topology not currently in ID0 |
| Deterministic bias / tonic drive (existing bias field) | Yes if nonzero Hidden/Output bias; Input bias has no effect | Yes while bias keeps driving; can saturate or maintain fixed/periodic state | May respond if inputs modify accum, but strong tonic drive can mask input; may yield constant action | High integer Q8.8 deterministic | Constant bias: none unless tied to approved context; same network/init => same behavior | Existing bias field serialized in v3 format; changing Factory ID0 bias/topology changes hashes/snapshots/known vectors and needs approval | Very low: existing per-neuron bias, no extra runtime | Low-medium: choose bias and topology; saturation/constant-output analysis | Constant repeated action/no-op; saturation; identical behavior; zero desired diversity; bias ignored on Input neurons |
| External tonic input (existing channel or dedicated new input) | Yes if channel is nonzero for all relevant states and wired; not guaranteed for condition-dependent channels; new dedicated channel needs schema | Conditional: input remains if source persists; if source can be zero, network recurrence/state needed | High if wired and gains allow; constant input can still produce constant output | High if source deterministic | Conditional: differs when sensor/world state differs; identical conditions same; using existing one-hot last_intent group can give constant drive but policy/topology needs approval | Existing schema/channels avoid v3 format change; new channel/repurposing input39 changes schema/factory contract and requires version/owner decision | Low-medium with existing channels + synapses; new channel schema/array/snapshot growth | Medium: encoder/source selection and wiring; schema decisions if new | Input may be zero when needed; identical conditions; new channel compatibility/capacity; constant sensor can yield trivial loop |
| Persistent recurrent feedback (synapses/output state) | No, not from zero state with zero bias/inputs; needs seed/tonic/input/feedback | High conditional: recurrent loop can hold/oscillate state; may also decay or saturate | High if current inputs wired and loop not locked; can latch/ignore changes | High integer deterministic; slot/saturation ordering must be fixed | Conditional: environmental/input history and differences can diversify; identical state/conditions identical; recurrent sensitivity amplifies only differences | Existing schema3 Hidden/Output records and v3 format can carry state if within capacities/factory identity approved; topology/weights change hashes/snapshots | Medium: existing neuron/synapse slots; cycle scan bounded by 192 synapses; no new engine required for pure recurrent edges | Medium-high: design topology/weights/initialization and analyze dynamics | Zero fixed point; saturation/quantization fixed points; trivial periodic loops; latch failing to change after blocked move; action decoder no-op; instability/sensitivity |
| Explicit oscillator-like topology | No from zero without nonzero bias/init; with seed/bias yes | High conditional: periodic state can continue absent input; phase persists if saved | Conditional: can be perturbed by inputs, but may phase-lock/ignore; periodic loop may be trivial | High integer deterministic; phase relative tick deterministic | Conditional: different initial phase/environment can differ; identical initialized oscillator/conditions phase-locked identical; phase seed needs approval | Existing neuron/synapse records fit v3 format; phase state in outputs serialized; topology/weights change hashes; factory compatibility decision | Medium: k neurons/k synapses; bounded scan; can consume capacity linearly | Medium-high: design cycle, bias/seed, phase/readout, avoid trivial periodic behavior | Zero fixed point; trivial repetitive action loops; quantization collapse/saturation; phase mismatch after restore if init incorrectly reapplied; not responsive to obstacles/food |
| State-dependent activation or decay | No by itself if zero state/inputs and no bias/init; custom rule needs source of activity; classic decay would decay zero to zero | Conditional: decay tends to lose persistence unless balanced by feedback/input; custom rule semantics open | Could tune responsiveness/forgetting if implemented, but not currently available | High if integer rule defined deterministically, but new rule/fields must be hashed/serialized | Conditional like other deterministic network dynamics; no intrinsic diversity without state/context differences | Current format has only Identity/Relu and no decay field; new activation/coefficient/persistent trace likely requires v4/format/state-hash decision | Potentially low arithmetic per neuron but new field/rule increases fixed RAM/format/complexity; no capacity auto-increase | High: new activation/decay semantics, validation, quantization/exponential constraints, snapshot/version; currently prohibited | Custom rule not approved; floating/exponential temptation prohibited; quantization drift/instability; format/version break; zero still fixed without drive/init |
| Execution-feedback-driven state transitions | No if zero state/inputs and no initial/bias/tonic drive or feedback pulse; feedback outcome could seed/update state only with nonzero effect and lifecycle contract | Conditional: can maintain/alter state after outcome; requires feedback persistence/timing and state representation | Specifically supports reacting to blocked/successful/fall outcomes in addition to current sensors; can also cause loops if feedback reinforces same state | Must be defined deterministic at fixed tick/order; current diagnostics not persistent | Conditional: world/outcome differences can diversify deterministically; identical outcomes/state identical; no RNG | Pure transition into existing Hidden/Output outputs could fit v3 format, but new feedback channels/state or restore-critical latches require format/version/hash decisions | Existing evaluator cost if encoded via existing fields/channels; new feedback schema/state/encoder adds bounded but non-free storage/work; avoid heap | High medium/high: define feedback contract, tick timing, state persistence, Core/network boundary, tests; no current channel | Feedback absent/lost across restore; diagnostics misuse; Core secretly picks direction (prohibited); repeated blocked action/lock; feedback loop oscillation; new schema/version complexity |

**Matrix conclusion (not a winner):** deterministic initial state and tonic/
external drive address the zero fixed point; recurrent feedback and oscillators
address persistence/change while introducing quantization, saturation, and
trivial-loop analysis; execution feedback addresses closed-loop behavior change
but requires an explicit contract and persistence design; state-dependent
activation/decay is not available in the current format and would require
additional owner decisions. All remain candidates for C.2.2 evaluation.

---

## 11. Deterministic Test Matrix (Test Designs Only)

No tests are added in C.2.1. The following matrix is a design for future
authorized stages. Every test should compare, where applicable, the full neural
state (`output_q8_8`, active topology/bias/weights, hidden/output records,
appropriate `state_hash_v3`/controller/session hashes), `Neural Intent`
(`Organism::intent` / `decode_action` result), Core `ActionCommand`, execution
result/diagnostics relevant to behavior, and resulting world/simulation state.
Tests should also assert inactive neuron/synapse canonical state and no
stale-slot contamination.

| Test ID / area | Scenario and setup | Required deterministic assertions |
|---|---|---|
| T01 Initial activation from newly created organism | Build session with approved schema/factory/initial-state policy at tick 0; create organism with neutral/known sensors in a defined world; run first `decide`/tick. Also compare two newly created organisms in identical setup and compare reset-created organism. | Verify active Hidden/Output initial `output_q8_8` before/after first evaluation exactly as approved; verify first-tick Neural Intent, decoded Core Command, resulting world position/state; identical creation produces identical neural state/action/hash under deterministic rules; reset reproduces same initial state (unless policy explicitly distinguishes context with approved deterministic tests); restore-before-first-tick does not reinitialize incorrectly. |
| T02 Zero-input behavior | Build a recurrent network with approved topology but zero initial Hidden/Output state, zero biases, and all-zero `NeuralInputs` (or sensors that encode all-zero with no drive); evaluate/tick repeatedly. | All active Hidden/Output outputs remain exactly zero every evaluation; no recurrent weights/hidden cycles create spontaneous activity; decoded action follows zero-output rules (`ActionCommand{}` with no action/movement); hashes/outputs match explicit zero oracle across all ticks; no memory/uninitialized garbage or diagnostics influence. |
| T03 Recurrent zero-input with drive comparison | Same recurrent topology as T02 but with nonzero approved bias/tonic input/initial Hidden value applied one at a time; then remove/re-zero external input after N evaluations and observe continuation. | For each mechanism, exact output trajectory matches a precomputed Q8.8 oracle: specified fixed point, decay, oscillation, saturation, or persistent cycle; baseline zero-state remains zero; verify behavior after drive/input disappears is as documented; verify internal activity may decode to no-op/constant action exactly per decoder; check saturation/quantization boundaries against oracle. |
| T04 Nonzero initial state semantics | Explicitly initialize Hidden/Output values at boundaries: +1/-1, ±128, ±256, values near rounding thresholds; evaluate with zero inputs for several ticks under an approved topology; include a no-recurrence case and a recurrence case. | Record exact `output_q8_8` each evaluation; verify initial Output is overwritten unless fed, initial Hidden only affects later output according to topology/delay; verify state persistence/decay/fixed point/cycle matches integer oracle; confirm no unintended first-tick intent unless approved; compare state/hash changes versus zero initial. |
| T05 Recurrent state progression and delay | Use a structured Hidden topology with direct input/hidden/output paths; feed a known input pulse then zeros; track every active Hidden/Output output per evaluation and decoded action per tick. | Verify Input→Hidden responds on the evaluation the input is present; Hidden→Output reads previous Hidden (one-evaluation delay); self/reciprocal/ring feedback reads previous outputs; all hidden/output state transitions match explicit integer oracle; verify only active non-Input outputs persist/read; ensure topology/synapse slot order yields deterministic expected state. |
| T06 Deterministic evaluation and hashing | Create two independent controllers/sessions with identical approved network/state/input sequence; include a near-saturation multi-synapse network and different synapse slot orderings as separate fixtures; compare repeated evaluations and `state_hash`/`state_hash_v3`/session hashes. | Same inputs/state/order produce bit-identical neuron outputs, outputs, actions, hashes, snapshots; deterministic fixed slot iteration means no map/hash/pointer-order dependence; near-saturation fixtures match explicit order-sensitive oracle and document that order is preserved by snapshots; any output/hash change reflects actual state change. |
| T07 Quantization boundaries | Construct targeted Q8.8 fixtures around rounding thresholds, including examples such as weight 127 vs 128 with source 1, negative values, Relu cutoff near 0, accumulator near ±1,048,576 with mixed-sign synapses, and output clamp boundaries ±256/0. | Exact integer outputs match `q8_mul`/`q8_add_sat`/`clamp_accum`/activate oracle; test cases distinguish persistent small values vs decay; no floating-point/rounding shortcut; saturation/clamp prevents overflow/wrap; accumulator saturation order behavior is deterministic and documented; activation rejection for non-Identity/Relu remains enforced. |
| T08 Saturation behavior | Drive a recurrent/oscillator network to strong saturation with maximal weights/fan-in/relu; compare response to weak input changes while saturated and after removing strong input; include snapshot while saturated. | Identity outputs clamp exactly to ±256, Relu to 0/256, accumulators saturate bounded; saturation persists/changes exactly per oracle; weak inputs are correctly shown as masked or effective; no overflow/wrap; saturated state restores identically and continuation matches reference; decoded action is consistent with clamped output values. |
| T09 Blocked movement feedback | Place a Wall/Soil/body blocker in a requested Move direction; arrange approved network/state so first requested Move is blocked; evaluate feedback-driven state transition (only once feedback contract is approved); compare with no-feedback control. | Confirm blocked execution result from Core; verify feedback/state transition at defined tick/evaluation changes subsequent neural state exactly per approved contract; verify next Neural Intent/Core Command may change only through network, not Core-selected direction; Core rejects blocked move; verify snapshot taken after blocked event restores exact pending/updated state and next action; control without feedback follows unchanged oracle. |
| T10 Successful movement feedback | Open path; arrange network/state so a Move succeeds; apply approved success feedback; vary success/failure outcomes across otherwise identical organisms; inspect resulting Intent/Core Command/world positions. | Confirm successful physical movement and resulting world/body state; verify success feedback transition/timing affects next neural state and action per contract; verify diagnostics are not sole state carrier; snapshot continuation after success matches reference; no hidden Core direction override; compare expected action/world assertions. |
| T11 State reset on lifecycle transitions | Create/bind organism, drive recurrent Hidden/Output state nonzero (and possibly execute actions); then call session reset, remove/recreate organism, and test death/slot reuse according to approved lifecycle; compare before/after initial state/action/hash. | After reset, all controller slots are Empty/cleared and next creation starts from approved initial state, not prior state; different organism generation in reused slot clears old network payload and rebuilds with approved initialization; old neuron/synapse IDs invalid and generation histories deterministic; dead-state behavior matches approved policy; no stale recurrent outputs leak across lifecycle transitions. |
| T12 Slot reuse and multiple slots | Fill multiple controller slots with recurrent state, create a new organism generation in a reused slot, and run independent organisms in different slots; include inactive-slot canonical checks. | Reused slot state is freshly initialized (not old state) and IDs/generations follow deterministic rules; other slots' states are independent and unaffected; inactive neuron/synapse records remain canonical (`output_q8_8=0` etc.); `state_hash_v3`/network hashes reflect exact slot bindings/state; snapshot of all slots restores each slot independently. |
| T13 Snapshot save/restore continuation | Advance a recurrent/feedback session mid-life so Hidden/Output outputs are nonzero and actions/feedback history matter; save snapshot; restore into fresh session; compare restored state/hashes; continue several ticks including new sensory/action/world changes and save again. | Restore reproduces exact neuron outputs/IDs/weights/biases/schemas/revision/bindings and controller/session hashes; next evaluation uses restored previous outputs without reinitializing; reference and restored produce identical neuron state, Intent, Core Command, execution result, world state, and snapshot bytes each tick; diagnostics absence does not affect continuation; test restore at tick0/unbound edge per approved policy; old schema3 zero-synapse network still restores without migration. |
| T14 Replay equivalence | Run a scripted deterministic scenario continuously; separately run from same config with reset/create/replay; also run a save/restore at multiple ticks; compare all observable state and final snapshot bytes/hashes. | Same seed/config/factory/creation order/input/action/feedback sequence yields bit-identical neural state, Intent, Core Command, execution result, world/simulation state, controller/simulation/session hashes, and snapshot bytes; no RNG/wall-clock/heap nondeterminism; no reliance on transient diagnostics or Desktop-only state; approved context-derived initialization (if any) replays deterministically. |
| T15 Multiple organisms identical and different conditions | Create at least two organisms with identical approved topology/init/state in identical local environments and compare; then vary one organism's initial state/position/blocker/food/feedback history while keeping others fixed; compare both identical and differing cases. | Identical initial neural state + identical deterministic inputs/conditions produce identical outputs/actions as deterministic oracle; differing conditions/approved initial conditions may produce differing behavior exactly per deterministic model; no cross-slot state/hash contamination; snapshot restores both independently; diversity claims are not made for identical conditions without approved non-RNG context. |
| T16 Output/decoder and internal-activity distinction | Construct recurrent states with positive unique max, tie, all nonpositive, and Relu-zero Output values; combine nonzero Hidden state with zero/tied outputs; compare `decoded ActionCommand`, `Organism::intent`, and physical result. | Verify persistent Hidden state can exist while decoded action is None/constant per strict decoder semantics; verify only strictly positive unique max maps to Move/action; ensure internal `output_q8_8` assertions are not substituted for behavioral assertions; intentional no-op/constant action cases are documented, not treated as successful exploration. |
| T17 Feedback persistence/timing contract (only after C.2.2 approval) | For every approved feedback type, inspect the exact tick/evaluation ordering between Sense/Decide/Move/Interaction/Gravity/Physiology, save snapshot before and after feedback, restore and replay. | Feedback affects exactly the approved state at the approved evaluation; no stale transient diagnostic dependency; snapshot restore/replay reproduces identical state/action/world outcomes; feedback never selects alternative direction in Core; no ActionCommand/Move+Eat/Gravity/airborne policy behavior changed unless separately approved. |

Test-design constraints for future C.2.3:

- Tests must be deterministic, fixed-capacity, integer-only in Core paths, and
  must not require RNG, wall clock, floating-point tolerances, or Desktop
  behavior.
- Unit tests should use explicit Q8.8 mathematical oracles and targeted state
  sequences rather than non-deterministic or opaque expectation propagation.
- State/hash/snapshot tests should verify both exact state and behavioral
  continuation; unchanged compatible vectors/old snapshot tests must remain
  explicit baseline expectations unless owner approves a new baseline.
- Failure-mode tests should deliberately cover zero state, saturation, ties,
  quantization fixed points, trivial cycles, inactive slot canonicalization, and
  lifecycle reuse, not only favorable exploration scenarios.

---

## 12. Risks and Unresolved Questions

### 12.1 Principal technical risks

1. **Recurrence illusion:** adding recurrent synapses is mistaken for creating
   activity, but the exact zero fixed point remains in the zero-input/zero-bias/
   zero-initial-state case; or a constant bias/initial state creates only
   trivial constant/saturated behavior.
2. **Integer nonlinearity:** Q8.8 rounding produces small fixed points/limit
   cycles and grade-dependent decay unlike real-valued intuition; tests that
   check only a few values can miss quantization hazards. Accumulator saturation
   order, activation clamps, and Relu zeroing must be analyzed.
3. **Saturation/dead output:** high positive feedback or bias clamps outputs and
   hides sensory input; internal activity may persist while decoded action is
   trivial/no-op or permanently blocked.
4. **Action decoder coupling:** Output values are readout/action signals. Strict
   unique-positive decoder semantics mean internal state changes do not
   automatically produce different moves/actions. Output-to-Hidden feedback can
   create action self-reinforcement loops. Any output channel/decoder change is
   separately prohibited in this phase except by owner decision.
5. **No feedback source today:** blocked/success/fall outcomes are not schema-3
   input channels; diagnostics are transient and cannot be serialized feedback
   state. Designing feedback as hidden Core direction selection or restoring
   via diagnostics would be invalid. Feedback timing/tick phase is unresolved.
6. **Snapshot/format compatibility:** modifying fixed capacities, schemas,
   serialized fields, factory kinds, or persistent state beyond existing neuron
   fields impacts Snapshot v3 format/hashes/known vectors; adding a required
   field likely requires Snapshot v4. Old saved networks currently restore as
   saved bytes without migration; a new Factory ID0 topology in-place creates
   old-vs-new network behavior differences that need owner policy.
7. **Lifecycle initialization bugs:** initializing on restore, failing to
   initialize on slot reuse/reset, leaving dead-slot persistent state unclear,
   or relying on uninitialized/stale slots can break deterministic replay.
   Current `reset_state` is not a production controller lifecycle hook.
8. **Behavioral diversity overclaim:** deterministic identical networks/initial
   states/conditions yield identical behavior. Recurrent chaotic sensitivity does
   not create diversity where initial conditions are identical and is fragile
   under quantization; per-organism differentiation without RNG/genetics/own
   initial state is not current Factory ID0 behavior.
9. **Resource/test complexity:** hidden topologies consume limited fixed slots
   (34 neurons/142 synapses headroom under current ID0), increase embedded
   code/RAM/test burden, and can have large state spaces. No capacity increase
   is automatically justified.
10. **Gravity/airborne coupling:** Gravity remains independent and `supported=0`
    is not fall proof; locomotion/airborne policy remains OPEN from C.1. Any
    persistent intent mechanism must not silently change Gravity/tick order or
    make Core choose alternative movement during falling.
11. **Hidden Core AI / Wander drift:** using Core to nudge direction, simulate
    exploration fallback, or select alternatives outside the neural network would
    violate the intended neural exploration authority and is prohibited in this
    investigation.
12. **Transient versus persistent feedback:** execution diagnostics may be
    useful for Viewer/debug verification, but cannot carry information needed
    for deterministic continuation across snapshot/reset/replay. Any feedback
    contract must make its persistent state and timing explicit.

### 12.2 Unresolved questions requiring owner decisions

1. **Initialization origin and semantics:** Should activity start from a
   deterministic factory/bind initializer, nonzero deterministic bias, tonic
   external input, a creation pulse, or a combination? Where exactly (factory
   build vs controller bind vs session/organism creation) does initialization
   occur, and how is snapshot-before-first-bind versus restore-after-tick
   handled?
2. **Deterministic per-organism variation:** Is identical behavior for identically
   configured organisms in identical conditions acceptable, or is deterministic
   context-derived differentiation (slot/generation/seed) intended? Current
   Factory ID0 ignores `NetworkBuildContext` and no RNG is allowed.
3. **Recurrent topology and resource allocation:** Which topology class, if any,
   should be investigated for final design, and how much of the fixed 128/192
   capacity may be used? No capacity increase is presumed; final topology is not
   selected here.
4. **Activation and nonlinearity policy:** Confirm whether design must remain
   within Identity/Relu (and existing Q8.8 clamps), or whether any new activation/
   decay semantics would require separate architecture approval. No activation
   is selected here.
5. **Final weights, biases, and initialization values:** Any changes require
   owner approval and will affect hashes/known vectors/snapshot compatibility.
   No weights or topology are designed in this phase.
6. **Execution feedback contract:** What outcomes need feedback (blocked Move,
   successful Move, interaction result, Gravity fall/landing, etc.), through
   what deterministic channel/timing, and how is feedback state persisted or
   derived across snapshot/restore? Are new sensor channels/schema versions
   approved or only existing channel/state semantics?
7. **Sensor/schema policy:** Existing schema 3 has no new channels; input 39 is
   reserved 0. Is there approval to use any existing channel/drive mechanism, or
   is a schema/new channel change desired? No new sensor channel is approved here.
8. **Factory policy:** Should a future recurrent/initialized network evolve
   Factory ID0 in place (same factory kind 0; old saved snapshots keep saved
   topology; new sessions use new topology), introduce a new factory ID (v3
   currently rejects kinds >1; requires snapshot/factory compatibility decision),
   or maintain a legacy split field? No choice is made here.
9. **Snapshot/state field policy:** Is reuse of existing active Hidden/Output
   `output_q8_8` sufficient for the intended design? If any new persistent field/
   trace/phase/feedback latch is needed, approval of Snapshot v4/format/static
   layout changes and corresponding state hash inclusion is required. No new
   field or v4 is approved here.
10. **State hash/known-vector baseline:** Any behavior-changing topology/weights/
    initialization or factory output affects `state_hash_v3`, controller/session
    hashes, known vectors, and old snapshot compatibility. Confirm acceptable
    baseline update policy and tests.
11. **Lifecycle semantics for dead Bound slots and slot reuse:** Current slot
    records persist until clear/rebind/restore; determine whether dead-slot state
    handling needs explicit change or existing behavior is accepted, and define
    required initialization timing on all creation/rebind paths.
12. **Exploration/behavioral acceptance criteria:** What counts as continued
    exploration after Food disappears, direction change after blocked/successful
    movement, non-stationary behavior, and deterministic diversity? Need concrete
    future acceptance scenarios/owner expectations before selecting a mechanism.
13. **Move+Eat/priority and ActionCommand:** Simultaneous Move + Eat and
    ActionCommand/decoder changes are not approved; confirm whether future design
    remains strictly within current ActionCommand semantics or requires separate
    architecture checkpoint.
14. **Airborne/locomotion policy (from C.1 ADR-06):** Whether horizontal
    movement during actual falling is permitted remains open among the C.1
    alternatives (locomotion every tick then Gravity; suppress locomotion only
    on actual fall; explicit airborne policy), with tick-order, energy/fatigue,
    collision, deterministic replay, and diagnostics consequences. This phase
    does not change Gravity/airborne policy.
15. **Viewer/diagnostics scope:** Any future display of recurrent state/feedback
    must not become a persistent state dependency; determine whether diagnostics
    or Viewer changes are needed in a later implementation phase. No Desktop/
    Viewer changes are authorized here.
16. **Embedded budget:** Confirm fixed RAM/flash/CPU budget and target-specific
    validation expectations before implementing additional hidden topology or
    state. Capacities are not increased automatically.

---

## 13. Recommendations for C.2.2 and C.2.3

These are process/analysis **recommendations only**, not approved architecture
decisions.

### 13.1 Recommendation for C.2.2 (architecture decision/model evaluation)

1. Keep C.2.2 as a design-only checkpoint until the owner resolves the open
   questions in Section 12.2, especially initialization origin, feedback
   contract, factory/snapshot compatibility, activation policy, and acceptance
   scenarios.
2. Explicitly document and verify the zero-state invariant and candidate Q8.8
   dynamics on targeted examples before any topology/weights are proposed:
   zero state/zero inputs/zero bias, nonzero initial state, persistent loop,
   quantization dead zones/fixed points, saturation, and output decoder
   behavior. Do not accept qualitative real-valued "feedback will persist" or
   "weight less than one decays" claims without integer reachability analysis.
3. Evaluate mechanisms separately rather than conflating them: initial
   activation (A-D) answers the start-up problem; recurrent feedback/oscillator
   topology answers persistence; tonic/bias drive answers start-up and can mask
   input; execution feedback answers closed-loop adaptation. A recommended
   architecture may need an explicit answer for each behavior, but no mechanism
   or winner is selected by C.2.1.
4. Define the exact neural-state lifecycle contract before implementation:
   what happens on new organism bind, reset, organism death/removal, slot reuse/
   generation change, snapshot save/restore, and replay. Decide whether existing
   Bound-slot death behavior remains as-is and ensure restore never reruns a
   creation initializer over saved state.
5. Define an execution-feedback contract only to the extent needed for C.2.2
   architecture comparison: outcome source, evaluation/tick timing, deterministic
   persistence or derivability, snapshot/restore behavior, and explicit
   statement that Core still validates/executes/rejects commands and never
   selects an alternative direction or initiates exploration. No feedback channel
   or persistent field should be approved implicitly.
6. Decide snapshot/factory compatibility policy with input from the verified v3
   constraints: existing active Hidden/Output `output_q8_8` can carry pure
   output state within current schema/factory identities; any new persistent
   field or factory identity/schema change likely requires Snapshot v4 or an
   owner-approved compatibility extension and corresponding state-hash update.
   Preserve old saved network restore semantics unless explicitly changed.
7. Produce an owner decision record for final topology/weights/activation,
   initialization/drive policy, deterministic per-organism diversity policy (if
   any), and acceptance scenarios. Recommendations in C.2.2 must remain labeled
   recommendations until approved.

### 13.2 Recommendation for C.2.3 (test-first implementation after authorization)

1. Do not start C.2.3 or implementation until C.2.2 decisions and owner approval
   are complete. Then codify the deterministic test matrix in Section 11 into
   tests before or alongside any approved implementation, using explicit Q8.8
   oracles and verifying neural state, Neural Intent, Core Command, execution
   outcome, world state, hashes, snapshot bytes, and lifecycle transitions.
2. Preserve fixed capacities, integer-only deterministic allocation-free Core
   hot path, no floating point/RNG/wall clock, and no Desktop-only state
   dependencies. Validate embedded cost and static sizes before accepting any
   additional fields/topology/capacity; no capacity increase is automatic.
3. Keep all existing backward-compatibility tests explicit: old zero-synapse
   schema-3 snapshot restore without migration, schema 1/2/3 behavior, Factory
   ID0/ID1 policies as approved, Gravity/tick order unchanged, and Viewer/
   diagnostics changes isolated from deterministic state. Only update known
   vectors/expected snapshots under explicit owner-approved baseline policy.
4. After implementation, verify deterministic replay and save/restore
   continuation across multiple ticks and organisms, including zero-input,
   quantization/saturation, blocked/success feedback, slot reuse, death/reset,
   and inactive-slot canonical checks. Do not use transient diagnostics as
   replacement for persistent-state tests.

---

## 14. Explicit Non-Decisions Requiring Owner Approval

This C.2.1 document **does not** make any of the following decisions, and none
is implemented or approved by this research:

1. **No final recurrent topology selected.** Self-recurrent neurons,
   reciprocal loops, cycles, recurrent Hidden layers, Output-to-Hidden feedback,
   Input-to-Hidden plus recurrent Hidden, and all combinations remain
   unselected.
2. **No final neural weights or biases selected.** No Factory ID0/ID1
   weight/topology/bias changes are made or approved. No initial state values or
   initializer algorithm are selected.
3. **No activation function selected or changed.** Only existing Identity/Relu
   facts are verified; no custom decay/state-dependent activation is approved.
4. **No new sensor or feedback channel approved.** No new input channel,
   repurposing of input 39, or execution-feedback schema is approved. No final
   execution feedback channels are selected.
5. **No new persistent field approved.** Reuse of existing `output_q8_8` fields
   is analyzed only as a possibility; any trace/phase/feedback/drive field or
   other persistent state beyond existing records is unapproved.
6. **No Snapshot v4 approved and no state hash change.** Snapshot v3 layout,
   factory kinds 0/1, fixed capacities/kinds, `state_hash_v3`, and existing
   state hash behavior remain unchanged in this phase. Any required format field
   or version change is a separate owner architecture checkpoint.
7. **No ActionCommand/decoder change approved.** Current Move/Eat output
   channels and strict unique-positive decode semantics remain unchanged; Move +
   Eat simultaneous execution is not approved; no Core-selected direction or
   Wander fallback is approved.
8. **No Gravity/airborne/locomotion policy change approved.** Gravity remains
   independent, tick order unchanged, `supported=0` not proof of free fall, and
   horizontal movement during actual falling remains open among C.1 alternatives
   for a later owner decision.
9. **No hidden Core AI/Desktop-only behavior approved.** Persistent state must
   not be carried by transient diagnostics or Desktop-only objects; Core must
   not secretly choose exploration directions.
10. **No implementation stage started.** C.2.2, C.2.3, code changes, tests,
    builds, evidence, and production behavior changes are not started by this
    document.

Recommendations in Section 13 are explicitly non-binding suggestions for future
owner-reviewed architecture work, not approved decisions.

---

## Appendix A — Source Reference Index (Verified Files)

- `core/include/neuralworld/neural_network.h`: capacities, schemas, weight/bias/
  output limits, `Neuron`, `Synapse`, `Network` API/private state.
- `core/include/neuralworld/neural_factory.h`: `NetworkBuildContext`,
  `NetworkFactory`, default factory declarations.
- `core/src/neural_network.cpp`: `valid_kind`, `valid_activation`,
  `valid_channel`, `q8_mul`, `q8_add_sat`, `clamp_accum`, `activate`,
  `add_neuron`, `remove_neuron`, `reset_state`, `evaluate`, `clear`, `validate`.
- `core/src/neural_factory.cpp`: schema-3 ID0 construction
  (`build_default_network_for_schema`, `add_default_schema3_synapses`,
  `build_default_network`) and schema-2 ID1
  (`build_default_network_schema2`).
- `core/src/neural_io.cpp`: `encode_sensors` schema-3 input channels including
  one-hot `last_intent` and reserved input 39; `decode_action` unique-positive
  semantics.
- `core/src/sensors.cpp`: `gather_sensors` sensing, `supported`, directional
  state and sensor fields.
- `core/src/neural_controller.cpp` and
  `core/include/neuralworld/neural_controller.h`: slot binding/rebinding,
  `reset`, `configure`, `evaluate`, recurrent state reuse expectations,
  `state_hash`, `state_hash_v3`, `state_hash_impl`.
- `core/src/simulation_session.cpp` and
  `core/include/neuralworld/simulation_session.h`: `create`, `reset`,
  `clear_state`, session hashing, session lifecycle.
- `core/src/snapshot.cpp`: Snapshot v3 fixed sizes, controller write/parse,
  `empty_neuron_is_canonical`, `empty_synapse_is_canonical`,
  `validate_controller_state_v3`, factory kind acceptance, hash verification,
  session staging/swap restore.
- `tests/test_neural_controller.cpp`: verified recurrent reuse, generation change
  reset, determinism, reset generation history, hash sensitivity including
  `output_q8_8`.
- `tests/test_snapshot_v3_controller.cpp`, `tests/test_snapshot_v3_hash.cpp`,
  `tests/test_snapshot_v3_behavioral.cpp`: snapshot v3 hidden-containing
  fixtures, hash sensitivity/roundtrip, continuation, old zero-synapse schema-3
  restore.
- `core/src/simulation.cpp` and `core/include/neuralworld/simulation.h`: tick
  order, action/gravity diagnostics separation, persistent simulation state
  boundaries (F2 verified context).
- Prior design context (read-only references, not modified here):
  `docs/analysis/stage06_3_c_neural_locomotion_design/NEURAL_LOCOMOTION_DESIGN.md`,
  `docs/analysis/stage06_3_c1_owner_decisions/ARCHITECTURE_DECISIONS.md`.

## Appendix B — Verification Boundary for This Document

This research used read-only source/test inspection and verified repository
state only. No tests or builds were run in this phase; no production, header,
test, Desktop/Viewer, CMake, evidence, factory, weight, topology, sensor,
schema, ActionCommand, tick order, Gravity, Snapshot, or hash files were
modified. The only created file is this document. No persistent-state mechanism
or architecture decision is approved by its conclusions.
