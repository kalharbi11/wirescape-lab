# SPDX-License-Identifier: GPL-3.0-only
include(${CMAKE_CURRENT_SOURCE_DIR}/upstream.cmake)
add_library(ws2_texture_cloud SHARED module.cpp)
target_link_libraries(ws2_texture_cloud PRIVATE wirescape_sdk2 texture_cloud_upstream)
add_executable(abi2_texture_cloud_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_texture_cloud_tests PRIVATE wirescape_engine2 texture_cloud_upstream Threads::Threads)
add_test(NAME abi2_texture_cloud_tests COMMAND abi2_texture_cloud_tests)
set_tests_properties(abi2_texture_cloud_tests PROPERTIES TIMEOUT 600)

# Mode 4 oracle: Parasites' own Oliverb against its own clouds/ tree (fx_engine.h, resources.*),
# the pinned stmlib and the RNG shim. Test-only; nothing here links into the module.
add_executable(texture_cloud_oliverb_reference oliverb_reference.cpp
  ${texture_cloud_parasites_SOURCE_DIR}/clouds/resources.cc
  ${texture_cloud_stmlib_SOURCE_DIR}/dsp/units.cc)
target_include_directories(texture_cloud_oliverb_reference PRIVATE
  ${texture_cloud_parasites_SOURCE_DIR} ${CMAKE_BINARY_DIR}/texture_cloud_upstream ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(texture_cloud_oliverb_reference PRIVATE TEST $<$<CXX_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>)
target_compile_features(texture_cloud_oliverb_reference PRIVATE cxx_std_17)
add_test(NAME abi2_texture_cloud_oliverb_oracle COMMAND ${CMAKE_COMMAND}
  -DREFERENCE=$<TARGET_FILE:texture_cloud_oliverb_reference>
  -DMODULE=$<TARGET_FILE:abi2_texture_cloud_tests>
  -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/compare_oliverb.cmake)
set_tests_properties(abi2_texture_cloud_oliverb_oracle PROPERTIES TIMEOUT 300)
