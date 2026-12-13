#pragma once
// Host output policy. Processor buffers remain unscaled; gain is applied once at the device/file boundary.
#include <atomic>
#include <cmath>

// Offline 16-bit WAV writers (wirescape_cli, play.cpp) keep the historic 0.2 so file fixtures do not move.
inline constexpr float WS_OUTPUT_GAIN = .2f;

// Live device output (output-level, workshop): unity by default, so +-1.0 (digital full scale) reaches the
// interface at 0 dBFS, then a soft safety limiter instead of a hard clip. The level is a runtime setting
// (`setOutputGain`, settings `audio.outputGainDb`): changing it needs no rebuild and no stream restart.
inline constexpr float WS_OUTPUT_GAIN_DB_MIN = -40.f, WS_OUTPUT_GAIN_DB_MAX = 12.f;
// Written by the control thread; the device callback reads it once per block and ramps toward it.
inline std::atomic<float> ws_output_gain_target{1.f};
// Written only by the device callback (the gain it ended its last block on).
inline std::atomic<float> ws_output_gain_applied{1.f};
static_assert(std::atomic<float>::is_always_lock_free);

inline float ws_output_gain_from_db(double db) noexcept { return float(std::pow(10., db / 20.)); }
// Control thread: set the live output level in dB (caller validates the range).
inline void ws_set_output_gain_db(double db) noexcept {
    ws_output_gain_target.store(ws_output_gain_from_db(db), std::memory_order_relaxed);
}

// Soft safety limiter: linear (bit-exact) up to the knee at -1 dBFS, then a tanh shoulder that approaches
// +-1.0 and never exceeds it. Stateless and allocation-free; non-finite input becomes 0.
inline float ws_output_sample(float x) noexcept {
    constexpr float knee = .891251f;  // -1 dBFS
    if (!std::isfinite(x)) return 0.f;
    const float a = std::fabs(x);
    if (a <= knee) return x;
    const float y = knee + (1.f - knee) * std::tanh((a - knee) / (1.f - knee));
    return x < 0 ? -y : y;
}
