// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// --asio-diagnose (#1353): names why an ASIO driver fails to load inside our process.
// The report builder is pure and portable; the probes are Windows-only (asio_diagnose.cpp).
#include <cstdint>
#include <string>
#include <vector>
namespace wirescape::audio {
// What one apartment (the engine's thread, or a fresh STA thread) saw for one driver.
struct AsioCreateProbe {
    std::string apartment;          // "STA"|"MTA"|"NA"|"none" when the probe ran
    bool cocreate_attempted = false; // false when the registry key had no usable CLSID
    int32_t cocreate_hresult = 0;
    bool init_attempted = false;     // only when creation succeeded
    bool init_ok = false;
    std::string error_message;       // driver getErrorMessage, raw bytes (at most 124)
};
struct AsioDriverRecord {
    std::string name;
    bool has_clsid = false;
    std::string clsid;
    bool has_inproc = false;
    std::string inproc_path;
    bool inproc_exists = false;
    std::string threading_model;     // empty: value absent
    AsioCreateProbe current, sta;
};
struct AsioPortAudioList {
    bool ran = false;
    int init_result = 0, terminate_result = 0;
    std::vector<std::string> asio_devices;
};
struct AsioReportInput {
    std::string thread; // apartment of the engine's thread, recorded before PortAudio init
    AsioPortAudioList portaudio_current, portaudio_sta;
    std::vector<AsioDriverRecord> drivers;
};
// One JSON object (no trailing newline). Strings are sanitised to valid UTF-8.
std::string build_asio_report(const AsioReportInput &input);
// Prints nothing itself. Windows: runs the probes and returns the report.
// Elsewhere: {"asio":"unsupported"}. Loads drivers: call only with --confirm-audio.
std::string run_asio_diagnose(const std::string &directory);
// "STA"|"MTA"|"NA"|"none" for the calling thread (Windows); "none" elsewhere.
std::string current_apartment_name();
} // namespace wirescape::audio
