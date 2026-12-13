// SPDX-License-Identifier: GPL-3.0-only
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "rng_scope.hpp" // before upstream headers: the oracle drives Strummer and Part itself
#include "rings/dsp/part.h"
#include "rings/dsp/string_synth_part.h"
#include "rings/dsp/strummer.h"
#include "dsp.h"
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

using namespace modal_resonator;
namespace {
constexpr uint32_t kMaxFrames = 512, kMaxChannels = 16;
constexpr uint64_t kSeed = 42;
constexpr double kRate = 48000.;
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

// What drives one run: the four inputs (nullptr = unpatched) and optional per-frame parameter rows.
struct Drive {
    const Samples *in = nullptr, *strum = nullptr, *pitch = nullptr, *fm = nullptr;
    std::array<const Samples *, COUNT> rows{};
};

struct Rig {
    Arena arena;
    ws2_host host{sizeof(host), &arena, arena_alloc};
    const ws2_descriptor *d = ws::Module<ModalResonator>::descriptor();
    ws2_config config{};
    void *instance = nullptr;
    std::unique_ptr<ModalResonator> direct; // drives the DSP struct itself, to read its state
    float rows[2][kMaxChannels][kMaxFrames]{};
    float *out_rows[2][kMaxChannels]{};
    const float *in_rows[4][1]{};
    ws2_signal inputs[4]{};
    float values[COUNT]{};
    const float *param_rows[COUNT]{};
    ws2_signal params[COUNT]{};
    ws2_signal_out outputs[2]{};
    ws2_process ctx{};
    explicit Rig(double rate = kRate, uint32_t channels = 1, bool use_direct = false) {
        config = ws2_config{sizeof(config), rate, kMaxFrames, kMaxChannels, kSeed, nullptr, 0};
        ws2_memory memory{sizeof(memory), 0, 0, 0};
        REQUIRE(d->memory_requirements(&config, &memory) == WS2_OK && memory.large_bytes >= Core::storage_bytes());
        if (use_direct) {
            direct = std::make_unique<ModalResonator>();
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
            values[p] = ModalResonator::params[p].initial;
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
    void reset() {
        allocation_watch::Scope watch;
        if (direct) direct->reset(); else d->reset(instance);
        REQUIRE(watch.allocations() == 0);
    }
    uint32_t latency() const { return direct ? direct->latency_frames() : d->latency_frames(instance); }
    static void bind(ws2_signal &s, const float *&row, const Samples *source, size_t pos, uint32_t n) {
        if (!source) {
            s = {sizeof(ws2_signal), nullptr, 0, 0};
            return;
        }
        row = source->data() + pos;
        s = {sizeof(ws2_signal), &row, 1, WS2_CONNECTED | (n == 1 ? WS2_CONSTANT : 0u)};
    }
    // Runs `frames` frames in host blocks of `block`; per_block runs after every block.
    template <class After>
    Stereo run(const Drive &drive, size_t frames, uint32_t block, After &&per_block) {
        REQUIRE(block > 0 && block <= kMaxFrames);
        for (const Samples *s : {drive.in, drive.strum, drive.pitch, drive.fm}) REQUIRE(!s || s->size() >= frames);
        Stereo result;
        result.l.reserve(frames);
        result.r.reserve(frames);
        for (size_t pos = 0; pos < frames; pos += block) {
            const uint32_t n = uint32_t(std::min<size_t>(block, frames - pos));
            bind(inputs[0], in_rows[0][0], drive.in, pos, n);
            bind(inputs[1], in_rows[1][0], drive.strum, pos, n);
            bind(inputs[2], in_rows[2][0], drive.pitch, pos, n);
            bind(inputs[3], in_rows[3][0], drive.fm, pos, n);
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

size_t frames_for(double rate, double seconds) { return size_t(std::llround(rate * seconds)); }
// Gate high for `width` seconds every `period` seconds, from `first`.
Samples gates(double rate, double seconds, double first, double period, double width = .01) {
    Samples g(frames_for(rate, seconds), 0.f);
    for (double t = first; t < seconds; t += period)
        for (size_t i = frames_for(rate, t); i < std::min(g.size(), frames_for(rate, t + width)); ++i) g[i] = 1.f;
    return g;
}
// A held value per span: values[k] from times[k] on.
Samples steps(double rate, double seconds, std::initializer_list<std::pair<double, float>> spans) {
    Samples s(frames_for(rate, seconds), 0.f);
    for (const auto &[from, value] : spans)
        for (size_t i = frames_for(rate, from); i < s.size(); ++i) s[i] = value;
    return s;
}
// Decaying noise bursts (plucks) every `period` seconds, from `first`.
Samples bursts(double rate, double seconds, double first, double period) {
    Samples x(frames_for(rate, seconds), 0.f);
    uint32_t noise = 12345;
    for (double t = first; t < seconds; t += period) {
        const size_t from = frames_for(rate, t);
        for (size_t i = from; i < std::min(x.size(), from + frames_for(rate, .03)); ++i) {
            noise = noise * 1664525u + 1013904223u;
            const double env = std::exp(-double(i - from) / (rate * .006));
            x[i] = float(.6 * env * (double(int32_t(noise)) / 2147483648.));
        }
    }
    return x;
}
Samples sine(double rate, double seconds, double hz, double amplitude) {
    Samples x(frames_for(rate, seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = float(amplitude * std::sin(2. * 3.14159265358979323846 * hz * double(i) / rate));
    return x;
}
uint64_t fnv1a(const Samples &l, const Samples &r) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < l.size(); ++i)
        for (float v : {l[i], r[i]}) {
            uint32_t u;
            std::memcpy(&u, &v, 4);
            for (int k = 0; k < 4; ++k) {
                h ^= (u >> (8 * k)) & 0xffu;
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
    to = std::min(to, s.size());
    double e = 0;
    for (size_t i = from; i < to; ++i) e += double(s[i]) * s[i];
    return to > from ? std::sqrt(e / double(to - from)) : 0.;
}
double peak(const Samples &s, size_t from, size_t to) {
    double m = 0;
    for (size_t i = from; i < std::min(to, s.size()); ++i) m = std::max(m, double(std::fabs(s[i])));
    return m;
}

// One oracle case: fixed parameters, which inputs are patched, and their signals (48 kHz).
struct Case {
    const char *name;
    int model, polyphony;          // parameter values (polyphony 0..2)
    float frequency = 30.f, structure = .25f, brightness = .5f, damping = .7f, position = .75f, fm_amount = 0.f;
    Samples in, strum, pitch, fm;  // empty = unpatched
    const Samples *structure_row = nullptr;
};

// Strummer + Part (+ StringSynthPart) driven directly, as rings/rings.cc FillBuffer does: zeroed
// storage, Init in firmware order, then per 24-frame block a performance state read at the
// block's last input frame (the adapter's FIFO runs the core there), the noise gate, Process.
// The performance state is computed here from cv_scaler.cc, independently of dsp.h's Scaler.
struct Oracle {
    std::vector<unsigned char> storage = std::vector<unsigned char>(sizeof(rings::Strummer) + sizeof(rings::Part)
                                                                    + sizeof(rings::StringSynthPart) + 256, 0);
    std::vector<uint16_t> reverb = std::vector<uint16_t>(kReverbWords, 0);
    rings::Strummer *strummer = nullptr;
    rings::Part *part = nullptr;
    rings::StringSynthPart *synth = nullptr;
    uint32_t rng = rng_seed(kSeed);
    float in_level = 0.f, fm_cv = 0.f;
    int32_t transpose = 0, chord = 0;
    explicit Oracle(int model, int voices) {
        unsigned char *p = storage.data() + (64 - reinterpret_cast<uintptr_t>(storage.data()) % 64) % 64;
        RngScope scope(rng);
        strummer = new (p) rings::Strummer();
        p += (sizeof(rings::Strummer) + 15) / 16 * 16;
        part = new (p) rings::Part();
        p += (sizeof(rings::Part) + 15) / 16 * 16;
        synth = new (p) rings::StringSynthPart();
        strummer->Init(0.01f, 48000.f / 24.f);
        part->Init(reverb.data());
        synth->Init(reverb.data());
        part->set_polyphony(voices);
        synth->set_polyphony(voices);
        if (model < 6) part->set_model(static_cast<rings::ResonatorModel>(model));
    }
    ~Oracle() {
        synth->~StringSynthPart();
        part->~Part();
        strummer->~Strummer();
    }
    Stereo run(const Case &c, size_t frames) {
        Stereo y;
        y.l.reserve(frames);
        y.r.reserve(frames);
        bool high = false, latched = false;
        float in[24], out[24], aux[24];
        for (size_t start = 0; start + 24 <= frames; start += 24) {
            for (size_t j = 0; j < 24; ++j) {
                const size_t i = start + j;
                const float g = c.strum.empty() ? 0.f : c.strum[i];
                const bool now = g > .5f ? true : (g < .25f ? false : high);
                if (now && !high) latched = true;
                high = now;
                in[j] = c.in.empty() ? 0.f : c.in[i];
            }
            const size_t at = start + 23;
            const float structure = c.structure_row ? (*c.structure_row)[at] : c.structure;
            rings::Patch patch{std::min(structure, .9995f), c.brightness, c.damping, c.position};
            rings::PerformanceState ps{};
            const float fm = (c.fm.empty() ? 0.f : c.fm[at]) * 48.f;
            fm_cv = std::fabs(fm - fm_cv) >= .8f ? fm : fm_cv + .02f * (fm - fm_cv);
            ps.fm = std::max(-48.f, std::min(48.f, fm_cv * c.fm_amount));
            transpose = int32_t(c.frequency + (c.frequency - float(transpose) > 0.f ? -.3f : .3f) + .5f);
            ps.internal_exciter = c.in.empty();
            ps.internal_strum = c.strum.empty();
            ps.internal_note = c.pitch.empty();
            ps.strum = latched;
            latched = false;
            ps.note = ps.internal_note ? 0.f : 12.f * c.pitch[at] + 18.f;
            ps.tonic = 12.f + (ps.internal_note ? c.frequency : float(transpose));
            const float chord_value = structure * 10.f;
            chord = std::max(0, std::min(10, int32_t(chord_value + (chord_value - float(chord) > 0.f ? -.1f : .1f) + .5f)));
            ps.chord = chord;
            RngScope scope(rng);
            if (c.model == 6) {
                strummer->Process(nullptr, 24, &ps);
                synth->Process(ps, patch, in, out, aux, 24);
            } else {
                for (size_t j = 0; j < 24; ++j) {
                    const float error = in[j] * in[j] - in_level;
                    in_level += error * (error > 0.0f ? 0.1f : 0.0001f);
                    in[j] *= in_level <= 0.00003f ? in_level / 0.00003f : 1.f;
                }
                strummer->Process(in, 24, &ps);
                part->Process(ps, patch, in, out, aux, 24);
            }
            for (size_t j = 0; j < 24; ++j) {
                y.l.push_back(std::max(-1.f, std::min(1.f, out[j])));
                y.r.push_back(std::max(-1.f, std::min(1.f, aux[j])));
            }
        }
        return y;
    }
};

Drive drive_for(const Case &c, Rig &rig) {
    rig.set(MODEL, float(c.model)).set(POLYPHONY, float(c.polyphony)).set(FREQUENCY, c.frequency);
    rig.set(STRUCTURE, c.structure).set(BRIGHTNESS, c.brightness).set(DAMPING, c.damping);
    rig.set(POSITION, c.position).set(FM_AMOUNT, c.fm_amount);
    Drive d;
    d.in = c.in.empty() ? nullptr : &c.in;
    d.strum = c.strum.empty() ? nullptr : &c.strum;
    d.pitch = c.pitch.empty() ? nullptr : &c.pitch;
    d.fm = c.fm.empty() ? nullptr : &c.fm;
    d.rows[STRUCTURE] = c.structure_row;
    return d;
}

std::vector<Case> oracle_cases(double seconds) {
    std::vector<Case> cases;
    {
        Case c{"modal, 4 voices, internal exciter, strums every 0.5 s", 0, 2};
        c.strum = gates(kRate, seconds, .1, .5);
        c.fm = sine(kRate, seconds, .3, .5);
        c.fm_amount = .1f;
        cases.push_back(std::move(c));
    }
    {
        Case c{"string, 2 voices, plucked input, onset strums", 2, 1};
        c.in = bursts(kRate, seconds, .2, .45);
        c.brightness = .6f;
        c.position = .3f;
        cases.push_back(std::move(c));
    }
    {
        Case c{"sympathetic strings, 4 voices, note-change strums", 1, 2};
        c.pitch = steps(kRate, seconds, {{0., 0.f}, {.6, 7.f / 12}, {1.3, 3.f / 12}, {2.1, -5.f / 12},
                                         {2.9, 1.f}, {3.6, 1.01f}, {4.4, -1.f}, {5.2, 2.f / 12}});
        c.structure = .4f;
        c.damping = .8f;
        cases.push_back(std::move(c));
    }
    {
        Case c{"chord synth, 2 voices, strums and chord changes", 6, 1};
        c.strum = gates(kRate, seconds, .05, .6, .3);
        c.pitch = steps(kRate, seconds, {{0., 0.f}, {2., 5.f / 12}, {4., -2.f / 12}});
        c.structure = .5f;
        c.brightness = .4f;
        c.damping = .6f;
        cases.push_back(std::move(c));
    }
    return cases;
}

void test_oracle() {
    const double seconds = 6.;
    const size_t frames = frames_for(kRate, seconds);
    std::printf("sizeof(Part) = %zu, sizeof(StringSynthPart) = %zu, sizeof(Strummer) = %zu, core storage %zu bytes\n",
                sizeof(rings::Part), sizeof(rings::StringSynthPart), sizeof(rings::Strummer), Core::storage_bytes());
    const std::vector<Case> cases = oracle_cases(seconds);
    for (const Case &c : cases) {
        Oracle oracle(c.model, voices_for(float(c.polyphony)));
        const Stereo want = oracle.run(c, frames);
        Rig rig(kRate);
        REQUIRE(rig.latency() == kBlock);
        const Drive drive = drive_for(c, rig);
        const Stereo y = rig.run(drive, frames, 128);
        size_t mismatches = 0;
        for (size_t i = 0; i < y.l.size(); ++i) {
            const float el = i < kBlock ? 0.f : want.l[i - kBlock], er = i < kBlock ? 0.f : want.r[i - kBlock];
            if (std::memcmp(&el, &y.l[i], 4) || std::memcmp(&er, &y.r[i], 4)) ++mismatches;
        }
        const double level = rms(want.l, 0, want.l.size()), level_r = rms(want.r, 0, want.r.size());
        std::printf("oracle %-55s fnv1a64 %016" PRIx64 " mismatches %zu rms %.4f / %.4f\n", c.name, fnv1a(want.l, want.r), mismatches,
                    level, level_r);
        REQUIRE(mismatches == 0 && level > 1e-3 && level_r > 1e-3);
    }
    std::puts("PASS oracle: 4 cases bit-identical at 48 kHz (24-frame latency)");
}

// A busy drive: plucks, strums, pitch steps, FM, a structure ramp and model/polyphony switches.
struct Busy {
    Samples in, strum, pitch, fm, structure, model, polyphony;
    Busy(double rate, double seconds) {
        in = bursts(rate, seconds, .15, .37);
        strum = gates(rate, seconds, .05, .29);
        pitch = steps(rate, seconds, {{0., 0.f}, {.7, .25f}, {1.4, -.5f}, {2.2, .75f}});
        fm = sine(rate, seconds, 1.3, .4);
        structure = Samples(frames_for(rate, seconds));
        for (size_t i = 0; i < structure.size(); ++i) structure[i] = float(i) / float(structure.size());
        model = steps(rate, seconds, {{0., 0.f}, {.5, 1.f}, {1., 6.f}, {1.6, 2.f}, {2.1, 5.f}});
        polyphony = steps(rate, seconds, {{0., 2.f}, {1.2, 0.f}, {1.9, 1.f}});
    }
    Drive drive() const {
        Drive d{&in, &strum, &pitch, &fm, {}};
        d.rows[STRUCTURE] = &structure;
        d.rows[MODEL] = &model;
        d.rows[POLYPHONY] = &polyphony;
        return d;
    }
};

void test_block_independence() {
    for (double rate : {48000., 44100.}) {
        const double seconds = 2.6;
        const Busy busy(rate, seconds);
        const size_t frames = frames_for(rate, seconds);
        Stereo first;
        for (uint32_t block : {16u, 17u, 48u, 128u, 512u}) {
            Rig rig(rate);
            rig.set(FM_AMOUNT, .2f);
            const Stereo y = rig.run(busy.drive(), frames, block);
            if (block == 16) first = y;
            else REQUIRE(same(first, y));
        }
        REQUIRE(rms(first.l, 0, frames) > 1e-3 && rms(first.r, 0, frames) > 1e-3);
    }
    std::puts("PASS block independence: blocks 16/17/48/128/512 at 48 and 44.1 kHz");
}

void test_rates() {
    for (double rate : {32000., 44100., 48000., 96000.}) {
        const double seconds = 2.6;
        const Busy busy(rate, seconds);
        const size_t frames = frames_for(rate, seconds);
        Rig rig(rate);
        const Stereo y = rig.run(busy.drive(), frames, 256);
        REQUIRE(peak(y.l, 0, frames) <= 1.5 && peak(y.r, 0, frames) <= 1.5);
        REQUIRE(rms(y.l, 0, frames) > 1e-3 && rms(y.r, 0, frames) > 1e-3);
        std::printf("rate %.0f Hz: latency %u frames (%.2f ms), peak %.3f, rms %.4f\n", rate, rig.latency(),
                    1000. * rig.latency() / rate, std::max(peak(y.l, 0, frames), peak(y.r, 0, frames)), rms(y.l, 0, frames));
    }
    std::puts("PASS rates 32/44.1/48/96 kHz: finite, bounded, audible");
}

void test_reset_and_state() {
    for (double rate : {48000., 44100.}) {
        const double seconds = 1.5;
        const Busy busy(rate, seconds);
        const size_t frames = frames_for(rate, seconds);
        Rig used(rate), fresh(rate);
        used.run(busy.drive(), frames, 128);
        used.reset();
        REQUIRE(same(used.run(busy.drive(), frames, 128), fresh.run(busy.drive(), frames, 128)));
        const Bytes state = used.save();
        REQUIRE(state.size() == 4 && state == fresh.save());
        REQUIRE(used.load(state) == WS2_OK);
        Rig again(rate);
        REQUIRE(same(used.run(busy.drive(), frames, 128), again.run(busy.drive(), frames, 128)));
        Bytes bad;
        for (uint8_t v : {2, 0, 0, 0}) bad.push_back(v);
        REQUIRE(used.load(bad) == WS2_UNSUPPORTED);
        Bytes short_state;
        short_state.push_back(1);
        REQUIRE(used.load(short_state) == WS2_INVALID);
    }
    std::puts("PASS reset equivalence; loading state resets; bad versions rejected");
}

// Strum rules (rings/dsp/strummer.h), written as expectations about the patched inputs:
// - strum patched: a strum at each rising edge of `strum`, and never from notes or onsets;
// - strum unpatched, pitch patched: a strum at each pitch change above 0.4 semitone, never from onsets;
// - strum and pitch unpatched, in patched: strums only shortly after input onsets;
// - nothing patched: never.
// Strums closer than the inhibit time (10 ms, 40 ms for onsets) merge.
struct StrumLog {
    std::vector<size_t> blocks; // core block index of each strum
};
StrumLog strums_for(Rig &rig, const Drive &drive, size_t frames) {
    StrumLog log;
    uint64_t seen = 0;
    rig.run(drive, frames, kBlock, [&](size_t done) {
        if (rig.direct->strums != seen) {
            seen = rig.direct->strums;
            log.blocks.push_back(done / kBlock - 1);
        }
    });
    return log;
}
bool near_any(size_t block, const std::vector<double> &times, double before, double after) {
    for (double t : times) {
        const double at = double(block) * kBlock / kRate;
        if (at >= t - before && at <= t + after) return true;
    }
    return false;
}

void test_normalisation() {
    const double seconds = 2.;
    const size_t frames = frames_for(kRate, seconds);
    const std::vector<double> edges{.25, .75, 1.25, 1.75}, notes{0., .4, .9, 1.4, 1.9}, onsets{.1, .6, 1.1, 1.6};
    const Samples strum = gates(kRate, seconds, .25, .5, .02);
    const Samples pitch = steps(kRate, seconds, {{0., 0.f}, {.15, .01f}, {.4, .5f}, {.9, 0.f}, {1.4, 1.f}, {1.65, 1.02f}, {1.9, .25f}});
    const Samples in = bursts(kRate, seconds, .1, .5);
    for (int mask = 0; mask < 8; ++mask) {
        const bool has_in = mask & 1, has_strum = mask & 2, has_pitch = mask & 4;
        Rig rig(kRate, 1, true);
        rig.set(FREQUENCY, 30.4f);
        Drive d{has_in ? &in : nullptr, has_strum ? &strum : nullptr, has_pitch ? &pitch : nullptr, nullptr, {}};
        const StrumLog log = strums_for(rig, d, frames);
        const Performance &ps = rig.direct->last;
        REQUIRE(ps.internal_exciter == !has_in && ps.internal_strum == !has_strum && ps.internal_note == !has_pitch);
        if (has_pitch) {
            REQUIRE(ps.tonic == 42.f && ps.note == 12.f * .25f + kNoteOffset); // quantised tonic
        } else {
            REQUIRE(ps.tonic == 12.f + 30.4f && ps.note == 0.f); // unquantised, note removed
        }
        if (has_strum) {
            REQUIRE(log.blocks.size() == edges.size());
            for (size_t k = 0; k < edges.size(); ++k) REQUIRE(log.blocks[k] == frames_for(kRate, edges[k]) / kBlock);
        } else if (has_pitch) {
            // The first block strums (Strummer::Init's previous note is 69); the 0.01 and 0.02
            // steps (0.12, 0.24 st) stay below 0.4 st: no strum.
            REQUIRE(log.blocks.size() == notes.size());
            for (size_t k = 0; k < notes.size(); ++k) REQUIRE(log.blocks[k] == frames_for(kRate, notes[k]) / kBlock);
        } else if (has_in) {
            REQUIRE(!log.blocks.empty());
            for (size_t b : log.blocks) REQUIRE(near_any(b, onsets, 0., .05));
        } else {
            REQUIRE(log.blocks.empty());
        }
        std::printf("normalisation in %d strum %d pitch %d: %zu strums\n", int(has_in), int(has_strum), int(has_pitch), log.blocks.size());
    }
    // Pitch: lab 0 = C4 at the default frequency; one octave up is +12.
    for (float p : {0.f, 1.f, -1.f}) {
        Rig rig(kRate, 1, true);
        const Samples row(kBlock * 4, p);
        rig.run(Drive{nullptr, nullptr, &row, nullptr, {}}, row.size(), kBlock);
        REQUIRE(rig.direct->last.note + rig.direct->last.tonic == 60.f + 12.f * p);
    }
    std::puts("PASS normalisation: strum sources per patched input; pitch 0 at default frequency is MIDI 60");
}

void test_coverage() {
    const double seconds = 3.5;
    const size_t frames = frames_for(kRate, seconds);
    const Samples strum = gates(kRate, seconds, .02, .125);
    for (int polyphony = 0; polyphony < 3; ++polyphony) {
        // Every model, 0.5 s each, then back into the resonator from the chord synth; a
        // polyphony switch inside model 2.
        Samples model = steps(kRate, seconds, {{0., 0.f}, {.5, 1.f}, {1., 2.f}, {1.5, 3.f}, {2., 4.f}, {2.5, 5.f}, {3., 6.f}});
        Samples poly = steps(kRate, seconds, {{0., float(polyphony)}, {1.2, float((polyphony + 1) % 3)}, {1.5, float(polyphony)}});
        Rig rig(kRate, 1, true);
        Drive d{nullptr, &strum, nullptr, nullptr, {}};
        d.rows[MODEL] = &model;
        d.rows[POLYPHONY] = &poly;
        const Stereo y = rig.run(d, frames, 100, [&](size_t done) {
            const size_t at = done - 1;
            if (at < frames_for(kRate, 3.)) REQUIRE(!rig.direct->core.chord_active() || at < 3 * kBlock);
        });
        const Core &core = rig.direct->core;
        REQUIRE(core.chord_active() && core.reinits() == 1 && core.part_model() == 5);
        REQUIRE(core.part_polyphony() == voices_for(float(polyphony)));
        for (int m = 0; m < 7; ++m) {
            const size_t from = frames_for(kRate, .5 * m + .05), to = frames_for(kRate, .5 * m + .5);
            REQUIRE(rms(y.l, from, to) > 1e-4 || rms(y.r, from, to) > 1e-4);
            REQUIRE(peak(y.l, from, to) <= 1. && peak(y.r, from, to) <= 1.);
        }
    }
    // Out of the chord synth and back in: each entry re-Inits the part entered.
    Samples model = steps(kRate, 2., {{0., 6.f}, {.5, 0.f}, {1., 6.f}, {1.5, 1.f}});
    const Samples strum2 = gates(kRate, 2., .02, .125);
    Rig rig(kRate, 1, true);
    Drive d{nullptr, &strum2, nullptr, nullptr, {}};
    d.rows[MODEL] = &model;
    const Stereo y = rig.run(d, frames_for(kRate, 2.), 128);
    REQUIRE(rig.direct->core.reinits() == 4 && !rig.direct->core.chord_active() && rig.direct->core.part_model() == 1);
    for (double t : {.25, .75, 1.25, 1.75}) REQUIRE(rms(y.l, frames_for(kRate, t - .2), frames_for(kRate, t + .2)) > 1e-4);
    std::puts("PASS coverage: every model and polyphony, mid-stream switches, chord synth in and out");
}

void test_poly_context() {
    const Busy busy(kRate, 1.);
    Rig one(kRate, 1), sixteen(kRate, 16);
    REQUIRE(same(one.run(busy.drive(), frames_for(kRate, 1.), 128), sixteen.run(busy.drive(), frames_for(kRate, 1.), 128)));
    std::puts("PASS 1- and 16-channel contexts give the same one-channel output");
}

// Printed only: a switch into and out of the chord synth (Init of the part entered, which clears
// the shared reverb buffer) and the output around it; CPU at 4 voices, model 1.
void test_switch_and_cpu() {
    using steady = std::chrono::steady_clock;
    Rig rig(kRate, 1, true);
    Core &core = rig.direct->core;
    uint32_t &rng = rig.direct->rng;
    float in[kBlock]{}, out[kBlock], aux[kBlock];
    Patch patch{.25f, .5f, .7f, .75f};
    auto block = [&](int model, int voices, bool strum) {
        Performance ps;
        ps.strum = strum;
        ps.internal_strum = false;
        ps.tonic = 42.f;
        const auto t0 = steady::now();
        core.run(rng, ps, patch, model, voices, in, out, aux);
        return std::chrono::duration<double, std::micro>(steady::now() - t0).count();
    };
    double normal = 0, chord = 0, into = 0, outof = 0;
    double peak_before = 0, peak_after = 0;
    constexpr int kTrials = 20;
    for (int t = 0; t < kTrials; ++t) {
        for (int i = 0; i < 200; ++i) normal += block(1, 4, i % 50 == 0) / (200. * kTrials);
        for (int i = 0; i < 8; ++i) {
            block(1, 4, false);
            peak_before = std::max({peak_before, peak(Samples(out, out + kBlock), 0, kBlock), peak(Samples(aux, aux + kBlock), 0, kBlock)});
        }
        into += block(6, 4, true) / kTrials;
        for (int i = 0; i < 200; ++i) chord += block(6, 4, i % 50 == 0) / (200. * kTrials);
        outof += block(1, 4, true) / kTrials;
        for (int i = 0; i < 40; ++i) {
            block(1, 4, false);
            peak_after = std::max({peak_after, peak(Samples(out, out + kBlock), 0, kBlock), peak(Samples(aux, aux + kBlock), 0, kBlock)});
        }
    }
    std::printf("core only, model 1, 4 voices: %.1f us per 24-frame block; switch into the chord synth: %.1f us (x%.2f), out of it: %.1f us (x%.2f); "
                "chord synth %.1f us; output peak in the 8 blocks before %.3f, 40 blocks after the return %.3f\n",
                normal, into, into / normal, outof, outof / normal, chord, peak_before, peak_after);
    // Whole module, 4 voices, model 1, 48 kHz, strums every 0.25 s.
    const double seconds = 10.;
    const size_t frames = frames_for(kRate, seconds);
    const Samples strum = gates(kRate, seconds, .01, .25);
    Rig cpu(kRate);
    cpu.set(MODEL, 1.f).set(POLYPHONY, 2.f);
    const auto t0 = steady::now();
    cpu.run(Drive{nullptr, &strum, nullptr, nullptr, {}}, frames, 128);
    const double elapsed = std::chrono::duration<double>(steady::now() - t0).count();
    std::printf("CPU model 1, 4 voices, 48 kHz, whole module incl. test-rig checks: %.2f%% of one core (%.1f us per 24-frame block, budget 500 us)\n",
                100. * elapsed / seconds, 1e6 * elapsed / (double(frames) / kBlock));
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_oracle();
    test_block_independence();
    test_rates();
    test_reset_and_state();
    test_normalisation();
    test_coverage();
    test_poly_context();
    test_switch_and_cpu();
    std::puts("abi2_modal_resonator_tests passed");
}
