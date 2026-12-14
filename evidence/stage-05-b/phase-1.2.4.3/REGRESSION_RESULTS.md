# Phase 1.2.4.3 — Regression Results

Environment: Alpine Linux (musl), CMake 4.2.3, Ninja 1.9.
Toolchains: GCC 15.2.0, Clang 22.1.3, x86_64-w64-mingw32-g++ 15.2.0.

Baseline before this phase: 670 Core tests; GCC CTest 2/2; Clang CTest 2/2;
ASan/UBSan CTest 2/2; Desktop CTest 3/3.

## GCC — Core unit suite

```
ninja -C build/linux-native
./build/linux-native/tests/nw_tests
```

Result: **702 test(s) passed**, 0 failed.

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

Result: **702 passed**; CTest **2/2 passed**.

## ASan + UBSan — CTest

Flags: `-fsanitize=address,undefined -fno-omit-frame-pointer
-fno-sanitize-recover=all`, Debug.

```
ninja -C build-san
./build-san/tests/nw_tests
cd build-san && ctest --output-on-failure
```

Result: **702 passed** with no sanitizer diagnostics; CTest **2/2 passed**.

## Desktop — CTest

```
ninja -C build/linux-native-desktop-deps
cd build/linux-native-desktop-deps && ctest --output-on-failure
```

Result: **3/3 passed**:
- `desktop_runner_tests`
- `unit_tests` (702 tests)
- `smoke_reproducibility`

## MinGW — Core cross build

```
ninja -C build/windows-x64-mingw-core
```

Result: build succeeded; produced `tests/nw_tests.exe` and
`desktop/neuralworld_smoke.exe`.

## Windows package

```
ninja -C build/windows-x64-mingw-desktop-deps package-windows
```

Result: published `/workspaces/neural_world_ant/dist/windows-x64` with
`NeuralWorld.exe`, `SDL3.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`,
`libwinpthread-1.dll` and `manifest.json`.

Windows runtime was **not** launched on this Linux host; only the cross build
and package publication are claimed.

## Preserved regressions

- W1–W15 + WORLD hardening: pass.
- I1–I21 + ITEMS boundary/hardening: pass.
- X1–X8 + WORLD+ITEMS hardening: pass.
- Six NWS3 container tests: pass.
- NWS2 snapshot writer/parser/restore/replay tests: pass.

## `git diff --check`

Clean (`exit=0`). No trailing whitespace was introduced in the new test or
evidence files.
