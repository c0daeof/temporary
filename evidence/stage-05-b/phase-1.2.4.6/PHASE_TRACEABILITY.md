# Phase 1.2.4.6 — Phase Traceability Matrix

Evidence references use exact repository paths. "Owner acceptance" means
recorded by the owner in the phase directives/conversation; no separate signed
artifact exists in the repository for every phase.

| Phase | Implementation evidence | Test evidence | Windows evidence | Owner acceptance |
|---|---|---|---|---|
| 1.2.4.1 NWS3 container | `core/src/snapshot.cpp`; `docs/stages/STAGE_05_DESIGN.md` §8.2/§23; plan §13.9 historical note | `tests/test_snapshot_v3.cpp` — 6 container tests (magic/version, header, directory, footer/section CRC, measure limits, reserved/extra bytes) | Included in 1.2.4.5 MinGW builds/package; owner Windows runtime 1.2.4.5 | Recorded accepted (phase directive); no dedicated phase evidence dir |
| 1.2.4.2.1 WORLD | `evidence/stage-05-b/phase-1.2.4.2/{BINARY_LAYOUT_AUDIT,STAGING_AND_ERROR_AUDIT,ALLOCATION_DEPENDENCY_AUDIT,WORLD_ITEMS_TEST_MATRIX,REGRESSION_RESULTS}.md`; plan §13.1 | `tests/test_snapshot_v3_world.cpp` (W1–W15 + writer tests + H hardening; 20 WORLD-only) | As above | Recorded accepted |
| 1.2.4.2.2 ITEMS | same `phase-1.2.4.2` evidence (ITEMS matrix/boundary) ; plan §13.2 | `tests/test_snapshot_v3_items.cpp` (I1–I21 + boundary + H stress; 31) | As above | Recorded accepted |
| 1.2.4.2.2-T ITEMS coverage | same `phase-1.2.4.2` evidence ; plan §13.2-T | Same ITEMS tests (boundary/value/generation/canonical) | As above | Recorded accepted |
| 1.2.4.2.3 joint WORLD+ITEMS | same `phase-1.2.4.2` evidence ; plan §13.3 | `tests/test_snapshot_v3_world_items.cpp` (X1–X8 + H; 14) | As above | Recorded accepted |
| 1.2.4.2.4 hardening/evidence | same `phase-1.2.4.2` evidence (5 docs) ; plan §13.4 | H1–H7 tests across WORLD/ITEMS/joint | As above | Recorded accepted |
| 1.2.4.3 PLANTS + overlay | `evidence/stage-05-b/phase-1.2.4.3/{PLANTS_BINARY_LAYOUT_AUDIT,OVERLAY_RECONSTRUCTION_AUDIT,STAGING_AND_ERROR_AUDIT,ALLOCATION_DEPENDENCY_AUDIT,PLANTS_TEST_MATRIX,REGRESSION_RESULTS}.md`; plan §13.6 | `tests/test_snapshot_v3_plants.cpp` (21 P/O), `tests/test_snapshot_v3_world_items_plants.cpp` (11 J) | As above | Recorded accepted |
| 1.2.4.4 SIMULATION | `evidence/stage-05-b/phase-1.2.4.4/{SIMULATION_BINARY_LAYOUT_AUDIT,UNIFORM_COUNTER_AUDIT,OWNERSHIP_VALIDATION_AUDIT,TUNING_AND_PLANTS_VALIDATION_AUDIT,STAGING_AND_ERROR_AUDIT,ALLOCATION_DEPENDENCY_AUDIT,SIMULATION_TEST_MATRIX,REGRESSION_RESULTS}.md`; plan §13.7 | `tests/test_snapshot_v3_simulation.cpp` (15 S), `tests/test_snapshot_v3_ownership_tuning.cpp` (12 U + 5 T), `tests/test_snapshot_v3_full_prefix.cpp` (9 R) | As above | Evidence complete; **separate owner-acceptance record not found** |
| 1.2.4.4-T Uniform continuation | `evidence/stage-05-b/phase-1.2.4.4-t/{UNIFORM_CONTINUATION_TEST,REGRESSION_RESULTS}.md`; plan §13.8 | `snapshot_v3_uniform_counter_continuation` in `tests/test_snapshot_v3_full_prefix.cpp` | As above | Evidence complete; **separate owner-acceptance record not found** |
| 1.2.4.5 CONTROLLER + full restore + hash | `evidence/stage-05-b/phase-1.2.4.5/{CONTROLLER_LAYOUT,CONTROLLER_VALIDATION,TRANSACTIONAL_RESTORE,STATE_HASH_V3,BEHAVIORAL_CONTINUATION,REGRESSION_RESULTS}.md`; `docs/analysis/stage05_b_1_2_4_5/CONTROLLER_AND_HASH_DECISION_PROPOSAL.md`; plan §13.9 | `tests/test_snapshot_v3_controller.cpp` (16), `test_snapshot_v3_hash.cpp` (6), `test_snapshot_v3_behavioral.cpp` (2) | `dist/windows-x64` package; owner manually launched/checked Windows build (all Windows tests passed, per phase directive) | Recorded accepted; owner Windows runtime confirmed |
| 1.2.4.6 finalization | `evidence/stage-05-b/phase-1.2.4.6/*` (this directory); plan §13.10 | Regression re-run 768/768 GCC/Clang/ASan; CTest matrix | Rebuilt MinGW core + Windows package on Linux; runtime not re-run here | **Awaiting owner acceptance** |

## Count progression (consistent)

`657` (pre-1.2.4.2) → `670` (1.2.4.2) → `702` (1.2.4.3) → `743` (1.2.4.4) →
`744` (1.2.4.4-T) → `768` (1.2.4.5). 1.2.4.6 re-run confirms **768 passed**.

## Evidence gaps / unconfirmed claims

- No dedicated `evidence/stage-05-b/phase-1.2.4.1/` directory; container test
  evidence lives in `tests/test_snapshot_v3.cpp` and the design/plan docs.
- Owner-acceptance records for 1.2.4.4 and 1.2.4.4-T are not separately stored;
  task text records acceptance for 1.2.4.1, 1.2.4.2, 1.2.4.3 and 1.2.4.5.
- Owner Windows Runtime pass for 1.2.4.5 is recorded in the task/directive, not
  as a repository artifact; it was not re-run on this Linux host.
- Historical per-phase counts cannot be independently re-run (only the current
  aggregate 768 is re-run); they are internally consistent with the sequence.
- Planning-time baseline "605 Core tests" in the plan §1.3 is historical and
  stale relative to the current 768.
