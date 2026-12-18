// SPDX-License-Identifier: GPL-3.0-only
// MIX-3 (A260, proposal 0038 section 3.3): look-ahead peak limiter. Ports and parameters are unchanged from MIX-0;
// the readouts feed the panel's meters and never touch the audio.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace limiter {
enum Param : uint8_t { INPUT_GAIN, CEILING, RELEASE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Limiter {
    static constexpr ws::Info info{"essentials.limiter", "Limiter", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("gain_reduction", "Gain Reduction", WS2_CV_UNI, WS2_POLY, 0.f, nullptr)};
    static constexpr std::array params{
        ws::param("input_gain", "Input Gain", 0.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("ceiling", "Ceiling", -24.f, 0.f, -0.3f, "dB", kMod, WS2_LINEAR, 1),
        ws::param("release", "Release", 1.f, 1000.f, 50.f, "ms", kMod, WS2_LOG, 2)};
    // Levels are held peaks in dBFS: in_* after Input Gain, out_* at the output. gr is the held gain reduction in dB.
    static constexpr float kFloorDb = -60.f, kTopDb = 30.f, kMaxGrDb = 60.f;
    static constexpr std::array readouts{ws::readout("in_l", "In L", kFloorDb, kTopDb, "dB", 0, 1),
                                         ws::readout("in_r", "In R", kFloorDb, kTopDb, "dB", 0, 1),
                                         ws::readout("out_l", "Out L", kFloorDb, kTopDb, "dB", 0, 1),
                                         ws::readout("out_r", "Out R", kFloorDb, kTopDb, "dB", 0, 1),
                                         ws::readout("gr", "Gain reduction", 0.f, kMaxGrDb, "dB", 1, 1)};

    // Telemetry reads one block in several, so a short peak has to outlast the ~34 ms between two reads.
    struct Held {
        static constexpr double kHoldSeconds = .045, kFallSeconds = .12;
        double value = 0.0, age = 0.0;
        double step(double peak, double seconds) noexcept {
            age += seconds;
            if (age > kHoldSeconds) value *= std::exp(-seconds / kFallSeconds);
            if (peak >= value) { value = peak; age = 0.0; }
            return value;
        }
    };
    static constexpr uint32_t kMaxLook = 192;  // round(0.001 x 192 kHz); also the cap above 192 kHz
    static constexpr uint32_t kRing = 256;     // power of two > kMaxLook + 1
    static constexpr uint32_t kMask = kRing - 1;
    static constexpr double kMargin = 4e-7;    // covers float rounding of the averaged gain and the product
    static constexpr double kSmoothSeconds = .005;

    // Latency in samples: round(0.001 x rate), at most kMaxLook.
    uint32_t latency_frames() const noexcept { return look; }

    void prepare(const ws::Setup &s) {
        const double sr = s.sample_rate();
        rate = std::isfinite(sr) && sr > 0 ? sr : 48000.0;
        look = uint32_t(std::min<double>(kMaxLook, std::floor(.001 * rate + .5)));
        smooth_coef = std::exp(-1.0 / (kSmoothSeconds * rate));
    }
    void reset() {
        left_line.fill(0.f);
        right_line.fill(0.f);
        gain_ring.fill(1.0);
        window_value.fill(1.f);
        window_index.fill(0u);
        window_head = window_tail = 0;
        tick = 0;
        ring_pos = 0;
        follower = 1.0;
        sum = double(look + 1);
        dips = 0;
        primed = false;
        held.fill({});
        gain_db = ceiling_db = 0.f;
        gain_linear = 1.f;
        ceiling_linear = 1.f;
        cached_release = -1.f;
        release_coef = 0.0;
    }

    static float finite_input(float v) noexcept {
        if (!std::isfinite(v)) return 0.f;
        return std::clamp(v, -1e6f, 1e6f);
    }
    static float ceiling_to_linear(double db) noexcept {
        const double lin = std::pow(10.0, db / 20.0);
        float f = float(lin);
        if (double(f) > lin) f = std::nextafter(f, 0.f);
        return f;
    }

    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1), cv = b.out(2);
        for (auto *o : {&lout, &rout, &cv}) {
            o->set_channels(1);
            o->mark_constant(false);
        }
        const bool right_connected = b.in(1).connected();
        const uint32_t window = look + 1;
        std::array<float, 4> peaks{}; // in L, in R, out L, out R
        float lowest = 1.f;
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const float in_l = finite_input(b.in(0).value(0, i));
            const float in_r = right_connected ? finite_input(b.in(1).value(0, i)) : in_l;

            // Parameters: dB values glide (one pole, 5 ms) and snap onto the target, so defaults are exact.
            const float target_gain = std::clamp(finite_param(b.param(INPUT_GAIN).value(0, i), 0.f), 0.f, 24.f);
            const float target_ceiling = std::clamp(finite_param(b.param(CEILING).value(0, i), -.3f), -24.f, 0.f);
            const float release_ms = std::clamp(finite_param(b.param(RELEASE).value(0, i), 50.f), 1.f, 1000.f);
            if (!primed) {
                gain_db = target_gain;
                ceiling_db = target_ceiling;
                gain_linear = float(std::pow(10.0, double(gain_db) / 20.0));
                ceiling_linear = ceiling_to_linear(ceiling_db);
                primed = true;
            } else {
                if (gain_db != target_gain) {
                    gain_db = glide(gain_db, target_gain);
                    gain_linear = float(std::pow(10.0, double(gain_db) / 20.0));
                }
                if (ceiling_db != target_ceiling) {
                    ceiling_db = glide(ceiling_db, target_ceiling);
                    ceiling_linear = ceiling_to_linear(ceiling_db);
                }
            }
            if (release_ms != cached_release) {
                cached_release = release_ms;
                release_coef = (std::exp(-1.0 / (double(release_ms) * .001 * rate)));
            }

            // Look-ahead delay of the gained input.
            const float xl = in_l * gain_linear, xr = in_r * gain_linear;
            left_line[ring_pos & kMask] = xl;
            right_line[ring_pos & kMask] = xr;

            // Gain this sample needs: the linked peak must land at or under the ceiling.
            const float al = std::abs(xl), ar = std::abs(xr);
            const float peak = std::max(al, ar);
            peaks[0] = std::max(peaks[0], al);
            peaks[1] = std::max(peaks[1], ar);
            float need = 1.f;
            if (peak > ceiling_linear) need = float(double(ceiling_linear) * (1.0 - kMargin) / double(peak));

            // Running minimum over the look-ahead window (monotonic deque).
            while (window_head != window_tail && window_value[(window_tail - 1) & kMask] >= need) --window_tail;
            window_value[window_tail & kMask] = need;
            window_index[window_tail & kMask] = tick;
            ++window_tail;
            while (tick - window_index[window_head & kMask] >= window) ++window_head;
            const float minimum = window_value[window_head & kMask];

            // Instant attack, exponential release; then a moving average over the window spreads the attack.
            follower = minimum < follower ? double(minimum) : double(minimum) + release_coef * (follower - double(minimum));
            if (minimum == 1.f && 1.0 - follower < 1e-9) follower = 1.0;
            // Moving average of the follower over the window. The slot that left the window holds the value
            // from `window` samples ago (window <= 193 < kRing, so it is not the slot written now).
            const double leaving = gain_ring[(ring_pos - window) & kMask];
            gain_ring[ring_pos & kMask] = follower;
            sum += follower - leaving;
            dips += (follower < 1.0 ? 1u : 0u);
            dips -= (leaving < 1.0 ? 1u : 0u);
            float applied = 1.f;
            if (dips == 0) {
                sum = double(window);
            } else {
                applied = float(std::clamp(sum / double(window), 1e-12, 1.0));
            }

            const uint32_t read = (ring_pos - look) & kMask;
            lout.ch(0)[i] = left_line[read] * applied;
            rout.ch(0)[i] = right_line[read] * applied;
            cv.ch(0)[i] = applied < 1.f ? std::clamp(float(-20.0 * std::log10(double(applied)) / 24.0), 0.f, 1.f) : 0.f;
            peaks[2] = std::max(peaks[2], std::abs(lout.ch(0)[i]));
            peaks[3] = std::max(peaks[3], std::abs(rout.ch(0)[i]));
            lowest = std::min(lowest, applied);
            ++ring_pos;
            ++tick;
        }
        const double seconds = double(b.frames()) / rate;
        for (uint32_t k = 0; k < peaks.size(); ++k)
            b.readouts().set(k, level_db(held[k].step(peaks[k], seconds)));
        const double reduced = lowest < 1.f ? -20.0 * std::log10(double(lowest)) : 0.0;
        b.readouts().set(4, float(std::min(held[4].step(reduced, seconds), double(kMaxGrDb))));
    }

private:
    static float level_db(double v) noexcept {
        return v > 1e-3 ? std::clamp(float(20.0 * std::log10(v)), kFloorDb, kTopDb) : kFloorDb;
    }
    static float finite_param(float v, float fallback) noexcept { return std::isfinite(v) ? v : fallback; }
    float glide(float current, float target) const noexcept {
        const float next = float(double(target) + (double(current) - double(target)) * smooth_coef);
        return std::abs(next - target) < 1e-5f ? target : next;
    }

    double rate = 48000.0, smooth_coef = 0.0, sum = 1.0; // sum: double running total of the averaging window
    uint32_t look = 48, ring_pos = 0, tick = 0, window_head = 0, window_tail = 0, dips = 0;
    double follower = 1.0, release_coef = 0.0;
    float cached_release = -1.f;
    float gain_db = 0.f, ceiling_db = 0.f, gain_linear = 1.f, ceiling_linear = 1.f;
    bool primed = false;
    std::array<float, kRing> left_line{}, right_line{}, window_value{};
    std::array<double, kRing> gain_ring{};
    std::array<uint32_t, kRing> window_index{};
    std::array<Held, 5> held{};
};
} // namespace limiter
