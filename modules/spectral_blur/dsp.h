// SPDX-License-Identifier: GPL-3.0-only
// fx.spectral_blur: sweeps a patch between its separate parts and one slowly evolving wash. Kernel: blur.h.
#pragma once
#include "blur.h"
#include "wirescape_sdk.h"

namespace spectral_blur {
enum Param : uint8_t { BLUR, TIME, SPREAD, TONE, WIDTH, FREEZE, MIX, COUNT };
enum Input : uint8_t { IN_LEFT, IN_RIGHT, IN_FREEZE };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct SpectralBlur {
    static constexpr ws::Info info{"fx.spectral_blur", "Spectral Blur", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("freeze", "Freeze", WS2_GATE, WS2_FIRST)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        ws::param("blur", "Blur", 0.f, 1.f, .5f, "", kMod, WS2_LINEAR, BLUR),
        ws::param("time", "Time", 1.f, 60.f, 12.f, "s", kMod, WS2_LOG, TIME),
        ws::param("spread", "Spread", 0.f, 1.f, .1f, "", kMod, WS2_LINEAR, SPREAD),
        ws::param("tone", "Tone", -1.f, 1.f, -.15f, "", kMod, WS2_LINEAR, TONE),
        ws::param("width", "Width", 0.f, 1.f, .7f, "", kMod, WS2_LINEAR, WIDTH),
        ws::param("freeze", "Freeze", 0.f, 1.f, 0.f, "", WS2_STEPPED | kMod, WS2_LINEAR, FREEZE, 4, 1),
        ws::param("mix", "Mix", 0.f, 1.f, 1.f, "", kMod, WS2_LINEAR, MIX)};

    static ws2_memory memory_requirements(const ws2_config &c) {
        return {sizeof(ws2_memory), 0, Wash::storage_words(c.sample_rate) * sizeof(float), 64};
    }
    bool prepare(const ws::Setup &s) {
        auto *p = static_cast<float *>(s.alloc(Wash::storage_words(s.sample_rate()) * sizeof(float), 64, WS2_LARGE));
        if (!p) return false;
        wash_.init(s.sample_rate(), p, uint32_t(s.config.seed));
        melt_.init(s.sample_rate());
        glide_ = float(1 - std::exp(-1 / (.008 * s.sample_rate())));
        primed_ = false;
        return true;
    }
    void reset() {
        wash_.reset();
        melt_.reset();
        primed_ = false;
    }
    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1);
        lout.set_channels(1);
        rout.set_channels(1);
        float *lo = lout.ch(0), *ro = rout.ch(0);
        const ws::Channel in_l = b.in(IN_LEFT).ch(0), in_r = b.in(IN_RIGHT).ch(0);
        const ws::Channel blur = b.param(BLUR).ch(0), mix = b.param(MIX).ch(0);
        const bool stereo = b.in(IN_RIGHT).connected(), mono_right = stereo && !b.in(IN_LEFT).connected();
        if (!primed_) {
            blur_ = control(blur[0], BLUR);
            mix_ = control(mix[0], MIX);
            update_gains();
            primed_ = true;
        }
        bool zero = true;
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const bool moved = glide(blur_, control(blur[i], BLUR)) | glide(mix_, control(mix[i], MIX));
            if (moved) update_gains();
            // One patched side feeds both.
            const float l = finite(mono_right ? in_r[i] : in_l[i]), r = stereo ? finite(in_r[i]) : l;
            float wl, wr, dl = l, dr = r;
            wash_.step(l, r, wl, wr, [&] { return read(b, i); });
            melt_.step(dl, dr, blur_);
            lo[i] = dry_ * l + direct_ * dl + wet_ * wl;
            ro[i] = dry_ * r + direct_ * dr + wet_ * wr;
            zero &= lo[i] == 0 && ro[i] == 0;
        }
        const bool still = zero && b.in(IN_LEFT).constant() && b.in(IN_RIGHT).constant() && wash_.silent() && melt_.silent();
        lout.mark_constant(still);
        rout.mark_constant(still);
    }

  private:
    static float finite(float x) { return std::isfinite(x) ? std::clamp(x, -100.f, 100.f) : 0.f; }
    static float control(float v, Param p) {
        return std::isfinite(v) ? std::clamp(v, params[p].minimum, params[p].maximum) : params[p].initial;
    }
    bool glide(float &value, float target) const {
        if (value == target) return false;
        const float before = value;
        value += glide_ * (target - value);
        if (std::fabs(target - value) < 1e-5f || value == before) value = target; // float steps can stall short of it
        return true;
    }
    Controls read(const ws::Block &b, uint32_t i) const {
        auto at = [&](Param p) { return control(b.param(p).value(0, i), p); };
        return {at(BLUR), at(TIME), at(SPREAD), at(TONE), at(WIDTH), at(FREEZE) >= .5f || b.in(IN_FREEZE).value(0, i) >= .5f};
    }
    // Direct and wash are unrelated signals, so equal-power gains keep the level through the sweep. Mix crosses the
    // input with that result; the part they share (the direct sound) is taken out of the sum's level.
    void update_gains() {
        constexpr float half_pi = 1.5707963267948966f;
        const float d = blur_ >= 1 ? 0.f : std::cos(blur_ * half_pi), w = blur_ <= 0 ? 0.f : std::sin(blur_ * half_pi);
        const float c = mix_ >= 1 ? 0.f : std::cos(mix_ * half_pi), s = mix_ <= 0 ? 0.f : std::sin(mix_ * half_pi);
        const float level = 1 / std::sqrt(1 + 2 * c * s * d);
        dry_ = c * level;
        direct_ = s * d * level;
        wet_ = s * w * level;
    }
    Wash wash_;
    Melt melt_;
    bool primed_ = false;
    float glide_ = 1, blur_ = 0, mix_ = 1, dry_ = 0, direct_ = 1, wet_ = 0;
};
} // namespace spectral_blur
