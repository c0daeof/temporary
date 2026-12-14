# Stage 05-B / Phase 1.2.4.5
# CONTROLLER Layout & `state_hash_v3` Decision Proposal

Status: **AUDIT / PROPOSAL ONLY — awaiting owner decisions.**
Phase 1.2.4.5 implementation has **not** started. No production code, tests,
layouts, constants, evidence or hash implementation were changed by this task.

---

## 1. Baseline

- Branch: `main`
- HEAD: `227927de51aed733c321db2489b7c497c473273f`
- Working tree already contained the Phase 1.2.4.2–1.2.4.4-T changes
  (modified and untracked files). They were preserved untouched.
- Only this report and its directory were created:
  `docs/analysis/stage05_b_1_2_4_5/CONTROLLER_AND_HASH_DECISION_PROPOSAL.md`.

## 2. Sources inspected

- `core/include/neuralworld/controller.h`, `neural_controller.h`,
  `neural_network.h`, `neural_factory.h`
- `core/src/neural_controller.cpp`, `neural_network.cpp`,
  `neural_factory.cpp`
- `core/src/snapshot.cpp` (v2 controller writer/parser, v3 constants,
  controller accessors, v3 restore pipeline up to 1.2.4.4)
- `core/src/simulation.cpp` (`state_hash`, `state_hash_v3`, interaction/Eat)
- `core/src/simulation_session.cpp`, `core/include/neuralworld/simulation_session.h`
- `core/src/world.cpp` (`World::state_hash`)
- `core/include/neuralworld/hash.h`
- `tests/snapshot_v2_layout.h`, `tests/neural_controller_test_access.h`,
  `tests/neural_network_test_access.h`, `tests/simulation_test_access.h`,
  existing controller/network/snapshot tests
- `docs/stages/STAGE_05_DESIGN.md` §2.3, §8.3.5, §8.5, §8.6, §23.4
- `docs/analysis/stage05_b_1_2_4_2/...IMPLEMENTATION_PLAN.md`

---

## 3. CONTROLLER runtime audit

### 3.1 Types

- `NeuralController` owns `NetworkFactory factory_` and
  `std::array<NetworkSlot, kMaxOrganisms=32> slots_`.
- `NetworkSlot { Network network; OrganismId organism; SlotState state; }`,
  `SlotState { Empty=0, Bound=1, Failed=2 }`.
- `Network` owns `std::array<Neuron, 128>`, `std::array<Synapse, 192>`,
  `u16 active_neurons_`, `u16 active_synapses_`, `u64 topology_revision_`,
  `u32 input_schema_version_`, `u32 output_schema_version_`.
- `Neuron { NeuronId{id.slot u16, id.generation u16}, bias i16, output i16,
  kind u8, activation u8, channel u8, flags u8 }` = 12 B serialized.
- `Synapse { SynapseId{slot u16, generation u16}, NeuronId from, NeuronId to,
  weight i16, flags u8, reserved u8 }` = 16 B serialized.
- Constants: `kMaxNeuronsPerNetwork=128`, `kMaxSynapsesPerNetwork=192`,
  `kInvalidNetworkSlot=0xFFFF`, `kMaxGeneration=0xFFFF`,
  `kMaxWeightQ8_8=kMaxBiasQ8_8=1024`.
- Schema channels: 1→40/9, 2→64/14, 3→80/14. Default schema 3 network =
  80 input + 14 output = **94 neurons**; 34 spare neuron slots; 0 synapses.

### 3.2 Lifecycle and canonical representations

- `Network::clear()` zeroes payloads and counters, sets schema (1,1), but
  **preserves** `neuron.id.generation` and `synapse.id.generation`
  (generation history; prevents stale-ID reuse).
- `NeuralController::reset()` calls `clear()` on every network, sets
  `organism={0,0}`, `state=Empty`.
- `decide()` for an unbound/stale organism: clears the network, sets
  `organism=self.id`, `state=Failed`, builds via `factory_.build`, validates
  and `supported_runtime_network` (schema 2 or 3), then `state=Bound`.
  On failure it leaves a cleared `Failed` slot.
- `Bound` slots use schema (2,2) or (3,3) at runtime; `Empty`/`Failed` use
  (1,1). `NeuralController::network(organism)` only returns a network for a
  `Bound` slot with the exact organism id.
- Factory is **not** stored in a network slot or in the CONTROLLER payload; it
  is session/header state (`factory_kind`, `factory_seed`).

### 3.3 Validation

- `Network::validate()` accepts schema pairs (1,1)/(2,2)/(3,3); checks
  counts ≤ capacity, every active neuron id matches its array slot and has
  generation≠0, flags=0, bias∈[−1024,1024], kind∈{0,1,2}, activation∈{0,1},
  channel valid for kind/schema, no duplicate input/output channels, active
  count matches; every active synapse id matches its slot and generation≠0,
  `reserved=0`, flags only bit0, weight∈[−1024,1024], from/to resolve to
  active neurons, `to` is not Input, no duplicate (from,to), count matches.
- `output_q8_8` is runtime evaluation state; `validate()` does **not** bound
  it. It is serialized verbatim.
- `empty_neuron_is_canonical`: `id.slot=0xFFFF`, bias/output 0,
  `kind=Hidden(1)`, `activation=Identity(0)`, channel 0, flags 0;
  `id.generation` may be nonzero.
- `empty_synapse_is_canonical`: `id.slot=0xFFFF`, from/to `{0xFFFF,0}`,
  weight 0, flags 0, reserved 0; `id.generation` may be nonzero.
  (The design phrase “kind/activation zero or Hidden/Identity” is imprecise:
  the actual canonical is Hidden+Identity, not zero.)

---

## 4. Proposed CONTROLLER binary layout (frozen size 148384)

Section ID `0x4F43`; payload `32 × 4637 = 148384` bytes.

### 4.1 Slot header (base `slot*4637`, 29 B)

| Offset | Size | Field | Type |
|---:|---:|---|---|
| 0 | 1 | `state` | u8 (0 Empty, 1 Bound, 2 Failed) |
| 1 | 4 | `organism.slot` | u32 |
| 5 | 4 | `organism.generation` | u32 |
| 9 | 2 | `active_neurons` | u16 |
| 11 | 2 | `active_synapses` | u16 |
| 13 | 8 | `topology_revision` | u64 |
| 21 | 4 | `input_schema_version` | u32 |
| 25 | 4 | `output_schema_version` | u32 |
| 29 | 1536 | `neurons[128]` | 128 × 12 B |
| 1565 | 3072 | `synapses[192]` | 192 × 16 B |
| 4637 | — | end | |

### 4.2 Neuron record (12 B, base `slot*4637 + 29 + n*12`)

| + | Size | Field | Type |
|---:|---:|---|---|
| 0 | 2 | `id.slot` | u16 |
| 2 | 2 | `id.generation` | u16 |
| 4 | 2 | `bias_q8_8` | i16 |
| 6 | 2 | `output_q8_8` | i16 |
| 8 | 1 | `kind` | u8 (0 Input, 1 Hidden, 2 Output) |
| 9 | 1 | `activation` | u8 (0 Identity, 1 Relu; 2/3 rejected) |
| 10 | 1 | `channel` | u8 |
| 11 | 1 | `flags` | u8 = 0 |

### 4.3 Synapse record (16 B, base `slot*4637 + 1565 + s*16`)

| + | Size | Field | Type |
|---:|---:|---|---|
| 0 | 2 | `id.slot` | u16 |
| 2 | 2 | `id.generation` | u16 |
| 4 | 2 | `from.slot` | u16 |
| 6 | 2 | `from.generation` | u16 |
| 8 | 2 | `to.slot` | u16 |
| 10 | 2 | `to.generation` | u16 |
| 12 | 2 | `weight_q8_8` | i16 |
| 14 | 1 | `flags` | u8 (only bit0 enabled) |
| 15 | 1 | `reserved` | u8 = 0 |

All integers little-endian; explicit field-by-field writes/reads; no
`sizeof(struct)`, no padding, no `memcpy` serialization.

### 4.4 Schema and factory

- Per-slot `input_schema_version`/`output_schema_version`:
  `Empty`/`Failed` → (1,1).
  `Bound` → (2,2) or (3,3) per runtime (`supported_runtime_network`).
  **(Design §8.3.5 says Bound (3,3); see §7 conflict.)**
- The factory (`build` identity + seed) is **not** in the CONTROLLER payload.
  It is header-owned at `factory_kind` (offset 48) and `factory_seed` (52).
  Restore must configure the controller factory from the header.

### 4.5 Canonical slot rules

- **Empty**: `state=0`, `organism={0,0}`, `active_neurons=0`,
  `active_synapses=0`, `topology_revision=0`, schema (1,1); all 128 neurons
  and 192 synapses canonical-empty (generation history allowed).
- **Failed**: `state=2`, `organism.slot==slot`, `organism.generation>=1`,
  counts/revision 0, schema (1,1); canonical arrays.
- **Bound**: `state=1`, `organism.slot==slot`, `organism.generation>=1`,
  schema pair, `Network::validate()` passes, unused arrays canonical.
  `topology_revision` is preserved verbatim (any u64).

### 4.6 Validation rules (proposed, matching runtime)

- `state <= 2`; otherwise `InvalidBinding`.
- Empty: organism `{0,0}`; Failed/Bound: `organism.slot==slot`,
  `generation>=1`.
- Empty/Failed: counts=0, revision=0, schema (1,1).
- Bound: schema (2,2) or (3,3) (owner decision), `network.validate()` ok.
- Active neuron: slot==index, generation≠0, bias ∈ [−1024,1024],
  kind/activation/channel/flags as above.
- Active synapse: slot==index, generation≠0, from/to resolve, to not Input,
  weight ∈ [−1024,1024], flags bit0-only, reserved 0, no duplicate (from,to).
- Unused neuron/synapse canonical-empty (with generation history allowed).
- Cross-section: **internal** binding `organism.slot==slot` only; the frozen
  design explicitly allows stale controller organism bindings and does not
  cross-check Active organisms (see §7 conflict with this task's wording).

### 4.7 Arithmetic proof

```
slot header          = 1 + 4 + 4 + 2 + 2 + 8 + 4 + 4 = 29
neurons              = 128 * 12 = 1536
synapses             = 192 * 16 = 3072
slot size            = 29 + 1536 + 3072 = 4637
section size         = 32 * 4637 = 148384
```

| Check | Value |
|---|---:|
| `29 + 128*12 + 192*16` | 4637 |
| `32 * 4637` | 148384 |
| v2 historical `29 + 96*12 + 192*16` | 4253 |
| v2 `32 * 4253` | 136096 |
| delta | 12288 |

The frozen 148384 reconciles exactly with the actual structures. No padding or
size change is required.

---

## 5. Transactional restore design

Existing 1.2.4.4 pipeline (test-only):
`WORLD → ITEMS → WORLD/ITEMS cross → PLANTS (deferred) → SIMULATION →
ownership → Plant/tuning validation → overlay rebuild → move staging into out`.

Proposed 1.2.4.5 full restore (still no public API required by this proposal):

1. **Container validation** (already in 1.2.4.1): header, directory, section
   order/IDs/sizes, flags/reserved, header CRC, per-section CRC, footer
   magic/CRC, total size.
2. **Required sections**: WORLD, ITEMS, PLANTS, SIMULATION, CONTROLLER.
   FUNGI optional policy is an owner decision (see §7).
3. **WORLD parse** into staging World.
4. **ITEMS parse** into staging World.
5. **WORLD/ITEMS cross-validation**.
6. **PLANTS structural parse** (deferred tuning validation).
7. **SIMULATION parse**: tick, seed, Physiology/Flora/Environment tuning,
   organisms, inventory, Uniform counters.
8. **CONTROLLER parse**: per-slot state/organism/counts/revision/schemas,
   128 neurons, 192 synapses; validate canonical slots and `Network::validate()`.
9. **Cross-section ownership**: Body↔Organism, Item↔Inventory (existing
   `validate_ownership_v3`). Controller organism binding remains internal per
   frozen design.
10. **Final Plant validation** against restored Flora tuning.
11. **Overlay rebuild** from validated Plant Registry.
12. **Header cross-checks**: `tick_count == header.tick_count`,
    `seed == header.config_seed`, controller `factory.seed == header.factory_seed`,
    `simulation_hash == header.simulation_hash`,
    `controller_hash == header.controller_hash`,
    `state_hash == header.state_hash`, `factory_kind` and log level ranges,
    header schema versions = 3.
13. **Atomic commit**.

### 5.1 Staging / commit guarantee

- Stage into a local `SimulationSession` (or equivalent staging holding
  Simulation + NeuralController + Config + tuning).
- `SimulationSession` is **non-copyable and non-movable**; it cannot be
  `std::move`-committed.
- The proven commit is `SnapshotAccess::swap_sessions(target, staging)`
  (friend, `noexcept`, already used by `snapshot_restore_v2`).
- Before commit, the target is never touched. Any parse/validation/CRC/hash
  error returns with the target byte/state-equivalent.
- `Simulation`, `World`, and `NeuralController` are individually movable, but
  committing them one-by-one would not be atomic; stage everything and swap
  once.
- Session `tuning_` duplicates `Simulation::tuning_`; restore must set both
  consistently (v2 already syncs `session_tuning = simulation_tuning`).
- Derived `Environment` is computed on demand from seed/tick/tuning; it is
  **not** stored, so no commit step is needed. Overlay is stored and is rebuilt
  in staging before commit.
- Staging allocation is cold-path/PC-only (owner decision C4); no allocation is
  added to `Simulation::tick` or MCU paths. No filesystem/Desktop dependency.

---

## 6. `state_hash_v3` audit and proposed contract

### 6.1 Existing implementations

**(a) `World::state_hash()`** (frozen explicit FNV-1a 64, LE):
`u32 width, height, cave.x, cave.y, cave.width, cave.height; cells row-major
(each u8); body slots 0..63 [u8 state, u32 generation, Active: u32 x,y,w,h];
if item registry not pristine: bytes 'I','T','E','M' then item slots 0..255
[u8 state, u32 generation, Active: u32 x, y, u8 carried, u8 category,
u8 kind, u32 quantity, unit_mass, unit_nutrition, freshness, decay_per_tick]]`.

**(b) `Simulation::state_hash()`** (public, v2-compatible):
`u64 World::state_hash; u64 tick_count; 21 × u32 physiology tuning (signed
two's-complement cast); organism slots 0..31 [u8 state, u32 generation,
Active: u32 id.slot, id.generation, body.slot, body.generation, energy,
max_energy, health, max_health, fatigue, max_fatigue, u64 age_ticks, u8 alive,
u8 intent, 4 × (u32 inventory slot, u32 generation)]`.
It excludes uniform counter, seed, flora/environment tuning, plants, overlay,
controller.

**(c) `Simulation::state_hash_v3()`** (private scaffold; call sites only tests
via `SimulationTestAccess::state_hash_v3`): starts from `Simulation::state_hash`
then appends:
`for slot 0..31 if Active: u32 uniform_attempt_counter;`
`overlay cells row-major: u16 ref;`
`u64 seed;`
FloraTuning: `i32 bite, i32 viability, u16 germination, u8 species_count,
u8 reserved, for species 0..1 [i32 max_biomass, i32 max_segment_tissue,
i32 growth_rate, i32 regen_rate, i32 nutrition, u32 flags]` (signed casts to
u32);
EnvironmentTuning: `u32 day_cycle, i32 temp_base, i32 temp_amp,
i32 humidity_base, i32 humidity_amp, u32 precip_period,
u16 precip_intensity, u16 reserved` (signed casts);
Plant slots 0..31: `u8 state, u32 generation; Active: u8 species, u8 flags,
u32 age_ticks, i32 biomass, i32 max_biomass, u8 segment_count, per segment
[u32 cell_index, u8 kind, u8 flags, u16 tissue]`.
It excludes controller.

**(d) `NeuralController::state_hash()`**:
`FNV-1a64; bytes 'N','C','T','R'; u16 schema_version=3; u8 factory_kind
(0 for build_default_network or build_default_network_schema2, 1 otherwise);
u64 factory.seed; for slot 0..31 [u8 slot_index, u8 state, u32 organism.slot,
u32 organism.generation, u16 active_neurons, u16 active_synapses,
u64 topology_revision, u32 input_schema, u32 output_schema, 128 neurons each
[u16 id.slot, u16 id.generation, i16 bias, i16 output, u8 kind, u8 activation,
u8 channel, u8 flags], 192 synapses each [u16 id.slot, u16 id.generation,
u16 from.slot, u16 from.generation, u16 to.slot, u16 to.generation,
i16 weight, u8 flags, u8 reserved]]`.
Includes all capacity slots and generation history. Excludes World/plants.

**(e) `SimulationSession::state_hash()`**:
`FNV-1a64; u16 schema_version=1; u8 initialized; u64 config.seed;
bytes 'S','I','M','U'; u64 simulation_hash (=Simulation::state_hash v2);
bytes 'N','E','U','R'; u64 controller_hash`.

### 6.2 Proposed final contract (for owner approval)

**Simulation sub-hash** — freeze the current scaffold exactly:
`simulation_state_hash_v3 = FNV1a64 continuation:
u64 Simulation::state_hash() [frozen v2 composition above],
Active organism counters (u32),
overlay leaves (u16, row-major),
u64 seed,
FloraTuning and EnvironmentTuning fields as in §6.1(c),
Plant slots as in §6.1(c).`

**Controller sub-hash** — freeze `NeuralController::state_hash()` exactly as
§6.1(d) (domain NCTR, schema version 3, factory kind/seed, 32 slots, 128
neurons, 192 synapses).

**Session `state_hash` (header offset 92)** — propose:
`FNV1a64; u16 3 (new session hash schema version); u8 initialized;
u64 config.seed; bytes 'S','I','M','U'; u64 simulation_state_hash_v3;
bytes 'N','E','U','R'; u64 controller_state_hash_v3.`

**Header fields**: `simulation_hash` = simulation sub-hash,
`controller_hash` = controller sub-hash, `state_hash` = combined session hash.
All values little-endian u64 in the NWS3 header.

### 6.3 Included / excluded

Included: World (dims/cave/cells/body slots/items), tick, seeds
(config + simulation + factory), Physiology/Flora/Environment tuning,
organism slots (state/generation/payload/inventory), Active Uniform counters,
Plant slots (state/generation/payload), overlay (row-major), controller
factory kind/seed, controller slots (state/organism/counts/revision/schemas),
all 128 neurons and 192 synapses (generation history).

Excluded: derived Environment output, plant stage/edible, sensors/Viewer stats,
Desktop state, allocation addresses, padding, host endianness. Free/Retired
Uniform counters are canonical 0 and are not mixed. Log level is header-only
and not hashed.

### 6.4 Encoding / mixing

- FNV-1a 64: offset basis `14695981039346656037`, prime `1099511628211`,
  per-byte XOR then unsigned multiply (wrap mod 2^64).
- Integers little-endian byte order; signed values cast to unsigned
  two's-complement before mixing.
- Domain tags are ASCII bytes, not u32.
- Deterministic and independent of padding/addresses/host endianness.

### 6.5 Conflicts / open hash issues

1. **Factory identity ambiguity:** `NeuralController::state_hash()` maps both
   `build_default_network` (schema 3) and `build_default_network_schema2`
   (schema 2) to `factory_kind=0`. Two states that differ only in the factory
   would hash identically, yet future network creation differs for unbound
   organisms. The v3 header has only `factory_kind`. Owner must choose:
   (a) distinguish factories (e.g., 0=schema3, 1=schema2) and update the
   controller hash contract, or (b) forbid mixed/historical factories in v3.
2. **Session hash schema version:** the current session hash uses version 1
   and the v2 sub-hash. The proposal uses version 3 and the v3 sub-hashes.
3. **Overlay inclusion:** the design says include (rebuilt before hashing).
   A pure persistent-state hash would exclude it (derived). Recommend include
   per design.
4. **V2 prefix reuse:** the proposed simulation sub-hash reuses the frozen v2
   `Simulation::state_hash()` as a prefix. This is deterministic and minimal
   risk; a fully independent v3 field list is an alternative but is a larger
   change.

---

## 7. Conflicts and owner decisions required

1. **Bound schema**: design §8.3.5 says Bound schema (3,3); the runtime
   (`supported_runtime_network`) accepts (2,2) and (3,3), and the required test
   matrix asks for schema 1/2/3 round trip. Proposed: Empty/Failed (1,1);
   Bound (2,2) or (3,3). **Owner must confirm** whether Bound schema 2 is
   serializable in v3.
2. **Controller cross-section ownership**: the frozen design explicitly allows
   **stale** controller organism bindings with **no** cross-check against
   Active organisms. The task text asks for “cross-section ownership checks
   against SIMULATION organisms.” Proposed: follow the frozen design (internal
   `organism.slot == slot`, generation≥1 only). **Owner must confirm** or amend
   the design.
3. **Factory kind mapping** (hash + header): see §6.5(1). **Owner decision.**
4. **FUNGI presence** in a 6-section file during 1.2.4.5: out of scope. Reject
   until 05-D, or accept-and-ignore? **Owner decision.**
5. **Overlay in `state_hash_v3`**: include (design) or exclude (pure persistent
   state)? **Owner decision.**
6. **Final hash composition**: freeze the current scaffold (recommended) or
   define a fully independent v3 simulation hash. **Owner decision.**
7. **Imprecise design wording**: design says unused neuron
   “kind/activation zero or Hidden/Identity”; the actual canonical is
   Hidden+Identity. Proposed: follow the source (Hidden+Identity). Confirm.

No frozen size conflict was found: 148384 reconciles exactly.

---

## 8. Proposed test matrix

### Phase 1.2.4.5 (CONTROLLER + full restore + hash cross-checks)

CONTROLLER section:
- Empty controller round trip (all 32 Empty canonical slots).
- Failed slot round trip (canonical arrays, stale binding allowed).
- Bound schema 3 round trip (default 94-neuron network).
- Bound schema 2 round trip (historical factory) — if owner approves.
- Bound schema 1 rejection (not a runtime-supported bound network).
- Maximum neurons (128) and synapses (192) round trip.
- Free/canonical unused neuron and synapse slots with generation history.
- Invalid state, organism binding, generation.
- Invalid counts, neuron ids/indices, synapse ids/endpoints.
- Invalid bias/weight/kind/activation/channel/flags/reserved.
- Duplicate input/output channel, duplicate connection, input-with-incoming.
- Noncanonical unused neuron/synapse payload.
- Corrupted CONTROLLER payload (section CRC) and header CRC.
- Truncated CONTROLLER, null source, EOS, source I/O error mappings.
- Writer preflight produces zero sink bytes/calls; sink failure → IoError.
- Deterministic repeated writes; round-trip field-by-field equality.

Full restore / transaction:
- Valid WORLD+ITEMS+PLANTS+SIMULATION+CONTROLLER round trip (schemas 2/3).
- Header tick/seed/factory-seed/schema/hash cross-checks.
- Mismatched `simulation_hash`, `controller_hash`, `state_hash` rejected.
- Invalid controller ownership/binding after all payloads parse.
- Invalid Plant/tuning, invalid organism/inventory ownership, invalid Free
  Uniform counter.
- Missing/duplicate/unknown sections and optional FUNGI policy.
- Target unchanged on every failure (exact field reserialization, not only
  hash).
- `state_hash_v3` equal across equivalent restored states.
- Hash changes for each included domain (world cell, body/item, organism
  field/counter, plant field, overlay, seed, tick, tuning, controller slot,
  neuron, synapse, factory).
- Hash stable when only derived Environment is recomputed; overlay rebuilt
  deterministically before hashing.
- Free/Retired counters do not affect the hash (canonical 0).

### Phase 1.2.4.6 (deferred)

- Windows runtime Save/Load equivalence and no-consumer baselines.
- Cross-platform (GCC/Clang/MinGW) hash equality vectors.
- Long-run restored-vs-continuous multi-tick equivalence.
- FUNGI integration (05-D) if approved.
- Evidence synthesis and owner-facing acceptance report.

---

## 9. Confirmation

- No production source/header, Snapshot layout/constant, test, CMake, or
  evidence file was modified.
- The current `state_hash_v3`, `NeuralController::state_hash`,
  `SimulationSession::state_hash`, and `World::state_hash` implementations are
  unchanged.
- Only this proposal file (and its directory) was created.
- Phase 1.2.4.5 implementation has not started. Awaiting owner decisions.
