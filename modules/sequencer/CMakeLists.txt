# SPDX-License-Identifier: GPL-3.0-only
# Sequencer: the module, its kernel tests (dsp/sequencer.h and sequencer_wire.h only, no SDK) and its adapter
# tests (through the ABI), laid out as core2 expects (tests/kernel_tests.cpp, tests/adapter_tests.cpp).
add_library(ws2_sequencer SHARED module.cpp)
target_link_libraries(ws2_sequencer PRIVATE wirescape_sdk2)
add_executable(abi2_sequencer_kernel_tests tests/kernel_tests.cpp)
add_test(NAME abi2_sequencer_kernel_tests COMMAND abi2_sequencer_kernel_tests)
add_executable(abi2_sequencer_tests tests/adapter_tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_sequencer_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_sequencer_tests COMMAND abi2_sequencer_tests)
