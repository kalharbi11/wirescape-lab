# SPDX-License-Identifier: GPL-3.0-only
add_library(ws2_glue SHARED module.cpp)
target_link_libraries(ws2_glue PRIVATE wirescape_sdk2)
add_executable(abi2_glue_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_glue_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_glue_tests COMMAND abi2_glue_tests)
# Offline render and CPU benchmark for the measurement scripts. Not a CTest: no pass mark, no audio device.
add_executable(glue_render render.cpp)
target_link_libraries(glue_render PRIVATE wirescape_sdk2)
