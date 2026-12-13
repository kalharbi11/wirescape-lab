# SPDX-License-Identifier: GPL-3.0-only
# Pinned upstream for this module: fetched by URL plus SHA-256 and patched at configure time.
# No upstream tree is vendored. Included by CMakeLists.txt (folder library and tests) and by
# module.cmake (the built-in registry); the guard makes the second include a no-op.
#
# Shared port layout (from Texture Cloud). core.cpp is the only adapter file that includes
# upstream headers, so it is built here with the upstream flags. The forced include of
# rng_scope.hpp stays PRIVATE: in the built-in registry every module wrapper already gets Macro
# Oscillator's forced include, and wrappers here see only core.h.
include_guard(GLOBAL)
include(FetchContent)
find_package(Git REQUIRED)
set(modal_voice_dir ${CMAKE_CURRENT_LIST_DIR})
FetchContent_Declare(modal_voice_eurorack
  URL https://codeload.github.com/pichenettes/eurorack/tar.gz/f4cfa7697095a28d292bff758beb51deb49b5a86
  URL_HASH SHA256=7bade44c4b3839c7e505a128e68896cf0b039849b8bc824a41e0051e1dfb016e
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=<SOURCE_DIR>
    -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -DPATCH_DIR=${modal_voice_dir}/patches
    -P ${modal_voice_dir}/patches/apply.cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
# The eurorack tarball's stmlib submodule is empty; upstream includes are "stmlib/...".
FetchContent_Declare(modal_voice_stmlib
  URL https://codeload.github.com/pichenettes/stmlib/tar.gz/e3bd7c9cc00e4364166f9905c0509b6ffd0535ec
  URL_HASH SHA256=eff5d6642a93498996661e0dd4b5a1de4b98093f25a009166910726d1262b5d2
  SOURCE_DIR ${CMAKE_BINARY_DIR}/modal_voice_upstream/stmlib
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=<SOURCE_DIR>
    -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -DPATCH_FILE=${modal_voice_dir}/patches/stmlib-msvc-inline.patch
    -P ${modal_voice_dir}/patches/apply.cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(modal_voice_eurorack modal_voice_stmlib)
if(NOT TARGET modal_voice_upstream)
  # Exactly the voice DSP set; stmlib/utils/random.cc is replaced by rng_scope.hpp and not compiled.
  set(modal_voice_elements ${modal_voice_eurorack_SOURCE_DIR}/elements)
  add_library(modal_voice_upstream STATIC
    ${modal_voice_elements}/dsp/exciter.cc
    ${modal_voice_elements}/dsp/multistage_envelope.cc
    ${modal_voice_elements}/dsp/ominous_voice.cc
    ${modal_voice_elements}/dsp/part.cc
    ${modal_voice_elements}/dsp/resonator.cc
    ${modal_voice_elements}/dsp/string.cc
    ${modal_voice_elements}/dsp/tube.cc
    ${modal_voice_elements}/dsp/voice.cc
    ${modal_voice_elements}/resources.cc
    ${modal_voice_stmlib_SOURCE_DIR}/dsp/units.cc
    ${modal_voice_dir}/core.cpp)
  set_target_properties(modal_voice_upstream PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_include_directories(modal_voice_upstream PUBLIC
    ${modal_voice_eurorack_SOURCE_DIR} ${CMAKE_BINARY_DIR}/modal_voice_upstream)
  target_compile_definitions(modal_voice_upstream PUBLIC TEST $<$<CXX_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>)
  target_compile_features(modal_voice_upstream PUBLIC cxx_std_17)
  if(MSVC)
    # resources.cc holds about 1.6 MB of const tables.
    target_compile_options(modal_voice_upstream PRIVATE /FI${modal_voice_dir}/rng_scope.hpp /bigobj)
  else()
    target_compile_options(modal_voice_upstream PRIVATE -include ${modal_voice_dir}/rng_scope.hpp)
  endif()
endif()
