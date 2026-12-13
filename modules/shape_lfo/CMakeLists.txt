# SPDX-License-Identifier: GPL-3.0-only
add_library(ws2_shape_lfo SHARED module.cpp)
target_link_libraries(ws2_shape_lfo PRIVATE wirescape_sdk2)
add_executable(abi2_shape_lfo_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_shape_lfo_tests PRIVATE wirescape_sdk2)
add_dependencies(abi2_shape_lfo_tests ws2_shape_lfo)
add_test(NAME abi2_shape_lfo_tests COMMAND abi2_shape_lfo_tests)
