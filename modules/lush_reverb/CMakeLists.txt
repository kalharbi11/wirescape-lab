# SPDX-License-Identifier: GPL-3.0-only
add_library(ws2_lush_reverb SHARED module.cpp)
target_link_libraries(ws2_lush_reverb PRIVATE wirescape_sdk2)
add_executable(abi2_lush_reverb_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_lush_reverb_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_lush_reverb_tests COMMAND abi2_lush_reverb_tests)
set_tests_properties(abi2_lush_reverb_tests PROPERTIES TIMEOUT 600)
# Offline renders for app/local/lush-reverb/. Not a CTest, no audio device.
add_executable(lush_reverb_render render.cpp)
target_link_libraries(lush_reverb_render PRIVATE wirescape_sdk2)
