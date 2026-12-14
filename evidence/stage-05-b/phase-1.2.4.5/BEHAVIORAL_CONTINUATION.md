# Phase 1.2.4.5 — Behavioral Continuation

Mandatory behavioral regression: a session restored through the complete
Snapshot v3 path must behave identically to the continuously running reference.

## Fixture

- 32×32 world, all cells Empty, flora growth/regen set to 0 (valid tuning
  serialized and restored) so a tick changes tissue/biomass only by the bite.
- One organism in slot 0, generation 1, body 3×3 at `(7,9)`, energy 50000.
- One Plant (species 1, max biomass 63000, tissue 9000): Root (10,10) tissue 0,
  Stem (11,10), Leaf (12,10), Leaf (13,10).
- Controller slot 0 Bound to organism `{0,1}` with a schema-3 network:
  Input channel 34 (Q8.8 energy ratio, always positive) → Output channel 2
  (Move E) and Output channel 10 (Eat), weight 256 each.
- East probe = `(10,10)`, so the action resolves to the Plant.

## Controller affects the observed action

`snapshot_v3_behavioral_controller_affects_action`:

| Session | Controller | Plant biomass | Stem tissue | Energy |
|---|---|---:|---:|---:|
| Custom | input→E/Eat network | `27000 → 26750` | `9000 → 8750` | `50000 → 50490` |
| Control | default network (0 synapses) | `27000 → 27000` | `9000 → 9000` | lower than custom |

The custom network produces positive outputs on Output channels 2 and 10,
decodes to `{Move E, Eat}`, and consumes one 250-unit Plant bite. The default
network produces zero outputs, decodes to no action, and leaves the Plant
unchanged. This proves the controller state affects the observed action (the
test does not fabricate behavior; it uses the real `Network` evaluation and
`SimulationSession::tick`).

## Continuous vs restored

`snapshot_v3_behavioral_continuation`:

1. Build the reference session.
2. Full NWS3 container write, then `restore_full_v3` into a second session.
3. Before ticking: controller networks equal, simulation hash equal, session
   hash equal, simulation/organism/plant state and overlay equal.
4. Tick both sessions three times. After each tick compare:
   - controller state (all 32 slots, 128 neurons, 192 synapses, factory
     identity/seed),
   - simulation hash and session hash,
   - organism/Plant/tuning/tick state and overlay,
   - deterministic full-container reserialization bytes.

Results after three ticks (identical in both branches):

| Quantity | Value |
|---|---|
| Plant biomass | `27000 → 26250` (three 250-unit bites) |
| Stem/Leaf tissues | `8750` each |
| Uniform counter | `3` |
| Organism energy | identical in both branches |
| Body position | unchanged (Eat action, no Move) |

Because the action/target depends on the restored Uniform counter and the
restored controller network, identical outcomes demonstrate behavioral
continuation, not merely byte equality.
