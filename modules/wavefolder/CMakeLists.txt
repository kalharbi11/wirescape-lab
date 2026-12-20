# SPDX-License-Identifier: GPL-3.0-only
# Wavefolder: the module, its kernel tests (dsp/fold.h only, no SDK) and its adapter tests (through the ABI),
# laid out as core2 expects (core2/docs/contract-a.md: tests/kernel_tests.cpp, tests/adapter_tests.cpp).
add_library(ws2_wavefolder SHARED module.cpp)
target_link_libraries(ws2_wavefolder PRIVATE wirescape_sdk2)
add_executable(abi2_wavefolder_kernel_tests tests/kernel_tests.cpp)
add_test(NAME abi2_wavefolder_kernel_tests COMMAND abi2_wavefolder_kernel_tests)
add_executable(abi2_wavefolder_tests tests/adapter_tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_wavefolder_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_wavefolder_tests COMMAND abi2_wavefolder_tests)
