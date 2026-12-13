// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Causal polyphase windowed-sinc rate converter between a fixed-rate upstream core and the
// host, in either direction. One RateConverter converts one stream of stereo frames from
// input_rate to output_rate. The coefficient table and the history ring are caller memory
// (WS2_LARGE, allocated in prepare); nothing here allocates, locks, logs or does I/O.
//
// Shared port file: copy it byte for byte and change only the namespace.
//
// Clocking recipe (host rate H, core rate C, both fixed after prepare). Keep a host frame
// counter n and a core frame counter k, both 0 after reset. For each host frame:
//   in.push(in_state, host_input);
//   const double now = double(n) * C / H;          // core time of this host frame
//   while (double(k) <= now + RateConverter::kEpsilon) {
//       core_input = in.at(in_state, double(k) * H / C);
//       core_output = <one core frame: FIFO in, FIFO out, run the core when the FIFO fills>;
//       out.push(out_state, core_output);
//       ++k;
//   }
//   host_output = out.at(out_state, now);
//   ++n;
// Every evaluation reads only frames that were already pushed, so the result does not depend
// on how the host splits frames into blocks. When H == C, bypass both converters.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace modal_resonator {
struct RateConverter {
    // Kernel length in samples of the lower of the two rates. At the input rate the kernel is
    // kBaseTaps * max(1, input/output) taps, so the transition band stays the same width in Hz.
    static constexpr uint32_t kBaseTaps = 96;
    static constexpr uint32_t kPhases = 128; // fractional rows, linearly interpolated
    static constexpr double kEpsilon = 1e-9;
    struct Frame { float l = 0.f, r = 0.f; };
    struct Layout { uint32_t taps = 0, ring = 0; };
    struct State {
        Frame *history = nullptr; // caller-owned ring of Layout::ring frames
        uint64_t pushed = 0;
    };

    static Layout layout(double input_rate, double output_rate) {
        Layout result;
        const double widen = std::max(1., input_rate / output_rate);
        result.taps = static_cast<uint32_t>(std::ceil(double(kBaseTaps) * widen));
        result.ring = 1;
        while (result.ring < result.taps) result.ring <<= 1;
        return result;
    }
    static size_t table_bytes(double input_rate, double output_rate) {
        return size_t(kPhases + 1) * layout(input_rate, output_rate).taps * sizeof(float);
    }
    static size_t ring_bytes(double input_rate, double output_rate) {
        return size_t(layout(input_rate, output_rate).ring) * sizeof(Frame);
    }

    const float *table = nullptr;
    uint32_t taps = 0, mask = 0;
    double input_rate = 1., output_rate = 1.;
    bool enabled() const { return table != nullptr; }
    // Group delay in input samples; the output approximates the input this much earlier.
    double delay_input() const { return (double(taps) - 1.) * .5; }
    // The same delay in output frames.
    double delay_output() const { return delay_input() * output_rate / input_rate; }

    // Fills coefficients (table_bytes(input_rate, output_rate) bytes). Control thread only.
    void prepare(float *coefficients, double in_rate, double out_rate) {
        const Layout shape = layout(in_rate, out_rate);
        taps = shape.taps;
        mask = shape.ring - 1;
        input_rate = in_rate;
        output_rate = out_rate;
        // Cutoff below the lower Nyquist by half the Blackman-Harris main lobe, so the
        // stopband starts at that Nyquist: anti-alias when decimating, anti-image when
        // interpolating.
        const double lower = std::min(in_rate, out_rate);
        const double cutoff = (lower * .5 - 4. * lower / kBaseTaps) / in_rate; // cycles per input sample
        const double centre = (double(taps) - 1.) * .5;
        constexpr double pi = 3.1415926535897932384626433832795;
        for (uint32_t phase = 0; phase <= kPhases; ++phase) {
            const double fraction = double(phase) / kPhases;
            float *row = coefficients + size_t(phase) * taps;
            double sum = 0.;
            for (uint32_t tap = 0; tap < taps; ++tap) {
                const double position = double(tap) + fraction - centre;
                const double angle = pi * position;
                const double sinc = std::abs(position) < 1e-12
                    ? 2. * cutoff : std::sin(2. * cutoff * angle) / angle;
                const double u = 2. * pi * (position / double(taps) + .5);
                const double window = .35875 - .48829 * std::cos(u) + .14128 * std::cos(2. * u)
                    - .01168 * std::cos(3. * u);
                const double coefficient = sinc * window;
                row[tap] = static_cast<float>(coefficient);
                sum += coefficient;
            }
            for (uint32_t tap = 0; tap < taps; ++tap) row[tap] = static_cast<float>(row[tap] / sum);
        }
        table = coefficients;
    }
    void reset(State &state) const {
        state.pushed = 0;
        if (state.history) std::fill_n(state.history, size_t(mask) + 1, Frame{});
    }
    void push(State &state, Frame frame) const {
        state.history[state.pushed & mask] = frame;
        ++state.pushed;
    }
    // The stream evaluated at `time` input samples (sample n sits at time n), delayed by
    // delay_input(). Reads only pushed samples; frames before the first one count as zero.
    Frame at(const State &state, double time) const {
        Frame result{};
        if (!state.pushed) return result;
        uint64_t latest = static_cast<uint64_t>(std::max(0., time + kEpsilon));
        double fraction = time - double(latest);
        if (latest >= state.pushed) { // never reached with the recipe above
            latest = state.pushed - 1;
            fraction = 0.;
        }
        const double phase = std::clamp(fraction, 0., 1.) * kPhases;
        const uint32_t row = std::min(static_cast<uint32_t>(phase), kPhases - 1);
        const float blend = static_cast<float>(phase - row);
        const float *first = table + size_t(row) * taps;
        const float *second = first + taps;
        const uint64_t count = std::min<uint64_t>(taps, latest + 1);
        for (uint32_t tap = 0; tap < count; ++tap) {
            const Frame &sample = state.history[(latest - tap) & mask];
            const float weight = first[tap] + blend * (second[tap] - first[tap]);
            result.l += sample.l * weight;
            result.r += sample.r * weight;
        }
        return result;
    }
};
} // namespace modal_resonator
