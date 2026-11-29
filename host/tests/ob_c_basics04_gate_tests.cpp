// SPDX-License-Identifier: GPL-3.0-only
// OB-c oracle row 3 (Q-OBc-3, #896), device-free port of
// tests/native/abi2/ob_c_a10_capture_tests.py test_basics04_gate_step_peaks_60db_and_all_finite.
// Renders the bundled basics-04 patch offline (no sidecar, no device) in five variants:
// bundled, and attack {0.001, 0.005} (module 8) x gain {bundled, 2.0} (module 7).
// Per variant: every sample finite; for steps 0-15, each enabled gate step (module 2) has a
// peak in [(step+0.1)*step_frames, (step+0.9)*step_frames) of at least median * 10^(-60/20).
// Origin is frame 0 of the offline render. Startup step 0 and step 8 are never exempt.
#include "../../sdk/examples/test_support.h"
#include "../document/runtime_patch.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifndef WS_BASICS04_PATCH
#error "WS_BASICS04_PATCH must name the bundled basics-04 patch"
#endif

namespace {
using json = nlohmann::json;

json &module(json &patch, int id) {
    for (auto &m : patch["modules"]) if (m["id"].get<int>() == id) return m;
    std::fprintf(stderr, "missing module %d\n", id);
    std::abort();
}

struct Variant { std::string name; bool override_params; double attack, gain; };

// Returns true when every check passes.
bool run_variant(const json &source, const Variant &v, double step_frames, const std::vector<int> &gates) {
    json patch = source;
    if (v.override_params) {
        module(patch, 8)["parameters"]["attack"] = v.attack;
        module(patch, 7)["parameters"]["gain"] = v.gain;
    }
    wirescape::engine2::Config config{};
    config.sample_rate = 48000;
    config.max_block = 128;
    config.max_channels = 16;
    config.max_nodes = 64;
    config.event_budget = 2048;
    config.ring_capacity = 256;
    std::unique_ptr<AppEngine, decltype(&app_engine_destroy)> catalog(
        app_engine_create(&config), app_engine_destroy);
    REQUIRE(bool(catalog));
    std::string error;
    std::unique_ptr<AppEngine, decltype(&app_engine_destroy)> engine(
        wirescape::document::load_runtime_patch(patch.dump(), catalog.get(), config, error),
        app_engine_destroy);
    if (!engine) { std::fprintf(stderr, "load failed: %s\n", error.c_str()); return false; }

    const size_t frames = size_t(std::ceil(16 * step_frames)) + 4 * 128;
    const size_t blocks = (frames + 127) / 128;
    std::vector<float> pcm;
    pcm.reserve(blocks * 128);
    std::vector<float> out(128);
    float *channels[] = {out.data()};
    for (size_t b = 0; b < blocks; ++b) {
        REQUIRE(app_engine_render_live(engine.get(), channels, 1, 128, app_engine_clock_ns()) == WS2_OK);
        pcm.insert(pcm.end(), out.begin(), out.end());
    }
    bool ok = true;
    size_t nonfinite = 0;
    for (float s : pcm) if (!std::isfinite(s)) ++nonfinite;
    if (nonfinite) { std::fprintf(stderr, "FAIL %s: %zu nonfinite samples\n", v.name.c_str(), nonfinite); ok = false; }

    std::vector<double> peaks;
    std::vector<int> steps;
    for (int step = 0; step < 16; ++step) {
        if (!gates[size_t(step % 8)]) continue;
        const size_t first = size_t((step + .1) * step_frames), last = size_t((step + .9) * step_frames);
        REQUIRE(pcm.size() > last);
        double peak = 0;
        for (size_t i = first; i < last; ++i) peak = std::max(peak, double(std::fabs(pcm[i])));
        peaks.push_back(peak);
        steps.push_back(step);
    }
    REQUIRE(peaks.size() == 14);
    std::vector<double> sorted = peaks;
    std::sort(sorted.begin(), sorted.end());
    const double median = (sorted[6] + sorted[7]) / 2;
    const double floor_peak = median * std::pow(10.0, -60.0 / 20.0);
    std::string line = "OB-C-ROW3-BASICS04 variant=" + v.name + " peaks=[";
    char buf[64];
    for (size_t i = 0; i < peaks.size(); ++i) {
        std::snprintf(buf, sizeof buf, "%s%.6g", i ? "," : "", peaks[i]);
        line += buf;
    }
    std::snprintf(buf, sizeof buf, "] median=%.6g", median);
    line += buf;
    std::printf("%s\n", line.c_str());
    if (!(median > 0)) { std::fprintf(stderr, "FAIL %s: silent median gate peak\n", v.name.c_str()); ok = false; }
    for (size_t i = 0; i < peaks.size(); ++i)
        if (!(peaks[i] >= floor_peak)) {
            std::fprintf(stderr, "FAIL %s: step %d peak %.6g below median-60dB %.6g\n",
                         v.name.c_str(), steps[i], peaks[i], floor_peak);
            ok = false;
        }
    return ok;
}
} // namespace

int main() {
    std::ifstream file(WS_BASICS04_PATCH, std::ios::binary);
    REQUIRE(bool(file));
    std::stringstream text;
    text << file.rdbuf();
    json source = json::parse(text.str());
    auto &seq = module(source, 2);
    std::vector<int> gates;
    for (int i = 1; i <= 8; ++i) gates.push_back(int(seq["parameters"]["gate" + std::to_string(i)].get<double>()));
    REQUIRE((gates == std::vector<int>{1, 1, 1, 1, 1, 1, 1, 0}));
    auto &clock = module(source, 1)["parameters"];
    const double beat_hz = clock["bpm"].get<double>() / 60;
    const double step_frames = 48000.0 / (beat_hz * clock["ticks_per_beat"].get<double>());
    const double bundled_gain = module(source, 7)["parameters"]["gain"].get<double>();

    std::vector<Variant> variants{{"bundled", false, 0, 0}};
    for (double a : {0.001, 0.005})
        for (double g : {bundled_gain, 2.0}) {
            char name[64];
            std::snprintf(name, sizeof name, "attack%g-gain%g", a, g);
            variants.push_back({name, true, a, g});
        }
    bool all = true;
    for (const auto &v : variants) all = run_variant(source, v, step_frames, gates) && all;
    if (!all) return 1;
    std::puts("ob_c_basics04_gate_tests: ok");
    return 0;
}
