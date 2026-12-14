# Phase 1.2.4.3 — Allocation and Dependency Audit

Audit of the new PLANTS writer/parser/overlay code in `core/src/snapshot.cpp`.
Findings are from source inspection and grep; no production instrumentation was
added.

## Temporary buffers

| Component | Section-sized temp buffer | Notes |
|---|---|---|
| `write_plants_section_v3` | none | fixed 32-slot / 8-segment loops; streams through the 256-byte `SnapshotWriter` buffer |
| `parse_plants_section_v3` | none | one `Plant` scalar per slot; reads fields 1/2/4 bytes at a time |
| `plants_placement_is_valid_v3` | none | bounded nested loops over at most 32*8 = 256 segments |
| `rebuild_plant_overlay_v3` | none | reuses the World's existing `overlay_scratch_`; copies into the existing `overlay_` (destination storage) |
| `parse_world_items_plants_sections_v3` | none | one local staging `Simulation` (the staging unit) |

No `std::array<Item, 256>`, no full ITEMS/PLANTS payload copy, no raw-memory
buffer.

## Serialization safety

- Field-by-field integer reads/writes; no `sizeof(struct)` serialization, no
  `memcpy`/`memmove`, no `reinterpret_cast` object dumps.
- The only `sizeof` uses in `snapshot.cpp` are fixed local byte arrays in the
  integer readers (2/4/8 bytes).
- Plant records are written in the explicit 84-byte serialized layout, not as
  the in-memory struct (which contains padding).

## Dependencies

- No floating point, RNG, OS, filesystem, Desktop, SDL or Dear ImGui use in the
  PLANTS code paths.
- No new include was added beyond the existing Core headers (`simulation.h`
  includes `plant.h`/`flora_tuning.h`).
- `snapshot.cpp` includes remain the historical set; the forbidden-pattern scan
  over the new code returned no matches.

## Hot path / MCU boundary

- The new helpers have no production/hot-path callers; they are internal
  test-only seams used by the NWS3 SECTION tests and future restore work.
- The staging `Simulation` allocation is cold-path, PC-only (owner decision C4).
- No allocation was introduced into `Simulation::tick`, plant growth,
  regeneration, Eat, or any MCU hot path.
- ESP32-C6 is not required to execute a full Snapshot restore.

## Conclusion

No section-sized temporary buffer, no raw-memory serialization, and no new
forbidden dependency was introduced.
