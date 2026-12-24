# SPDX-License-Identifier: GPL-3.0-only
# The built-in recordings: recordings/*.wav become C++ data at build time, so adding a file and building is enough.
# Included by CMakeLists.txt (folder library, tests, tool) and module.cmake (the built-in registry).
include_guard(GLOBAL)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
set(sound_field_dir ${CMAKE_CURRENT_LIST_DIR})
file(GLOB sound_field_wavs CONFIGURE_DEPENDS ${sound_field_dir}/recordings/*.wav)
set(sound_field_data ${CMAKE_BINARY_DIR}/sound_field/recordings_data.cpp)
add_custom_command(OUTPUT ${sound_field_data}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/sound_field
  COMMAND ${Python3_EXECUTABLE} ${sound_field_dir}/recordings.py generate --out ${sound_field_data}
  DEPENDS ${sound_field_wavs} ${sound_field_dir}/recordings/recordings.json ${sound_field_dir}/recordings.py
  VERBATIM)
add_library(sound_field_recordings STATIC ${sound_field_data})
set_target_properties(sound_field_recordings PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(sound_field_recordings PRIVATE ${sound_field_dir})
target_compile_features(sound_field_recordings PRIVATE cxx_std_17)
