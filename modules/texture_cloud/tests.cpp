// SPDX-License-Identifier: GPL-3.0-only
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "rng_scope.hpp" // before upstream headers: the oracle drives GranularProcessor itself
#include "clouds/dsp/granular_processor.h"
#include "dsp.h"
#include "oliverb_oracle.h"
#include <new>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace texture_cloud;
namespace {
constexpr uint32_t kMaxFrames = 512, kMaxChannels = 16;
constexpr uint64_t kSeed = 42;
using Samples = std::vector<float>;
struct Stereo { Samples l, r; };

struct Arena {
    std::vector<unsigned char> bytes = std::vector<unsigned char>(size_t(8) << 20);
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

// What drives one run: audio, the two gates, and optional per-frame parameter rows.
struct Drive {
    const Samples *l = nullptr, *r = nullptr; // r == nullptr: right unpatched
    const Samples *freeze = nullptr, *trigger = nullptr;
    std::array<const Samples *, COUNT> rows{};
};

struct Rig {
    Arena arena;
    ws2_host host{sizeof(host), &arena, arena_alloc};
    const ws2_descriptor *d = ws::Module<TextureCloud>::descriptor();
    ws2_config config{};
    void *instance = nullptr;
    std::unique_ptr<TextureCloud> direct; // drives the DSP struct itself, to read its state
    float rows[2][kMaxChannels][kMaxFrames]{};
    float *out_rows[2][kMaxChannels]{};
    const float *in_rows[4][1]{};
    ws2_signal inputs[4]{};
    float values[COUNT]{};
    const float *param_rows[COUNT]{};
    ws2_signal params[COUNT]{};
    ws2_signal_out outputs[2]{};
    ws2_process ctx{};
    explicit Rig(double rate = kCoreRate, uint32_t channels = 1, bool use_direct = false) {
        config = ws2_config{sizeof(config), rate, kMaxFrames, kMaxChannels, kSeed, nullptr, 0};
        ws2_memory memory{sizeof(memory), 0, 0, 0};
        REQUIRE(d->memory_requirements(&config, &memory) == WS2_OK && memory.large_bytes >= kLargeBytes + kSmallBytes);
        if (use_direct) {
            direct = std::make_unique<TextureCloud>();
            REQUIRE(direct->prepare(ws::Setup{config, host}));
            direct->reset();
        } else {
            instance = d->create(&host);
            REQUIRE(instance && d->prepare(instance, &config, &host) == WS2_OK);
        }
        REQUIRE(arena.used <= memory.fast_bytes + memory.large_bytes + 4096);
        for (uint32_t p = 0; p < 2; ++p) {
            for (uint32_t c = 0; c < kMaxChannels; ++c) out_rows[p][c] = rows[p][c];
            outputs[p] = {sizeof(ws2_signal_out), out_rows[p], 1, 0, kMaxChannels};
        }
        for (uint32_t p = 0; p < COUNT; ++p) {
            values[p] = TextureCloud::params[p].initial;
            param_rows[p] = &values[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = rate;
        ctx.channels = channels;
        ctx.input_count = 4;
        ctx.output_count = 2;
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
    Rig &set(const Controls &c) {
        set(MODE, float(c.mode)).set(QUALITY, float(c.quality)).set(POSITION, c.position).set(SIZE, c.size);
        set(PITCH, c.pitch).set(DENSITY, c.density).set(TEXTURE, c.texture).set(MIX, c.mix);
        return set(SPREAD, c.spread).set(FEEDBACK, c.feedback).set(REVERB, c.reverb).set(FREEZE, c.freeze ? 1.f : 0.f);
    }
    void reset() {
        allocation_watch::Scope watch;
        if (direct) direct->reset(); else d->reset(instance);
        REQUIRE(watch.allocations() == 0);
    }
    uint32_t latency() const { return direct ? direct->latency_frames() : d->latency_frames(instance); }
    static void bind(ws2_signal &s, const float *&row, const Samples *source, size_t pos, uint32_t n,
                     uint32_t connected = WS2_CONNECTED) {
        if (!source) {
            s = {sizeof(ws2_signal), nullptr, 0, 0};
            return;
        }
        row = source->data() + pos;
        s = {sizeof(ws2_signal), &row, 1, connected | (n == 1 ? WS2_CONSTANT : 0u)};
    }
    // Runs `frames` frames in host blocks of `block`; per_block runs after every block.
    template <class After>
    Stereo run(const Drive &drive, size_t frames, uint32_t block, After &&per_block) {
        REQUIRE(drive.l && drive.l->size() >= frames && block > 0 && block <= kMaxFrames);
        Stereo result;
        result.l.reserve(frames);
        result.r.reserve(frames);
        for (size_t pos = 0; pos < frames; pos += block) {
            const uint32_t n = uint32_t(std::min<size_t>(block, frames - pos));
            bind(inputs[0], in_rows[0][0], drive.l, pos, n);
            bind(inputs[1], in_rows[1][0], drive.r, pos, n);
            bind(inputs[2], in_rows[2][0], drive.freeze, pos, n);
            bind(inputs[3], in_rows[3][0], drive.trigger, pos, n);
            for (uint32_t p = 0; p < COUNT; ++p) {
                if (drive.rows[p]) {
                    param_rows[p] = drive.rows[p]->data() + pos;
                    params[p].flags = n == 1 ? WS2_CONSTANT : 0u;
                } else {
                    param_rows[p] = &values[p];
                    params[p].flags = WS2_CONSTANT;
                }
            }
            ctx.frames = n;
            int status = WS2_OK;
            {
                allocation_watch::Scope watch;
                if (direct) {
                    ws::Block b(ctx);
                    direct->process(b);
                } else {
                    status = d->process(instance, &ctx);
                }
                REQUIRE(watch.allocations() == 0);
            }
            REQUIRE(status == WS2_OK && outputs[0].channels == 1 && outputs[1].channels == 1);
            REQUIRE(!(outputs[0].flags & WS2_CONSTANT) && !(outputs[1].flags & WS2_CONSTANT));
            for (uint32_t i = 0; i < n; ++i) {
                REQUIRE(std::isfinite(rows[0][0][i]) && std::isfinite(rows[1][0][i]));
                result.l.push_back(rows[0][0][i]);
                result.r.push_back(rows[1][0][i]);
            }
            ctx.frame_position += n;
            per_block(pos + n);
        }
        return result;
    }
    Stereo run(const Drive &drive, size_t frames, uint32_t block) {
        return run(drive, frames, block, [](size_t) {});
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

// Stereo VCO-like plucks: a new note every 0.5 s, exponential decay, slightly detuned right.
Stereo pluck(double rate, double seconds) {
    constexpr double pi = 3.14159265358979323846;
    constexpr double notes[6] = {220., 330., 261.63, 392., 196., 293.66};
    const size_t n = size_t(std::llround(rate * seconds));
    Stereo x;
    x.l.resize(n);
    x.r.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const double t = double(i) / rate;
        const size_t note = size_t(t / .5);
        const double tn = t - double(note) * .5, f = notes[note % 6];
        const double env = std::exp(-6. * tn);
        x.l[i] = float(env * (.45 * std::sin(2. * pi * f * tn) + .12 * std::sin(2. * pi * 2.01 * f * tn)));
        x.r[i] = float(env * (.45 * std::sin(2. * pi * f * 1.004 * tn + .3) + .1 * std::sin(2. * pi * 3.02 * f * tn)));
    }
    return x;
}
Samples gate(double rate, double seconds, std::initializer_list<std::pair<double, double>> spans) {
    Samples g(size_t(std::llround(rate * seconds)), 0.f);
    for (const auto &[from, to] : spans)
        for (size_t i = size_t(std::llround(from * rate)); i < std::min(g.size(), size_t(std::llround(to * rate))); ++i) g[i] = 1.f;
    return g;
}
Samples freeze_gate(double rate, double seconds) { return gate(rate, seconds, {{2.5, 3.5}}); }
Samples trigger_gate(double rate, double seconds) {
    return gate(rate, seconds, {{1., 1.005}, {1.75, 1.755}, {4.2, 4.205}, {5.1, 5.105}});
}
uint64_t fnv1a(const std::vector<int16_t> &pcm) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (int16_t v : pcm) {
        const uint16_t u = uint16_t(v);
        for (uint8_t byte : {uint8_t(u & 0xff), uint8_t(u >> 8)}) {
            h ^= byte;
            h *= 0x100000001b3ull;
        }
    }
    return h;
}
bool same(const Samples &a, const Samples &b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0);
}
bool same(const Stereo &a, const Stereo &b) { return same(a.l, b.l) && same(a.r, b.r); }
double rms(const Samples &s, size_t from, size_t to) {
    double e = 0;
    for (size_t i = from; i < to; ++i) e += double(s[i]) * s[i];
    return std::sqrt(e / double(to - from));
}

// GranularProcessor driven directly at 32 kHz, the way the firmware test harness does, without
// the adapter's Core: zeroed storage, the same buffer sizes, seed and int16 conversion, Init then
// Prepare, then Process and Prepare every 32 frames with controls read at each block's first frame.
struct Oracle {
    std::vector<uint8_t> large = std::vector<uint8_t>(kLargeBytes), small = std::vector<uint8_t>(kSmallBytes);
    std::vector<unsigned char> storage = std::vector<unsigned char>(sizeof(clouds::GranularProcessor) + 16, 0);
    clouds::GranularProcessor *processor = nullptr;
    uint32_t rng = rng_seed(kSeed);
    Oracle() {
        void *aligned = storage.data() + (16 - reinterpret_cast<uintptr_t>(storage.data()) % 16) % 16;
        RngScope scope(rng);
        processor = new (aligned) clouds::GranularProcessor();
        processor->Init(large.data(), kLargeBytes, small.data(), kSmallBytes);
        processor->Prepare();
    }
    ~Oracle() { processor->~GranularProcessor(); }
    std::vector<int16_t> run(const Controls &setting, const Stereo &x, const Samples &freeze, const Samples &trigger) {
        std::vector<int16_t> pcm;
        const size_t n = x.l.size() / kBlock * kBlock;
        pcm.reserve(2 * n);
        clouds::ShortFrame in[kBlock], out[kBlock];
        bool high = false, latched = false;
        for (size_t start = 0; start < n; start += kBlock) {
            for (uint32_t j = 0; j < kBlock; ++j) {
                const size_t i = start + j;
                const bool now = trigger[i] >= kGateHigh;
                if (now && !high) latched = true;
                high = now;
                if (j == 0) {
                    processor->set_playback_mode(static_cast<clouds::PlaybackMode>(setting.mode));
                    processor->set_quality(setting.quality);
                    clouds::Parameters &p = *processor->mutable_parameters();
                    p.position = setting.position;
                    p.size = setting.size;
                    p.pitch = setting.pitch;
                    p.density = setting.density;
                    p.texture = setting.texture;
                    p.dry_wet = setting.mix;
                    p.stereo_spread = setting.spread;
                    p.feedback = setting.feedback;
                    p.reverb = setting.reverb;
                    p.freeze = setting.freeze || freeze[i] >= kGateHigh;
                    p.trigger = latched;
                    p.gate = high;
                    latched = false;
                }
                in[j].l = to_short(x.l[i]);
                in[j].r = to_short(x.r[i]);
            }
            RngScope scope(rng);
            processor->Process(in, out, kBlock);
            processor->Prepare();
            for (const auto &f : out) {
                pcm.push_back(f.l);
                pcm.push_back(f.r);
            }
        }
        return pcm;
    }
};

Controls setting(int mode, int which) {
    Controls c;
    c.mode = mode;
    if (which == 0) {
        c.position = .3f; c.size = .5f; c.pitch = 0.f; c.density = .7f; c.texture = .5f;
        c.mix = .7f; c.spread = .5f; c.feedback = 0.f; c.reverb = .3f; c.quality = 0;
    } else if (which == 1) {
        c.position = .7f; c.size = .2f; c.pitch = 7.f; c.density = .3f; c.texture = .8f;
        c.mix = 1.f; c.spread = 1.f; c.feedback = .4f; c.reverb = .6f; c.quality = 1;
    } else {
        c.position = .5f; c.size = .9f; c.pitch = -12.f; c.density = .9f; c.texture = .2f;
        c.mix = .5f; c.spread = .2f; c.feedback = .8f; c.reverb = .1f; c.quality = 2;
    }
    return c;
}

void test_oracle() {
    const double seconds = 6.;
    const Stereo x = pluck(kCoreRate, seconds);
    const Samples freeze = freeze_gate(kCoreRate, seconds), trigger = trigger_gate(kCoreRate, seconds);
    std::printf("sizeof(GranularProcessor) = %zu\n", sizeof(clouds::GranularProcessor));
    for (int mode = 0; mode < 4; ++mode) {
        for (int which = 0; which < 3; ++which) {
            const Controls c = setting(mode, which);
            Oracle oracle;
            const std::vector<int16_t> pcm = oracle.run(c, x, freeze, trigger);
            Rig rig(kCoreRate);
            rig.set(c);
            REQUIRE(rig.latency() == kBlock);
            Drive drive{&x.l, &x.r, &freeze, &trigger, {}};
            const Stereo y = rig.run(drive, x.l.size(), 128);
            size_t mismatches = 0, active = 0;
            for (size_t i = 0; i < y.l.size(); ++i) {
                const float el = i < kBlock ? 0.f : to_float(pcm[2 * (i - kBlock)]);
                const float er = i < kBlock ? 0.f : to_float(pcm[2 * (i - kBlock) + 1]);
                if (std::memcmp(&el, &y.l[i], 4) || std::memcmp(&er, &y.r[i], 4)) ++mismatches;
                if (el != 0.f) ++active;
            }
            std::printf("oracle mode %d setting %d: fnv1a64 %016" PRIx64 " mismatches %zu non-zero %.0f%%\n", mode, which, fnv1a(pcm),
                        mismatches, 100. * double(active) / double(y.l.size()));
            REQUIRE(mismatches == 0 && active > y.l.size() / 100);
        }
    }
    std::puts("PASS oracle: 12 cases bit-identical at 32 kHz");
}

void test_block_independence() {
    for (double rate : {32000., 48000.}) {
        const double seconds = 3.;
        const Stereo x = pluck(rate, seconds);
        const Samples freeze = gate(rate, seconds, {{1.2, 1.6}}), trigger = gate(rate, seconds, {{.4, .401}, {2.2, 2.25}});
        Samples position(x.l.size()), mode(x.l.size());
        for (size_t i = 0; i < position.size(); ++i) {
            position[i] = float(i) / float(position.size());
            mode[i] = double(i) / rate < 1.5 ? 0.f : 3.f;
        }
        Drive drive{&x.l, &x.r, &freeze, &trigger, {}};
        drive.rows[POSITION] = &position;
        drive.rows[MODE] = &mode;
        Stereo first;
        for (uint32_t block : {16u, 17u, 48u, 128u, 512u}) {
            Rig rig(rate);
            const Stereo y = rig.run(drive, x.l.size(), block);
            if (block == 16) first = y;
            else REQUIRE(same(first, y));
        }
        REQUIRE(rms(first.l, first.l.size() / 2, first.l.size()) > 1e-3);
    }
    std::puts("PASS block independence: blocks 16/17/48/128/512 at 32 and 48 kHz");
}

void test_rates_and_latency() {
    for (double rate : {32000., 44100., 48000., 96000.}) {
        Rig rig(rate);
        const uint32_t latency = rig.latency();
        // Dry path only: an impulse comes out `latency` frames later (Mix 0 passes the input).
        Samples impulse(size_t(rate * .5), 0.f);
        impulse[2000] = .5f;
        rig.set(MIX, 0.f).set(REVERB, 0.f);
        Drive dry{&impulse, &impulse, nullptr, nullptr, {}};
        const Stereo y = rig.run(dry, impulse.size(), 256);
        size_t peak = 0;
        for (size_t i = 0; i < y.l.size(); ++i)
            if (std::abs(y.l[i]) > std::abs(y.l[peak])) peak = i;
        const long measured = long(peak) - 2000;
        REQUIRE(std::abs(measured - long(latency)) <= 1);
        // Every mode at this rate: finite (checked per block), bounded and audible.
        const Stereo x = pluck(rate, 2.);
        for (int mode = 0; mode < 4; ++mode) {
            Rig moded(rate);
            moded.set(setting(mode, 0));
            Drive drive{&x.l, &x.r, nullptr, nullptr, {}};
            const Stereo out = moded.run(drive, x.l.size(), 256);
            for (size_t i = 0; i < out.l.size(); ++i) REQUIRE(std::abs(out.l[i]) <= 1.5f && std::abs(out.r[i]) <= 1.5f);
            REQUIRE(rms(out.l, out.l.size() / 4, out.l.size()) > 1e-3 && rms(out.r, out.r.size() / 4, out.r.size()) > 1e-3);
        }
        std::printf("rate %.0f Hz: latency %u frames (%.2f ms), measured %ld\n", rate, latency, 1000. * latency / rate, measured);
    }
    std::puts("PASS rates 32/44.1/48/96 kHz: finite, bounded, latency as declared");
}

void test_reset_and_state() {
    for (double rate : {32000., 48000.}) {
        const Stereo x = pluck(rate, 2.);
        const Samples trigger = gate(rate, 2., {{.3, .31}});
        Drive drive{&x.l, &x.r, nullptr, &trigger, {}};
        Rig used(rate), fresh(rate);
        used.set(setting(3, 1));
        fresh.set(setting(3, 1));
        used.run(drive, x.l.size(), 128);
        used.reset();
        REQUIRE(same(used.run(drive, x.l.size(), 128), fresh.run(drive, x.l.size(), 128)));
        const Bytes state = used.save();
        REQUIRE(state.size() == 4 && state == fresh.save());
        REQUIRE(used.load(state) == WS2_OK);
        Rig again(rate);
        again.set(setting(3, 1));
        REQUIRE(same(used.run(drive, x.l.size(), 128), again.run(drive, x.l.size(), 128)));
        Bytes bad;
        for (uint8_t v : {2, 0, 0, 0}) bad.push_back(v);
        REQUIRE(used.load(bad) == WS2_UNSUPPORTED);
    }
    std::puts("PASS reset equivalence; loading state resets");
}

void test_edges() {
    const size_t frames = 4096;
    Samples silence(frames, 0.f), trigger(frames, 0.f), freeze(frames, 0.f);
    for (size_t i = 40; i < 300; ++i) trigger[i] = 1.f;
    for (size_t i = 1000; i < 2000; ++i) freeze[i] = 1.f;
    Rig rig(kCoreRate, 1, true);
    Drive drive{&silence, &silence, &freeze, &trigger, {}};
    uint32_t triggers = 0;
    rig.run(drive, frames, 1, [&](size_t done) {
        const size_t i = done - 1;
        if (i % kBlock) return; // a capture happens at each core block's first frame
        const Controls &c = rig.direct->controls;
        if (c.trigger) {
            ++triggers;
            REQUIRE(i == 64); // the edge at 40 is held for the next block, then cleared
        }
        REQUIRE(c.gate == (i >= 40 && i < 300));
        REQUIRE(c.freeze == (i >= 1000 && i < 2000));
    });
    REQUIRE(triggers == 1);
    // The gate level reaches upstream's parameters (spectral glitch reads it).
    const Core &core = rig.direct->core;
    REQUIRE(!core.gate() && !core.trigger() && !core.frozen());
    // Freeze parameter OR gate, and re-asserted after a re-lay clears it.
    Rig held(kCoreRate, 1, true);
    held.set(FREEZE, 1.f);
    Samples quality(frames, 0.f);
    for (size_t i = 2048; i < frames; ++i) quality[i] = 1.f;
    Drive relay{&silence, &silence, nullptr, nullptr, {}};
    relay.rows[QUALITY] = &quality;
    held.run(relay, frames, kBlock, [&](size_t done) {
        REQUIRE(held.direct->controls.freeze);
        // Only the quality-switch block's Prepare clears freeze; the next block sets it again.
        REQUIRE(held.direct->core.frozen() == (done != 2048 + kBlock));
    });
    REQUIRE(held.direct->core.frozen() && held.direct->core.quality() == 1);
    std::puts("PASS edges: trigger one block, gate level, freeze param OR gate, re-asserted after re-lay");
}

void test_poly_and_unpatched() {
    const Stereo x = pluck(48000., 1.);
    Drive drive{&x.l, &x.r, nullptr, nullptr, {}};
    Rig one(48000., 1), sixteen(48000., 16);
    REQUIRE(same(one.run(drive, x.l.size(), 128), sixteen.run(drive, x.l.size(), 128)));
    // Unpatched right reads left.
    Drive mono{&x.l, nullptr, nullptr, nullptr, {}}, doubled{&x.l, &x.l, nullptr, nullptr, {}};
    Rig a(48000.), b(48000.);
    REQUIRE(same(a.run(mono, x.l.size(), 128), b.run(doubled, x.l.size(), 128)));
    std::puts("PASS poly 1/16-channel contexts give one stereo voice; unpatched right reads left");
}

void test_mode_quality_coverage() {
    const double seconds = 2.5;
    const Stereo x = pluck(kCoreRate, seconds);
    for (int quality = 0; quality < 4; ++quality) {
        Samples mode(x.l.size()), q(x.l.size());
        const int sequence[5] = {0, 1, 2, 3, 0};
        for (size_t i = 0; i < mode.size(); ++i) {
            mode[i] = float(sequence[std::min<size_t>(4, i / 16000)]);
            q[i] = float(i < 4000 ? (quality + 1) % 4 : quality); // a quality switch too
        }
        Rig rig(kCoreRate);
        rig.set(MIX, .5f);
        Drive drive{&x.l, &x.r, nullptr, nullptr, {}};
        drive.rows[MODE] = &mode;
        drive.rows[QUALITY] = &q;
        const Stereo y = rig.run(drive, x.l.size(), 100);
        for (size_t s : {size_t(4000), size_t(16000), size_t(32000), size_t(48000), size_t(64000)}) {
            // The switch block's Process outputs silence; it leaves the FIFO one block later.
            for (size_t i = s + kBlock; i < s + 2 * kBlock; ++i) REQUIRE(y.l[i] == 0.f && y.r[i] == 0.f);
            REQUIRE(rms(y.l, s + 2 * kBlock, s + 2 * kBlock + 512) > 1e-4);
            REQUIRE(rms(y.l, s - kBlock, s + kBlock) > 1e-4);
        }
    }
    std::puts("PASS coverage: every mode and quality, mid-stream switches give one silent block then audio");
}

void test_relay_cost() {
    // Printed only. A re-laying Prepare runs after the switch block's (silent) Process.
    Rig rig(kCoreRate, 1, true);
    Core &core = rig.direct->core;
    uint32_t &rng = rig.direct->rng;
    Frame16 in[kBlock]{}, out[kBlock]{};
    uint32_t noise = 1;
    using clock = std::chrono::steady_clock;
    auto block = [&](const Controls &c) {
        for (auto &f : in) {
            noise = noise * 1664525u + 1013904223u;
            f.l = f.r = int16_t(noise >> 18);
        }
        const auto t0 = clock::now();
        core.run(rng, c, in, out);
        return std::chrono::duration<double, std::micro>(clock::now() - t0).count();
    };
    auto mean = [&](const Controls &c, int count) {
        double total = 0;
        for (int i = 0; i < count; ++i) total += block(c);
        return total / count;
    };
    Controls granular = setting(0, 0), spectral = setting(3, 0), mono = setting(0, 0);
    mono.quality = 1;
    mean(granular, 200);
    const double normal = mean(granular, 400), spectral_normal = (mean(spectral, 200), mean(spectral, 400));
    double to_spectral = 0, quality = 0, after = 0;
    constexpr int kTrials = 10;
    for (int t = 0; t < kTrials; ++t) {
        mean(granular, 100);
        to_spectral += block(spectral);
        for (int i = 0; i < 32; ++i) after = std::max(after, block(spectral));
        mean(granular, 100);
        quality += block(mono);
    }
    to_spectral /= kTrials;
    quality /= kTrials;
    std::printf("CPU per 32-frame block: granular %.1f us, spectral %.1f us; switch to spectral %.1f us (x%.2f of granular), "
                "worst of the next 32 spectral blocks %.1f us (x%.2f); quality change %.1f us (x%.2f)\n",
                normal, spectral_normal, to_spectral, to_spectral / normal, after, after / normal, quality, quality / normal);
}

// Mode 4 oracle, module side: the Shimmer stage (mapping + Oliverb) on the shared stimulus. The
// abi2_texture_cloud_oliverb_oracle test compares these lines with texture_cloud_oliverb_reference.
int oliverb_hashes() {
    for (int which = 0; which < oracle::kCases; ++which) {
        std::vector<uint16_t> buffer(kReverbWords);
        Shimmer shimmer;
        shimmer.attach(buffer.data());
        uint32_t rng = oracle::rng();
        shimmer.init(rng);
        const oracle::Result r = oracle::run(which, [&](const Controls &c, FrameF *io, size_t n) { shimmer.process(rng, c, io, n); });
        if (!(r.rms > 1e-3)) {
            std::printf("oliverb %s silent\n", oracle::name(which));
            return 1;
        }
        oracle::print(which, r);
    }
    return 0;
}

Controls shimmer_setting() {
    Controls c; // the demo's settings
    c.mode = kShimmerMode;
    c.position = .1f; c.size = .8f; c.pitch = 12.f; c.density = .75f; c.texture = .45f;
    c.spread = .8f; c.feedback = .3f; c.reverb = .3f; c.mix = .6f;
    return c;
}

void test_shimmer_rates() {
    for (double rate : {32000., 44100., 48000., 96000.}) {
        const double seconds = 3.;
        const Stereo x = pluck(rate, seconds);
        const Samples freeze = gate(rate, seconds, {{2., 2.6}});
        Rig rig(rate);
        rig.set(shimmer_setting());
        Drive drive{&x.l, &x.r, &freeze, nullptr, {}};
        const Stereo y = rig.run(drive, x.l.size(), 256); // finite and allocation-free per block
        float peak = 0.f;
        bool differ = false;
        for (size_t i = 0; i < y.l.size(); ++i) {
            peak = std::max({peak, std::abs(y.l[i]), std::abs(y.r[i])});
            differ = differ || y.l[i] != y.r[i];
        }
        REQUIRE(peak <= 1.5f && differ);
        REQUIRE(rms(y.l, y.l.size() / 4, y.l.size()) > 1e-3 && rms(y.r, y.r.size() / 4, y.r.size()) > 1e-3);
        // Frozen: the tail holds with no new input.
        REQUIRE(rms(y.l, size_t(2.3 * rate), size_t(2.6 * rate)) > 1e-3);
        std::printf("shimmer at %.0f Hz: peak %.3f, rms L %.4f R %.4f\n", rate, peak, rms(y.l, 0, y.l.size()), rms(y.r, 0, y.r.size()));
    }
    std::puts("PASS shimmer 32/44.1/48/96 kHz: finite, bounded, audible, stereo, freeze holds");
}

void test_shimmer_block_independence() {
    for (double rate : {32000., 48000.}) {
        const double seconds = 3.;
        const Stereo x = pluck(rate, seconds);
        const Samples freeze = gate(rate, seconds, {{1.8, 2.4}});
        Samples position(x.l.size()), pitch(x.l.size());
        for (size_t i = 0; i < position.size(); ++i) {
            position[i] = float(i) / float(position.size());
            pitch[i] = double(i) / rate < 1.2 ? 0.f : 12.f;
        }
        Drive drive{&x.l, &x.r, &freeze, nullptr, {}};
        drive.rows[POSITION] = &position;
        drive.rows[PITCH] = &pitch;
        Stereo first;
        for (uint32_t block : {16u, 17u, 48u, 128u, 512u}) {
            Rig rig(rate);
            rig.set(shimmer_setting());
            const Stereo y = rig.run(drive, x.l.size(), block);
            if (block == 16) first = y;
            else REQUIRE(same(first, y));
        }
        REQUIRE(rms(first.l, first.l.size() / 2, first.l.size()) > 1e-3);
    }
    std::puts("PASS shimmer block independence: blocks 16/17/48/128/512 at 32 and 48 kHz");
}

void test_shimmer_switches() {
    // 3 -> 4 -> 0 mid-stream (and 0 -> 4 -> 0, where the Clouds processor's own mode does not change):
    // one silent block at each switch into or out of mode 4, then audio.
    const double seconds = 3.;
    const Stereo x = pluck(kCoreRate, seconds);
    for (const auto &sequence : {std::array<int, 3>{3, 4, 0}, std::array<int, 3>{0, 4, 0}}) {
        Samples mode(x.l.size());
        for (size_t i = 0; i < mode.size(); ++i) mode[i] = float(sequence[std::min<size_t>(2, i / 32000)]);
        Rig rig(kCoreRate);
        rig.set(MIX, .5f);
        Drive drive{&x.l, &x.r, nullptr, nullptr, {}};
        drive.rows[MODE] = &mode;
        const Stereo y = rig.run(drive, x.l.size(), 100);
        for (size_t s : {size_t(32000), size_t(64000)}) {
            for (size_t i = s + kBlock; i < s + 2 * kBlock; ++i) REQUIRE(y.l[i] == 0.f && y.r[i] == 0.f);
            REQUIRE(rms(y.l, s - kBlock, s + kBlock) > 1e-4);
            REQUIRE(rms(y.l, s + 2 * kBlock, s + 2 * kBlock + 512) > 1e-4);
            size_t silent = 0; // exactly one silent block
            for (size_t i = s; i < s + 6 * kBlock; ++i) silent += y.l[i] == 0.f && y.r[i] == 0.f;
            REQUIRE(silent < 2 * kBlock);
        }
    }
    std::puts("PASS shimmer switches 3->4->0 and 0->4->0: one silent block each way, then audio");
}

void test_old_patch_parameters() {
    // The version-1 table before mode 4: ids, order, ranges, defaults and flags. Only mode's maximum
    // widened (3 -> 4), so values saved with modes 0-3 load unchanged (and the 12 oracle hashes hold).
    struct Row { const char *id; float low, high, initial; };
    const Row v1[COUNT] = {{"mode", 0, 3, 0},       {"position", 0, 1, .5f}, {"size", 0, 1, .5f},
                           {"pitch", -24, 24, 0},   {"density", 0, 1, .7f},  {"texture", 0, 1, .5f},
                           {"mix", 0, 1, .5f},      {"spread", 0, 1, .5f},   {"feedback", 0, 1, 0},
                           {"reverb", 0, 1, .3f},   {"freeze", 0, 1, 0},     {"quality", 0, 3, 0}};
    REQUIRE(TextureCloud::info.version == 1);
    for (uint32_t p = 0; p < COUNT; ++p) {
        const ws2_param &d = TextureCloud::params[p];
        REQUIRE(std::strcmp(d.id, v1[p].id) == 0 && d.minimum == v1[p].low && d.initial == v1[p].initial);
        REQUIRE(d.maximum == (p == MODE ? 4.f : v1[p].high));
    }
    // Saved mode values 0-3 reach the core unchanged; 4 is Shimmer.
    for (int mode = 0; mode <= kShimmerMode; ++mode) {
        Rig rig(kCoreRate, 1, true);
        rig.set(MODE, float(mode));
        Samples silence(kBlock, 0.f);
        Drive drive{&silence, &silence, nullptr, nullptr, {}};
        rig.run(drive, kBlock, kBlock);
        REQUIRE(rig.direct->controls.mode == mode && rig.direct->core.shimmer_active() == (mode == kShimmerMode));
    }
    std::puts("PASS old patches: v1 parameter table unchanged but for mode's maximum; modes 0-3 map as before");
}

void test_shimmer_switch_cost() {
    // Printed only: the block that enters mode 4 (silent; Oliverb Init and the buffer clears) and the
    // worst of the next 32 Shimmer blocks, against a Granular block.
    Rig rig(kCoreRate, 1, true);
    Core &core = rig.direct->core;
    uint32_t &rng = rig.direct->rng;
    Frame16 in[kBlock]{}, out[kBlock]{};
    uint32_t noise = 1;
    using clock = std::chrono::steady_clock;
    auto block = [&](const Controls &c) {
        for (auto &f : in) {
            noise = noise * 1664525u + 1013904223u;
            f.l = f.r = int16_t(noise >> 18);
        }
        const auto t0 = clock::now();
        core.run(rng, c, in, out);
        return std::chrono::duration<double, std::micro>(clock::now() - t0).count();
    };
    auto mean = [&](const Controls &c, int count) {
        double total = 0;
        for (int i = 0; i < count; ++i) total += block(c);
        return total / count;
    };
    const Controls granular = setting(0, 0), shimmer = shimmer_setting();
    mean(granular, 200);
    const double normal = mean(granular, 400);
    double enter = 0, after = 0, leave = 0, steady = 0;
    constexpr int kTrials = 10;
    for (int t = 0; t < kTrials; ++t) {
        mean(granular, 100);
        enter += block(shimmer);
        for (int i = 0; i < 32; ++i) after = std::max(after, block(shimmer));
        steady += mean(shimmer, 100);
        leave += block(granular);
    }
    enter /= kTrials;
    leave /= kTrials;
    steady /= kTrials;
    std::printf("CPU per 32-frame block: granular %.1f us, shimmer %.1f us; switch into shimmer %.1f us (x%.2f of granular), "
                "worst of the next 32 shimmer blocks %.1f us (x%.2f); switch out %.1f us (x%.2f)\n",
                normal, steady, enter, enter / normal, after, after / normal, leave, leave / normal);
}
} // namespace

int main(int argc, char **argv) {
    if (argc > 1 && std::strcmp(argv[1], "--oliverb-hashes") == 0) return oliverb_hashes();
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_oracle();
    test_block_independence();
    test_rates_and_latency();
    test_reset_and_state();
    test_edges();
    test_poly_and_unpatched();
    test_mode_quality_coverage();
    test_relay_cost();
    test_shimmer_rates();
    test_shimmer_block_independence();
    test_shimmer_switches();
    test_old_patch_parameters();
    test_shimmer_switch_cost();
    std::puts("abi2_texture_cloud_tests passed");
}
