if(NOT WIN32 OR NOT MINGW)
    message(FATAL_ERROR
        "NEURALWORLD_BUILD_WINDOWS_PROBE requires a MinGW-w64 Windows target")
endif()

find_package(Python3 COMPONENTS Interpreter REQUIRED)
find_program(NW_PROBE_DLLTOOL
    NAMES "${NW_MINGW_TRIPLET}-dlltool"
    REQUIRED)
find_program(NW_PROBE_OBJDUMP
    NAMES "${NW_MINGW_TRIPLET}-objdump"
    REQUIRED)

set(NW_PROBE_RUNTIME_DIR "${NW_MINGW_SYSROOT}/bin")
foreach(_runtime_dll
        libstdc++-6.dll
        libgcc_s_seh-1.dll
        libwinpthread-1.dll)
    if(NOT EXISTS "${NW_PROBE_RUNTIME_DIR}/${_runtime_dll}")
        message(FATAL_ERROR
            "Missing MinGW runtime DLL ${_runtime_dll} in ${NW_PROBE_RUNTIME_DIR}")
    endif()
endforeach()

function(nw_probe_dll target output_name source)
    add_library(${target} SHARED ${source})
    set_target_properties(${target} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${output_name}"
        SUFFIX ".dll"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )
    target_compile_features(${target} PRIVATE cxx_std_17)
endfunction()

nw_probe_dll(probe_b B src/b.cpp)
nw_probe_dll(probe_a A src/a.cpp)
nw_probe_dll(probe_c C src/c.cpp)
target_link_libraries(probe_a PRIVATE probe_b)
target_link_libraries(probe_c PRIVATE probe_b)

add_executable(neuralworld_probe src/probe_main.cpp)
target_link_libraries(neuralworld_probe PRIVATE probe_a probe_c)
set_target_properties(neuralworld_probe PROPERTIES
    OUTPUT_NAME "NeuralWorldProbe"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
)

set(NW_CYCLE_DIR "${CMAKE_CURRENT_BINARY_DIR}/cycle")
file(MAKE_DIRECTORY "${NW_CYCLE_DIR}")
add_custom_command(
    OUTPUT "${NW_CYCLE_DIR}/libCycleA.dll.a"
    COMMAND "${NW_PROBE_DLLTOOL}"
        -d "${CMAKE_CURRENT_SOURCE_DIR}/cycle_a.def"
        -l "${NW_CYCLE_DIR}/libCycleA.dll.a"
        -D CycleA.dll
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cycle_a.def"
    VERBATIM
)
add_custom_command(
    OUTPUT "${NW_CYCLE_DIR}/libCycleB.dll.a"
    COMMAND "${NW_PROBE_DLLTOOL}"
        -d "${CMAKE_CURRENT_SOURCE_DIR}/cycle_b.def"
        -l "${NW_CYCLE_DIR}/libCycleB.dll.a"
        -D CycleB.dll
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cycle_b.def"
    VERBATIM
)
add_custom_command(
    OUTPUT "${NW_CYCLE_DIR}/CycleA.dll"
    COMMAND "${CMAKE_CXX_COMPILER}"
        -O2 -shared
        -o "${NW_CYCLE_DIR}/CycleA.dll"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cycle_a.cpp"
        "${NW_CYCLE_DIR}/libCycleB.dll.a"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cycle_a.cpp"
        "${NW_CYCLE_DIR}/libCycleB.dll.a"
    VERBATIM
)
add_custom_command(
    OUTPUT "${NW_CYCLE_DIR}/CycleB.dll"
    COMMAND "${CMAKE_CXX_COMPILER}"
        -O2 -shared
        -o "${NW_CYCLE_DIR}/CycleB.dll"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cycle_b.cpp"
        "${NW_CYCLE_DIR}/libCycleA.dll.a"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cycle_b.cpp"
        "${NW_CYCLE_DIR}/libCycleA.dll.a"
    VERBATIM
)
add_custom_target(probe_cycle_fixtures ALL
    DEPENDS
        "${NW_CYCLE_DIR}/CycleA.dll"
        "${NW_CYCLE_DIR}/CycleB.dll"
)

add_custom_target(probe-package
    COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tools/windows_dll_resolver.py"
        --exe "$<TARGET_FILE:neuralworld_probe>"
        --objdump "${NW_PROBE_OBJDUMP}"
        --search-dir "${CMAKE_CURRENT_BINARY_DIR}"
        --search-dir "${NW_PROBE_RUNTIME_DIR}"
        --system-dlls "${PROJECT_SOURCE_DIR}/cmake/windows_system_dlls.txt"
        --dist-root "${PROJECT_SOURCE_DIR}/dist"
        --package-name windows-x64
        --manifest-name manifest.json
    DEPENDS
        neuralworld_probe
        probe_a
        probe_b
        probe_c
    USES_TERMINAL
    VERBATIM
)

add_test(
    NAME probe_pe_audit
    COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tools/windows_dll_resolver.py"
        --audit
        --exe "$<TARGET_FILE:neuralworld_probe>"
        --objdump "${NW_PROBE_OBJDUMP}"
)
add_test(
    NAME probe_resolver_tests
    COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tools/test_windows_dll_resolver.py"
        --resolver "${PROJECT_SOURCE_DIR}/tools/windows_dll_resolver.py"
        --objdump "${NW_PROBE_OBJDUMP}"
        --probe "$<TARGET_FILE:neuralworld_probe>"
        --probe-dir "${CMAKE_CURRENT_BINARY_DIR}"
        --cycle-a "${NW_CYCLE_DIR}/CycleA.dll"
        --cycle-b "${NW_CYCLE_DIR}/CycleB.dll"
        --runtime-dir "${NW_PROBE_RUNTIME_DIR}"
        --system-dlls "${PROJECT_SOURCE_DIR}/cmake/windows_system_dlls.txt"
        --work-dir "${CMAKE_CURRENT_BINARY_DIR}/resolver-test-work"
)
