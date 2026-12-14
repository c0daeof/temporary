# Phase 1.2.4.4 — Staging and Error Audit

## Full-prefix staging pipeline

`snapshot_v3_internal::parse_world_items_plants_simulation_sections_v3`:

1. Create a local `Simulation staging` (World, Item/Body registries, Plant
   Registry, organism registry, tuning, seed, tick, overlay).
2. `parse_world_section_v3` → staging World.
3. `parse_items_section_v3` → staging World.
4. `cross_validate_world_items_v3`.
5. `parse_plants_section_deferred_v3` → staging plants (structural, no tuning).
6. `parse_simulation_section_v3` → staging tuning, seed, tick, organisms.
7. `validate_ownership_v3` → Body/Organism and Item/Inventory ownership.
8. `validate_plants_state_v3` → full Plant registry + placement + restored
   tuning.
9. `rebuild_plant_overlay_v3` → staging overlay.
10. `out = std::move(staging)` only after every step succeeds.

The output unit is a `Simulation` containing World + Plants + overlay +
organisms + configuration. It is replaced atomically only at the final move.
Any failure returns before that assignment, so the caller's output is
unchanged.

The prior WORLD+ITEMS (1.2.4.2) and WORLD+ITEMS+PLANTS (1.2.4.3) helpers remain
unchanged and keep their tests.

## Error mapping

| Situation | Error |
|---|---|
| SIMULATION section size != 3104 | `SchemaMismatch` |
| Source `read == nullptr` | `InvalidSource` |
| Source EOS / short read | `Truncated` |
| Source I/O error | `IoError` |
| Invalid PhysiologyTuning | `InvalidOrganism` (v2 precedent) |
| Invalid FloraTuning | `InvalidFlora` |
| Invalid EnvironmentTuning / reserved | `SchemaMismatch` |
| Invalid organism slot/field/generation/count | `InvalidOrganism` |
| Free/Retired nonzero Uniform counter | `InvalidOrganism` |
| Body/Organism or Item/Inventory ownership | `InvalidOrganism` |
| Plant vs restored tuning mismatch | `InvalidFlora` |
| PLANTS registry/placement | `InvalidFlora` |
| WORLD/ITEMS errors | existing mappings (unchanged) |

No new `SnapshotError` value was introduced.

## Transactional failure matrix (all verified)

Each failure was injected after valid earlier sections, and the target
`Simulation` was compared before/after using `state_hash_v3` (covers world,
plants, overlay, organisms, seed, tick, tuning) plus deterministic
WORLD+ITEMS+PLANTS+SIMULATION reserialization.

| Failure | Test | Output unchanged |
|---|---|---|
| Malformed SIMULATION | `snapshot_v3_full_prefix_malformed_simulation` | yes |
| Truncated SIMULATION | `snapshot_v3_full_prefix_truncated_simulation` | yes |
| Source EOS during SIMULATION | `snapshot_v3_full_prefix_source_io_simulation` | yes |
| Source I/O during SIMULATION | `snapshot_v3_full_prefix_source_io_simulation` | yes |
| Invalid ownership | `snapshot_v3_full_prefix_invalid_ownership`, `..._ownership_joint_inventory_mutations` | yes |
| Invalid Plant/tuning combination | `snapshot_v3_full_prefix_invalid_tuning_plants` | yes |
| Invalid Free-slot Uniform counter | `snapshot_v3_full_prefix_invalid_inactive_counter` | yes |
| Overlay preservation on failure | `snapshot_v3_full_prefix_overlay_unchanged` | yes |

## Parser side effects

- No `World::create`, `World::stabilize`, simulation tick or RNG call.
- World cells/items/bodies are only written from the parsed payload into the
  local staging World.
- Overlay is rebuilt from the validated Plant Registry only.
- No public partial restore API is exposed; the new entry points are declared
  only in the test-only `tests/snapshot_v3_simulation_layout.h`.
