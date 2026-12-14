# Phase 1.2.4.2.4 — Staging and Error Audit

## Joint parse order and staging isolation

`nw::snapshot_v3_internal::parse_world_items_sections_v3`
(`core/src/snapshot.cpp`) performs:

1. `World staging;` — a fresh local staging World.
2. `parse_world_section_v3(source, world_section_size, w, h, C, staging)`.
3. `parse_items_section_v3(source, items_section_size, staging)`.
4. `cross_validate_world_items_v3(staging)` (active body/item counts and item
   id slot/generation consistency).
5. `out = std::move(staging)` only after every step succeeded.

If any step returns a non-`None` error, the function returns immediately and
`out` is never assigned. This is the staging boundary that guarantees the
caller's `out` is unchanged on WORLD truncation, ITEMS truncation, cross-check
failure and source I/O failure. It is exercised by:

- `snapshot_v3_world_items_truncation_matrix`
- `snapshot_v3_world_items_source_io_errors`
- `snapshot_v3_world_items_staging_errors`

The section helpers `parse_world_section_v3` / `parse_items_section_v3` write
into the caller-provided staging World by design. They are internal/test seams,
not the transactional boundary.

## Truncation (H2)

Test: `snapshot_v3_world_items_truncation_matrix`.

Cut points exercised against an 8×8 joint payload (WORLD = 1428 B, ITEMS =
9732 B):

| Cut | Location | Result |
|---|---|---|
| 0 | start of WORLD | `Truncated` |
| 16 + C/2 | middle of WORLD cells | `Truncated` |
| body_slot_offset(C,20)+5 | inside Body slot | `Truncated` |
| world_size | WORLD/ITEMS boundary (ITEMS absent) | `Truncated` |
| world_size + 2 | start of ITEMS (inside active_items) | `Truncated` |
| world_size + 4 + 10*38 + 10 | inside Item slot | `Truncated` |
| size - 1 | last byte of ITEMS | `Truncated` |

After every cut the test re-serializes the target and compares it to a baseline
captured before the failed parse; the bytes are identical (`out` unchanged).
No new `SnapshotError` values were added.

## Source I/O error classification (H3)

`SourceReader::read_raw` (`core/src/snapshot.cpp`) maps source results as:

| Source result | SnapshotError |
|---|---|
| `SnapshotReadResult::Ok` | `None` |
| `SnapshotReadResult::EndOfStream` | `Truncated` |
| `SnapshotReadResult::IoError` | `IoError` |
| other / unknown | `IoError` |

`source.read == nullptr` is rejected before any read with
`SnapshotError::InvalidSource`.

Tests:
- `snapshot_v3_world_source_error_classification` — WORLD start/cells/body
  slot, EOS→`Truncated`, I/O→`IoError`, null read→`InvalidSource`.
- `snapshot_v3_items_source_error_classification` — ITEMS counter/slot, same
  mapping.
- `snapshot_v3_world_items_source_io_errors` — EOS and I/O error during WORLD
  and during ITEMS through the joint helper; target World unchanged after each
  failure.

I/O errors are not masked as `InvalidWorld`.

## Writer I/O errors (H4)

`SnapshotWriter` buffers 256 bytes and flushes through `SnapshotSink::write`.
A failed sink write (including the final `flush()`) makes the section writer
return `SnapshotError::IoError`. Validation runs before any byte is written, so
validation failures emit zero sink calls; I/O failures may have delivered a
partial prefix, which is not treated as success.

Tests:
- `snapshot_v3_world_writer_sink_failure` — first write and final flush.
- `snapshot_v3_items_writer_sink_failure` — first write and final flush.
- `snapshot_v3_world_items_writer_sink_failure` — joint failure during WORLD,
  during ITEMS, WORLD final flush, ITEMS final flush; each returns `IoError`,
  publishes no output, and leaves the source World unchanged (re-serialized
  bytes equal to the pre-failure baseline).

## Error mapping summary

| Situation | Error |
|---|---|
| Null source read | `InvalidSource` |
| Source EOS / short source | `Truncated` |
| Source I/O error | `IoError` |
| Section size mismatch | `SchemaMismatch` |
| Invalid WORLD/ITEMS payload | `InvalidWorld` |
| Sink failure | `IoError` |

No `InvalidItem` or other new error was introduced.
