# SPDX-License-Identifier: GPL-3.0-only
# Acid Voice: the module, its kernel tests (dsp/acid.h only, no SDK) and its adapter tests (through the ABI), laid out
# as core2 expects (core2/docs/contract-a.md: tests/kernel_tests.cpp, tests/adapter_tests.cpp).
add_library(ws2_acid_voice SHARED module.cpp)
target_link_libraries(ws2_acid_voice PRIVATE wirescape_sdk2)
add_executable(abi2_acid_voice_kernel_tests tests/kernel_tests.cpp)
add_test(NAME abi2_acid_voice_kernel_tests COMMAND abi2_acid_voice_kernel_tests)
add_executable(abi2_acid_voice_tests tests/adapter_tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_acid_voice_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_acid_voice_tests COMMAND abi2_acid_voice_tests)
set_tests_properties(abi2_acid_voice_tests PROPERTIES TIMEOUT 300)
# Offline audition and listening-pack tool for app/local/acid-voice/. Not a CTest, no audio device.
add_executable(acid_voice_render render.cpp)
target_include_directories(acid_voice_render PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
