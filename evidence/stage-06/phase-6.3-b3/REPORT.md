# Stage 06.3-B3 — Desktop / Viewer Behavioral Baseline

Status: **BASELINE / EVIDENCE ONLY — AWAITING OWNER REVIEW**.
Baseline: branch `main`, HEAD `8501debd7c1ed1c3336169028b54204286178a40`.
No production Core/Desktop/Viewer behavior changes were made. No commit or
staging was performed.

## 1. Scope and capture method

- Production Core/Desktop/Viewer source files were **not** modified.
- B1 (19 tests) and B2 (23 tests) remain present in
  `tests/test_simulation_session.cpp`; 845 Core tests pass.
- Desktop behavior was exercised through the real
  `SimulationRunner` / `SimulationSession` / internal Factory ID0
  `NeuralController` path (`SimulationSession::tick()`).
- Existing Desktop tests and the official Linux/Windows builds were run.
- The production Viewer has fixed capture CLI modes for older demo/plant
  scenarios, so B3's per-scenario deterministic scenes were captured with a
  **test-only offscreen harness** (`capture_harness.cpp` in this evidence
  directory). The harness:
  - includes the unmodified Viewer rendering/control-panel implementation
    from `desktop/src/desktop_main.cpp` (with its old `main` renamed) and
    uses the unmodified `WorldView`, `draw_control_panel`,
    `SimulationRunner`, and Factory ID0 path;
  - uses test-only setup access (`SimulationRunnerTestAccess`,
    `SimulationSessionTestAccess`, `SimulationTestAccess`,
    `WorldTestAccess`) to prepare isolated scenes; no production setup API
    was added;
  - drives `runner.step()` in production mode (`demo_movement_enabled=false`)
    and renders real 1440x900 Viewer frames offscreen
    (`SDL_VIDEODRIVER=offscreen`) into this directory.
- Full raw harness output is in `capture_log.txt`; screenshots are real
  framebuffer captures from the unmodified Viewer UI code (not synthetic
  drawings). Because the harness is test-only and not the distributed
  `neuralworld_desktop` executable, that distinction is stated explicitly.

## 2. Desktop startup / production controller verification

Source checks (`desktop/src/sim_runner.h`, `desktop/src/sim_runner.cpp`,
`desktop/src/desktop_main.cpp`, `core/src/simulation_session.cpp`):

- `SimulationRunner::demo_movement_enabled_` defaults to `false`.
- `create_world` constructs `SimulationSessionConfig` with
  `NetworkFactory{}`; `SimulationSession::create` normalizes that to
  `build_default_network` = **Factory ID0**.
- `SimulationRunner::next_tick()` in normal mode calls `session_.tick()` with
  the internal `NeuralController`. Wander is used only when
  `demo_movement_enabled_ == true` (explicit Demo Wander test mode).
- After every production tick the runner checks every living organism has a
  bound network; if not, it fails the step with
  `neural controller binding failed for organism ...` and does **not** enable
  Demo Wander or fall back to it.
- Viewer `Controller:` label is derived from `demo_movement_enabled()`;
  production-mode frames show `NeuralController (production)`.
- Harness startup log:
  - `B3_STARTUP demo=0 organisms=8 seed=123456789`
  - `B3_STARTUP_SUPPORTED count=8` (all 8 initial D2 organisms supported)
- Every captured production scenario shows `network=bound schema=3/3
  neurons=94 synapses=50`, matching Factory ID0 (schema 3, 80 inputs,
  0 hidden, 14 outputs, 94 neurons, 50 synapses). Factory ID1 was not touched;
  B2 tests remain green.

## 3. Scenario results (actual values from `capture_log.txt`)

World/scene in harness: `SimulationSession` reset to fresh 384x224 config
(seed 123456789), local region `x=0..25, y=0..25` cleared via test access;
where a floor is needed, stable Soil fills `y=11..223, x=0..25`.
Coordinates below are body top-left; body is 3x3.
Outputs vector order is `N, NE, E, SE, S, SW, W, NW, None, Move, Eat, Pickup,
Drop, Rest`.

| Scenario | Initial / action / tick | Neural Intent & Core Command | Actual Core result | Final position, physiology, counters, World/Plant |
|---|---|---|---|---|
| **B3.1 Default production exploration** | body `(8,8)`, supported `1`, no targets; 2 production ticks | tick1 & tick2 intent `Move/E`, outputs `[1,0,3,0,0,0,2,0,0,0,0,0,0,0]`; Core Command `Move/E` | Core `Move succeeded`; ActionDiag `moved=true, ate=false`; GravityDiag `fell=false`; network schema 3/3 94/50 | tick1 `(8,8)→(9,8)`, energy `79970`, fatigue `100`, age1, counter0; tick2 `(9,8)→(10,8)`, energy `79940`, fatigue `200`, age2, counter0; health `100000`; supported `1` both ticks |
| **B3.2 E blocked → W** | floor + Soil columns at E probe `(11,9),(11,10)`; tick1 | intent `Move/W`, outputs `[1,0,0,0,0,0,2,0,0,0,0,0,0,0]`; Command `Move/W` | `Move succeeded`, `moved=true`, Gravity `fell=false` | `(8,8)→(7,8)`, energy `79970`, fatigue `100`, age1, counter0, supported1 |
| **B3.2 E/W blocked → N** | floor + Soil at E/W probes; tick1 | intent `Move/N`, outputs `[1,0,0,0,0,0,0,0,0,0,0,0,0,0]`; Command `Move/N` | `Move succeeded`, `moved=true`, Gravity `fell=true` | `(8,8)→(8,8)` (net unchanged), energy `79970`, fatigue `100`, age1, counter0, supported1 |
| **B3.2 E/W/N all blocked → None** | floor + Soil E/W columns + Soil N probe `(9,7)`; tick1 | intent `Move/None`, outputs all zero; Command `Move/None` | Action result `no-op (no direction)`, `moved=false, ate=false`; Gravity `fell=false` | `(8,8)` unchanged, energy `79990`, fatigue0, age1, counter0, supported1 |
| **B3.3 Food Eat** | floor; Food qty1 at N probe `(9,7)`; tick1 | intent `Eat/N`, outputs `[152,0,3,0,0,0,2,0,0,0,128,0,0,0]`; Command `Eat/N` | `Eat succeeded`, `moved=false, ate=true`; Gravity `fell=false` | `(8,8)` unchanged; Food removed; energy `80000→80990`, fatigue0, health100000, age1, counter `1`; supported1. Next tick: exploration `Move/E`, outputs `[1,0,3,0,0,0,2,0,0,0,0,0,0,0]`, body `(8,8)→(9,8)`, energy `80960`, fatigue `100`, age2, counter remains `1` |
| **B3.4 Plant Eat (first bite)** | floor; species A Plant Root `(12,8)`, Stem `(11,7)` at NE probe, Leaf `(10,6)`; initial biomass `12000`, stem/leaf tissue `6000/6000`, overlay refs `0/1/2`; tick1 | intent `Eat/NE`, outputs `[1,256,3,0,0,0,2,0,0,0,128,0,0,0]`; Command `Eat/NE` | `Eat succeeded`, `moved=false, ate=true`; Gravity `fell=false` | body `(8,8)`; biomass `11750`, stem `5750`, leaf `6000`, root `0`; overlay refs remain `0/1/2`; energy `80000→80615`, fatigue0, health100000, age1, counter1; `plants=1` |
| **B3.4 Plant depletion** | same scene, 47 Eat ticks total | tick47 intent `Eat/NE`, outputs `[1,44,3,0,0,0,2,0,0,0,6,0,0,0]`; Command `Eat/NE` | `Eat succeeded`, `moved=false, ate=true`; Gravity `fell=false` | tick47 body `(8,8)`; Plant removed (`exists=0`, `plants=0`), overlay refs root/stem/leaf `65535` (0xFFFF); energy `99990`, fatigue0, health100000, age47, counter47 |
| **B3.5 Plant tie-loop** | floor; two full Plants E probe `(11,9)`/W probe `(7,9)` (root/stem/leaf); 2 ticks | tick1 & tick2 intent `Eat/None`, outputs `[1,0,256,0,0,0,256,0,0,0,256,0,0,0]`; Command `Eat/None` | `Eat no-op (no target or consumed)`, `moved=false, ate=false`; Gravity `fell=false` | each tick body `(8,8)`; tick1 energy `79990`, age1, counter1; tick2 energy `79980`, age2, counter2; both Plants remain `plants=2`, biomass `12000` each, overlay intact |
| **B3.6 Food / full Plant competition** | floor; Food qty1 at E probe `(11,9)`; full Plant at W probe `(7,9)` (root `(6,8)`, stem `(7,9)`, leaf `(6,9)`); tick1 | intent `Eat/W`, outputs `[1,0,160,0,0,0,256,0,0,0,256,0,0,0]`; Command `Eat/W` | `Eat succeeded`, `moved=false, ate=true`; Gravity `fell=false` | body `(8,8)`; Plant W biomass `11750`, stem `5750`, leaf `6000`, overlay refs `0/1/2`; Food E remains ground (`food_units=1, ground_food=1, ground_items=1`); energy `80615`, fatigue0, health100000, age1, counter1; plants1 |
| **B3.7 Free fall → Soil landing** | floor `y=11`; body spawned `(8,4)`, supported0; 4 fall ticks + tick5 | ticks1–4 intent `Move/None`, outputs all zero; Command `Move/None`; tick5 intent `Move/E`, outputs `[1,0,3,0,0,0,2,0,0,0,0,0,0,0]`, Command `Move/E` | fall ticks: `moved=false, ate=false`, Gravity `fell=true`; tick5: `Move succeeded`, `moved=true`, Gravity `fell=false` | fall positions `(8,5),(8,6),(8,7),(8,8)`; energy `79990,79980,79970,79960`, fatigue0, health100000, ages1–4, counter0; supported0 after ticks1–3, supported1 after tick4; tick5 `(8,8)→(9,8)`, energy `79930`, fatigue100, age5, counter0, supported1 |
| **B3.7 supported=0 but Gravity blocked** | local Empty air; body `(8,4)`; Material at `(8,7)` (not a probe cell); tick1 | intent `Move/None`, outputs all zero; Command `Move/None` | `no-op (no direction)`, `moved=false, ate=false`; Gravity `fell=false` | body stays `(8,4)`, supported0, energy `79990`, fatigue0, age1, counter0; Material remains (`ground_items=1`) |
| **B3.8 Move/N + Gravity** | floor + E/W Soil columns; body `(8,8)`; tick1 | intent `Move/N`, outputs `[1,0,0,0,0,0,0,0,0,0,0,0,0,0]`; Command `Move/N` | `Move succeeded`, `moved=true, ate=false`; Gravity `fell=true`; Viewer `Position changed: yes` | start `(8,8)` → end `(8,8)` (net unchanged), energy `79970`, fatigue100, health100000, age1, counter0, supported1 |
| **B3.8 Eat + Gravity** | local Empty air; body `(8,4)`; Food qty1 at S probe `(9,7)`; tick1 | intent `Eat/S`, outputs `[0,0,0,0,140,0,0,0,0,0,128,0,0,0]`; Command `Eat/S` | `Eat succeeded`, `moved=false, ate=true`; Gravity `fell=true`; Viewer `Position changed: yes` | start `(8,4)` → end `(8,5)` (coordinates differ), Food removed, energy `80990`, fatigue0, health100000, age1, counter1, supported0 |

B2.1 depletion arithmetic (Core, verified in B2 and reproduced by B3 Plant
depletion): 47 Eat ticks because Stem (6000) receives 24 alternating bites and
reaches 0 on tick47, while Leaf (6000) has received only 23 bites (250 tissue
left); Flora Update removes zero-tissue Stem, Plant loses required Stem and is
cleared/overlay removed in tick47, discarding remaining 250 Leaf tissue.
Naive `12000/250=48` counts that unconsumed tissue.

## 4. Viewer field consistency

| Viewer field | Source of truth | Verified in B3 | Gaps / notes |
|---|---|---|---|
| Controller source | `SimulationRunner::demo_movement_enabled()` and production path | Harness startup `demo=0`; all frames production; existing Desktop tests verify default NeuralController, explicit-only Demo Wander, and no fallback on binding failure | None for production path |
| Neural Intent | Persistent `output_q8_8` of bound Factory ID0 network, `decode_action` (no re-eval) | Logged outputs exact (e.g. Food `[152,...,128]`, Plant `[1,256,...,128]`, tie `[...256...]`, gravity fall all zero); network schema3/3 94/50 | Intent is not success; action diagnostics checked separately |
| Core Command | Actual `ActionCommand` from last tick | All logged `command_action`/`command_move` match scenario intent/expected; Eat direction can be non-Move | Direction on Eat is probe direction; body does not Move for Eat |
| Action Result | `ActionExecutionDiagnostics` | `Move succeeded`, `Eat succeeded`, `Eat no-op (no target or consumed)`, `no-op (no direction)` observed; `moved` true on N+fall even though net coordinates unchanged | `moved=true` is not proof of final position change |
| Gravity Result | Separate `GravityExecutionDiagnostics` | N+fall: `moved=true, fell=true`; Eat+fall: `moved=false, fell=true`; supported1 normal: `fell=false`; supported0 blocked: `fell=false` | Separate field; not merged with Action result |
| Position | Real Core body coordinates (`World::body`) | Panel `Position: x, y` shown; logged start/end coordinates match Core for exploration, fallback, Eat, Plant, Gravity, tie, competition | N+fall net `(8,8)→(8,8)`; Viewer `Position changed` is derived OR, see §6 |
| Supported | Real `gather_sensors(...).supported` | Harness assertions/logs confirm supported `1` on floor and `0` in air/blocked case; Viewer world shows real terrain/overlay | **Viewer has no dedicated numeric `Supported` field**; only PLANT SENSORS table for plant channels + world terrain; must use Core sensor/tests/logs to inspect raw supported |
| Food / Plant | Real World Item/Plant registry/overlay | Ground food counts/units, world item count, plant count, biomass/tissue/overlay refs, Food removal, Plant depletion/overlay clearing logged and shown in frames | In screenshots the selected-organism panel is active for diagnostics; Plant detail panel is not simultaneously open (only one selection), though Root/Stem/Leaf overlay is visible in World and verified via logs/Core |
| Energy / Fatigue | Real `Organism::phys` | Energy/fatigue/health/age/counter logged exact and displayed in selected organism panel; expected changes verified after Move/Eat/fall | None |

Minor Viewer observation: `Last intent` renders `Organism::intent`, which is
updated by Move phase only; for Eat actions it retains the previous Move/None
value. Network ignores `last_intent`, and this is not conflated with Core
Command/Neural Intent in B3.

## 5. Screenshots

All are real 1440x900 32-bit BMP Viewer frames from the unmodified Viewer
rendering/control-panel code via the test-only offscreen harness. Each frame
was rendered after the stated production tick with the selected organism panel
visible.

1. **`01_default_neural_exploration.bmp`** — B3.1, tick2: initial body
   `(8,8)`, after two production `Move/E` ticks body `(10,8)`, energy `79940`,
   fatigue `200`, counter0, supported1; Neural Intent `Move/E`, outputs
   `[1,0,3,...,2,...]`, Core Command `Move/E`, `Move succeeded`, Gravity `no fall`.
2. **`02_exploration_fallback.bmp`** — B3.2 E-blocked case, tick1: initial
   `(8,8)`, Soil column blocks E probe, body `(7,8)` via `Move/W`; outputs
   `[1,0,0,0,0,0,2,...]`, Core Command `Move/W`, `Move succeeded`, Gravity
   `no fall`, energy `79970`, fatigue `100`, counter0. (E/W→N and all-blocked
   are logged/asserted separately in `capture_log.txt` to avoid duplicate
   screenshots with B3.8.)
3. **`03_food_eat.bmp`** — B3.3, tick1: Food at N probe; outputs
   `[152,0,3,0,0,0,2,0,0,0,128,0,0,0]`, Neural Intent `Eat/N`, Core Command
   `Eat/N`, `Eat succeeded`, body remains `(8,8)`, energy `80990`, counter1;
   Food removed from World; Gravity `no fall`.
4. **`04_plant_eat.bmp`** — B3.4, tick1: Root/Stem/Leaf overlay visible,
   Stem at NE probe; Neural Intent `Eat/NE`, outputs
   `[1,256,3,0,0,0,2,0,0,0,128,0,0,0]`, Core Command `Eat/NE`, `Eat succeeded`,
   body `(8,8)`, energy `80615`, counter1; Plant biomass `11750`, Stem tissue
   `5750`, Leaf `6000`, overlay refs `0/1/2`.
5. **`05_plant_depletion.bmp`** — B3.4, tick47: Plant depleted and removed;
   overlay refs all `65535`; body `(8,8)`, energy `99990`, counter47; selected
   panel diagnostics from tick47 (`Eat/NE`, `Eat succeeded`, `ate=true,
   moved=false`, Gravity `no fall`, outputs `[1,44,...,6]`). Plant no longer
   appears in World.
6. **`06_plant_tie_loop.bmp`** — B3.5, tick2: two equal full Plants E/W;
   outputs `[1,0,256,0,0,0,256,0,0,0,256,0,0,0]`, Neural Intent `Eat/None`,
   Core Command `Eat/None`, result `Eat no-op (no target or consumed)`,
   `ate=false`, body `(8,8)`, energy `79980`, counter2, both Plants visible and
   unchanged (`biomass=12000` each).
7. **`07_food_plant_competition.bmp`** — B3.6, tick1: Food at E probe, full
   Plant at W probe; outputs `[1,0,160,0,0,0,256,0,0,0,256,0,0,0]`, Neural
   Intent `Eat/W`, Command `Eat/W`, `Eat succeeded`, body `(8,8)`, energy
   `80615`, counter1; Plant W biomass `11750`, Stem `5750`, Leaf `6000`, Food
   E still visible/present (`ground_food=1, ground_items=1`).
8. **`08_gravity_landing.bmp`** — B3.7, tick5 after four free-fall ticks and
   landing: body `(9,8)` on Soil, supported1; outputs exploration E, Command
   `Move/E`, `Move succeeded`, `moved=true`, Gravity `no fall`, energy `79930`,
   fatigue `100`, age5, counter0. (Fall ticks1–4 are logged in `capture_log.txt`
   with `fell=true`, body `(8,5..8)`, supported `0→1`; separate supported0
   Material-blocked Gravity case logged and asserted, no screenshot.)
9. **`09_action_gravity_position_diagnostic.bmp`** — B3.8 Move/N + Gravity,
   tick1: E/W blocked, body starts/ends `(8,8)`; Neural Intent `Move/N`,
   Command `Move/N`, `Move succeeded`, ActionDiag `moved=true`, GravityDiag
   `fell=true`; Viewer shows `Command moved: yes`, `Gravity: fell 1 cell`, and
   **`Position changed: yes`** because Viewer computes OR of `execution.moved`
   and `gravity.fell`, even though final coordinates equal start. This is the
   known discrepancy, recorded and **not fixed** in B3. The Eat+Gravity case
   (Food S, body `(8,4)→(8,5)`, `ate=true, moved=false, fell=true`, Viewer
   `Position changed: yes`) is logged/asserted separately in `capture_log.txt`.

Screenshot metadata: all files are 1440x900 32-bit BMP, 5,184,138 bytes;
distinct SHA-256 hashes recorded in `capture_harness` log/evidence directory
(check `sha256sum evidence/stage-06/phase-6.3-b3/*.bmp`).

## 6. Known discrepancies / limitations found in B3

1. **Viewer `Position changed` OR semantics:** Viewer computes
   `execution.moved || (gravity.valid && gravity.fell)` rather than comparing
   actual previous/current body coordinates. For Move/N + Gravity fall,
   `moved=true` and `fell=true` but body ends at `(8,8)` (same as start), yet
   Viewers shows `Position changed: yes`. For Eat+Gravity, `moved=false`,
   `fell=true`, body changes `(8,4)→(8,5)`, Viewer shows `yes` (correct net
   change but not because of a Move). Not fixed in B3; screenshot 09 and
   `capture_log.txt` document it.
2. **Viewer lacks explicit numeric `Supported` field:** selected-organism panel
   shows position/energy/health/fatigue/age/counter/intent/diagnostics/
   inventory and Plant sensor table shows plant channels, but raw
   `supported` is not a separate displayed field. Supported values were verified
   through Core `gather_sensors` assertions/logs and world terrain/rendering.
3. **Selected Plant panel vs organism diagnostics:** only one selection mode is
   active at a time; B3 screenshots keep the organism selected to show
   Neural Intent/Core Result/Action/Gravity diagnostics. Root/Stem/Leaf overlay
   and depletion/overlay clearing are visible in World and verified via
   `Plant`/overlay logs; Plant detail panel (biomass/tissue/segments) is not
   open simultaneously in these frames.
4. **Viewer `Last intent` field:** it reflects `Organism::intent` (set in Move
   phase); Eat actions do not update it, so it may show a previous Move/None
   value. It is distinct from Neural Intent/Core Command and not used by the
   network.
5. **Capture automation:** official `neuralworld_desktop` capture CLI modes are
   fixed historical demo/plant/sensors scenarios; they do not accept arbitrary
   B3 scenes. B3 screenshots were therefore produced by the test-only
   offscreen harness in this evidence directory using unmodified Viewer UI code
   and unmodified production `SimulationRunner`/Core. No production Desktop
   setup API or Viewer code was changed.
6. **Harness scene setup:** reset of `SimulationSession` and local terrain cell
   setup used existing test access; Plant Root/Stem/Leaf fixture relocation used
   existing test access to place segments at exact probe cells; carried/ground
   item setup used existing public `spawn_item`. None of this is production
   setup code; the harness is not part of the project build.
7. **Windows runtime** was not executed in this environment (see §8); backend
   verification on Windows remains a manual owner step.
8. **B3.2 screenshot scope:** screenshot 02 shows E→W fallback; E/W→N and
   all-blocked→None are verified by harness assertions/logs rather than
   duplicate screenshots, avoiding redundant images. Similarly B3.8 has one
   screenshot for Move/N+Gravity and logs/assertions for Eat+Gravity.

## 7. Build / verification results

| Check | Result |
|---|---|
| GCC Core `nw_tests` | **845 passed** |
| GCC CTest (`build/linux-native`) | **2/2 passed** (`unit_tests`, `smoke_reproducibility`) |
| Clang Core `nw_tests` | **845 passed** |
| Clang CTest (`build-clang`) | **2/2 passed** |
| ASan/UBSan Core `nw_tests` | **845 passed** |
| ASan/UBSan CTest (`build-san`) | **2/2 passed** |
| Linux Desktop build (`linux-native-desktop-deps`) | **OK** (`cmake --build --preset linux-native-desktop-deps`; no production source changes) |
| Desktop tests / CTest | **nw_desktop_runner_tests passed; CTest 3/3 passed** (`desktop_runner_tests`, `unit_tests`, `smoke_reproducibility`) |
| B3 Viewer capture harness | **B3_CAPTURE_FAILURES=0**, all 9 screenshots produced |
| MinGW Core build (`windows-x64-mingw-core`) | **OK** (`nw_tests.exe`) |
| MinGW Desktop build (`windows-x64-mingw-desktop-deps`) | **OK** (existing `neuralworld_desktop.exe` target up-to-date; production source unchanged) |
| MinGW package (`package-windows`) | **OK — published `dist/windows-x64`** |
| `git diff --check` | **clean (0)** |

Compiler/dependency versions used:

- GCC `g++ (Alpine 15.2.0) 15.2.0`; Clang `Alpine clang version 22.1.3`;
  MinGW `x86_64-w64-mingw32-g++ (GCC) 15.2.0`; CMake `4.2.3`; Ninja `1.9`.
- SDL3 CMake tag `4efb4a0d95e8187a77f2574d197e6843e483c5bf` (built shared lib
  version 0.4.22); Dear ImGui commit
  `1ddd7ee13d12cf2663ca175141e38398fab39711`.
- Linux captures: headless `SDL_VIDEODRIVER=offscreen`,
  `SDL_AUDIODRIVER=dummy`.

## 8. Windows x64 package build and runtime status

- `cmake --build --preset windows-x64-mingw-core -j4` completed successfully.
- `cmake --build --preset windows-x64-mingw-desktop-deps -j4` completed
  successfully (desktop executable target up-to-date; no production changes
  since last build).
- `cmake --build --preset windows-x64-mingw-desktop-deps --target
  package-windows` completed successfully and published:
  - `dist/windows-x64/NeuralWorld.exe` (1,649,728 bytes; SHA-256
    `e5bc1ac0a0d8163159193e668e337af4c0d17aaf26d1342a80f837d4ea24adcc`)
  - `dist/windows-x64/SDL3.dll` (5,301,124 bytes; SHA-256
    `5a7dcb893320dae4b5b2eb5e34b02459beb7438771755499e08114683edd6f31`)
  - `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll`
  - `dist/windows-x64/manifest.json` (`schema=neuralworld.windows-package.v1`,
    root `NeuralWorld.exe`, all file hashes/sizes listed in manifest)
- No ZIP was created.
- **Windows runtime acceptance was NOT performed** (no Windows host available
  to this agent). No Windows screenshots are claimed; all screenshots are Linux
  offscreen Viewer captures from the unmodified Viewer code. Owner manual
  Windows checklist:
  1. Launch `dist\windows-x64\NeuralWorld.exe`; confirm default paused D2 scene
     with 8 organisms, 12 Food, 6 Material; Controller label
     `NeuralController (production)`, Demo Wander off by default.
  2. Step/Start several ticks; verify selected organism position/energy/fatigue/
     counter, Neural Intent outputs, Core Command/Result, and Gravity result are
     consistent; verify Demo Wander only activates explicitly and binding
     failure does not fall back to Wander.
  3. Check Food Eat, Plant overlay/depletion (if using available plant controls),
     and the documented `Position changed` OR behavior on Move/N+Gravity.
  4. Confirm `NeuralWorld.exe` and all manifest DLLs load on Windows without
     missing dependencies.

## 9. Reproduction

- Full raw scenario log: `capture_log.txt` (shows startup, every scenario's
  Neural Intent outputs, Core Command, Action result, Gravity result, start/end
  coordinates, energy/fatigue/health/age/counter/supported, Food/Plant state).
- Test-only harness source: `capture_harness.cpp` (included for auditability;
  not added to production build). It includes the unmodified Viewer code
  (`desktop/src/desktop_main.cpp` with original `main` renamed), uses
  `SimulationRunner` production ticks, and writes 1440x900 BMP files from the
  actual SDL/ImGui framebuffer.
- Harness compilation used the existing `build/linux-native-desktop-deps`
  libraries (`libnw_desktop_runner.a`, `libnw_imgui.a`, `libSDL3.so.0.4.22`,
  `libnw_core.a`) and include paths from that build; run with
  `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy`.
- Existing Desktop tests can be rerun with:
  `ctest --test-dir build/linux-native-desktop-deps --output-on-failure`.

## 10. Production-change and Git confirmation

- No Core production, Desktop production, Viewer production, Factory ID0/ID1,
  topology/weights, sensor schema, decoder, ActionCommand, tick order, Gravity,
  Food/Plant mechanics, Snapshot v3, state hash, or CMake files were modified.
- B3 created only new evidence files under
  `evidence/stage-06/phase-6.3-b3/` (`REPORT.md`, screenshots,
  `capture_log.txt`, `capture_harness.cpp`). All pre-existing modified/untracked
  files from Stage 06.1–06.3-B2 remain preserved.
- Branch/HEAD remain `main` /
  `8501debd7c1ed1c3336169028b54204286178a40`. No commit or staging was
  performed.
