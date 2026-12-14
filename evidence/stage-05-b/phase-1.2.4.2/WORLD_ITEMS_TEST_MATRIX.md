# Phase 1.2.4.2.4 — WORLD + ITEMS Test Matrix

Branch: `main`
HEAD: `227927de51aed733c321db2489b7c497c473273f`
Scope: hardening/validation of already implemented 1.2.4.2.1 WORLD,
1.2.4.2.2 ITEMS and 1.2.4.2.3 joint staging seam. No production code changes.

## Result summary (GCC `build/linux-native`, Release)

- Total registered tests: **670 passed, 0 failed**.
- Baseline before this phase: 657 passed.
- New hardening tests: **13**.
- Groups: WORLD 20, ITEMS 31, WORLD+ITEMS 14, NWS3 container 6.

All numbers below are reproduced from `./build/linux-native/tests/nw_tests`.
The same 670/670 result is obtained under Clang and ASan/UBSan (see
`REGRESSION_RESULTS.md`).

## Existing WORLD tests (W1–W15) — PASS

| ID | Test |
|---|---|
| W1 | `snapshot_v3_world_minimal_1x1` |
| W2 | `snapshot_v3_world_typical_32x32_exact_offsets` |
| W3 | `snapshot_v3_world_max_1m_cells` |
| W4 | `snapshot_v3_world_measure_formula_and_dimensions` |
| W5 | `snapshot_v3_world_cave_round_trip_and_zero_size` |
| W6 | `snapshot_v3_world_cells_round_trip_and_invalid_value` |
| W7 | `snapshot_v3_world_active_body_round_trip` |
| W8 | `snapshot_v3_world_free_retired_canonical_round_trip` |
| W9 | `snapshot_v3_world_invalid_body_state_and_generation` |
| W10 | `snapshot_v3_world_body_bounds_zero_size_and_overlap` |
| W11 | `snapshot_v3_world_active_body_on_soil` |
| W12 | `snapshot_v3_world_active_bodies_count_mismatch` |
| W13 | `snapshot_v3_world_truncated_payload` |
| W14 | `snapshot_v3_world_extra_and_wrong_section_size` |
| W15 | `snapshot_v3_world_full_round_trip` |

Additional existing WORLD writer tests: `snapshot_v3_world_writer_rejects_invalid_state`,
`snapshot_v3_world_writer_valid_mixed_and_zero_cave`.

## Existing ITEMS tests (I1–I21 + boundaries) — PASS

I1–I21 map to `snapshot_v3_items_empty_registry`, `single_ground_exact`,
`multiple_ground`, `free_generation_history`, `retired_tombstone`,
`generation_boundary`, `capacity_256`, `invalid_state`,
`invalid_generation_id`, `invalid_category_kind`, `invalid_value_ranges`,
`material_rules`, `invalid_coordinates`, `ground_on_soil_or_body`,
`duplicate_ground`, `carried_rules`, `canonical_free_retired`,
`active_count_mismatch`, `truncated`, `full_round_trip`, `future_kinds`.

Boundary tests: `value_boundaries_valid`, `value_boundaries_invalid_writer`,
`value_boundaries_invalid_parser`, `generation_id_extremes`,
`free_canonical_boundaries`, `retired_canonical_boundaries`.

## Existing joint tests (X1–X8) — PASS

`snapshot_v3_world_items_joint_round_trip`, `body_item_occupancy`,
`cell_overlap`, `counts`, `staging_errors`, `plant_cross_check_deferred`,
`ownership_deferred`, `determinism`.

## New hardening tests (H1–H7) — PASS

| ID | Test | Coverage |
|---|---|---|
| H1 | `snapshot_v3_world_items_max_world` | 1024×1024 joint write/parse; WORLD 1,049,940 B; ITEMS 9,732 B; combined 1,059,672 B; persistent-field reserialization equality; overlay not serialized |
| H2 | `snapshot_v3_world_items_truncation_matrix` | truncation at WORLD start, mid cells, inside Body slot, WORLD/ITEMS boundary, ITEMS start, inside Item slot, last ITEMS byte; all return `Truncated`; `out` unchanged after each failure |
| H3 | `snapshot_v3_world_source_error_classification` | `read == nullptr` → `InvalidSource`; EOS → `Truncated`; I/O error → `IoError` at WORLD start/cells/body slots |
| H3 | `snapshot_v3_items_source_error_classification` | same classification for ITEMS counter/slot reads |
| H3 | `snapshot_v3_world_items_source_io_errors` | EOS and I/O error during WORLD and during ITEMS via joint helper; `out` unchanged after each failure |
| H4 | `snapshot_v3_world_writer_sink_failure` | sink failure on first write and on final flush → `IoError`; source World unchanged |
| H4 | `snapshot_v3_items_writer_sink_failure` | same for ITEMS section |
| H4 | `snapshot_v3_world_items_writer_sink_failure` | joint sink failure during WORLD, during ITEMS, WORLD final flush, ITEMS final flush → `IoError`; output not published; World unchanged |
| H5 | `snapshot_v3_world_deterministic_repeated_round_trip` | two WORLD writes byte-identical; parse→rewrite identical; second parse identical |
| H5 | `snapshot_v3_items_deterministic_repeated_round_trip` | same for ITEMS |
| H5 | `snapshot_v3_world_items_repeated_round_trips` | two joint writes identical; two parses equal persistent fields; parse does not mutate serialized state |
| H6 | `snapshot_v3_items_generation_registry_stress` | dense and sparse Active/Free-history/Retired slots; Active generation `0xFFFFFFFE`; many ground and carried items; counts and round trip |
| H7 | `snapshot_v3_world_items_overlay_not_serialized` | nonzero overlay refs do not change bytes; parsed World has sentinel overlay; carried item without Inventory owner accepted |

## Notes

- Truncation and source-I/O `out`-unchanged guarantees are asserted through the
  joint staging helper `parse_world_items_sections_v3`, which parses into a
  local staging `World` and only publishes it on full success.
- No new `SnapshotError` values were introduced; all failures use the existing
  `Truncated`, `IoError`, `InvalidSource` and `InvalidWorld` codes.
- No screenshots or runtime GUI evidence are claimed for this serializer phase.
