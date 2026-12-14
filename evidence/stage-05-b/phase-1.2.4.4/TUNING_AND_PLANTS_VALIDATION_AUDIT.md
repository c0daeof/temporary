# Phase 1.2.4.4 — Tuning and Plant Validation Audit

## Problem

PLANTS bytes precede SIMULATION in the frozen stream order. Phase 1.2.4.3
validated PLANTS against the staging Simulation's tuning, which is the default
tuning until SIMULATION is parsed. A non-default but valid FloraTuning would
therefore be rejected before it was known.

## Resolution (dependency-safe ordering)

The full-prefix parser uses this order:

`WORLD → ITEMS → WORLD/ITEMS cross-check → PLANTS (structural) →
SIMULATION (restores tuning) → ownership → full Plant/tuning validation →
overlay rebuild → atomic output assignment`

- `parse_plants_section_deferred_v3` reads the PLANTS slots and active count but
  performs no tuning-dependent validation. It still validates the section size,
  source errors, world precondition, slot reading and exact section length.
- `parse_simulation_section_v3` restores `PhysiologyTuning`, `FloraTuning`,
  `EnvironmentTuning`, seed, tick and organisms.
- `validate_plants_state_v3` then runs the full Core plant validator against the
  **restored** tuning: `Simulation::plant_registry_is_valid()` (species,
  `max_biomass == species.max_biomass`, tissue caps, generation, canonical
  slots, active count) plus the placement preflight.
- Overlay is rebuilt only after this succeeds.

The standalone Phase 1.2.4.3 `parse_plants_section_v3` is unchanged and still
validates immediately against the staging tuning, preserving the P/O tests.

## Tuning validation and error mapping

- `physiology_tuning_is_valid` → `InvalidOrganism` (preserves Snapshot v2
  mapping for invalid physiology tuning).
- `flora_tuning_is_valid` → `InvalidFlora` (flora configuration domain).
- `environment_tuning_is_valid` → `SchemaMismatch` (serialized configuration /
  reserved-field mismatch).
- Plant vs restored tuning mismatch → `InvalidFlora`.
- No new `SnapshotError` value was introduced.

## Evidence (tests)

- T1 default tuning round trip.
- T2 non-default but valid Physiology/Flora/Environment tuning round trip.
- T3 non-default FloraTuning set before `spawn_plant`; the Plant's
  `max_biomass` and tissue match the non-default species values, and the
  snapshot parses successfully with the restored tuning. Overlay references are
  correct and the Plant segment data is unchanged.
- T4/T5/T6 default snapshot (Plant `max_biomass = 24000`); the SIMULATION
  species-0 cap in the bytes is changed to `26000`. A default-only validator
  would accept the Plant, but the full-prefix parser rejects with
  `InvalidFlora`, proving the restored tuning is used. Output and overlay are
  unchanged.
- T7 overlay reconstruction after SIMULATION parsing matches the source.
- S12 invalid tuning values in the standalone SIMULATION writer/parser.
- R6 invalid Plant/tuning combination in the full-prefix pipeline.

No Flora tuning semantics, constants, PLANTS layout or biological behavior was
changed.
