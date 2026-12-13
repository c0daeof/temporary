# Stage 05-B Phase 1.2.3.1 — Flora Growth Evidence

## Scope

These are genuine screenshots of the running NeuralWorld Desktop Viewer showing
actual Core plant growth after the Flora update implementation.

No plant values were synthesized by the capture code and no mock UI was used.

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
  --capture-flora evidence/stage-05-b/phase-1.2.3.1
```

The capture run exited successfully. The Linux X11 environment emitted
non-fatal `XDG_RUNTIME_DIR` and DRI3/EGL acceleration warnings.

## Scenario

```text
Seed: 123456789
World: 256 x 128 cells
Environment tuning: kDefaultEnvironmentTuning
Plant species: A
```

A real Species A plant was spawned through the Core Plant registry, then the
simulation was advanced with 1300 successful `SimulationRunner::step()` calls
through the actual Core tick pipeline.

## Captured states

### `01_flora_tick0.bmp`

- Simulation tick: `0`
- Simulation state hash: `75A6B7512F6C5633`
- Plant age: `0`
- Biomass: `12000`
- Tissue: `12000`
- Segments: `3` (1 Root, 1 Stem, 1 Leaf)
- Environment: temperature `13000` milli-°C, humidity `400`

### `02_flora_tick1300.bmp`

- Simulation tick: `1300`
- Simulation state hash: `524DE622FFC290C6`
- Plant age: `1300`
- Biomass: `18400`
- Tissue: `18000`
- Segments: `4` (the plant grew an additional full-tissue Leaf)
- Environment: temperature `17333` milli-°C, humidity `530`

The later screenshot is after real Core ticks only; the Viewer reads the
selected Plant from `Simulation::plant()` and the Environment from
`Simulation::environment()`.

## Files

```text
01_flora_tick0.bmp
02_flora_tick1300.bmp
README.md
```

Both screenshots are 1440 x 900, 32-bit BMP.

SHA-256:

```text
349b2751afbc961ac190e95d089cbfa43e7f632ce2c3b579e38d8511058fa609  01_flora_tick0.bmp
537280a6e343e7a25f65db0c7cfded3d66e6a6b0b60a4ed88e2e5430483ded82  02_flora_tick1300.bmp
```
