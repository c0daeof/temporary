# Stage 05-B Phase 1.2.2.4 — Environment Viewer Evidence

## Scope

These are genuine screenshots of the running NeuralWorld Desktop Viewer. They
show the actual rendered ImGui interface and the Environment values returned by
`Simulation::environment()`.

No Environment values were synthesized by the capture code and no mock UI was
used.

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
  --capture-environment evidence/stage-05-b/phase-1.2.2.4
```

The capture run exited successfully. The Linux X11 environment emitted
non-fatal `XDG_RUNTIME_DIR` and DRI3/EGL acceleration warnings.

## Simulation configuration

```text
Seed: 123456789
World: 256 x 128 cells
Environment tuning: kDefaultEnvironmentTuning
```

## Captured states

### `01_environment_tick0.bmp`

- Simulation tick: `0`
- Simulation state hash: `75A6B7512F6C5633`
- Day phase: `0 / 1000`
- Temperature: `13000` milli-°C (`13.000 °C`)
- Humidity: `400 / 1000`
- Precipitation: `446 / 1000`
- Reached by: Viewer initialization; no biological ticks executed.

### `02_environment_tick3000.bmp`

- Simulation tick: `3000`
- Simulation state hash: `47E15AC84E3F90B9`
- Day phase: `500 / 1000`
- Temperature: `23000` milli-°C (`23.000 °C`)
- Humidity: `700 / 1000`
- Precipitation: `0 / 1000`
- Reached by: 3000 successful `SimulationRunner::step()` calls through the real
  Core biological tick pipeline while paused.

## Files

```text
01_environment_tick0.bmp
02_environment_tick3000.bmp
README.md
```

## Verification

- `01_environment_tick0.bmp`: 1440 x 900, 32-bit BMP
- `02_environment_tick3000.bmp`: 1440 x 900, 32-bit BMP

SHA-256:

```text
bd362ac130beb6ef0690eaf380265abf91320d6322f4ca0954c928680cc16a43  01_environment_tick0.bmp
f4bf18ceb143d67616da4bfcc5cf038e172a05b2f5768c816d5703805d51ae70  02_environment_tick3000.bmp
```

The displayed Environment panel obtains its values directly from
`Simulation::environment()` on the active Simulation. Desktop does not calculate
or cache Environment values.
