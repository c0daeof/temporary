# Phase 1.2.4.3 — Overlay Reconstruction Audit

The plant overlay is derived state. It is never serialized and is rebuilt from
the validated Plant Registry only.

## Encoding (existing Core representation)

- Overlay element: `uint16_t`.
- Empty cell sentinel: `0xFFFF`.
- Plant reference: `slot * 8 + segment_index`, range `0x0000..0x00FF`.
- References above `0x00FF` are not valid plant references.
- Overlay refs store no generation; safety comes from the registry lifecycle and
  rebuild-on-parse.

## Rebuild procedure

`snapshot_v3_internal::rebuild_plant_overlay_v3(Simulation&)`:

1. Require `overlay_.size() == overlay_scratch_.size() == cell_count`.
2. Call the existing canonical `Simulation::rebuild_plant_overlay_scratch()`.
   This clears scratch to `0xFFFF` and writes refs in ascending Active slot,
   ascending segment index order. It validates that each segment cell is in
   bounds, base Empty, not covered by a body or ground Item, and not already
   occupied (duplicate cell), returning false on any violation.
3. Copy scratch into `overlay_` only after the scratch build succeeded.
4. Verify each non-sentinel ref: `ref <= 0x00FF`, slot < 32, slot Active,
   segment index < segment_count, and `segment.cell_index` equals the cell.
   Any mismatch returns `InvalidFlora`.
5. Unused cells remain exactly `0xFFFF`.

On failure the overlay copy does not occur, so the previous overlay is left
untouched.

## Integration

- PLANTS parsing itself never rebuilds the overlay. It validates the registry
  and placement first.
- The joint pipeline rebuilds only after WORLD, ITEMS, WORLD/ITEMS cross-check,
  PLANTS parse and PLANTS placement validation have all succeeded.
- The output `Simulation` is assigned from staging only after rebuild success.
- No Desktop-side overlay implementation and no second source of truth were
  introduced; the Core scratch-build logic is reused.

## Evidence (tests)

- `snapshot_v3_plants_overlay_not_serialized` — changing overlay refs does not
  change the PLANTS bytes.
- `snapshot_v3_plants_overlay_sentinel_and_rebuild` — parsed staging overlay is
  all `0xFFFF` until rebuild; every occupied ref equals `slot*8+segment`, and
  `Simulation::plant_at_cell` resolves the reconstructed refs.
- `snapshot_v3_plants_overlay_multiple_and_deterministic` — multiple plants
  reconstruct correctly and repeated rebuilds are identical.
- `snapshot_v3_plants_overlay_failure_leaves_unchanged` — a rebuild failure
  (duplicate segment cell) returns `InvalidFlora` and leaves the previous
  overlay unchanged.
- Joint tests verify overlay refs after successful joint parse
  (`snapshot_v3_joint_one_plant`, `snapshot_v3_joint_repeated_round_trips`).
