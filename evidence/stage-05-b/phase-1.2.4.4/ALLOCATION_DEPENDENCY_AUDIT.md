# Phase 1.2.4.4 — Allocation and Dependency Audit

Audit of the SIMULATION writer/parser, ownership validation and full-prefix
pipeline in `core/src/snapshot.cpp`. Findings are from source inspection and
grep; no production instrumentation was added.

## Temporary buffers

| Component | Section-sized temp buffer | Notes |
|---|---|---|
| `write_simulation_section_v3` | none | fixed 32-slot loop; 21-entry i32 array (84 B) on the stack; streams through the 256-byte `SnapshotWriter` buffer |
| `parse_simulation_section_v3` | none | bounded scalar reads; 21-entry i32 array (84 B); one `Organism` per slot |
| `validate_ownership_v3` | none | `std::array<uint8_t, kMaxBodies>` (64 B) plus the Core inventory validator |
| `validate_simulation_state_v3` | none | fixed loops |
| `parse_world_items_plants_simulation_sections_v3` | none | one local staging `Simulation` (staging unit) |

- No `std::array<Item, 256>`, no full ITEMS/PLANTS/SIMULATION payload copy.
- The existing `SnapshoWriter` fixed 256-byte buffer is reused; no
  section-sized buffer is allocated.
- Plant deferred parsing reuses the same fixed slot reader as the 1.2.4.3
  parser.

## Serialization safety

- Explicit field-by-field little-endian reads/writes.
- No `sizeof(struct)` serialization, no `memcpy`/`memmove`, no
  `reinterpret_cast` object dumps.
- The only `sizeof` uses in `snapshot.cpp` are fixed local byte arrays in the
  integer readers.
- SIMULATION and Organism layouts are written explicitly at frozen offsets;
  the in-memory struct padding is never serialized.

## Dependencies

- Forbidden-pattern scan over the new SIMULATION/ownership code found no
  `float`, `double`, RNG, filesystem, OS, SDL or Dear ImGui usage.
- No `<cmath>`, `<random>`, `<fstream>`, `<filesystem>`, `<chrono>`, SDL or
  ImGui include in `snapshot.cpp`.
- No new production dependency was introduced; `simulation.h` already provides
  `organism.h`, `inventory.h`, `flora_tuning.h` and `environment_tuning.h`.

## Hot path / MCU boundary

- The new helpers have no production/hot-path callers; they are internal
  test-only seams for the NWS3 SIMULATION tests and future restore work.
- The staging `Simulation` allocation is cold-path, PC-only (owner decision
  C4). No allocation was added to `Simulation::tick`, Eat, plant growth or any
  MCU hot path.
- ESP32-C6 is not required to execute a full Snapshot restore.

## Conclusion

No section-sized temporary buffer, no raw-memory serialization, no RNG, and no
new forbidden dependency was introduced. Staging allocation remains PC-only.
