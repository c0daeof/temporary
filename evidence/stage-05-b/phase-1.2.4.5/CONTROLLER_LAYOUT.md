# Phase 1.2.4.5 — CONTROLLER Layout

Section ID `0x4F43`; payload exactly **148384** bytes; 32 slots × **4637**
bytes. Explicit little-endian field serialization only; no `sizeof(struct)`,
`memcpy`, raw struct dump or implicit padding.

## Slot (base `slot*4637`)

| Field | Offset | Size |
|---|---:|---:|
| state | 0 | 1 (0 Empty, 1 Bound, 2 Failed) |
| organism.slot | 1 | 4 (u32) |
| organism.generation | 5 | 4 (u32) |
| active_neurons | 9 | 2 (u16) |
| active_synapses | 11 | 2 (u16) |
| topology_revision | 13 | 8 (u64) |
| input_schema | 21 | 4 (u32) |
| output_schema | 25 | 4 (u32) |
| neurons[128] | 29 | 1536 (128×12) |
| synapses[192] | 1565 | 3072 (192×16) |
| **end** | **4637** | |

## Neuron (12 B, base `slot*4637 + 29 + n*12`)

id.slot u16@0, id.generation u16@2, bias i16@4, output i16@6,
kind u8@8, activation u8@9, channel u8@10, flags u8@11.

## Synapse (16 B, base `slot*4637 + 1565 + s*16`)

id.slot u16@0, id.generation u16@2, from.slot u16@4, from.generation u16@6,
to.slot u16@8, to.generation u16@10, weight i16@12, flags u8@14,
reserved u8@15.

## Arithmetic

```
29 + 128*12 + 192*16 = 29 + 1536 + 3072 = 4637
32 * 4637 = 148384
```

Compile-time assertions in `core/src/snapshot.cpp` enforce the slot and section
sizes and the neuron/synapse capacities.

## Schema and factory

- Empty/Failed slots: schema `(1,1)`.
- Bound slots: `(2,2)` or `(3,3)`; schema 1 Bound is rejected.
- Default schema 3 network = 80 input + 14 output = 94 neurons; 34 spare
  neuron slots.
- Old schema 2 default = 64 input + 14 output = 78 neurons.
- Factory identity is header-owned (not in the CONTROLLER payload):
  - `factory_kind = 0` → schema-3 default factory (`build_default_network`)
  - `factory_kind = 1` → schema-2 historical default factory
    (`build_default_network_schema2`)
  - other kinds → `UnsupportedFactory`.
- `header.factory_seed` is the controller factory seed.
- `header.config_seed` is the simulation/session seed.

## Canonical unused records

- Unused neuron: `id.slot=0xFFFF`, bias/output/channel/flags zero, kind Hidden,
  activation Identity; `id.generation` may be any value (history preserved).
- Unused synapse: `id.slot=0xFFFF`, from/to `{0xFFFF,0}`, weight/flags/reserved
  zero; `id.generation` may be any value (history preserved).

The writer writes all 128 neuron and 192 synapse records including unused
capacity, so generation history round-trips exactly.

## Size verification

`CONTROLLER=148384`. Other frozen sizes unchanged: WORLD `1364+C`, ITEMS
`9732`, PLANTS `2692`, SIMULATION `3104`, CONTROLLER `148384`, no-FUNGI total
`165552+C` (max `1214128`, 256×128 `198320`), with-FUNGI `170192+C`.
