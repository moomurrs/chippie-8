# Turns a font file into a C++ header with Dear ImGui's binary_to_compressed_c,
# which prints to stdout. Run with cmake -P, so that the output can be saved the
# same way on every system.
# Needs TOOL, FONT, SYMBOL and OUTPUT.
execute_process(
    COMMAND "${TOOL}" "${FONT}" "${SYMBOL}"
    OUTPUT_FILE "${OUTPUT}"
    RESULT_VARIABLE result
)
if(NOT result EQUAL 0)
    file(REMOVE "${OUTPUT}")  # so that the next build tries again
    message(FATAL_ERROR "Could not embed ${FONT}: ${result}")
endif()
