// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The adapter's only view of the upstream processor. No upstream header is included here, so
// module wrappers compiled in the built-in registry (which see other ports' include paths and
// forced includes) never parse upstream code. core.cpp holds everything that does.
#include <cstddef>
#include <cstdint>

namespace texture_cloud {
constexpr uint32_t kBlock = 32;               // upstream core block (clouds/clouds.cc codec block)
constexpr size_t kLargeBytes = 118784;        // clouds/clouds.cc block_mem
constexpr size_t kSmallBytes = 65536 - 128;   // clouds/clouds.cc block_ccm
constexpr size_t kProcessorBytes = 16384;     // >= sizeof(GranularProcessor), checked in core.cpp

struct Frame16 { int16_t l, r; }; // layout of clouds::ShortFrame, checked in core.cpp
struct FrameF { float l, r; };    // layout of clouds::FloatFrame, checked in core.cpp

// Mode 4, Shimmer (Oliverb). It has its own engine memory rather than Clouds' reverb workspace.
constexpr int32_t kModeCount = 5, kShimmerMode = 4;
constexpr size_t kReverbWords = 16384;                        // Oliverb's FxEngine<16384, FORMAT_16_BIT>
constexpr size_t kReverbBytes = kReverbWords * sizeof(uint16_t);
constexpr uint32_t kPreDelayFrames = 8192;                    // 256 ms at 32 kHz, delay = position x 8192
constexpr size_t kPreDelayBytes = kPreDelayFrames * sizeof(FrameF);
constexpr size_t kShimmerBytes = 1024;                        // >= sizeof(Oliverb), checked in core.cpp

// What upstream reads once per core block, from the effective channel-0 values at the block's
// first frame (unclamped; Core::run clamps as upstream's control scaler does).
struct Controls {
    int32_t mode = 0, quality = 0;
    float position = .5f, size = .5f, pitch = 0.f, density = .5f, texture = .5f;
    float mix = .5f, spread = .5f, feedback = 0.f, reverb = 0.f;
    bool freeze = false, trigger = false, gate = false;
};

// The Oliverb engine stage on its own: Parasites' mapping (granular_processor.cc:189-226) from the
// (already clamped) controls, then Oliverb::Process in place. Oliverb in zeroed caller storage, as
// the firmware's static object is: RandomOscillator::Init leaves phase_, phase_increment_ and
// direction_ to that. Every call runs inside the given RNG scope (the oscillators draw from it).
class Shimmer {
public:
    Shimmer() = default;
    Shimmer(const Shimmer &) = delete;
    Shimmer &operator=(const Shimmer &) = delete;
    ~Shimmer();
    void attach(uint16_t *buffer) { buffer_ = buffer; }
    // Zero storage and engine buffer, placement-new, Init (as Parasites' non-benign switch does).
    void init(uint32_t &rng);
    void process(uint32_t &rng, const Controls &c, FrameF *io, size_t frames);

private:
    alignas(16) unsigned char storage_[kShimmerBytes]{};
    void *oliverb_ = nullptr;
    uint16_t *buffer_ = nullptr;
};

// GranularProcessor (modes 0-3) and Shimmer (mode 4) in caller storage. All calls run inside the
// per-instance RNG scope.
class Core {
public:
    Core() = default;
    Core(const Core &) = delete;
    Core &operator=(const Core &) = delete;
    ~Core();
    void attach(uint8_t *large, uint8_t *small, uint16_t *reverb, FrameF *predelay) {
        large_ = large;
        small_ = small;
        shimmer_.attach(reverb);
        predelay_ = predelay;
    }
    bool attached() const { return large_ && small_ && predelay_; }
    // Zero storage and buffers, placement-new, Init, then Prepare (as clouds_test.cc).
    void rebuild(uint32_t &rng);
    // One block. Modes 0-3: set mode, quality and parameters, then Process and Prepare
    // (clouds/test/clouds_test.cc:148-149). Mode 4: pre-delay, Shimmer, dry/wet crossfade and
    // SoftConvert (Parasites granular_processor.cc:404-436). Entering mode 4 gives one silent
    // block and re-initialises Shimmer; leaving it gives one silent block while the Clouds
    // processor resumes from its own state.
    void run(uint32_t &rng, const Controls &c, Frame16 *in, Frame16 *out);
    bool shimmer_active() const { return in_shimmer_; }
    // Read-only views for tests.
    bool frozen() const;
    int32_t quality() const;
    bool gate() const;
    bool trigger() const;

private:
    void run_shimmer(uint32_t &rng, const Controls &k, Frame16 *in, Frame16 *out);
    alignas(16) unsigned char storage_[kProcessorBytes]{};
    void *processor_ = nullptr;
    uint8_t *large_ = nullptr, *small_ = nullptr;
    Shimmer shimmer_;
    FrameF *predelay_ = nullptr;
    uint32_t write_ = 0;      // pre-delay write index
    float dry_wet_ = 0.f;     // the crossfade's interpolator state (GranularProcessor::Init sets 0)
    bool in_shimmer_ = false;
};
} // namespace texture_cloud
