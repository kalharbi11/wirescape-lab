# SPDX-License-Identifier: GPL-3.0-only
add_library(ws2_spectral_blur SHARED module.cpp)
target_link_libraries(ws2_spectral_blur PRIVATE wirescape_sdk2)
add_executable(abi2_spectral_blur_tests tests.cpp ../../tests/native/abi2/allocation_watch.cpp)
target_link_libraries(abi2_spectral_blur_tests PRIVATE wirescape_engine2)
add_test(NAME abi2_spectral_blur_tests COMMAND abi2_spectral_blur_tests)
# Offline render and CPU benchmark for the measurement scripts. Not a CTest: no pass mark, no audio device.
add_executable(spectral_blur_render render.cpp)
target_link_libraries(spectral_blur_render PRIVATE wirescape_sdk2)
