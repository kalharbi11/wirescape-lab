# SPDX-License-Identifier: GPL-3.0-only
# Pinned upstream for this module: fetched by URL plus SHA-256 and patched at configure time.
# No upstream tree is vendored. Included by CMakeLists.txt (folder library and tests) and by
# module.cmake (the built-in registry); the guard makes the second include a no-op.
#
# Shared port layout (from Texture Cloud). The adapter's core.cpp is the only adapter file that
# includes upstream headers, so it is built here with the upstream flags; module wrappers in the
# built-in registry see only core.h. This port needs no forced include: the DSP's randomness is
# marbles::RandomStream, seeded per instance in core.cpp.
include_guard(GLOBAL)
include(FetchContent)
find_package(Git REQUIRED)
set(random_sampler_dir ${CMAKE_CURRENT_LIST_DIR})
FetchContent_Declare(random_sampler_eurorack
  URL https://codeload.github.com/pichenettes/eurorack/tar.gz/f4cfa7697095a28d292bff758beb51deb49b5a86
  URL_HASH SHA256=7bade44c4b3839c7e505a128e68896cf0b039849b8bc824a41e0051e1dfb016e
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=<SOURCE_DIR>
    -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -DPATCH_DIR=${random_sampler_dir}/patches
    -P ${random_sampler_dir}/patches/apply.cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
# The eurorack tarball's stmlib submodule is empty; upstream includes are "stmlib/...".
FetchContent_Declare(random_sampler_stmlib
  URL https://codeload.github.com/pichenettes/stmlib/tar.gz/e3bd7c9cc00e4364166f9905c0509b6ffd0535ec
  URL_HASH SHA256=eff5d6642a93498996661e0dd4b5a1de4b98093f25a009166910726d1262b5d2
  SOURCE_DIR ${CMAKE_BINARY_DIR}/random_sampler_upstream/stmlib
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=<SOURCE_DIR>
    -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -DPATCH_FILE=${random_sampler_dir}/patches/stmlib-msvc-inline.patch
    -P ${random_sampler_dir}/patches/apply.cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(random_sampler_eurorack random_sampler_stmlib)

# The default scales are preset_scales[6] in marbles/settings.cc. settings.cc itself is firmware
# (flash storage) and is not compiled; the table is cut out of it here, verbatim, into a generated
# translation unit. configure_file rewrites the output only when the table changes.
set(random_sampler_generated ${CMAKE_BINARY_DIR}/random_sampler_upstream/random_sampler_scales.cc)
file(READ ${random_sampler_eurorack_SOURCE_DIR}/marbles/settings.cc random_sampler_settings)
string(REPLACE "\r\n" "\n" random_sampler_settings "${random_sampler_settings}")
string(REGEX MATCH "const Scale preset_scales\\[6\\] = {\n" random_sampler_head "${random_sampler_settings}")
string(FIND "${random_sampler_settings}" "const Scale preset_scales[6] = {\n" random_sampler_begin)
if(NOT random_sampler_head OR random_sampler_begin LESS 0)
  message(FATAL_ERROR "Random Sampler: preset_scales[6] not found in marbles/settings.cc")
endif()
string(SUBSTRING "${random_sampler_settings}" ${random_sampler_begin} -1 random_sampler_tail)
string(FIND "${random_sampler_tail}" "\n};\n" random_sampler_end)
if(random_sampler_end LESS 0)
  message(FATAL_ERROR "Random Sampler: end of preset_scales[6] not found in marbles/settings.cc")
endif()
math(EXPR random_sampler_end "${random_sampler_end} + 3")
string(SUBSTRING "${random_sampler_tail}" 0 ${random_sampler_end} random_sampler_table)
# Six scales, each opening on its root degree.
string(REGEX MATCHALL "{ 0\\.0000f, 255 }" random_sampler_roots "${random_sampler_table}")
list(LENGTH random_sampler_roots random_sampler_root_count)
if(NOT random_sampler_root_count EQUAL 6)
  message(FATAL_ERROR "Random Sampler: expected 6 scales in preset_scales, found ${random_sampler_root_count}")
endif()
file(WRITE ${random_sampler_generated}.in
  "// SPDX-License-Identifier: MIT\n"
  "// Generated at configure time by modules/random_sampler/upstream.cmake from the pinned\n"
  "// marbles/settings.cc (preset_scales[6], verbatim). Do not edit.\n"
  "#include \"marbles/random/quantizer.h\"\n\n"
  "namespace marbles {\n\n"
  "extern const Scale preset_scales[6];\n\n"
  "${random_sampler_table}\n\n"
  "}  // namespace marbles\n")
configure_file(${random_sampler_generated}.in ${random_sampler_generated} COPYONLY)

if(NOT TARGET random_sampler_upstream)
  # Exactly the DSP set. marbles.cc, cv_reader.cc, settings.cc, ui.cc and drivers/ are firmware or
  # hardware code and are not compiled; core.cpp copies the glue it needs from marbles.cc.
  file(GLOB random_sampler_sources CONFIGURE_DEPENDS
    ${random_sampler_eurorack_SOURCE_DIR}/marbles/random/*.cc
    ${random_sampler_eurorack_SOURCE_DIR}/marbles/ramp/*.cc)
  add_library(random_sampler_upstream STATIC ${random_sampler_sources}
    ${random_sampler_eurorack_SOURCE_DIR}/marbles/resources.cc
    ${random_sampler_stmlib_SOURCE_DIR}/dsp/units.cc
    ${random_sampler_generated}
    ${random_sampler_dir}/core.cpp)
  set_target_properties(random_sampler_upstream PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_include_directories(random_sampler_upstream PUBLIC
    ${random_sampler_eurorack_SOURCE_DIR} ${CMAKE_BINARY_DIR}/random_sampler_upstream)
  target_compile_definitions(random_sampler_upstream PUBLIC TEST $<$<CXX_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>)
  target_compile_features(random_sampler_upstream PUBLIC cxx_std_17)
endif()
