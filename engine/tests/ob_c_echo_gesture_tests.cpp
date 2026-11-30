// SPDX-License-Identifier: GPL-3.0-only
// OB-c row 5 (#980): Echo knob gestures vs a no-gesture reference, device-free.
// Ports tests/native/abi2/ob_c_a10_click_tests.py::test_echo_actual_studio_cadence_sweeps_vs_no_gesture
// (facts/tests/ob_c_oracles.md row 5) with the Echo document of ob_c_a10_audio_runner.cpp. The
// recorded Studio cadence is the committed trace testdata/ob_c_echo_studio_trace.csv (override with
// WIRESCAPE_OB_C_STUDIO_TRACE_CSV). Per gesture: a reference with no events and a sweep with every
// event enqueued as a parameter event at frame 96000 + round(t_ms * 48). Before frame 96000 the sweep
// must equal the reference sample for sample; over the gesture span the sweep's click_events must be
// <= the reference's. The detector is the row-4 port of bench/offline/metrics.py:38-89, thresholds
// unchanged. Mode and division rows are printed, never asserted.
#include "../control/app_engine.h"
#include "../../host/document/runtime_patch.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifndef WS_ECHO_TRACE_CSV
#error "WS_ECHO_TRACE_CSV must name engine/tests/testdata/ob_c_echo_studio_trace.csv"
#endif

namespace {
using Owner = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;
constexpr uint32_t kBlock = 128;
constexpr uint32_t kRate = 48000;
constexpr uint32_t kGestureStart = 96000;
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
// ob_c_a10_click_tests.py:65-74: `duration_ms` after `start`, with the 50 ms guard around it.
std::vector<Click> after_clicks(const std::vector<float> &stereo, uint32_t start, double duration_ms) {
    const uint32_t guard = uint32_t(.05 * kRate);
    const uint32_t end = start + uint32_t(std::llround(duration_ms * kRate / 1000));
    check(start >= guard && size_t(end) + guard <= stereo.size() / 2, "click window inside capture");
    if (!(start >= guard && size_t(end) + guard <= stereo.size() / 2)) return {};
    const auto events = click_events(stereo.data() + size_t(start - guard) * 2, end + guard - (start - guard));
    const double lo = double(guard) / kRate, hi = double(guard) / kRate + duration_ms / 1000;
    std::vector<Click> out;
    for (const auto &e : events) if (lo <= e.time_s && e.time_s < hi) out.push_back(e);
    return out;
}

// ---- detector self-checks (same as row 4) ------------------------------------------------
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

// ---- trace ----------------------------------------------------------------------------------
struct Event { double t_ms; float value; };
struct Gesture { std::string knob; int nominal_ms = 0; double end_ms = 0; std::vector<Event> events; };
struct Trace { std::vector<Gesture> gestures; std::vector<std::string> record_only; };

std::vector<std::string> split(const std::string &line) {
    std::vector<std::string> out;
    std::string cell;
    std::stringstream ss(line);
    while (std::getline(ss, cell, ',')) out.push_back(cell);
    if (!line.empty() && line.back() == ',') out.emplace_back();
    return out;
}
bool parse_trace(const std::string &path, Trace &trace) {
    std::ifstream f(path);
    if (!f) { std::fprintf(stderr, "INFRA: cannot open trace %s\n", path.c_str()); return false; }
    std::string line;
    bool header = false;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const auto c = split(line);
        if (!header) {
            if (line != "kind,knob,nominal_ms,t_ms,param,value") { std::fprintf(stderr, "INFRA: bad trace header\n"); return false; }
            header = true;
            continue;
        }
        if (c.size() != 6) { std::fprintf(stderr, "INFRA: bad trace row: %s\n", line.c_str()); return false; }
        char *e1 = nullptr, *e2 = nullptr;
        const double t = std::strtod(c[3].c_str(), &e1);
        if (c[0] == "gesture") {
            Gesture g;
            g.knob = c[1];
            g.nominal_ms = std::atoi(c[2].c_str());
            if (t != 0) { std::fprintf(stderr, "INFRA: gesture start must be 0\n"); return false; }
            trace.gestures.push_back(g);
        } else if (c[0] == "event" || c[0] == "end") {
            if (trace.gestures.empty() || trace.gestures.back().knob != c[1] || e1 == c[3].c_str() || !std::isfinite(t)) {
                std::fprintf(stderr, "INFRA: bad trace row: %s\n", line.c_str());
                return false;
            }
            auto &g = trace.gestures.back();
            if (c[0] == "end") g.end_ms = t;
            else {
                const double v = std::strtod(c[5].c_str(), &e2);
                if (e2 == c[5].c_str() || !std::isfinite(v) || c[4] != g.knob) {
                    std::fprintf(stderr, "INFRA: bad trace event: %s\n", line.c_str());
                    return false;
                }
                if (!g.events.empty() && t < g.events.back().t_ms) { std::fprintf(stderr, "INFRA: events out of order\n"); return false; }
                g.events.push_back({t, float(v)});
            }
        } else if (c[0] == "switch") {
            trace.record_only.push_back(c[1] + "=" + c[5]);
        } else {
            std::fprintf(stderr, "INFRA: unknown trace row kind: %s\n", line.c_str());
            return false;
        }
    }
    if (trace.gestures.size() != 8) { std::fprintf(stderr, "INFRA: trace needs 8 gestures, has %zu\n", trace.gestures.size()); return false; }
    for (const auto &g : trace.gestures) {
        const bool knob = g.knob == "time" || g.knob == "feedback" || g.knob == "tone" || g.knob == "mix";
        if (!knob || (g.nominal_ms != 100 && g.nominal_ms != 1000) || g.events.size() < 3 ||
            !(g.end_ms > 0) || g.events.back().t_ms > g.end_ms) {
            std::fprintf(stderr, "INFRA: invalid gesture %s/%d\n", g.knob.c_str(), g.nominal_ms);
            return false;
        }
    }
    return true;
}

// ---- renders --------------------------------------------------------------------------------
const char *kEchoDocument = R"({"format":"wirescape.native.patch","version":2,
  "settings":{"sample_rate":48000,"max_block_frames":128,"max_channels":16,
              "feedback_block":32,"seed":42},
  "modules":[
    {"id":1,"module":"essentials.vco","version":2,"parameters":{"frequency":220}},
    {"id":6,"module":"fx.delay","version":1,
     "parameters":{"time":0.375,"division":4,"feedback":0.4,"tone":-0.2,
                   "mode":1,"mix":0.3}},
    {"id":8,"module":"essentials.output","version":2,"parameters":{}},
    {"id":9,"module":"essentials.output","version":2,"parameters":{}}],
  "connections":[
    {"kind":"signal","from":{"module":1,"port":"audio"},"to":{"module":6,"port":"left"}},
    {"kind":"signal","from":{"module":6,"port":"left"},"to":{"module":8,"port":"audio"}},
    {"kind":"signal","from":{"module":6,"port":"right"},"to":{"module":9,"port":"audio"}}],
  "outputs":[{"module":8,"port":"audio","bus_channel":0},
             {"module":9,"port":"audio","bus_channel":1}]})";

wirescape::engine2::Config test_config() {
    wirescape::engine2::Config c{};
    c.sample_rate = kRate;
    c.max_block = kBlock;
    c.max_channels = 32;
    c.event_budget = 2048;
    return c;
}
bool render(AppEngine *catalogue, const Gesture *gesture, uint32_t total, std::vector<float> &out) {
    const auto c = test_config();
    std::string error;
    Owner graph(wirescape::document::load_runtime_patch(kEchoDocument, catalogue, c, error), app_engine_destroy);
    if (!graph) { std::fprintf(stderr, "INFRA: patch failed to load: %s\n", error.c_str()); return false; }
    if (gesture) {
        for (const auto &event : gesture->events) {
            ws2_event set{};
            set.struct_size = sizeof(set);
            set.type = WS2_PARAM;
            set.value = event.value;
            const uint64_t frame = kGestureStart + uint64_t(std::llround(event.t_ms * double(kRate) / 1000.));
            if (app_engine_enqueue(graph.get(), 6, set, frame, app_engine_generation(graph.get()),
                                   gesture->knob.c_str()) != WS2_OK) {
                std::fprintf(stderr, "INFRA: could not enqueue %s event\n", gesture->knob.c_str());
                return false;
            }
        }
    }
    out.assign(size_t(total) * 2, 0.f);
    std::array<float, kBlock> left{}, right{};
    float *rows[]{left.data(), right.data()};
    for (uint32_t frame = 0; frame < total; frame += kBlock) {
        if (app_engine_render_channels(graph.get(), rows, 2, kBlock) != WS2_OK) {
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

void echo() {
    const char *override_path = std::getenv("WIRESCAPE_OB_C_STUDIO_TRACE_CSV");
    const std::string path = override_path && *override_path ? override_path : WS_ECHO_TRACE_CSV;
    Trace trace;
    if (!parse_trace(path, trace)) { check(false, "INFRA: Studio trace missing or invalid"); return; }
    const auto c = test_config();
    Owner catalogue(app_engine_create(&c), app_engine_destroy);
    check(bool(catalogue), "INFRA: create module catalogue");
    if (!catalogue) return;
    size_t asserted = 0;
    for (const auto &g : trace.gestures) {
        const uint32_t frames = uint32_t(std::ceil(g.end_ms * kRate / 1000.));
        const uint32_t total = ((kGestureStart + frames + kRate + kBlock - 1) / kBlock) * kBlock;
        std::vector<float> reference, sweep;
        if (!render(catalogue.get(), nullptr, total, reference) || !render(catalogue.get(), &g, total, sweep)) {
            check(false, "INFRA: echo render " + g.knob);
            continue;
        }
        const std::string tag = g.knob + "-" + std::to_string(g.nominal_ms);
        check(std::equal(reference.begin(), reference.begin() + size_t(kGestureStart) * 2, sweep.begin()),
              "INFRA_A10_ECHO: baseline drift before " + tag);
        const size_t real = after_clicks(sweep, kGestureStart, g.end_ms).size();
        const size_t base = after_clicks(reference, kGestureStart, g.end_ms).size();
        std::printf("OB-C-A10-ECHO-CLICK-FACT {\"click_events\": %zu, \"detector\": \"unchanged "
                    "bench/offline/metrics.py:38-89\", \"duration_ms\": %d, \"knob\": \"%s\", "
                    "\"observed_span_ms\": %g, \"actual_studio_setparam_events\": %zu, "
                    "\"reference_click_events\": %zu}\n",
                    real, g.nominal_ms, g.knob.c_str(), g.end_ms, g.events.size(), base);
        check(real <= base, "PRODUCT_A10_ECHO: " + tag + " gesture added click_events");
        ++asserted;
    }
    check(asserted == 8, "all 8 gestures asserted");
    std::printf("OB-C-A10-ECHO-RECORD-ONLY");
    for (const auto &r : trace.record_only) std::printf(" %s", r.c_str());
    std::printf("\n");
}
} // namespace

int main() {
    detector_witness();
    echo();
    if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    std::puts("ob_c_echo_gesture_tests: ok");
    return 0;
}
