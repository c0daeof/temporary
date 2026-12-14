# Phase 1.2.4.6 — Regression Results

Environment: Alpine Linux (musl), CMake 4.2.3, Ninja 1.9.
Toolchains: GCC 15.2.0, Clang 22.1.3, x86_64-w64-mingw32-g++ 15.2.0.

All commands run from the repository root. No build configuration was altered.

## Newly verified in Phase 1.2.4.6

### GCC Core + CTest

```
ninja -C build/linux-native
./build/linux-native/tests/nw_tests
cd build/linux-native && ctest --output-on-failure
```

- Ninja exit 0 (build up to date; `neuralworld_smoke` linked).
- Unit suite: **768 test(s) passed**, 0 failed.
- CTest: **2/2 passed** (`unit_tests`, `smoke_reproducibility`).

### Clang CTest

```
ninja -C build-clang
./build-clang/tests/nw_tests
cd build-clang && ctest --output-on-failure
```

- Ninja exit 0 ("nothing to do" — artifacts current).
- Unit suite: **768 passed**; CTest **2/2 passed**.

### ASan + UBSan CTest

```
ninja -C build-san
./build-san/tests/nw_tests
cd build-san && ctest --output-on-failure
```

- Ninja exit 0 ("nothing to do" — artifacts current).
- Unit suite: **768 passed**, no sanitizer diagnostics; CTest **2/2 passed**.

### Desktop CTest

```
ninja -C build/linux-native-desktop-deps
cd build/linux-native-desktop-deps && ctest --output-on-failure
```

- Ninja exit 0 ("nothing to do").
- CTest: **3/3 passed** (`desktop_runner_tests`, `unit_tests` = 768,
  `smoke_reproducibility`).

### MinGW Core cross build

```
ninja -C build/windows-x64-mingw-core
```

- Exit 0 ("nothing to do"; artifacts current):
  `build/windows-x64-mingw-core/tests/nw_tests.exe`,
  `build/windows-x64-mingw-core/desktop/neuralworld_smoke.exe`.

### Windows package

```
ninja -C build/windows-x64-mingw-desktop-deps package-windows
```

- Exit 0; published `/workspaces/neural_world_ant/dist/windows-x64`
  (`NeuralWorld.exe`, `SDL3.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`,
  `libwinpthread-1.dll`, `manifest.json`).
- Windows runtime was **not** launched on this Linux host.

## Historical evidence (not re-executed per-phase here)

| Phase | Reported Core total | Evidence |
|---|---:|---|
| 1.2.4.2 | 670 | `evidence/stage-05-b/phase-1.2.4.2/REGRESSION_RESULTS.md` |
| 1.2.4.3 | 702 | `evidence/stage-05-b/phase-1.2.4.3/REGRESSION_RESULTS.md` |
| 1.2.4.4 | 743 | `evidence/stage-05-b/phase-1.2.4.4/REGRESSION_RESULTS.md` |
| 1.2.4.4-T | 744 | `evidence/stage-05-b/phase-1.2.4.4-t/REGRESSION_RESULTS.md` |
| 1.2.4.5 | 768 | `evidence/stage-05-b/phase-1.2.4.5/REGRESSION_RESULTS.md` |

The counts form a consistent cumulative progression; the current re-run
confirms 768. Historical per-phase binaries are not retained, so those counts
are taken from the phase evidence, not re-measured individually.

Windows Runtime: Phase 1.2.4.5 was manually launched and checked by the owner;
all Windows tests passed (recorded in the phase directive). This was not
re-run in 1.2.4.6 on this Linux host and is not claimed as newly verified here.

## Group counts in the current 768-test binary

- NWS3 container: 6
- WORLD: 20 (W1–W15 + writer + H)
- ITEMS: 31 (I1–I21 + boundary + H)
- WORLD+ITEMS: 14 (X1–X8 + H)
- PLANTS/O: 21; JOINT PLANTS: 11
- SIMULATION: 15; OWNERSHIP: 12; TUNING: 5; FULL PREFIX: 9
- CONTROLLER: 16; HASH: 6; BEHAVIORAL: 2
- NWS2 regression group: 42 (plus other existing Core tests)

## `git diff --check`

Clean (`exit=0`).
