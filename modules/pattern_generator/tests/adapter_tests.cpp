// SPDX-License-Identifier: GPL-3.0-only
// essentials.pattern_generator adapter tests, through the ABI and the real engine: the descriptor; a generator cabled
// into a real Sequencer's Pattern In plays its groove; a style change mid-play is heard in the next bar (row edits);
// the per-lane swing arrives (wire op kSwing); evolve on bar lines shows in the readouts; state round trip; no
// allocation while rendering.
#include "../../../tests/native/abi2/allocation_watch.h"
#include "engine2.h"
#include "../dsp.h"
#include "../../sequencer/dsp.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "pattern generator adapter test line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

namespace {
using Gen = wsmod::PatternGenerator;
using Seq = wsmod::Sequencer;
using namespace wirescape::engine2;
constexpr double kSixteenth = 6000;  // 120 BPM at 48 kHz
constexpr double kBar = 16 * kSixteenth;
constexpr uint32_t kBlock = 256;

uint32_t style_index(const char *id) {
    for (uint32_t i = 0; i < pgk::kStyleCount; ++i) if (!std::strcmp(pgk::kStyles[i].id, id)) return i;
    CHECK(!"unknown style");
    return 0;
}

void descriptor() {
    const auto *d = ws::Module<Gen>::descriptor();
    CHECK(std::string(d->id) == "essentials.pattern_generator" && std::string(d->name) == "Pattern Generator");
    CHECK(d->version == 1 && d->input_count == 2 && d->output_count == 1 && d->param_count == Gen::kParams);
    CHECK(d->outputs[0].kind == WS2_EVENT && d->outputs[0].hint == WS2_EV_MESSAGE);
    const char *ids[] = {"style", "variant", "density", "mutate", "seed", "evolve", "every", "fills", "shuffle", "key",
                         "scale", "octave", "lane4", "length", "send"};
    for (uint32_t i = 0; i < Gen::kParams; ++i) CHECK(std::string(d->params[i].id) == ids[i]);
    CHECK(d->readout_count == 8);
}

struct Rig {
    std::unique_ptr<Engine> e;
    std::vector<float> gates[4];  // Sequencer T1..T4 gate, channel 0
    uint64_t frame = 0, allocations = 0;
    explicit Rig(bool connect = true) {
        Config c;
        c.max_block = kBlock;
        e = std::make_unique<Engine>(c);
        CHECK(e->add_node(1, ws::Module<Gen>::descriptor()));
        CHECK(e->add_node(2, ws::Module<Seq>::descriptor()));
        if (connect) CHECK(e->connect(1, Gen::oPattern, 2, Seq::iPattern));
        CHECK(e->output(2, 1, 0));
        CHECK(e->register_producer() == 0);
        CHECK(e->set_telemetry_taps({{Tap::Readout, 1, 0}, {Tap::Readout, 2, 4}, {Tap::Readout, 1, 7}}));
        CHECK(e->prepare());
        CHECK(e->transport(120, true, 0.0) == WS2_OK);
    }
    void run(double frames) {
        float l[kBlock], r[kBlock];
        float *outs[2] = {l, r};
        for (uint64_t end = frame + uint64_t(frames); frame < end;) {
            const uint32_t n = uint32_t(std::min<uint64_t>(kBlock, end - frame));
            {
                allocation_watch::Scope watch;
                CHECK(e->render(outs, 2, n) == WS2_OK);
                allocations += watch.allocations();
            }
            for (uint32_t t = 0; t < 4; ++t)
                for (uint32_t i = 0; i < n; ++i) gates[t].push_back(e->output_sample(2, t * 5 + 1, 0, i));
            frame += n;
        }
    }
    std::vector<double> rises(uint32_t track, double from, double to) const {
        std::vector<double> v;
        const auto &g = gates[track];
        for (size_t i = size_t(from); i < std::min<size_t>(g.size(), size_t(to)); ++i)
            if (g[i] > .5f && (i == 0 || g[i - 1] <= .5f)) v.push_back(double(i) - from);
        return v;
    }
    // Live parameter change (PARAM ingress, plain value), as Studio does while playing.
    bool set(uint32_t index, float plain) {
        if (frame == 0) return e->set_parameter(1, index, plain);
        ws2_event p{};
        p.struct_size = sizeof(p);
        p.type = WS2_PARAM;
        p.channel = -1;
        p.index = index;
        p.value = plain;
        return e->enqueue(0, 1, WS2_DIRECT_PORT, p, 0, Timing::Immediate) == WS2_OK;
    }
    float readout(uint32_t k) const {
        float v[3]{};
        uint32_t counts[3]{};
        uint64_t f = 0;
        CHECK(e->read_telemetry(v, counts, 3, f) == 3);
        return v[k];
    }
};
bool at(const std::vector<double> &got, std::vector<double> want, double tol = 2) {
    if (got.size() != want.size()) return false;
    for (size_t i = 0; i < got.size(); ++i) if (std::fabs(got[i] - want[i]) > tol) return false;
    return true;
}
std::vector<double> steps(std::initializer_list<double> s, double swing_delay = 0) {
    std::vector<double> v;
    for (double x : s) v.push_back(x * kSixteenth + (int(x) % 2 ? swing_delay * kSixteenth : 0));
    return v;
}

void drives_a_real_sequencer() {
    Rig r;
    CHECK(r.set(Gen::pFills, 0));
    r.run(2 * kBar);
    // House: four on the floor, clap on 2 and 4 (bar 2, after the first pattern has certainly arrived).
    CHECK(at(r.rises(0, kBar, 2 * kBar), steps({0, 4, 8, 12})));
    CHECK(at(r.rises(1, kBar, 2 * kBar), steps({4, 12})));
    CHECK(r.readout(1) == 1.f);  // the Sequencer says Pattern In plays
    // Dembow mid-play: the snare cell is there in the next bar (row edits, not a whole pattern).
    CHECK(r.set(Gen::pStyle, float(style_index("dembow"))));
    r.run(2 * kBar);
    CHECK(at(r.rises(1, 3 * kBar, 4 * kBar), steps({3, 6, 11, 14})));
    // UK garage: hats swing 64 % arrives with kSwing (step 3 late by 0.28 of a step); the kick stays straight.
    CHECK(r.set(Gen::pStyle, float(style_index("uk_garage"))));
    r.run(2 * kBar);
    // Step 3 has weight 4 (always plays); steps 2 and 5 are ghosts (chance), so look for step 3 by time.
    auto near = [](const std::vector<double> &v, double t) {
        for (double x : v) if (std::fabs(x - t) < 3) return true;
        return false;
    };
    const auto hats = r.rises(2, 5 * kBar, 6 * kBar);
    CHECK(near(hats, (3 + .28) * kSixteenth) && !near(hats, 3 * kSixteenth));
    CHECK(at(r.rises(0, 5 * kBar, 6 * kBar), steps({0, 10})));
    // Shuffle 0: straight again.
    CHECK(r.set(Gen::pShuffle, 0));
    r.run(kBar);
    CHECK(near(r.rises(2, 6 * kBar, 7 * kBar), 3 * kSixteenth));
    CHECK(r.allocations == 0);
}

void unconnected_sends_nothing() {
    Rig r(false);
    r.run(kBar);
    CHECK(r.rises(0, 0, kBar).empty() && r.readout(1) == 0.f);
}

void evolve_on_bar_lines_and_readouts() {
    Rig r;
    CHECK(r.set(Gen::pEvolve, 100));
    CHECK(r.set(Gen::pEvery, 0));  // every bar
    r.run(3.5 * kBar);
    const uint32_t head = uint32_t(r.readout(0));
    CHECK((head >> 13) == 3);                     // three bar lines crossed (1, 2, 3)
    CHECK(((head >> 4) & 63) + 1 == 16);          // every house lane is 16 long
    const uint32_t play = uint32_t(r.readout(2));
    CHECK(play != 0xffffffu && (play & 63) < 16);  // playing: lane 1's step
}

void state_round_trip() {
    Rig a;
    CHECK(a.set(Gen::pEvolve, 50));
    a.set(Gen::pEvery, 0);
    a.run(2.5 * kBar);
    const auto bytes = a.e->save_state(1);
    CHECK(!bytes.empty());
    Rig b;
    b.set(Gen::pEvolve, 50);
    b.set(Gen::pEvery, 0);
    CHECK(b.e->load_state(1, bytes) == WS2_OK);
    b.run(kBar);
    CHECK((uint32_t(b.readout(0)) >> 13) >= 2);  // generation carried over
    CHECK(!b.rises(0, 0, kBar).empty());
    CHECK(b.e->load_state(1, {1, 2, 3}) != WS2_OK);
    std::vector<uint8_t> wrong = bytes;
    wrong[0] = 9;  // unknown version
    CHECK(b.e->load_state(1, wrong) != WS2_OK);
}
}  // namespace

int main() {
    descriptor();
    drives_a_real_sequencer();
    unconnected_sends_nothing();
    evolve_on_bar_lines_and_readouts();
    state_round_trip();
    std::puts("pattern generator adapter tests passed");
    return 0;
}
