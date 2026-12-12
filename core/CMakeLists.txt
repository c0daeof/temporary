add_library(nw_core STATIC
    src/config.cpp
    src/environment.cpp
    src/item.cpp
    src/log.cpp
    src/neural_network.cpp
    src/neural_io.cpp
    src/neural_factory.cpp
    src/neural_controller.cpp
    src/organism.cpp
    src/rng.cpp
    src/sensors.cpp
    src/simulation.cpp
    src/simulation_session.cpp
    src/snapshot.cpp
    src/world.cpp
)

target_include_directories(nw_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(nw_core PUBLIC cxx_std_17)
