// SPDX-License-Identifier: GPL-3.0-only
// Wavefolder kernel tests: dsp/fold.h and the standard library only (no SDK), so they move to core2 unchanged.
// Tables and their stored first-fold constants, ADAA, clean pass at fold 0, the exact dry path, level bounds,
// harmonics, symmetry and DC, aliasing, mode crossfades and a clean start.
#include "../dsp/fold.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

namespace {
constexpr double kTau = 2. * fold::kPi, kRate = 48000.;
using Vec = std::vector<double>;

struct Kit {
    std::unique_ptr<fold::Tables> tables = std::make_unique<fold::Tables>();
    fold::Taps taps{};
    Kit() { tables->build(); taps.build(); }
};
const Kit &kit() {
    static const Kit k; // test program only: the module keeps its tables in host memory
    return k;
}

struct Settings {
    int mode = fold::TRIANGLE;
    double amount = .35, symmetry = 0., blend = 1.;
};
// Render a sine through one voice. amount is the module's fold (0..1, gain 12^amount).
Vec render(const Settings &s, double hz, double amp, size_t frames, int switch_every = 0) {
    fold::Voice v{};
    v.reset(s.mode, kRate);
    fold::Controls c;
    c.gain = std::pow(12., s.amount);
    c.offset = s.symmetry;
    c.blend = s.blend;
    Vec out(frames);
    for (size_t i = 0; i < frames; ++i) {
        if (switch_every) v.select(*kit().tables, int(i / switch_every) % fold::kModes);
        else if (i == 0) v.select(*kit().tables, s.mode);
        out[i] = v.tick(*kit().tables, kit().taps, amp * std::sin(kTau * hz * double(i) / kRate), c);
    }
    return out;
}
double tone(const Vec &v, double hz, size_t from, size_t n) {
    double re = 0., im = 0.;
    for (size_t i = 0; i < n; ++i) {
        const double ph = kTau * hz * double(i) / kRate;
        re += v[from + i] * std::cos(ph);
        im += v[from + i] * std::sin(ph);
    }
    return 2. * std::sqrt(re * re + im * im) / double(n);
}
double rms(const Vec &v, size_t from, size_t n) {
    double s = 0.;
    for (size_t i = 0; i < n; ++i) s += v[from + i] * v[from + i];
    return std::sqrt(s / double(n));
}

// Every curve passes through 0, has its first fold at x = 1 and its largest peak at 1; F is the antiderivative
// of f; every curve is odd; the stored first-fold constants match a fresh search.
void test_tables() {
    const auto &T = *kit().tables;
    for (int m = 0; m < fold::kModes; ++m) {
        const auto &t = T.mode[m];
        CHECK(std::abs(fold::first_peak(m) / fold::kFirstPeak[m] - 1.) < 1e-6); // the search's own precision
        CHECK(std::abs(t.value(0.)) < 1e-6);
        double top = 0.;
        for (double x = -fold::kRange - 2.; x <= fold::kRange + 2.; x += .01) {
            top = std::max(top, std::abs(t.value(x)));
            CHECK(std::abs(t.value(x) + t.value(-x)) < 1e-5);
            const double h = 1e-3, dF = (t.integral(x + h) - t.integral(x - h)) / (2. * h);
            CHECK(std::abs(dF - t.value(x)) < 2e-3);
        }
        CHECK(top > .999 && top < 1.001);
        CHECK(t.value(1.) > t.value(.95) && t.value(1.) > t.value(1.05));
    }
    // ADAA of a straight-line region is the midpoint: a ramp through the triangle's linear part is exact.
    fold::Adaa a;
    const auto &tri = T.mode[fold::TRIANGLE];
    a.reset(tri, -.5);
    for (double x = -.49; x < .5; x += .01) CHECK(std::abs(a.run(tri, x) - (x - .005)) < 1e-6);
}

// Fold 0, triangle: an input inside the first fold comes out at the same level with no harmonics.
void test_clean_at_zero() {
    Settings s;
    s.amount = 0.;
    const auto o = render(s, 440., .8, 48000);
    CHECK(std::abs(tone(o, 440., 24000, 24000) - .8) < .004);
    for (int k = 2; k <= 9; ++k) CHECK(tone(o, 440. * k, 24000, 24000) < 1e-4);
}

// Blend 0: the input through the oversampling filters, exactly the reported fractional delay, any mode or fold.
void test_dry_path() {
    for (int m = 0; m < fold::kModes; ++m) {
        Settings s{m, 1., .7, 0.};
        const auto o = render(s, 1000., .9, 12000);
        for (size_t i = 2000; i < o.size(); ++i)
            CHECK(std::abs(o[i] - .9 * std::sin(kTau * 1000. * (double(i) - fold::kLatencyExact) / kRate)) < 2e-3);
    }
}

// Every mode, every corner of fold and symmetry, a full-scale input: the output stays near 1 and never near silent.
void test_level_bounds() {
    for (int m = 0; m < fold::kModes; ++m)
        for (double f : {0., .5, 1.})
            for (double sym : {-1., 0., 1.}) {
                const auto o = render(Settings{m, f, sym}, 110., 1., 12000);
                double p = 0.;
                for (size_t i = 4000; i < o.size(); ++i) p = std::max(p, std::abs(o[i]));
                CHECK(std::isfinite(p) && p < 1.6);
                if (f > 0.) CHECK(rms(o, 4000, 8000) > .15);
            }
}

// Folding adds harmonics: at fold 1 a 200 Hz sine has far more energy above 2 kHz than at fold 0.
void test_folding_adds_harmonics() {
    for (int m = 0; m < fold::kModes; ++m) {
        double h[2];
        for (int k = 0; k < 2; ++k) {
            const auto o = render(Settings{m, k ? 1. : 0.}, 200., .9, 14400);
            double sum = 0.;
            for (int n = 11; n <= 60; n += 2) sum += tone(o, 200. * n, 4800, 9600);
            h[k] = sum;
        }
        CHECK(h[1] > 5. * h[0] + .05);
    }
}

// Symmetry: odd harmonics only at 0; a second harmonic appears when it moves; no DC in the output.
void test_symmetry() {
    for (int m = 0; m < fold::kModes; ++m) {
        const auto even = render(Settings{m, .5}, 300., .8, 48000);
        CHECK(tone(even, 600., 24000, 24000) < 2e-3);
        const auto odd = render(Settings{m, .5, .5}, 300., .8, 48000);
        CHECK(tone(odd, 600., 24000, 24000) > .02);
        double mean = 0.;
        for (size_t i = 24000; i < 48000; ++i) mean += odd[i];
        CHECK(std::abs(mean / 24000.) < 5e-3);
    }
}

// Aliasing: a 4.1 kHz full-scale sine at full fold. Everything that is not a harmonic is aliasing; it stays at
// least 35 dB under the harmonics in every mode (measured 2026-12-17: 38 to 73 dB; 2x oversampling gave 14 to 30).
void test_aliasing() {
    const double f0 = 4100.;
    for (int m = 0; m < fold::kModes; ++m) {
        const auto o = render(Settings{m, 1.}, f0, 1., 4800 + 48000);
        const size_t from = 4800, n = 48000; // 1 s: 1 Hz bins
        const double total = rms(o, from, n);
        double harm = 0.;
        for (int k = 1; f0 * k < 21000.; ++k) { const double a = tone(o, f0 * k, from, n); harm += .5 * a * a; }
        const double alias = std::sqrt(std::max(0., total * total - harm));
        const double db = 20. * std::log10(alias / std::sqrt(harm) + 1e-12);
        std::printf("  aliasing %d: %.1f dB below the harmonics\n", m, -db);
        CHECK(db < -35.);
    }
}

// Mode changes crossfade: no sample jumps more than the folded signal itself moves.
void test_mode_switch() {
    const auto o = render(Settings{fold::CELLS, .6}, 150., .8, 48000, 4800);
    double worst = 0.;
    for (size_t i = 2000; i < o.size(); ++i) worst = std::max(worst, std::abs(o[i] - o[i - 1]));
    CHECK(worst < .5); // the steepest folded 150 Hz wave moves about 0.3 per sample; a hard switch jumps 2
}

// A fresh voice with symmetry set and a silent input starts at rest: no DC step, no crossfade from the reset mode.
void test_clean_start() {
    for (int m = 0; m < fold::kModes; ++m) {
        const auto o = render(Settings{m, .5, .5}, 0., 0., 4800);
        for (double v : o) CHECK(std::abs(v) < 1e-9);
    }
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_tables();
    test_clean_at_zero();
    test_dry_path();
    test_level_bounds();
    test_folding_adds_harmonics();
    test_symmetry();
    test_aliasing();
    test_mode_switch();
    test_clean_start();
    std::puts("wavefolder kernel: ok");
}
