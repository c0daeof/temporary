# Phase 1.2.4.3 — PLANTS Test Matrix

Branch: `main`
HEAD: `227927de51aed733c321db2489b7c497c473273f`

## Result summary (GCC `build/linux-native`, Release)

- Total registered tests: **702 passed, 0 failed**.
- Baseline before this phase: 670 passed.
- New tests: **32** (21 P/O + 11 J).

The same 702/702 result is obtained under Clang and ASan/UBSan.

## P group — PLANTS section (17 tests)

| ID | Test | Coverage |
|---|---|---|
| P1 | `snapshot_v3_plants_empty_registry` | empty registry, size 2692, canonical Free slots, determinism, round trip |
| P2 | `snapshot_v3_plants_single_plant_exact_offsets` | Root+Stem+Leaf, every slot/segment field offset, round trip |
| P3 | `snapshot_v3_plants_multiple_active_plants` | species A/B, optional leaves, multiple Active plants |
| P4 | `snapshot_v3_plants_free_generation_history` | Free slot preserves generation history |
| P5 | `snapshot_v3_plants_retired_tombstone` | Retired canonical tombstone (test-access construction) |
| P6 | `snapshot_v3_plants_active_generation_boundary` | Active generation 1 and 0xFFFFFFFE |
| P7 | `snapshot_v3_plants_invalid_slot_state_and_generation` | state 3; Active gen 0/MAX; Free gen MAX; Retired gen 0 |
| P8 | `snapshot_v3_plants_invalid_active_count` | Active count mismatch (writer and parser) |
| P9 | `snapshot_v3_plants_invalid_species` | species >= 2 |
| P10 | `snapshot_v3_plants_invalid_biomass_and_tissue` | max mismatch, negative/oversize biomass, Stem/Leaf tissue 0/>max, Root tissue != 0 |
| P11 | `snapshot_v3_plants_invalid_segment_count_kind_coordinates` | segment_count 0/9, kind 3, cell_index out of bounds |
| P12 | `snapshot_v3_plants_missing_root_or_stem_and_root_tissue` | missing Root, missing Stem, nonzero Root tissue |
| P13 | `snapshot_v3_plants_duplicate_segments_within_plant` | duplicate segment cell inside one plant |
| P14 | `snapshot_v3_plants_writer_placement_conflicts` | Soil, body, ground Item, plant/plant overlap; zero sink calls |
| P15 | `snapshot_v3_plants_parser_placement_conflicts` | Soil, body, Item, plant/plant overlap against parsed WORLD/ITEMS |
| P16 | `snapshot_v3_plants_parser_truncation_and_sources` | truncation → `Truncated`; wrong size → `SchemaMismatch`; null → `InvalidSource`; I/O → `IoError` |
| P17 | `snapshot_v3_plants_deterministic_repeated_writes` | two writes identical; parse→rewrite identical |

## O group — overlay reconstruction (4 tests)

| ID | Test | Coverage |
|---|---|---|
| O1 | `snapshot_v3_plants_overlay_not_serialized` | changing overlay refs does not change PLANTS bytes |
| O2 | `snapshot_v3_plants_overlay_sentinel_and_rebuild` | parsed overlay is sentinel; refs reconstructed as `slot*8+segment`; empty cells `0xFFFF` |
| O3 | `snapshot_v3_plants_overlay_multiple_and_deterministic` | multiple plants, repeated rebuild identical |
| O4 | `snapshot_v3_plants_overlay_failure_leaves_unchanged` | rebuild failure returns `InvalidFlora`, previous overlay unchanged |

## J group — joint WORLD + ITEMS + PLANTS (11 tests)

| ID | Test | Coverage |
|---|---|---|
| J1 | `snapshot_v3_joint_empty` | empty joint round trip; exact sizes 1428/9732/2692, total 13852 |
| J2 | `snapshot_v3_joint_one_plant` | one Plant with WORLD + ITEMS; overlay refs |
| J3 | `snapshot_v3_joint_multiple_plants_items_bodies` | multiple Plants, ground Items, Bodies, non-conflicting |
| J4 | `snapshot_v3_joint_max_plants` | 32 Active plants (maximum occupancy) |
| J5 | `snapshot_v3_joint_generation_history` | Free history + Retired tombstone |
| J6 | `snapshot_v3_joint_cross_section_conflicts` | Item/Soil/Body placement conflicts; `out` unchanged |
| J7 | `snapshot_v3_joint_malformed_plants` | malformed PLANTS after valid WORLD/ITEMS; `out` unchanged |
| J8 | `snapshot_v3_joint_truncated_plants` | truncated PLANTS; `out` unchanged |
| J9 | `snapshot_v3_joint_source_io_failure_plants` | source EOS/I/O during PLANTS; `out` unchanged |
| J10 | `snapshot_v3_joint_carried_ownership_deferred` | carried Item without Inventory owner accepted |
| J11 | `snapshot_v3_joint_repeated_round_trips` | repeated parse/rebuild deterministic |

## Test-only construction

- Retired tombstones and specific generation values are set through the existing
  `SimulationTestAccess::plant_slot` seam, because no public API creates a
  Retired plant or arbitrary generation.
- Placement-conflict writer cases redirect a plant segment `cell_index` through
  the same seam to point at Soil/body/Item/another plant cell. World invariants
  themselves remain valid; only the Plant Registry is made inconsistent for the
  negative test.
- `SimulationTestAccess::set_plant_count` was added to construct a count
  mismatch directly; it is test-only.

## Preserved suites

All W1–W15 + WORLD hardening, I1–I21 + ITEMS hardening, X1–X8 + joint
hardening, six NWS3 container tests and NWS2 regressions remain in the same
binary and pass (702 total).
