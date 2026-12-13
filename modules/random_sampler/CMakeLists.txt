# SPDX-License-Identifier: GPL-3.0-only
include(${CMAKE_CURRENT_SOURCE_DIR}/upstream.cmake)
add_library(ws2_random_sampler SHARED module.cpp)
target_link_libraries(ws2_random_sampler PRIVATE wirescape_sdk2 random_sampler_upstream)
add_executable(abi2_random_sampler_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_random_sampler_tests PRIVATE wirescape_engine2 random_sampler_upstream Threads::Threads)
add_test(NAME abi2_random_sampler_tests COMMAND abi2_random_sampler_tests)
set_tests_properties(abi2_random_sampler_tests PROPERTIES TIMEOUT 600)
