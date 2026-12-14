# Phase 1.2.4.3 — Staging and Error Audit

## Joint staging pipeline

`nw::snapshot_v3_internal::parse_world_items_plants_sections_v3`:

1. Create a local `Simulation staging` (owns a World, Plant Registry, overlay
   and overlay scratch).
2. `parse_world_section_v3` → staging World.
3. `parse_items_section_v3` → staging World.
4. `cross_validate_world_items_v3`.
5. `parse_plants_section_v3` → staging Plant Registry (validates registry and
   placement against the already parsed WORLD + ITEMS).
6. `rebuild_plant_overlay_v3` → staging overlay.
7. `out = std::move(staging)` only after all steps succeed.

The caller's output unit is a `Simulation` that contains the World, Plant
Registry and overlay. It is replaced atomically only at the final assignment.
No public partial restore API is added; the entry points are test-only internal
declarations in `tests/snapshot_v3_plants_layout.h`.

This preserves the existing WORLD+ITEMS helper `parse_world_items_sections_v3`
unchanged; the new function is an additive orchestrator.

## Staging unit rationale

The Plant Registry lives in `Simulation` (not `World`), and the overlay is
derived inside `World`. A `Simulation` staging unit is therefore the minimal
container that can stage both atomically. It is a cold-path, PC-only staging
allocation (owner decision C4); it is not used by the simulation tick or MCU
hot path.

## Flora tuning scope

The PLANTS payload stores `max_biomass_milli` but not the `FloraTuning` table
(tuning is in the future SIMULATION section). In this phase the parser validates
against the staging `Simulation`'s `FloraTuning`, which is `kDefaultFloraTuning`
for every currently constructible runtime simulation (`Simulation::create` does
not change it). Cross-checking a non-default tuning carried by SIMULATION is
deferred to Phase 1.2.4.4, consistent with the scope boundary. The writer
validates against the actual source `Simulation` tuning.

## Validation rules

Writer preflight (before any sink call):

- `Simulation::plant_registry_is_valid()`:
  - Free: generation != `0xFFFFFFFF`, canonical inactive payload.
  - Retired: generation == `0xFFFFFFFF`, canonical inactive payload.
  - Active: generation 1..`0xFFFFFFFE`, `plant_is_valid` (species < 2, flags 0,
    `max_biomass == species.max_biomass`, `0 <= biomass <= max`, segment_count
    1..8, segment kind/flags/tissue, Root tissue 0, Stem/Leaf tissue in
    `1..max_segment_tissue`, unique cells within the plant, `cell_index <
    cell_count`, ≥1 Root and ≥1 Stem, Σtissue ≤ biomass), and
    `active_plants == Active count`.
- Const placement preflight: each Active segment base cell is Empty, has no
  body and no ground Item, and no two segments (across or within plants) share
  a cell.
- Validation failure returns `InvalidFlora` with zero sink bytes/calls.

Parser:

- `source.read == nullptr` → `InvalidSource`.
- `section_size != 2692` → `SchemaMismatch`.
- Staging World must already be valid → `InvalidWorld` otherwise.
- Reads `active_plants` and 32 slots field-by-field.
- `active_plants > 32` → `InvalidFlora`.
- Re-runs `plant_registry_is_valid()` and the placement preflight → `InvalidFlora`.
- Reads exactly the section size (`reader.offset() == section_size`) or
  `SchemaMismatch`.
- The overlay is not rebuilt inside the parser.

## Error mapping

| Situation | Error |
|---|---|
| Plant registry / plant field invalid | `InvalidFlora` |
| Plant placement conflict (Soil/body/Item/duplicate) | `InvalidFlora` |
| Plant overlay rebuild inconsistency | `InvalidFlora` |
| PLANTS source EOS / short read | `Truncated` |
| PLANTS source I/O error | `IoError` |
| PLANTS wrong section size | `SchemaMismatch` |
| Null source read | `InvalidSource` |
| WORLD/ITEMS errors | existing mappings (unchanged) |

No new `SnapshotError` value was introduced.

## Transactional failure matrix (all verified by tests)

| Failure | Test | `out` unchanged |
|---|---|---|
| WORLD malformed | existing `snapshot_v3_world_items_staging_errors` | yes |
| ITEMS malformed | existing `snapshot_v3_world_items_staging_errors` | yes |
| PLANTS malformed after valid WORLD/ITEMS | `snapshot_v3_joint_malformed_plants` | yes |
| PLANTS placement conflict | `snapshot_v3_joint_cross_section_conflicts` | yes |
| PLANTS truncated | `snapshot_v3_joint_truncated_plants` | yes |
| PLANTS source EOS | `snapshot_v3_joint_source_io_failure_plants` | yes |
| PLANTS source I/O error | `snapshot_v3_joint_source_io_failure_plants` | yes |

`out` unchanged is asserted with `SimulationTestAccess::state_hash_v3` (covers
world, plants and overlay) plus deterministic joint re-serialization of
WORLD+ITEMS+PLANTS.
