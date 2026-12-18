# SPDX-License-Identifier: GPL-3.0-only
add_library(ws2_fm_voice SHARED module.cpp)
target_link_libraries(ws2_fm_voice PRIVATE wirescape_sdk2)
add_executable(abi2_fm_voice_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_fm_voice_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_fm_voice_tests COMMAND abi2_fm_voice_tests)
set_tests_properties(abi2_fm_voice_tests PROPERTIES TIMEOUT 600)
# Offline audition and listening-pack tool for app/local/fm-voice/. Not a CTest, no audio device.
add_executable(fm_voice_render render.cpp)
target_include_directories(fm_voice_render PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
