// SPDX-License-Identifier: GPL-3.0-only
// Transient Shaper tests (MIX-9): descriptor, 0038 §3.9 rows, §2 shared rows, the module build matrix.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <limits>
#include <memory>
#include <vector>

namespace {
using Mod = transient_shaper::TransientShaper;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 2, PARAMS = 3;
constexpr double kPi = 3.14159265358979323846; // M_PI is not standard C++ (MSVC needs _USE_MATH_DEFINES)
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"left", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_SUM, 0.f, "stereo"}};
constexpr PortExpect kOut[OUT] = {
    {"left", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_POLY, 0.f, "stereo"}};
constexpr ParamExpect kParams[PARAMS] = {
    {"attack", -1.f, 1.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"sustain", -1.f, 1.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"output", -24.f, 24.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.transient_shaper") == 0);
    REQUIRE(std::strcmp(d->name, "Transient Shaper") == 0);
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

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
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

    explicit Rig(uint32_t rate = 48000) {
        const ws2_config cfg{sizeof(cfg), double(rate), kFrames, 1, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            input_rows[p] = data->input[p];
            inputs[p] = {sizeof(ws2_signal), &input_rows[p], 1, WS2_CONSTANT};
            for (uint32_t i = 0; i < kFrames; ++i)
                data->input[p][i] = .8f * std::sin(.05f * float(i) * float(p + 1)) + .01f * float(p);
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
        ctx.sample_rate = rate;
        ctx.channels = 1;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { descriptor->destroy(state); }
    void connect(uint32_t port) { inputs[port].flags = WS2_CONNECTED; }
    void run(uint32_t frames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = descriptor->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        for (auto &o : outputs) REQUIRE(o.channels == 1);
        ctx.frame_position += frames;
    }
    float in(uint32_t port, uint32_t frame) const { return data->input[port][frame]; }
    float out(uint32_t port, uint32_t frame) const { return data->output[port][frame]; }
};

constexpr uint32_t kRates[] = {44100, 48000, 96000, 192000};
constexpr uint32_t kBlocks[] = {1, 16, 17, 48, 128, 256};

// Drives a whole signal through the module in blocks. right is optional (normalled when empty).
struct Result { std::vector<float> l, r; };
Result render(uint32_t rate, const float (&params)[PARAMS], const std::vector<float> &left,
              const std::vector<float> &right, uint32_t block, bool (*mid)(Rig &, size_t) = nullptr) {
    Rig r(rate);
    for (uint32_t p = 0; p < PARAMS; ++p) r.values[p] = params[p];
    r.connect(0);
    if (!right.empty()) r.connect(1);
    Result res;
    for (size_t pos = 0; pos < left.size();) {
        const uint32_t n = uint32_t(std::min<size_t>(block, left.size() - pos));
        if (mid) mid(r, pos);
        for (uint32_t i = 0; i < n; ++i) {
            r.data->input[0][i] = left[pos + i];
            r.data->input[1][i] = right.empty() ? 0.f : right[pos + i];
        }
        r.run(n);
        for (uint32_t i = 0; i < n; ++i) {
            res.l.push_back(r.out(0, i));
            res.r.push_back(r.out(1, i));
        }
        pos += n;
    }
    return res;
}

// Drum-like burst: a 180 Hz sine under an exponential decay (tau 120 ms), 0.1 s of silence first.
std::vector<float> burst(uint32_t rate, double seconds = 1.0) {
    std::vector<float> x(size_t(seconds * rate));
    const size_t start = rate / 10;
    for (size_t i = start; i < x.size(); ++i) {
        const double t = double(i - start) / rate;
        x[i] = float(.8 * std::exp(-t / .12) * std::sin(2. * kPi * 180. * t));
    }
    return x;
}
double rms_db(const std::vector<float> &x, size_t a, size_t b) {
    double sum = 0;
    for (size_t i = a; i < b; ++i) sum += double(x[i]) * x[i];
    return 10. * std::log10(sum / double(b - a) + 1e-30);
}

// Reference written independently of dsp.h: doubles, std::pow, explicit time constants, a smoother that
// is evaluated from its closed form, and per-sample statements of the 0038 §3.9 text.
std::vector<double> reference(uint32_t rate, const float (&p)[PARAMS], const std::vector<float> &x) {
    const auto a = [&](double ms) { return std::pow(std::exp(-1.), 1. / (ms * 1e-3 * rate)); };
    const double fa = a(1), fr = a(20), sa = a(20), sr = a(200), sm = a(5);
    double fast = 0, slow = 0, cur[3] = {p[0], p[1], p[2]};
    std::vector<double> y(x.size());
    for (size_t i = 0; i < x.size(); ++i) {
        for (int k = 0; k < 3; ++k) cur[k] = p[k] + sm * (cur[k] - p[k]);
        const double v = std::fabs(double(x[i]));
        fast = v + (v > fast ? fa : fr) * (fast - v);
        slow = v + (v > slow ? sa : sr) * (slow - v);
        const double diff = 20. * std::log10((fast + 1e-6) / (slow + 1e-6));
        const double wa = std::clamp(diff / 24., 0., 1.), ws = 1. - std::clamp(diff / 6., 0., 1.);
        const double db = 12. * (cur[0] * wa + cur[1] * ws) + cur[2];
        y[i] = x[i] * std::pow(10., db / 20.);
    }
    return y;
}

void test_identity_at_defaults() {
    const float defaults[PARAMS] = {0, 0, 0};
    for (uint32_t rate : kRates) {
        std::vector<float> l = burst(rate, .4), r(l.size());
        for (size_t i = 0; i < r.size(); ++i) r[i] = .5f * std::sin(.01f * float(i)) - l[i] * .3f;
        for (uint32_t block : kBlocks) {
            const Result both = render(rate, defaults, l, r, block);
            const Result mono = render(rate, defaults, l, {}, block);
            for (size_t i = 0; i < l.size(); ++i) {
                REQUIRE(both.l[i] == l[i]);
                REQUIRE(both.r[i] == r[i]);
                REQUIRE(mono.l[i] == l[i]);
                REQUIRE(mono.r[i] == l[i]); // right unpatched reads left
            }
        }
    }
}

void test_attack_and_sustain_rows() {
    for (uint32_t rate : kRates) {
        const std::vector<float> x = burst(rate);
        const size_t on = rate / 10, five = size_t(.005 * rate), tail_a = on + size_t(.4 * rate),
                     tail_b = on + size_t(.6 * rate);
        const float flat[PARAMS] = {0, 0, 0}, up[PARAMS] = {1, 0, 0}, down[PARAMS] = {0, -1, 0};
        const Result base = render(rate, flat, x, {}, 256), att = render(rate, up, x, {}, 256),
                     sus = render(rate, down, x, {}, 256);
        // Attack +1: the first 5 ms of the burst rise by 6 to 12 dB, the tail stays within 1 dB.
        const double gain_on = rms_db(att.l, on, on + five) - rms_db(base.l, on, on + five);
        const double gain_tail = rms_db(att.l, tail_a, tail_b) - rms_db(base.l, tail_a, tail_b);
        std::printf("rate %u attack onset %+.2f dB tail %+.2f dB\n", rate, gain_on, gain_tail);
        REQUIRE(gain_on >= 6. && gain_on <= 12.);
        REQUIRE(std::fabs(gain_tail) <= 1.);
        // Sustain -1: the tail drops, the onset does not.
        const double s_on = rms_db(sus.l, on, on + five) - rms_db(base.l, on, on + five);
        const double s_tail = rms_db(sus.l, tail_a, tail_b) - rms_db(base.l, tail_a, tail_b);
        std::printf("rate %u sustain onset %+.2f dB tail %+.2f dB\n", rate, s_on, s_tail);
        REQUIRE(std::fabs(s_on) <= 1.);
        REQUIRE(s_tail <= -6.);
        // The opposite signs go the other way.
        const float soft[PARAMS] = {-1, 1, 0};
        const Result inv = render(rate, soft, x, {}, 256);
        REQUIRE(rms_db(inv.l, on, on + five) < rms_db(base.l, on, on + five) - 3.);
        REQUIRE(rms_db(inv.l, tail_a, tail_b) > rms_db(base.l, tail_a, tail_b) + 6.);
    }
}

void test_reference_and_blocks() {
    const float settings[][PARAMS] = {{1, 0, 0}, {0, -1, 0}, {-.6f, .7f, 3.f}, {.3f, .2f, -24.f}};
    for (uint32_t rate : kRates) {
        const std::vector<float> x = burst(rate, .5);
        for (const auto &s : settings) {
            const std::vector<double> ref = reference(rate, s, x);
            Result first;
            for (uint32_t block : kBlocks) {
                const Result got = render(rate, s, x, {}, block);
                double worst = 0;
                for (size_t i = 0; i < x.size(); ++i) {
                    worst = std::max(worst, std::fabs(double(got.l[i]) - ref[i]));
                    REQUIRE(got.l[i] == got.r[i]);
                }
                REQUIRE(worst < 2e-4);
                // Block size never changes the result.
                if (block == kBlocks[0]) first = got;
                else for (size_t i = 0; i < x.size(); ++i) REQUIRE(got.l[i] == first.l[i]);
            }
        }
    }
}

void test_linked_stereo() {
    // One channel carries a burst, the other is quiet: both get the same gain (linked detector).
    const uint32_t rate = 48000;
    const std::vector<float> l = burst(rate, .5);
    std::vector<float> r(l.size());
    for (size_t i = 0; i < r.size(); ++i) r[i] = .02f * std::sin(.03f * float(i));
    const float p[PARAMS] = {1, -1, 0};
    const Result out = render(rate, p, l, r, 128);
    for (size_t i = 0; i < l.size(); ++i)
        if (std::fabs(r[i]) > .01f && std::fabs(l[i]) > .01f)
            REQUIRE(std::fabs(out.l[i] / l[i] - out.r[i] / r[i]) < 1e-4);
}

void test_smoothing() {
    // A jump of Output from 0 to 24 dB on a DC input moves the output by 0.1 * (15.85 - 1): no sample step
    // may be more than a few percent of that, and the output settles on the target.
    for (uint32_t rate : kRates) {
        const size_t total = rate / 2;
        Rig r(rate);
        r.connect(0);
        std::vector<float> y;
        for (size_t pos = 0; pos < total; pos += 64) {
            if (pos == 64) r.values[transient_shaper::OUTPUT] = 24.f;
            const uint32_t n = uint32_t(std::min<size_t>(64, total - pos));
            for (uint32_t i = 0; i < n; ++i) r.data->input[0][i] = .1f;
            r.run(n);
            for (uint32_t i = 0; i < n; ++i) y.push_back(r.out(0, i));
        }
        double worst = 0.;
        for (size_t i = 1; i < y.size(); ++i) worst = std::max(worst, std::fabs(double(y[i]) - double(y[i - 1])));
        const double target = .1 * std::pow(10., 24. / 20.);
        REQUIRE(worst < .05 * (target - .1));
        REQUIRE(std::fabs(y.back() - target) < 1e-3);
    }
}

void test_extremes_and_reset() {
    const float hard[PARAMS] = {1, -1, 24.f}, soft[PARAMS] = {-1, 1, -24.f};
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    for (uint32_t rate : kRates) {
        std::vector<float> x = burst(rate, .3);
        x[100] = nan;
        x[101] = inf;
        x[102] = -inf;
        x[103] = 3e38f;
        x[104] = -3e38f;
        for (const auto *p : {&hard, &soft}) {
            const Result out = render(rate, *p, x, x, 17);
            for (size_t i = 0; i < x.size(); ++i) REQUIRE(std::isfinite(out.l[i]) && std::isfinite(out.r[i]));
        }
        // After reset the module behaves as a fresh one.
        const std::vector<float> clean = burst(rate, .3);
        const Result fresh = render(rate, hard, clean, {}, 128);
        Rig r(rate);
        r.connect(0);
        for (uint32_t k = 0; k < PARAMS; ++k) r.values[k] = hard[k];
        for (uint32_t i = 0; i < kFrames; ++i) r.data->input[0][i] = (i % 7) ? nan : inf;
        r.run(kFrames);
        r.descriptor->reset(r.state);
        for (size_t pos = 0; pos < clean.size(); pos += 128) {
            const uint32_t n = uint32_t(std::min<size_t>(128, clean.size() - pos));
            for (uint32_t i = 0; i < n; ++i) r.data->input[0][i] = clean[pos + i];
            r.run(n);
            for (uint32_t i = 0; i < n; ++i) REQUIRE(r.out(0, i) == fresh.l[pos + i]);
        }
    }
}

void test_constant_inputs_and_silence() {
    for (uint32_t rate : kRates) {
        const float p[PARAMS] = {1, -1, 6.f};
        for (float level : {0.f, .25f, -1.f}) {
            const std::vector<float> x(rate / 4, level);
            const Result out = render(rate, p, x, {}, 128);
            for (size_t i = 0; i < x.size(); ++i) REQUIRE(std::isfinite(out.l[i]));
            if (level == 0.f) for (float v : out.l) REQUIRE(v == 0.f);
        }
        // Unpatched inputs (CONSTANT, value 0) give silence.
        Rig r(rate);
        r.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(r.out(0, i) == 0.f && r.out(1, i) == 0.f);
    }
}
} // namespace

int main() {
    test_descriptor();
    test_identity_at_defaults();
    test_attack_and_sustain_rows();
    test_reference_and_blocks();
    test_linked_stereo();
    test_smoothing();
    test_extremes_and_reset();
    test_constant_inputs_and_silence();
    std::puts("Transient Shaper: descriptor, 0038 rows, reference, blocks, extremes, reset, no allocation PASS");
}
