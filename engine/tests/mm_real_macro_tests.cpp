// SPDX-License-Identifier: GPL-3.0-only
// S-2 (#946): MM acceptance rows on the real engine, device-free (MM.md §3.2, I5; MM2 follow-up).
// Loads Studio-shaped mapped patches (tests/fixtures/mm/) through load_runtime_patch and renders offline
// with app_engine_render_live. Macro page 1 (hidden, ui.mappingNodes) out1 modulates Macro page 2 knob1
// (mapped target); page 2 out1 feeds the output, so the target's effective value is the rendered sample.
#include "../control/app_engine.h"
#include "../../host/document/runtime_patch.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {
using Owner = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;
constexpr uint32_t kBlock = 128, kRate = 48000;
int failures = 0;
void check(bool ok, const std::string &what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
}
std::string read(const char *name) {
    std::ifstream f(std::string(WS_MM_FIXTURES) + "/" + name, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
wirescape::engine2::Config config() {
    wirescape::engine2::Config c{};
    c.sample_rate = kRate;
    c.max_block = kBlock;
    c.max_channels = 16;
    c.event_budget = 2048;
    return c;
}
struct Rig {
    Owner catalogue{nullptr, app_engine_destroy}, graph{nullptr, app_engine_destroy};
    std::string error;
    bool finite = true;
    float last = 0.f;
    bool load(const char *fixture) {
        const auto c = config();
        catalogue.reset(app_engine_create(&c));
        if (!catalogue) return false;
        graph.reset(wirescape::document::load_runtime_patch(read(fixture), catalogue.get(), c, error));
        return bool(graph);
    }
    bool knob(float v) { // Macro page 1 knob1 move, Immediate like a live setParam
        auto &native = app_engine_native(graph.get());
        const ws2_descriptor *d = native.descriptor(1);
        for (uint32_t i = 0; d && i < d->param_count; ++i)
            if (std::strcmp(d->params[i].id, "knob1") == 0) {
                ws2_event e{};
                e.struct_size = sizeof(e);
                e.type = WS2_PARAM;
                e.index = i;
                e.value = v;
                return native.enqueue(0, 1, WS2_DIRECT_PORT, e, 0, wirescape::engine2::Timing::Immediate) == WS2_OK;
            }
        return false;
    }
    bool render(uint32_t blocks) { // last sample of the last block lands in `last`
        std::vector<float> l(kBlock), r(kBlock);
        float *rows[]{l.data(), r.data()};
        for (uint32_t b = 0; b < blocks; ++b) {
            if (app_engine_render_live(graph.get(), rows, 2, kBlock, 1000000000ull + (frame += kBlock) * 1000ull) != WS2_OK)
                return false;
            for (uint32_t i = 0; i < kBlock; ++i) finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            last = l[kBlock - 1];
        }
        return true;
    }
    uint64_t frame = 0;
};
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

// Rows 1 and 3: knob 0 -> min end, knob 1 -> max end; patch loads with mapping nodes, output finite.
void range(const char *fixture, float at_min, float at_max) {
    Rig rig;
    if (!rig.load(fixture)) { check(false, std::string(fixture) + " load: " + rig.error); return; }
    check(read(fixture).find("\"mappingNodes\"") != std::string::npos, "fixture carries ui.mappingNodes");
    check(app_engine_native(rig.graph.get()).descriptor(1) != nullptr, "mapping node 1 present in engine");
    check(rig.knob(0.f) && rig.render(200), "knob 0 render");
    const float lo = rig.last;
    check(rig.knob(1.f) && rig.render(200), "knob 1 render");
    const float hi = rig.last;
    std::printf("MM-REAL-MACRO %s knob0=%.6f knob1=%.6f expected=%.3f..%.3f\n", fixture, lo, hi, at_min, at_max);
    check(rig.finite, std::string(fixture) + ": nonfinite output");
    check(near(lo, at_min), std::string(fixture) + ": min end " + std::to_string(lo) + " != " + std::to_string(at_min));
    check(near(hi, at_max), std::string(fixture) + ": max end " + std::to_string(hi) + " != " + std::to_string(at_max));
}

// Row 4: 65 nodes refused by the native loader with its error (64 cap, I5), not truncated.
void cap() {
    Rig rig;
    const bool ok = rig.load("mapped-65-nodes.json");
    check(!ok, "65-node patch must be refused");
    check(rig.error == "Invalid graph size/types", "65-node error text: '" + rig.error + "'");
}
} // namespace

int main() {
    range("mapped-positive.json", 0.2f, 0.8f); // MM §3.2 min/max ends
    range("mapped-inverted.json", 0.8f, 0.2f); // negative amount inverts the range
    cap();
    if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    std::puts("mm_real_macro_tests: ok");
    return 0;
}
