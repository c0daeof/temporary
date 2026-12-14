# Phase 1.2.4.2.4 — Allocation and Dependency Audit

Audit of `core/src/snapshot.cpp` v3 WORLD/ITEMS helpers. No production
instrumentation was added; findings are from source inspection and grep over
the implementation.

## Temporary buffers

| Helper | Section-sized temp buffer | Notes |
|---|---|---|
| `parse_world_section_v3` | none | resizes the **destination** World cells to C (destination storage, not a temporary copy); uses a fixed `std::array<Body, kMaxBodies>` (64 entries, 1024 B) for overlap checks |
| `parse_items_section_v3` | none | reads one slot at a time into scalar locals; no array/vector of items |
| `write_world_section_v3` | none | streams cells and slots through the 256-byte `SnapshotWriter` buffer |
| `write_items_section_v3` | none | streams slots through the 256-byte writer buffer |
| `parse_world_items_sections_v3` | none | creates exactly one local staging `World`, then moves it into `out` on success |

`SnapshotWriter` uses a fixed `std::array<std::uint8_t, 256>` buffer, independent
of section size.

## Forbidden patterns

Grep over `core/src/snapshot.cpp` found:

- no `memcpy` / `memmove` / `reinterpret_cast` used for serialization;
- no `sizeof(struct)` serialization; the only `sizeof` uses are fixed local
  byte arrays in the integer readers (`sizeof(bytes)` where `bytes` is 2/4/8 B);
- no `std::array<Item, 256>` or full ITEMS payload copy;
- no raw-memory dump of any C++ object.

## Dependency scan

- Includes used by the v3 helpers: `<array>`, `<cstddef>`, `<cstdint>`,
  `<limits>`, `<utility>`, `<vector>` and Core headers.
- No `<cmath>`, `<random>`, `<fstream>`, `<filesystem>`, `<chrono>`, SDL or
  Dear ImGui references in `snapshot.cpp`.
- No floating-point, RNG, OS, filesystem or Desktop calls in the v3 WORLD/ITEMS
  code paths.
- The only heap allocations in `snapshot.cpp` are in the historical NWS2
  validate/restore path (`std::unique_ptr<SimulationSession>` with
  `new (std::nothrow)`); they are not part of the v3 section helpers.

## Hot path / MCU boundary

- `write_world_section_v3`, `parse_world_section_v3`,
  `write_items_section_v3`, `parse_items_section_v3` and
  `parse_world_items_sections_v3` have no production callers in `core/` or
  `desktop/` (verified by grep); they are internal/test seams used by the NWS3
  section tests and future restore work.
- The staging `World` allocation is PC-only restore staging (owner decision
  C4). It is not invoked from the Simulation tick / Core hot path and is not
  required on the ESP32-C6 runtime.
- ESP32-C6 is not required to perform a full Snapshot restore.

## Conclusion

The WORLD and ITEMS parsers do not allocate section-sized temporary buffers.
The joint helper allocates only the staging World. No forbidden dependency or
raw-memory serialization was introduced.
