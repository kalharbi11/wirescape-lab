# SPDX-License-Identifier: GPL-3.0-only
# Standalone build of the browser demo engine. Native: a test executable.
# Emscripten (emcmake): a standalone wirescape.wasm for the AudioWorklet.
# Only Qt-free, device-free sources; no PortAudio, libremidi or sockets.
cmake_minimum_required(VERSION 3.20)
project(WirescapeWeb LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(WS_WEB_LTO "Link-time optimisation for wirescape.wasm (measured: see DESIGN.md)" OFF)
if(EMSCRIPTEN AND WS_WEB_LTO)
  add_compile_options(-flto)
  add_link_options(-flto)
endif()
if(EMSCRIPTEN)
  # 128-bit SIMD for every target, upstream module code included: about one point less CPU on a busy
  # patch with bit-identical output. Needs Chrome 91+, Firefox 89+, Safari 16.4+ (iOS 16.4).
  add_compile_options(-msimd128)
endif()
include(FetchContent)
find_package(Git REQUIRED)
set(native ${CMAKE_CURRENT_SOURCE_DIR}/../..)
# Same pinned revisions as host/document and modules/macro_oscillator.
FetchContent_Declare(nlohmann_json
  URL https://codeload.github.com/nlohmann/json/tar.gz/9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03
  URL_HASH SHA256=0dbc5e40a01ff142e7e68c03e85247a4dcede2f592d12d3677dee3664d17975a)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(macro_dir ${native}/modules/macro_oscillator)
FetchContent_Declare(macro_eurorack
  URL https://codeload.github.com/pichenettes/eurorack/tar.gz/f4cfa7697095a28d292bff758beb51deb49b5a86
  URL_HASH SHA256=7bade44c4b3839c7e505a128e68896cf0b039849b8bc824a41e0051e1dfb016e
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=<SOURCE_DIR> -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -DPATCH_DIR=${macro_dir}/patches -P ${macro_dir}/patches/apply.cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(macro_stmlib
  URL https://codeload.github.com/pichenettes/stmlib/tar.gz/e3bd7c9cc00e4364166f9905c0509b6ffd0535ec
  URL_HASH SHA256=eff5d6642a93498996661e0dd4b5a1de4b98093f25a009166910726d1262b5d2
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/upstream/stmlib
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=<SOURCE_DIR> -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -DPATCH_FILE=${macro_dir}/patches/stmlib-msvc-inline.patch -P ${macro_dir}/patches/apply.cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(nlohmann_json macro_eurorack macro_stmlib)
file(GLOB_RECURSE macro_sources CONFIGURE_DEPENDS ${macro_eurorack_SOURCE_DIR}/plaits/dsp/*.cc)
add_library(web_macro STATIC ${macro_sources} ${macro_eurorack_SOURCE_DIR}/plaits/resources.cc
  ${macro_stmlib_SOURCE_DIR}/dsp/units.cc)
target_include_directories(web_macro PUBLIC ${macro_eurorack_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/upstream ${macro_dir})
target_compile_definitions(web_macro PUBLIC TEST $<$<CXX_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>)
if(MSVC)
  target_compile_options(web_macro PUBLIC /FI${macro_dir}/rng_scope.hpp)
else()
  target_compile_options(web_macro PUBLIC -include ${macro_dir}/rng_scope.hpp)
endif()

add_library(web_core STATIC ${native}/engine/engine2.cpp ${native}/engine/build.cpp
  ${native}/engine/render.cpp ${native}/engine/edit.cpp ${native}/engine/control/app_engine.cpp
  ${native}/host/document/runtime_patch.cpp)
target_include_directories(web_core PUBLIC ${native}/sdk/include ${native}/engine/include ${native}/host/include ${native}/sdk ${native}/engine ${native}/engine/control
  ${native}/host/document ${native}/engine/voice)
target_compile_definitions(web_core PUBLIC WS_ENGINE_BUILD)
target_link_libraries(web_core PUBLIC web_macro nlohmann_json::nlohmann_json ${CMAKE_DL_LIBS})

# Voice allocation must follow the module archives in the native linker order.
# Previously allocator.cpp lived in web_core, which was scanned before them.
add_library(web_voice STATIC ${native}/engine/voice/allocator.cpp)
target_include_directories(web_voice PUBLIC ${native}/engine/voice)
target_compile_definitions(web_voice PRIVATE WS_ENGINE_BUILD)
target_link_libraries(web_voice PRIVATE web_macro)
target_link_libraries(web_core PUBLIC web_voice)

# Same module sources and generated registry as native, with the web toolchain.
add_library(web_module_dependencies INTERFACE)
target_include_directories(web_module_dependencies INTERFACE ${native}/sdk/include ${native}/engine/include
  ${native}/host/include ${native}/sdk ${native}/engine ${native}/engine/voice)
target_compile_definitions(web_module_dependencies INTERFACE WS_ENGINE_BUILD)
target_link_libraries(web_module_dependencies INTERFACE web_macro web_voice)
if(EMSCRIPTEN)
  # Sound Field's recordings (4.5 MB) become a separate file the page fetches only for a patch that uses
  # the module (modules/sound_field/recordings.cmake); the wasm keeps a zeroed buffer. Native builds embed them.
  set(SOUND_FIELD_RECORDINGS_ASSET ${CMAKE_CURRENT_BINARY_DIR}/wirescape-recordings.bin)
endif()
include(${native}/engine/control/module_registry.cmake)
ws_builtin_registry(web_core "${native}" web_module_dependencies)

# Catalogue categories, from the same presentation sources and in the same order as
# native/CMakeLists.txt (wirescape_sidecar_category): module folders first, then the stock
# catalogue-presentation.json, then "Native" for unknown IDs. Keep both loops in step.
set(_web_presentation "${native}/apps/studio/public/catalogue-presentation.json")
file(GLOB _web_folder_presentations CONFIGURE_DEPENDS "${native}/modules/*/presentation.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_web_folder_presentations} "${_web_presentation}")
file(READ "${_web_presentation}" _web_presentation_json)
string(JSON _web_count LENGTH "${_web_presentation_json}" modules)
math(EXPR _web_last "${_web_count} - 1")
set(_web_category_header "// SPDX-License-Identifier: GPL-3.0-only\n#pragma once\n#include <string>\ninline const char *wirescape_sidecar_category(const std::string &id) {\n")
foreach(_folder_file IN LISTS _web_folder_presentations)
  file(READ "${_folder_file}" _folder_json)
  string(JSON _id GET "${_folder_json}" id)
  string(JSON _category GET "${_folder_json}" category)
  string(APPEND _web_category_header "  if (id == \"${_id}\") return \"${_category}\";\n")
endforeach()
foreach(_i RANGE 0 ${_web_last})
  string(JSON _id GET "${_web_presentation_json}" modules ${_i} id)
  string(JSON _category GET "${_web_presentation_json}" modules ${_i} category)
  string(APPEND _web_category_header "  if (id == \"${_id}\") return \"${_category}\";\n")
endforeach()
string(APPEND _web_category_header "  return \"Native\";\n}\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/wirescape_sidecar_categories.h" CONTENT "${_web_category_header}")
target_include_directories(web_core PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")

if(EMSCRIPTEN)
  # Standalone module (no JS glue): the worklet instantiates it with a few WASI stubs.
  add_executable(wirescape_web web_engine.cpp)
  target_link_libraries(wirescape_web PRIVATE web_core)
  target_compile_definitions(wirescape_web PRIVATE WIRESCAPE_SOUND_FIELD_ASSET)
  set_target_properties(wirescape_web PROPERTIES OUTPUT_NAME wirescape SUFFIX .wasm)
  set(ws_exports _wsw_init,_wsw_catalogue,_wsw_command,_wsw_telemetry,_wsw_status,_wsw_settle,_wsw_generation,_wsw_recordings,_wsw_recordings_bytes,_wsw_render,_wsw_right,_wsw_peak,_wsw_midi,_wsw_alloc,_wsw_free)
  target_link_options(wirescape_web PRIVATE -sSTANDALONE_WASM=1 --no-entry -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=33554432 -sSTACK_SIZE=1048576 -sEXPORTED_FUNCTIONS=${ws_exports} -sERROR_ON_UNDEFINED_SYMBOLS=0)
  # Native wasm exceptions: no JS glue needed (Chrome 95+, Firefox 100+, Safari 15.2+). SIMD (top of file) raises Safari to 16.4+.
  target_compile_options(web_core PUBLIC -fwasm-exceptions -O3)
  target_compile_options(web_macro PUBLIC -fwasm-exceptions -O3)
  target_compile_options(web_module_dependencies INTERFACE -fwasm-exceptions -O3)
  target_compile_options(web_voice PRIVATE -fwasm-exceptions -O3)
  target_link_options(wirescape_web PRIVATE -fwasm-exceptions -O3)
else()
  enable_testing()
  add_executable(web_engine_tests web_engine_tests.cpp web_engine.cpp)
  target_link_libraries(web_engine_tests PRIVATE web_core)
  add_test(NAME web_engine_tests COMMAND web_engine_tests ${native}/host/examples)
  add_test(NAME web_macro_44100 COMMAND web_engine_tests --macro-44100)
  add_test(NAME web_macro_48000 COMMAND web_engine_tests --macro-48000)
  add_test(NAME web_midi COMMAND web_engine_tests --midi ${native}/host/examples)
  add_test(NAME web_live_edits COMMAND web_engine_tests --live)
  add_test(NAME web_data COMMAND web_engine_tests --data ${native}/modules)
endif()
