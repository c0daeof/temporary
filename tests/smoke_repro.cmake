if(NOT DEFINED SMOKE_EXE)
    message(FATAL_ERROR "SMOKE_EXE is not set")
endif()
if(NOT DEFINED CFG_FILE)
    message(FATAL_ERROR "CFG_FILE is not set")
endif()

execute_process(
    COMMAND "${SMOKE_EXE}" --config "${CFG_FILE}"
    RESULT_VARIABLE first_result
    OUTPUT_VARIABLE first_output
    ERROR_VARIABLE first_error
)

execute_process(
    COMMAND "${SMOKE_EXE}" --config "${CFG_FILE}"
    RESULT_VARIABLE second_result
    OUTPUT_VARIABLE second_output
    ERROR_VARIABLE second_error
)

if(NOT first_result EQUAL 0)
    message(FATAL_ERROR "first smoke run failed (${first_result}): ${first_error}")
endif()
if(NOT second_result EQUAL 0)
    message(FATAL_ERROR "second smoke run failed (${second_result}): ${second_error}")
endif()

if(NOT first_output STREQUAL second_output)
    message(FATAL_ERROR
        "smoke stdout is not reproducible\n"
        "--- first stdout ---\n${first_output}\n"
        "--- second stdout ---\n${second_output}")
endif()

if(NOT first_error STREQUAL second_error)
    message(FATAL_ERROR
        "smoke stderr is not reproducible\n"
        "--- first stderr ---\n${first_error}\n"
        "--- second stderr ---\n${second_error}")
endif()

message(STATUS "smoke stdout and stderr are reproducible across runs")
