# Phase 1.2.4.6 — Snapshot v3 Final Audit

Audit-only result: **no production defect, frozen-layout mismatch, restore
atomicity problem or hash-contract mismatch found.** No production source,
public header, test or binary-layout file was modified in this phase.

## 1. Container

Verified in `core/src/snapshot.cpp` and `tests/test_snapshot_v3.cpp`:

| Item | Value |
|---|---|
| Magic | `0x3353574E` (NWS3) |
| Format version | 3 |
| Header size | 128 bytes |
| Directory entry size | 28 bytes |
| Footer size | 8 bytes (`0x3346574E` + full CRC) |
| Required section IDs | WORLD `0x4F57`, ITEMS `0x5449`, PLANTS `0x4C50`, SIMULATION `0x4953`, CONTROLLER `0x4F43` |
| Optional known section | FUNGI `0x5546` (size 4612, structurally validated, rejected by full restore) |
| CRC | CRC32/ISO-HDLC: header `[0,124)`, each section payload, full file `[0, footer_offset)` |
| Header validation | flags/reserved zero, directory offset/size, schema versions 3/3, log level 0..4, factory kind 0/1 (else `UnsupportedFactory`), dims/cell count, total size, source size |

Directory validation enforces required IDs/order, flags=0, reserved=0, contiguous
offsets, exact section sizes and footer alignment. Unknown IDs are rejected.
Six-section layout (FUNGI) passes container validation but `restore_full_v3`
rejects `section_count != 5` with `SchemaMismatch` (owner decision).

## 2. Sections

| Section | Section size | Layout evidence |
|---|---:|---|
| WORLD | `1364 + C` | `evidence/stage-05-b/phase-1.2.4.2/BINARY_LAYOUT_AUDIT.md` |
| ITEMS | `9732` | same |
| PLANTS | `2692` | `evidence/stage-05-b/phase-1.2.4.3/PLANTS_BINARY_LAYOUT_AUDIT.md` |
| SIMULATION | `3104` (organism slot 91, counter +87) | `evidence/stage-05-b/phase-1.2.4.4/SIMULATION_BINARY_LAYOUT_AUDIT.md` |
| CONTROLLER | `148384` (32 × 4637; 128×12 neurons, 192×16 synapses) | `evidence/stage-05-b/phase-1.2.4.5/CONTROLLER_LAYOUT.md` |

Compile-time assertions in `core/src/snapshot.cpp` cover WORLD, ITEMS,
SIMULATION, CONTROLLER slot/section sizes and capacities. Section writers and
parsers serialize field-by-field little-endian; no `sizeof(struct)`/`memcpy`/
raw-memory serialization was found.

## 3. Restore

`restore_full_v3` (internal, declared only in
`tests/snapshot_v3_controller_layout.h`) performs:

container validation → reject FUNGI → WORLD → ITEMS → WORLD/ITEMS cross-check →
PLANTS structural → SIMULATION (seed/tick/tuning/organisms) → CONTROLLER →
controller validation → Body/Organism and Item/Inventory ownership → Plant/tuning
validation → overlay rebuild → header/config/factory/hash/seed/tick checks →
`SnapshotAccess::swap_sessions`.

Atomicity: parsing targets a `std::unique_ptr<SimulationSession>` staging
session; commit is the existing `noexcept` `swap_sessions`. No throwing
member-wise commit. Tests verify target unchanged (session hash + deterministic
full-container reserialization) after corrupted payload/CRC, header CRC, EOS,
short source, I/O error, null source, FUNGI, invalid cross-section reference and
factory/hash mismatch.

## 4. `state_hash_v3`

Verified against the approved contract
(`evidence/stage-05-b/phase-1.2.4.5/STATE_HASH_V3.md`):

- Combined session hash: FNV-1a64, `u16 3`, initialized, config seed,
  `SIMU` + simulation sub-hash, `NEUR` + controller sub-hash.
- Simulation sub-hash extends `Simulation::state_hash()` with Active Uniform
  counters (slot order), seed, FloraTuning, EnvironmentTuning, Plant slots;
  derived overlay excluded.
- Controller sub-hash: `NCTR`, version 3, factory kind 0/1/0xFF, factory seed,
  all 32 slots, all 128 neurons, all 192 synapses (generation history included).
- Known vectors in `snapshot_v3_hash_known_vectors`:
  empty 16×16 seed 7: sim `17509710344365467020`, ctrl `14499015686607328917`,
  session `18314214409634354620`; bound action network: ctrl
  `5722310749754782394`, session `4844478632590025774`.
- Public `Simulation::state_hash()`, `SimulationSession::state_hash()` and
  `NeuralController::state_hash()` semantics unchanged.

## 5. Frozen-layout compliance

- WORLD/ITEMS/PLANTS/SIMULATION layouts and section IDs/sizes unchanged.
- CONTROLLER matches the frozen proposal exactly.
- Header `factory_kind` accepts 0/1 per owner decision; layout unchanged.
- Overlay and Environment remain derived/not serialized; overlay rebuild before
  commit.
- FUNGI is not implemented and is rejected by full restore.
- No public Snapshot API change.

## 6. Documentation-only findings (not functional defects)

Stale comments/UI strings remain in frozen production files (not modified in
this documentation-only phase):

- `core/include/neuralworld/snapshot.h:9-11,83` still say NWS3 payload
  writing/restore are not implemented.
- `core/src/snapshot.cpp:2102-2103` still says payload section parsing is
  deferred.
- `desktop/src/desktop_main.cpp:616` still says "sensors/Snapshot v3 not
  implemented"; `:505` still references Stage 04.6 for Save/Load UI.

These are documentation/UI-text gaps only; behavior and tests match the frozen
implementation. They are recorded for a future approved cleanup.
