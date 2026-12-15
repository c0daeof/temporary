# Stage 06.2-A — Production Neural Network Design (Factory ID 0)

Baseline: branch `main`, HEAD `8501debd7c1ed1c3336169028b54204286178a40`.
This document is a **design only**. It changes no production code, tests, public
headers, binary layouts, Snapshot v3, hash or build configuration.

Every output value, hidden-state statement and decoded action in §5 was verified
against the real Core sources `core/src/neural_network.cpp` and
`core/src/neural_io.cpp` with a temporary program outside the repository (not
committed and not part of the deliverable).

---

## 1. Source-verified neural interface

### 1.1 Schema, capacities and value format

Sources: `core/include/neuralworld/neural_network.h`,
`core/include/neuralworld/neural_io.h`, `core/include/neuralworld/sensors.h`,
`core/src/neural_network.cpp`, `core/src/neural_io.cpp`,
`core/src/sensors.cpp`.

- C++17, fixed arrays, no heap allocation in evaluation.
- `kMaxNeuronsPerNetwork = 128`, `kMaxSynapsesPerNetwork = 192`
  (`neural_network.h:12-13`).
- Schema 3: 80 input channels, 14 output channels
  (`kSchema3InputChannels = 80`, `kSchema3OutputChannels = 14`,
  `neural_network.h:19-20`).
- `Network` cells are integer only:
  - `NeuralWeight` / `NeuralValue` are `std::int16_t` Q8.8
    (`neural_network.h:35-36`).
  - Weight and bias range: `[-1024, 1024]` (4.0 in Q8.8)
    (`kMaxWeightQ8_8`, `kMaxBiasQ8_8`, `neural_network.h:32-33`).
  - `kActionThresholdQ8_8 = 64` exists in the header, but
    `decode_action` does **not** use it; decoding uses raw `> 0`.
- Allowed runtime activations: `Identity` and `Relu` (`activate`,
  `neural_network.cpp:151-175`). `TanhApprox`/`SigmoidApprox` return 0 and are
  rejected by `Network::validate`.
  - `Identity`: clamp to `[-256, 256]`.
  - `Relu`: clamp to `[0, 256]`.
- `Network::evaluate` (`neural_network.cpp:387-488`):
  1. Rejects any input value outside `[-256, 256]`.
  2. Initializes accumulators of active non-Input neurons to `bias_q8_8`.
  3. Walks synapses in ascending slot order. For each active enabled synapse:
     source value is current input for an Input neuron; for any other source it
     is **the source neuron's persistent `output_q8_8` from the previous
     evaluation**. Contribution is `q8_mul(weight, source_value)`; accumulation
     is saturating at `±1,048,576` (`q8_add_sat`).
  4. Computes `next_output = activate(activation, clamp_accum(accum))` for active
     non-Input neurons.
  5. Validates output neuron channels `< 14` before committing.
  6. Commits `output_q8_8` for all active non-Input neurons and writes Output
     neurons into `NeuralOutputs`.
- Exact Q8.8 helpers (`neural_network.cpp:121-149`):
  - `q8_mul(a,b) = (a*b + 128)/256` for non-negative product, otherwise
    `(a*b - 128)/256` (C++ signed division truncates toward zero).
  - `q8_add_sat` clamps to `[-1,048,576, 1,048,576]`.
  - `clamp_accum` clamps the same range.
- `validate` (`neural_network.cpp:510-...`): schema pair (1,1)/(2,2)/(3,3),
  active record counts, slot/generation IDs, channels, activation, bias/weight
  ranges, flags, duplicate channels/connections, Input has no incoming synapse,
  endpoints active.

### 1.2 Input channels (schema 3, 80 channels)

`encode_sensors` (`neural_io.cpp:42-125`) maps `Sensors` to `NeuralInputs`.
Values are Q8.8 `0`/`256` for binary flags and `0..256` for ratios/normalized
values. `ratio_q8_8` (`neural_io.cpp:12-26`) rounds `(value*256 + max/2)/max`
and clamps to 256.

| Channel(s) | Source / meaning | Encoding |
|---|---|---|
| 0..7 | terrain OOB per direction N,NE,E,SE,S,SW,W,NW | 256 if OOB, else 0 |
| 8..15 | terrain Soil per direction | 256 if Soil, else 0 |
| 16..23 | neighbour body per direction | 256 if another body, else 0 |
| 24 | `supported` (3 cells below solid) | 256 or 0 |
| 25..33 | `last_intent` one-hot: None, N, NE, E, SE, S, SW, W, NW | 256 or 0 |
| 34 | energy / max_energy | Q8.8 ratio 0..256 |
| 35 | health / max_health | Q8.8 ratio 0..256 |
| 36 | fatigue / max_fatigue | Q8.8 ratio 0..256 |
| 37 | carried_mass / max_carry_mass | Q8.8 ratio 0..256 |
| 38 | carried_items / 4 (`kInventoryCapacity`) | Q8.8 ratio 0..256 |
| 39 | reserved constant | 0 |
| 40..47 | `item_present` per direction | 256 or 0 |
| 48..55 | `item_is_food` per direction | 256 or 0 |
| 56..63 | `item_freshness` per direction | sensor `(freshness*255+500)/1000`, then `round(v*256/255)` |
| 64..71 | `plant_present` (live segment, incl. Root) per direction | 256 or 0 |
| 72..79 | `plant_edible` (non-Root, available > 0, normalized 0..255) | sensor `round(available*255/max_tissue)`, then `round(v*256/255)` |

Sensor probe positions (`sensors.cpp:87-90,145-148`): body center
`(body.x+1, body.y+1) + 2*direction`, same eight directions as movement probes.

`sensors.cpp` also carries `body_x`, `body_y`, `age_ticks`, `alive`; these have
no input channels and are not encoded.

Plant sensor availability: the simulation overload
`gather_sensors(const Simulation&, ...)`, `sensors.cpp:132-197`, is the one
called by `Simulation::tick`; it fills `plant_present` and `plant_edible`.
`plant_edible` is nonzero only for non-Root segments with remaining tissue > 0
and `available = min(biomass, remaining_tissue) > 0`.

Core placement invariants relevant to this design:

- Items are placed only on `CellType::Empty`, not on a body, item, or flora
  overlay (`World::add_item`, `world.cpp:411-440`).
- All plant segments are spawned/grown only on `CellType::Empty` cells
  (`Simulation::spawn_plant`, `simulation.cpp:558-706`; growth placement checks
  `cell == Empty` and empty overlay).
- Body placement requires all 3×3 destination cells Empty, in bounds, no item,
  no flora overlay, no other body (`World::can_place_body`, `world.cpp:541-575`).

Therefore an actual food item or edible plant segment at a probe has terrain
Empty, no neighbour body, and exactly one blocking flag:
`item_present = 1` (food item) or `plant_present = 1` (plant segment).

### 1.3 Output channels (schema 3, 14 channels)

`decode_action` (`neural_io.cpp:127-164`):

| Output channel(s) | Meaning | Decode |
|---|---|---|
| 0,1,2,3,4,5,6,7 | MoveDir N, NE, E, SE, S, SW, W, NW | unique positive maximum among 0..8 |
| 8 | MoveDir None (explicit no movement) | selected only if unique positive maximum; `move` stays None if `best_channel == 8` |
| 9,10,11,12,13 | ActionKind Move (0), Eat (1), Pickup (2), Drop (3), Rest (4) | unique positive maximum among 9..13 |
| default action | when no action channel has a positive unique maximum | `ActionCommand.action = ActionKind::Move` (0) |
| default movement | when no movement channel has a positive unique maximum | `ActionCommand.move = MoveDir::None` |

Tie-breaking:
- `best` starts at channel 0; each later channel strictly greater resets
  `best`, `best_channel` and `best_count=1`; equal to `best` increments
  `best_count`.
- Movement is selected only if `best > 0 && best_count == 1 &&
  best_channel != 8`.
- Action is selected only if `best_action > 0 && best_action_count == 1`;
  otherwise the default `Move` remains.
- Thus identical maximal positive values in two movement directions produce
  `move = None`; all non-positive movement values produce `move = None`.

Action semantics in Core:
- `move_phase` (`simulation.cpp:980-1070`, call at `1350+`) moves only when
  `commands[i].action == ActionKind::Move`; it sets `organism.intent` and moves
  the body by 1 cell if `can_place_body` accepts it.
- Interaction (`simulation.cpp:1453+`) handles Eat/Pickup/Drop/Rest in
  ascending slot order. Eat uses `commands[i].move` as probe direction
  (`tx = body.x + 1 + 2*dx`, etc., `simulation.cpp:1486-1491`) and does **not**
  move the body. A network selecting `{move=E, action=Eat}` eats east and does
  not move.
- Ground Item Food has priority over carried Food for Eat; Plant Eat is
  attempted if no item food was consumed (`simulation.cpp:1493-1650`).
- Eat with `move = None` cannot target ground food/plant; it can still eat
  carried food if present; otherwise it increments the attempt counter and is
  a no-op.

### 1.4 Temporal semantic constraint

Because non-Input synapse sources read `source.output_q8_8` from the previous
evaluation, any Hidden neuron feeding an Output adds a one-evaluation delay
(and longer chains add more). Input-to-Output synapses act in the same
evaluation. The proposed design uses **no Hidden neurons** and **no synapses
from Output neurons**, so evaluation is a pure function of current encoded
inputs. This is deliberate: a Hidden food detector would delay the Eat target
by at least one tick, during which a default Move could leave the probe cell.

### 1.5 Current factory baseline

`core/src/neural_factory.cpp:8-57`:
- `build_default_network` (factory ID 0) builds schema 3: 80 Input + 14 Output
  neurons with bias 0, Identity activation, **0 synapses**; ignores
  `NetworkBuildContext.seed` and organism.
- `build_default_network_schema2` (factory ID 1) builds schema 2: 64 Input + 14
  Output, 78 neurons, 0 synapses; must remain unchanged.
- `NeuralController` lazily binds/builds on first decide; session creation
  accepts only these two factory functions (`simulation_session.cpp:37-70`)
  and save/restore factory IDs 0/1 are frozen.

---

## 2. Proposed topology

### 2.1 Counts and structure

| Property | Value |
|---|---|
| Input neurons | 80 (channels 0..79) |
| Hidden neurons | **0** |
| Output neurons | 14 (channels 0..13) |
| Total active neurons | 94 (same as current schema-3 default; 34 slots remain free) |
| Synapses | **50** (capacity 192) |
| Input neuron activation | Identity, bias 0 |
| Output neuron activation | Identity, bias 0 for all 14 |
| Output neuron biases | all 0 (default exploration comes from input `supported` synapses, not output bias) |
| Synapse flags | enabled (`kSynapseFlagEnabled`), other flags/reserved 0 |
| Schema pair | (3, 3) |
| Factory ID | 0 (`build_default_network`); no new factory identity |
| Context seed/organism usage | none; topology/weights fixed and independent of seed/id |

### 2.2 Design policy realized entirely by weights

1. **Default exploration**: when `supported = 1` (standing supported), input
   channel 24 drives movement outputs E (+3), W (+2), N (+1). With no food and
   all probes open, the unique positive maximum selects **Move E**. If E is
   blocked, W (2) wins; if E and W are blocked, N (1) wins; if N/E/W are all
   blocked, no positive movement output remains → `move = None` / neutral.
2. **Obstacle suppression**: for the three preferred directions N, E, W only,
   all five blocking sensor channels (OOB, Soil, neighbour body, item_present,
   plant_present) are wired to that direction's movement output with weight
   `-b_d` (`b_N=1, b_E=3, b_W=2`). Thus a single blocker cancels the supported
   contribution of that preferred direction; multiple blockers make it
   negative. Other directions have no bias and no obstacle synapses; without
   food their output is 0 and they are never selected.
3. **Food targeting (direction)**: for all eight directions, `item_is_food`
   channels 48..55 drive movement outputs with distinct positive weights
   (E 160 > W 156 > N 152 > SE 148 > NE 144 > S 140 > SW 136 > NW 132), and
   `plant_edible` channels 72..79 drive movement outputs with weight 1024.
   Because item/plant presence also activates exactly one blocker on a
   preferred direction, the `+b_d` supported term and the `-b_d` blocker term
   cancel, leaving the food contribution itself in that preferred direction.
   Minimum encoded plant value (encoded 1) contributes `4` (1024·1/256), which
   exceeds the maximum non-food exploration output (3).
4. **Eat action**: the same eight `item_is_food` and eight `plant_edible`
   channels drive output channel 10 (ActionKind Eat) with weight 128 each.
   Whenever any food/edible sensor is active, channel 10 is positive and
   unique among action channels (9, 11, 12, 13 have no synapses, bias 0), so
   `decode_action` selects `ActionKind::Eat`. With no food, all action channels
   are 0 and the default `ActionKind::Move` applies.
5. **Choice of Move vs Eat**: movement channels 0..7 select the direction;
   action channel 10 selects Eat. Core executes Eat toward that direction
   without moving. When no food is present, action defaults to Move and the
   direction is the exploration/fallback direction.

No external rule outside the network chooses actions; all thresholds,
preferences, inhibition and action selection are these fixed integer synapses
plus the unchanged `decode_action`.

### 2.3 Used inputs (32 distinct channels)

| Input channel(s) | Role in this network |
|---|---|
| 24 | `supported` → E (+3), W (+2), N (+1) |
| 48..55 | `item_is_food` per direction → movement output + Eat output |
| 72..79 | `plant_edible` per direction → movement output + Eat output |
| 0, 2, 6 | terrain OOB for N, E, W → negative blocker weights |
| 8, 10, 14 | terrain Soil for N, E, W → negative blocker weights |
| 16, 18, 22 | neighbour body for N, E, W → negative blocker weights |
| 40, 42, 46 | `item_present` for N, E, W → negative blocker weights |
| 64, 66, 70 | `plant_present` for N, E, W → negative blocker weights |

### 2.4 Unused inputs (48 distinct channels)

All remaining channels have no synapses:
- OOB for NE, SE, S, SW, NW: 1, 3, 4, 5, 7.
- Soil for NE, SE, S, SW, NW: 9, 11, 12, 13, 15.
- Neighbour body for NE, SE, S, SW, NW: 17, 19, 20, 21, 23.
- Entire `last_intent` one-hot group: 25..33.
- Energy, health, fatigue, carried mass, carried items: 34, 35, 36, 37, 38.
- Reserved constant: 39.
- `item_present` for NE, SE, S, SW, NW: 41, 43, 44, 45, 47.
- `item_freshness` all directions: 56..63.
- `plant_present` for NE, SE, S, SW, NW: 65, 67, 68, 69, 71.

Note: in normal current-Stage-04/05 ticks, `last_intent` one-hot channel 25 or
26..33 is active, and energy/health/fatigue ratios are often active, but they
have no synapses and therefore cannot change outputs.

### 2.5 Hidden neurons

| Hidden neuron | Purpose | Bias | Activation | Incoming/outgoing |
|---|---|---|---|---|
| (none) | No Hidden neurons are used in Stage 06.2-A design. | — | — | — |

### 2.6 Used and unused outputs

Used: 0..7 (movement directions), 10 (Eat).
Unused (no synapses, bias 0 → always 0): 8 (MoveDir None), 9 (ActionKind Move),
11 (Pickup), 12 (Drop), 13 (Rest).

---

## 3. Complete synapse table

Slots: Input slot = input channel (0..79); Output slot = 80 + output channel
(slots 80..93 for channels 0..13). All weights are raw Q8.8 integers. All
synapses have `flags = kSynapseFlagEnabled`. Factory creation order is the
order below (deterministic).

### 3.1 Default exploration: `supported` (input channel 24)

| # | From input (slot/channel) | To output (slot/channel) | Weight | Purpose |
|---|---|---|---|---|
| 1 | 24 / supported | 86 / channel 6 (W) | +2 | second preference |
| 2 | 24 / supported | 82 / channel 2 (E) | +3 | first preference |
| 3 | 24 / supported | 80 / channel 0 (N) | +1 | third preference |

### 3.2 Item Food direction: `item_is_food` (input channels 48..55)

| # | From input slot / channel | To output slot / channel | Weight |
|---|---|---|---|
| 4 | 48 / item_is_food[N] | 80 / move N | +152 |
| 5 | 49 / item_is_food[NE] | 81 / move NE | +144 |
| 6 | 50 / item_is_food[E] | 82 / move E | +160 |
| 7 | 51 / item_is_food[SE] | 83 / move SE | +148 |
| 8 | 52 / item_is_food[S] | 84 / move S | +140 |
| 9 | 53 / item_is_food[SW] | 85 / move SW | +136 |
| 10 | 54 / item_is_food[W] | 86 / move W | +156 |
| 11 | 55 / item_is_food[NW] | 87 / move NW | +132 |

### 3.3 Edible plant direction: `plant_edible` (input channels 72..79)

| # | From input slot / channel | To output slot / channel | Weight |
|---|---|---|---|
| 12 | 72 / plant_edible[N] | 80 / move N | +1024 |
| 13 | 73 / plant_edible[NE] | 81 / move NE | +1024 |
| 14 | 74 / plant_edible[E] | 82 / move E | +1024 |
| 15 | 75 / plant_edible[SE] | 83 / move SE | +1024 |
| 16 | 76 / plant_edible[S] | 84 / move S | +1024 |
| 17 | 77 / plant_edible[SW] | 85 / move SW | +1024 |
| 18 | 78 / plant_edible[W] | 86 / move W | +1024 |
| 19 | 79 / plant_edible[NW] | 87 / move NW | +1024 |

### 3.4 Blocking suppression for preferred directions N (b=1), E (b=3), W (b=2)

| # | From input slot / channel | To output slot / channel | Weight |
|---|---|---|---|
| 20 | 0 / terrain OOB[N] | 80 / move N | -1 |
| 21 | 8 / terrain Soil[N] | 80 / move N | -1 |
| 22 | 16 / neighbour_body[N] | 80 / move N | -1 |
| 23 | 40 / item_present[N] | 80 / move N | -1 |
| 24 | 64 / plant_present[N] | 80 / move N | -1 |
| 25 | 2 / terrain OOB[E] | 82 / move E | -3 |
| 26 | 10 / terrain Soil[E] | 82 / move E | -3 |
| 27 | 18 / neighbour_body[E] | 82 / move E | -3 |
| 28 | 42 / item_present[E] | 82 / move E | -3 |
| 29 | 66 / plant_present[E] | 82 / move E | -3 |
| 30 | 6 / terrain OOB[W] | 86 / move W | -2 |
| 31 | 14 / terrain Soil[W] | 86 / move W | -2 |
| 32 | 22 / neighbour_body[W] | 86 / move W | -2 |
| 33 | 46 / item_present[W] | 86 / move W | -2 |
| 34 | 70 / plant_present[W] | 86 / move W | -2 |

### 3.5 Eat action output: output channel 10 (slot 90)

| # | From input slot / channel | To output slot / channel | Weight |
|---|---|---|---|
| 35 | 48 / item_is_food[N] | 90 / Eat | +128 |
| 36 | 49 / item_is_food[NE] | 90 / Eat | +128 |
| 37 | 50 / item_is_food[E] | 90 / Eat | +128 |
| 38 | 51 / item_is_food[SE] | 90 / Eat | +128 |
| 39 | 52 / item_is_food[S] | 90 / Eat | +128 |
| 40 | 53 / item_is_food[SW] | 90 / Eat | +128 |
| 41 | 54 / item_is_food[W] | 90 / Eat | +128 |
| 42 | 55 / item_is_food[NW] | 90 / Eat | +128 |
| 43 | 72 / plant_edible[N] | 90 / Eat | +128 |
| 44 | 73 / plant_edible[NE] | 90 / Eat | +128 |
| 45 | 74 / plant_edible[E] | 90 / Eat | +128 |
| 46 | 75 / plant_edible[SE] | 90 / Eat | +128 |
| 47 | 76 / plant_edible[S] | 90 / Eat | +128 |
| 48 | 77 / plant_edible[SW] | 90 / Eat | +128 |
| 49 | 78 / plant_edible[W] | 90 / Eat | +128 |
| 50 | 79 / plant_edible[NW] | 90 / Eat | +128 |

Total: 3 + 8 + 8 + 15 + 16 = **50 synapses**.

No synapses target outputs 8, 9, 11, 12, 13; no Output neuron is a synapse
source; there are no Hidden neurons.

---

## 4. Exact integer weights

All values are raw Q8.8 integers accepted by `add_synapse` (range
`[-1024, 1024]`); there are no fractional or runtime-computed weights.

| Weight group | Values (raw Q8.8) | Derived contribution with Core `q8_mul` |
|---|---|---|
| Exploration from `supported` (value 256) | +3 (E), +2 (W), +1 (N) | `q8_mul(w,256) = w` |
| Item food → movement (value 256) | +152 (N), +144 (NE), +160 (E), +148 (SE), +140 (S), +136 (SW), +156 (W), +132 (NW) | `= weight` |
| Edible plant → movement (value v=1..256) | +1024 all 8 directions | `q8_mul(1024,v) = 4*v` |
| Blockers on N (value 256) | −1 each (5 channels) | `q8_mul(-1,256) = -1` |
| Blockers on E (value 256) | −3 each (5 channels) | `q8_mul(-3,256) = -3` |
| Blockers on W (value 256) | −2 each (5 channels) | `q8_mul(-2,256) = -2` |
| Item food → Eat (value 256) | +128 each (8 directions) | `= 128` |
| Edible plant → Eat (value v=1..256) | +128 each (8 directions) | `q8_mul(128,v) = round(v/2)` (v=1 → 1) |

Output activation `Identity` clamps final outputs to `[-256, 256]`. Output
channel 10 sums Eat contributions and clamps to 256. All neuron biases are 0.
All neuron activations are `Identity`. Max raw accumulators in this network
(e.g., 1024 + 3 − 3) are far below the ±1,048,576 accumulator clamp; only the
final activation clamp at ±256 is reachable.

---

## 5. Exact calculations for required scenarios

### 5.1 Conventions and exact formulas

Base sensors unless stated otherwise:
- terrain all Empty, no neighbour bodies/items/plants;
- `supported = 1`;
- `last_intent = MoveDir::None`;
- energy/health/fatigue/carried = 0.

Base encoded nonzero channels: `24=256` (`supported`) and `25=256`
(`last_intent None`; no synapses). All other base channels 0.

Empty-item/empty-plant scenarios:
- "item food in direction d": `item_present[d]=1`, `item_is_food[d]=1`,
  `item_freshness[d]=255`; encoded active channels include `40+d=256`,
  `48+d=256`, `56+d=256`.
- "edible plant in direction d with sensor value 255": `plant_present[d]=1`,
  `plant_edible[d]=255`; encoded `64+d=256`, `72+d=256` (255 maps to 256).
- Edible plant sensor value `1` encodes to channel `72+d = 1`.

For directions N (d=0), E (d=2), W (d=6), with b_N=1, b_E=3, b_W=2:

```text
out_d = b_d * [supported] + itemMove[d] * [item_food_d]
        + 4 * encoded_plant_edible[d]
        - b_d * (OOB_d + Soil_d + body_d + item_present_d + plant_present_d)
```

For other directions (NE, SE, S, SW, NW):

```text
out_d = itemMove[d] * [item_food_d] + 4 * encoded_plant_edible[d]
```

Eat output channel 10:

```text
out_10 = sum over d (128 * [item_food_d] + q8_mul(128, encoded_plant_edible[d]))
```

(Output activation then clamps each output to `[-256, 256]`.)

All output vectors below are `[ch0..ch13]` =
`[N, NE, E, SE, S, SW, W, NW, None, Move, Eat, Pickup, Drop, Rest]`.
Hidden neurons: none in every case; hidden delay: none in every case.

### 5.2 Scenario 1 — food ahead (N item food)

Active encoded inputs: `24=256, 25=256, 40=256, 48=256, 56=256`.
(Note: `item_present[N]=1` is both a blocker on N and the food presence flag.)

- `out_N = 1 (supported) + 152 (item N) - 1 (item_present N) = 152`
- `out_E = 3`, `out_W = 2`, all other movement outputs 0.
- `out_10 = 128`.
- Raw outputs: `[152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0]`.
- `decode_action`: movement max N=152 unique; action max Eat=128 unique →
  **move = N, action = Eat**.
- Hidden values/delay: none; immediate.

### 5.3 Scenario 2 — food left (W item food, facing N)

Active inputs: `24=256, 25=256, 46=256, 54=256, 62=256` (`item_present[W]`,
`item_is_food[W]`, freshness W).

- `out_W = 2 + 156 - 2 = 156`; `out_E = 3`; `out_N = 1`.
- Outputs: `[1, 0, 3, 0, 0, 0, 156, 0, 0, 0, 128, 0, 0, 0]`.
- Decode: **move = W, action = Eat**.
- Hidden values/delay: none; immediate.

### 5.4 Scenario 3 — food right (E item food)

Active inputs: `24=256, 25=256, 42=256, 50=256, 58=256`.

- `out_E = 3 + 160 - 3 = 160`; `out_W = 2`; `out_N = 1`.
- Outputs: `[1, 0, 160, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0]`.
- Decode: **move = E, action = Eat**.
- Hidden values/delay: none; immediate.

### 5.5 Scenario 4 — edible plant ahead (N, full tissue)

Sensor: `plant_present[N]=1`, `plant_edible[N]=255` (encodes to `72=256`).
Active inputs: `24=256, 25=256, 64=256, 72=256`.

- Plant contribution: `q8_mul(1024, 256) = 1024`.
- `out_N = 1 + 1024 - 1 (plant_present N) = 1024` → Identity clamp **256**.
- `out_E = 3`, `out_W = 2`.
- `out_10 = q8_mul(128,256) = 128`.
- Outputs: `[256, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0]`.
- Decode: **move = N, action = Eat**.
- Hidden values/delay: none; immediate.

**4b — minimum edible sensor value:** sensor `plant_edible[N]=1` encodes to
`72=1`; `q8_mul(1024,1) = 4`; `out_N = 1 + 4 - 1 = 4`; `out_10 = q8_mul(128,1)
= 1`; outputs `[4, 0, 3, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0]` → **move = N, action
= Eat**. Thus any nonzero encoded edible plant beats the default open-space
maximum 3.

### 5.6 Scenario 5 — edible plant to the side (W, full tissue)

Sensor: `plant_present[W]=1`, `plant_edible[W]=255` (encoded `70=256`,
`78=256`). Active inputs: `24=256, 25=256, 70=256, 78=256`.

- `out_W = 2 + 1024 - 2 = 1024` → clamp **256**; `out_E = 3`; `out_N = 1`.
- `out_10 = 128`.
- Outputs: `[1, 0, 3, 0, 0, 0, 256, 0, 0, 0, 128, 0, 0, 0]`.
- Decode: **move = W, action = Eat**.
- Hidden values/delay: none; immediate.

### 5.7 Scenario 6 — no food

Active inputs: `24=256, 25=256` only.

- `out_N = 1 + 0 - 0 = 1`; `out_E = 3` (`supported`); `out_W = 2`.
- All other movement outputs 0; all action outputs 0.
- Outputs: `[1, 0, 3, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]`.
- Decode: unique positive max E=3 → **move = E, action = Move** (action
  channel 10 is 0, so default ActionKind Move applies).
- Hidden values/delay: none; immediate.

### 5.8 Scenario 7 — several directions with identical signal

**7a — equal item food in N and W:**
Active inputs: `24=256, 25=256, 40=256, 46=256, 48=256, 54=256, 56=256,
62=256`.

- `out_N = 1 + 152 - 1 = 152`
- `out_W = 2 + 156 - 2 = 156`
- `out_E = 3`; `out_10 = 128 + 128 = 256`.
- Outputs: `[152, 0, 3, 0, 0, 0, 156, 0, 0, 0, 256, 0, 0, 0]`.
- Decode: unique max W=156 → **move = W, action = Eat**. The direction-specific
  item weights break the equal-sensor tie in favor of the item priority order
  E(160) > W(156) > N(152) > SE(148) > NE(144) > S(140) > SW(136) > NW(132).

**7b — equal full edible plant in N and W:**
Active inputs: `24=256, 25=256, 64=256, 70=256, 72=256, 78=256`.

- `out_N = 1 + 1024 - 1 = 1024` → clamp 256.
- `out_W = 2 + 1024 - 2 = 1024` → clamp 256.
- `out_E = 3`; `out_10 = 128 + 128 = 256`.
- Outputs: `[256, 0, 3, 0, 0, 0, 256, 0, 0, 0, 256, 0, 0, 0]`.
- Decode: N=256 and W=256 are tied for maximum (`best_count = 2`), so
  **move = None**; action = **Eat** (unique positive 256 on channel 10).
- In Core, `{move=None, action=Eat}` cannot target ground food/plant (no
  direction); with no carried food it is a no-op (attempt counter increments).
  Hidden values/delay: none. This is the honest consequence of the fixed
  `decode_action` tie rule and ±256 saturation on plant inputs; see §9.

### 5.9 Scenario 8 — obstacle in the chosen direction

**8a — default chosen E blocked by Soil:**
Sensor: terrain Soil at E → encoded `10=256`. Active inputs: `10=256, 24=256,
25=256`.

- `out_E = 3 - 3 = 0` (blocker cancels supported); `out_W = 2`; `out_N = 1`.
- Outputs: `[1, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]`.
- Decode: **move = W, action = Move** (fallback to second preference W).

**8b — E blocked by Soil and W blocked by neighbour body:**
Encoded `10=256` (Soil E), `22=256` (neighbour_body W); inputs `10=256,22=256,
24=256,25=256`.

- `out_E = 3 - 3 = 0`; `out_W = 2 - 2 = 0`; `out_N = 1`.
- Outputs: `[1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]`.
- Decode: **move = N, action = Move**.

**8c — E, W and N all blocked:**
Encoded `0=256` (OOB N), `10=256` (Soil E), `22=256` (body W);
inputs `0=256,10=256,22=256,24=256,25=256`.

- `out_N = 1 - 1 = 0`; `out_E = 3 - 3 = 0`; `out_W = 2 - 2 = 0`; all others 0.
- Outputs: `[0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]`.
- Decode: no positive movement → **move = None, action = Move** (neutral
  no-op).
- Hidden values/delay: none in all three.

Note: obstacle synapses exist only for preferred directions N/E/W. Other
directions have no positive exploration output, so their blocked state does not
matter when no food is present. If food is present in a non-preferred
direction, target-Eat still selects that direction and Core does not move.

### 5.10 Scenario 9 — no valid Move, but Eat is available

Sensors: food item at E (`item_present[E]=1`, `item_is_food[E]=1`), and all
other probes blocked; encoded active inputs from the verification case:
`7=256` (OOB NW), `8=256` (Soil N), `9=256` (Soil NE), `12=256` (Soil S),
`13=256` (Soil SW), `14=256` (Soil W), `19=256` (body SE), `24=256` (supported),
`25=256` (last_intent None), `42=256` (item_present E), `50=256` (item_is_food
E), `58=256` (freshness E).

- Physically no Move is possible (all destination regions blocked; E has an
  item in the way, so even Move E is rejected by `can_place_body`).
- `out_E = 3 + 160 - 3 = 160`; `out_N = 1 - 1 (Soil N) = 0`;
  `out_W = 2 - 2 (Soil W) = 0`; all other movement outputs 0.
- `out_10 = 128`.
- Outputs: `[0, 0, 160, 0, 0, 0, 0, 0, 0, 0, 128, 0, 0, 0]`.
- Decode: **move = E, action = Eat**.
- Core behavior: action is Eat, so `move_phase` does not move the body; Eat
  probes the cell `center + 2*E` and consumes the ground food / plant segment
  there. Thus Eat succeeds even though no Move is valid.
- Hidden values/delay: none; immediate.

### 5.11 Scenario 10 — repeated ticks with unchanged sensors

Inputs are scenario 1 (food N): `24=256,25=256,40=256,48=256,56=256`.
Calling the real `Network::evaluate` three times consecutively with the same
input yields identical results each time:

```text
eval1: [152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0] -> move=N action=Eat
eval2: [152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0] -> move=N action=Eat
eval3: [152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0] -> move=N action=Eat
```

Reason: 0 hidden neurons and no Output-as-source synapses; persistent
`output_q8_8` is written but never read by any synapse. Hidden delay: none.

### 5.12 Scenario 11 — one sensor change

**Before (no food, open, supported):**
Inputs `24=256, 25=256`.
Outputs: `[1, 0, 3, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]` → **move = E, action = Move**.

**After (add item food at N):**
Inputs `24=256, 25=256, 40=256, 48=256, 56=256`.
Outputs: `[152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0]` → **move = N, action = Eat**.

The changed sensor takes effect on the very next `evaluate`; no hidden-state lag.
Hidden values/delay: none.

### 5.13 Scenario 12 — one synapse weight change

**12a/12b — trajectory-causal pair (no food, open, supported):**
- Production network A: `supported`→move E weight **+3**, →W **+2**, →N **+1**.
  Outputs `[1, 0, 3, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]` →
  **move = E, action = Move**.
- Variant B: identical topology/weights except the single synapse
  `supported` (input 24) → move E (output channel 2) changes from **+3** to
  **+1**. Outputs `[1, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]` →
  **move = W, action = Move** (W=2 is the unique maximum; E=1 and N=1 tie
  below it and are not selected).
- This yields a real Core Move-direction/trajectory difference with E and W both
  open (see §8 for the full Core experiment).

**12c/12d — Eat-target pair (food N, supported):**
- Production network A: `item_is_food[N]` (input 48) → move N weight **+152**.
  Outputs `[152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0]` →
  **move = N, action = Eat** (eats north food).
- Variant B: same topology/weights except that single synapse changes
  **+152 → −152**. Outputs
  `[-152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0]` →
  **move = E, action = Eat** (Eat probes east; no north food consumed).
- Hidden values/delay: none in all cases; change is immediate on the next
  evaluation.

---

## 6. Temporal behavior and hidden-state analysis

1. **No Hidden neurons in this design.** `Network::evaluate` computes Output
   neurons directly from Input neurons; there is no hidden delay.
2. **No recurrent synapses.** No Output neuron is a synapse source, so
   persistent `Neuron::output_q8_8` values (including prior outputs and the
   Output channel 8/9/11/12/13 zeros) are never read back into evaluation. The
   network is a pure function of the current 80-channel input vector.
3. **Repeated ticks with identical sensors** produce identical outputs and
   decoded actions (§5.11). The persistent `output_q8_8` fields do change from
   their initial 0 to the computed values on the first evaluation (and are
   hashed/serialized in Snapshot v3), but do not influence later evaluation.
4. **Sensor changes** take effect in the same evaluation and same tick's
   `decode_action`/Core action; no warm-up tick is required. This avoids the
   failure mode of a delayed Hidden food detector causing the organism to move
   away from a sensed target before Eat is selected.
5. **Weight/topology changes** are immediate and deterministic.
6. **Hidden temporal semantics if Hidden neurons are added later:** any future
   hidden neuron feeding Output will be read from its previous evaluation
   (`output_q8_8`), adding exactly one evaluation delay per hidden hop. The
   current design deliberately uses zero hidden hops for the first vertical
   result; any future hidden-layer design must redo the §5 calculations with
   explicit tick-transition tables.
7. **Saturation and ambiguity:**
   - Plant full-scale contribution saturates at Output clamp 256. Equal plant
     signals in two directions both clamp to 256 and tie; `decode_action`
     returns `move = None` (action Eat remains positive). With no direction,
     Core Eat cannot target ground food/plant (it may eat carried food if
     present; otherwise it is a no-op/attempt-counter increment). This is a
     documented consequence of the fixed decoder, not an external rule.
   - Equal item-food signals are differentiated by the distinct item weights
     (priority E > W > N > SE > NE > S > SW > NW).
   - An editable plant at sensor minimum 1 encodes to 1, contributes 4, and
     beats the maximum exploration output 3 (§5.5, 4b).
   - When `supported = 0`, the exploration contribution is 0; no-food outputs
     are all 0 → neutral. Food detection/Eat still works from food synapses
     (e.g., plant min in E: `0 + 4 - 3 = 1 > 0`).

---

## 7. Embedded resource budget

| Item | Budget / result |
|---|---|
| Active neurons | 94 / 128 (80 Input + 14 Output + 0 Hidden; 34 spare) |
| Active synapses | 50 / 192 (142 spare) |
| Network struct size | unchanged (fixed `std::array` capacities 128/192 already present) |
| Controller slots | 32 organisms × existing fixed `Network`; no new per-organism allocation |
| Core hot-path heap | none; all arrays fixed; synapses only populate existing slots |
| Floating point | none; only int16/int32/int64 integer arithmetic in `evaluate` |
| RNG / clock / OS / Desktop dependency | none in Core network/factory/tick path |
| Evaluation work | unchanged fixed scans (128 neuron slots, 192 synapse slots, 128 output/commit slots); at most 32 organisms/tick |
| Stack locals in `evaluate` | `accum[128]` (512 B) + `next_output[128]` (256 B) plus `NeuralInputs`/`NeuralOutputs`, as before |
| Determinism | fixed synapse creation order and ascending slot evaluation order; no reliance on unordered iteration, pointers, FP, or time |
| GCC / Clang / MinGW | C++17 standard-defined integer operations; products fit int32, sums widened to int64 before clamp; signed division behavior is defined (truncation toward zero); no implementation-defined overflow |
| ESP32-C6 minimum profile | compatible: C++17, fixed capacity, no heap/FP/new dependencies, same memory footprint and timestep semantics; actual MCU timing remains Stage 11 scope |
| MCU/Desktop parity | both call the same `Simulation::tick` and `Network::evaluate` code |

---

## 8. Causal experiment design

The experiment must run the real Core tick/controller/network/world path, not an
isolated `Network::evaluate` call. Use two identical `Simulation` worlds (same
seed, config, organism state, tick order) and real `NeuralController` +
`Simulation::tick(controller)` (or `SimulationSession::tick(controller)`); only
one network weight differs. A test-only factory wrapper may call the production
factory and modify that single synapse for branch B; this is test harness only,
not a production API/format change.

### 8.1 Primary pair — weight change → Move action → trajectory change

Fixed world (test fixture):
- e.g. 32×16 cells, rows above a solid Soil floor Empty; organism 3×3 at a
  position with `supported = 1` and all probes open; no food/plants/items;
  same seed/config/organism for A and B.
- E and W destination cells are Empty and supported; no obstacles.

Network pair: identical 94-neuron/50-synapse topology; only synapse
`supported` input 24 → move E output 2 changes weight **+3 (A) → +1 (B)**.

Expected exact chain:
1. Tick 1 sensors identical: encoded supported `24=256`, last_intent
   `25=256`; all other used channels 0.
2. Controller outputs:
   - A: `[1, 0, 3, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]` →
     `decode_action` = `{move=E, action=Move}`.
   - B: `[1, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]` →
     `decode_action` = `{move=W, action=Move}`.
3. Real Core `move_phase` moves A's body east by 1 cell and B's body west by 1
   cell (both accepted by `can_place_body`); positions diverge after tick 1.
4. Subsequent ticks keep moving in the respective directions (until a world
   edge/obstacle) and trajectories remain different; `Simulation::state_hash()`
   and `state_hash_v3()` differ; sensors/actions remain deterministic.
5. Replay from the same initial state reproduces identical outputs/actions/
   positions/hashes for each branch. Snapshot v3 restore preserves the bound
   network and continues the same trajectories.
6. Evidence must record the sensors, outputs, decoded commands, body positions,
   and hashes per tick and show the first divergence occurs exactly at the
   changed-output tick. A test that only asserts `Network::evaluate` was called
   is insufficient.

### 8.2 Secondary pair — weight change → Eat target → world/energy change

Fixed world: same configuration, but with one Item Food at the north probe cell
(`center + 2*N`), no other food; both bodies supported and otherwise open.

Network pair: identical topology; only synapse `item_is_food[N]` input 48 →
move N output 0 changes weight **+152 (A) → −152 (B)**.

Expected exact chain:
1. Tick 1 sensors identical and include food N (`item_present[N]=1`,
   `item_is_food[N]=1`).
2. A outputs `[152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0]` →
   `{move=N, action=Eat}`; B outputs
   `[-152, 0, 3, 0, 0, 0, 2, 0, 0, 0, 128, 0, 0, 0]` →
   `{move=E, action=Eat}`.
3. Real Core Interaction:
   - A eats the north ground Food (food removed/decremented, organism energy
     increases by Item nutrition; body does not move).
   - B probes east, finds no food; nothing consumed; north Food remains; energy
     unchanged; body does not move (action is Eat).
4. Tick 2 sensors differ (A food gone vs B food remains) and actions/world
   hashes differ. Replay and snapshot restore reproduce both outcomes.
5. This proves weight → Output → decoded action → real Core World/Organism
   effect, not just a call trace.

### 8.3 Determinism / invariance controls

- Run each branch twice from identical snapshots/seed/config: identical
  outputs, decoded actions, trajectories, `state_hash_v3`.
- Snapshot v3 round-trip of each branch preserves controller network/weights and
  persistent outputs; subsequent ticks match the un-restored branch.
- Verify the two branches differ only in the single modified weight (same
  schema, neuron/synapse counts, factory identity 0, same initial world and
  organism), so no other cause can explain the divergence.

---

## 9. Risks and limitations

1. **Reflex-only behavior / no memory or planning.** The network acts on the
   eight probe cells only (distance 2 from body center). It cannot see, seek,
   or remember food beyond the probe; no pathfinding, orientation, or learning.
   This is intentional for Stage 06 first result and consistent with deferred
   Individual Learning and Memory.
2. **Restricted default exploration.** Exploration is only E→W→N with
   `supported = 1`; if those three directions are blocked, or if the organism
   is unsupported, the network is neutral even if other directions are open.
   No default Move in SE/S/SW/NE/NW without food.
3. **`supported` dependence.** Default movement requires `supported = 1`.
   Without support, only sensed-food Eat targets produce positive outputs.
4. **Equal full plant signals tie.** Because plant signals saturate at 256,
   equal plant values in multiple directions produce a movement tie → `move =
   None` with `action = Eat`. In Core this cannot target ground food/plant
   without a direction; it may eat carried food if present, otherwise it is a
   no-op/attempt-counter increment. This is the fixed `decode_action`
   tie-breaking behavior, not a hidden rule.
5. **Equal item signals are resolved by fixed asymmetric weights** (priority
   E > W > N > SE > NE > S > SW > NW). This is deterministic but not
   symmetric; it is a design choice of the fixed baseline, not a biological
   claim.
6. **Mixed item/plant ties.** Item weights (132..160) and plant values
   (`4*v`, clamped 256) can in principle produce equal outputs in two
   directions for some plant tissue value (e.g., `4*v = 132` at v=33);
   `decode_action` would then choose `move = None`/Eat. Rare but possible; same
   tie rule.
7. **Obstacle suppression limited to N/E/W.** Other directions have no
   exploration bias and no obstacle synapses; when they contain food, they can
   still be selected for Eat (Eat does not move, so blocked Move does not
   occur). If a future design adds exploration in other directions, their
   blocker synapses must be added and re-verified.
8. **Action Eat is driven by any food/edible signal, independent of movement
   uniqueness.** In a movement tie, action remains Eat with `move = None`.
   Carried-food eating could occur in that state; document/accept or refine in a
   later subphase if undesired.
9. **Sensor/model assumptions from Core invariants.** The weight cancellation
   for preferred directions assumes food/edible at a probe has exactly one
   blocker (`item_present` or `plant_present`), as guaranteed by current
   placement rules (items/plants only on Empty, no body overlap). Manually
   constructed inconsistent `Sensors` with extra blockers (e.g., Soil +
   plant_present) would reduce the preferred-direction food output; Core does
   not generate that state, but tests should use Core placements. Food in
   non-preferred directions is unaffected by blockers.
10. **`output_q8_8` state changes/hashes.** Adding synapses changes the bound
    network bytes/controller hash and output states after first evaluate.
    Existing tests expecting default 94 neurons/0 synapses/default no-op
    movement and Desktop tests expecting default demo movement will need
    updates; the empty-controller known vector and schema-2/v2 tests remain
    unaffected because schema-2 factory ID 1 is untouched. Old restored
    snapshots containing 0-synapse networks remain valid and are not rebuilt
    (approved constraint).
11. **Desktop default toggle.** Current `SimulationRunner` defaults
    `demo_movement_enabled_ = true` (`desktop/src/sim_runner.h:133`), so the
    production result will not appear in the default Viewer until the temp
    demo source is disabled by default or acceptance explicitly disables it.
    This is an owner decision/implementation step, not part of the network
    itself.
12. **Viewer selected-action visibility.** Viewer currently shows network
    structure and `Last intent`, not the decoded `ActionCommand` (audit §6).
    Eat/movement are observable via world/plant/item/energy changes, but
    showing the actual Core-selected action may require an approved read-only
    Core diagnostic or documented derived display.
13. **No Hidden neurons means no temporal filtering/hysteresis.** Behavior is
    purely reactive; if Stage 06 later needs persistence or temporal
    integration, hidden neurons can be added within the 34 free slots, but
    their one-evaluation delay must be engineered and re-verified (as noted in
    §6).
14. **Scale/no obstacle search.** The network does not evaluate alternative
    paths around obstacles; blocked E/W/N simply falls back in fixed order and
    then stops. Acceptable for first vertical result; not general navigation.

---

## 10. Open owner decisions

1. **Approve the proposed fixed topology/weights and behavior policy:**
   94 neurons (0 hidden), 50 synapses, supported-based exploration priority
   E > W > N, obstacle fallback only N/E/W, food priority via item weights,
   plain plant weight 1024, Eat channel 10 weight 128, no hidden/no memory.
2. **Accept the documented limitations** (especially equal full-plant tie →
   `move = None`/Eat; exploration limited to E/W/N; `supported` dependence;
   fixed asymmetric item priority) for the first vertical result.
3. **Desktop production path:** approve changing
   `SimulationRunner::demo_movement_enabled_` default from `true` to `false`
   (keeping WanderController/manual as an explicit demo/test mode), and update
   Desktop tests that currently expect default demo movement. Acceptance must
   demonstrate movement and Eat through the real internal `NeuralController`.
4. **Viewer observability:** decide whether to add an owner-approved read-only
   Core diagnostic exposing the last decoded `ActionCommand` per organism for
   the Viewer, or accept a documented derived display; the requirement is that
   Windows Viewer shows the real Core-selected movement/Eat and resulting
   state, not fake Desktop behavior.
5. **Test/evidence update policy:** approve updates to tests/evidence that
   assert default schema-3 network has 0 synapses / no movement / no Eat
   (`test_neural_factory`, `test_neural_controller`,
   `test_simulation_session`, `test_stage05_types`,
   `test_snapshot_v3_controller`, `test_snapshot_v3_behavioral`,
   `desktop/tests/test_sim_runner` default-demo tests). Confirm that
   Snapshot v3 format/hash algorithm and schema-2/v2 factory remain frozen, and
   that empty-controller known vectors stay unchanged.
6. **Old saved networks:** confirm that restored Snapshot v3 sessions with old
   0-synapse networks stay as stored (not rebuilt/migrated) per approved
   constraint; only new binds/controllers use the new factory ID 0 topology.
7. **Causal experiment harness:** approve test-only factory wrapper (production
   factory + one weight override) using real `Simulation::tick` +
   `NeuralController` for A/B evidence, with no production API or snapshot
   header change.
8. **Stage 06.3/06.4 handoff:** confirm whether future subphases should add
   broader exploration directions and/or Hidden neurons, and whether Eat with
   `move=None` (carried-food edge) should be refined later.

---

## 11. Proposed implementation breakdown for Stage 06.2

This document is 06.2-A only; no implementation is done. Proposed next steps,
after explicit owner approval:

1. **06.2-B — Factory implementation (Core).**
   - Update `build_default_network` in `core/src/neural_factory.cpp` to add the
     50 deterministic synapses from §3 after creating the existing 80 Input +
     14 Output neurons (schema 3, factory ID 0), with all biases 0, Identity
     activation, fixed weights.
   - Keep `build_default_network_schema2` and schema-2 factory ID 1 byte-for-byte
     behavior unchanged.
   - Keep Snapshot v3 binary layout, `state_hash_v3` algorithm, and factory
     identity semantics unchanged; no Core hot-path heap/FP.
   - Validate: `Network::validate().ok()` on fresh build and after existing
     `clear()`/generation-reuse paths; 94 neurons/50 synapses.

2. **06.2-C — Core/network behavior tests and evidence.**
   - Update factory/controller/session/snapshot-behavior tests that expect
     0 synapses or default no-op; add exact expectations 94 neurons/50 synapses,
     weight table, validation, determinism across seeds/slot generations.
   - Add Core/network scenario tests for §5 (food ahead/left/right, edible plant
     ahead/side incl. minimum tissue value, no food, equal signals, obstacle
     fallback/neutral, no-Move-but-Eat, repeated ticks, one sensor change,
     one weight change).
   - Add Simulation-level tests proving real Move and Eat through the
     production internal controller path (not just `evaluate` call) and the
     causal A/B experiment from §8.
   - Verify existing empty-controller known vectors and schema-2/v2 tests remain
     unchanged; document any intentional bound-controller evidence changes.

3. **06.2-D — Desktop production path integration.**
   - After owner approval, switch the production/default Desktop path to the
     internal `NeuralController` (disable temporary `WanderController` by
     default, retain explicit demo/manual test mode); update Desktop tests
     accordingly.
   - Ensure Viewer shows real movement/Eat results from Core and the network
     diagnostics; implement/approve selected-action read-only display per
     owner decision.
   - Re-run Windows Viewer acceptance with demo source off and confirm visible
     neural Move and Eat; hand off to Stage 06.3 Neural Movement and 06.4
     Neural Eat acceptance as applicable.

4. **Out of scope for 06.2:** no new sensors/outputs, no `decode_action` change,
   no new factory identity, no Snapshot v3/hash change, no genetics/learning,
   no external Core action rules, no Desktop fake behavior.

---

DESIGN STATUS: PROPOSED — NOT IMPLEMENTED — AWAITING OWNER APPROVAL
