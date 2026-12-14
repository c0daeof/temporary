add_executable(nw_tests
    test_main.cpp
    test_config.cpp
    test_carry.cpp
    test_decay_rest.cpp
    test_controller.cpp
    test_environment.cpp
    test_log.cpp
    test_hash.cpp
    test_inventory.cpp
    test_item.cpp
    test_movement.cpp
    test_neural_network.cpp
    test_neural_io.cpp
    test_neural_factory.cpp
    test_neural_controller.cpp
    test_organism.cpp
    test_plant_eat.cpp
    test_plant_growth.cpp
    test_plant_registry.cpp
    test_plant_sensors.cpp
    test_rng.cpp
    test_sensors.cpp
    test_simulation.cpp
    test_simulation_session.cpp
    test_stage05_types.cpp
    test_snapshot.cpp
    test_snapshot_restore.cpp
    test_snapshot_replay.cpp
    test_snapshot_v3.cpp
    test_snapshot_v3_world.cpp
    test_snapshot_v3_items.cpp
    test_snapshot_v3_world_items.cpp
    test_snapshot_v3_plants.cpp
    test_snapshot_v3_world_items_plants.cpp
    test_snapshot_v3_simulation.cpp
    test_snapshot_v3_ownership_tuning.cpp
    test_snapshot_v3_full_prefix.cpp
    test_snapshot_v3_controller.cpp
    test_snapshot_v3_hash.cpp
    test_snapshot_v3_behavioral.cpp
    test_tick.cpp
    test_tuning_tick.cpp
    test_world.cpp
)

target_link_libraries(nw_tests PRIVATE nw_core)

add_test(NAME unit_tests COMMAND nw_tests)

add_test(
    NAME smoke_reproducibility
    COMMAND ${CMAKE_COMMAND}
        -DSMOKE_EXE=$<TARGET_FILE:neuralworld_smoke>
        -DCFG_FILE=${CMAKE_SOURCE_DIR}/configs/default.cfg
        -P ${CMAKE_CURRENT_SOURCE_DIR}/smoke_repro.cmake
)
