add_executable(neuralworld_smoke
    src/main.cpp
)

target_link_libraries(neuralworld_smoke PRIVATE nw_core)

if(NEURALWORLD_BUILD_DESKTOP_DEPS)
    add_library(nw_desktop_runner STATIC
        src/sim_runner.cpp
    )
    target_include_directories(nw_desktop_runner PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_link_libraries(nw_desktop_runner PUBLIC nw_core)
    target_compile_features(nw_desktop_runner PUBLIC cxx_std_17)

    add_executable(neuralworld_desktop
        src/desktop_main.cpp
        src/world_view.cpp
    )
    target_link_libraries(neuralworld_desktop PRIVATE
        nw_desktop_runner
        nw_imgui
        SDL3::SDL3
    )
    target_compile_definitions(neuralworld_desktop PRIVATE SDL_MAIN_HANDLED)
    target_compile_features(neuralworld_desktop PRIVATE cxx_std_17)

    if(BUILD_TESTING)
        add_executable(nw_desktop_runner_tests
            tests/test_sim_runner.cpp
        )
        target_link_libraries(nw_desktop_runner_tests PRIVATE nw_desktop_runner)
        target_compile_features(nw_desktop_runner_tests PRIVATE cxx_std_17)
        add_test(NAME desktop_runner_tests COMMAND nw_desktop_runner_tests)
    endif()
endif()
