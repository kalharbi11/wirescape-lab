// SPDX-License-Identifier: GPL-3.0-only
// Sound Field offline tool for the listening pack (app/local/sound-field/). Not a CTest, no audio device.
//   sound_field_render render <out.f32> <rate> <seconds> [--live <in.f32>] [param=value | param=from:to ...]
//       out and in: interleaved stereo float32. from:to moves the control evenly over the whole render.
//   sound_field_render bench      microseconds per 128-frame block at 48 kHz, one JSON line per case.
// Plain C I/O and allocation: modules/ sources keep <vector>, <string> and <chrono> out (banned-includes guard).
#include "dsp.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <time.h>

namespace {
using Mod = sound_field::SoundField;
constexpr uint32_t kBlock = 128, IN = sound_field::INPUTS, OUT = 2, PARAMS = sound_field::COUNT;

// Never freed: a tool that runs once.
void *WS2_CALL allocate(void *, size_t bytes, size_t alignment, uint32_t) {
    auto *p = static_cast<unsigned char *>(std::calloc(1, bytes + alignment));
    return p ? p + (alignment - reinterpret_cast<uintptr_t>(p) % alignment) % alignment : nullptr;
}

struct Rig {
    ws2_host host{sizeof(host), nullptr, allocate};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    float in[IN][kBlock]{}, out[OUT][kBlock]{}, values[PARAMS]{}, from[PARAMS]{}, to[PARAMS]{}, readouts[8]{};
    const float *in_rows[IN]{}, *param_rows[PARAMS]{};
    float *out_rows[OUT]{};
    ws2_signal inputs[IN]{}, params[PARAMS]{};
    ws2_signal_out outputs[OUT]{};
    ws2_process ctx{};
    Rig(double rate, bool live) {
        const ws2_config cfg{sizeof(cfg), rate, kBlock, 1, 123, nullptr, 0};
        state = d->create(&host);
        if (!state || d->prepare(state, &cfg, &host) != WS2_OK) {
            std::fprintf(stderr, "prepare failed\n");
            std::exit(2);
        }
        for (uint32_t p = 0; p < IN; ++p) {
            in_rows[p] = in[p];
            for (float &x : in[p]) x = Mod::inputs[p].unpatched_value;
            inputs[p] = {sizeof(ws2_signal), &in_rows[p], 1, live && p < 2 ? uint32_t(WS2_CONNECTED) : uint32_t(WS2_CONSTANT)};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            out_rows[p] = out[p];
            outputs[p] = {sizeof(ws2_signal_out), &out_rows[p], 1, 0, 1};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            values[p] = from[p] = to[p] = Mod::params[p].initial;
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
        ctx.readout_count = 8;
        ctx.readouts = readouts;
    }
    ~Rig() { d->destroy(state); }
    void run(uint32_t frames, double progress) {
        for (uint32_t p = 0; p < PARAMS; ++p) values[p] = from[p] + (to[p] - from[p]) * float(progress);
        ctx.frames = frames;
        if (d->process(state, &ctx) != WS2_OK) {
            std::fprintf(stderr, "process failed\n");
            std::exit(2);
        }
        ctx.frame_position += frames;
    }
    bool set(const char *assignment) {
        const char *eq = std::strchr(assignment, '=');
        if (!eq) return false;
        for (uint32_t p = 0; p < PARAMS; ++p)
            if (std::strlen(Mod::params[p].id) == size_t(eq - assignment) && !std::strncmp(Mod::params[p].id, assignment, size_t(eq - assignment))) {
                const char *colon = std::strchr(eq, ':');
                from[p] = float(std::atof(eq + 1));
                to[p] = colon ? float(std::atof(colon + 1)) : from[p];
                return true;
            }
        return false;
    }
};

int render(int argc, char **argv) {
    if (argc < 5) return 1;
    const double rate = std::atof(argv[3]);
    const size_t frames = size_t(std::atof(argv[4]) * rate);
    int first = 5;
    FILE *live = nullptr;
    if (argc > 6 && !std::strcmp(argv[5], "--live")) {
        live = std::fopen(argv[6], "rb");
        if (!live) {
            std::fprintf(stderr, "cannot read %s\n", argv[6]);
            return 2;
        }
        first = 7;
    }
    Rig r(rate, live != nullptr);
    for (int a = first; a < argc; ++a)
        if (!r.set(argv[a])) {
            std::fprintf(stderr, "bad parameter %s\n", argv[a]);
            return 1;
        }
    FILE *f = std::fopen(argv[2], "wb");
    if (!f) return 2;
    float both[kBlock * 2];
    for (size_t at = 0; at < frames; at += kBlock) {
        const uint32_t m = uint32_t(frames - at < kBlock ? frames - at : kBlock);
        if (live) {
            std::memset(both, 0, sizeof(both));
            const size_t got = std::fread(both, sizeof(float), size_t(m) * 2, live);
            for (uint32_t i = 0; i < m; ++i) {
                r.in[0][i] = i * 2 < got ? both[i * 2] : 0.f;
                r.in[1][i] = i * 2 + 1 < got ? both[i * 2 + 1] : 0.f;
            }
        }
        r.run(m, double(at) / double(frames));
        for (uint32_t i = 0; i < m; ++i) {
            both[i * 2] = r.out[0][i];
            both[i * 2 + 1] = r.out[1][i];
        }
        std::fwrite(both, sizeof(float), size_t(m) * 2, f);
    }
    std::fclose(f);
    if (live) std::fclose(live);
    return 0;
}

double now() {
    timespec t{};
    timespec_get(&t, TIME_UTC);
    return double(t.tv_sec) + double(t.tv_nsec) * 1e-9;
}

int bench() {
    const char *cases[2] = {"fresh", "four clouds, 12 grains each"};
    for (int c = 0; c < 2; ++c) {
        Rig r(48000, false);
        if (c)
            for (const char *a : {"c1_density=12", "c2_density=12", "c3_density=12", "c4_density=12", "c3_level=1", "c4_level=1",
                                  "c1_size=2", "c2_size=2", "c3_size=2", "c4_size=2"})
                r.set(a);
        for (int i = 0; i < 2000; ++i) r.run(kBlock, 0);
        constexpr int blocks = 8000;
        const double start = now();
        for (int i = 0; i < blocks; ++i) r.run(kBlock, 0);
        const double us = (now() - start) / blocks * 1e6;
        std::printf("{\"case\":\"%s\",\"us_per_128\":%.2f,\"percent_of_core\":%.2f}\n", cases[c], us, us / (128 / 48000. * 1e6) * 100);
    }
    return 0;
}
} // namespace

int main(int argc, char **argv) {
    int code = 1;
    if (argc > 1 && !std::strcmp(argv[1], "render")) code = render(argc, argv);
    else if (argc > 1 && !std::strcmp(argv[1], "bench")) code = bench();
    if (code == 1) std::fprintf(stderr, "usage: see the top of render.cpp\n");
    return code;
}
