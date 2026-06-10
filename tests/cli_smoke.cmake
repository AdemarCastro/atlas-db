if(NOT DEFINED ATLASDB_CLI)
    message(FATAL_ERROR "ATLASDB_CLI is required")
endif()

if(NOT DEFINED TEST_WORK_DIR)
    message(FATAL_ERROR "TEST_WORK_DIR is required")
endif()

file(REMOVE_RECURSE "${TEST_WORK_DIR}")
file(MAKE_DIRECTORY "${TEST_WORK_DIR}")

set(DB_PATH "${TEST_WORK_DIR}/atlas.db")

function(expect_result expected)
    if(NOT result EQUAL expected)
        message(FATAL_ERROR "expected exit code ${expected}, got ${result}\nstdout: ${output}\nstderr: ${error}")
    endif()
endfunction()

execute_process(
    COMMAND "${ATLASDB_CLI}" --db "${DB_PATH}" put greeting "hello world"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
expect_result(0)

execute_process(
    COMMAND "${ATLASDB_CLI}" --db "${DB_PATH}" get greeting
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
expect_result(0)
if(NOT output STREQUAL "hello world\n")
    message(FATAL_ERROR "unexpected get output: ${output}")
endif()

execute_process(
    COMMAND "${ATLASDB_CLI}" --db "${DB_PATH}" delete greeting
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
expect_result(0)

execute_process(
    COMMAND "${ATLASDB_CLI}" --db "${DB_PATH}" get greeting
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
expect_result(2)

execute_process(
    COMMAND "${ATLASDB_CLI}" --db "${DB_PATH}" unknown
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
expect_result(1)

