// SPDX-License-Identifier: GPL-3.0-only
#include "../../tests/native/abi2/allocation_watch.h"
#include "callback_render.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace {
using wirescape::audio::render_callback_block;
void check(bool ok, const char *expression, int line) {
    if (ok) return;
    std::fprintf(stderr, "%d: %s\n", line, expression);
    std::abort();
}
#define CHECK(x) check(bool(x), #x, __LINE__)
constexpr uint32_t block = 256, rate = 48000;
constexpr uint64_t epoch = 1000000000000000ULL;
using App = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;
App graph(bool bench = false, bool tapped = false) {
    wirescape::engine2::Config cfg{};
    cfg.sample_rate = rate;
    cfg.max_block = block;
    cfg.max_nodes = bench ? 64u : 8u;
    cfg.event_budget = 2048;
    App app(app_engine_create(&cfg), app_engine_destroy);
    CHECK(app);
    CHECK(app_engine_add_node(app.get(), 1, "midi.in") == WS2_OK);
    CHECK(app_engine_add_node(app.get(), 2, "midi.to_cv") == WS2_OK);
    CHECK(app_engine_add_node(app.get(), 3, "essentials.vco") == WS2_OK);
    CHECK(app_engine_add_node(app.get(), 4, "essentials.adsr") == WS2_OK);
    CHECK(app_engine_add_node(app.get(), 5, "essentials.vca") == WS2_OK);
    CHECK(app_engine_add_node(app.get(), 6, "essentials.output") == WS2_OK);
    CHECK(app_engine_connect(app.get(), 1, 0, 2, 0) == WS2_OK);
    CHECK(app_engine_connect(app.get(), 2, 0, 3, 0) == WS2_OK); // pitch
    CHECK(app_engine_connect(app.get(), 2, 1, 4, 0) == WS2_OK); // gate
    if (!bench) CHECK(app_engine_connect(app.get(), 3, 0, 5, 0) == WS2_OK);
    CHECK(app_engine_connect(app.get(), 4, 0, 5, 1) == WS2_OK);
    CHECK(app_engine_connect(app.get(), 5, 0, 6, 0) == WS2_OK);
    CHECK(app_engine_native(app.get()).output(6, 0, 1));
    if (bench) {
        std::vector<wirescape::engine2::Tap> taps;
        for (uint32_t id = 10; id < 42; ++id) {
            CHECK(app_engine_add_node(app.get(), id, "essentials.vco") == WS2_OK);
            CHECK(app_engine_connect(app.get(), id == 10 ? 3 : id - 1, 0, id, 1) == WS2_OK);
            taps.push_back({wirescape::engine2::Tap::Param, id, 0});
            taps.push_back({wirescape::engine2::Tap::Output, id, 0});
        }
        CHECK(app_engine_connect(app.get(), 41, 0, 5, 0) == WS2_OK);
        if (tapped) CHECK(app_engine_native(app.get()).set_telemetry_taps(taps));
    }
    CHECK(app_engine_prepare(app.get(), 6, 0) == WS2_OK);
    CHECK(app_engine_initialize_parameter(app.get(), 2, "voice_count", 1) == WS2_OK);
    CHECK(app_engine_initialize_parameter(app.get(), 4, "attack", .0001f) == WS2_OK);
    CHECK(app_engine_initialize_parameter(app.get(), 4, "release", .005f) == WS2_OK);
    return app;
}
void midi(AppEngine *app, bool on, uint64_t when) {
    ws2_event event{};
    event.struct_size = sizeof(event);
    event.type = WS2_MIDI;
    event.source_id = 1;
    event.note_id = -1;
    event.ump_words = 1;
    event.ump[0] = on ? 0x20903c64u : 0x20803c00u;
    // Same producer, direct port, timestamp mode and generation as midi::Host::emit.
    auto &engine = app_engine_native(app);
    CHECK(engine.enqueue(1, 1, WS2_DIRECT_PORT, event, when, wirescape::engine2::Timing::Timestamped,
                         engine.meter().generation) == WS2_OK);
}
void live_notes(uint32_t offset) {
    auto app = graph();
    std::array<float, 512> scratch{}, out{};
    static_assert(out.size() == size_t{block} * 2);
    std::atomic<uint64_t> faults{0};
    uint64_t frame = 0;
    auto render = [&] {
        bool ok;
        uint64_t allocations;
        {
            allocation_watch::Scope watch;
            const auto now = epoch + frame * 1000000000ULL / rate;
            ok = render_callback_block(app.get(), scratch.data(), block, out.data(), block, now, faults);
            allocations = watch.allocations();
        }
        CHECK(ok && allocations == 0 && faults.load() == 0);
        for (size_t i = 0; i < block; ++i) {
            CHECK(std::isfinite(out[2 * i]) && std::abs(out[2 * i]) <= 1);
            CHECK(out[2 * i] == out[2 * i + 1]);
        }
        frame += block;
    };
    render(); // prime the clock and signal graph, initially silent
    for (float value : out) CHECK(value == 0);
    midi(app.get(), true, epoch + (frame + offset) * 1000000000ULL / rate);
    uint64_t onset = UINT64_MAX;
    // D13 intentionally adds one max-block ingress lead. Under the old offline
    // call the epoch stamp maps far into the future, and this onset assertion fails.
    const uint64_t expected = frame + offset + block;
    for (unsigned n = 0; n < 3; ++n) {
        const auto start = frame;
        render();
        for (size_t i = 0; i < block; ++i)
            if (std::abs(out[2 * i]) > 1e-6f && onset == UINT64_MAX) onset = start + i;
    }
    CHECK(onset != UINT64_MAX);
    CHECK(onset + block >= expected && onset < expected + block);
    if (!offset) CHECK(onset < uint64_t{3} * block); // audible within the first two post-injection blocks
    midi(app.get(), false, epoch + frame * 1000000000ULL / rate);
    for (unsigned n = 0; n < 4; ++n) render(); // ingress lead + 5 ms release + one block
    for (float value : out) CHECK(value == 0);
    // Invalid output sizes follow the existing abort/silence path, before render.
    std::array<float, 514> oversized;
    static_assert(oversized.size() == (size_t{block} + 1) * 2);
    oversized.fill(1);
    CHECK(!render_callback_block(app.get(), scratch.data(), block, oversized.data(), block + 1, epoch, faults));
    for (float value : oversized) CHECK(value == 0);
    CHECK(!render_callback_block(app.get(), scratch.data(), block, nullptr, block, epoch, faults));
    CHECK(faults.load() == 2);
}

// Four Macro knobs (distinct constants) feed four Outputs on bus 0..3.
App four_bus_graph(const float (&value)[4]) {
    wirescape::engine2::Config cfg{};
    cfg.sample_rate = rate;
    cfg.max_block = block;
    cfg.max_nodes = 16;
    cfg.event_budget = 2048;
    App app(app_engine_create(&cfg), app_engine_destroy);
    CHECK(app);
    CHECK(app_engine_add_node(app.get(), 1, "essentials.macro") == WS2_OK);
    for (uint32_t k = 0; k < 4; ++k) {
        CHECK(app_engine_add_node(app.get(), 11 + k, "essentials.output") == WS2_OK);
        CHECK(app_engine_connect(app.get(), 1, k, 11 + k, 0) == WS2_OK);
        // Engine::output appends a bus route; app_engine_prepare below adds node 11 -> bus 0.
        if (k) CHECK(app_engine_native(app.get()).output(11 + k, 0, k));
    }
    CHECK(app_engine_prepare(app.get(), 11, 0) == WS2_OK);
    for (uint32_t k = 0; k < 4; ++k)
        CHECK(app_engine_initialize_parameter(app.get(), 1, ("knob" + std::to_string(k + 1)).c_str(), value[k]) == WS2_OK);
    return app;
}
void four_channels() {
    const float value[4]{.1f, .2f, .3f, .4f};
    auto app = four_bus_graph(value);
    std::vector<float> scratch(size_t(block) * 4), out(size_t(block) * 4, 9.f);
    std::atomic<uint64_t> faults{0};
    for (int n = 0; n < 4; ++n) {
        uint64_t allocations;
        bool ok;
        {
            allocation_watch::Scope watch;
            ok = render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults, 4);
            allocations = watch.allocations();
        }
        CHECK(ok && allocations == 0);
    }
    for (uint32_t i = 0; i < block; ++i)
        for (uint32_t c = 0; c < 4; ++c)
            CHECK(std::abs(out[size_t(i) * 4 + c] - value[c]) < 1e-6f); // unity live gain, below the limiter knee
    CHECK(faults.load() == 0);
    // Render fault path zeroes exactly frames * 4 and nothing beyond.
    std::vector<float> oversized(size_t(block + 1) * 4 + 1, 9.f);
    CHECK(!render_callback_block(app.get(), scratch.data(), block, oversized.data(), block + 1, epoch, faults, 4));
    CHECK(std::all_of(oversized.begin(), oversized.end() - 1, [](float v) { return v == 0.f; }));
    CHECK(oversized.back() == 9.f);
    CHECK(faults.load() == 1);
    // 0 and 17 channels are counted faults; output is zeroed (2 * frames) only when non-null.
    std::vector<float> guard(16, 9.f);
    CHECK(!render_callback_block(app.get(), scratch.data(), block, guard.data(), 4, epoch, faults, 17));
    CHECK(std::all_of(guard.begin(), guard.begin() + 8, [](float v) { return v == 0.f; }));
    CHECK(guard[8] == 9.f);
    CHECK(!render_callback_block(app.get(), scratch.data(), block, nullptr, 4, epoch, faults, 17));
    CHECK(!render_callback_block(app.get(), scratch.data(), block, guard.data(), 4, epoch, faults, 0));
    CHECK(faults.load() == 4);
}
// output-level: the live level is a runtime value. A change ramps across one block, the next block sits at
// the new gain, and the soft limiter keeps every sample within +-1 (and linear below -1 dBFS).
void output_level() {
    const float value[4]{.1f, .2f, .3f, .4f};
    auto app = four_bus_graph(value);
    std::vector<float> scratch(size_t(block) * 4), out(size_t(block) * 4, 9.f);
    std::atomic<uint64_t> faults{0};
    CHECK(render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults, 4));
    ws_set_output_gain_db(-6.);
    const float half = ws_output_gain_from_db(-6.);
    {
        allocation_watch::Scope watch;
        CHECK(render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults, 4));
        CHECK(watch.allocations() == 0);
    }
    for (uint32_t i = 0; i + 1 < block; ++i) CHECK(out[size_t(i + 1) * 4 + 3] < out[size_t(i) * 4 + 3]); // ramping down
    CHECK(std::abs(out[size_t(block - 1) * 4 + 3] - .4f * half) < 1e-6f);
    CHECK(render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults, 4));
    for (uint32_t i = 0; i < block; ++i)
        for (uint32_t c = 0; c < 4; ++c) CHECK(std::abs(out[size_t(i) * 4 + c] - value[c] * half) < 1e-6f);
    ws_set_output_gain_db(12.); // .4 * 3.98 = 1.59: limited, never above 1
    CHECK(render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults, 4));
    CHECK(render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults, 4));
    const float hot = out[size_t(block - 1) * 4 + 3];
    CHECK(hot > .95f && hot < 1.f);
    CHECK(out[size_t(block - 1) * 4] == .1f * ws_output_gain_from_db(12.)); // .398 stays linear
    CHECK(ws_output_sample(-3.f) < -.95f && ws_output_sample(-3.f) >= -1.f);
    CHECK(ws_output_sample(1e9f) <= 1.f && ws_output_sample(NAN) == 0.f);
    CHECK(faults.load() == 0);
    ws_set_output_gain_db(0.);
    CHECK(render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults, 4));
}
} // namespace
int main(int argc, char **argv) {
    if (argc == 1) {
        four_channels();
        output_level();
    }
    if (argc == 2 && std::strcmp(argv[1], "--telemetry-bench") == 0) {
        auto plain = graph(true, false), tapped = graph(true, true);
        std::array<float, 512> scratch{}, out{};
        std::atomic<uint64_t> faults{0};
        std::array<double, 5> baseline{}, enabled{};
        auto measure = [&](App &app) {
            for (unsigned n = 0; n < 256; ++n)
                CHECK(render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults));
            const auto start = std::chrono::steady_clock::now();
            for (unsigned n = 0; n < 800; ++n)
                CHECK(render_callback_block(app.get(), scratch.data(), block, out.data(), block, epoch, faults));
            return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / 800;
        };
        for (unsigned n = 0; n < 5; ++n) {
            // Alternate order to avoid consistently favoring one graph with thermal/cache drift.
            if (n % 2) {
                enabled[n] = measure(tapped);
                baseline[n] = measure(plain);
            } else {
                baseline[n] = measure(plain);
                enabled[n] = measure(tapped);
            }
        }
        float values[64]{};
        uint32_t counts[64]{};
        uint64_t frame = 0;
        const auto taps = app_engine_native(tapped.get()).read_telemetry(values, counts, 64, frame);
        std::array<double, 5> ratios{};
        bool passed = taps == 64 && frame > 0 && faults.load() == 0;
        for (unsigned n = 0; n < ratios.size(); ++n) {
            const bool base_ok = std::isfinite(baseline[n]) && baseline[n] > 0;
            const bool tap_ok = std::isfinite(enabled[n]) && enabled[n] > 0;
            const bool valid = base_ok && tap_ok;
            ratios[n] = valid ? enabled[n] / baseline[n] : 0;
            passed = passed && valid && std::isfinite(ratios[n]) && ratios[n] > 0;
        }
        auto ordered = ratios;
        std::sort(ordered.begin(), ordered.end());
        const double median_ratio = ordered[2];
        passed = passed && median_ratio <= 1.05;
        std::printf("telemetry_bench {\"taps\":64,\"rate\":48000,\"frames\":256,\"plain_ns\":[");
        for (unsigned n = 0; n < 5; ++n) std::printf("%s%.3f", n ? "," : "", baseline[n]);
        std::printf("],\"tapped_ns\":[");
        for (unsigned n = 0; n < 5; ++n) std::printf("%s%.3f", n ? "," : "", enabled[n]);
        std::printf("],\"ratios\":[");
        for (unsigned n = 0; n < ratios.size(); ++n) std::printf("%s%.6f", n ? "," : "", ratios[n]);
        std::printf("],\"median_ratio\":%.6f,\"faults\":%llu,\"result\":\"%s\"}\n", median_ratio,
                    static_cast<unsigned long long>(faults.load()), passed ? "PASS" : "FAIL");
        return passed ? 0 : 1;
    }
    CHECK(argc == 1);
    wirescape::audio::CallbackMetrics metrics;
    CHECK(!std::isfinite(metrics.read())); // no fabricated pre-callback zero
    uint64_t allocations;
    {
        allocation_watch::Scope watch;
        metrics.publish(500000, 240, 48000); // 0.5 ms / 5 ms = 10%
        allocations = watch.allocations();
    }
    CHECK(allocations == 0 && std::abs(metrics.read() - 10) < 1e-5);
    metrics.publish(500000, 120, 48000); // use actual callback frames
    CHECK(std::abs(metrics.read() - 20) < 1e-5);
    metrics.publish(6000000, 240, 48000); // never cap an overload at 100%
    CHECK(std::abs(metrics.read() - 120) < 1e-5);
    metrics.publish(0, 240, 48000);
    CHECK(metrics.read() == 0);            // measured zero differs from no sample
    CHECK(metrics.underflows.load() == 0); // slow render alone is not a backend dropout
    metrics.publish(500000, 240, 48000, true);
    metrics.publish(500000, 240, 48000, true);
    metrics.publish(500000, 240, 48000, false);
    CHECK(metrics.underflows.load() == 2);
    metrics.publish(1, 0, 48000);
    CHECK(!std::isfinite(metrics.read()));

    live_notes(0);
    live_notes(block / 2);
    std::puts("PASS live callback MIDI onset/release, mid-block timestamps, stereo and zero allocations");
}
