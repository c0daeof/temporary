# Stage 06 Roadmap Revision — Audit Report

## Baseline

- Branch: `main`
- HEAD: `8501debd7c1ed1c3336169028b54204286178a40`
  (`Stage 05-B: complete flora and snapshot v3`)
- Initial `git status --short`: clean (no modified/untracked files).
- Initial `git diff --check`: clean.

## Documents inspected

- `docs/PROJECT_ROADMAP.md` (stage map, dependency table, all Stage 05–11
  sections)
- `docs/stages/README.md` (stage file table and Stage 05 status paragraph)
- `docs/stages/STAGE_05_DESIGN.md` (no Stage 06/07 references found)
- `docs/stages/STAGE_03_DESIGN.md` (§5.3 line 608 referenced Stage 06 for
  genome replacement)
- Existing Stage 06/07 documents: none exist (`STAGE_06.md`/`STAGE_07.md` were
  listed as not prepared); only roadmap sections existed.
- `docs/PROJECT_SPECIFICATION.md`, `README.md`, architecture docs
  (`CONTROLLER.md`, `SENSORS.md`, `SIMULATION.md`, `ORGANISM_PHYSIOLOGY.md`,
  `DESKTOP_WORLD_VIEWER.md`, `SIMULATION_SESSION.md`) searched for Stage 06/07,
  genetics, reproduction, learning, evolution and neural behavior references.
- Source inspected read-only for the Stage 06 execution path:
  `core/src/simulation.cpp`, `neural_controller.cpp`, `neural_network.cpp`,
  `neural_io.cpp`, `neural_factory.cpp`, `simulation_session.cpp`,
  `desktop/src/sim_runner.cpp`, `desktop/src/desktop_main.cpp`.

## Documents changed / created

Changed:
- `docs/PROJECT_ROADMAP.md` — stage map rows 06–09 and dependencies, Stage 05-B
  commit/acceptance status, new Stage 06 Neural Behavior section, Stage 06
  Genetics renamed to Stage 07 Genetics and Reproduction (content preserved;
  dependency on Stage 06 recorded), old Stage 07 Learning/Memory preserved as a
  deferred goal with unresolved placement, revision note.
- `docs/stages/README.md` — stage table rows updated (new planning doc; Stage 07
  genetics), revision note, Stage 05-B accepted/committed status, Stage 06
  planning reference.
- `docs/stages/STAGE_03_DESIGN.md` — updated the single Stage 06 genome
  reference to Stage 07 (Genetics and Reproduction; previously Stage 06).

Created:
- `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md` — Stage 06 planning document
  (purpose, scope/non-goals, dependencies, source-verified execution path,
  06.1–06.6 candidates, vertical scenario, mandatory acceptance criteria,
  Windows Viewer acceptance, embedded constraints, open questions, explicit
  "implementation not started").
- `docs/analysis/stage06_roadmap_revision/ROADMAP_REVISION_REPORT.md` (this
  report).

No production Core, public header, test, binary layout, Snapshot v3, state
hash, neural behavior, Viewer code or build architecture was modified.

## Old → new stage mapping

| Old | New |
|---|---|
| Stage 06 — Генетика и размножение | **Stage 07 — Genetics and Reproduction** (content preserved; dependency extended with Stage 06) |
| Stage 07 — Индивидуальное обучение и память | **Deferred goal (previously Stage 07)** — goal preserved, stage placement unresolved (owner decision); not part of new Stage 06 or 07 |
| (no equivalent) | **Stage 06 — Neural Behavior** (new; first real neural-network-controlled movement/Eat in production Core, visible in Windows World Viewer) |
| Stage 08 — Полноценное поведение | Stage 08 unchanged number/content; dependency updated to new 06/07; learning/memory is not a mandatory dependency |
| Stage 09 — Эволюция и длительные эксперименты | Stage 09 unchanged; dependency range 05–08 still valid and includes new 06/07 |
| Stage 10 — Desktop-интерфейс и сохранения | Unchanged (01–09 incl. 02.7) |
| Stage 11 — Переносимость и ESP | Unchanged (00–10) |

## Dependency changes

- Stage 06 (Neural Behavior) depends on Stages 03, 04, 05 (incl. 05-B) and the
  existing Viewer infrastructure for the visible result. No dependency on
  genetics/reproduction or learning/memory.
- Stage 07 (Genetics and Reproduction) previously depended on 03, 04, 05; it now
  also depends on **Stage 06** because it must inherit and modify the working
  neural controller representation established by Stage 06.
- Stage 08 (Full behavior) previously depended on old 06 (genetics) and old 07
  (learning/memory). It now depends on new 06 (Neural Behavior) and new 07
  (Genetics and Reproduction). Individual Learning and Memory is a deferred
  goal and is **not** a mandatory dependency of Stage 08; its roadmap placement
  requires a separate owner decision.
- Stage 09 (Evolution) dependency `05–08` remains valid: the range now includes
  new Stage 06, Stage 07 and Stage 08.
- No later stage depends on old Stage 06 beyond Stages 08 and 09 (both covered
  above). No circular dependency was introduced: 06 excludes
  genetics/reproduction; 07 depends on 06.

## Unchanged later stages

Stages 08, 09, 10 and 11 retain their numbers and existing roadmap goals;
Stage 08's content and Stage 09's content are not rewritten. Only dependency
references were clarified in the stage map.

## Potential conflicts / unresolved items

1. **Displaced old Stage 07 (Individual learning and memory):** the goal is
   preserved verbatim, but its new stage placement is unresolved. No later
   stage was renumbered and no new stage was invented. It is not a mandatory
   dependency of Stage 08; its roadmap placement requires a separate owner
   decision.
2. **Stage 06 production default network:** the current default schema-3
   factory builds 94 neurons with **no synapses**, so current production default
   neural actions are no-ops; Desktop uses a temporary `WanderController`/manual
   override. Stage 06 must define a real production network/topology within the
   frozen schema/factory identity contract (factory IDs 0 = schema-3 default,
   1 = schema-2 historical default). Whether to evolve `build_default_network`
   or add an approved factory is an open question; adding a factory ID would
   require owner approval.
3. **Snapshot v3/hash impact:** changing the default bound network changes
   controller state hashes for bound slots; Stage 06 must preserve format/hash
   contracts while updating behavioral evidence/known test expectations as
   approved.
4. **Move/Eat output semantics:** `decode_action` picks movement and action
   outputs independently; `ActionCommand` carries one action and one direction;
   Eat with a direction does not move. Stage 06 must define network output
   encoding/priority explicitly rather than hardcoding external rules.
5. **Sensor-to-action policy and behavior differentiation methodology** need
   explicit design during Stage 06.1/06.2.

## Stage 06 proposed subphases (summary)

06.1 Neural Execution Audit; 06.2 Production Inference Integration;
06.3 Neural Movement; 06.4 Neural Eat; 06.5 Behavior Differentiation;
06.6 Determinism and Viewer Acceptance. Full details and acceptance criteria are
in `docs/stages/STAGE_06_NEURAL_BEHAVIOR.md`.

## Verification

- `git diff --check`: clean.
- No production/test/binary/snapshot/hash/neural/viewer/build files changed;
  changes are documentation only (roadmap, stage index, Stage 03 design
  cross-reference, new planning/audit docs).
- Stage 03–05 history and acceptance records were not rewritten; Stage 05-B is
  recorded as accepted and committed at `8501debd7c1ed1c3336169028b54204286178a40`.
- No commit, staging, push or other prohibited Git operation was performed.
- Stage 06 implementation has not started.
