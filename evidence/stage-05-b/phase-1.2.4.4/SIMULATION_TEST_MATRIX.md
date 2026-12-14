# Phase 1.2.4.4 — SIMULATION Test Matrix

Branch: `main`
HEAD: `227927de51aed733c321db2489b7c497c473273f`

## Result summary (GCC `build/linux-native`, Release)

- Total registered tests: **743 passed, 0 failed**.
- Baseline before this phase: 702 passed.
- New tests: **41** (S 15, U 12, T 5, R 9).

Clang and ASan/UBSan produce the same 743/743 result.

## S group — SIMULATION section (15 tests)

| ID | Test | Coverage |
|---|---|---|
| S1 | `snapshot_v3_simulation_empty_registry` | size 3104, tick/seed, 32 canonical Free slots, determinism, round trip |
| S2 | `snapshot_v3_simulation_single_organism_exact_offsets` | every 91-byte field offset, counter `+87`, round trip |
| S3 | `snapshot_v3_simulation_multiple_organisms` | 3 Active organisms, counts, counter `0xFFFFFFFF` |
| S4 | `snapshot_v3_simulation_free_generation_history` | Free slot generation history, zero counter |
| S5 | `snapshot_v3_simulation_retired_tombstone` | Retired canonical tombstone (test access) |
| S6 | `snapshot_v3_simulation_active_generation_boundary` | Active generations 1 and `0xFFFFFFFE` |
| S7 | `snapshot_v3_simulation_uniform_counter_round_trip` | counters 0/1/12345/`0x7FFFFFFF`/`0xFFFFFFFF`, exact `+87` |
| S8 | `snapshot_v3_simulation_inactive_counter_rejected` | Free/Retired nonzero counter → `InvalidOrganism` (writer+parser) |
| S9 | `snapshot_v3_simulation_invalid_state_and_generation` | state 3, Active gen 0/MAX, Free gen MAX, Retired gen 0 |
| S10 | `snapshot_v3_simulation_invalid_active_count` | count mismatch (writer+parser) |
| S11 | `snapshot_v3_simulation_invalid_organism_fields` | energy range, dead Active, intent 9, id mismatch, bad body slot/gen |
| S12 | `snapshot_v3_simulation_invalid_tuning` | Physiology→`InvalidOrganism`, Flora→`InvalidFlora`, Environment→`SchemaMismatch` |
| S13 | `snapshot_v3_simulation_truncation_and_sources` | truncation→`Truncated`, wrong size→`SchemaMismatch`, null→`InvalidSource`, EOS/I/O |
| S14 | `snapshot_v3_simulation_writer_sink_failure` | first/last sink failure→`IoError`, source unchanged |
| S15 | `snapshot_v3_simulation_deterministic_repeated_writes` | byte-identical writes, parse→rewrite stable |

## U group — ownership (12 tests)

| ID | Test | Coverage |
|---|---|---|
| U1 | `snapshot_v3_ownership_valid_body_and_item` | valid body + carried Inventory item |
| U2 | `snapshot_v3_ownership_missing_body` | unowned Active body |
| U3 | `snapshot_v3_ownership_stale_or_invalid_body` | stale body generation, invalid body slot |
| U4 | `snapshot_v3_ownership_duplicate_owner` | two organisms, same body |
| U5 | `snapshot_v3_ownership_carried_without_owner` | carried item with no Inventory owner |
| U6 | `snapshot_v3_ownership_inventory_missing_or_stale` | missing item, stale item generation |
| U7 | `snapshot_v3_ownership_duplicate_inventory_id` | duplicate ItemId in Inventory |
| U8 | `snapshot_v3_ownership_ground_item_in_inventory` | ground item claimed by Inventory |
| U9 | `snapshot_v3_ownership_noncanonical_empty_inventory` | noncanonical empty entry |
| U10 | `snapshot_v3_ownership_free_retired_organism_rejected` | Free/Retired payload cannot own |
| U11 | `snapshot_v3_ownership_valid_multiple` | multiple organisms + items round trip |
| U12 | `snapshot_v3_ownership_joint_inventory_mutations` | joint mutations after all sections; output unchanged |

## T group — tuning and Plants (5 tests)

| ID | Test | Coverage |
|---|---|---|
| T1 | `snapshot_v3_tuning_default_round_trip` | default Physiology/Flora/Environment tuning, seed, tick |
| T2 | `snapshot_v3_tuning_nondefault_round_trip` | non-default but valid tuning round trip |
| T3 | `snapshot_v3_tuning_plants_valid_against_restored_tuning` | non-default FloraTuning, matching Plant, overlay, segment data |
| T4 | `snapshot_v3_tuning_plants_invalid_against_restored_tuning` | stored Plant matches default but restored cap differs → `InvalidFlora`; output unchanged |
| T5 | `snapshot_v3_tuning_overlay_after_simulation` | overlay reconstruction after SIMULATION parsing |

## R group — transactional full prefix (9 tests)

| ID | Test | Coverage |
|---|---|---|
| R1 | `snapshot_v3_full_prefix_round_trip` | WORLD+ITEMS+PLANTS+SIMULATION round trip, exact size, overlay |
| R2 | `snapshot_v3_full_prefix_malformed_simulation` | malformed SIMULATION, output unchanged |
| R3 | `snapshot_v3_full_prefix_truncated_simulation` | truncated SIMULATION, output unchanged |
| R4 | `snapshot_v3_full_prefix_source_io_simulation` | source EOS/I/O during SIMULATION, output unchanged |
| R5 | `snapshot_v3_full_prefix_invalid_ownership` | invalid Inventory ownership, output unchanged |
| R6 | `snapshot_v3_full_prefix_invalid_tuning_plants` | invalid Plant/tuning combination, output unchanged |
| R7 | `snapshot_v3_full_prefix_invalid_inactive_counter` | Free-slot nonzero counter, output unchanged |
| R8 | `snapshot_v3_full_prefix_overlay_unchanged` | overlay unchanged on failed transaction |
| R9 | `snapshot_v3_full_prefix_deterministic` | repeated writes/parses deterministic |

## Preserved suites

All prior tests remain in the same binary and pass: NWS3 container (6), W1–W15 +
WORLD hardening (20), I1–I21 + ITEMS hardening (31), X1–X8 + WORLD+ITEMS
hardening (14), P/O Phase 1.2.4.3 (21), J Phase 1.2.4.3 (11), and NWS2
regressions (42).

## Test-only construction

- Organism payloads, states, generations and counts are adjusted through the
  existing `SimulationTestAccess` seam; `set_organism_count`,
  `organism_payload`, `organism_state`/`organism_generation`,
  `set_physiology_tuning` and `set_environment_tuning` were added as test-only
  helpers.
- Inventory entries are set through the existing `InventoryTestAccess`.
- These construct invalid runtime states only for negative tests; production
  invariants are unchanged.
