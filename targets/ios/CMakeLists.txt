# SPDX-License-Identifier: GPL-3.0-only
# iPhone app (trial). Configure on a Mac:
#   cmake -S app/targets/ios -B build -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0
#         -DCMAKE_OSX_ARCHITECTURES=arm64 -DWS_STUDIO_DIST=<built apps/studio/dist>
cmake_minimum_required(VERSION 3.24)
project(WirescapeIOS LANGUAGES C CXX OBJCXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(app ${CMAKE_CURRENT_SOURCE_DIR}/../..)
find_package(Threads REQUIRED)
# The web target's web_core is the device-free engine: all modules, registry, patch loader, categories.
add_subdirectory(${app}/targets/web web EXCLUDE_FROM_ALL)
include(FetchContent)
foreach(feature WINUWP WINMIDI JACK PIPEWIRE NETWORK KEYBOARD UDEV BOOST)
  set(LIBREMIDI_NO_${feature} ON CACHE BOOL "" FORCE)
endforeach()
set(LIBREMIDI_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LIBREMIDI_TESTS OFF CACHE BOOL "" FORCE)
set(LIBREMIDI_NI_MIDI2 OFF CACHE BOOL "" FORCE)
# Same pin as host/midi/CMakeLists.txt.
FetchContent_Declare(wirescape_libremidi
  URL https://codeload.github.com/celtera/libremidi/tar.gz/390707b5d18b590509e823386f03fa712ef6ac1b
  URL_HASH SHA256=b9c5b22b454b1abe861890f6a296930f32dd272b478b4950a83b63822cdb0697
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(wirescape_libremidi)
execute_process(COMMAND git rev-parse --short=12 HEAD WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  OUTPUT_VARIABLE engine_sha OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)

add_library(ios_midi_backend STATIC ${app}/host/midi/libremidi_backend.cpp)
target_compile_features(ios_midi_backend PRIVATE cxx_std_20)
target_link_libraries(ios_midi_backend PRIVATE libremidi)

# The desktop session and its services, with the iOS audio service in place of PortAudio.
add_library(ios_session STATIC engine_host.cpp ios_audio_service.mm ${app}/host/audio/device_identity.cpp
  ${app}/host/sidecar/protocol.cpp ${app}/host/sidecar/session.cpp ${app}/host/sidecar/devices.cpp
  ${app}/host/midi/midi_service.cpp ${app}/host/net/osc_service.cpp ${app}/engine/control/midi_host.cpp
  ${app}/engine/control/osc_host.cpp ${app}/engine/control/osc_out_host.cpp)
target_include_directories(ios_session PUBLIC ${app}/host/midi ${app}/engine/control)
target_compile_definitions(ios_session PRIVATE WIRESCAPE_ENGINE_SHA="${engine_sha}")
target_link_libraries(ios_session PUBLIC web_core ios_midi_backend nlohmann_json::nlohmann_json Threads::Threads)

set(WS_STUDIO_DIST "" CACHE PATH "Built Studio (apps/studio/dist)")
add_executable(Wirescape MACOSX_BUNDLE main.mm)
target_link_libraries(Wirescape PRIVATE ios_session "-framework UIKit" "-framework WebKit" "-framework AVFoundation"
  "-framework AudioToolbox" "-framework CoreMIDI" "-framework Foundation")
set_target_properties(Wirescape PROPERTIES
  MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in
  MACOSX_BUNDLE_GUI_IDENTIFIER dev.wirescape.app
  XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER dev.wirescape.app
  XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1"
  XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
foreach(target ios_session Wirescape)
  set_target_properties(${target} PROPERTIES XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC YES)
endforeach()
add_custom_command(TARGET Wirescape POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${WS_STUDIO_DIST} $<TARGET_BUNDLE_CONTENT_DIR:Wirescape>/studio
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${app}/apps/studio/patches $<TARGET_BUNDLE_CONTENT_DIR:Wirescape>/bench)
