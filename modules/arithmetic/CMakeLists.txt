# SPDX-License-Identifier: GPL-3.0-only
add_library(ws2_arithmetic SHARED module.cpp)
target_link_libraries(ws2_arithmetic PRIVATE wirescape_sdk2)
add_executable(abi2_arithmetic_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_arithmetic_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_arithmetic_tests COMMAND abi2_arithmetic_tests)
