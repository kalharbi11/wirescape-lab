# SPDX-License-Identifier: GPL-3.0-only
# Mode 4 oracle (two executables, as Macro Oscillator's compare_reference.cmake): Parasites' own
# Oliverb (REFERENCE, built against the Parasites tree) and the module's Shimmer stage (MODULE, the
# test binary with --oliverb-hashes) print one hash per case; they must be equal.
execute_process(COMMAND "${REFERENCE}" RESULT_VARIABLE reference_result OUTPUT_VARIABLE reference ERROR_VARIABLE reference_error)
execute_process(COMMAND "${MODULE}" --oliverb-hashes RESULT_VARIABLE module_result OUTPUT_VARIABLE module ERROR_VARIABLE module_error)
message(STATUS "Parasites reference:\n${reference}")
message(STATUS "Module Shimmer:\n${module}")
string(REGEX MATCHALL "oliverb [^\n]+ fnv1a64 [0-9a-f]+" reference_lines "${reference}")
list(LENGTH reference_lines count)
if(NOT reference_result EQUAL 0 OR NOT module_result EQUAL 0 OR NOT count EQUAL 3 OR NOT reference STREQUAL module)
  message(FATAL_ERROR "Texture Cloud Oliverb oracle: hashes differ or a run failed "
    "(reference ${reference_result} ${reference_error}, module ${module_result} ${module_error})")
endif()
message(STATUS "PASS Oliverb oracle: 3 cases bit-identical")
