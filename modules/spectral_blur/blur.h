// SPDX-License-Identifier: GPL-3.0-only
// Spectral blur kernel: a stereo wash made from the input's long-term spectrum, and a direct path that melts into it.
// Plain C++: no SDK, no allocation, no locks. Original code; DESIGN.md names the ideas it builds on.
//
// The wash: every hop (N/4) the last N samples are windowed and transformed, each bin's power is averaged over time
// and spread over neighbouring pitches, and a frame with those magnitudes and fresh random phases is overlap-added.
// The work is cut into small units run on a sample counter, so there is no CPU burst and the result does not
// depend on the block size.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace spectral_blur {

struct Controls { float blur = .5f, time = 12.f, spread = .1f, tone = -.15f, width = .7f; bool freeze = false; };

class Wash {
  public:
    static constexpr uint32_t kTrig = 4096; // phase table
    static constexpr uint32_t kSlice = 32;  // samples per unit of work
    static uint32_t rate_factor(double rate) { return rate > 132000 ? 4u : rate > 66000 ? 2u : 1u; }
    static uint32_t window_size(double rate) { return 32768u * rate_factor(rate); } // 0.68 s at 48 kHz
    // 4-byte words: twiddles N, bit reversal N, window N, work 2N, input rings 2N, output rings 4N, then bin rows.
    static size_t storage_words(double rate) {
        const size_t n = window_size(rate), k = n / 2 + 1;
        return 11 * n + 7 * k + 2 * (k + 1) + kTrig;
    }
    void init(double rate, float *p, uint32_t seed) {
        rate_ = rate;
        n_ = window_size(rate);
        bins_ = n_ / 2 + 1;
        hop_ = n_ / 4;
        split_ = 2 * rate_factor(rate);
        subsonic_ = uint32_t(80 * n_ / rate);
        stages_ = 0;
        while ((1u << stages_) < n_) ++stages_;
        auto take = [&p](size_t count) { float *r = p; p += count; return r; };
        prefix_ = reinterpret_cast<double *>(take(2 * (size_t(bins_) + 1))); // first: 8-byte aligned
        cos_ = take(n_ / 2); sin_ = take(n_ / 2);
        rev_ = reinterpret_cast<uint32_t *>(take(n_));
        window_ = take(n_);
        re_ = take(n_); im_ = take(n_);
        in_[0] = take(n_); in_[1] = take(n_);
        out_[0] = take(2 * size_t(n_)); out_[1] = take(2 * size_t(n_));
        for (auto *rows : {power_, shaped_}) for (int c = 0; c < 2; ++c) rows[c] = take(bins_);
        scratch_ = take(bins_); weight_ = take(bins_); octave_ = take(bins_);
        trig_ = take(kTrig);
        const double tau = 6.283185307179586;
        for (uint32_t k = 0; k < n_ / 2; ++k) { cos_[k] = float(std::cos(tau * k / n_)); sin_[k] = float(-std::sin(tau * k / n_)); }
        for (uint32_t i = 0; i < n_; ++i) {
            uint32_t r = 0;
            for (uint32_t b = 0; b < stages_; ++b) r |= ((i >> b) & 1u) << (stages_ - 1 - b);
            rev_[i] = r;
            window_[i] = float(.5 - .5 * std::cos(tau * i / n_));
        }
        for (uint32_t k = 0; k < bins_; ++k) { // loudness weight (low cut, presence lift) and distance from 500 Hz
            const double f = std::max(1.0, k * rate / n_), f2 = f * f;
            weight_[k] = float(f2 / (f2 + 8100) * (1 + 1.5 * f2 / (f2 + 2.25e6)));
            octave_[k] = float(std::clamp(std::log2(f / 500), -3.0, 5.0));
        }
        for (uint32_t i = 0; i < kTrig; ++i) trig_[i] = float(std::cos(tau * i / kTrig));
        seed_ = seed * 2654435761u + 1u;
        reset();
    }
    void reset() {
        std::fill_n(in_[0], size_t(n_), 0.f); std::fill_n(in_[1], size_t(n_), 0.f);
        std::fill_n(out_[0], 2 * size_t(n_), 0.f); std::fill_n(out_[1], 2 * size_t(n_), 0.f);
        clear_power();
        pos_ = out_pos_ = 0;
        quiet_ = n_;
        live_ = 0;
        unit_ = units();
        analyse_ = false;
        rng_ = seed_;
    }
    // Nothing sounding, nothing held and nothing on its way.
    bool silent() const { return !audible_ && live_ == 0 && quiet_ >= n_ && !(analyse_ && unit_ < units()); }
    // Samples from a hop to the first sample of its frame: one unit per slice, all finished before it sounds.
    uint32_t frame_delay() const { return units() * kSlice; }
    uint32_t hop() const { return hop_; }

    // One sample in, one out. `controls()` is called only when a hop starts.
    template <class ReadControls> void step(float l, float r, float &wl, float &wr, ReadControls &&controls) {
        const uint32_t phase = pos_ & (hop_ - 1);
        if (phase == 0) { c_ = controls(); unit_ = 0; }
        if (unit_ < units() && phase % kSlice == 0) run(unit_++);
        const uint32_t i = pos_ & (n_ - 1);
        in_[0][i] = l; in_[1][i] = r;
        quiet_ = (l == 0 && r == 0) ? std::min(quiet_ + 1, n_) : 0;
        wl = out_[0][out_pos_]; wr = out_[1][out_pos_];
        out_[0][out_pos_] = out_[1][out_pos_] = 0;
        out_pos_ = (out_pos_ + 1) & (2 * n_ - 1);
        pos_ = (pos_ + 1) & (n_ - 1);
        if (live_) --live_;
    }

  private:
    // A hop's work, in units: load, forward FFT, average, spread, shape, match loudness, phases, inverse FFT, add.
    // Parts per step at split 1. Larger windows split further, so a unit costs about the same at every rate.
    static constexpr uint32_t kFft = 1, kLoad = 4, kAverage = 4, kSums = 1, kSpread = 4, kShape = 4, kMatch = 2, kPhases = 8, kAdd = 4;
    uint32_t units() const { return split_ * (2 * kFft * stages_ + kLoad + kAverage + 4 * (kSums + kSpread) + kShape + kMatch + kPhases + kAdd); }
    void run(uint32_t u) {
        if (u == 0) {
            analyse_ = quiet_ < n_ && !c_.freeze;
            start_ = pos_;
            start_out_ = (out_pos_ + frame_delay()) & (2 * n_ - 1);
        }
        const uint32_t s = split_, fft = s * kFft, pass = s * (kSums + kSpread);
        auto in = [&u](uint32_t count) { if (u < count) return true; u -= count; return false; };
        if (in(s * kLoad)) { if (analyse_) load(u); return; }
        if (in(fft * stages_)) { if (analyse_) butterflies(u / fft, u % fft, 1.f); return; }
        if (in(s * kAverage)) { average(u); return; }
        if (!audible_) return; // nothing in the wash: no frame
        if (in(4 * pass)) {
            const uint32_t channel = u / pass / 2, again = u / pass % 2, part = u % pass;
            if (part < s * kSums) sums(channel, again, part);
            else spread(channel, again, part - s * kSums);
            return;
        }
        if (in(s * kShape)) { shape(u); return; }
        if (in(s * kMatch)) { match_loudness(u); return; }
        if (in(s * kPhases)) { phases(u); return; }
        if (in(fft * stages_)) { butterflies(u / fft, u % fft, -1.f); return; }
        add(u);
    }
    // Bins of one of `count` equal parts; the last part also takes the Nyquist bin.
    void range(uint32_t part, uint32_t count, uint32_t &k0, uint32_t &k1) const {
        k0 = part * (n_ / 2 / count);
        k1 = part + 1 == count ? bins_ : k0 + n_ / 2 / count;
    }
    // The window ends at the hop. The rings keep filling while this runs, but the oldest samples (the next to be
    // overwritten) load first, and each later part is further ahead of the writing.
    void load(uint32_t part) {
        for (uint32_t j = part * (n_ / (split_ * kLoad)), e = j + n_ / (split_ * kLoad); j < e; ++j) {
            const uint32_t i = (start_ + j) & (n_ - 1), d = rev_[j];
            re_[d] = in_[0][i] * window_[j];
            im_[d] = in_[1][i] * window_[j];
        }
    }
    // One part of a radix-2 stage (decimation in time, input in bit-reversed order). sign 1: forward, -1: inverse.
    void butterflies(uint32_t stage, uint32_t part, float sign) {
        const uint32_t half = 1u << stage, step = n_ / (2 * half);
        uint32_t b = part * (n_ / 2 / (split_ * kFft));
        const uint32_t end = b + n_ / 2 / (split_ * kFft);
        while (b < end) {
            const uint32_t group = b / half, k0 = b % half, k1 = std::min(half, k0 + end - b);
            float *ar = re_ + size_t(group) * 2 * half, *ai = im_ + size_t(group) * 2 * half, *br = ar + half, *bi = ai + half;
            for (uint32_t k = k0; k < k1; ++k) {
                const float c = cos_[size_t(k) * step], s = sign * sin_[size_t(k) * step];
                const float tr = br[k] * c - bi[k] * s, ti = br[k] * s + bi[k] * c;
                br[k] = ar[k] - tr; bi[k] = ai[k] - ti;
                ar[k] += tr; ai[k] += ti;
            }
            b += k1 - k0;
        }
    }
    // Left and right went in as one complex signal; split them and average each bin's power. Highs fade faster, as in
    // a room. Averaging power (not magnitude) keeps the wash as loud as what went in, however sparse that was.
    void average(uint32_t part) {
        if (c_.freeze) return;
        uint32_t k0, k1;
        range(part, split_ * kAverage, k0, k1);
        const double time = std::pow(std::max(1.0, double(c_.time)), double(c_.blur)); // short memory at low Blur
        const double rate = 13.815510557964274 * hop_ / (rate_ * time);
        // Power of a sine = sum of its lobe x 2 / (N x window energy); the split below adds another 1/4.
        const float scale = float(.5 / (double(n_) * .375 * n_));
        float top = part ? top_ : 0.f;
        for (uint32_t k = k0; k < k1;) {
            const uint32_t e = std::min(k1, k + 64);
            const float keep = float(std::exp(-rate * (1 + k * rate_ / n_ / 8000))), take = (1 - keep) * scale;
            for (; k < e; ++k) {
                float l = 0, r = 0;
                if (analyse_) {
                    const uint32_t m = (n_ - k) & (n_ - 1);
                    const float a = re_[k] + re_[m], b = im_[k] - im_[m], c = im_[k] + im_[m], d = re_[m] - re_[k];
                    const float keep_low = k < subsonic_ ? subsonic(k) : 1.f;
                    l = keep_low * (a * a + b * b); r = keep_low * (c * c + d * d);
                }
                const float pl = power_[0][k] * keep + l * take, pr = power_[1][k] * keep + r * take;
                power_[0][k] = pl < 1e-25f ? 0.f : pl;
                power_[1][k] = pr < 1e-25f ? 0.f : pr;
                top = std::max(top, std::max(pl, pr));
            }
        }
        top_ = top;
        if (part + 1 < split_ * kAverage) return;
        audible_ = top > 1e-15f; // a bin at -150 dB
        if (!audible_) clear_power();
    }
    // An offset or sub-audio movement in the input must not become a random swing in the wash: 24 dB/octave below 20 Hz.
    float subsonic(uint32_t k) const {
        const double x = k * rate_ / n_ / 20, x4 = x * x * x * x, x8 = x4 * x4;
        return float(x8 / (1 + x8));
    }
    void clear_power() {
        std::fill_n(power_[0], bins_, 0.f); std::fill_n(power_[1], bins_, 0.f);
        top_ = 0; audible_ = false;
    }
    // Box average over a constant musical interval; two passes make a triangle. Running sums keep it O(bins).
    void sums(uint32_t channel, uint32_t pass, uint32_t part) {
        const float *x = pass ? scratch_ : power_[channel];
        uint32_t k0, k1;
        range(part, split_ * kSums, k0, k1);
        if (part == 0) prefix_[0] = 0;
        for (uint32_t k = k0; k < k1; ++k) prefix_[k + 1] = prefix_[k] + x[k];
    }
    void spread(uint32_t channel, uint32_t pass, uint32_t part) {
        float *y = pass ? shaped_[channel] : scratch_;
        const double amount = c_.spread * (.25 + .75 * c_.blur), reach = std::exp2(.25 * amount * amount) - 1; // up to 3 semitones
        auto at = [this](double edge) {
            const double e = std::min(std::max(edge, 0.0), double(bins_));
            const uint32_t i = std::min(uint32_t(int32_t(e)), bins_ - 1);
            return prefix_[i] + (e - i) * (prefix_[i + 1] - prefix_[i]);
        };
        uint32_t k0, k1;
        range(part, split_ * kSpread, k0, k1);
        for (uint32_t k = k0; k < k1; ++k) {
            const double h = .5 + k * reach;
            y[k] = std::max(0.f, float((at(k + .5 + h) - at(k + .5 - h)) / (2 * h)));
        }
    }
    // Tone tilt around 500 Hz, up to 6 dB per octave. Width below one half also brings the two sides' levels together.
    void shape(uint32_t part) {
        uint32_t k0, k1;
        range(part, split_ * kShape, k0, k1);
        const float tilt = c_.tone * 1.3862943611198906f, own = .5f + .5f * std::min(1.f, 2 * c_.width); // ln 4 = 6 dB in power
        for (uint32_t k = k0; k < k1; ++k) {
            const float g = tilt == 0 ? 1.f : std::exp(tilt * octave_[k]);
            const float l = shaped_[0][k] * g, r = shaped_[1][k] * g;
            shaped_[0][k] = own * l + (1 - own) * r;
            shaped_[1][k] = own * r + (1 - own) * l;
        }
    }
    void match_loudness(uint32_t part) {
        uint32_t k0, k1;
        range(part, split_ * kMatch, k0, k1);
        double before = part ? before_ : 0, after = part ? after_ : 0;
        for (uint32_t k = k0; k < k1; ++k) {
            before += double(weight_[k]) * (power_[0][k] + power_[1][k]);
            after += double(weight_[k]) * (shaped_[0][k] + shaped_[1][k]);
        }
        before_ = before;
        after_ = after;
        if (part + 1 < split_ * kMatch) return;
        const double ratio = after > 0 ? before / after : 1;
        // A bin of power P becomes a sine of amplitude sqrt(2 P); four overlapped Hann^2 windows add up to 1.5.
        gain_ = float(std::sqrt(std::clamp(ratio, .125, 8.0) * 2 / 1.5));
    }
    // Magnitudes with fresh random phases, as the spectrum of left + i right, stored in bit-reversed order.
    // Width sets how far the right side's phase may stray from the left's; the lows stay together.
    void phases(uint32_t part) {
        const uint32_t size = n_ / 2 / (split_ * kPhases), k0 = part * size, k1 = k0 + size;
        for (uint32_t k = k0; k < k1; ++k) {
            if (k == 0) { re_[0] = im_[0] = 0; re_[rev_[n_ / 2]] = im_[rev_[n_ / 2]] = 0; continue; } // no DC, no Nyquist
            const uint32_t a = random() >> 20;
            const float stray = float(int32_t(random())) * (1.f / 2147483648.f) * c_.width * std::min(1.f, float(k * rate_ / n_) * (1.f / 150.f));
            const uint32_t b = (a + uint32_t(int32_t(stray * (kTrig / 2)) + int32_t(kTrig))) & (kTrig - 1);
            const float ml = .5f * gain_ * std::sqrt(shaped_[0][k]), mr = .5f * gain_ * std::sqrt(shaped_[1][k]);
            const float lr = ml * trig_[a], li = ml * trig_[(a + 3 * kTrig / 4) & (kTrig - 1)];
            const float rr = mr * trig_[b], ri = mr * trig_[(b + 3 * kTrig / 4) & (kTrig - 1)];
            const uint32_t p = rev_[k], q = rev_[n_ - k];
            re_[p] = lr - ri; im_[p] = li + rr;  // L + iR
            re_[q] = lr + ri; im_[q] = rr - li;  // conj L + i conj R
        }
    }
    void add(uint32_t part) {
        const uint32_t size = n_ / (split_ * kAdd), mask = 2 * n_ - 1;
        for (uint32_t j = part * size, e = j + size; j < e; ++j) {
            const uint32_t i = (start_out_ + j) & mask;
            out_[0][i] += re_[j] * window_[j];
            out_[1][i] += im_[j] * window_[j];
        }
        live_ = n_ + frame_delay();
    }
    uint32_t random() { // PCG-XSH-RR style output over a 64-bit LCG
        const uint64_t s = rng_;
        rng_ = s * 6364136223846793005ull + 1442695040888963407ull;
        const uint32_t x = uint32_t(((s >> 18) ^ s) >> 27), r = uint32_t(s >> 59);
        return (x >> r) | (x << ((32 - r) & 31));
    }

    double rate_ = 48000, before_ = 0, after_ = 0;
    uint32_t n_ = 0, bins_ = 0, hop_ = 0, split_ = 2, stages_ = 0, pos_ = 0, out_pos_ = 0, start_ = 0, start_out_ = 0, unit_ = 0, subsonic_ = 0, quiet_ = 0, live_ = 0;
    uint64_t rng_ = 1, seed_ = 1;
    float gain_ = 1, top_ = 0;
    bool analyse_ = false, audible_ = false;
    Controls c_{};
    double *prefix_ = nullptr;
    uint32_t *rev_ = nullptr;
    float *cos_ = nullptr, *sin_ = nullptr, *window_ = nullptr, *re_ = nullptr, *im_ = nullptr, *scratch_ = nullptr, *weight_ = nullptr, *octave_ = nullptr, *trig_ = nullptr;
    float *in_[2]{}, *out_[2]{}, *power_[2]{}, *shaped_[2]{};
};

// The direct sound on its way into the wash: attacks are softened into swells, then it sinks behind a low-pass.
// No latency, and exactly the input at blur 0.
class Melt {
  public:
    void init(double rate) {
        rate_ = rate;
        fast_up_ = coef(.001); fast_down_ = coef(.06); slow_up_ = coef(.12);
        reset();
    }
    void reset() { fast_ = slow_ = low_[0] = low_[1] = 0; blur_ = -1; }
    bool silent() const { return fast_ == 0 && slow_ == 0 && low_[0] == 0 && low_[1] == 0; }
    void step(float &l, float &r, float blur) {
        const float x = std::max(std::fabs(l), std::fabs(r));
        fast_ = flush(fast_ + (x > fast_ ? fast_up_ : fast_down_) * (x - fast_));
        slow_ = fast_ < slow_ ? fast_ : flush(slow_ + slow_up_ * (fast_ - slow_));
        if (blur != blur_) { // veil: 18 kHz down to 1.2 kHz
            blur_ = blur;
            veil_ = coef(1 / (6.2831853f * 18000.f * std::exp(-2.70805f * blur)));
            soft_ = blur * blur;
        }
        low_[0] = flush(low_[0] + veil_ * (l - low_[0]));
        low_[1] = flush(low_[1] + veil_ * (r - low_[1]));
        if (blur <= 0) return;
        const float g = fast_ > 1e-9f ? 1 - soft_ * (1 - slow_ / fast_) : 1.f;
        l = g * (l + soft_ * (low_[0] - l));
        r = g * (r + soft_ * (low_[1] - r));
    }

  private:
    static float flush(float v) { return std::fabs(v) < 1e-15f ? 0.f : v; }
    float coef(double seconds) const { return float(1 - std::exp(-1 / (seconds * rate_))); }
    double rate_ = 48000;
    float fast_up_ = 1, fast_down_ = 1, slow_up_ = 1, fast_ = 0, slow_ = 0, low_[2]{}, blur_ = -1, veil_ = 1, soft_ = 0;
};

} // namespace spectral_blur
