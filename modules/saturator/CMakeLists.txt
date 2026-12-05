# SPDX-License-Identifier: GPL-3.0-only
add_library(ws2_saturator SHARED module.cpp)
target_link_libraries(ws2_saturator PRIVATE wirescape_sdk2)
add_executable(abi2_saturator_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_saturator_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_saturator_tests COMMAND abi2_saturator_tests)
