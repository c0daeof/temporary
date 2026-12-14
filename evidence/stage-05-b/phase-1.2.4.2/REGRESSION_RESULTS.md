# Phase 1.2.4.2.4 — Regression Results

Environment: Alpine Linux (musl), CMake 4.2.3, Ninja 1.9.
Toolchains: GCC 15.2.0, Clang 22.1.3, x86_64-w64-mingw32-g++ 15.2.0.

All commands were run from the repository root. Results are reproducible.

## GCC — Core unit suite

```
ninja -C build/linux-native
./build/linux-native/tests/nw_tests
```

Result: **670 test(s) passed**, 0 failed.

## GCC — CTest

```
cd build/linux-native && ctest --output-on-failure
```

Result: **2/2 passed** (`unit_tests`, `smoke_reproducibility`), 0 failed.

## Clang — CTest

```
ninja -C build-clang
./build-clang/tests/nw_tests
cd build-clang && ctest --output-on-failure
```

Result: unit suite **670 passed**; CTest **2/2 passed**.

## ASan + UBSan — CTest

Build flags: `-fsanitize=address,undefined -fno-omit-frame-pointer
-fno-sanitize-recover=all`, Debug.

```
ninja -C build-san
./build-san/tests/nw_tests
cd build-san && ctest --output-on-failure
```

Result: unit suite **670 passed** (no sanitizer diagnostics); CTest
**2/2 passed**.

## Desktop — CTest

```
ninja -C build/linux-native-desktop-deps
cd build/linux-native-desktop-deps && ctest --output-on-failure
```

Result: **3/3 passed**:
- `desktop_runner_tests`
- `unit_tests` (670 tests)
- `smoke_reproducibility`

## MinGW — cross build

```
ninja -C build/windows-x64-mingw-core
```

Result: build succeeded; produced `tests/nw_tests.exe` and
`desktop/neuralworld_smoke.exe`. Windows binaries are not executed on this
Linux host.

## Windows package

```
ninja -C build/windows-x64-mingw-desktop-deps package-windows
```

Result: published `/workspaces/neural_world_ant/dist/windows-x64` containing
`NeuralWorld.exe`, `SDL3.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`,
`libwinpthread-1.dll` and `manifest.json`.

## Mandatory regression groups

- W1–W15: pass (plus two WORLD writer tests).
- I1–I21 and boundary tests: pass.
- X1–X8: pass.
- Six NWS3 container tests: pass.
- All NWS2 regression tests (`test_snapshot*`, replay, restore): pass.

Windows runtime is not executed for this internal serializer/staging phase;
only the cross build and package publication are claimed.
