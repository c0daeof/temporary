# Phase 1.2.4.2.4 — Binary Layout Audit

Frozen NWS3 contract is unchanged by this phase. Values below are re-derived
from the production constants in `core/src/snapshot.cpp` and asserted by tests.

## Production constants (unchanged)

```
kV3WorldFixedSize      = 1364
kV3BodySlotSize        = 21
kV3BodySlotCount       = kMaxBodies = 64
kV3ItemSlotSize        = 38
kV3ItemSlotCount       = kMaxItems = 256
kV3ItemSectionSize     = 9732
kV3PlantSectionSize    = 2692
kV3SimulationSectionSize = 3104
kV3ControllerSectionSize = 148384
kV3NoFungiFixedSize    = 165552
kMaxWorldCells         = 1048576
```

`static_assert`s in `snapshot.cpp`:
- `1364 == 16 + 64*21 + 4`
- `9732 == 4 + 256*38`

## WORLD section

| Component | Size |
|---|---:|
| Fixed fields (cave x/y/w/h, 4×i32) | 16 |
| Cells | C |
| Body slots (64 × 21) | 1344 |
| active_bodies (u32) | 4 |
| **Total** | **1364 + C** |

Body slot layout (21 B): state u8 (1), generation u32 (4), x i32 (4),
y i32 (4), width i32 (4), height i32 (4).

Offsets:
- `kCaveOffset = 0`
- `kCellsOffset = 16`
- `body_slot_offset(C, s) = 16 + C + 21*s`
- `active_bodies_offset(C) = 16 + C + 1344 = 1360 + C`

## ITEMS section

| Component | Size |
|---|---:|
| active_items (u32) | 4 |
| Item slots (256 × 38) | 9728 |
| **Total** | **9732** |

Item slot layout (38 B): state u8 (1), generation u32 (4), id.slot u32 (4),
id.generation u32 (4), category u8 (1), kind u8 (1), quantity u16 (2),
unit_mass i32 (4), unit_nutrition i32 (4), freshness u16 (2),
decay_per_tick u16 (2), x i32 (4), y i32 (4), carried u8 (1).

Offsets:
- `active_items` at 0
- `item_slot_offset(s) = 4 + 38*s`
- last slot base = `4 + 255*38 = 9694`; last byte index = 9731.

## Standard World 256 × 128

- C = 32,768
- WORLD = 1364 + 32768 = **34,132**
- ITEMS = **9,732**
- combined payload = 34,132 + 9,732 = **43,864**

## Maximum World 1024 × 1024

- C = 1,048,576
- WORLD = 1364 + 1,048,576 = **1,049,940**
- ITEMS = **9,732**
- combined payload = 1,049,940 + 9,732 = **1,059,672**

These are asserted by `snapshot_v3_world_items_max_world` (max, combined) and
`snapshot_v3_world_measure_formula_and_dimensions` /
`snapshot_v3_items_empty_registry` (standard/max components).

## Full NWS3 container (no FUNGI)

- Formula: `165552 + C`
- Maximum: `165552 + 1,048,576 = 1,214,128`
- Standard 256×128: `165552 + 32,768 = 198,320`

Asserted by `snapshot_v3_measure_formula_and_limits`.

## Confirmation

Section IDs, layouts, offsets, sizes, ordering, CRC handling and
`state_hash_v3` were not modified in this phase. No FUNGI/PLANTS/SIMULATION/
CONTROLLER work was performed.
