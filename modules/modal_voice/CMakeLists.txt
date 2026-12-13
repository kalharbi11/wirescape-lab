# SPDX-License-Identifier: GPL-3.0-only
include(${CMAKE_CURRENT_SOURCE_DIR}/upstream.cmake)
add_library(ws2_modal_voice SHARED module.cpp)
target_link_libraries(ws2_modal_voice PRIVATE wirescape_sdk2 modal_voice_upstream)
add_executable(abi2_modal_voice_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_modal_voice_tests PRIVATE wirescape_engine2 modal_voice_upstream Threads::Threads)
add_test(NAME abi2_modal_voice_tests COMMAND abi2_modal_voice_tests)
set_tests_properties(abi2_modal_voice_tests PROPERTIES TIMEOUT 900)
