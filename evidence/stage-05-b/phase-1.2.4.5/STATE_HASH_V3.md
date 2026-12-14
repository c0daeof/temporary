# Phase 1.2.4.5 — `state_hash_v3` Contract

The final v3 hash is FNV-1a 64 with explicit little-endian integer encoding.
No pointers, addresses, padding or host memory layout are hashed.

## Combined session hash (`header.state_hash`, offset 92)

```
FNV1a64:
  u16 3                      // session hash schema version
  u8  initialized (0/1)
  u64 config.seed
  bytes 'S','I','M','U'
  u64 simulation_state_hash_v3
  bytes 'N','E','U','R'
  u64 controller_state_hash_v3
```

## Simulation sub-hash (`Simulation::state_hash_v3`)

Starts from the unchanged public `Simulation::state_hash()` (owner decision:
extend, do not replace), which is:

```
u64 World::state_hash()      // see below
u64 tick_count
for each of 21 PhysiologyTuning fields: u32 (signed two's-complement cast)
for organism slot 0..31:
  u8 state
  u32 generation
  if Active:
    u32 id.slot, u32 id.generation, u32 body.slot, u32 body.generation,
    u32 energy, max_energy, health, max_health, fatigue, max_fatigue,
    u64 age_ticks, u8 alive, u8 intent,
    4 × (u32 inventory slot, u32 inventory generation)
```

Then the v3 appendages (exact order):

```
for organism slot 0..31:
  if Active: u32 uniform_attempt_counter
u64 seed
FloraTuning:
  i32 bite_biomass_milli, i32 seed_viability_loss_per_tick_milli,
  u16 seed_germination_rate_q8, u8 species_count, u8 reserved,
  for species 0..1:
    i32 max_biomass, i32 max_segment_tissue, i32 growth_rate,
    i32 regen_rate, i32 nutrition_per_1000_biomass, u32 flags
EnvironmentTuning:
  u32 day_cycle_ticks, i32 temperature_base, i32 temperature_amplitude,
  i32 humidity_base, i32 humidity_amplitude, u32 precipitation_period,
  u16 precipitation_intensity, u16 reserved
for plant slot 0..31:
  u8 state
  u32 generation
  if Active:
    u8 species, u8 flags, u32 age_ticks, i32 biomass, i32 max_biomass,
    u8 segment_count,
    for i < segment_count: u32 cell_index, u8 kind, u8 flags, u16 tissue
```

Derived Plant overlay is **excluded** (owner decision). Derived Environment,
plant stage/edible, sensors and Desktop state are excluded. Free/Retired
Uniform counters are canonical 0 and are not mixed.

`World::state_hash()` (frozen v2 composition) is:

```
u32 width, height, cave.x, cave.y, cave.width, cave.height
cells row-major: u8
body slots 0..63: u8 state, u32 generation; if Active: u32 x,y,width,height
if item registry not pristine:
  bytes 'I','T','E','M'
  item slots 0..255: u8 state, u32 generation;
    if Active: u32 x, y, u8 carried, u8 category, u8 kind,
    u32 quantity, u32 unit_mass, u32 unit_nutrition, u32 freshness,
    u32 decay_per_tick
```

## Controller sub-hash (`NeuralController::state_hash_v3`)

```
FNV1a64:
  bytes 'N','C','T','R'
  u16 3
  u8 factory_kind     // 0 schema3 default, 1 schema2 default, 0xFF other
  u64 factory.seed
  for slot 0..31:
    u8 slot_index, u8 state, u32 organism.slot, u32 organism.generation,
    u16 active_neurons, u16 active_synapses, u64 topology_revision,
    u32 input_schema, u32 output_schema,
    for n 0..127: u16 id.slot, u16 id.generation, i16 bias, i16 output,
                  u8 kind, u8 activation, u8 channel, u8 flags,
    for s 0..191: u16 id.slot, u16 id.generation, u16 from.slot,
                  u16 from.generation, u16 to.slot, u16 to.generation,
                  i16 weight, u8 flags, u8 reserved
```

All capacity slots are included, preserving generation history. Public
`Simulation::state_hash()`, `SimulationSession::state_hash()` and
`NeuralController::state_hash()` semantics are unchanged (the new v3 hashes are
separate methods/internal helpers).

## Known vectors (GCC/Clang, 16×16, seed 7, default schema-3 factory)

Empty session:

| Value | Hash |
|---|---:|
| simulation | 17509710344365467020 |
| controller | 14499015686607328917 |
| session | 18314214409634354620 |

Bound session (input ch34 → output ch2/ch10, slot 0, organism {0,1}):

| Value | Hash |
|---|---:|
| simulation | 17509710344365467020 |
| controller | 5722310749754782394 |
| session | 4844478632590025774 |

These vectors are asserted by `snapshot_v3_hash_known_vectors`.

## Tests

`snapshot_v3_hash_equivalent_sessions`, `..._full_restore_preserves`,
`..._domain_sensitivity` (tick, seeds, three tunings, Active counter, organism
field, plant field, world cell, controller state/neuron/synapse),
`..._factory_identity`, `..._exclusions` (overlay, Free/Retired counters),
`..._known_vectors`.
