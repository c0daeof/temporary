# Phase 1.2.4.5 — Transactional Full Restore

## Sequence

`restore_full_v3` (internal, test-declared) performs:

1. Validate the NWS3 container (header, directory, section order/IDs/sizes,
   flags/reserved, header CRC, per-section CRC, footer magic/CRC, total size).
2. Reject a present FUNGI section (`section_count != 5` → `SchemaMismatch`)
   because FUNGI is not implemented.
3. Rewind and stream WORLD.
4. Parse ITEMS.
5. WORLD/ITEMS cross-validation.
6. Structural PLANTS parse (tuning-dependent validation deferred).
7. Parse SIMULATION (seed, tick, Physiology/Flora/Environment tuning,
   organisms, inventory, Uniform counters).
8. Parse CONTROLLER into staging (factory kind/seed from the header).
9. Validate Controller Registry internal consistency.
10. Validate Body↔Organism and Item↔Inventory ownership.
11. Full Plant validation against restored Flora tuning.
12. Rebuild the derived Plant overlay in staging.
13. Validate header/config/factory/hash/seed/tick consistency.
14. Commit atomically.

## Staging and atomicity

- All state is parsed into a local `std::unique_ptr<SimulationSession>` staging
  session; the target is never mutated before commit.
- `SimulationSession` is non-copyable and non-movable. The commit uses the
  existing no-fail `SnapshotAccess::swap_sessions(target, staging)` (friend,
  `noexcept`), already used by `snapshot_restore_v2`.
- No sequence of throwing member assignments is used.
- Session `tuning_` is synchronized from `Simulation::tuning_` before hashing
  and commit, matching the writer consistency requirement.
- Staging allocation is cold-path/PC-only; no allocation was added to tick or
  MCU paths, and no filesystem/Desktop dependency was introduced.

## Header consistency checks

- `tick_count == header.tick_count`
- `seed == header.config_seed`
- `controller.factory.seed == header.factory_seed`
- controller factory kind == `header.factory_kind` (0/1)
- `world_width/height/cell_count` match the parsed World
- `simulation_hash == header.simulation_hash`
- `controller_hash == header.controller_hash`
- `state_hash == header.state_hash`
- header schema versions = 3; factory kind ∈ {0,1}; log level 0..4.

Failures: hash mismatches → `HashMismatch`; seed/tick/factory/dimension
inconsistency → `SchemaMismatch`.

## FUNGI

A present FUNGI section is rejected during restore (`SchemaMismatch`). The
public container validator still accepts the 6-section layout (known optional
FUNGI for 05-D). No FUNGI payload parsing or state was added.

## Failure atomicity (tests)

`snapshot_v3_controller_corruption_and_atomicity` verifies target unchanged for:
controller payload CRC corruption (`BadChecksum`), controller payload mutation
with recomputed CRCs (`InvalidBinding`/`InvalidNetwork`), header CRC corruption,
source EOS (`Truncated`), short/true-size source (`SourceSizeMismatch`), I/O
error, and null source (`InvalidSource`).
`snapshot_v3_controller_fungi_rejected` verifies FUNGI rejection with target
unchanged.
`snapshot_v3_controller_invalid_cross_section` verifies an invalid SIMULATION
body reference is rejected atomically.
`expect_target_unchanged` compares `session_state_hash_v3` and a deterministic
full-container reserialization before/after each failure.

## Scope

The full restore is exposed only through internal, test-declared helpers. No
public partial-restore API was added and `snapshot.h` is unchanged.
