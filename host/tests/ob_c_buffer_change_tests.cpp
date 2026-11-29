// SPDX-License-Identifier: GPL-3.0-only
// OB-c oracle row 2 (Q-OBc-2, #902), device-free port of
// tests/native/abi2/ob_c_a10_capture_tests.py
// test_buffer_new_segment_audible_past_reported_latency_and_five_repeat_facts.
// Five repeats, each from a fresh engine: render the drone() graph offline in 128-frame blocks,
// then change the block size to 256 the way Session::setBufferFrames does when the new block
// exceeds the prepared max_block (host/sidecar/session.cpp, prepare_stopped_graph): the same
// patch is loaded again at max_block 256, the master fade-in is armed, and rendering continues
// in 256-frame blocks. No sidecar, no device.
// Pass mark (the Python test's only one): every sample finite, and the first 256-frame segment
// has a nonzero sample within 2 * 256 frames (the reported latency, 2 * block / rate).
// Fact, no pass mark: block count between the change request and the first 256-frame block.
#include "../../sdk/examples/test_support.h"
#include "../document/runtime_patch.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {
using json = nlohmann::json;
constexpr uint32_t RATE = 48000;

json drone(double frequency = 220) {
    return json{
        {"format", "wirescape.native.patch"}, {"version", 2},
        {"modules", json::array({
            {{"id", 1}, {"module", "essentials.vco"}, {"parameters", {{"frequency", frequency}}}},
            {{"id", 2}, {"module", "essentials.output"}, {"parameters", json::object()}}})},
        {"connections", json::array({
            {{"kind", "signal"}, {"from", {{"module", 1}, {"port", "audio"}}},
             {"to", {{"module", 2}, {"port", "audio"}}}}})},
        {"outputs", json::array({
            {{"module", 2}, {"port", "audio"}, {"bus_channel", 0}},
            {{"module", 2}, {"port", "audio"}, {"bus_channel", 1}}})}};
}

wirescape::engine2::Config make_config(uint32_t max_block) {
    wirescape::engine2::Config config{};
    config.sample_rate = RATE;
    config.max_block = max_block;
    config.max_channels = 16;
    config.max_nodes = 64;
    config.event_budget = 2048;
    config.ring_capacity = 256;
    return config;
}

using EnginePtr = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;

EnginePtr load(json patch, uint32_t max_block) {
    // The sidecar's --settings file carries these; the patch loader needs them in the document.
    patch["settings"] = {{"sample_rate", RATE}, {"max_block_frames", max_block}, {"max_channels", 16},
                         {"feedback_block", 32}, {"seed", 42}, {"timing_mode", "immediate"}};
    for (auto &m : patch["modules"]) m["version"] = 2; // the sidecar normalises this for the Python drone()
    auto config = make_config(max_block);
    EnginePtr catalog(app_engine_create(&config), app_engine_destroy);
    REQUIRE(bool(catalog));
    std::string error;
    EnginePtr engine(wirescape::document::load_runtime_patch(patch.dump(), catalog.get(), config, error),
                     app_engine_destroy);
    if (!engine) std::fprintf(stderr, "load failed: %s\n", error.c_str());
    REQUIRE(bool(engine));
    return engine;
}

bool render(AppEngine *engine, uint32_t block, std::vector<float> &out) {
    std::vector<float> buf(block);
    float *channels[] = {buf.data()};
    if (app_engine_render_live(engine, channels, 1, block, app_engine_clock_ns()) != WS2_OK) return false;
    out.insert(out.end(), buf.begin(), buf.end());
    return true;
}
} // namespace

int main() {
    const json patch = drone();
    std::vector<int> spans;
    bool ok = true;
    for (int k = 0; k < 5; ++k) {
        auto engine = load(patch, 128);
        std::vector<float> before;
        for (int b = 0; b < 4; ++b) REQUIRE(render(engine.get(), 128, before));

        // Change request: the quiescent rebuild at max_block 256. It happens between two
        // callbacks, so no 128-frame block is appended after the request.
        int blocks_after_request = 0;
        engine = load(patch, 256);
        app_engine_prepare_master_fade_in(engine.get());

        std::vector<float> segment;
        for (int b = 0; b < 6; ++b) REQUIRE(render(engine.get(), 256, segment));
        spans.push_back(blocks_after_request);

        size_t nonfinite = 0;
        for (float s : before) if (!std::isfinite(s)) ++nonfinite;
        for (float s : segment) if (!std::isfinite(s)) ++nonfinite;
        if (nonfinite) { std::fprintf(stderr, "FAIL repeat %d: %zu nonfinite samples\n", k, nonfinite); ok = false; }

        const size_t latency_frames = 2 * 256;
        size_t first = segment.size();
        for (size_t i = 0; i < latency_frames; ++i)
            if (segment[i] != 0) { first = i; break; }
        if (first == segment.size()) {
            std::fprintf(stderr, "FAIL repeat %d: first 256-frame segment silent within %zu frames\n", k, latency_frames);
            ok = false;
        }
    }
    std::vector<int> sorted = spans;
    std::sort(sorted.begin(), sorted.end());
    const double median = double(sorted[2]); // five repeats: the middle value
    std::string list;
    for (size_t i = 0; i < spans.size(); ++i) list += (i ? "," : "") + std::to_string(spans[i]);
    std::printf("OB-C-ROW2-BUFFER-FACT {\"mark_interval_blocks\":[%s],\"median_blocks\":%g,\"max_blocks\":%d,"
                "\"new_block\":256,\"rate\":%u,\"repeats\":5,"
                "\"note\":\"block counts are not wall-clock latency; in-process change is synchronous\"}\n",
                list.c_str(), median, sorted.back(), RATE);
    if (!ok) return 1;
    std::puts("ob_c_buffer_change_tests: ok");
    return 0;
}
