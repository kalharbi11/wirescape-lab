// SPDX-License-Identifier: GPL-3.0-only
// FM Voice offline tool for app/local/fm-voice/. Not a CTest, no audio device. Drives the kernel directly.
//   fm_voice_render measure [patch]          one JSON line per patch and case: loudness, brightness over time,
//                                            pitch found, release time and what is left after the release
//   fm_voice_render pack <dir> [patch]       a short phrase per patch as 48 kHz 16-bit WAV: <dir>/NN-name.wav
//   fm_voice_render bench                    microseconds per 16-voice 128-frame block
// Plain C I/O and allocation: modules/ sources keep <vector>, <string> and <chrono> out (banned-includes guard).
#include "bank.h"
#include "kernel.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <time.h>

namespace {
using namespace fm_voice;
constexpr float kRate = 48000.f;

struct Engine {
    fm::Algorithms algorithms;
    fm::Patch patches[kBankSize];
    Engine() {
        algorithms.init();
        for (int i = 0; i < kBankSize; ++i) patches[i].unpack(kBank[i].data);
    }
};

struct Note { float start, length, note, velocity; };

// Renders notes (each on its own channel) into out[frames]; returns out.
float *render(Engine &e, int patch, const Note *notes, int count, int frames, const Controls &k) {
    float *out = static_cast<float *>(std::calloc(size_t(frames), sizeof(float)));
    Channel *ch = static_cast<Channel *>(std::calloc(size_t(count), sizeof(Channel)));
    for (int n = 0; n < count; ++n) {
        new (&ch[n]) Channel();
        ch[n].init(&e.algorithms, kRate, 11u + uint32_t(n));
    }
    float block[16];
    for (int at = 0; at < frames; at += 16) {
        const int len = frames - at < 16 ? frames - at : 16;
        for (int n = 0; n < count; ++n) {
            const int on = int(notes[n].start * kRate), off = int((notes[n].start + notes[n].length) * kRate);
            if (at <= on && on < at + 16) ch[n].note_on(&e.patches[patch], kBank[patch].gain, notes[n].velocity, notes[n].note);
            if (at <= off && off < at + 16) ch[n].note_off();
            ch[n].render(k, notes[n].note, block, len);
            for (int i = 0; i < len; ++i) out[at + i] += block[i];
        }
    }
    std::free(ch);
    return out;
}

double rms(const float *x, int from, int to) {
    double s = 0;
    for (int i = from; i < to; ++i) s += double(x[i]) * x[i];
    return to > from ? std::sqrt(s / (to - from)) : 0.;
}
float peak(const float *x, int from, int to) {
    float p = 0;
    for (int i = from; i < to; ++i) p = std::fmax(p, std::fabs(x[i]));
    return p;
}
// Spectral centroid (Hz) of a 2048-sample Hann window at frame `at`.
double centroid(const float *x, int at, int frames) {
    constexpr int N = 2048;
    if (at + N > frames) return 0.;
    double num = 0, den = 0;
    for (int k = 1; k < N / 2; k += 2) { // every other bin is plenty for a centroid
        double re = 0, im = 0;
        for (int i = 0; i < N; ++i) {
            const double w = .5 - .5 * std::cos(2 * 3.141592653589793 * i / N);
            const double a = 2 * 3.141592653589793 * k * i / N;
            re += w * x[at + i] * std::cos(a);
            im -= w * x[at + i] * std::sin(a);
        }
        const double m = std::sqrt(re * re + im * im);
        num += m * k * kRate / N;
        den += m;
    }
    return den > 0 ? num / den : 0.;
}
// Fundamental by normalised autocorrelation between 25 Hz and 2.5 kHz at frame `at`.
double pitch_hz(const float *x, int at, int frames) {
    constexpr int N = 4096;
    if (at + N * 2 > frames) return 0.;
    const int lo = int(kRate / 2500.f), hi = int(kRate / 25.f);
    double best = 0;
    int lag = 0;
    double r0 = 0;
    for (int i = 0; i < N; ++i) r0 += double(x[at + i]) * x[at + i];
    if (r0 <= 1e-12) return 0.;
    static double r[2000];
    for (int L = lo; L <= hi && L < 2000; ++L) {
        double s = 0, e = 0;
        for (int i = 0; i < N; ++i) {
            s += double(x[at + i]) * x[at + i + L];
            e += double(x[at + i + L]) * x[at + i + L];
        }
        r[L] = s / std::sqrt(r0 * e + 1e-30);
    }
    // First peak above 0.9 of the best, so octave-down lags do not win.
    for (int L = lo; L <= hi && L < 2000; ++L) best = std::fmax(best, r[L]);
    for (int L = lo + 1; L < hi && L < 1999; ++L)
        if (r[L] >= .9 * best && r[L] >= r[L - 1] && r[L] >= r[L + 1]) { lag = L; break; }
    if (!lag) return 0.;
    const double a = r[lag - 1], b = r[lag], c = r[lag + 1], d = a - 2 * b + c;
    const double shift = d != 0 ? .5 * (a - c) / d : 0.;
    return kRate / (lag + shift);
}

bool is_sustained(int patch) {
    const char *c = kBank[patch].category;
    return !std::strcmp(c, "Pads") || !std::strcmp(c, "Strings") || !std::strcmp(c, "Brass") ||
           !std::strcmp(c, "Organ") || !std::strcmp(c, "Lead") || !std::strcmp(c, "Texture");
}

void measure(Engine &e, int patch) {
    const float notes[] = {36.f, 60.f, 84.f};
    const float velocities[] = {.3f, .8f, 1.f};
    const float hold = is_sustained(patch) ? 4.f : 2.5f;
    const int frames = int((hold + 8.f) * kRate);
    for (float n : notes) {
        for (float v : velocities) {
            if (n != 60.f && v != .8f) continue;
            const Note note{0.f, hold, n, v};
            float *x = render(e, patch, &note, 1, frames, Controls{});
            const int off = int(hold * kRate);
            const float pk = peak(x, 0, frames);
            const double r = rms(x, 0, off);
            // Release: first 10 ms window after note-off below -60 dB of the peak.
            double release = -1;
            for (int at = off; at + 480 <= frames; at += 480)
                if (peak(x, at, at + 480) < pk * 1e-3f) { release = double(at - off) / kRate; break; }
            const double tail = 20 * std::log10(rms(x, frames - 4800, frames) / (pk + 1e-12) + 1e-12);
            const double expect = 440. * std::pow(2., (n + kBank[patch].data[117] - 24 - 69) / 12.);
            const double f0 = pitch_hz(x, int(.3f * kRate), frames);
            std::printf("{\"patch\":%d,\"name\":\"%s\",\"note\":%.0f,\"vel\":%.1f,\"peak\":%.3f,\"rms_db\":%.1f,"
                        "\"centroid_50ms\":%.0f,\"centroid_1s\":%.0f,\"centroid_late\":%.0f,\"f0\":%.1f,\"expect\":%.1f,"
                        "\"release_s\":%.2f,\"tail_db\":%.0f}\n",
                        patch, kBank[patch].name, n, v, pk, 20 * std::log10(r + 1e-12), centroid(x, int(.05f * kRate), frames),
                        centroid(x, int(1.f * kRate), frames), centroid(x, off - 4096, frames), f0, expect, release, tail);
            std::free(x);
        }
    }
}

void write_wav(const char *path, const float *x, int frames) {
    FILE *f = std::fopen(path, "wb");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", path); std::exit(2); }
    const uint32_t data = uint32_t(frames) * 2, riff = 36 + data, fmt = 16, rate = 48000, bps = 96000;
    const uint16_t pcm = 1, chans = 1, align = 2, bits = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmt, 4, 1, f); std::fwrite(&pcm, 2, 1, f); std::fwrite(&chans, 2, 1, f); std::fwrite(&rate, 4, 1, f);
    std::fwrite(&bps, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
    for (int i = 0; i < frames; ++i) {
        const float v = std::fmax(-1.f, std::fmin(1.f, x[i]));
        const int16_t s = int16_t(std::lrint(v * 32767.f));
        std::fwrite(&s, 2, 1, f);
    }
    std::fclose(f);
}

// A phrase that suits the category: a held chord for sustained sounds, a short melody for the rest.
int phrase(int patch, Note *out) {
    const char *c = kBank[patch].category;
    if (!std::strcmp(c, "Bass")) {
        const Note n[] = {{0.f, .45f, 36, .9f}, {.5f, .45f, 36, .6f}, {1.f, .45f, 43, .8f}, {1.5f, .9f, 41, .7f},
                          {2.5f, 1.5f, 33, .85f}};
        std::memcpy(out, n, sizeof(n));
        return 5;
    }
    if (is_sustained(patch)) {
        const Note n[] = {{0.f, 4.f, 48, .7f}, {.05f, 4.f, 55, .6f}, {.1f, 4.f, 60, .65f}, {.15f, 4.f, 64, .6f},
                          {4.5f, 3.f, 45, .7f}, {4.55f, 3.f, 52, .6f}, {4.6f, 3.f, 60, .6f}, {4.65f, 3.f, 67, .55f}};
        std::memcpy(out, n, sizeof(n));
        return 8;
    }
    const Note n[] = {{0.f, .4f, 60, .8f}, {.4f, .4f, 64, .5f}, {.8f, .4f, 67, .7f}, {1.2f, .8f, 72, .9f},
                      {2.2f, 1.6f, 48, .7f}, {2.2f, 1.6f, 55, .6f}, {2.2f, 1.6f, 64, .6f}, {4.2f, .3f, 84, .5f},
                      {4.5f, .3f, 79, .4f}, {4.8f, 1.5f, 76, .6f}};
    std::memcpy(out, n, sizeof(n));
    return 10;
}

void pack(Engine &e, const char *dir, int only) {
    for (int p = 0; p < kBankSize; ++p) {
        if (only >= 0 && p != only) continue;
        Note notes[16];
        const int count = phrase(p, notes);
        const int frames = int(11.f * kRate);
        float *x = render(e, p, notes, count, frames, Controls{});
        for (int i = 0; i < frames; ++i) x[i] *= .5f; // several voices summed; headroom for the WAV
        char name[64], path[512];
        int j = 0;
        for (const char *s = kBank[p].name; *s && j < 60; ++s) name[j++] = *s == ' ' ? '-' : char(*s | 0x20);
        name[j] = 0;
        std::snprintf(path, sizeof(path), "%s/%02d-%s-%s.wav", dir, p, kBank[p].category, name);
        for (char *s = path + std::strlen(dir) + 1; *s; ++s) *s = char(*s >= 'A' && *s <= 'Z' ? *s | 0x20 : *s);
        write_wav(path, x, frames);
        std::printf("%s peak %.3f\n", path, peak(x, 0, frames));
        std::free(x);
    }
}

void bench(Engine &e) {
    // 16 channels, every voice sounding (worst case: both voices of a channel busy), Warm Pad.
    Channel *ch = static_cast<Channel *>(std::calloc(16, sizeof(Channel)));
    for (int n = 0; n < 16; ++n) {
        new (&ch[n]) Channel();
        ch[n].init(&e.algorithms, kRate, uint32_t(n));
        ch[n].note_on(&e.patches[10], 1.f, .8f, 48.f + n);
        float tmp[16];
        ch[n].render(Controls{}, 48.f + n, tmp, 16);
        ch[n].note_on(&e.patches[10], 1.f, .8f, 50.f + n);
    }
    float block[16];
    const int blocks = 2000;
    const clock_t t0 = clock();
    for (int b = 0; b < blocks; ++b)
        for (int n = 0; n < 16; ++n)
            for (int s = 0; s < 128; s += 16) ch[n].render(Controls{}, 50.f + n, block, 16);
    const double us = double(clock() - t0) / CLOCKS_PER_SEC * 1e6 / blocks;
    std::printf("{\"case\":\"16 channels x 2 voices\",\"us_per_128\":%.1f,\"budget_us\":%.0f,\"load\":%.3f}\n", us,
                128. / 48000. * 1e6, us / (128. / 48000. * 1e6));
    std::free(ch);
}
} // namespace

int main(int argc, char **argv) {
    Engine *e = new Engine();
    if (argc >= 2 && !std::strcmp(argv[1], "measure")) {
        const int only = argc >= 3 ? std::atoi(argv[2]) : -1;
        for (int p = 0; p < kBankSize; ++p)
            if (only < 0 || p == only) measure(*e, p);
        return 0;
    }
    if (argc >= 3 && !std::strcmp(argv[1], "pack")) {
        pack(*e, argv[2], argc >= 4 ? std::atoi(argv[3]) : -1);
        return 0;
    }
    if (argc >= 2 && !std::strcmp(argv[1], "bench")) {
        bench(*e);
        return 0;
    }
    std::fprintf(stderr, "usage: fm_voice_render measure [patch] | pack <dir> [patch] | bench\n");
    return 1;
}
