# Stage 05-B Phase 1.2.3.3 — Plant Sensors Evidence

## Scope

These are genuine screenshots of the running NeuralWorld Desktop Viewer showing
actual Core `Sensors` plant channels and schema3 `NeuralInputs` encoding.

No sensor values were calculated in Desktop.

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
  --capture-sensors evidence/stage-05-b/phase-1.2.3.3
```

The capture run exited successfully. The Linux X11 environment emitted
non-fatal `XDG_RUNTIME_DIR` and DRI3/EGL acceleration warnings.

## Scenario

```text
Seed: 123456789
World: 256 x 128 cells
Selected organism: slot 2, schema3 network
Probe direction for plant cases: SE
Demo movement: OFF (so schema3 NeuralController binds)
```

The capture uses real `Simulation::tick()`, real Plant Registry/overlay state and
the public Core sensor APIs. It does not synthesize sensor values in Desktop.

## Captured states

### `01_sensors_no_plant.bmp`

- Tick: `1`
- State hash: `7F2EB5D191969B7B`
- No plant in the probe cells.
- All eight directions: `plant_present=0`, `plant_edible=0`,
  encoded present `0`, encoded edible `0`.

### `02_sensors_root.bmp`

- Tick: `1`
- State hash: `7F2EB5D191969B7B`
- A real Species A Root is in the SE probe cell.
- SE: `plant_present=1`, `plant_edible=0`, encoded present `256`,
  encoded edible `0`.
- All other directions are zero.

### `03_sensors_edible.bmp`

- Tick: `1`
- State hash: `7F2EB5D191969B7B`
- A real edible Stem/Leaf segment is in the SE probe cell.
- SE: `plant_present=1`, `plant_edible=255`, encoded present `256`,
  encoded edible `256`.
- This demonstrates the difference between raw `Sensors::plant_edible` (0..255)
  and schema3 `NeuralInputs` encoding (0..256).

## Files

```text
01_sensors_no_plant.bmp
02_sensors_root.bmp
03_sensors_edible.bmp
README.md
```

All BMPs are 1440 x 900, 32-bit BMP.

SHA-256:

```text
334777eef00ae4111fc8969322fca61a2911c7a9216291fb9bd3f71e1f7b3db3  01_sensors_no_plant.bmp
6ed9891c897718d7f841b6907c37588921c3a7fd25b0fddfca36ee2cb90ac472  02_sensors_root.bmp
4f207a8a5a70a0ed5fb1231c4bc76a19c1d6a586ce8cb2ece8075bbbe2867213  03_sensors_edible.bmp
```
