// SPDX-License-Identifier: GPL-3.0-only
// GUTTR CPU benchmark: microseconds per 128-frame block at 48 kHz with 1 and with 16 throats sounding.
// Prints one JSON line per case. A measurement, not a pass mark: no threshold, no audio device.
// Plain C allocation and timespec_get: modules/ sources keep <vector> and <chrono> out (banned-includes guard).
// Usage: guttr_benchmark [blocks]   (default 3000, at least 100)
#include "dsp.h"
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstddef>
#include <time.h>

namespace g = wsmod::guttr;
using wsmod::Guttr;

namespace {
constexpr uint32_t kBlock = 128, kParams = g::kParamCount;

struct Pool {
    unsigned char *mem = nullptr;
    size_t size = 0, used = 0;
    static void *WS2_CALL allocate(void *ctx, size_t bytes, size_t alignment, uint32_t) {
        auto &p = *static_cast<Pool *>(ctx);
        const uintptr_t base = reinterpret_cast<uintptr_t>(p.mem);
        const uintptr_t next = (base + p.used + alignment - 1) & ~(uintptr_t(alignment) - 1);
        if (next - base + bytes > p.size) return nullptr;
        p.used = next - base + bytes;
        return p.mem + (next - base);
    }
};

double now_us() {
    timespec t;
    timespec_get(&t, TIME_UTC);  // C11; clock_gettime does not exist on MSVC
    return double(t.tv_sec) * 1e6 + double(t.tv_nsec) * 1e-3;
}

// Returns false on failure. `us` holds `blocks` durations, one per block.
bool run_case(int throats, int blocks, double *us) {
    Pool pool;
    ws2_host host{sizeof(ws2_host), &pool, Pool::allocate};
    const ws2_descriptor *d = ws::Module<Guttr>::descriptor();
    ws2_config cfg{sizeof(ws2_config), 48000, kBlock, 16, 42, nullptr, 0};
    ws2_memory memory{sizeof(ws2_memory), 0, 0, 0};
    if (d->memory_requirements(&cfg, &memory) != WS2_OK) return false;
    pool.size = memory.fast_bytes + memory.large_bytes + 4096;
    void *scratch = std::calloc(memory.scratch_bytes + 64, 1);
    if (!scratch) return false;
    cfg.scratch = reinterpret_cast<void *>((reinterpret_cast<uintptr_t>(scratch) + 63) & ~uintptr_t(63));
    cfg.scratch_bytes = memory.scratch_bytes;
    pool.mem = static_cast<unsigned char *>(std::calloc(pool.size, 1));
    if (!pool.mem) return false;
    void *state = d->create(&host);
    if (!state || d->prepare(state, &cfg, &host) != WS2_OK) return false;

    static float out[2][16][kBlock], rows[kParams][kBlock];
    float *dst[2][16];  // the module needs every one of the 16 output channel pointers
    for (int o = 0; o < 2; ++o)
        for (int c = 0; c < 16; ++c) dst[o][c] = out[o][c];
    ws2_signal_out outs[2] = {{sizeof(ws2_signal_out), dst[0], 0, 0, 16}, {sizeof(ws2_signal_out), dst[1], 0, 0, 16}};
    const float *prow[kParams][1];
    ws2_signal params[kParams];
    for (uint32_t k = 0; k < kParams; ++k) {
        rows[k][0] = g::kParams[k].initial;
        if (k == g::throats) rows[k][0] = 1.f;
        if (k == g::growl || k == g::rasp || k == g::creak) rows[k][0] = 1.f;  // the costly textures
        prow[k][0] = rows[k];
        params[k] = {sizeof(ws2_signal), prow[k], 1, WS2_CONSTANT};
    }
    ws2_signal notes_view{sizeof(ws2_signal), nullptr, 0, 0};
    ws2_process ctx{};
    ctx.struct_size = sizeof(ctx);
    ctx.sample_rate = 48000;
    ctx.input_count = 1;
    ctx.inputs = &notes_view;
    ctx.output_count = 2;
    ctx.param_count = kParams;
    ctx.outputs = outs;
    ctx.params = params;
    ctx.frames = kBlock;
    ctx.channels = 1;

    ws2_event events[16];
    for (int n = 0; n < throats; ++n) {
        ws2_event e{};
        e.struct_size = sizeof(e);
        e.type = WS2_NOTE_ON;
        e.key = 32 + (n % 16);
        e.channel = 0;
        e.note_id = n + 1;
        e.source_id = 1;
        e.value = 1.f;
        events[n] = e;
    }
    const auto block = [&](uint64_t position, bool with_notes) {
        ctx.frame_position = position;
        ctx.events = {sizeof(ws2_event_list), with_notes ? uint32_t(throats) : 0u,
                      with_notes ? events : nullptr};
        return d->process(state, &ctx) == WS2_OK;
    };
    uint64_t pos = 0;
    bool ok = true;
    for (int i = 0; i < 256 && ok; ++i, pos += kBlock) ok = block(pos, i == 0);  // warm up
    for (int i = 0; i < blocks; ++i, pos += kBlock) {
        const double t0 = now_us();
        ok = block(pos, false) && ok;
        us[i] = now_us() - t0;
    }
    ok = ok && reinterpret_cast<Guttr *>(state)->active_throats() == throats;
    d->destroy(state);
    std::free(pool.mem);
    std::free(scratch);
    return ok;
}
}  // namespace

int main(int argc, char **argv) {
    const int blocks = argc > 1 ? std::max(100, std::atoi(argv[1])) : 3000;
    for (int throats : {1, 16}) {
        double *us = static_cast<double *>(std::malloc(sizeof(double) * size_t(blocks)));
        if (!us || !run_case(throats, blocks, us)) {
            std::fprintf(stderr, "guttr_benchmark: %d-throat case failed\n", throats);
            return 1;
        }
        std::sort(us, us + blocks);
        std::printf("{\"throats\":%d,\"blocks\":%d,\"p50_us\":%.1f,\"p95_us\":%.1f,\"worst_us\":%.1f,"
                    "\"period_us\":2666.667}\n",
                    throats, blocks, us[blocks / 2], us[size_t(double(blocks) * .95)], us[blocks - 1]);
        std::free(us);
    }
    return 0;
}
