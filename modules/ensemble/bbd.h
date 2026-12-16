// SPDX-License-Identifier: GPL-3.0-only
// Bucket-brigade delay line with its input and output filters, after Holters and Parker, "A Combined Model
// for a Bucket Brigade Device and its Input and Output Filters", DAFx-18. Checked against jpcima's
// string-machine (sources/bbd, Boost Software License 1.0; see LICENSE-BOOST.txt). No SDK dependency.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace ensemble {

// Each filter is H(s) = sum r/(s - p): one real pole and two conjugate pairs (one of each pair is kept).
struct Bank5 {
    float r = 0.f, re[2]{}, im[2]{};
    void clear() { *this = Bank5{}; }
    void flush() {
        auto f = [](float &v) { if (std::fabs(v) < 1e-18f) v = 0.f; };
        f(r); f(re[0]); f(re[1]); f(im[0]); f(im[1]);
    }
};

// Discretised filters. The tables hold the gain of every pole for a clock tick at fraction d of an audio frame.
struct BbdFilters {
    static constexpr int kSteps = 128;
    Bank5 pin, pout, gin[kSteps + 2], gout[kSteps + 2];
    float h = 0.f;

    void prepare(double rate) {
        using C = std::complex<double>;
        // Table 1 of the paper (Juno-60 chorus, low-pass part), rad/s; signs as in string-machine.
        const C rin[3] = {{251589, 0}, {-130428, -4165}, {4634, -22873}};
        const C qin[3] = {{-46580, 0}, {-55482, 25082}, {-26292, -59437}};
        const C rout[3] = {{5092, 0}, {11256, -99566}, {-13802, -24606}};
        const C qout[3] = {{-176261, 0}, {-51468, 21437}, {-26276, -59699}};
        const double ts = 1.0 / rate;
        auto put = [](Bank5 &b, int m, C v) {
            if (m == 0) b.r = float(v.real());
            else { b.re[m - 1] = float(v.real()); b.im[m - 1] = float(v.imag()); }
        };
        // Unity DC gain through the whole line, so feedback and level stay exact at every sample rate:
        // the input sum is a discrete one, the output's is the analogue gain.
        double din = 0.0, hout = 0.0;
        for (int m = 0; m < 3; ++m) {
            const double two = m ? 2.0 : 1.0;
            const C z = std::exp(qin[m] * ts);
            din += two * (ts * rin[m] * std::pow(z, .5) / (1.0 - z)).real();
            hout -= two * (rout[m] / qout[m]).real();
        }
        for (int m = 0; m < 3; ++m) {
            const double two = m ? 2.0 : 1.0; // the dropped conjugate doubles the real part
            put(pin, m, std::exp(qin[m] * ts));
            put(pout, m, std::exp(qout[m] * ts));
            for (int k = 0; k <= kSteps + 1; ++k) {
                const double d = double(k) / kSteps;
                put(gin[k], m, two / din * ts * rin[m] * std::exp(qin[m] * ts * d));
                put(gout[k], m, two / hout * (rout[m] / qout[m]) * std::exp(qout[m] * ts * (1.0 - d)));
            }
        }
        h = 1.f;
    }
};

class BbdLine {
public:
    void attach(float *cells, uint32_t capacity) { cells_ = cells; capacity_ = capacity; count_ = capacity; }
    void start(uint32_t cells, double phase) { // empty line of `cells` samples
        count_ = std::min(cells, capacity_);
        std::fill_n(cells_, capacity_, 0.f);
        at_ = 0;
        phase_ = phase;
        out_tick_ = false;
        held_ = 0.f;
        xin_.clear();
        xout_.clear();
    }
    uint32_t cells() const { return count_; }
    void flush() { xin_.flush(); xout_.flush(); if (std::fabs(held_) < 1e-18f) held_ = 0.f; }

    // One audio frame. `rate` is how many samples the chip takes per audio frame (cells / delay / sample rate).
    // Every sample has two clock ticks: one stores the filtered input, the other moves the output.
    // `shape` is the cell nonlinearity.
    template <class Shape> float step(const BbdFilters &f, float x, float rate, const Shape &shape) {
        const float ticks = 2.f * rate;
        const float inv = 1.f / ticks;
        float next = 1.f - phase_; // ticks until the next clock edge
        phase_ += ticks;
        while (phase_ >= 1.f) {
            phase_ -= 1.f;
            const float pos = std::min(1.f, std::max(0.f, next * inv)) * BbdFilters::kSteps;
            next += 1.f;
            const int k = int(pos);
            const float mu = pos - float(k);
            if (!out_tick_) {
                const Bank5 &a = f.gin[k], &b = f.gin[k + 1];
                auto mix = [mu](float u, float v) { return u + mu * (v - u); };
                const float v = mix(a.r, b.r) * xin_.r + mix(a.re[0], b.re[0]) * xin_.re[0] -
                                mix(a.im[0], b.im[0]) * xin_.im[0] + mix(a.re[1], b.re[1]) * xin_.re[1] -
                                mix(a.im[1], b.im[1]) * xin_.im[1];
                cells_[at_] = shape(v);
                if (++at_ >= count_) at_ = 0;
            } else {
                const Bank5 &a = f.gout[k], &b = f.gout[k + 1];
                auto mix = [mu](float u, float v) { return u + mu * (v - u); };
                const float y = cells_[at_], d = y - held_;
                held_ = y;
                add_.r += mix(a.r, b.r) * d;
                for (int m = 0; m < 2; ++m) {
                    add_.re[m] += mix(a.re[m], b.re[m]) * d;
                    add_.im[m] += mix(a.im[m], b.im[m]) * d;
                }
            }
            out_tick_ = !out_tick_;
        }
        rotate(xin_, f.pin);
        xin_.r += x;
        xin_.re[0] += x;
        xin_.re[1] += x;
        rotate(xout_, f.pout);
        xout_.r += add_.r;
        for (int m = 0; m < 2; ++m) { xout_.re[m] += add_.re[m]; xout_.im[m] += add_.im[m]; }
        add_.clear();
        return f.h * held_ + xout_.r + xout_.re[0] + xout_.re[1];
    }

private:
    static void rotate(Bank5 &x, const Bank5 &p) {
        x.r *= p.r;
        for (int m = 0; m < 2; ++m) {
            const float re = x.re[m] * p.re[m] - x.im[m] * p.im[m];
            x.im[m] = x.re[m] * p.im[m] + x.im[m] * p.re[m];
            x.re[m] = re;
        }
    }
    float *cells_ = nullptr;
    uint32_t capacity_ = 0, count_ = 0, at_ = 0;
    float phase_ = 0.f, held_ = 0.f;
    bool out_tick_ = false;
    Bank5 xin_, xout_, add_;
};

} // namespace ensemble
