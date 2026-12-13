# Stage 05-B Phase 1.2.3.2 — Plant Eat and Uniform Counter Evidence

## Scope

These are genuine screenshots of the running NeuralWorld Desktop Viewer showing
actual Core Plant Eat, tissue loss, Uniform counter changes, Flora cleanup and
subsequent regeneration/growth.

No plant or organism values were synthesized by Desktop code.

## Build configuration

```text
Build directory: build/linux-native-desktop-deps
CMake build type: Release
C++ compiler: /usr/bin/c++ (GCC)
Desktop dependencies: ON
```

## Capture command

From the repository root:

```sh
./build/linux-native-desktop-deps/desktop/neuralworld_desktop \
  --capture-eat evidence/stage-05-b/phase-1.2.3.2
```

The capture run exited successfully. The Linux X11 environment emitted
non-fatal `XDG_RUNTIME_DIR` and DRI3/EGL acceleration warnings.

## Scenario

```text
Seed: 123456789
World: 256 x 128 cells
Environment tuning: kDefaultEnvironmentTuning
Plant species: A
Interaction: real Core Eat commands through SimulationRunner
```

The capture:

1. selected a real demo organism whose probe cell had an empty adjacent cell;
2. used one real Eat command to set the pre-increment Uniform counter parity to
   select a Leaf;
3. spawned a real Species A plant through the Core registry at the probe cell;
4. issued real Eat commands through the ManualOverrideController until the
   targeted Leaf reached zero tissue;
5. let Flora Update remove the depleted Leaf and retain the surviving stem;
6. advanced real Core ticks to a suitable Environment interval for
   regeneration and Growth.

## Captured states

### `01_eat_initial.bmp`

- Tick: `1`
- State hash: `2611043995AA9EE8`
- Plant: biomass `12000`, tissue `12000`, segments `3`, age `0`
- Actor energy: `79990`
- Uniform attempts: `1`
- Environment: `13003` milli-°C, humidity `400`

### `02_eat_depleted.bmp`

- Tick: `48`
- State hash: `D0493F29B50D19F7`
- Plant: biomass `250`, tissue `250`, segments `2`, age `47`
- Depleted Leaf removed by Flora Update; surviving Stem tissue `250`
- Actor energy: `99990`
- Uniform attempts: `48`
- Environment: `13160` milli-°C, humidity `404`

### `03_eat_actor_counter.bmp`

- Tick: `48`
- State hash: `D0493F29B50D19F7`
- Selected actor: slot `2`, energy `99990`, Uniform attempts `48`
- Demonstrates the persistent per-organism counter in the Viewer.

### `04_eat_regrown.bmp`

- Tick: `2000`
- State hash: `0925C46EE392CD84`
- Plant: biomass `16848`, tissue `12000`, segments `3`, age `1999`
- Stem regenerated and a new Leaf exists from real Flora Growth
- Actor energy: `80230`
- Uniform attempts: `48`
- Environment: `19666` milli-°C, humidity `600`

## Files

```text
01_eat_initial.bmp
02_eat_depleted.bmp
03_eat_actor_counter.bmp
04_eat_regrown.bmp
README.md
```

All BMPs are 1440 x 900, 32-bit BMP.

SHA-256:

```text
2e92ae486ecc80e2f66758703a3bb9fc0aab4dbc493b418f97f9fba15fe9fc8d  01_eat_initial.bmp
17964976a003d268db3c3f0588d2d50120e3a360c9e274e8e5891148f802e58d  02_eat_depleted.bmp
869084150e02757c55db3e2c350c31cabfaa8f4d5df4b736c6cca4231b18cc08  03_eat_actor_counter.bmp
a1ec6adea8dbf68b2006d36036bf638556029949ec36350814d9808e83f574a1  04_eat_regrown.bmp
```
