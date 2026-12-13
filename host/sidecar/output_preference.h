// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Workshop automatic output (Shop, owner 2026-12-09; settings `audio.autoOutput: true`):
//   1. an external audio interface when one is present: the saved one first, else ASIO before WASAPI
//      before the other host APIs (the Focusrite's ASIO driver is the owner's usual route);
//   2. else the laptop's Realtek headphones on WASAPI;
//   3. else the laptop's Realtek speakers on WASAPI;
//   4. else "" and the engine's old rules apply (saved id, then the system default).
// Pure and allocation-light; control thread only. Names are matched case-insensitively.
#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <vector>

namespace wirescape::sidecar {

struct OutputCandidate {
    std::string id, name, host_api;
    bool usable = true; // supported, with at least two outputs
};

inline std::string lowercase(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}
inline bool contains(const std::string &haystack, const char *needle) {
    return haystack.find(needle) != std::string::npos;
}
inline bool is_realtek_output(const std::string &name) { return contains(lowercase(name), "realtek"); }

// An external interface: a vendor ASIO driver, or a name that reads as a USB/pro audio interface. Built-in
// codecs, display/HDMI audio, virtual cables and generic ASIO wrappers never count.
inline bool is_external_output(const std::string &name, const std::string &host_api) {
    const auto n = lowercase(name);
    if (n.empty() || contains(n, "realtek")) return false;
    for (const char *generic : {"asio4all", "flexasio", "generic low latency", "asio2wasapi", "voicemeeter",
                                "virtual", "cable", "steam streaming", "nvidia", "intel", "display audio", "hdmi",
                                "displayport", "sound mapper", "primary sound", "remote audio", "bluetooth"})
        if (contains(n, generic)) return false;
    if (host_api == "ASIO") return true;
    for (const char *brand : {"focusrite", "scarlett", "clarett", "usb", "motu", "rme", "fireface", "babyface",
                              "audient", "presonus", "behringer", "umc", "steinberg", "universal audio", "apollo",
                              "solid state logic", "ssl 2", "arturia", "minifuse", "audiofuse", "komplete",
                              "native instruments", "zoom", "roland", "rubix", "yamaha", "apogee", "m-audio",
                              "tascam", "mackie", "evo4", "evo8", "evo 4", "evo 8", "id4", "id14", "id22", "id44"})
        if (contains(n, brand)) return true;
    return false;
}

inline int host_rank(const std::string &host_api) {
    if (host_api == "ASIO") return 0;
    if (host_api == "Windows WASAPI") return 1;
    if (host_api == "Windows WDM-KS") return 2;
    if (host_api == "Windows DirectSound") return 3;
    if (host_api == "MME") return 4;
    return 5;
}

// The id to open, or "" when nothing matched. `skip` holds ids that just failed to open.
inline std::string preferred_output(const std::vector<OutputCandidate> &list, const std::string &saved,
                                    const std::set<std::string> &skip = {}) {
    const OutputCandidate *best = nullptr;
    for (const auto &d : list) {
        if (!d.usable || skip.count(d.id) || !is_external_output(d.name, d.host_api)) continue;
        if (d.id == saved) return d.id;
        if (!best || host_rank(d.host_api) < host_rank(best->host_api)) best = &d;
    }
    if (best) return best->id;
    for (const char *kind : {"headphone", "speaker"})
        for (const auto &d : list)
            if (d.usable && !skip.count(d.id) && d.host_api == "Windows WASAPI" && is_realtek_output(d.name) &&
                contains(lowercase(d.name), kind))
                return d.id;
    return {};
}

// A change in the plain output names (MME, read without PortAudio) that should move the automatic choice:
// a new external interface or new Realtek headphones appeared.
inline bool better_output_appeared(const std::vector<std::string> &before, const std::vector<std::string> &now) {
    for (const auto &name : now) {
        if (std::find(before.begin(), before.end(), name) != before.end()) continue;
        if (is_external_output(name, "MME") ||
            (is_realtek_output(name) && contains(lowercase(name), "headphone")))
            return true;
    }
    return false;
}

} // namespace wirescape::sidecar
