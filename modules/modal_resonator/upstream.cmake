# SPDX-License-Identifier: GPL-3.0-only
# Pinned upstream for this module: fetched by URL plus SHA-256 and patched at configure time.
# No upstream tree is vendored. Included by CMakeLists.txt (folder library and tests) and by
# module.cmake (the built-in registry); the guard makes the second include a no-op.
#
# Shared port layout (copied from Texture Cloud, names and source list changed). The adapter's
# core.cpp is the only adapter file that includes upstream headers, so it is built here with the
# upstream flags. Keep the include of rng_scope.hpp PRIVATE: in the built-in registry every module
# wrapper already gets Macro Oscillator's forced include, and wrappers here see only core.h.
include_guard(GLOBAL)
include(FetchContent)
find_package(Git REQUIRED)
set(modal_resonator_dir ${CMAKE_CURRENT_LIST_DIR})
FetchContent_Declare(modal_resonator_eurorack
  URL https://codeload.github.com/pichenettes/eurorack/tar.gz/f4cfa7697095a28d292bff758beb51deb49b5a86
  URL_HASH SHA256=7bade44c4b3839c7e505a128e68896cf0b039849b8bc824a41e0051e1dfb016e
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=<SOURCE_DIR>
    -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -DPATCH_DIR=${modal_resonator_dir}/patches
    -P ${modal_resonator_dir}/patches/apply.cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
# The eurorack tarball's stmlib submodule is empty; upstream includes are "stmlib/...".
FetchContent_Declare(modal_resonator_stmlib
  URL https://codeload.github.com/pichenettes/stmlib/tar.gz/e3bd7c9cc00e4364166f9905c0509b6ffd0535ec
  URL_HASH SHA256=eff5d6642a93498996661e0dd4b5a1de4b98093f25a009166910726d1262b5d2
  SOURCE_DIR ${CMAKE_BINARY_DIR}/modal_resonator_upstream/stmlib
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=<SOURCE_DIR>
    -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -DPATCH_FILE=${modal_resonator_dir}/patches/stmlib-msvc-inline.patch
    -P ${modal_resonator_dir}/patches/apply.cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(modal_resonator_eurorack modal_resonator_stmlib)
if(NOT TARGET modal_resonator_upstream)
  # Exactly the DSP set; stmlib/utils/random.cc is replaced by rng_scope.hpp and not compiled.
  set(rings_dir ${modal_resonator_eurorack_SOURCE_DIR}/rings)
  add_library(modal_resonator_upstream STATIC
    ${rings_dir}/dsp/fm_voice.cc
    ${rings_dir}/dsp/part.cc
    ${rings_dir}/dsp/resonator.cc
    ${rings_dir}/dsp/string.cc
    ${rings_dir}/dsp/string_synth_part.cc
    ${rings_dir}/resources.cc
    ${modal_resonator_stmlib_SOURCE_DIR}/dsp/units.cc
    ${modal_resonator_dir}/core.cpp)
  set_target_properties(modal_resonator_upstream PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_include_directories(modal_resonator_upstream PUBLIC
    ${modal_resonator_eurorack_SOURCE_DIR} ${CMAKE_BINARY_DIR}/modal_resonator_upstream)
  target_compile_definitions(modal_resonator_upstream PUBLIC TEST $<$<CXX_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>)
  target_compile_features(modal_resonator_upstream PUBLIC cxx_std_17)
  if(MSVC)
    target_compile_options(modal_resonator_upstream PRIVATE /FI${modal_resonator_dir}/rng_scope.hpp)
  else()
    target_compile_options(modal_resonator_upstream PRIVATE -include ${modal_resonator_dir}/rng_scope.hpp)
  endif()
endif()
