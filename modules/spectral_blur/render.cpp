// SPDX-License-Identifier: GPL-3.0-only
// Spectral Blur offline tool for the measurement scripts (app/local/spectral-blur/). Not a CTest, no audio device.
//   spectral_blur_render render <in.f32> <out.f32> <rate> [--cv <blur.f32>] [--freeze <gate.f32>] [--block n] [param=value ...]
//       in and out: interleaved stereo float32; cv and gate: mono float32, one value per frame.
//   spectral_blur_render bench [rate] [log2 block]   process() time, one JSON line.
// Plain C I/O and allocation: modules/ sources keep <vector>, <string> and <chrono> out (banned-includes guard).
#include "dsp.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <time.h>

namespace {
using Mod = spectral_blur::SpectralBlur;
constexpr uint32_t kMax = 1024, IN = 3, OUT = 2, PARAMS = spectral_blur::COUNT;

void *WS2_CALL allocate(void *ctx, size_t bytes, size_t alignment, uint32_t) { // freed at exit
    (void)ctx;
    unsigned char *p = static_cast<unsigned char *>(std::calloc(1, bytes + alignment));
    return p ? p + (alignment - reinterpret_cast<uintptr_t>(p) % alignment) % alignment : nullptr;
}

struct Rig {
    ws2_host host{sizeof(host), nullptr, allocate};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    float in[IN][kMax]{}, out[OUT][kMax]{}, values[PARAMS][kMax]{};
    const float *in_rows[IN]{}, *param_rows[PARAMS]{};
    float *out_rows[OUT]{};
    ws2_signal inputs[IN]{}, params[PARAMS]{};
    ws2_signal_out outputs[OUT]{};
    ws2_process ctx{};
    explicit Rig(double rate) {
        const ws2_config cfg{sizeof(cfg), rate, kMax, 1, 123, nullptr, 0};
        state = d->create(&host);
        if (!state || d->prepare(state, &cfg, &host) != WS2_OK) { std::fprintf(stderr, "prepare failed\n"); std::exit(2); }
        for (uint32_t p = 0; p < IN; ++p) {
            in_rows[p] = in[p];
            inputs[p] = {sizeof(ws2_signal), &in_rows[p], 1, WS2_CONNECTED};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            out_rows[p] = out[p];
            outputs[p] = {sizeof(ws2_signal_out), &out_rows[p], 1, 0, 1};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            values[p][0] = Mod::params[p].initial;
            param_rows[p] = values[p];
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
    void run(uint32_t frames) {
        ctx.frames = frames;
        if (d->process(state, &ctx) != WS2_OK) { std::fprintf(stderr, "process failed\n"); std::exit(2); }
        ctx.frame_position += frames;
    }
    bool set(const char *assignment) {
        const char *eq = std::strchr(assignment, '=');
        if (!eq) return false;
        for (uint32_t p = 0; p < PARAMS; ++p)
            if (std::strlen(Mod::params[p].id) == size_t(eq - assignment) && !std::strncmp(Mod::params[p].id, assignment, eq - assignment)) {
                values[p][0] = float(std::atof(eq + 1));
                return true;
            }
        return false;
    }
};

float *read_all(const char *path, size_t &count) {
    FILE *f = std::fopen(path, "rb");
    if (!f) { std::fprintf(stderr, "cannot read %s\n", path); std::exit(2); }
    std::fseek(f, 0, SEEK_END);
    const long bytes = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    count = size_t(bytes) / sizeof(float);
    float *data = static_cast<float *>(std::malloc(count * sizeof(float) + 4));
    if (!data || std::fread(data, sizeof(float), count, f) != count) std::exit(2);
    std::fclose(f);
    return data;
}

int render(int argc, char **argv) {
    if (argc < 5) return 1;
    size_t n = 0, ncv = 0, ng = 0;
    float *x = read_all(argv[2], n), *cv = nullptr, *gate = nullptr;
    uint32_t block = 128;
    static Rig r(std::atof(argv[4]));
    for (int a = 5; a < argc; ++a) {
        if (!std::strcmp(argv[a], "--cv") && a + 1 < argc) cv = read_all(argv[++a], ncv);
        else if (!std::strcmp(argv[a], "--freeze") && a + 1 < argc) gate = read_all(argv[++a], ng);
        else if (!std::strcmp(argv[a], "--block") && a + 1 < argc) block = std::clamp(uint32_t(std::atoi(argv[++a])), 1u, kMax);
        else if (!r.set(argv[a])) { std::fprintf(stderr, "bad argument %s\n", argv[a]); return 1; }
    }
    if (cv) r.params[0].flags = WS2_CONNECTED;
    const size_t frames = n / 2;
    for (size_t at = 0; at < frames; at += block) {
        const uint32_t m = uint32_t(std::min<size_t>(block, frames - at));
        for (uint32_t i = 0; i < m; ++i) {
            r.in[0][i] = x[2 * (at + i)];
            r.in[1][i] = x[2 * (at + i) + 1];
            r.in[2][i] = gate && at + i < ng ? gate[at + i] : 0.f;
            if (cv) r.values[0][i] = cv[std::min(at + i, ncv - 1)];
        }
        r.run(m);
        for (uint32_t i = 0; i < m; ++i) {
            x[2 * (at + i)] = r.out[0][i];
            x[2 * (at + i) + 1] = r.out[1][i];
        }
    }
    FILE *f = std::fopen(argv[3], "wb");
    if (!f) return 2;
    std::fwrite(x, sizeof(float), frames * 2, f);
    std::fclose(f);
    return 0;
}

double now() {
    timespec t{};
    timespec_get(&t, TIME_UTC);
    return double(t.tv_sec) + 1e-9 * double(t.tv_nsec);
}

// The work repeats every hop, so the best of many hops at each block position is the module's own cost, without
// whatever else the machine was doing. peak: the costliest position.
int bench(int argc, char **argv) {
    const double rate = argc > 2 ? std::atof(argv[2]) : 48000.;
    const uint32_t block = 1u << std::clamp(argc > 3 ? std::atoi(argv[3]) : 7, 4, 10);
    static Rig r(rate);
    static double best[4096];
    std::fill_n(best, 4096, 1e9);
    const uint32_t hop = spectral_blur::Wash::window_size(rate) / 4, positions = hop / block;
    uint32_t seed = 9;
    for (uint32_t k = 0; k < positions * 120; ++k) {
        for (uint32_t i = 0; i < block; ++i)
            for (uint32_t c = 0; c < 2; ++c) {
                seed = seed * 1664525u + 1013904223u;
                r.in[c][i] = .2f * (float(seed >> 8) / 8388608.f - 1.f);
            }
        const double t0 = now();
        r.run(block);
        const double dt = now() - t0;
        if (k >= positions * 8) best[k % positions] = std::min(best[k % positions], dt);
    }
    double sum = 0, peak = 0;
    for (uint32_t k = 0; k < positions; ++k) { sum += best[k]; peak = std::max(peak, best[k]); }
    const double budget = block / rate;
    std::printf("{\"rate\":%.0f,\"block\":%u,\"mean_percent\":%.2f,\"peak_percent\":%.2f,\"peak_us\":%.1f}\n", rate, block,
                100 * sum / positions / budget, 100 * peak / budget, 1e6 * peak);
    return 0;
}
} // namespace

int main(int argc, char **argv) {
    if (argc >= 2 && !std::strcmp(argv[1], "render")) return render(argc, argv);
    if (argc >= 2 && !std::strcmp(argv[1], "bench")) return bench(argc, argv);
    std::fprintf(stderr, "usage: spectral_blur_render render <in.f32> <out.f32> <rate> [--cv f32] [--freeze f32] [--block n] [param=value ...]\n"
                         "       spectral_blur_render bench [rate] [log2 block]\n");
    return 1;
}
