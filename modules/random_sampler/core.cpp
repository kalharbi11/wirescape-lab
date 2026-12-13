// SPDX-License-Identifier: GPL-3.0-only
// The only adapter translation unit that includes upstream headers. Built into
// random_sampler_upstream with the same flags as the upstream sources.
//
// Core::run is the firmware's Process() (marbles/marbles.cc:181-417 at the pinned revision), copied
// in its order: Déjà vu dead band and lock, loop length, T settings and Process, note filter on the
// external X voltage, X and Y group settings, XY clock source, XY Process, output loop with the
// gate delay tail. cv_reader is replaced by Controls (the parameters' effective values at the
// block start); the clock self-patching detector, scale recording, test modes and the UI are left
// out (DESIGN.md "Limitations").
#include "core.h"
#include "marbles/io_buffer.h"
#include "marbles/note_filter.h"
#include "marbles/random/random_generator.h"
#include "marbles/random/random_stream.h"
#include "marbles/random/t_generator.h"
#include "marbles/random/x_y_generator.h"
#include "stmlib/dsp/hysteresis_quantizer.h"
#include "stmlib/utils/gate_flags.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace marbles {
extern const Scale preset_scales[6]; // generated from marbles/settings.cc (upstream.cmake)
}

namespace random_sampler {
namespace {
using namespace marbles;
using stmlib::GateFlags;

static_assert(kGateHigh == stmlib::GATE_FLAG_HIGH && kGateRising == stmlib::GATE_FLAG_RISING &&
                  kGateFalling == stmlib::GATE_FLAG_FALLING && sizeof(GateFlags) == 1,
              "gate flag bits");
static_assert(kBlock == marbles::kBlockSize, "block size");
// marbles/settings.h DejaVuState (settings.h pulls in the flash and ADC drivers, so not included).
enum DejaVuState { DEJA_VU_OFF, DEJA_VU_ON, DEJA_VU_LOCKED };
static_assert(kCvOutputs == marbles::kNumChannels && kGateOutputs == marbles::kNumGateOutputs, "output counts");

// marbles.cc:181-208.
const Ratio y_divider_ratios[] = {
    {1, 64}, {1, 48}, {1, 32}, {1, 24}, {1, 16}, {1, 12}, {1, 8}, {1, 6}, {1, 4}, {1, 3}, {1, 2}, {1, 1},
};
const int loop_length[] = {
    1,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    5, 5, 5, 5,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    7, 7,
    8, 8, 8, 8, 8, 8, 8, 8, 8,
    10, 10, 10,
    12, 12, 12, 12, 12, 12, 12,
    14, 14,
    16};

// The firmware's file-scope state (static, so zero before Init) plus the generators.
struct Engine {
    RandomGenerator random_generator;
    RandomStream random_stream;
    TGenerator t_generator;
    XYGenerator xy_generator;
    stmlib::HysteresisQuantizer2 deja_vu_length_quantizer;
    NoteFilter note_filter;
    float ramp_buffer[kBlockSize * 4];
    bool gates[kBlockSize * 2];
    float voltages[kBlockSize * 4];
    Ramps ramps;
    GroupSettings x, y;
    bool gate_output[kNumGateOutputs][kBlockSize + kMaximumGateDelay];
    bool gate_delay_tail[kNumGateOutputs][kGateDelay];
    bool deja_vu_lock;
    int deja_vu_length;
};
static_assert(sizeof(Engine) <= kEngineBytes, "raise kEngineBytes");
static_assert(alignof(Engine) <= 16, "engine alignment");

Engine &get(void *p) { return *static_cast<Engine *>(p); }
const Engine &get(const void *p) { return *static_cast<const Engine *>(p); }

// cv_reader.cc clamps each channel to [min, max]; settings.cc constrains the stored state.
float bounded(float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}
float unit(float v, float fallback) { return bounded(v, 0.f, 1.f, fallback); }
int stepped(int32_t v, int32_t hi) { return std::clamp<int32_t>(v, 0, hi); }
} // namespace

Core::~Core() {
    if (engine_) get(engine_).~Engine();
}

void Core::init(uint32_t seed) {
    if (engine_) get(engine_).~Engine();
    std::memset(storage_, 0, sizeof(storage_));
    engine_ = new (storage_) Engine();
    Engine &e = get(engine_);
    // marbles.cc Init(), the DSP part, in its order.
    e.note_filter.Init();
    e.deja_vu_length_quantizer.Init(sizeof(loop_length) / sizeof(int), 0.25f, false);
    e.random_generator.Init(seed);
    e.random_stream.Init(&e.random_generator);
    e.t_generator.Init(&e.random_stream, static_cast<float>(kCoreRate));
    e.xy_generator.Init(&e.random_stream, static_cast<float>(kCoreRate));
    for (int i = 0; i < 6; ++i) e.xy_generator.LoadScale(i, preset_scales[i]);
    e.deja_vu_lock = false;
    e.deja_vu_length = 1;
}

bool Core::deja_vu_lock() const { return get(engine_).deja_vu_lock; }
int Core::deja_vu_length() const { return get(engine_).deja_vu_length; }

void Core::run(const Controls &c, const uint8_t *t_clock_flags, const uint8_t *xy_clock_flags, BlockOut &out) {
    Engine &e = get(engine_);
    const size_t size = kBlockSize;
    // cv_reader.Process(...) -> parameters[]: here the effective parameter values.
    const float p_deja_vu = unit(c.deja_vu, 0.f);
    const float p_length = unit(c.length, .5f);
    const float p_rate = bounded(c.rate, -120.f, 120.f, 0.f);
    const float p_t_bias = unit(c.t_bias, .5f);
    const float p_t_jitter = unit(c.t_jitter, 0.f);
    const float p_x_spread = unit(c.x_spread, .5f);
    const float p_x_bias = unit(c.x_bias, .5f);
    const float p_x_steps = unit(c.x_steps, .5f);
    // settings.state(): the stepped parameters.
    const int t_deja_vu = stepped(c.t_deja_vu, DEJA_VU_LOCKED), x_deja_vu = stepped(c.x_deja_vu, DEJA_VU_LOCKED);
    const int t_model = stepped(c.t_model, 5), t_range = stepped(c.t_range, 2);
    const int x_control_mode = stepped(c.x_mode, 2), x_range = stepped(c.x_range, 2);
    const int x_scale = stepped(c.x_scale, 5), y_range = stepped(c.y_range, 2);
    const bool x_register_mode = c.external != 0;

    float deja_vu = p_deja_vu;

    //  Deadband near 12 o'clock for the deja vu parameter.
    const float d = fabsf(deja_vu - 0.5f);
    if (d > 0.03f) {
        e.deja_vu_lock = false;
    } else if (d < 0.02f) {
        e.deja_vu_lock = true;
    }
    if (deja_vu < 0.47f) {
        deja_vu *= 1.06382978723f;
    } else if (deja_vu > 0.53f) {
        deja_vu = 0.5f + (deja_vu - 0.53f) * 1.06382978723f;
    } else {
        deja_vu = 0.5f;
    }

    const GateFlags *t_clock = t_clock_flags;
    const GateFlags *xy_clock = xy_clock_flags;

    // Determine the clock source for the XY section. The self-patching detector is not
    // ported: a connected xy_clock is external.
    ClockSource xy_clock_source = CLOCK_SOURCE_INTERNAL_T1_T2_T3;
    if (c.xy_patched) {
        xy_clock_source = CLOCK_SOURCE_EXTERNAL;
    }

    // Generate gates for T-section.
    e.ramps.master = &e.ramp_buffer[0];
    e.ramps.external = &e.ramp_buffer[kBlockSize];
    e.ramps.slave[0] = &e.ramp_buffer[kBlockSize * 2];
    e.ramps.slave[1] = &e.ramp_buffer[kBlockSize * 3];

    const int deja_vu_length = e.deja_vu_length_quantizer.Lookup(loop_length, p_length);
    e.deja_vu_length = deja_vu_length;

    // The firmware's explicit reset (hidden gate on the T jitter jack) is the reset input.
    bool t_section_reset = c.reset;

    e.t_generator.set_model(TGeneratorModel(t_model));
    e.t_generator.set_range(TGeneratorRange(t_range));
    e.t_generator.set_rate(p_rate);
    e.t_generator.set_bias(p_t_bias);
    e.t_generator.set_jitter(p_t_jitter);
    e.t_generator.set_deja_vu(t_deja_vu == DEJA_VU_LOCKED ? 0.5f : (t_deja_vu == DEJA_VU_ON ? deja_vu : 0.0f));
    e.t_generator.set_length(deja_vu_length);
    e.t_generator.set_pulse_width_mean(unit(c.pw_mean, .5f));
    e.t_generator.set_pulse_width_std(unit(c.pw_random, 0.f));
    e.t_generator.Process(c.t_patched, &t_section_reset, t_clock, e.ramps, e.gates, size);

    // Generate voltages for X-section. Both X-spread ADC channels read the same jack.
    const float note_cv = bounded(c.x_ext / 5.f, -1.f, 1.f, 0.f);
    float u = e.note_filter.Process(0.5f * (note_cv + 1.0f));

    GroupSettings &x = e.x, &y = e.y;
    x.control_mode = ControlMode(x_control_mode);
    x.voltage_range = VoltageRange(x_range % 3);
    x.register_mode = x_register_mode;
    x.register_value = u;

    x.spread = p_x_spread;
    x.bias = p_x_bias;
    x.steps = p_x_steps;
    x.deja_vu = x_deja_vu == DEJA_VU_LOCKED ? 0.5f : (x_deja_vu == DEJA_VU_ON ? deja_vu : 0.0f);
    x.length = deja_vu_length;
    x.ratio.p = 1;
    x.ratio.q = 1;

    y.control_mode = CONTROL_MODE_IDENTICAL;
    y.voltage_range = VoltageRange(y_range);
    y.register_mode = false;
    y.register_value = 0.0f;
    y.spread = unit(c.y_spread, .5f);
    y.bias = unit(c.y_bias, .5f);
    y.steps = unit(c.y_steps, 0.f);
    y.deja_vu = 0.0f;
    y.length = 1;
    // y_divider_ratios[state.y_divider * 12 >> 8], with the 8-bit state as a 0..1 value.
    y.ratio = y_divider_ratios[std::min(11, static_cast<int>(unit(c.y_divider, .5f) * 12.f))];

    y.scale_index = x.scale_index = x_scale;

    // The single reset input resets X only when X follows the T clocks (marbles.cc:378-381).
    bool x_section_reset = false;
    if (xy_clock_source != CLOCK_SOURCE_EXTERNAL) {
        x_section_reset |= t_section_reset;
    }

    e.xy_generator.Process(xy_clock_source, x, y, &x_section_reset, xy_clock, e.ramps, e.voltages, size);

    // Output loop: cv_output[1..3] = X1..X3, cv_output[0] = Y (marbles.cc:395-405); DacCode's
    // calibration is hardware, so volts are passed on and scaled by the adapter.
    const float *v = e.voltages;
    const bool *g = e.gates;
    for (size_t i = 0; i < size; ++i) {
        out.cv[i][0] = *v++; // X1 (cv_output[1])
        out.cv[i][1] = *v++; // X2 (cv_output[2])
        out.cv[i][2] = *v++; // X3 (cv_output[3])
        out.cv[i][3] = *v++; // Y  (cv_output[0])
        e.gate_output[0][i + kGateDelay] = *g++;
        e.gate_output[1][i + kGateDelay] = e.ramps.master[i] < 0.5f;
        e.gate_output[2][i + kGateDelay] = *g++;
    }

    for (size_t i = 0; i < kNumGateOutputs; ++i) {
        for (size_t j = 0; j < kGateDelay; ++j) {
            e.gate_output[i][j] = e.gate_delay_tail[i][j];
            e.gate_delay_tail[i][j] = e.gate_output[i][size + j];
        }
    }
    for (size_t i = 0; i < size; ++i) {
        for (size_t j = 0; j < kNumGateOutputs; ++j) out.gate[i][j] = e.gate_output[j][i] ? 1 : 0;
    }
}
} // namespace random_sampler
