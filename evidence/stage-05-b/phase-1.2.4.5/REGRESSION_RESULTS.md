# Phase 1.2.4.5 — Regression Results

Environment: Alpine Linux (musl), CMake 4.2.3, Ninja 1.9.
Toolchains: GCC 15.2.0, Clang 22.1.3, x86_64-w64-mingw32-g++ 15.2.0.

Baseline before this phase: 744 Core tests; GCC CTest 2/2; Clang CTest 2/2;
ASan/UBSan CTest 2/2; Desktop CTest 3/3.

## GCC — Core unit suite

```
ninja -C build/linux-native
./build/linux-native/tests/nw_tests
```

Result: **768 tests passed**, 0 failed (744 baseline + 24 new:
16 CONTROLLER, 6 hash, 2 behavioral).

## GCC — CTest

Result: **2/2 passed** (`unit_tests`, `smoke_reproducibility`).

## Clang — CTest

Result: **768 passed**; CTest **2/2 passed**.

## ASan + UBSan — CTest

Flags: `-fsanitize=address,undefined -fno-omit-frame-pointer
-fno-sanitize-recover=all`, Debug.
Result: **768 passed** with no sanitizer diagnostics; CTest **2/2 passed**.

## Desktop — CTest

Result: **3/3 passed** (`desktop_runner_tests`, `unit_tests` = 768 tests,
`smoke_reproducibility`).

## MinGW — Core cross build

```
ninja -C build/windows-x64-mingw-core
```

Result: succeeded; `tests/nw_tests.exe` and `desktop/neuralworld_smoke.exe`
relinked.

## Windows package

```
ninja -C build/windows-x64-mingw-desktop-deps package-windows
```

Result: published `/workspaces/neural_world_ant/dist/windows-x64` with
`NeuralWorld.exe`, `SDL3.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`,
`libwinpthread-1.dll`, `manifest.json`.

The Windows artifact was **built and packaged but not manually launched** on
this Linux host. Windows runtime acceptance requires the owner to launch and
verify it.

## Preserved regressions

All prior groups remain in the same binary and pass: NWS3 container, W1–W15,
I1–I21, X1–X8, P/O/J (1.2.4.3), S/U/T/R (1.2.4.4), 1.2.4.4-T continuation, and
NWS2 v2 writer/parser/restore/replay.

## `git diff --check`

Clean (`exit=0`).
