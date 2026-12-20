// SPDX-License-Identifier: GPL-3.0-only
// Kernel tests for the low-pass gate (dsp/lpg.h): the kernel alone, no SDK, no engine.
// In core2 this file becomes the shared dsp/ test for wirescape/dsp/lpg.h. The VCA adapter's
// checks (modes, Strike through the port, switching to and from VCA, no allocation) are in
// engine/tests/port_behavior_tests.cpp.
#include "dsp/lpg.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

namespace lpg = wirescape::dsp::lpg;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "lpg kernel line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

namespace {
constexpr double kRate = 48000;
struct Rig {
    std::unique_ptr<lpg::Tables> t = std::make_unique<lpg::Tables>();
    lpg::Gate g{};
    uint32_t clock = 0;
    Rig(double rate = kRate) { t->prepare(rate); }
    // RMS of 256 samples of a sine at hz, with a steady control.
    float block(float hz, float control, float decay, lpg::Shape shape, float rate = float(kRate)) {
        double e = 0;
        for (int i = 0; i < 256; ++i, ++clock) {
            const float y = g.step(*t, std::sin(6.2831853f * hz * float(clock) / rate), control, 0.f, decay, shape);
            CHECK(std::isfinite(y));
            e += double(y) * y;
        }
        return float(std::sqrt(e / 256));
    }
};
const lpg::Shape kAll[] = {lpg::Shape::Vactrol, lpg::Shape::Combo, lpg::Shape::Lowpass};

// Seconds for a tone to fall by `drop` after the control goes from 1 to 0.
float fall(lpg::Shape shape, float hz, float decay, float drop) {
    Rig r;
    float open = 0;
    for (int b = 0; b < 40; ++b) open = r.block(hz, 1, decay, shape);
    int b = 0;
    for (; b < 2000; ++b) if (r.block(hz, 0, decay, shape) < open * drop) break;
    return float(b * 256 / kRate);
}

void open_and_closed() {
    for (double rate : {44100., 48000., 96000.})
        for (auto shape : kAll) {
            Rig r(rate);
            float rms = 0;
            for (int b = 0; b < 60; ++b) rms = r.block(100, 1, .25f, shape, float(rate));
            CHECK(rms > .6f && rms < .75f); // unity at control 1
            for (int b = 0; b < 400; ++b) rms = r.block(100, 0, .25f, shape, float(rate));
            CHECK(rms < 1e-3f);
        }
}
// Decay is about the time a 440 Hz tone takes to fall 40 dB (Vactrol 1x, Combo and Low-pass up to 1.6x).
void decay_calibration() {
    for (auto shape : kAll)
        for (float d : {.06f, .25f, 1.5f}) {
            const float t = fall(shape, 440, d, .01f);
            CHECK(t > .8f * d && t < 1.8f * d + .02f);
        }
}
// Combo closes darker than it opens: a 4 kHz tone falls 20 dB well before a 100 Hz tone.
void closing_darkens() {
    CHECK(fall(lpg::Shape::Combo, 4000, .5f, .1f) < fall(lpg::Shape::Combo, 100, .5f, .1f) * .7f);
}
// Strike: a rising edge lights the cell; a held-high gate does not retrigger; a 1-sample pulse mid-row counts.
void strike() {
    Rig r;
    std::vector<float> audio(256, 1.f), control(256, 0.f), strike(256, 0.f), decay(256, .25f), out(256);
    r.g.render(*r.t, audio.data(), control.data(), strike.data(), decay.data(), lpg::Shape::Combo, out.data(), 256);
    for (float y : out) CHECK(std::abs(y) < 1e-4f);
    strike[100] = 1.f; // one sample
    r.g.render(*r.t, audio.data(), control.data(), strike.data(), decay.data(), lpg::Shape::Combo, out.data(), 256);
    CHECK(out[99] == 0.f || std::abs(out[99]) < 1e-4f);
    float peak = 0;
    for (float y : out) peak = std::max(peak, std::abs(y));
    CHECK(peak > .05f);
    // Held high: no new pulse after the first.
    Rig h;
    std::vector<float> high(256, 1.f);
    for (int b = 0; b < 4; ++b) h.g.render(*h.t, audio.data(), control.data(), high.data(), decay.data(), lpg::Shape::Combo, out.data(), 256);
    for (int b = 0; b < 200; ++b) h.g.render(*h.t, audio.data(), control.data(), high.data(), decay.data(), lpg::Shape::Combo, out.data(), 256);
    CHECK(std::abs(out[255]) < 1e-3f);
}
// render() is step() over a row, bit for bit.
void render_is_step() {
    Rig a, b;
    std::vector<float> audio(256), control(256), strike(256, 0.f), decay(256), out(256);
    for (int i = 0; i < 256; ++i) {
        audio[i] = std::sin(.07f * i);
        control[i] = .5f + .5f * std::sin(.01f * i);
        decay[i] = .1f + .001f * i;
    }
    strike[30] = 1;
    a.g.render(*a.t, audio.data(), control.data(), strike.data(), decay.data(), lpg::Shape::Lowpass, out.data(), 256);
    for (int i = 0; i < 256; ++i) CHECK(out[i] == b.g.step(*b.t, audio[i], control[i], strike[i], decay[i], lpg::Shape::Lowpass));
}
// Shape changes fade over 10 ms: with steady DC in, no sample jumps.
void shape_switch_is_smooth() {
    Rig r;
    float last = 0;
    int n = 0;
    for (auto shape : {lpg::Shape::Combo, lpg::Shape::Vactrol, lpg::Shape::Lowpass, lpg::Shape::Combo})
        for (int i = 0; i < 4800; ++i, ++n) {
            const float y = r.g.step(*r.t, .5f, .6f, 0.f, .25f, shape);
            if (n > 2400) CHECK(std::abs(y - last) < .02f); // after the opening rise
            last = y;
        }
}
// A NaN in the control or the audio passes as silence for that sample and is not kept.
void nan_does_not_stick() {
    Rig r;
    for (int b = 0; b < 20; ++b) r.block(200, 1, .25f, lpg::Shape::Combo);
    const float n = std::nanf("");
    CHECK(std::isfinite(r.g.step(*r.t, n, 1, 0, .25f, lpg::Shape::Combo)));
    CHECK(std::isfinite(r.g.step(*r.t, .5f, n, 0, .25f, lpg::Shape::Combo)));
    CHECK(std::isfinite(r.g.step(*r.t, .5f, 1, 0, 0.f, lpg::Shape::Combo))); // decay 0 is floored
    CHECK(r.block(200, 1, .25f, lpg::Shape::Combo) > .6f);
}
// A fresh or reset gate is silent and starts in the shape it is given (no fade from another shape).
void reset_starts_clean() {
    Rig a, b;
    for (int k = 0; k < 10; ++k) a.block(300, 1, .25f, lpg::Shape::Combo);
    a.g.reset();
    a.clock = b.clock = 0;
    for (int k = 0; k < 4; ++k) CHECK(a.block(300, 1, .25f, lpg::Shape::Lowpass) == b.block(300, 1, .25f, lpg::Shape::Lowpass));
}
} // namespace

int main() {
    open_and_closed();
    decay_calibration();
    closing_darkens();
    strike();
    render_is_step();
    shape_switch_is_smooth();
    nan_does_not_stick();
    reset_starts_clean();
    std::puts("lpg kernel: open/closed, decay calibration, darkening, strike edges, rows, shape fades, NaN, reset PASS");
}
