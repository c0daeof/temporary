# Phase 1.2.4.6 — No-Consumer Baselines

Actual conditions verified from source. An API, sensor channel, data structure
or test fixture is not counted as a complete consumer.

## 1. Plant suitability

- Producer/API: `environment_is_suitable()` in
  `core/include/neuralworld/environment_tuning.h:14-19`.
- Consumer: `Simulation::update_flora()` in `core/src/simulation.cpp:1137-1190`
  gates Regeneration/Growth on suitability.
- Tests: `tests/test_stage05_types.cpp:236-241`.
- No other production consumer (no state decision, no separate sensor channel,
  no Viewer alert).
- Deferred next step: none required for 05-B; future ecology/tuning work may
  extend its use.

## 2. Plant sensors and schema 3 consumption

- Producer: `Sensors::plant_present[8]` / `plant_edible[8]`
  (`core/include/neuralworld/sensors.h:35-36`), filled by the Simulation-aware
  `gather_sensors` (`core/src/sensors.cpp:140-197`).
- Schema 3 encoding: input channels 64..71 (present) and 72..79 (edible) in
  `core/src/neural_io.cpp:115-122`; `NeuralInputs` has 80 channels
  (`neural_network.h:115`).
- Consumption by inference: `Network::evaluate()` uses these inputs, but the
  default factory builds 80 input + 14 output neurons and **no synapses**
  (`core/src/neural_factory.cpp:15-50`), so all outputs are 0 and
  `decode_action()` (`neural_io.cpp:127-163`) returns no movement/action.
- Tests: `tests/test_plant_sensors.cpp` verify producer/encoding only.
- Deferred next step: neural inference and inference-driven behavior
  (post-Stage 05-B roadmap focus).

## 3. Plant Eat integration

- Status: **implemented and consumed** by `Simulation::tick()` interaction phase
  (`core/src/simulation.cpp:1493-1658`): Item-food priority, Plant Eat on the
  probe cell, 250-unit bite, tissue/biomass reduction, nutrition energy,
  uniform-attempt counter increment (including no-op).
- Tests: `tests/test_plant_eat.cpp`, `tests/test_snapshot_v3_full_prefix.cpp`
  (uniform continuation). Not deferred.

## 4. Growth and Regeneration consumers

- Status: **implemented and consumed** by `Simulation::update_flora()`
  (`core/src/simulation.cpp:1137-1348`), called from `Simulation::tick()`
  (`simulation.cpp:1742`): structural cleanup/death, environment-gated
  Regeneration/Growth, overlay reinstall, `stabilize` on occupancy change.
- Tests: `tests/test_plant_growth.cpp`, `tests/test_plant_registry.cpp`. Not
  deferred.

## 5. Fungi / Mycelium consumers

- Status: **none implemented**.
- Only frozen Snapshot v3 reserved identifiers exist: `kV3FungiId` (`0x5546`),
  `kV3FungiSectionSize` (`4612`), optional-section container policy in
  `core/src/snapshot.cpp:461-469,2261,2285-2286`; `restore_full_v3` rejects a
  presented FUNGI section (`snapshot.cpp:4468-4471`).
- No Fungi/Mycelium Core types, registry, overlay, ItemKinds (`Spore`,
  `Mushroom` are reserved but rejected by current Item validation), or UI.
- Deferred to Stage 05-D.

## 6. Snapshot v3 restore usage outside intended internal/test path

- Public `core/include/neuralworld/snapshot.h` exposes only
  `snapshot_measure_v3`, `snapshot_validate_v3` and historical
  `snapshot_write_v2`. No public v3 writer or restore exists.
- Full container writer/restore (`write_full_v3_container`, `restore_full_v3`)
  live in `snapshot_v3_internal` and are declared only in
  `tests/snapshot_v3_controller_layout.h`; callers are test helpers
  (`tests/snapshot_v3_controller_support.h`) and tests.
- Desktop uses only `snapshot_measure_v3` diagnostics
  (`desktop/src/sim_runner.cpp:429-438`); no restore/load call exists.
- Deferred next step: public/consumer integration is not part of 05-B; a future
  approved phase may expose a full v3 API.

## 7. Viewer Save/Load UI

- Status: **absent**. Desktop snapshot panel only shows format/measure/error
  diagnostics (`desktop/src/desktop_main.cpp:494-505`) and states Save/Load UI
  is not part of the phase (the text still references Stage 04.6 — stale UI
  string).
- `docs/architecture/DESKTOP_WORLD_VIEWER.md` confirms Viewer does not implement
  Snapshot binary/Save/Load.
- Deferred (owner-approved exclusion; Stage 10 direction).

## 8. Neural inference / action integration limitations

Distinguished explicitly:

- **Network structure and serialization**: `Network`/`Neuron`/`Synapse`
  (128/192 capacity), `NeuralController` slots, CONTROLLER v3 section and
  `state_hash_v3` are implemented.
- **Inference**: `Network::evaluate()`, `encode_sensors`/`decode_action`,
  `NeuralController::decide()` binding/building/validating/evaluating are
  implemented; `SimulationSession::tick()` invokes
  `simulation_.tick(controller_)` (`simulation_session.cpp`).
- **Inference-driven organism behavior**: **not meaningfully active in the
  production default path.** `build_default_network_for_schema`
  (`neural_factory.cpp:8-41,45-50`) adds input/output neurons only with **no
  synapses**; `SimulationSession::create` accepts only the two default
  factories (`simulation_session.cpp`), both synapse-less. Therefore default
  outputs are 0 and decoded commands are no-ops. Desktop uses a temporary
  deterministic `WanderController`/manual override for demonstration and
  explicitly documents that the standard network has no synapses
  (`desktop/src/desktop_main.cpp:860-870`; `desktop/src/sim_runner.cpp:387-397`).
  The Phase 1.2.4.5 behavioral test uses a test-only custom schema-3 network to
  prove controller-driven action continuation; it is not default production
  behavior.
- Deferred next step (roadmap direction, not started in 1.2.4.6): real neural
  inference and inference-driven organism behavior. No fake or heuristic
  behavior path was added.
