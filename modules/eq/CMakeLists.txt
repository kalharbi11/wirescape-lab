# SPDX-License-Identifier: GPL-3.0-only
add_library(ws2_eq SHARED module.cpp)
target_link_libraries(ws2_eq PRIVATE wirescape_sdk2)
add_executable(abi2_eq_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_eq_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_eq_tests COMMAND abi2_eq_tests)
