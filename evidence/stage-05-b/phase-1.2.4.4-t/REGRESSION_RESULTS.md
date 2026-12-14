# Phase 1.2.4.4-T — Regression Results

Environment: Alpine Linux (musl), CMake 4.2.3, Ninja 1.9.
Toolchains: GCC 15.2.0, Clang 22.1.3, x86_64-w64-mingw32-g++ 15.2.0.

Pre-change baseline: 743 Core tests; GCC CTest 2/2; Clang CTest 2/2;
ASan/UBSan CTest 2/2; Desktop CTest 3/3.

## GCC — Core unit suite

```
ninja -C build/linux-native
./build/linux-native/tests/nw_tests
```

Result: **744 test(s) passed**, 0 failed
(743 baseline + `snapshot_v3_uniform_counter_continuation`).

## GCC — CTest

```
cd build/linux-native && ctest --output-on-failure
```

Result: **2/2 passed** (`unit_tests`, `smoke_reproducibility`).

## Clang — CTest

```
ninja -C build-clang
./build-clang/tests/nw_tests
cd build-clang && ctest --output-on-failure
```

Result: **744 passed**; CTest **2/2 passed**.

## ASan + UBSan — CTest

```
ninja -C build-san
./build-san/tests/nw_tests
cd build-san && ctest --output-on-failure
```

Result: **744 passed** with no sanitizer diagnostics; CTest **2/2 passed**.

## Desktop — CTest

```
ninja -C build/linux-native-desktop-deps
cd build/linux-native-desktop-deps && ctest --output-on-failure
```

Result: **3/3 passed**:
- `desktop_runner_tests`
- `unit_tests` (744 tests)
- `smoke_reproducibility`

## MinGW — Core cross build

```
ninja -C build/windows-x64-mingw-core
```

Result: build succeeded; `tests/nw_tests.exe` relinked.

## Windows package

```
ninja -C build/windows-x64-mingw-desktop-deps package-windows
```

Result: published `/workspaces/neural_world_ant/dist/windows-x64`
(`NeuralWorld.exe`, `SDL3.dll`, MinGW runtimes, `manifest.json`).

Windows runtime was not launched on this Linux host.

## Preserved regressions

All NWS3 container, W/I/X, P/O/J and NWS2 tests remain in the same binary and
pass (744 total). Only a test file was modified; no production code changed.

## `git diff --check`

Clean (`exit=0`).
