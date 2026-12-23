find_package(Git QUIET)

set(version "unknown")
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --tags --match "v[0-9]*" --always --dirty
        WORKING_DIRECTORY "${SOURCE_DIR}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE description
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(result EQUAL 0 AND NOT description STREQUAL "")
        set(version "${description}")
    endif()
endif()

file(CONFIGURE OUTPUT "${OUTPUT_FILE}"
    CONTENT "#pragma once\n#define AUTOMUTER_VERSION L\"@version@\"\n"
    @ONLY)
