// SPDX-License-Identifier: GPL-3.0-only
// Oracle reference for mode 4: Parasites' own Oliverb, compiled against the fetched Parasites
// clouds/ tree (its fx_engine.h, resources.h and resources.cc), the pinned stmlib and the same RNG
// shim. Not part of the module. Prints one hash per oracle case; the oracle test compares them with
// `abi2_texture_cloud_tests --oliverb-hashes` (patches/compare_oliverb.cmake).
#include "rng_scope.hpp" // before upstream headers
#include "clouds/dsp/frame.h" // oliverb.h uses FloatFrame without including it
#include "clouds/dsp/fx/oliverb.h"
#include "stmlib/dsp/units.h"
#include "oliverb_oracle.h"
#include <cstdlib>
#include <memory>
#include <new>

using namespace std;
using namespace stmlib;
using namespace texture_cloud;

namespace {
struct Reference {
    // Zeroed, as the firmware's static processor is: RandomOscillator::Init and Oliverb::Init leave
    // some state to that.
    std::unique_ptr<unsigned char[]> storage = std::make_unique<unsigned char[]>(sizeof(clouds::Oliverb) + 16);
    std::unique_ptr<uint16_t[]> buffer = std::make_unique<uint16_t[]>(16384);
    clouds::Oliverb *reverb = nullptr;
    uint32_t rng = oracle::rng();
    Reference() {
        void *aligned = storage.get() + (16 - reinterpret_cast<uintptr_t>(storage.get()) % 16) % 16;
        reverb = new (aligned) clouds::Oliverb();
        RngScope scope(rng);
        reverb->Init(buffer.get());
    }
    ~Reference() { reverb->~Oliverb(); }
    void operator()(const Controls &parameters_, FrameF *io, size_t size) {
        clouds::Oliverb &oliverb_ = *reverb;
        // Parasites clouds/dsp/granular_processor.cc:189-226, verbatim but for the field names.
        oliverb_.set_diffusion(0.3f + 0.5f * parameters_.spread);
        oliverb_.set_size(0.05f + 0.94f * parameters_.size);
        oliverb_.set_mod_rate(parameters_.feedback);
        oliverb_.set_mod_amount(parameters_.reverb * 300.0f);
        oliverb_.set_ratio(SemitonesToRatio(parameters_.pitch));

        float x = parameters_.pitch;
        const float limit = 0.7f;
        const float slew = 0.4f;

        float wet =
          x < -limit ? 1.0f :
          x < -limit + slew ? 1.0f - (x + limit) / slew:
          x < limit - slew ? 0.0f :
          x < limit ? 1.0f + (x - limit) / slew:
          1.0f;
        oliverb_.set_pitch_shift_amount(wet);

        if (parameters_.freeze) {
          oliverb_.set_input_gain(0.0f);
          oliverb_.set_decay(1.0f);
          oliverb_.set_lp(1.0f);
          oliverb_.set_hp(0.0f);
        } else {
          oliverb_.set_decay(parameters_.density * 1.3f
                           + 0.15f * abs(parameters_.pitch) / 24.0f);
          oliverb_.set_input_gain(0.5f);
          float lp = parameters_.texture < 0.5f ?
            parameters_.texture * 2.0f : 1.0f;
          float hp = parameters_.texture > 0.5f ?
            (parameters_.texture - 0.5f) * 2.0f : 0.0f;
          oliverb_.set_lp(0.03f + 0.9f * lp);
          oliverb_.set_hp(0.01f + 0.2f * hp);
        }
        RngScope scope(rng);
        oliverb_.Process(reinterpret_cast<clouds::FloatFrame *>(io), size);
    }
};
} // namespace

int main() {
    static_assert(sizeof(clouds::FloatFrame) == sizeof(FrameF), "FloatFrame layout");
    for (int which = 0; which < oracle::kCases; ++which) {
        Reference reference;
        const oracle::Result r = oracle::run(which, reference);
        if (!(r.rms > 1e-3)) {
            std::printf("oliverb %s silent\n", oracle::name(which));
            return EXIT_FAILURE;
        }
        oracle::print(which, r);
    }
    return EXIT_SUCCESS;
}
