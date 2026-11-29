// SPDX-License-Identifier: GPL-3.0-only
// OB-c row 1 (#901): panic drone gap, device-free.
// Ports tests/native/abi2/ob_c_a10_capture_tests.py:65 test_panic_drone_gap_and_contiguous_frames
// (facts/tests/ob_c_oracles.md row 1; OB.md r2.8 P1 and r2.8a; ABI2_SPEC.md:69). Builds the
// helper's drone() graph (tests/native/abi2/ob_c_a10_capture.py:37) with load_runtime_patch and
// renders it offline with app_engine_render_live in blocks of 128 at 48 kHz: no sidecar, no device.
// Like the sidecar's loadGraph (host/sidecar/session.cpp:593), each graph starts with
// app_engine_prepare_master_fade_in. Reference: identical-value setParam (module 1, frequency, 220)
// enqueued Immediate as session.cpp:1710-1726 does, before block 7. Run: app_engine_panic before
// block 7, i.e. at a block boundary (b0 = b1 = 7).
// Gated, no looser than the Python test:
//   1. run == reference sample for sample before the panic block;
//   2. gap: every block from ceil((b1*block + 2*block) / block) to the end is nonzero;
//      no two adjacent audible blocks past that are identical; every sample finite;
//   3. reset origin: the run from one contracted origin in [b0*block, b1*block + 2*block]
//      (block steps) equals the reference from its phase-zero origin through the whole tail.
// Check 3 is a strict expected failure P1_STARTUP_MASTER_FADE_VS_UNITY_PANIC (r2.1, A52): it
// passes only while no origin matches AND the float32 startup-fade model explains a candidate
// through its entire tail, exactly as ob_c_a10_capture_tests.py:183-289. An XPASS fails.
#include "../control/app_engine.h"
#include "../../host/document/runtime_patch.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {
using Owner = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;
constexpr uint32_t kBlock = 128;
constexpr uint32_t kRate = 48000;   // ob_c_a10_capture.py:22 RATE
constexpr uint32_t kPanicBlock = 7; // event at block 7
constexpr uint32_t kBlocks = 1125;  // 3 s; Python needs span > 2 s and the mark < span - 1 s
constexpr uint32_t kTotal = kBlocks * kBlock;
constexpr uint32_t kLatency = 2 * kBlock; // the window the task quotes from the Python oracles
int failures = 0;
void check(bool ok, const std::string &what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
}

// ob_c_a10_capture.py:37-49 drone(220), normalised as loadGraph's Session::execution does
// (host/sidecar/session.cpp:854 empty settings, :869 module version from its descriptor).
std::string drone(AppEngine *catalogue) {
    const auto version = [&](const char *id) {
        const ws2_descriptor *d = app_engine_native_descriptor(catalogue, id);
        return d ? std::to_string(d->version) : std::string("null");
    };
    return R"({"format":"wirescape.native.patch","version":2,"settings":{},"modules":[)"
           R"({"id":1,"module":"essentials.vco","version":)" + version("essentials.vco") +
           R"(,"parameters":{"frequency":220}},{"id":2,"module":"essentials.output","version":)" +
           version("essentials.output") + R"(,"parameters":{}}],)"
           R"("connections":[{"kind":"signal","from":{"module":1,"port":"audio"},"to":{"module":2,"port":"audio"}}],)"
           R"("outputs":[{"module":2,"port":"audio","bus_channel":0},{"module":2,"port":"audio","bus_channel":1}]})";
}

wirescape::engine2::Config test_config() {
    wirescape::engine2::Config c{};
    c.sample_rate = kRate;
    c.max_block = kBlock;
    c.max_channels = 16; // sidecar bus width (ob_c_a10_capture.py:23 CHANNELS)
    c.event_budget = 2048;
    return c;
}

enum class Event { SetParam, Panic };
// Channel 0 (the Python test's channel()) of the rendered graph.
bool render(AppEngine *catalogue, Event event, bool startup_fade, std::vector<float> &out) {
    const auto c = test_config();
    std::string error;
    Owner graph(wirescape::document::load_runtime_patch(drone(catalogue), catalogue, c, error), app_engine_destroy);
    if (!graph) { std::fprintf(stderr, "INFRA: drone failed to load: %s\n", error.c_str()); return false; }
    if (startup_fade) app_engine_prepare_master_fade_in(graph.get());
    out.assign(kTotal, 0.f);
    std::array<float, kBlock> left{}, right{};
    float *rows[]{left.data(), right.data()};
    for (uint32_t b = 0; b < kBlocks; ++b) {
        if (b == kPanicBlock) {
            if (event == Event::Panic) {
                if (app_engine_panic(graph.get()) != WS2_OK) { std::fprintf(stderr, "INFRA: panic\n"); return false; }
            } else {
                auto &native = app_engine_native(graph.get());
                const ws2_descriptor *d = native.descriptor(1);
                const ws2_param *p = nullptr;
                for (uint32_t i = 0; d && i < d->param_count; ++i)
                    if (std::strcmp(d->params[i].id, "frequency") == 0) p = &d->params[i];
                if (!p) { std::fprintf(stderr, "INFRA: vco has no frequency param\n"); return false; }
                ws2_event e{};
                e.struct_size = sizeof(e);
                e.type = WS2_PARAM;
                e.index = uint32_t(p - d->params);
                e.value = 220.f;
                if (native.enqueue(0, 1, WS2_DIRECT_PORT, e, 0, wirescape::engine2::Timing::Immediate) != WS2_OK) {
                    std::fprintf(stderr, "INFRA: setParam enqueue\n");
                    return false;
                }
            }
        }
        const uint64_t frame = uint64_t(b) * kBlock;
        if (app_engine_render_live(graph.get(), rows, 2, kBlock, 1000000000ull + frame * 1000000000ull / kRate) !=
            WS2_OK) {
            std::fprintf(stderr, "INFRA: render failed\n");
            return false;
        }
        std::copy(left.begin(), left.end(), out.begin() + frame);
    }
    return true;
}

bool nonzero(const float *a, size_t n) { return std::any_of(a, a + n, [](float v) { return v != 0.f; }); }

struct Origins { std::vector<uint32_t> matching, fade; std::string reports; };
// ob_c_a10_capture_tests.py:150-213: contracted origins only, whole tail, no trimming.
Origins search(const std::vector<float> &control, const std::vector<float> &actual, size_t reference_origin,
               uint32_t lo, uint32_t deadline) {
    Origins o;
    const float step = 1.0f / float(std::max(1.0, std::floor(kRate * 0.01)));
    for (uint32_t origin = lo; origin <= deadline; origin += kBlock) {
        const size_t count = actual.size() - origin;
        if (reference_origin + count > control.size()) {
            check(false, "INFRA: reference too short for full post-reset comparison");
            return o;
        }
        long mismatch = -1;
        for (size_t i = 0; i < count && mismatch < 0; ++i)
            if (actual[origin + i] != control[reference_origin + i]) mismatch = long(i);
        long unexplained = -1;
        float gain = 0.f;
        for (size_t i = 0; i < count; ++i) {
            gain = std::min(1.0f, gain + step);
            if (actual[origin + i] * gain != control[reference_origin + i]) { unexplained = long(i); break; }
        }
        char line[256];
        std::snprintf(line, sizeof line, "%s{origin_capture_frame:%u,first_mismatch_index:%ld,"
                      "first_unexplained_fade_index:%ld,required_samples:%zu}",
                      o.reports.empty() ? "" : ",", origin, mismatch, unexplained, count);
        o.reports += line;
        if (mismatch < 0) o.matching.push_back(origin);
        if (unexplained < 0) o.fade.push_back(origin);
    }
    return o;
}
std::string list(const std::vector<uint32_t> &v) {
    std::string s = "[";
    for (size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + std::to_string(v[i]);
    return s + "]";
}

void panic_gap() {
    const auto c = test_config();
    Owner catalogue(app_engine_create(&c), app_engine_destroy);
    check(bool(catalogue), "INFRA: create module catalogue");
    if (!catalogue) return;
    std::vector<float> control, actual;
    if (!render(catalogue.get(), Event::SetParam, true, control) ||
        !render(catalogue.get(), Event::Panic, true, actual)) {
        check(false, "INFRA: drone render");
        return;
    }
    check(nonzero(control.data(), kTotal) && nonzero(actual.data(), kTotal), "INFRA: drone not audible");
    check(std::all_of(control.begin(), control.end(), [](float v) { return std::isfinite(v); }) &&
              std::all_of(actual.begin(), actual.end(), [](float v) { return std::isfinite(v); }),
          "PRODUCT_A10_PANIC: nonfinite drone PCM");
    const uint32_t lo = kPanicBlock * kBlock, hi = (kPanicBlock + 1) * kBlock;
    // Diagnostic (A45): first difference over the whole render, and where it lies.
    long first_diff = -1;
    for (uint32_t i = 0; i < kTotal && first_diff < 0; ++i)
        if (control[i] != actual[i]) first_diff = long(i);
    const char *location = first_diff < 0 ? "identical" : first_diff < long(lo) ? "before"
                         : first_diff >= long(hi) ? "after" : "inside";
    // Check 1: identity before the panic block.
    check(std::equal(control.begin(), control.begin() + lo, actual.begin()),
          "PRODUCT_A10_PANIC: run differs from the reference before the panic block");
    // Check 2: gap (ob_c_a10_capture_tests.py:136-140, 214-216).
    const uint32_t deadline = kPanicBlock * kBlock + kLatency;
    const uint32_t first_required_block = (deadline + kBlock - 1) / kBlock;
    std::vector<uint32_t> silent, repeated;
    for (uint32_t b = first_required_block; b < kBlocks; ++b) {
        if (!nonzero(actual.data() + size_t(b) * kBlock, kBlock)) silent.push_back(b);
        if (b > first_required_block &&
            std::equal(actual.begin() + size_t(b - 1) * kBlock, actual.begin() + size_t(b) * kBlock,
                       actual.begin() + size_t(b) * kBlock))
            repeated.push_back(b);
    }
    check(silent.empty(), "PRODUCT_A10_PANIC: silent block past latency " + list(silent));
    check(repeated.empty(), "PRODUCT_A10_PANIC: repeated audible block " + list(repeated));
    // Check 3: reset origin. The reference's phase-zero origin is one before its first nonzero.
    const size_t first_ref = size_t(std::find_if(control.begin(), control.end(), [](float v) { return v != 0.f; }) -
                                    control.begin());
    if (first_ref == 0 || control[first_ref - 1] != 0.f) {
        check(false, "INFRA: reference has no phase-zero origin");
        return;
    }
    const Origins o = search(control, actual, first_ref - 1, lo, deadline);
    std::printf("OB-C-ROW1-PANIC-GAP block=%u rate=%u panic_block=%u bracket=[%u,%u) latency_frames=%u "
                "first_differing_frame=%ld first_differing_block=%ld first_difference_vs_bracket=%s "
                "first_required_audible_block=%u silent_blocks=%zu repeated_blocks=%zu "
                "reference_origin_frame=%zu matching_origins=%s startup_fade_matching_origins=%s\n",
                kBlock, kRate, kPanicBlock, lo, hi, kLatency, first_diff,
                first_diff < 0 ? -1L : first_diff / long(kBlock), location, first_required_block, silent.size(),
                repeated.size(), first_ref - 1, list(o.matching).c_str(), list(o.fade).c_str());
    // Diagnostic only: the same graphs without the loadGraph startup fade.
    std::vector<float> plain_control, plain_actual;
    if (render(catalogue.get(), Event::SetParam, false, plain_control) &&
        render(catalogue.get(), Event::Panic, false, plain_actual)) {
        const size_t f = size_t(std::find_if(plain_control.begin(), plain_control.end(),
                                             [](float v) { return v != 0.f; }) - plain_control.begin());
        if (f > 0 && f < plain_control.size()) {
            const Origins p = search(plain_control, plain_actual, f - 1, lo, deadline);
            std::printf("OB-C-ROW1-NO-STARTUP-FADE-DIAGNOSTIC matching_origins=%s\n", list(p.matching).c_str());
        }
    }
    if (!o.matching.empty()) {
        check(false, "STRICT_XPASS P1_STARTUP_MASTER_FADE_VS_UNITY_PANIC: remove expected failure");
    } else if (o.fade.empty()) {
        check(false, "PRODUCT_A10_PANIC: no sample-identical block-boundary reset origin; [" + o.reports + "]");
    } else {
        std::printf("OB-C-A10-STRICT-XFAIL P1_STARTUP_MASTER_FADE_VS_UNITY_PANIC [%s]\n", o.reports.c_str());
    }
}
} // namespace

int main() {
    panic_gap();
    if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    std::puts("ob_c_panic_gap_tests: ok");
    return 0;
}
