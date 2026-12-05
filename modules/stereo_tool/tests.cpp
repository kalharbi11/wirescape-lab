// SPDX-License-Identifier: GPL-3.0-only
// MIX-6 (A260, proposal 0038 section 3.6 test rows and section 2 shared rows). The reference below is
// written from the proposal's formulas in double precision; it does not reuse dsp.h.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

namespace {
using Mod = stereo_tool::StereoTool;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 2, PARAMS = 6;
constexpr double kRates[] = {44100.0, 48000.0, 96000.0, 192000.0};
constexpr uint32_t kFrameCounts[] = {1, 2, 7, 64, 255, 256};
constexpr double kTau = 6.283185307179586476925;

struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"left", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_SUM, 0.f, "stereo"}};
constexpr PortExpect kOut[OUT] = {
    {"left", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_POLY, 0.f, "stereo"}};
constexpr ParamExpect kParams[PARAMS] = {
    {"gain", -24.f, 24.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"balance", -1.f, 1.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"width", 0.f, 2.f, 1.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"mono", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE},
    {"invert_left", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE},
    {"invert_right", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.stereo_tool") == 0);
    REQUIRE(std::strcmp(d->name, "Stereo Tool") == 0);
    REQUIRE(d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS);
    for (uint32_t i = 0; i < IN; ++i) {
        REQUIRE(std::strcmp(d->inputs[i].id, kIn[i].id) == 0);
        REQUIRE(d->inputs[i].hint == kIn[i].hint && d->inputs[i].poly == kIn[i].poly);
        REQUIRE(d->inputs[i].unpatched_value == kIn[i].unpatched);
        same_pair(d->inputs[i].stereo_pair, kIn[i].pair);
    }
    for (uint32_t i = 0; i < OUT; ++i) {
        REQUIRE(std::strcmp(d->outputs[i].id, kOut[i].id) == 0);
        REQUIRE(d->outputs[i].hint == kOut[i].hint && d->outputs[i].poly == kOut[i].poly);
        REQUIRE(d->outputs[i].unpatched_value == kOut[i].unpatched);
        same_pair(d->outputs[i].stereo_pair, kOut[i].pair);
    }
    for (uint32_t i = 0; i < PARAMS; ++i) {
        const auto &p = d->params[i];
        REQUIRE(std::strcmp(p.id, kParams[i].id) == 0);
        REQUIRE(p.minimum == kParams[i].minimum && p.maximum == kParams[i].maximum && p.initial == kParams[i].initial);
        REQUIRE(p.taper == kParams[i].taper && p.step == kParams[i].step && p.flags == kParams[i].flags);
    }
}

// Test signals are functions of the absolute frame index, so the reference can recompute them.
double source(uint32_t port, uint64_t n, double rate) {
    const double t = double(n) / rate;
    if (port == 0) return .6 * std::sin(kTau * 440.0 * t) + .1 * std::sin(kTau * 97.0 * t);
    return .45 * std::sin(kTau * 613.0 * t + .7);
}

struct Settings {
    double gain_db = 0, balance = 0, width = 1;
    bool mono = false, invert_left = false, invert_right = false;
};

// Independent reference for section 3.6: gain, balance (L x min(1, 1 - b), R x min(1, 1 + b)),
// width as mid/side, mono as (L + R) / 2 on both, then polarity.
void reference(const Settings &s, double l, double r, double &out_l, double &out_r) {
    const double gain = std::pow(10.0, s.gain_db / 20.0);
    const double bl = std::min(1.0, 1.0 - s.balance), br = std::min(1.0, 1.0 + s.balance);
    double left = l * gain * bl, right = r * gain * br;
    const double mid = (left + right) / 2.0, side = (left - right) / 2.0;
    left = mid + s.width * side;
    right = mid - s.width * side;
    if (s.mono) {
        const double both = (left + right) / 2.0;
        left = both;
        right = both;
    }
    if (s.invert_left) left = -left;
    if (s.invert_right) right = -right;
    out_l = left;
    out_r = right;
}

enum class Feed { Sine, Constant, Raw };

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    double rate;
    struct Data {
        float input[IN][kFrames]{};
        float output[OUT][kFrames]{};
    };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    const float *input_rows[IN]{};
    float *output_rows[OUT]{};
    ws2_signal inputs[IN]{};
    ws2_signal_out outputs[OUT]{};
    float values[PARAMS]{};
    const float *param_rows[PARAMS]{};
    ws2_signal params[PARAMS]{};
    ws2_process ctx{};
    Feed feed_[IN] = {Feed::Sine, Feed::Sine};
    bool patched_[IN] = {true, true};
    uint64_t n = 0; // Absolute index of the next frame.

    explicit Rig(double sample_rate) : rate(sample_rate) {
        const ws2_config cfg{sizeof(cfg), sample_rate, kFrames, 1, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            input_rows[p] = data->input[p];
            inputs[p] = {sizeof(ws2_signal), &input_rows[p], 1, 0};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            output_rows[p] = data->output[p];
            outputs[p] = {sizeof(ws2_signal_out), &output_rows[p], 1, 0, 1};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            values[p] = Mod::params[p].initial;
            param_rows[p] = &values[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = sample_rate;
        ctx.channels = 1;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { descriptor->destroy(state); }

    void patch(uint32_t port, bool on) { patched_[port] = on; }
    void feed(uint32_t port, Feed f, float value = 0.f) {
        feed_[port] = f;
        if (f == Feed::Constant) data->input[port][0] = value;
    }
    float *raw(uint32_t port) { return data->input[port]; }
    void apply(const Settings &s) {
        values[stereo_tool::GAIN] = float(s.gain_db);
        values[stereo_tool::BALANCE] = float(s.balance);
        values[stereo_tool::WIDTH] = float(s.width);
        values[stereo_tool::MONO] = s.mono ? 1.f : 0.f;
        values[stereo_tool::INVERT_LEFT] = s.invert_left ? 1.f : 0.f;
        values[stereo_tool::INVERT_RIGHT] = s.invert_right ? 1.f : 0.f;
    }
    void seek(uint64_t position) { n = position; }
    void settle(double seconds = .5) {
        const uint64_t end = n + uint64_t(seconds * rate);
        while (n < end) run(kFrames);
    }
    void run(uint32_t frames) {
        for (uint32_t p = 0; p < IN; ++p) {
            if (feed_[p] == Feed::Sine)
                for (uint32_t i = 0; i < frames; ++i) data->input[p][i] = float(source(p, n + i, rate));
            uint32_t flags = 0;
            if (patched_[p]) {
                flags = WS2_CONNECTED;
                if (feed_[p] == Feed::Constant) flags |= WS2_CONSTANT;
            }
            inputs[p].channels = patched_[p] ? 1u : 0u;
            inputs[p].flags = flags;
        }
        ctx.frames = frames;
        ctx.frame_position = n;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = descriptor->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        for (auto &o : outputs) REQUIRE(o.channels == 1);
        n += frames;
    }
    float out(uint32_t port, uint32_t i) const { return data->output[port][i]; }
    float in(uint32_t port, uint32_t i) const { return data->input[port][i]; }
};

// Runs one block at the current (settled) state and checks every sample against the reference.
void expect_block(Rig &r, const Settings &s, uint32_t frames) {
    const uint64_t start = r.n;
    r.run(frames);
    for (uint32_t i = 0; i < frames; ++i) {
        double el = 0, er = 0;
        reference(s, source(0, start + i, r.rate), source(1, start + i, r.rate), el, er);
        REQUIRE(std::fabs(double(r.out(0, i)) - el) <= 1e-4 * (1.0 + std::fabs(el)));
        REQUIRE(std::fabs(double(r.out(1, i)) - er) <= 1e-4 * (1.0 + std::fabs(er)));
    }
}

// Section 3.6 row: passthrough at defaults is bit-identical (==), and an unpatched right reads left.
void test_passthrough(double rate) {
    for (uint32_t frames : kFrameCounts) {
        Rig both(rate);
        both.run(frames);
        for (uint32_t i = 0; i < frames; ++i) {
            REQUIRE(both.out(0, i) == both.in(0, i));
            REQUIRE(both.out(1, i) == both.in(1, i));
        }
        both.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) {
            REQUIRE(both.out(0, i) == both.in(0, i));
            REQUIRE(both.out(1, i) == both.in(1, i));
        }
        Rig normalled(rate);
        normalled.patch(1, false);
        normalled.run(frames);
        for (uint32_t i = 0; i < frames; ++i) {
            REQUIRE(normalled.out(0, i) == normalled.in(0, i));
            REQUIRE(normalled.out(1, i) == normalled.in(0, i));
        }
    }
}

// Section 3.6 row: width 0 gives L == R.
void test_width_zero(double rate) {
    Rig r(rate);
    Settings s{3.0, .3, 0.0};
    r.apply(s);
    r.settle();
    r.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(r.out(0, i) == r.out(1, i));
    r.seek(r.n - kFrames); // Re-check the same block against the reference.
    expect_block(r, s, kFrames);
}

// Section 3.6 row: mono equals (L + R) / 2 on both outputs.
void test_mono(double rate) {
    Rig r(rate);
    Settings s{0.0, 0.0, 1.0, true};
    r.apply(s);
    r.settle();
    r.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) {
        REQUIRE(r.out(0, i) == r.out(1, i));
        REQUIRE(std::fabs(double(r.out(0, i)) - (double(r.in(0, i)) + double(r.in(1, i))) / 2.0) <= 1e-6);
    }
}

// Section 3.6 row: an inversion flips the sign exactly; the other channel is untouched.
void test_invert_exact(double rate) {
    for (int side = 0; side < 2; ++side) {
        Rig plain(rate), flipped(rate);
        Settings on{};
        (side == 0 ? on.invert_left : on.invert_right) = true;
        flipped.apply(on);
        plain.settle();
        flipped.settle();
        plain.run(kFrames);
        flipped.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) {
            if (side == 0) {
                REQUIRE(flipped.out(0, i) == -plain.out(0, i));
                REQUIRE(flipped.out(1, i) == plain.out(1, i));
            } else {
                REQUIRE(flipped.out(1, i) == -plain.out(1, i));
                REQUIRE(flipped.out(0, i) == plain.out(0, i));
            }
        }
    }
}

// Section 3.6 row: balance +1 silences L, balance -1 silences R. Other stages stay at defaults.
void test_balance_silences(double rate) {
    Rig left_off(rate);
    left_off.apply(Settings{0.0, 1.0, 1.0});
    left_off.settle();
    left_off.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) {
        REQUIRE(left_off.out(0, i) == 0.f);
        REQUIRE(left_off.out(1, i) == left_off.in(1, i));
    }
    Rig right_off(rate);
    right_off.apply(Settings{0.0, -1.0, 1.0});
    right_off.settle();
    right_off.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) {
        REQUIRE(right_off.out(1, i) == 0.f);
        REQUIRE(right_off.out(0, i) == right_off.in(0, i));
    }
}

// Whole chain against the reference, with three setting sets and a short block after each.
void test_reference_chain(double rate) {
    const Settings sets[] = {
        {6.0, .4, .5, false, false, false},
        {-12.0, -.7, 1.6, true, true, false},
        {24.0, 0.0, 2.0, false, false, true},
        {-24.0, 1.0, 0.0, false, false, false}};
    for (const Settings &s : sets) {
        Rig r(rate);
        r.apply(s);
        r.settle();
        expect_block(r, s, kFrames);
        expect_block(r, s, 7);
    }
}

// Section 2 row: a parameter step is smoothed. A DC input steps from 0 dB to 6 dB; the output
// never jumps by more than the swept change, and its largest step is a small fraction of it.
void test_smoothing(double rate) {
    Rig r(rate);
    r.feed(0, Feed::Constant, 1.f);
    r.feed(1, Feed::Constant, 1.f);
    r.run(kFrames);
    const float before = r.out(0, kFrames - 1);
    REQUIRE(before == 1.f);
    Settings s{6.0};
    r.apply(s);
    std::vector<float> y{before};
    const uint64_t blocks = uint64_t(.5 * rate) / kFrames;
    for (uint64_t b = 0; b < blocks; ++b) {
        r.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) y.push_back(r.out(0, i));
    }
    const double total = std::pow(10.0, 6.0 / 20.0) - 1.0;
    double largest = 0;
    for (size_t k = 1; k < y.size(); ++k) largest = std::max(largest, double(std::fabs(y[k] - y[k - 1])));
    REQUIRE(largest <= total);
    REQUIRE(largest <= .01 * total);
    REQUIRE(std::fabs(double(y.back()) - (1.0 + total)) <= 1e-4);
}

// Section 2 row: non-finite input never gives non-finite output, and state recovers.
void test_nonfinite(double rate) {
    const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                         -std::numeric_limits<float>::infinity(), FLT_MAX, -FLT_MAX, 0.f, 1.5f};
    const Settings sets[] = {{24.0, 1.0, 2.0, true, true, true}, {24.0, -1.0, 2.0, false, true, false}};
    Rig r(rate);
    r.feed(0, Feed::Raw);
    r.feed(1, Feed::Raw);
    for (const Settings &s : sets) {
        r.apply(s);
        for (uint32_t i = 0; i < kFrames; ++i) {
            r.raw(0)[i] = bad[i % 7];
            r.raw(1)[i] = bad[(i + 3) % 7];
        }
        r.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) {
            REQUIRE(std::isfinite(r.out(0, i)));
            REQUIRE(std::isfinite(r.out(1, i)));
        }
    }
    r.feed(0, Feed::Sine);
    r.feed(1, Feed::Sine);
    Settings back{3.0, -.2, .7, true, false, false};
    r.apply(back);
    r.settle();
    expect_block(r, back, kFrames);
}

// Section 2 row: extremes. Every corner of the parameter box matches the reference.
void test_extremes(double rate) {
    Rig r(rate);
    for (int bits = 0; bits < 64; ++bits) {
        Settings s;
        s.gain_db = (bits & 1) ? 24.0 : -24.0;
        s.balance = (bits & 2) ? 1.0 : -1.0;
        s.width = (bits & 4) ? 2.0 : 0.0;
        s.mono = (bits & 8) != 0;
        s.invert_left = (bits & 16) != 0;
        s.invert_right = (bits & 32) != 0;
        r.apply(s);
        r.settle();
        expect_block(r, s, kFrames);
    }
}

// Section 2 row: reset. A reset mid-glide, then the same settings, matches a fresh instance bit for bit.
void test_reset(double rate) {
    const Settings target{3.0, .2, .5, true, false, true};
    Rig used(rate);
    used.apply(Settings{-6.0, -.5, 0.0});
    for (int b = 0; b < 3; ++b) used.run(kFrames);
    used.apply(Settings{18.0, .9, 2.0, false, true, false});
    used.run(kFrames);
    used.run(kFrames);
    used.descriptor->reset(used.state);
    used.seek(0);
    used.apply(target);
    used.run(kFrames);

    Rig fresh(rate);
    fresh.apply(target);
    fresh.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) {
        REQUIRE(used.out(0, i) == fresh.out(0, i));
        REQUIRE(used.out(1, i) == fresh.out(1, i));
    }
}

// Section 2 row: CONSTANT inputs give the same result as the matching reference values.
void test_constant(double rate) {
    Rig r(rate);
    r.feed(0, Feed::Constant, .5f);
    r.feed(1, Feed::Constant, -.25f);
    const Settings s{6.0, .3, .5, false, false, true};
    r.apply(s);
    r.settle();
    r.run(kFrames);
    double el = 0, er = 0;
    reference(s, .5, -.25, el, er);
    for (uint32_t i = 0; i < kFrames; ++i) {
        REQUIRE(std::fabs(double(r.out(0, i)) - el) <= 1e-4 * (1.0 + std::fabs(el)));
        REQUIRE(std::fabs(double(r.out(1, i)) - er) <= 1e-4 * (1.0 + std::fabs(er)));
    }
    // Unpatched left reads 0, so the output is the reference for silence on the left.
    r.patch(0, false);
    r.run(kFrames);
    reference(s, 0.0, -.25, el, er);
    for (uint32_t i = 0; i < kFrames; ++i)
        REQUIRE(std::fabs(double(r.out(1, i)) - er) <= 1e-4 * (1.0 + std::fabs(er)));
}

// Section 2 row: the frame-count matrix, at settled state with a non-trivial chain.
void test_frame_matrix(double rate) {
    const Settings s{-3.0, -.2, 1.5, false, true, false};
    Rig r(rate);
    r.apply(s);
    r.settle();
    for (uint32_t frames : kFrameCounts) expect_block(r, s, frames);
}
} // namespace

int main() {
    test_descriptor();
    for (double rate : kRates) {
        test_passthrough(rate);
        test_width_zero(rate);
        test_mono(rate);
        test_invert_exact(rate);
        test_balance_silences(rate);
        test_reference_chain(rate);
        test_smoothing(rate);
        test_nonfinite(rate);
        test_extremes(rate);
        test_reset(rate);
        test_constant(rate);
        test_frame_matrix(rate);
    }
    std::puts("Stereo Tool: descriptor, section 3.6 rows and section 2 rows PASS at 44.1, 48, 96 and 192 kHz");
}
