# Stage 06.2-D2 — 2D Desktop Demo Scene

Status: implemented in the working tree (not committed). Core scene setup API
(D1), production network, schema, tick mechanics, Snapshot v3, hashes,
roadmap and Stage 07 were not changed.

## 1. Scene configuration

| Parameter | Value |
|---|---|
| World | `384 × 224` |
| Cave | `24 × 14`, generated at `x=180..203`, `y=105..118` |
| Seed | `123456789` |
| Organisms | `8` |
| Food items | `12` |
| Material items | `6` |
| Initial simulation state hash | `96821F0E2DEFB093` |

All scene construction uses only the D1 public `SimulationSession` APIs:
`move_soil` for Soil columns/platforms, `spawn_organism_at` for exact organism
placement, and `spawn_item` for Food/Material. All calls happen in
`SimulationRunner::create_world` before the first `tick()`. No mutable World,
test access, Registry editing, or direct body-coordinate modification is used
in production Desktop code.

## 2. Geometry

Cave rectangle is `x=180..203, y=105..118`; row `y=119` is the existing Soil
floor (support for `body.y = 116`). Internal Soil support columns/platforms
built via `move_soil` from the ceiling Soil layer:

| Column group (x) | Soil rows (y) | Height | Supports body row |
|---|---|---:|---:|
| `183..185` | `114..118` | 5 | `y=111` |
| `189..191` | `114..118` | 5 | `y=111` |
| `195..197` | `111..118` | 8 | `y=108` |
| `201..203` | `111..118` | 8 | `y=108` |

- Total Soil cells inside the generated cave: **78**.
- Free upper horizontal passage: rows `y=105..107` are Empty across the full
  cave width (`x=180..203`, height 3 cells).
- Open routes between column groups: x gaps `180..182`, `186..188`,
  `192..194`, `198..200` (and upper open area above platforms).
- World `stabilize()` is owned by D1 `move_soil`; all setup calls succeeded and
  the resulting World remains valid. Extracted ceiling Soil leaves narrow shaft
  holes at the same x groups: `183..185 / 189..191` rows `y=100..104`, and
  `195..197 / 201..203` rows `y=97..104`.

## 3. Initial organism positions and support

All 8 organisms are created with `spawn_organism_at` in deterministic order;
all nine cells of each body are Empty terrain with no items/overlap; each body
is 3×3 and pairwise non-overlapping.

| ID (slot/gen) | Body (x,y) | Supported at first tick | Support cells (`y+3`, x..x+2) |
|---|---|---:|---|
| 0/1 | `(180, 116)` | 1 | `(180..182, 119)` Soil (cave floor) |
| 1/1 | `(186, 116)` | 1 | `(186..188, 119)` Soil (cave floor) |
| 2/1 | `(192, 116)` | 1 | `(192..194, 119)` Soil (cave floor) |
| 3/1 | `(198, 116)` | 1 | `(198..200, 119)` Soil (cave floor) |
| 4/1 | `(183, 111)` | 1 | `(183..185, 114)` Soil platform |
| 5/1 | `(189, 111)` | 1 | `(189..191, 114)` Soil platform |
| 6/1 | `(195, 108)` | 1 | `(195..197, 111)` Soil platform |
| 7/1 | `(201, 108)` | 1 | `(201..203, 111)` Soil platform |

Distribution: 8 distinct X values, 3 distinct Y values (`116`, `111`, `108`);
minimum body separation is non-overlapping 3×3 bodies. `supported = 1` was
verified for all 8 organisms through real `gather_sensors` before the first
tick (the same sensor state consumed by the first production neural tick).

## 4. Food and Material placement

All items are real Core ground items (`spawn_item`), on Empty cells inside the
cave, not occupying body cells or Soil. Coordinates are absolute (world):

**Food (12, 3 per spatial quadrant):**
- NW quadrant (`x<192, y<110`): `(184,108)`, `(186,107)`, `(188,109)`
- SW quadrant (`x<192, y>=110`): `(180,111)`, `(182,113)`, `(186,112)`
- NE quadrant (`x>=192, y<110`): `(192,107)`, `(198,109)`, `(200,109)`
- SE quadrant (`x>=192, y>=110`): `(192,112)`, `(198,111)`, `(200,112)`

Several Food cells are directly at platform-organism probes:
`(186,112)` east of organism 4/1, `(192,112)` east of 5/1, `(198,109)` east
of 6/1, `(200,109)` west of 7/1.

**Material (6, separated from Food clusters in lower band y=114..115):**
- `(187,114)`, `(188,114)`, `(188,115)`
- `(193,114)`, `(194,114)`, `(193,115)`

Food counts and quadrant distribution are asserted by Desktop tests; Material
does not share coordinates with Food and stays spatially separate from the
Food quadrants.

## 5. Determinism

Repeated `SimulationRunner::initialize` with the same seed/config/setup
sequence produces:
- identical simulation state hash `96821F0E2DEFB093`;
- identical session state hash (test access comparison);
- identical body positions, terrain cells, and item occupancy/coordinates.

`Reset` restores the initial scene and the same initial hash
(`01_initial_world` and `07_reset_same_seed` capture logs both show
`96821F0E2DEFB093`). No wall clock, floating-point coordinate selection, or
non-Core RNG is used; the layout is fixed coordinates and fixed call order.

## 6. Neural behavior / Viewer diagnostics

- Production default remains the internal `NeuralController` (factory ID 0,
  schema 3, 50 synapses); `demo_movement_enabled_` stays false by default.
- Demo Wander remains opt-in via checkbox; no automatic fallback on neural
  binding failure.
- Existing Viewer diagnostics remain unchanged in meaning: Controller, Neural
  Intent (action/dir + outputs), Core Command, Core Result, Position changed.
  Selected organism panel works for any of the 8 organisms in the new scene.
- Real capture logs show new scene under production NeuralController
  (`demo_move=0`): initial scene, first neural tick, and 200-tick probe show
  real Move/Eat outcomes (Food quantity decreased from 12 items/60 units in
  tests/probe; capture logs show neural_controller food=9 units=45 after
  demo→neural switch).

## 7. Tests and builds

New Desktop tests (`desktop/tests/test_sim_runner.cpp`):
- `test_demo_scene_2d_geometry_and_spawns` — exact 384×224 world, cave 24×14
  at `(180,105)`, 8 organisms, exact positions, X/Y distribution, non-overlap,
  3×3 body cells, all 8 `supported=1`/support Soil rows, exact 78 cave Soil
  cells/column groups, free 3-cell upper passage.
- `test_demo_scene_2d_items_and_quadrants` — exactly 12 Food/6 Material,
  expected coordinates/categories, 3 Food in each of 4 quadrants, Material
  separated, real Core occupancy/terrain checks.
- `test_demo_scene_2d_deterministic` — identical state/session hashes,
  positions, terrain and item occupancy across repeated initialization.
- `test_demo_scene_setup_closed_after_first_tick` — production default neural
  after first tick, setup APIs reject post-tick calls and hashes unchanged.
- `test_demo_scene_setup_failure_is_explicit` — incompatible cave geometry
  causes explicit initialization error, no silent continuation, no Demo
  Wander fallback.
- Existing Desktop tests remain active; snapshot diagnostics size expected
  updated only for new `384×224` world (`165552 + 384*224 = 251568`).

Results:

| Check | Result |
|---|---|
| GCC Core `nw_tests` | **784 passed** |
| GCC CTest | **2/2 passed** |
| Clang Core / CTest | **784 passed**, **2/2 passed** |
| ASan/UBSan Core / CTest | **784 passed**, **2/2 passed** |
| Desktop Linux build + tests | build OK; runner tests passed |
| Desktop CTest | **3/3 passed** (runner, unit, smoke) |
| MinGW Core | `nw_tests.exe` build OK |
| MinGW Desktop | `neuralworld_desktop.exe`, `nw_desktop_runner_tests.exe` build OK |
| MinGW package | `package-windows` published artifact to `dist/windows-x64` |
| Windows runtime | Not run; acceptance not claimed |

Artifact `dist/windows-x64/` contains `NeuralWorld.exe`, `SDL3.dll`,
`libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll`, `manifest.json`.

## 8. Captures

Real Linux SDL offscreen captures (not drawn illustrations):
- `01_2d_scene_initial.bmp` — `--capture` initial world frame showing 2D cave,
  Soil platforms/columns, 8 organisms at varied heights, Food/Material.
- `02_2d_scene_neural_diagnostics.bmp` — `--capture-sensors` first production
  NeuralController frame (`demo_move=0`) with selected organism diagnostics.

Windows Viewer manual acceptance remains for the owner.

## 9. Known limitations

1. Soil platforms/columns are constructed from ceiling Soil via D1 `move_soil`;
   this leaves narrow Empty shafts in the ceiling Soil above the column groups
   (World stabilizes them; cave remains valid).
2. Approved exploration policy E→W→N remains; some floor organisms may move off
   the supported floor or hit obstacles and become neutral/unsupported after
   later ticks. Initial `supported=1` is verified for all 8 at the first tick.
3. Setup failure (e.g., changed cave dimensions) reports an explicit error and
   leaves runner uninitialized; no silent geometry fallback.
4. No Core mechanics, network, schema, tick order, Snapshot v3 or hash changes;
   only Desktop scene construction/tests/evidence.
5. Windows runtime was not executed in this environment; only MinGW
   build/package was verified.
