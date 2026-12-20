// SPDX-License-Identifier: GPL-3.0-only
// The only adapter translation unit that includes upstream headers. Built into
// texture_cloud_upstream with the same flags and forced include as the upstream sources.
#include "rng_scope.hpp"
#include "clouds/dsp/granular_processor.h"
// Mode 4: the build overlay's Parasites oliverb.h, against eurorack's fx_engine.h with
// patches/fx-engine-oliverb.patch (one clouds::FxEngine in the binary).
#include "clouds/dsp/fx/oliverb.h"
#include "stmlib/dsp/parameter_interpolator.h"
#include "stmlib/dsp/units.h"
#include "core.h"
#include <algorithm>
#include <cstring>
#include <new>

namespace texture_cloud {
static_assert(sizeof(clouds::GranularProcessor) <= kProcessorBytes, "raise kProcessorBytes");
static_assert(alignof(clouds::GranularProcessor) <= 16, "processor alignment");
static_assert(sizeof(clouds::ShortFrame) == sizeof(Frame16) && offsetof(clouds::ShortFrame, r) == offsetof(Frame16, r),
              "ShortFrame layout");
static_assert(sizeof(clouds::FloatFrame) == sizeof(FrameF) && offsetof(clouds::FloatFrame, r) == offsetof(FrameF, r),
              "FloatFrame layout");
static_assert(sizeof(clouds::Oliverb) <= kShimmerBytes, "raise kShimmerBytes");
static_assert(alignof(clouds::Oliverb) <= 16, "Oliverb alignment");

namespace {
clouds::GranularProcessor &get(void *p) { return *static_cast<clouds::GranularProcessor *>(p); }
const clouds::GranularProcessor &get(const void *p) { return *static_cast<const clouds::GranularProcessor *>(p); }
float unit(float v) { return std::clamp(v, 0.f, 1.f); }
clouds::Oliverb &reverb(void *p) { return *static_cast<clouds::Oliverb *>(p); }
// What upstream's control scaler would hand the processor.
Controls clamped(const Controls &c) {
    Controls k = c;
    k.position = unit(c.position);
    k.size = unit(c.size);
    k.pitch = std::clamp(c.pitch, -48.f, 48.f); // cv_scaler.cc:194 clamps the summed pitch
    k.density = unit(c.density);
    k.texture = unit(c.texture);
    k.mix = unit(c.mix);
    k.spread = unit(c.spread);
    k.feedback = unit(c.feedback);
    k.reverb = unit(c.reverb);
    return k;
}
} // namespace

Shimmer::~Shimmer() {
    if (oliverb_) reverb(oliverb_).~Oliverb();
}

void Shimmer::init(uint32_t &rng) {
    RngScope scope(rng);
    if (oliverb_) reverb(oliverb_).~Oliverb();
    std::memset(storage_, 0, sizeof(storage_));
    std::memset(buffer_, 0, kReverbBytes);
    oliverb_ = new (storage_) clouds::Oliverb();
    reverb(oliverb_).Init(buffer_);
}

void Shimmer::process(uint32_t &rng, const Controls &c, FrameF *io, size_t frames) {
    using namespace stmlib;
    clouds::Oliverb &oliverb_ = reverb(this->oliverb_);
    // Parasites clouds/dsp/granular_processor.cc:189-226.
    oliverb_.set_diffusion(0.3f + 0.5f * c.spread);
    oliverb_.set_size(0.05f + 0.94f * c.size);
    oliverb_.set_mod_rate(c.feedback);
    oliverb_.set_mod_amount(c.reverb * 300.0f);
    oliverb_.set_ratio(SemitonesToRatio(c.pitch));

    const float x = c.pitch;
    const float limit = 0.7f;
    const float slew = 0.4f;
    const float wet =
        x < -limit ? 1.0f :
        x < -limit + slew ? 1.0f - (x + limit) / slew :
        x < limit - slew ? 0.0f :
        x < limit ? 1.0f + (x - limit) / slew :
        1.0f;
    oliverb_.set_pitch_shift_amount(wet);

    if (c.freeze) {
        oliverb_.set_input_gain(0.0f);
        oliverb_.set_decay(1.0f);
        oliverb_.set_lp(1.0f);
        oliverb_.set_hp(0.0f);
    } else {
        // Upstream's abs() is the float overload (using namespace std).
        oliverb_.set_decay(c.density * 1.3f + 0.15f * std::fabs(c.pitch) / 24.0f);
        oliverb_.set_input_gain(0.5f);
        const float lp = c.texture < 0.5f ? c.texture * 2.0f : 1.0f;
        const float hp = c.texture > 0.5f ? (c.texture - 0.5f) * 2.0f : 0.0f;
        oliverb_.set_lp(0.03f + 0.9f * lp);
        oliverb_.set_hp(0.01f + 0.2f * hp);
    }
    RngScope scope(rng);
    oliverb_.Process(reinterpret_cast<clouds::FloatFrame *>(io), frames);
}

Core::~Core() {
    if (processor_) get(processor_).~GranularProcessor();
}

void Core::rebuild(uint32_t &rng) {
    RngScope scope(rng);
    if (processor_) get(processor_).~GranularProcessor();
    // The firmware's processor and buffers are static, so zeroed: Init leaves silence_ and the
    // filter memories to that.
    std::memset(storage_, 0, sizeof(storage_));
    processor_ = new (storage_) clouds::GranularProcessor();
    std::memset(large_, 0, kLargeBytes);
    std::memset(small_, 0, kSmallBytes);
    auto &p = get(processor_);
    p.Init(large_, kLargeBytes, small_, kSmallBytes);
    p.Prepare();
    std::memset(predelay_, 0, kPreDelayBytes);
    write_ = 0;
    dry_wet_ = 0.f;
    in_shimmer_ = false; // a first block in mode 4 enters it (one silent block, then Init)
}

void Core::run(uint32_t &rng, const Controls &c, Frame16 *in, Frame16 *out) {
    const Controls k = clamped(c);
    if (k.mode == kShimmerMode) {
        run_shimmer(rng, k, in, out);
        return;
    }
    auto &processor = get(processor_);
    processor.set_playback_mode(static_cast<clouds::PlaybackMode>(std::clamp(k.mode, 0, 3)));
    processor.set_quality(std::clamp(k.quality, 0, 3));
    clouds::Parameters &p = *processor.mutable_parameters();
    p.position = k.position;
    p.size = k.size;
    p.pitch = k.pitch;
    p.density = k.density;
    p.texture = k.texture;
    p.dry_wet = k.mix;
    p.stereo_spread = k.spread;
    p.feedback = k.feedback;
    p.reverb = k.reverb;
    p.freeze = k.freeze; // re-asserted every block: a buffer re-lay in Prepare clears it
    p.trigger = k.trigger;
    p.gate = k.gate;
    {
        RngScope scope(rng);
        processor.Process(reinterpret_cast<clouds::ShortFrame *>(in), reinterpret_cast<clouds::ShortFrame *>(out), kBlock);
        processor.Prepare();
    }
    dry_wet_ = k.mix; // where the processor's own dry/wet interpolator ends the block
    if (in_shimmer_) {
        // Leaving mode 4 is a non-benign switch in Parasites (granular_processor.cc:524-531): one
        // silent block. The Clouds processor has run this block from its own state.
        std::fill_n(out, kBlock, Frame16{});
        in_shimmer_ = false;
    }
}

void Core::run_shimmer(uint32_t &rng, const Controls &k, Frame16 *in, Frame16 *out) {
    if (!in_shimmer_) {
        // Entering mode 4: one silent block, then Oliverb::Init, which clears its buffer
        // (granular_processor.cc:291-293 and 524-573). The pre-delay starts empty too.
        std::fill_n(out, kBlock, Frame16{});
        shimmer_.init(rng);
        std::memset(predelay_, 0, kPreDelayBytes);
        write_ = 0;
        in_shimmer_ = true;
        return;
    }
    FrameF wet[kBlock];
    // A plain stereo pre-delay of position x 8192 frames, in place of Parasites' WSOLA player. It
    // keeps recording while frozen (Parasites records in this mode even when frozen, line 84).
    const uint32_t delay = std::min<uint32_t>(kPreDelayFrames, static_cast<uint32_t>(k.position * float(kPreDelayFrames)));
    for (uint32_t i = 0; i < kBlock; ++i) {
        const FrameF x{static_cast<float>(in[i].l) / 32768.0f, static_cast<float>(in[i].r) / 32768.0f};
        wet[i] = delay == 0 ? x : predelay_[(write_ + kPreDelayFrames - delay) % kPreDelayFrames];
        predelay_[write_] = x;
        write_ = (write_ + 1) % kPreDelayFrames;
    }
#ifdef __EMSCRIPTEN__
    // In silence the shimmer's reverb and pitch shifters ring down into denormal numbers, which
    // WebAssembly can't flush to zero and which are very slow. A -294 dB floor on every other sample
    // (DC plus Nyquist, so its filters keep part of it) keeps them normal. Desktop flushes instead.
    for (uint32_t i = 0; i < kBlock; ++i) {
        const float floor = (i & 1) ? 2e-15f : 0.f;
        wet[i].l += floor;
        wet[i].r += floor;
    }
#endif
    shimmer_.process(rng, k, wet, kBlock);
    // No feedback, diffuser, pitch shifter, filters or Clouds reverb in this mode (Parasites lines
    // 319, 347, 421). The dry/wet crossfade and SoftConvert, lines 404-436.
    const float post_gain = 1.2f;
    stmlib::ParameterInterpolator dry_wet_mod(&dry_wet_, k.mix, size_t(kBlock));
    for (uint32_t i = 0; i < kBlock; ++i) {
        const float dry_wet = dry_wet_mod.Next();
        const float fade_in = stmlib::Interpolate(clouds::lut_xfade_in, dry_wet, 16.0f);
        const float fade_out = stmlib::Interpolate(clouds::lut_xfade_out, dry_wet, 16.0f);
        const float l = static_cast<float>(in[i].l) / 32768.0f;
        const float r = static_cast<float>(in[i].r) / 32768.0f;
        out[i].l = stmlib::SoftConvert(l * fade_out + wet[i].l * post_gain * fade_in);
        out[i].r = stmlib::SoftConvert(r * fade_out + wet[i].r * post_gain * fade_in);
    }
}

bool Core::frozen() const { return get(processor_).frozen(); }
int32_t Core::quality() const { return get(processor_).quality(); }
bool Core::gate() const { return get(processor_).parameters().gate; }
bool Core::trigger() const { return get(processor_).parameters().trigger; }
} // namespace texture_cloud
