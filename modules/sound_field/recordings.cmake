# SPDX-License-Identifier: GPL-3.0-only
# The built-in recordings: recordings/*.wav become C++ data at build time, so adding a file and building is enough.
# Included by CMakeLists.txt (folder library, tests, tool) and module.cmake (the built-in registry).
include_guard(GLOBAL)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
set(sound_field_dir ${CMAKE_CURRENT_LIST_DIR})
file(GLOB sound_field_wavs CONFIGURE_DEPENDS ${sound_field_dir}/recordings/*.wav)
set(sound_field_data ${CMAKE_BINARY_DIR}/sound_field/recordings_data.cpp)
# SOUND_FIELD_RECORDINGS_ASSET (the web build sets it to a file path): the samples go to that file, fetched by the
# page only for a patch that uses Sound Field, and the code gets a zeroed buffer instead (kAssetSamples).
# Unset (desktop, tests, tools): the samples are compiled in, unchanged.
set(sound_field_generate --out ${sound_field_data})
set(sound_field_outputs ${sound_field_data})
if(SOUND_FIELD_RECORDINGS_ASSET)
  list(APPEND sound_field_generate --asset ${SOUND_FIELD_RECORDINGS_ASSET})
  list(APPEND sound_field_outputs ${SOUND_FIELD_RECORDINGS_ASSET})
endif()
add_custom_command(OUTPUT ${sound_field_outputs}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/sound_field
  COMMAND ${Python3_EXECUTABLE} ${sound_field_dir}/recordings.py generate ${sound_field_generate}
  DEPENDS ${sound_field_wavs} ${sound_field_dir}/recordings/recordings.json ${sound_field_dir}/recordings.py
  VERBATIM)
add_library(sound_field_recordings STATIC ${sound_field_data})
set_target_properties(sound_field_recordings PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(sound_field_recordings PRIVATE ${sound_field_dir})
target_compile_features(sound_field_recordings PRIVATE cxx_std_17)
