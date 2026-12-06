// SPDX-License-Identifier: GPL-3.0-only
// Logic tests (LOGIC-2, proposal 0039 section 8.1). Descriptor checks from LOGIC-0 stay; the DSP
// is checked on core.h directly and through the descriptor, at 1, 2, 8 and 16 channels.
// Logic is not time-based, so the sample-rate loop shows the same result at each rate.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "core.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>

static_assert(WS2_MAX_CHANNELS >= 16, "the channel rows run up to 16");

namespace {
using Mod = logic::Logic;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 4, PARAMS = 1, kMaxCh = WS2_MAX_CHANNELS;
constexpr uint32_t kChannelCounts[] = {1u, 2u, 8u, 16u};
constexpr double kRates[] = {22050., 44100., 48000., 96000.};
constexpr float kThresholds[] = {0.1f, 0.25f, 0.5f, 0.75f, 0.9f};

struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"a", WS2_GATE, WS2_POLY, 0.f},
    {"b", WS2_GATE, WS2_POLY, 0.f}};
constexpr PortExpect kOut[OUT] = {
    {"and", WS2_GATE, WS2_POLY, 0.f},
    {"or", WS2_GATE, WS2_POLY, 0.f},
    {"xor", WS2_GATE, WS2_POLY, 0.f},
    {"not_a", WS2_GATE, WS2_POLY, 0.f}};
constexpr ParamExpect kParams[1] = {
    {"threshold", 0.1f, 0.9f, 0.5f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

// The rule from 0039 section 8.1, written out for the test side: finite and at or above the threshold.
bool high(float x, float t) { return std::isfinite(x) && x >= t; }
float gate(bool v) { return v ? 1.f : 0.f; }

struct Expect { float and_, or_, xor_, not_a; };
Expect expect(float a, float b, float t) {
    const bool ha = high(a, t), hb = high(b, t);
    return {gate(ha && hb), gate(ha || hb), gate(ha != hb), gate(!ha)};
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.logic") == 0);
    REQUIRE(std::strcmp(d->name, "Logic") == 0);
    REQUIRE(d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS);
    for (uint32_t i = 0; i < IN; ++i) {
        REQUIRE(std::strcmp(d->inputs[i].id, kIn[i].id) == 0);
        REQUIRE(d->inputs[i].hint == kIn[i].hint && d->inputs[i].poly == kIn[i].poly);
        REQUIRE(d->inputs[i].unpatched_value == kIn[i].unpatched);
    }
    for (uint32_t i = 0; i < OUT; ++i) {
        REQUIRE(std::strcmp(d->outputs[i].id, kOut[i].id) == 0);
        REQUIRE(d->outputs[i].hint == kOut[i].hint && d->outputs[i].poly == kOut[i].poly);
        REQUIRE(d->outputs[i].unpatched_value == kOut[i].unpatched);
    }
    for (uint32_t i = 0; i < PARAMS; ++i) {
        const auto &p = d->params[i];
        REQUIRE(std::strcmp(p.id, kParams[i].id) == 0);
        REQUIRE(p.minimum == kParams[i].minimum && p.maximum == kParams[i].maximum && p.initial == kParams[i].initial);
        REQUIRE(p.taper == kParams[i].taper && p.step == kParams[i].step && p.flags == kParams[i].flags);
    }
}

// Core: the truth table, threshold edges, non-finite rules.

void test_core_truth_table() {
    for (float t : kThresholds)
        for (int ha = 0; ha < 2; ++ha)
            for (int hb = 0; hb < 2; ++hb) {
                const float a = ha ? 1.f : 0.f, b = hb ? 1.f : 0.f;
                const logic::Gates g = logic::combine(a, b, t);
                REQUIRE(g.and_ == gate(ha && hb));
                REQUIRE(g.or_ == gate(ha || hb));
                REQUIRE(g.xor_ == gate(ha != hb));
                REQUIRE(g.not_a == gate(!ha));
            }
}

void test_core_threshold_edges() {
    for (float t : kThresholds) {
        const float below = std::nextafter(t, 0.f), above = std::nextafter(t, 1.f);
        // a exactly at the threshold is high; just below it is low; just above it is high.
        REQUIRE(logic::combine(t, 1.f, t).and_ == 1.f);
        REQUIRE(logic::combine(t, 0.f, t).not_a == 0.f);
        REQUIRE(logic::combine(below, 1.f, t).and_ == 0.f);
        REQUIRE(logic::combine(below, 1.f, t).not_a == 1.f);
        REQUIRE(logic::combine(above, 1.f, t).and_ == 1.f);
        // b exactly at the threshold is high; just below it is low.
        REQUIRE(logic::combine(0.f, t, t).or_ == 1.f);
        REQUIRE(logic::combine(0.f, below, t).or_ == 0.f);
        REQUIRE(logic::combine(1.f, below, t).xor_ == 1.f);
        REQUIRE(logic::combine(1.f, t, t).xor_ == 0.f);
    }
}

void test_core_non_finite() {
    const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                         -std::numeric_limits<float>::infinity()};
    for (float t : kThresholds)
        for (float x : bad) {
            // A non-finite input reads as 0: low, so NOT is high.
            const logic::Gates ga = logic::combine(x, 1.f, t), zero_a = logic::combine(0.f, 1.f, t);
            REQUIRE(ga.and_ == zero_a.and_ && ga.or_ == zero_a.or_ && ga.xor_ == zero_a.xor_ && ga.not_a == zero_a.not_a);
            REQUIRE(ga.and_ == 0.f && ga.or_ == 1.f && ga.xor_ == 1.f && ga.not_a == 1.f);
            const logic::Gates gb = logic::combine(1.f, x, t);
            REQUIRE(gb.and_ == 0.f && gb.or_ == 1.f && gb.xor_ == 1.f && gb.not_a == 0.f);
        }
    // A non-finite threshold reads as the default 0.5.
    for (float x : {0.f, 0.4f, 0.5f, 0.6f, 1.f}) {
        const logic::Gates d = logic::combine(x, x, 0.5f), n = logic::combine(x, x, std::numeric_limits<float>::quiet_NaN());
        REQUIRE(d.and_ == n.and_ && d.or_ == n.or_ && d.xor_ == n.xor_ && d.not_a == n.not_a);
    }
}

// Through the descriptor.

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    struct Data {
        float input[IN][kMaxCh][kFrames]{};
        float output[OUT][kMaxCh][kFrames]{};
        float threshold[kMaxCh][kFrames]{};
    };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    float *input_rows[IN][kMaxCh]{};
    float *output_rows[OUT][kMaxCh]{};
    float *threshold_rows[kMaxCh]{};
    ws2_signal inputs[IN]{};
    ws2_signal_out outputs[OUT]{};
    ws2_signal params[PARAMS]{};
    ws2_process ctx{};
    uint32_t channels;

    Rig(uint32_t ch, double rate) : channels(ch) {
        const ws2_config cfg{sizeof(cfg), rate, kFrames, kMaxCh, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            for (uint32_t c = 0; c < kMaxCh; ++c) input_rows[p][c] = data->input[p][c];
            inputs[p] = {sizeof(ws2_signal), input_rows[p], channels, WS2_CONNECTED};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            for (uint32_t c = 0; c < kMaxCh; ++c) {
                output_rows[p][c] = data->output[p][c];
                for (uint32_t i = 0; i < kFrames; ++i) data->output[p][c][i] = 7.f; // proves the module writes
            }
            outputs[p] = {sizeof(ws2_signal_out), output_rows[p], 1, 0, kMaxCh};
        }
        for (uint32_t c = 0; c < kMaxCh; ++c) {
            threshold_rows[c] = data->threshold[c];
            for (uint32_t i = 0; i < kFrames; ++i) data->threshold[c][i] = kParams[0].initial;
        }
        params[0] = {sizeof(ws2_signal), threshold_rows, channels, WS2_CONNECTED};
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = rate;
        ctx.channels = channels;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { descriptor->destroy(state); }

    void set_inputs(uint32_t c, uint32_t i, float a, float b) { data->input[0][c][i] = a; data->input[1][c][i] = b; }
    void set_threshold_all(float t) {
        for (uint32_t c = 0; c < kMaxCh; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) data->threshold[c][i] = t;
    }
    float out(uint32_t k, uint32_t c, uint32_t i) const { return data->output[k][c][i]; }
    void check(uint32_t c, uint32_t i, const Expect &e) const {
        REQUIRE(out(0, c, i) == e.and_);
        REQUIRE(out(1, c, i) == e.or_);
        REQUIRE(out(2, c, i) == e.xor_);
        REQUIRE(out(3, c, i) == e.not_a);
    }
    void run(uint32_t frames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = descriptor->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        ctx.frame_position += frames;
    }
};

// Inputs that cover all four (a, b) combinations on every channel, offset per channel.
void fill_truth_table(Rig &r, uint32_t ch) {
    for (uint32_t c = 0; c < ch; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) {
            const uint32_t idx = (i + c) & 3u;
            r.set_inputs(c, i, (idx & 1u) ? 1.f : 0.f, (idx & 2u) ? 1.f : 0.f);
        }
}

void test_truth_table_through_descriptor() {
    for (double rate : kRates)
        for (uint32_t ch : kChannelCounts) {
            Rig r(ch, rate);
            r.set_threshold_all(0.5f);
            fill_truth_table(r, ch);
            r.run(kFrames);
            for (uint32_t k = 0; k < OUT; ++k) REQUIRE(r.outputs[k].channels == ch);
            for (uint32_t c = 0; c < ch; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) {
                    const uint32_t idx = (i + c) & 3u;
                    const bool ha = (idx & 1u) != 0, hb = (idx & 2u) != 0;
                    r.check(c, i, Expect{gate(ha && hb), gate(ha || hb), gate(ha != hb), gate(!ha)});
                }
        }
}

void test_threshold_edges_through_descriptor() {
    for (uint32_t ch : kChannelCounts)
        for (float t : kThresholds) {
            Rig r(ch, 48000.);
            r.set_threshold_all(t);
            const float below = std::nextafter(t, 0.f), above = std::nextafter(t, 1.f);
            const float levels[6] = {t, below, above, 0.f, 1.f, t};
            for (uint32_t c = 0; c < ch; ++c)
                for (uint32_t i = 0; i < kFrames; ++i)
                    r.set_inputs(c, i, levels[i % 6], levels[(i + c + 1) % 6]);
            r.run(kFrames);
            for (uint32_t c = 0; c < ch; ++c)
                for (uint32_t i = 0; i < kFrames; ++i)
                    r.check(c, i, expect(levels[i % 6], levels[(i + c + 1) % 6], t));
        }
}

void test_threshold_is_per_sample() {
    // The same 0.5 input is high under a 0.1 threshold and low under 0.9, sample by sample.
    for (uint32_t ch : kChannelCounts) {
        Rig r(ch, 48000.);
        for (uint32_t c = 0; c < ch; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) {
                r.set_inputs(c, i, 0.5f, 0.5f);
                r.data->threshold[c][i] = (i & 1u) ? 0.9f : 0.1f;
            }
        r.run(kFrames);
        for (uint32_t c = 0; c < ch; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) {
                const float t = (i & 1u) ? 0.9f : 0.1f;
                r.check(c, i, expect(0.5f, 0.5f, t));
            }
    }
}

void test_non_finite_through_descriptor() {
    const float bad[4] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                          -std::numeric_limits<float>::infinity(), 1.f};
    for (uint32_t ch : kChannelCounts) {
        Rig r(ch, 48000.);
        r.set_threshold_all(0.5f);
        for (uint32_t c = 0; c < ch; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) r.set_inputs(c, i, bad[i % 4], bad[(i + 1) % 4]);
        r.run(kFrames);
        for (uint32_t c = 0; c < ch; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) {
                r.check(c, i, expect(bad[i % 4], bad[(i + 1) % 4], 0.5f));
            }
    }
}

void test_unpatched_inputs() {
    // Unpatched inputs read as 0 (the descriptor's unpatched value): low, so NOT is high.
    for (uint32_t ch : kChannelCounts) {
        Rig r(ch, 48000.);
        r.set_threshold_all(0.5f);
        r.inputs[0] = {sizeof(ws2_signal), r.input_rows[0], 0, 0};
        r.inputs[1] = {sizeof(ws2_signal), r.input_rows[1], 0, 0};
        r.run(kFrames);
        for (uint32_t c = 0; c < ch; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) r.check(c, i, Expect{0.f, 0.f, 0.f, 1.f});
    }
}

void test_reset_matches_fresh() {
    for (uint32_t ch : kChannelCounts) {
        Rig r(ch, 44100.);
        r.set_threshold_all(0.5f);
        fill_truth_table(r, ch);
        r.run(kFrames);
        const auto first = std::make_unique<Rig::Data>(*r.data);
        r.descriptor->reset(r.state);
        for (uint32_t c = 0; c < kMaxCh; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) r.data->output[0][c][i] = 7.f;
        r.run(kFrames);
        REQUIRE(std::memcmp(first->output, r.data->output, sizeof(first->output)) == 0);
    }
}

void test_state_is_version_word() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(d->save_state && d->load_state);
    Rig r(1, 48000.);
    Bytes bytes;
    ws2_writer w{sizeof(w), &bytes, sink};
    REQUIRE(d->save_state(r.state, &w) == WS2_OK);
    REQUIRE(bytes.size() == 4 && bytes.items[0] == 1 && bytes.items[1] == 0 && bytes.items[2] == 0 && bytes.items[3] == 0);
    Source src{&bytes, 0};
    ws2_reader rd{sizeof(rd), &src, source, uint32_t(bytes.size())};
    REQUIRE(d->load_state(r.state, &rd) == WS2_OK);

    Bytes future;
    for (uint8_t v : {2, 0, 0, 0}) future.push_back(v);
    Source fsrc{&future, 0};
    ws2_reader frd{sizeof(frd), &fsrc, source, uint32_t(future.size())};
    REQUIRE(d->load_state(r.state, &frd) == WS2_UNSUPPORTED);

    Bytes empty;
    Source esrc{&empty, 0};
    ws2_reader erd{sizeof(erd), &esrc, source, 0u};
    REQUIRE(d->load_state(r.state, &erd) == WS2_INVALID);
}
} // namespace

int main() {
    test_descriptor();
    test_core_truth_table();
    test_core_threshold_edges();
    test_core_non_finite();
    test_truth_table_through_descriptor();
    test_threshold_edges_through_descriptor();
    test_threshold_is_per_sample();
    test_non_finite_through_descriptor();
    test_unpatched_inputs();
    test_reset_matches_fresh();
    test_state_is_version_word();
    std::puts("Logic: descriptor, truth table, threshold edges, non-finite, reset, state and no-allocation checks PASS");
}
