// SPDX-License-Identifier: GPL-3.0-only
// Offline audition tool for Acid Voice: renders the kernel (dsp/acid.h) alone into 48 kHz 32-bit float mono WAV files, so
// the owner can listen to accents, slides, resonance sweeps and the settings without opening an audio device.
// Not a CTest. Usage: acid_voice_render <out-dir>   (writes the listening pack and prints peak/RMS per file)
// The note logic here is the plain sequencer rule the adapter implements for Groove-style CV (a flag on a step
// glides into the next step, gate held); see DESIGN.md.
#include "dsp/acid.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace acid;
constexpr double kRate = 48000.;

struct Step { int key; bool gate, accent, slide; }; // slide: this step glides into the next
static const Step kPattern[16] = { // a one-bar line in A minor, 16th notes
    {33, 1, 0, 0}, {33, 1, 0, 0}, {45, 1, 1, 0}, {33, 1, 0, 1}, {36, 1, 0, 0}, {0, 0, 0, 0}, {33, 1, 1, 0}, {40, 1, 0, 1},
    {38, 1, 0, 0}, {33, 1, 0, 0}, {0, 0, 0, 0}, {45, 1, 1, 1}, {43, 1, 0, 0}, {33, 1, 0, 0}, {36, 1, 1, 1}, {31, 1, 0, 0}};

static void write_wav(const std::string &path, const std::vector<float> &x) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) { std::printf("cannot write %s\n", path.c_str()); return; }
    const uint32_t n = uint32_t(x.size()), bytes = n * 4, rate = uint32_t(kRate), byte_rate = rate * 4;
    const uint16_t fmt = 3, ch = 1, align = 4, bits = 32; // 32-bit float, so a hot accent is not clipped in the file
    const uint32_t riff = 36 + bytes, fmt_size = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmt_size, 4, 1, f); std::fwrite(&fmt, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&rate, 4, 1, f);
    std::fwrite(&byte_rate, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&bytes, 4, 1, f);
    double pk = 0, e = 0;
    for (float v : x) {
        pk = std::max(pk, double(std::abs(v))); e += double(v) * v;
        std::fwrite(&v, 4, 1, f);
    }
    std::fclose(f);
    std::printf("%-40s %6.2f s  peak %.3f  rms %.4f%s\n", path.substr(path.find_last_of("/\\") + 1).c_str(), n / kRate, pk,
                std::sqrt(e / double(std::max<size_t>(1, x.size()))), pk > 1. ? "  (over full scale)" : "");
}

struct Player {
    const Tables &t;
    Voice v;
    Controls c;
    std::vector<float> out;
    explicit Player(const Tables &tables, const Controls &controls) : t(tables), c(controls) { v.reset(kRate); }
    template <class Hook> void run(double seconds, Hook &hook) {
        const size_t n = size_t(seconds * kRate + .5), base = out.size();
        out.resize(base + n);
        for (size_t d = 0; d < n; d += 16) {
            hook(c, double(base + d) / kRate);
            v.process(t, c, out.data() + base + d, int(std::min<size_t>(16, n - d)));
        }
    }
};
struct NoHook { void operator()(Controls &, double) {} };

// The pattern for `bars` bars; gate_len is the fraction of a step the gate stays up on a non-sliding note.
static std::vector<float> play(const Tables &t, const Controls &c, int bars, double bpm, double gate_len, int transpose) {
    Player p(t, c);
    NoHook hook;
    const double step = 60. / bpm / 4.;
    bool prev_slide = false;
    for (int bar = 0; bar < bars; ++bar)
        for (const Step &s : kPattern) {
            if (s.gate) {
                p.v.note_on(p.c, s.key + transpose, 440., s.accent, prev_slide);
                if (s.slide) p.run(step, hook);
                else { p.run(step * gate_len, hook); p.v.note_off(); p.run(step * (1. - gate_len), hook); }
            } else { p.v.note_off(); p.run(step, hook); }
            prev_slide = s.slide && s.gate;
        }
    p.v.note_off();
    p.run(1., hook);
    return p.out;
}

template <class Hook>
static std::vector<float> note(const Tables &t, const Controls &c, int key, bool accent, double hold, double tail, Hook hook) {
    Player p(t, c);
    p.v.note_on(p.c, key, 440., accent, false);
    p.run(hold, hook);
    p.v.note_off();
    p.run(tail, hook);
    return p.out;
}
static void append(std::vector<float> &a, const std::vector<float> &b) { a.insert(a.end(), b.begin(), b.end()); }

static Controls classic() { Controls c; c.waveform = 0; c.cutoff = 500; c.resonance = 65; c.env_mod = 70; c.decay = 300; c.accent = 75; return c; }

int main(int argc, char **argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    auto t = std::make_unique<Tables>();
    t->build();
    const std::string p = dir + "/";
    NoHook none;

    write_wav(p + "01-classic-line.wav", play(*t, classic(), 2, 128, .5, 0));
    write_wav(p + "02-classic-line-octave-down.wav", play(*t, classic(), 2, 128, .5, -12));
    {   // the same note four times: plain, accent, plain, accent
        std::vector<float> all;
        for (int i = 0; i < 4; ++i) append(all, note(*t, classic(), 36, i % 2 == 1, .5, .5, none));
        write_wav(p + "03-accent-vs-plain.wav", all);
    }
    {   // glides with the gate held, at three slide times: up an octave, down a fourth, down a long way
        std::vector<float> all;
        for (double ms : {60., 150., 350.}) {
            Controls c = classic(); c.slide_ms = ms;
            Player pl(*t, c);
            pl.v.note_on(pl.c, 36, 440., false, false); pl.run(.5, none);
            pl.v.note_on(pl.c, 48, 440., false, true); pl.run(.6, none);
            pl.v.note_on(pl.c, 43, 440., false, true); pl.run(.6, none);
            pl.v.note_on(pl.c, 29, 440., false, true); pl.run(.6, none);
            pl.v.note_off(); pl.run(.3, none);
            append(all, pl.out);
        }
        write_wav(p + "04-slide-times-60-150-350ms.wav", all);
    }
    {   // a long resonant sweep: the cutoff rises over six seconds with no envelope
        Controls c = classic(); c.resonance = 88; c.env_mod = 0; c.decay = 3000; c.amp_decay_ms = 4000;
        auto sweep = [](Controls &k, double s) { k.cutoff = 200. * std::pow(40., std::min(1., s / 6.)); };
        write_wav(p + "05-resonant-sweep.wav", note(*t, c, 33, false, 7.5, .5, sweep));
    }
    {   // saw, half way, square on the same line
        std::vector<float> all;
        for (double w : {0., .5, 1.}) { Controls c = classic(); c.waveform = w; append(all, play(*t, c, 1, 128, .5, 0)); }
        write_wav(p + "06-waveforms-saw-half-square.wav", all);
    }
    {   // settings close to the presets (presets.json is the reference; a few numbers differ slightly)
        struct P { const char *name; Controls c; };
        Controls squelch = classic(); squelch.cutoff = 300; squelch.resonance = 85; squelch.env_mod = 90; squelch.decay = 200;
        Controls sub = classic(); sub.waveform = .8; sub.cutoff = 250; sub.resonance = 10; sub.env_mod = 15; sub.decay = 600;
        Controls longd = classic(); longd.decay = 1800; longd.accent_decay = 900; longd.amp_decay_ms = 3000; longd.env_mod = 40;
        Controls lead = classic(); lead.slide_ms = 180; lead.cutoff = 1500; lead.accent = 60;
        Controls rubber = classic(); rubber.resonance = 70; rubber.env_mod = 100; rubber.accent = 100; rubber.fb_highpass = 300;
        const P list[] = {{"07-squelch.wav", squelch}, {"08-clean-sub.wav", sub}, {"09-long-decay.wav", longd},
                          {"10-slide-lead.wav", lead}, {"11-driven-rubber.wav", rubber}};
        for (const P &q : list) write_wav(p + q.name, play(*t, q.c, 2, 128, .5, 0));
    }
    {   // the lowest notes, where the sub should stay clean
        Controls c = classic(); c.cutoff = 300; c.resonance = 40; c.fb_highpass = 40;
        std::vector<float> all;
        for (int key : {24, 28, 31, 33}) append(all, note(*t, c, key, false, .9, .3, none));
        write_wav(p + "12-sub-notes.wav", all);
    }
    {   // the high-pass inside the feedback path: 400 Hz, 150 Hz, 30 Hz on the same resonant note
        std::vector<float> all;
        for (double hz : {400., 150., 30.}) { Controls c = classic(); c.cutoff = 400; c.resonance = 75; c.fb_highpass = hz; append(all, note(*t, c, 33, false, 1., .5, none)); }
        write_wav(p + "13-feedback-highpass-400-150-30.wav", all);
    }
    return 0;
}
