// SPDX-License-Identifier: GPL-3.0-only
// Glue offline tool for the measurement scripts (app/local/glue/). Not a CTest, no audio device.
//   glue_render render <in.f32> <out.f32> <rate> [--sc <sidechain.f32>] [param=value ...]
//       in: interleaved stereo float32; sc: mono float32 (same length); out: interleaved L, R, GR (dB) float32.
//   glue_render bench [blocks]   microseconds per 128-frame block at 48 kHz, one JSON line per case.
// Plain C I/O and allocation: modules/ sources keep <vector>, <string> and <chrono> out (banned-includes guard).
#include "dsp.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <time.h>

namespace {
using Mod = glue::Glue;
constexpr uint32_t kBlock = 128, IN = 3, OUT = 3, PARAMS = glue::COUNT;

struct Pool { alignas(64) unsigned char bytes[1 << 16]; size_t used = 0; };
void *WS2_CALL allocate(void *ctx, size_t bytes, size_t alignment, uint32_t) {
    auto &p = *static_cast<Pool *>(ctx);
    const size_t at = (p.used + alignment - 1) & ~(alignment - 1);
    if (at + bytes > sizeof(p.bytes)) return nullptr;
    p.used = at + bytes;
    return p.bytes + at;
}

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    float in[IN][kBlock]{}, out[OUT][kBlock]{}, values[PARAMS]{}, readouts[8]{};
    const float *in_rows[IN]{}, *param_rows[PARAMS]{};
    float *out_rows[OUT]{};
    ws2_signal inputs[IN]{}, params[PARAMS]{};
    ws2_signal_out outputs[OUT]{};
    ws2_process ctx{};
    explicit Rig(double rate, bool sidechain) {
        const ws2_config cfg{sizeof(cfg), rate, kBlock, 1, 123, nullptr, 0};
        state = d->create(&host);
        if (!state || d->prepare(state, &cfg, &host) != WS2_OK) { std::fprintf(stderr, "prepare failed\n"); std::exit(2); }
        for (uint32_t p = 0; p < IN; ++p) {
            in_rows[p] = in[p];
            inputs[p] = {sizeof(ws2_signal), &in_rows[p], 1, (p < 2 || sidechain) ? uint32_t(WS2_CONNECTED) : uint32_t(WS2_CONSTANT)};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            out_rows[p] = out[p];
            outputs[p] = {sizeof(ws2_signal_out), &out_rows[p], 1, 0, 1};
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
        ctx.readout_count = 1;
        ctx.readouts = readouts;
    }
    ~Rig() { d->destroy(state); }
    void run(uint32_t frames) {
        ctx.frames = frames;
        d->process(state, &ctx);
        ctx.frame_position += frames;
    }
    bool set(const char *assignment) {
        const char *eq = std::strchr(assignment, '=');
        if (!eq) return false;
        for (uint32_t p = 0; p < PARAMS; ++p)
            if (std::strlen(Mod::params[p].id) == size_t(eq - assignment) && !std::strncmp(Mod::params[p].id, assignment, eq - assignment)) {
                values[p] = float(std::atof(eq + 1));
                return true;
            }
        return false;
    }
};

float *read_all(const char *path, size_t &count) {
    FILE *f = std::fopen(path, "rb");
    if (!f) return nullptr;
    std::fseek(f, 0, SEEK_END);
    const long bytes = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    count = size_t(bytes) / sizeof(float);
    float *data = static_cast<float *>(std::malloc(count * sizeof(float) + 1));
    if (data && std::fread(data, sizeof(float), count, f) != count) { std::free(data); data = nullptr; }
    std::fclose(f);
    return data;
}

int render(int argc, char **argv) {
    if (argc < 5) return 1;
    size_t n = 0, ns = 0;
    float *x = read_all(argv[2], n), *sc = nullptr;
    if (!x) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
    const double rate = std::atof(argv[4]);
    int first = 5;
    if (argc > 6 && !std::strcmp(argv[5], "--sc")) {
        sc = read_all(argv[6], ns);
        if (!sc) { std::fprintf(stderr, "cannot read %s\n", argv[6]); return 2; }
        first = 7;
    }
    Rig r(rate, sc != nullptr);
    for (int a = first; a < argc; ++a)
        if (!r.set(argv[a])) { std::fprintf(stderr, "bad parameter %s\n", argv[a]); return 1; }
    const size_t frames = n / 2;
    float *y = static_cast<float *>(std::malloc(frames * 3 * sizeof(float) + 1));
    for (size_t at = 0; at < frames; at += kBlock) {
        const uint32_t m = uint32_t(frames - at < kBlock ? frames - at : kBlock);
        for (uint32_t i = 0; i < m; ++i) {
            r.in[0][i] = x[2 * (at + i)];
            r.in[1][i] = x[2 * (at + i) + 1];
            r.in[2][i] = sc && at + i < ns ? sc[at + i] : 0.f;
        }
        r.run(m);
        for (uint32_t i = 0; i < m; ++i) {
            y[3 * (at + i)] = r.out[0][i];
            y[3 * (at + i) + 1] = r.out[1][i];
            y[3 * (at + i) + 2] = r.out[2][i] * 24.f;
        }
    }
    FILE *f = std::fopen(argv[3], "wb");
    if (!f) return 2;
    std::fwrite(y, sizeof(float), frames * 3, f);
    std::fclose(f);
    std::free(y);
    std::free(x);
    std::free(sc);
    return 0;
}

double now() {
    timespec t{};
    timespec_get(&t, TIME_UTC);
    return double(t.tv_sec) + 1e-9 * double(t.tv_nsec);
}

int bench(int argc, char **argv) {
    const uint32_t blocks = argc > 2 ? uint32_t(std::max(100, std::atoi(argv[2]))) : 4000u;
    struct Case { const char *name; float voice, colour, release; };
    const Case cases[] = {{"glue_clean", 0, 0, 4}, {"glue_colour", 0, .5f, 4}, {"slam_colour", 1, .8f, 4}, {"glue_fixed_release", 0, .25f, 1}};
    for (const Case &c : cases) {
        Rig r(48000., false);
        r.values[glue::VOICE] = c.voice;
        r.values[glue::COLOUR] = c.colour;
        r.values[glue::RELEASE] = c.release;
        r.values[glue::THRESHOLD] = -30.f;
        uint32_t seed = 9;
        double best = 1e9, total = 0;
        for (uint32_t k = 0; k < blocks; ++k) {
            for (uint32_t i = 0; i < kBlock; ++i) {
                seed = seed * 1664525u + 1013904223u;
                const float s = (float(seed >> 8) / 8388608.f - 1.f) * ((k / 40) % 2 ? .9f : .05f);
                r.in[0][i] = s;
                r.in[1][i] = -.7f * s;
            }
            const double t0 = now();
            r.run(kBlock);
            const double dt = now() - t0;
            best = std::min(best, dt);
            total += dt;
        }
        std::printf("{\"case\":\"%s\",\"block\":%u,\"rate\":48000,\"us_per_block_mean\":%.3f,\"us_per_block_best\":%.3f,"
                    "\"percent_of_realtime_mean\":%.4f}\n",
                    c.name, kBlock, 1e6 * total / blocks, 1e6 * best, 100.0 * (total / blocks) / (kBlock / 48000.0));
    }
    return 0;
}
} // namespace

int main(int argc, char **argv) {
    if (argc >= 2 && !std::strcmp(argv[1], "render")) return render(argc, argv);
    if (argc >= 2 && !std::strcmp(argv[1], "bench")) return bench(argc, argv);
    std::fprintf(stderr, "usage: glue_render render <in.f32> <out.f32> <rate> [--sc <sc.f32>] [param=value ...]\n"
                         "       glue_render bench [blocks]\n");
    return 1;
}
