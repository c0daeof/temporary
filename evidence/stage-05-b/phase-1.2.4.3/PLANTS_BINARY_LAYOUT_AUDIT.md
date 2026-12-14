# Phase 1.2.4.3 — PLANTS Binary Layout Audit

Frozen NWS3 contract is unchanged. Values are derived from
`STAGE_05_DESIGN.md` §8.3.3 and the actual `Plant` / `PlantSegment`
representation, and are asserted by the new tests.

## PLANTS section

- Section ID: `0x4C50`.
- Size: **2692 bytes** = `4 + 32 * 84`.
- Capacity: `kMaxPlants = 32`.
- Segments per plant: `kMaxPlantSegments = 8`.

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | `active_plants` u32 |
| 4 | 32×84 | plant slots |

## Plant slot (base `4 + slot*84`, size 84)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | state u8 (Free=0, Active=1, Retired=2) |
| 1 | 4 | generation u32 |
| 5 | 1 | species u8 |
| 6 | 1 | flags u8 |
| 7 | 4 | age_ticks u32 |
| 11 | 4 | biomass_milli i32 |
| 15 | 4 | max_biomass_milli i32 |
| 19 | 1 | segment_count u8 |
| 20 | 8×8 | segments (64 B) |

## Segment (base `slot_base + 20 + index*8`, size 8)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | cell_index u32 |
| 4 | 1 | kind u8 (Root=0, Stem=1, Leaf=2) |
| 5 | 1 | flags u8 |
| 6 | 2 | remaining_tissue_milli u16 |

## Serialization rules

- Field-by-field little-endian writes/reads; no `sizeof(struct)`, no `memcpy`,
  no raw object-memory serialization.
- `cell_index` is the flattened cell index `y*width + x`; `x = cell_index %
  world_width`, `y = cell_index / world_width`, with `world_width > 0` and
  `cell_index < cell_count`.
- The `Plant` in-memory struct contains padding; only the explicit 84-byte
  serialized record is written.

## Unchanged totals

- WORLD: `1364 + C`
- ITEMS: `9732`
- PLANTS: `2692`
- NWS3 no FUNGI: `165552 + C`
- NWS3 with FUNGI: `170192 + C`
- Maximum no-FUNGI: `1,214,128`
- Standard 256×128 no-FUNGI: `198,320`

No section size, offset, ID, version, header, directory, footer or CRC rule was
changed in this phase.
