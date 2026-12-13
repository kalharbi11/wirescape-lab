# SPDX-License-Identifier: GPL-3.0-only
include(${CMAKE_CURRENT_SOURCE_DIR}/upstream.cmake)
add_library(ws2_modal_resonator SHARED module.cpp)
target_link_libraries(ws2_modal_resonator PRIVATE wirescape_sdk2 modal_resonator_upstream)
add_executable(abi2_modal_resonator_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_modal_resonator_tests PRIVATE wirescape_engine2 modal_resonator_upstream Threads::Threads)
add_test(NAME abi2_modal_resonator_tests COMMAND abi2_modal_resonator_tests)
set_tests_properties(abi2_modal_resonator_tests PROPERTIES TIMEOUT 600)
