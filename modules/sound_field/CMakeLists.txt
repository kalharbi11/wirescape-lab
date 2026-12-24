# SPDX-License-Identifier: GPL-3.0-only
include(${CMAKE_CURRENT_SOURCE_DIR}/recordings.cmake)
add_library(ws2_sound_field SHARED module.cpp)
target_link_libraries(ws2_sound_field PRIVATE wirescape_sdk2 sound_field_recordings)
add_executable(abi2_sound_field_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_sound_field_tests PRIVATE wirescape_engine2 sound_field_recordings)
add_test(NAME abi2_sound_field_tests COMMAND abi2_sound_field_tests)
# Offline render and CPU timing for the listening pack. Not a CTest, no audio device.
add_executable(sound_field_render render.cpp)
target_link_libraries(sound_field_render PRIVATE wirescape_sdk2 sound_field_recordings)
