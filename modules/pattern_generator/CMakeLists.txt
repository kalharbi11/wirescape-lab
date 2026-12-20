# SPDX-License-Identifier: GPL-3.0-only
# Pattern Generator: the module, its kernel tests (dsp/ only, no SDK) and its adapter tests (through the ABI, driving a
# real Sequencer through its Pattern In), laid out as core2 expects (tests/kernel_tests.cpp, tests/adapter_tests.cpp).
add_library(ws2_pattern_generator SHARED module.cpp)
target_link_libraries(ws2_pattern_generator PRIVATE wirescape_sdk2)
add_executable(abi2_pattern_generator_kernel_tests tests/kernel_tests.cpp)
add_test(NAME abi2_pattern_generator_kernel_tests COMMAND abi2_pattern_generator_kernel_tests)
add_executable(abi2_pattern_generator_tests tests/adapter_tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_pattern_generator_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_pattern_generator_tests COMMAND abi2_pattern_generator_tests)
