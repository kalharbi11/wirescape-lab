// SPDX-License-Identifier: GPL-3.0-only
// OB-c row 4 (#897): scene-07 click events after panic, device-free.
// Ports tests/native/abi2/ob_c_a10_click_tests.py::test_scene07_two_exact_frame_panics_vs_no_panic_reference
// (reads facts/tests/ob_c_oracles.md row 4). Renders the bundled scene-07 patch offline with
// app_engine_render_live (no sidecar, no device): one no-panic reference and two runs with one
// panic each at an exact frame, mid-note 8192 and between-notes 275200. Before its panic frame a
// run must equal the reference sample for sample (else the test is broken, not the product).
// In the 500 ms window after the panic the run's click_events must be <= the reference's.
// The detector is a port of bench/offline/metrics.py:38-89 click_events with its thresholds
// unchanged; the only tolerance is the one the detector quotes. Nothing here relaxes it.
#include "../control/app_engine.h"
#include "../../host/document/runtime_patch.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#ifndef WS_SCENE07_PATCH
#error "WS_SCENE07_PATCH must name apps/studio/patches/scene-07-witching-hour.json"
#endif

namespace {
using Owner = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;
constexpr uint32_t kBlock = 128;
constexpr uint32_t kRate = 48000;
constexpr uint32_t kTotal = 327680; // block multiple, > latest panic + 500 ms + guard
constexpr uint32_t kMidNote = 8192;
constexpr uint32_t kBetweenNotes = 275200;
constexpr double kPostPanicMs = 500;
int failures = 0;
void check(bool ok, const std::string &what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
}

// ---- detector: bench/offline/metrics.py:38-89 -------------------------------------------
// Second-order sections of scipy.signal.butter(3, min(2000, rate*.2), "highpass", fs=rate,
// output="sos") (metrics.py:55-56), designed by bilinear transform: one first-order section
// (carrying the gain) and one biquad.
struct Section { double b0, b1, b2, a1, a2; };
std::array<Section, 2> highpass_sos(double rate) {
    const double fc = std::min(2000.0, rate * .2);
    const double w = std::tan(M_PI * fc / rate);
    const double d1 = 1 + w;
    const double d2 = 1 + w + w * w;
    const double gain = (1 / d1) * (1 / d2);
    return {{{gain, -gain, 0, (w - 1) / d1, 0},
             {1, -2, 1, (2 * w * w - 2) / d2, (1 - w + w * w) / d2}}};
}
// sosfilt (direct form II transposed) with state z[section][2], in place.
void sosfilt(const std::array<Section, 2> &sos, std::vector<double> &x,
             std::array<std::array<double, 2>, 2> z) {
    for (size_t s = 0; s < sos.size(); ++s) {
        const Section &c = sos[s];
        double z0 = z[s][0], z1 = z[s][1];
        for (double &v : x) {
            const double y = c.b0 * v + z0;
            z0 = c.b1 * v - c.a1 * y + z1;
            z1 = c.b2 * v - c.a2 * y;
            v = y;
        }
    }
}
// scipy.signal.sosfilt_zi: steady-state step response, scaled by the DC gain so far.
std::array<std::array<double, 2>, 2> sosfilt_zi(const std::array<Section, 2> &sos) {
    std::array<std::array<double, 2>, 2> zi{};
    double scale = 1;
    for (size_t s = 0; s < sos.size(); ++s) {
        const Section &c = sos[s];
        const double g = (c.b0 + c.b1 + c.b2) / (1 + c.a1 + c.a2);
        zi[s] = {scale * (g - c.b0), scale * (c.b2 - c.a2 * g)};
        scale *= g;
    }
    return zi;
}
// scipy.signal.sosfiltfilt with default odd padding; padlen = 3 * (2 * 2 + 1 - 1) = 12
// (the first section has b2 == a2 == 0).
std::vector<double> sosfiltfilt(const std::array<Section, 2> &sos, const std::vector<double> &x) {
    constexpr size_t pad = 12;
    std::vector<double> e;
    e.reserve(x.size() + 2 * pad);
    for (size_t i = pad; i >= 1; --i) e.push_back(2 * x.front() - x[i]);
    e.insert(e.end(), x.begin(), x.end());
    for (size_t i = 2; i <= pad + 1; ++i) e.push_back(2 * x.back() - x[x.size() - i]);
    const auto zi = sosfilt_zi(sos);
    auto z = zi;
    for (auto &row : z) for (double &v : row) v *= e.front();
    sosfilt(sos, e, z);
    std::reverse(e.begin(), e.end());
    z = zi;
    for (auto &row : z) for (double &v : row) v *= e.front();
    sosfilt(sos, e, z);
    std::reverse(e.begin(), e.end());
    return {e.begin() + pad, e.end() - pad};
}
struct Click { double time_s, size_fs, ratio; };
// audio: interleaved stereo (frames * 2), averaged to mono like np.mean(axis=1).
std::vector<Click> click_events(const float *stereo, size_t frames, double rate = kRate,
                                double ratio_threshold = 3.0) {
    std::vector<double> x(frames);
    for (size_t i = 0; i < frames; ++i)
        x[i] = (double(stereo[2 * i]) + double(stereo[2 * i + 1])) / 2;
    const size_t window = std::max<size_t>(8, size_t(std::llround(rate * .001)));
    const size_t windows = frames / window;
    if (windows < 60) return {};
    const auto filtered = sosfiltfilt(highpass_sos(rate), x);
    std::vector<double> energy(windows), sums(windows + 1, 0.0);
    for (size_t k = 0; k < windows; ++k) {
        double acc = 0;
        for (size_t j = 0; j < window; ++j) acc += filtered[k * window + j] * filtered[k * window + j];
        energy[k] = acc / double(window);
        sums[k + 1] = sums[k] + energy[k];
    }
    std::vector<std::pair<long, Click>> events;
    const auto mean = [&](size_t from, size_t to) {
        double acc = 0;
        for (size_t i = from; i < to; ++i) acc += x[i];
        return acc / double(to - from);
    };
    for (size_t i = 0; i < windows; ++i) {
        const size_t left = i >= 25 ? i - 25 : 0, right = std::min(windows, i + 26);
        const size_t near_left = std::max(left, i >= 2 ? i - 2 : 0), near_right = std::min(right, i + 3);
        const size_t count = (near_left - left) + (right - near_right);
        const double reference = ((sums[near_left] - sums[left]) + (sums[right] - sums[near_right])) /
                                 double(std::max<size_t>(count, 1));
        const double ratio = std::sqrt(energy[i] / std::max(reference, 1e-15));
        // metrics.py:69-70: index >= 25, index < windows - 25, ratio >= 3.0, sqrt(energy) >= .002
        if (!(i >= 25 && i + 25 < windows && ratio >= ratio_threshold && std::sqrt(energy[i]) >= .002))
            continue;
        const size_t center = i * window;
        const double size = std::fabs(mean(center + window, center + 21 * window) -
                                      mean(center - 20 * window, center));
        if (size < .015) continue; // metrics.py:80
        const Click event{double(i + .5) * double(window) / rate, size, ratio};
        if (!events.empty() && long(i) - events.back().first <= 3) { // metrics.py:84-86
            if (event.ratio > events.back().second.ratio) events.back() = {long(i), event};
        } else {
            events.push_back({long(i), event});
        }
    }
    std::vector<Click> out;
    for (const auto &[index, event] : events) out.push_back(event);
    return out;
}
// ob_c_a10_click_tests.py:65-74: 500 ms after `start`, with the 50 ms guard around it.
size_t after_clicks(const std::vector<float> &stereo, uint32_t start) {
    const uint32_t guard = uint32_t(.05 * kRate);
    const uint32_t end = start + uint32_t(std::llround(kPostPanicMs * kRate / 1000));
    check(start >= guard && size_t(end) + guard <= stereo.size() / 2, "click window inside capture");
    const auto events = click_events(stereo.data() + size_t(start - guard) * 2, end + guard - (start - guard));
    const double lo = double(guard) / kRate, hi = double(guard) / kRate + kPostPanicMs / 1000;
    size_t n = 0;
    for (const auto &e : events) if (lo <= e.time_s && e.time_s < hi) ++n;
    return n;
}

// ---- detector self-checks ---------------------------------------------------------------
void detector_witness() {
    std::vector<float> step(2 * 9600, 0.f); // 200 ms
    for (size_t i = 4800; i < 9600; ++i) step[2 * i] = step[2 * i + 1] = .3f;
    const auto hit = click_events(step.data(), 9600);
    check(hit.size() == 1, "ported detector finds the click in a synthetic step (got " +
                               std::to_string(hit.size()) + ")");
    if (hit.size() == 1) check(std::fabs(hit[0].time_s - 0.1) < .002, "step click time near 0.100 s");
    std::vector<float> sine(2 * 9600);
    for (size_t i = 0; i < 9600; ++i)
        sine[2 * i] = sine[2 * i + 1] = .3f * float(std::sin(2 * M_PI * 220 * double(i) / kRate));
    check(click_events(sine.data(), 9600).empty(), "ported detector finds no click in a steady sine");
    check(click_events(step.data(), 2000).empty(), "fewer than 60 windows gives no events");
}

// ---- scene-07 renders (reuses ob_c_a10_audio_runner.cpp scene mode) -----------------------
std::string read(const char *path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
wirescape::engine2::Config test_config() {
    wirescape::engine2::Config c{};
    c.sample_rate = kRate;
    c.max_block = kBlock;
    c.max_channels = 32;
    c.event_budget = 2048;
    return c;
}
bool render(AppEngine *catalogue, const std::string &patch, std::vector<float> &out,
            uint32_t panic_at, int gate_expect) {
    const auto c = test_config();
    std::string error;
    Owner graph(wirescape::document::load_runtime_patch(patch, catalogue, c, error), app_engine_destroy);
    if (!graph) { std::fprintf(stderr, "INFRA: patch failed to load: %s\n", error.c_str()); return false; }
    out.assign(size_t(kTotal) * 2, 0.f);
    std::array<float, kBlock> left{}, right{};
    float *rows[]{left.data(), right.data()};
    for (uint32_t frame = 0; frame < kTotal; frame += kBlock) {
        if (frame == panic_at) {
            if (gate_expect != -1) {
                const float gate = app_engine_native(graph.get()).output_sample(2, 1, 0, kBlock - 1);
                if ((gate > 0.5f) != (gate_expect == 1)) {
                    std::fprintf(stderr, "INFRA: frame %u is not in the requested scene07 gate phase\n", frame);
                    return false;
                }
            }
            if (app_engine_panic(graph.get()) != WS2_OK) { std::fprintf(stderr, "INFRA: panic failed\n"); return false; }
        }
        // Deterministic callback clock: one block per 128/48000 s from an arbitrary origin.
        if (app_engine_render_live(graph.get(), rows, 2, kBlock,
                                   1000000000ull + uint64_t(frame) * 1000000000ull / kRate) != WS2_OK) {
            std::fprintf(stderr, "INFRA: render failed\n");
            return false;
        }
        for (uint32_t i = 0; i < kBlock; ++i) {
            if (!std::isfinite(left[i]) || !std::isfinite(right[i])) {
                std::fprintf(stderr, "PRODUCT: nonfinite samples at frame %u\n", frame + i);
                return false;
            }
            out[2 * size_t(frame + i)] = left[i];
            out[2 * size_t(frame + i) + 1] = right[i];
        }
    }
    return true;
}
void scene07() {
    const std::string patch = read(WS_SCENE07_PATCH);
    check(patch.find("Witching Hour") != std::string::npos, "INFRA: expected the bundled scene-07 patch");
    const auto c = test_config();
    Owner catalogue(app_engine_create(&c), app_engine_destroy);
    check(bool(catalogue), "INFRA: create module catalogue");
    if (!catalogue || patch.empty()) return;
    std::vector<float> reference, mid, between;
    if (!render(catalogue.get(), patch, reference, UINT32_MAX, -1) ||
        !render(catalogue.get(), patch, mid, kMidNote, 1) ||
        !render(catalogue.get(), patch, between, kBetweenNotes, 0)) {
        check(false, "INFRA: scene-07 render");
        return;
    }
    struct Case { const char *name; uint32_t frame; const std::vector<float> *run; };
    for (const Case &k : {Case{"mid-note", kMidNote, &mid}, Case{"between-notes", kBetweenNotes, &between}}) {
        const bool same = std::equal(reference.begin(), reference.begin() + size_t(k.frame) * 2, k.run->begin());
        check(same, std::string("INFRA: ") + k.name + " run differs from the reference before its panic frame");
        const size_t real = after_clicks(*k.run, k.frame), base = after_clicks(reference, k.frame);
        std::printf("OB-C-ROW4-SCENE07 phase=%s panic_frame=%u post_panic_ms=%g click_events=%zu "
                    "reference_click_events=%zu\n", k.name, k.frame, kPostPanicMs, real, base);
        check(real <= base, std::string("PRODUCT_A10_SCENE07: ") + k.name +
                                " panic added clicks in the 500 ms window");
    }
}
} // namespace

int main() {
    detector_witness();
    scene07();
    if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    std::puts("ob_c_scene07_click_tests: ok");
    return 0;
}
