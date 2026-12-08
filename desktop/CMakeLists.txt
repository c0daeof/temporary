add_executable(neuralworld_smoke
    src/main.cpp
)

target_link_libraries(neuralworld_smoke PRIVATE nw_core)

if(NEURALWORLD_BUILD_DESKTOP_DEPS)
    add_library(nw_desktop_runner STATIC
        src/sim_runner.cpp
        src/wander_controller.cpp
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

    if(WIN32)
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        add_custom_target(package-windows
            COMMAND "${Python3_EXECUTABLE}"
                "${PROJECT_SOURCE_DIR}/tools/windows_dll_resolver.py"
                --exe "$<TARGET_FILE:neuralworld_desktop>"
                --output-name "NeuralWorld.exe"
                --objdump "${CMAKE_OBJDUMP}"
                --search-dir "$<TARGET_FILE_DIR:neuralworld_desktop>"
                --search-dir "$<TARGET_FILE_DIR:SDL3-shared>"
                --search-dir "${NW_MINGW_SYSROOT}/bin"
                --system-dlls "${PROJECT_SOURCE_DIR}/cmake/windows_system_dlls.txt"
                --dist-root "${PROJECT_SOURCE_DIR}/dist"
                --package-name windows-x64
                --manifest-name manifest.json
            DEPENDS neuralworld_desktop
            USES_TERMINAL
            VERBATIM
        )
    endif()

    if(BUILD_TESTING)
        add_executable(nw_desktop_runner_tests
            tests/test_sim_runner.cpp
        )
        target_link_libraries(nw_desktop_runner_tests PRIVATE nw_desktop_runner)
        target_compile_features(nw_desktop_runner_tests PRIVATE cxx_std_17)
        add_test(NAME desktop_runner_tests COMMAND nw_desktop_runner_tests)
    endif()
endif()
