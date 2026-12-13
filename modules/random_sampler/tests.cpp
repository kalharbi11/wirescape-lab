// SPDX-License-Identifier: GPL-3.0-only
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
// The oracle drives the upstream generators itself, with its own copy of the firmware glue.
#include "marbles/note_filter.h"
#include "marbles/random/random_generator.h"
#include "marbles/random/random_stream.h"
#include "marbles/random/t_generator.h"
#include "marbles/random/x_y_generator.h"
#include "stmlib/dsp/hysteresis_quantizer.h"
#include "stmlib/utils/gate_flags.h"
#include "dsp.h"
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace marbles {
extern const Scale preset_scales[6];
}

using namespace random_sampler;
namespace {
constexpr uint32_t kMaxFrames = 512, kMaxChannels = 16;
constexpr uint64_t kSeed = 42;
using Samples = std::vector<float>;
struct Outs {
    Samples o[OUTPUTS];
    size_t size() const { return o[0].size(); }
};

struct Arena {
    std::vector<unsigned char> bytes = std::vector<unsigned char>(size_t(1) << 20);
    size_t used = 0;
};
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters) -- the host allocation ABI fixes this signature.
void *WS2_CALL arena_alloc(void *ptr, size_t size, size_t align, uint32_t) {
    auto &arena = *static_cast<Arena *>(ptr);
    const auto start = reinterpret_cast<uintptr_t>(arena.bytes.data());
    const size_t offset = ((start + arena.used + align - 1) & ~(uintptr_t(align) - 1)) - start;
    if (offset + size > arena.bytes.size()) return nullptr;
    arena.used = offset + size;
    return arena.bytes.data() + offset;
}

// What drives one run: the four inputs (nullptr = unpatched) and optional per-frame parameter rows.
struct Drive {
    const Samples *t_clock = nullptr, *xy_clock = nullptr, *reset = nullptr, *x_ext = nullptr;
    std::array<const Samples *, COUNT> rows{};
};

struct Rig {
    Arena arena;
    ws2_host host{sizeof(host), &arena, arena_alloc};
    const ws2_descriptor *d = ws::Module<RandomSampler>::descriptor();
    ws2_config config{};
    void *instance = nullptr;
    float rows[OUTPUTS][kMaxChannels][kMaxFrames]{};
    float *out_rows[OUTPUTS][kMaxChannels]{};
    const float *in_rows[4][1]{};
    ws2_signal inputs[4]{};
    float values[COUNT]{};
    const float *param_rows[COUNT]{};
    ws2_signal params[COUNT]{};
    ws2_signal_out outputs[OUTPUTS]{};
    ws2_process ctx{};
    explicit Rig(double rate = kCoreRate, uint64_t seed = kSeed) {
        config = ws2_config{sizeof(config), rate, kMaxFrames, kMaxChannels, seed, nullptr, 0};
        instance = d->create(&host);
        REQUIRE(instance && d->prepare(instance, &config, &host) == WS2_OK);
        for (uint32_t p = 0; p < OUTPUTS; ++p) {
            for (uint32_t c = 0; c < kMaxChannels; ++c) out_rows[p][c] = rows[p][c];
            outputs[p] = {sizeof(ws2_signal_out), out_rows[p], 1, 0, kMaxChannels};
        }
        for (uint32_t p = 0; p < COUNT; ++p) {
            values[p] = RandomSampler::params[p].initial;
            param_rows[p] = &values[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = rate;
        ctx.channels = 1;
        ctx.input_count = 4;
        ctx.output_count = OUTPUTS;
        ctx.param_count = COUNT;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() {
        if (instance) d->destroy(instance);
    }
    Rig &set(uint32_t p, float v) {
        values[p] = v;
        return *this;
    }
    void reset() {
        allocation_watch::Scope watch;
        d->reset(instance);
        REQUIRE(watch.allocations() == 0);
        ctx.frame_position = 0;
    }
    uint32_t latency() const { return d->latency_frames(instance); }
    static void bind(ws2_signal &s, const float *&row, const Samples *source, size_t pos) {
        if (!source) {
            s = {sizeof(ws2_signal), nullptr, 0, 0};
            return;
        }
        row = source->data() + pos;
        s = {sizeof(ws2_signal), &row, 1, WS2_CONNECTED};
    }
    Outs run(const Drive &drive, size_t frames, uint32_t block) {
        REQUIRE(block > 0 && block <= kMaxFrames);
        Outs result;
        for (auto &o : result.o) o.reserve(frames);
        for (size_t pos = 0; pos < frames; pos += block) {
            const uint32_t n = uint32_t(std::min<size_t>(block, frames - pos));
            bind(inputs[IN_T_CLOCK], in_rows[0][0], drive.t_clock, pos);
            bind(inputs[IN_XY_CLOCK], in_rows[1][0], drive.xy_clock, pos);
            bind(inputs[IN_RESET], in_rows[2][0], drive.reset, pos);
            bind(inputs[IN_X_EXT], in_rows[3][0], drive.x_ext, pos);
            for (uint32_t p = 0; p < COUNT; ++p) {
                if (drive.rows[p]) {
                    param_rows[p] = drive.rows[p]->data() + pos;
                    params[p].flags = 0u;
                } else {
                    param_rows[p] = &values[p];
                    params[p].flags = WS2_CONSTANT;
                }
            }
            ctx.frames = n;
            int status = WS2_OK;
            {
                allocation_watch::Scope watch;
                status = d->process(instance, &ctx);
                REQUIRE(watch.allocations() == 0);
            }
            REQUIRE(status == WS2_OK);
            for (uint32_t o = 0; o < OUTPUTS; ++o) {
                REQUIRE(outputs[o].channels == 1 && !(outputs[o].flags & WS2_CONSTANT));
                for (uint32_t i = 0; i < n; ++i) {
                    REQUIRE(std::isfinite(rows[o][0][i]));
                    result.o[o].push_back(rows[o][0][i]);
                }
            }
            ctx.frame_position += n;
        }
        return result;
    }
    Bytes save() {
        Bytes b;
        ws2_writer w{sizeof(w), &b, sink};
        REQUIRE(d->save_state(instance, &w) == WS2_OK);
        return b;
    }
    int load(const Bytes &bytes) {
        Source s{&bytes, 0};
        ws2_reader r{sizeof(r), &s, source, uint32_t(bytes.size())};
        allocation_watch::Scope watch;
        const int status = d->load_state(instance, &r);
        REQUIRE(watch.allocations() == 0);
        return status;
    }
};

// A 50 % duty gate at `bpm` quarter notes (120 BPM = 2 Hz), starting high at `start` seconds.
Samples clock(double rate, double seconds, double bpm, double start = 0.) {
    const size_t n = size_t(std::llround(rate * seconds));
    Samples x(n, 0.f);
    const double period = 60. / bpm;
    for (size_t i = 0; i < n; ++i) {
        const double t = double(i) / rate - start;
        if (t < 0) continue;
        x[i] = std::fmod(t, period) < period / 2 ? 1.f : 0.f;
    }
    return x;
}
std::vector<size_t> rises(const Samples &x, size_t from = 0) {
    std::vector<size_t> r;
    for (size_t i = std::max<size_t>(from, 1); i < x.size(); ++i)
        if (x[i] >= .5f && x[i - 1] < .5f) r.push_back(i);
    return r;
}
Samples constant_row(size_t n, float v) { return Samples(n, v); }

uint64_t fnv1a(uint64_t h, const void *p, size_t n) {
    const auto *b = static_cast<const unsigned char *>(p);
    for (size_t i = 0; i < n; ++i) {
        h ^= b[i];
        h *= 0x100000001b3ull;
    }
    return h;
}
constexpr uint64_t kFnvBasis = 0xcbf29ce484222325ull;
bool same_bits(float a, float b) { return std::memcmp(&a, &b, sizeof(float)) == 0; }
bool same(const Outs &a, const Outs &b) {
    if (a.size() != b.size()) return false;
    for (uint32_t o = 0; o < OUTPUTS; ++o)
        for (size_t i = 0; i < a.size(); ++i)
            if (!same_bits(a.o[o][i], b.o[o][i])) return false;
    return true;
}
// Loop length 8: index 57 of marbles.cc's 75-entry loop_length table (entries 53-61 are 8),
// at the centre of its quantiser cell: (57 + 0.5) / 75.
constexpr float kLength8 = 57.5f / 75.f;

// ---------------------------------------------------------------------------------------------
// Oracle: TGenerator + XYGenerator driven directly, glue re-typed from marbles/marbles.cc
// Process() and Init(), the same seed, 5-frame blocks and per-block settings read from the same
// parameter values the module sees at each block's first frame.
struct Oracle {
    marbles::RandomGenerator random_generator;
    marbles::RandomStream random_stream;
    marbles::TGenerator t_generator;
    marbles::XYGenerator xy_generator;
    stmlib::HysteresisQuantizer2 length_quantizer;
    marbles::NoteFilter note_filter;
    float ramp_buffer[20];
    bool gates[10];
    float voltages[20];
    marbles::Ramps ramps;
    marbles::GroupSettings x, y;
    bool gate_output[3][9];
    bool tail[3][2];
    stmlib::GateFlags t_prev, xy_prev;

    void init(uint32_t seed) {
        note_filter.Init();
        length_quantizer.Init(75, 0.25f, false);
        random_generator.Init(seed);
        random_stream.Init(&random_generator);
        t_generator.Init(&random_stream, 32000.f);
        xy_generator.Init(&random_stream, 32000.f);
        for (int i = 0; i < 6; ++i) xy_generator.LoadScale(i, marbles::preset_scales[i]);
    }
    // One 5-frame block. p: the 23 parameter values; t, xy: the input gate levels per frame.
    void block(const float *p, const bool *t, const bool *xy, bool t_patched, bool xy_patched, float x_ext_volts,
               bool reset, float raw_cv[5][4], uint8_t raw_gate[5][3]) {
        static const int loop_length[] = {1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3,
                                          3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6,
                                          6, 6, 6, 6, 6, 6, 6, 6, 6, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 10,
                                          10, 10, 12, 12, 12, 12, 12, 12, 12, 14, 14, 16};
        static const marbles::Ratio y_ratios[] = {{1, 64}, {1, 48}, {1, 32}, {1, 24}, {1, 16}, {1, 12},
                                                  {1, 8},  {1, 6},  {1, 4},  {1, 3},  {1, 2},  {1, 1}};
        stmlib::GateFlags t_flags[5], xy_flags[5];
        for (int i = 0; i < 5; ++i) {
            t_prev = t_flags[i] = stmlib::ExtractGateFlags(t_prev, t[i]);
            xy_prev = xy_flags[i] = stmlib::ExtractGateFlags(xy_prev, xy[i]);
        }
        auto st = [&](uint32_t slot) { return int(std::lround(p[slot])); };
        float deja_vu = p[DEJA_VU];
        if (deja_vu < 0.47f) deja_vu *= 1.06382978723f;
        else if (deja_vu > 0.53f) deja_vu = 0.5f + (deja_vu - 0.53f) * 1.06382978723f;
        else deja_vu = 0.5f;
        auto dv = [&](int state) { return state == 2 ? 0.5f : (state == 1 ? deja_vu : 0.f); };
        ramps.master = &ramp_buffer[0];
        ramps.external = &ramp_buffer[5];
        ramps.slave[0] = &ramp_buffer[10];
        ramps.slave[1] = &ramp_buffer[15];
        const int length = length_quantizer.Lookup(loop_length, p[LENGTH]);
        bool t_reset = reset;
        t_generator.set_model(marbles::TGeneratorModel(st(T_MODEL)));
        t_generator.set_range(marbles::TGeneratorRange(st(T_RANGE)));
        t_generator.set_rate(p[RATE]);
        t_generator.set_bias(p[T_BIAS]);
        t_generator.set_jitter(p[T_JITTER]);
        t_generator.set_deja_vu(dv(st(T_DEJA_VU)));
        t_generator.set_length(length);
        t_generator.set_pulse_width_mean(p[PW_MEAN]);
        t_generator.set_pulse_width_std(p[PW_RANDOM]);
        t_generator.Process(t_patched, &t_reset, t_flags, ramps, gates, 5);
        const float note_cv = std::clamp(x_ext_volts / 5.f, -1.f, 1.f);
        const float u = note_filter.Process(0.5f * (note_cv + 1.0f));
        x.control_mode = marbles::ControlMode(st(X_MODE));
        x.voltage_range = marbles::VoltageRange(st(X_RANGE));
        x.register_mode = st(EXTERNAL) != 0;
        x.register_value = u;
        x.spread = p[X_SPREAD];
        x.bias = p[X_BIAS];
        x.steps = p[X_STEPS];
        x.deja_vu = dv(st(X_DEJA_VU));
        x.length = length;
        x.ratio.p = x.ratio.q = 1;
        y.control_mode = marbles::CONTROL_MODE_IDENTICAL;
        y.voltage_range = marbles::VoltageRange(st(Y_RANGE));
        y.register_mode = false;
        y.register_value = 0.f;
        y.spread = p[Y_SPREAD];
        y.bias = p[Y_BIAS];
        y.steps = p[Y_STEPS];
        y.deja_vu = 0.f;
        y.length = 1;
        y.ratio = y_ratios[std::min(11, int(p[Y_DIVIDER] * 12.f))];
        y.scale_index = x.scale_index = st(X_SCALE);
        const auto source = xy_patched ? marbles::CLOCK_SOURCE_EXTERNAL : marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3;
        bool x_reset = !xy_patched && t_reset;
        xy_generator.Process(source, x, y, &x_reset, xy_flags, ramps, voltages, 5);
        for (int i = 0; i < 5; ++i) {
            for (int j = 0; j < 4; ++j) raw_cv[i][j] = voltages[4 * i + j];
            gate_output[0][i + 2] = gates[2 * i];
            gate_output[1][i + 2] = ramps.master[i] < 0.5f;
            gate_output[2][i + 2] = gates[2 * i + 1];
        }
        for (int c = 0; c < 3; ++c) {
            for (int j = 0; j < 2; ++j) {
                gate_output[c][j] = tail[c][j];
                tail[c][j] = gate_output[c][5 + j];
            }
            for (int i = 0; i < 5; ++i) raw_gate[i][c] = gate_output[c][i] ? 1 : 0;
        }
    }
};

struct OracleRun {
    std::vector<std::array<float, 4>> cv;
    std::vector<std::array<uint8_t, 3>> gate;
    uint64_t hash = kFnvBasis;
};
// Runs the oracle over the drive at 32 kHz.
OracleRun oracle(const Drive &drive, const float *values, size_t frames, uint64_t seed) {
    auto o = std::make_unique<Oracle>();
    o->init(rng_seed(seed));
    OracleRun r;
    auto at = [&](const Samples *s, size_t i, float fallback) { return s ? (*s)[i] : fallback; };
    bool reset_high = false, reset_pending = false;
    for (size_t b = 0; b + kBlock <= frames; b += kBlock) {
        bool t[5], xy[5];
        for (size_t i = 0; i < kBlock; ++i) {
            t[i] = at(drive.t_clock, b + i, 0.f) > .5f;
            xy[i] = at(drive.xy_clock, b + i, 0.f) > .5f;
        }
        // The reset edges of the previous block (and of this block's first frame) reach this block.
        for (size_t i = (b ? b - kBlock + 1 : 0); i <= b; ++i) {
            const bool h = at(drive.reset, i, 0.f) > .5f;
            reset_pending |= h && !reset_high;
            reset_high = h;
        }
        float p[COUNT];
        for (uint32_t s = 0; s < COUNT; ++s) p[s] = drive.rows[s] ? (*drive.rows[s])[b] : values[s];
        float cv[5][4];
        uint8_t g[5][3];
        o->block(p, t, xy, drive.t_clock != nullptr, drive.xy_clock != nullptr, at(drive.x_ext, b, 0.f),
                 reset_pending, cv, g);
        reset_pending = false;
        for (size_t i = 0; i < kBlock; ++i) {
            r.cv.push_back({cv[i][0], cv[i][1], cv[i][2], cv[i][3]});
            r.gate.push_back({g[i][0], g[i][1], g[i][2]});
            r.hash = fnv1a(r.hash, cv[i], sizeof(cv[i]));
            r.hash = fnv1a(r.hash, g[i], sizeof(g[i]));
        }
    }
    return r;
}

// Module output at host frame n (32 kHz) is the core frame n - kBlock, unit-scaled.
void compare_to_oracle(const Outs &m, const OracleRun &r) {
    REQUIRE(m.size() == r.cv.size());
    for (size_t n = 0; n < m.size(); ++n) {
        if (n < kBlock) {
            for (uint32_t o = 0; o < OUTPUTS; ++o) REQUIRE(m.o[o][n] == 0.f);
            continue;
        }
        const auto &cv = r.cv[n - kBlock];
        const auto &g = r.gate[n - kBlock];
        for (int j = 0; j < 4; ++j) REQUIRE(std::fabs(cv[j]) <= 5.f);
        REQUIRE(same_bits(m.o[OUT_X1][n], cv[0]) && same_bits(m.o[OUT_X2][n], cv[1]) && same_bits(m.o[OUT_X3][n], cv[2]));
        REQUIRE(same_bits(m.o[OUT_Y][n], cv[3] / 5.f));
        REQUIRE(m.o[OUT_T1][n] == float(g[0]) && m.o[OUT_T2][n] == float(g[1]) && m.o[OUT_T3][n] == float(g[2]));
    }
}

void defaults(float *v) {
    for (uint32_t p = 0; p < COUNT; ++p) v[p] = RandomSampler::params[p].initial;
}

void test_oracle() {
    const size_t n = 10 * kCoreRate;
    const Samples clk = clock(kCoreRate, 10., 120.);
    Samples ramp(n);
    for (size_t i = 0; i < n; ++i) ramp[i] = float(-2. + 4. * double(i) / double(n)); // -2 V .. +2 V
    struct Case { const char *name; Drive drive; std::vector<std::pair<uint32_t, float>> set; };
    Case cases[3] = {
        {"internal clock, defaults", Drive{}, {}},
        {"120 BPM t_clock, deja_vu 0.5, T and X deja vu on, length 8", Drive{&clk, nullptr, nullptr, nullptr, {}},
         {{DEJA_VU, .5f}, {T_DEJA_VU, 1.f}, {X_DEJA_VU, 1.f}, {LENGTH, kLength8}}},
        {"external 1, slow ramp on x_ext, pentatonic quantised", Drive{nullptr, nullptr, nullptr, &ramp, {}},
         {{EXTERNAL, 1.f}, {X_STEPS, .8f}, {X_SCALE, 2.f}, {RATE, 12.f}}},
    };
    int index = 1;
    for (const Case &c : cases) {
        Rig rig(kCoreRate);
        float v[COUNT];
        defaults(v);
        for (auto [slot, value] : c.set) {
            v[slot] = value;
            rig.set(slot, value);
        }
        const Outs m = rig.run(c.drive, n, 64);
        const OracleRun r = oracle(c.drive, v, n, kSeed);
        compare_to_oracle(m, r);
        size_t t1 = rises(m.o[OUT_T1]).size(), t2 = rises(m.o[OUT_T2]).size();
        REQUIRE(t1 > 0 && t2 > 0);
        std::printf("oracle case %d (%s): bit-identical over %zu frames, FNV-1a 64 %016" PRIx64
                    " (T1 %zu rises, T2 %zu)\n", index++, c.name, n, r.hash, t1, t2);
    }
    std::puts("PASS oracle: 3 cases bit-identical to TGenerator + XYGenerator driven directly");
}

// Per clock tick: did T1 / T3 rise during the tick, and X1-X3 at the tick's midpoint.
struct Tick {
    bool t1, t3;
    float x[3];
    bool operator==(const Tick &o) const {
        return t1 == o.t1 && t3 == o.t3 && same_bits(x[0], o.x[0]) && same_bits(x[1], o.x[1]) && same_bits(x[2], o.x[2]);
    }
};
std::vector<Tick> ticks(const Outs &m, const std::vector<size_t> &edges) {
    std::vector<Tick> out;
    for (size_t e = 0; e + 1 < edges.size(); ++e) {
        Tick t{false, false, {}};
        for (size_t i = edges[e]; i < edges[e + 1]; ++i) {
            if (i && m.o[OUT_T1][i] > .5f && m.o[OUT_T1][i - 1] < .5f) t.t1 = true;
            if (i && m.o[OUT_T3][i] > .5f && m.o[OUT_T3][i - 1] < .5f) t.t3 = true;
        }
        const size_t mid = (edges[e] + edges[e + 1]) / 2;
        for (int j = 0; j < 3; ++j) t.x[j] = m.o[OUT_X1 + j][mid];
        out.push_back(t);
    }
    return out;
}

void test_deja_vu_loop() {
    // T and X both follow the same external 120 BPM clock, so every channel steps once per tick.
    constexpr int L = 8;
    const double seconds = 40.;
    const Samples clk = clock(kCoreRate, seconds, 120.);
    Rig rig(kCoreRate);
    rig.set(DEJA_VU, .5f).set(T_DEJA_VU, 1).set(X_DEJA_VU, 1).set(LENGTH, kLength8).set(X_STEPS, .8f);
    const Outs m = rig.run(Drive{&clk, &clk, nullptr, nullptr, {}}, clk.size(), 128);
    const auto t = ticks(m, rises(clk));
    REQUIRE(t.size() > 6 * L);
    size_t checked = 0, t1_fires = 0;
    bool varied = false;
    for (size_t i = 2 * L; i + L < t.size(); ++i) {
        REQUIRE(t[i] == t[i + L]);
        ++checked;
        t1_fires += t[i].t1;
        for (int j = 0; j < 3; ++j) varied |= !same_bits(t[i].x[j], t[i + 1].x[j]);
    }
    REQUIRE(varied && t1_fires > 0 && t1_fires < checked); // a real pattern, not a constant
    // Without the loop the same seed does not repeat with period L.
    Rig free_rig(kCoreRate);
    free_rig.set(LENGTH, kLength8).set(X_STEPS, .8f);
    const auto f = ticks(free_rig.run(Drive{&clk, &clk, nullptr, nullptr, {}}, clk.size(), 128), rises(clk));
    size_t repeats = 0;
    for (size_t i = 2 * L; i + L < f.size(); ++i) repeats += f[i] == f[i + L];
    REQUIRE(repeats < (f.size() - 3 * L) / 2);
    std::printf("PASS deja vu: deja_vu 0.5, length 8: T1/T3 and X1-X3 repeat every 8 ticks (%zu ticks checked; "
                "free-running: %zu of %zu repeat)\n", checked, repeats, f.size() - 3 * L);
}

void test_seeds_gates_ranges() {
    const size_t n = 6 * kCoreRate;
    Rig a(kCoreRate, 7), b(kCoreRate, 7), c(kCoreRate, 8);
    for (Rig *r : {&a, &b, &c}) r->set(RATE, 24.f);
    const Outs ya = a.run(Drive{}, n, 100), yb = b.run(Drive{}, n, 100), yc = c.run(Drive{}, n, 100);
    REQUIRE(same(ya, yb));
    REQUIRE(!same(ya, yc));
    // Gates are 0 or 1; X stays in the selected range (+2 V, +5 V, +-5 V); Y in +-1.
    const float lo[3] = {0.f, 0.f, -5.f}, hi[3] = {2.f, 5.f, 5.f};
    for (int range = 0; range < 3; ++range) {
        for (int mode = 0; mode < 3; ++mode) {
            Rig r(kCoreRate, 11);
            r.set(RATE, 24.f).set(X_RANGE, float(range)).set(X_MODE, float(mode)).set(X_SPREAD, 1.f).set(Y_RANGE, float(range));
            const Outs y = r.run(Drive{}, n, 128);
            float mn = 1e9f, mx = -1e9f;
            for (size_t i = 0; i < n; ++i) {
                for (uint32_t g : {OUT_T1, OUT_T2, OUT_T3}) REQUIRE(y.o[g][i] == 0.f || y.o[g][i] == 1.f);
                for (uint32_t x : {OUT_X1, OUT_X2, OUT_X3}) {
                    REQUIRE(y.o[x][i] >= lo[range] && y.o[x][i] <= hi[range]);
                    mn = std::min(mn, y.o[x][i]);
                    mx = std::max(mx, y.o[x][i]);
                }
                REQUIRE(y.o[OUT_Y][i] >= lo[range] / 5.f && y.o[OUT_Y][i] <= hi[range] / 5.f);
            }
            REQUIRE(mx - mn > .25f * (hi[range] - lo[range])); // the range is used, not just respected
        }
    }
    std::puts("PASS seeds and ranges: same seed same output, other seed differs; gates 0/1; X in +2/+5/+-5 V; Y in range");
}

void test_reset() {
    // Locked loop, external clock; resets 2 ms before ticks 20 and 33 (13 is not a multiple of 8).
    const double seconds = 30., period = .5;
    const Samples clk = clock(kCoreRate, seconds, 120.);
    auto pulse_at = [&](Samples &r, double t) {
        const size_t s = size_t((t - .002) * kCoreRate);
        for (size_t i = s; i < s + 32; ++i) r[i] = 1.f;
    };
    Samples resets(clk.size(), 0.f), none(clk.size(), 0.f);
    pulse_at(resets, 20 * period);
    pulse_at(resets, 33 * period);
    auto run = [&](const Samples &r) {
        Rig rig(kCoreRate);
        rig.set(DEJA_VU, .5f).set(T_DEJA_VU, 1).set(X_DEJA_VU, 1).set(LENGTH, kLength8).set(X_STEPS, .8f);
        return ticks(rig.run(Drive{&clk, nullptr, &r, nullptr, {}}, clk.size(), 64), rises(clk));
    };
    const auto with = run(resets), without = run(none);
    // T gates and X2 (clocked by T2, every tick) match from the first tick after each reset;
    // X1 and X3 hold their old value until T1 or T3 next fires, then match too.
    bool x1_live = false, x3_live = false;
    for (size_t i = 0; i < 12; ++i) {
        const Tick &a = with[20 + i], &b = with[33 + i];
        REQUIRE(a.t1 == b.t1 && a.t3 == b.t3 && same_bits(a.x[1], b.x[1]));
        x1_live |= a.t1;
        x3_live |= a.t3;
        if (x1_live) REQUIRE(same_bits(a.x[0], b.x[0]));
        if (x3_live) REQUIRE(same_bits(a.x[2], b.x[2]));
    }
    REQUIRE(x1_live && x3_live);
    size_t differ = 0;
    for (size_t i = 0; i < 12; ++i) differ += !(without[20 + i] == without[33 + i]);
    REQUIRE(differ > 0);
    std::printf("PASS reset: the pattern after a reset is the same whatever tick it lands on (no reset: %zu of 12 "
                "ticks differ)\n", differ);
}

Drive moving_drive(const Samples &clk, const Samples &bias, const Samples &spread) {
    Drive d{&clk, nullptr, nullptr, nullptr, {}};
    d.rows[T_BIAS] = &bias;
    d.rows[X_SPREAD] = &spread;
    return d;
}

void test_block_independence() {
    for (double rate : {32000., 48000.}) {
        const size_t n = size_t(8 * rate);
        const Samples clk = clock(rate, 8., 132.);
        Samples bias(n), spread(n);
        for (size_t i = 0; i < n; ++i) {
            bias[i] = float(.5 + .4 * std::sin(double(i) / rate * 1.3));
            spread[i] = float(double(i) / double(n));
        }
        const Drive d = moving_drive(clk, bias, spread);
        Outs reference;
        for (uint32_t block : {16u, 17u, 48u, 128u, 512u}) {
            Rig rig(rate);
            rig.set(DEJA_VU, .3f).set(T_DEJA_VU, 1);
            const Outs y = rig.run(d, n, block);
            if (block == 16) reference = y;
            else REQUIRE(same(y, reference));
        }
    }
    std::puts("PASS block independence: blocks 16, 17, 48, 128, 512 identical at 32 and 48 kHz");
}

void test_rates() {
    for (double rate : {44100., 48000., 96000.}) {
        constexpr uint32_t block = 128;
        const size_t n = size_t(12 * rate);
        const Samples clk = clock(rate, 12., 120.);
        Rig rig(rate);
        const Outs y = rig.run(Drive{&clk, nullptr, nullptr, nullptr, {}}, n, block);
        const auto edges = rises(clk, size_t(3 * rate));
        const auto t2 = rises(y.o[OUT_T2], size_t(3 * rate));
        // 120 BPM gives 2 T2 ticks a second, each one at a clock edge (plus the declared gate
        // latency: one core block and the 2-frame gate delay) within one host block.
        const double seconds = double(n) / rate - 3.;
        REQUIRE(std::fabs(double(t2.size()) - 2. * seconds) <= 1.);
        const double lag = double(kBlock + kGateDelay) * rate / kCoreRate;
        size_t worst = 0;
        for (size_t f : t2) {
            size_t best = SIZE_MAX;
            for (size_t e : edges) best = std::min(best, size_t(std::llabs(llround(double(f) - double(e) - lag))));
            if (f + block < n) REQUIRE(best <= block);
            worst = std::max(worst, best);
        }
        REQUIRE(rig.latency() == uint32_t(std::llround(kBlock * rate / kCoreRate)));
        std::printf("  %.0f Hz: %zu T2 ticks in %.1f s, worst offset from the clock edge %zu frames, latency %u\n",
                    rate, t2.size(), seconds, worst, rig.latency());
    }
    Rig at32(kCoreRate);
    REQUIRE(at32.latency() == kBlock);
    std::puts("PASS rates: 44.1/48/96 kHz finite; 120 BPM clock gives 2 T2 ticks/s on the clock edges");
}

void test_reset_and_state() {
    const size_t n = 3 * kCoreRate;
    const Samples clk = clock(kCoreRate, 3., 100.);
    const Drive d{&clk, nullptr, nullptr, nullptr, {}};
    Rig fresh(kCoreRate);
    fresh.set(DEJA_VU, .7f).set(T_DEJA_VU, 1).set(T_MODEL, 2);
    const Outs a = fresh.run(d, n, 64);
    Rig used(kCoreRate);
    used.set(DEJA_VU, .7f).set(T_DEJA_VU, 1).set(T_MODEL, 2);
    used.run(Drive{}, n / 2, 64);
    used.reset();
    REQUIRE(same(used.run(d, n, 64), a));
    // State: a version word; loading it resets the generators.
    const Bytes saved = used.save();
    REQUIRE(saved.size() == 4);
    used.run(Drive{}, n / 3, 64);
    REQUIRE(used.load(saved) == WS2_OK);
    used.ctx.frame_position = 0;
    REQUIRE(same(used.run(d, n, 64), a));
    Bytes bad = saved;
    bad[0] = 2;
    REQUIRE(used.load(bad) == WS2_UNSUPPORTED);
    Bytes empty;
    REQUIRE(used.load(empty) == WS2_INVALID);
    std::puts("PASS reset and state: reset() and load_state equal a fresh instance; bad state refused; no allocation");
}

void test_coverage() {
    // Every stepped value, run for 3 s at a fast rate: finite, gates 0/1, some T activity.
    const size_t n = 3 * kCoreRate;
    Samples ext(n);
    for (size_t i = 0; i < n; ++i) ext[i] = float(3. * std::sin(double(i) / kCoreRate * 2.));
    const Samples clk = clock(kCoreRate, 3., 150.);
    size_t runs = 0;
    for (uint32_t slot = T_DEJA_VU; slot < COUNT; ++slot) {
        const ws2_param &p = RandomSampler::params[slot];
        if (!(p.flags & WS2_STEPPED)) continue;
        for (int v = int(p.minimum); v <= int(p.maximum); ++v) {
            for (bool external_clock : {false, true}) {
                Rig rig(kCoreRate);
                rig.set(RATE, 12.f).set(DEJA_VU, .4f).set(slot, float(v));
                const Drive d{external_clock ? &clk : nullptr, nullptr, nullptr, &ext, {}};
                const Outs y = rig.run(d, n, 96);
                size_t gates = 0;
                for (size_t i = 0; i < n; ++i)
                    for (uint32_t g : {OUT_T1, OUT_T2, OUT_T3}) {
                        REQUIRE(y.o[g][i] == 0.f || y.o[g][i] == 1.f);
                        gates += y.o[g][i] == 1.f;
                    }
                REQUIRE(gates > 0);
                REQUIRE(!rises(y.o[OUT_T2]).empty());
                ++runs;
            }
        }
    }
    // Mid-stream switches of every stepped parameter at once.
    Samples steps[COUNT];
    Drive d{nullptr, nullptr, nullptr, &ext, {}};
    for (uint32_t slot = 0; slot < COUNT; ++slot) {
        const ws2_param &p = RandomSampler::params[slot];
        if (!(p.flags & WS2_STEPPED)) continue;
        steps[slot].resize(n);
        for (size_t i = 0; i < n; ++i) steps[slot][i] = float(int(p.minimum) + int(i / 4001 + slot) % int(p.maximum - p.minimum + 1));
        d.rows[slot] = &steps[slot];
    }
    Rig rig(kCoreRate);
    rig.set(RATE, 24.f);
    rig.run(d, n, 77);
    std::printf("PASS coverage: every stepped value (%zu runs, internal and external clock) and mid-stream switches\n", runs);
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_oracle();
    test_deja_vu_loop();
    test_seeds_gates_ranges();
    test_reset();
    test_block_independence();
    test_rates();
    test_reset_and_state();
    test_coverage();
    std::puts("abi2_random_sampler_tests passed");
}
