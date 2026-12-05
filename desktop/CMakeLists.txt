add_executable(neuralworld_smoke
    src/main.cpp
)

target_link_libraries(neuralworld_smoke PRIVATE nw_core)
