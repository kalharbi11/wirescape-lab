// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "app_engine.h"
#include "wirescape/output_policy.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace wirescape::audio {
// One render writer, control readers. A whole load sample is one lock-free atomic;
// no cross-field snapshot or callback-owned buffer is read by control.
// Load covers render + interleave only; it excludes PortAudio/backend overhead.
struct CallbackMetrics {
    static_assert(std::atomic<float>::is_always_lock_free);
    std::atomic<float> percent{std::numeric_limits<float>::quiet_NaN()};
    std::atomic<uint64_t> underflows{0};
    void publish(uint64_t elapsed_ns, unsigned long frames, double rate, bool underflow = false) noexcept {
        if (underflow) underflows.fetch_add(1, std::memory_order_relaxed);
        double load = std::numeric_limits<double>::quiet_NaN();
        if (frames != 0 && rate > 0) load = double(elapsed_ns) * rate / double(frames) / 1e7;
        percent.store(std::isfinite(load) ? float(load) : std::numeric_limits<float>::quiet_NaN(),
                      std::memory_order_relaxed);
    }
    double read() const noexcept { return percent.load(std::memory_order_relaxed); }
};
// Internal callback seam: scratch has `channels` preallocated capacity-frame rows.
// now_ns is the same steady-clock domain as MIDI SystemMonotonic timestamps.
inline bool render_callback_block(AppEngine *engine, float *scratch, uint32_t capacity, float *out,
                                  unsigned long frames, uint64_t now_ns, std::atomic<uint64_t> &faults,
                                  uint32_t channels = 2) noexcept {
    if (!out || frames > capacity || channels == 0 || channels > 16) {
        faults.fetch_add(1, std::memory_order_relaxed);
        if (out) std::fill_n(out, frames * (channels >= 1 && channels <= 16 ? channels : 2u), 0.f);
        return false;
    }
    float *rows[16];
    for (uint32_t c = 0; c < channels; ++c) rows[c] = scratch + size_t{c} * capacity;
    if (app_engine_render_live(engine, rows, channels, uint32_t(frames), now_ns) != WS2_OK) {
        std::fill_n(out, frames * channels, 0.f);
        faults.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    // Live output level: ramp linearly from the last block's gain to the current target across this block,
    // so a level change never clicks. Then the soft safety limiter (output_policy.h).
    const float from = ws_output_gain_applied.load(std::memory_order_relaxed);
    const float to = ws_output_gain_target.load(std::memory_order_relaxed);
    const float step = frames && from != to ? (to - from) / float(frames) : 0.f;
    float gain = from;
    for (unsigned long i = 0; i < frames; ++i) {
        gain = step != 0.f ? from + step * float(i + 1) : to;
        for (uint32_t c = 0; c < channels; ++c)
            out[i * channels + c] = ws_output_sample(rows[c][i] * gain);
    }
    ws_output_gain_applied.store(to, std::memory_order_relaxed);
    return true;
}
} // namespace wirescape::audio
