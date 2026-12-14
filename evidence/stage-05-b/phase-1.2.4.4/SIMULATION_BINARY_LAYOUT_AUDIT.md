# Phase 1.2.4.4 — SIMULATION Binary Layout Audit

Frozen NWS3 SIMULATION contract is unchanged. Values are derived from
`STAGE_05_DESIGN.md` §8.3.4 and the actual `Simulation` / `Organism` /
`Inventory` representation, and are asserted by the new S tests.

## SIMULATION section

- Section ID: `0x4953`.
- Size: **3104 bytes**.
- `static_assert(3104 == 8 + 8 + 21*4 + 60 + 28 + 4 + 32*91)` in
  `core/src/snapshot.cpp`.

| Offset | Size | Field |
|---:|---:|---|
| 0 | 8 | `tick_count` u64 |
| 8 | 8 | `seed` u64 |
| 16 | 84 | `PhysiologyTuning` (21 × i32) |
| 100 | 60 | `FloraTuning` |
| 160 | 28 | `EnvironmentTuning` |
| 188 | 4 | `active_organisms` u32 |
| 192 | 32×91 | organism slots |

## PhysiologyTuning order (21 × i32)

`default_max_energy, default_max_health, initial_energy, initial_health,
basal_cost_per_tick, starvation_damage_per_tick, regeneration_per_tick,
move_cost_per_tick, max_fatigue, initial_fatigue, fatigue_per_move,
fatigue_per_carried_mass, fatigue_recovery_per_tick, carry_cost_per_mass,
eat_action_cost, base_carry_mass, pickup_action_cost, drop_action_cost,
fatigue_cost_at_max, rest_energy_cost_per_tick, rest_recovery_per_tick`.

## FloraTuning (60 B)

- +0 `bite_biomass_milli` i32
- +4 `seed_viability_loss_per_tick_milli` i32
- +8 `seed_germination_rate_q8` u16
- +10 `species_count` u8
- +11 reserved u8 = 0
- +12 `species[2]` × 24: +0 `max_biomass_milli` i32,
  +4 `max_segment_tissue_milli` i32, +8 `growth_rate_milli` i32,
  +12 `regen_rate_milli` i32, +16 `nutrition_per_1000_biomass_milli` i32,
  +20 `flags` u32.

## EnvironmentTuning (28 B)

+0 `day_cycle_ticks` u32, +4 `temperature_base_milli` i32,
+8 `temperature_amplitude_milli` i32, +12 `humidity_base_milli` i32,
+16 `humidity_amplitude_milli` i32, +20 `precipitation_period_ticks` u32,
+24 `precipitation_intensity_milli` u16, +26 reserved u16 = 0.

## Organism slot (91 B, base `192 + slot*91`)

| Offset | Size | Field |
|---:|---:|---|
| +0 | 1 | state u8 (Free=0, Active=1, Retired=2) |
| +1 | 4 | generation u32 |
| +5 | 4 | id.slot u32 |
| +9 | 4 | id.generation u32 |
| +13 | 4 | body.slot u32 |
| +17 | 4 | body.generation u32 |
| +21 | 4 | energy i32 |
| +25 | 4 | max_energy i32 |
| +29 | 4 | health i32 |
| +33 | 4 | max_health i32 |
| +37 | 4 | fatigue i32 |
| +41 | 4 | max_fatigue i32 |
| +45 | 8 | age_ticks u64 |
| +53 | 1 | alive u8 (0/1) |
| +54 | 1 | intent u8 (0..8) |
| +55 | 32 | inventory[4] × (slot u32, generation u32) |
| +87 | 4 | uniform_attempt_counter u32 |

All fields are written/read explicitly little-endian; no `sizeof(struct)`, no
`memcpy`, no raw object-memory serialization.

## Unchanged totals

- WORLD: `1364 + C`
- ITEMS: `9732`
- PLANTS: `2692`
- SIMULATION: `3104`
- CONTROLLER: `148384`
- FUNGI (when present): `4612`
- No FUNGI: `165552 + C` (max `1214128`, 256×128 `198320`)
- With FUNGI: `170192 + C` (max `1218736`, 256×128 `202960`)

The full prefix implemented here (WORLD+ITEMS+PLANTS+SIMULATION) is
`16892 + C`; e.g. 32×32 (`C=1024`) = `17916`, asserted by the R tests.
