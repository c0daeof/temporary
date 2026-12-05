add_executable(neuralworld_desktop_deps_probe
    src/main.cpp
)
target_link_libraries(neuralworld_desktop_deps_probe PRIVATE
    nw_imgui
    SDL3::SDL3
)
target_compile_definitions(neuralworld_desktop_deps_probe PRIVATE
    SDL_MAIN_HANDLED
)
target_compile_features(neuralworld_desktop_deps_probe PRIVATE cxx_std_17)
