// SPDX-License-Identifier: GPL-3.0-only
// Ensemble engine: one stereo instance, one audio frame at a time. No SDK dependency; the caller supplies the
// cell memory. Signal flow (DESIGN.md): in -> up to 6 bucket-brigade lines, each with its own delay sway,
// saturating cells and tracking low-passes -> pan -> width -> equal-power mix with the dry signal.
#pragma once
#include "bbd.h"

namespace ensemble {

enum Param : int { P_MODE, P_DEPTH, P_SPEED, P_SHIMMER, P_DRIFT, P_SIZE, P_WARMTH, P_BLOOM, P_WIDTH, P_MIX, P_COUNT };
struct Range { float lo, hi, init; };
constexpr Range kRange[P_COUNT] = {
    {0.f, 4.f, 3.f},   // mode (stepped)
    {0.f, 1.f, .5f},   // depth
    {.1f, 6.f, 1.f},   // speed, x (log)
    {0.f, 1.f, .35f},  // shimmer
    {0.f, 1.f, .3f},   // drift
    {.5f, 4.f, 1.f},   // size, x (log)
    {0.f, 1.f, .4f},   // warmth
    {0.f, 1.f, 0.f},   // bloom
    {0.f, 2.f, 1.f},   // width
    {0.f, 1.f, .5f},   // mix
};

constexpr int kLines = 6, kModes = 5;
constexpr uint32_t kCells = 1200;                         // per line, at most
constexpr float kChipRate = 76.f;                         // samples per ms at Size 1 (256-stage chip at 3.36 ms, twice over)
constexpr uint32_t kMemory = 2 * kLines * kCells;         // floats the caller supplies
constexpr int kControl = 16;                              // frames between control updates
constexpr float kPi = 3.14159265358979323846f, kTwoPi = 2.f * kPi;

struct LineSetup {
    float centre;       // ms
    float swing;        // ms, at depth .5
    float rate;         // Hz, slow LFO
    float phase;        // slow LFO, turns
    float fast_phase;   // fast LFO, turns
    float pan;          // -1 left .. 1 right (equal power); also picks which input feeds the line
};
struct ModeSetup {
    int lines;
    bool triangle;
    float fast_rate;    // Hz, the shimmer LFO
    float fast_ms;      // its swing at Shimmer 1
    float side;         // built-in widening, on top of Width
    float low_hz;       // below this the wet sound is swapped for the input's own lows (DESIGN.md, Bass)
    float level;        // wet trim, measured (local/ensemble/measure.py)
    LineSetup line[kLines];
};
// 0-2: measured two-phase settings (DESIGN.md). 3-4: three phases, voiced here.
constexpr ModeSetup kMode[kModes] = {
    {2, true, 5.6f, .4f, 1.f, 170.f, 1.f, {{3.36f, 1.85f, .513f, 0.f, 0.f, -1.f}, {3.36f, 1.85f, .513f, .5f, .5f, 1.f}}},
    {2, true, 5.6f, .4f, 1.f, 170.f, 1.f, {{3.36f, 1.85f, .863f, 0.f, 0.f, -1.f}, {3.36f, 1.85f, .863f, .5f, .5f, 1.f}}},
    {2, false, 5.6f, .4f, 1.f, 110.f, 1.f, {{3.43f, .18f, 9.75f, 0.f, 0.f, -1.f}, {3.43f, .18f, 9.75f, .25f, .5f, 1.f}}},
    {3, false, 5.9f, .8f, 1.45f, 220.f, 1.f,
     {{6.1f, 1.5f, .61f, 0.f, 0.f, -1.f}, {7.3f, 1.5f, .61f, 1.f / 3, 1.f / 3, 0.f}, {8.7f, 1.5f, .61f, 2.f / 3, 2.f / 3, 1.f}}},
    {6, false, 5.3f, .7f, 1.45f, 170.f, 1.f,
     {{6.3f, 1.9f, .43f, 0.f, 0.f, -1.f}, {9.1f, 1.9f, .43f, 1.f / 3, 1.f / 3, .25f}, {12.7f, 1.9f, .43f, 2.f / 3, 2.f / 3, 1.f},
      {7.9f, 2.6f, .29f, .5f, .17f, .8f}, {11.1f, 2.6f, .29f, .5f - 1.f / 3, .17f + 2.f / 3, -.25f},
      {15.1f, 2.6f, .29f, .5f + 1.f / 3, .17f + 1.f / 3, -.8f}}},
};

// Two-pole Butterworth low-pass (topology-preserving); high() is the matching high-pass.
struct LowPass {
    float s1 = 0.f, s2 = 0.f;
    float high(float x, float g, float a) {
        const float v1 = a * (s1 + g * (x - s2)), v2 = s2 + g * v1;
        s1 = 2.f * v1 - s1;
        s2 = 2.f * v2 - s2;
        return x - 1.41421356f * v1 - v2;
    }
    void flush() {
        if (std::fabs(s1) < 1e-18f) s1 = 0.f;
        if (std::fabs(s2) < 1e-18f) s2 = 0.f;
    }
    float run(float x, float g, float a) {
        const float v3 = x - s2, v1 = a * (s1 + g * v3), v2 = s2 + g * v1;
        s1 = 2.f * v1 - s1;
        s2 = 2.f * v2 - s2;
        return v2;
    }
};

class Engine {
public:
    static float depth_curve(float d) { const float d2 = d * d; return 1.2857143f * d + 5.7142857f * d2 * d2; } // 0, 1 at .5, 7

    void prepare(double rate, float *memory, uint32_t seed = 0) {
        start_seed_ = 0x2545f491u ^ (seed * 2654435761u);     // two instances must not wander together
        rate_ = float(rate);
        for (int b = 0; b < 2; ++b)
            for (int l = 0; l < kLines; ++l) bank_[b].line[l].bbd.attach(memory + (b * kLines + l) * kCells, kCells);
        filters_.prepare(rate);
        dt_ = float(kControl) / rate_;
        smooth_ = 1.f - std::exp(-dt_ / .03f);
        smooth_delay_ = 1.f - std::exp(-dt_ / .2f);             // a moving delay bends the pitch; glide, don't lurch
        dc_ = std::exp(-kTwoPi * 12.f / rate_);
        side_hp_ = 1.f - std::exp(-kTwoPi * 90.f / rate_);
        fade_step_ = dt_ / .04f;
        reset();
    }
    void reset() {
        for (int p = 0; p < P_COUNT; ++p) t_[p] = sm_[p] = kRange[p].init;
        seed_ = start_seed_;
        for (auto &b : bank_) b.mode = -1;
        cur_ = 0;
        fade_ = 1.f;
        hold_ = 0.f;
        fading_ = false;
        tick_ = 0;
        primed_ = false;
        dry_g_ = wet_g_ = Ramp{};
        width_g_ = Ramp{};
        for (int c = 0; c < 2; ++c) dcx_[c] = dcy_[c] = 0.f, low_in_[c] = high_wet_[c] = LowPass{};
        side_lp_ = 0.f;
    }
    void set_target(int p, float v) {
        if (std::isfinite(v)) t_[p] = std::min(kRange[p].hi, std::max(kRange[p].lo, v));
    }

    void frame(float xl, float xr, float &yl, float &yr) {
        if (tick_ == 0) control();
        if (++tick_ >= kControl) tick_ = 0;
        xl = clean(xl);
        xr = clean(xr);
        float wl = 0.f, wr = 0.f;
        fb_ = fb_ramp_.next();
        render(bank_[cur_], xl, xr, wl, wr);
        if (fading_) {
            float ol = 0.f, or_ = 0.f;
            render(bank_[cur_ ^ 1], xl, xr, ol, or_);
            // Equal-power: the two banks are mostly uncorrelated.
            const float in = fade_in_.next(), out = fade_out_.next();
            wl = wl * in + ol * out;
            wr = wr * in + or_ * out;
        }
        float *w[2] = {&wl, &wr};
        for (int c = 0; c < 2; ++c) { // the saturation's even harmonics leave a little DC
            const float x = *w[c], y = x - dcx_[c] + dc_ * dcy_[c];
            dcx_[c] = x;
            dcy_[c] = std::fabs(y) < 1e-18f ? 0.f : y;
            *w[c] = y;
        }
        // Width only scales the side signal, and lows stay centred, so the mono sum never changes with it.
        const float mid = .5f * (wl + wr), side = .5f * (wl - wr);
        side_lp_ += side_hp_ * (side - side_lp_);
        if (std::fabs(side_lp_) < 1e-18f) side_lp_ = 0.f;
        const float s = (side - side_lp_) * width_g_.next();
        const float dg = dry_g_.next(), wg = wet_g_.next();
        // Delayed lows cancel against the dry ones and hollow out a bass note, so below the crossover the
        // wet sound is replaced by the input's own lows.
        const float x[2] = {xl, xr}, m[2] = {mid + s, mid - s};
        float y[2];
        for (int c = 0; c < 2; ++c) {
            y[c] = x[c] * dg + high_wet_[c].high(m[c], g_low_, a_low_) * wg + low_in_[c].run(x[c], g_low_, a_low_) * (1.f - dg);
        }
        yl = y[0];
        yr = y[1];
    }

    // For tests and tools: the delay each line is heading for, ms.
    float line_delay(int l) const { return bank_[cur_].line[l].delay_ms; }
    int line_count() const { return bank_[cur_].mode < 0 ? 0 : kMode[bank_[cur_].mode].lines; }

private:
    struct Ramp {
        float v = 0.f, step = 0.f;
        void to(float target) { step = (target - v) / float(kControl); }
        void set(float x) { v = x; step = 0.f; }
        float next() { const float o = v; v += step; return o; }
    };
    struct Line {
        BbdLine bbd;
        LowPass pre, pre2, post;
        Ramp rate;                         // chip samples per audio frame
        float g_pre = 0.f, a_pre = 0.f, g_post = 0.f, a_post = 0.f;
        float gl = 0.f, gr = 0.f, in_l = .5f, in_r = .5f;
        float slow = 0.f, fast = 0.f;      // LFO phases, turns
        float w1 = 0.f, w2 = 0.f;          // random wander
        float delay_ms = 5.f, out = 0.f;
        Ramp level;
    };
    struct Bank { Line line[kLines]; int mode = -1; };
    struct Cell { // tanh around a small bias: mostly third harmonic with a little second
        float drive, bias, off, gain;
        static float th(float x) { // rational tanh, monotonic, exact +-1 at +-3
            if (x >= 3.f) return 1.f;
            if (x <= -3.f) return -1.f;
            const float x2 = x * x;
            return x * (27.f + x2) / (27.f + 9.f * x2);
        }
        float operator()(float x) const { return gain * (th(drive * x + bias) - off); }
    };

    static float clean(float x) { return std::isfinite(x) ? std::min(1000.f, std::max(-1000.f, x)) : 0.f; }
    float random() { // -1..1
        seed_ = seed_ * 1664525u + 1013904223u;
        return float(int32_t(seed_)) * (1.f / 2147483648.f);
    }
    static float wrap(float p) { return p - std::floor(p); }

    void start_bank(Bank &b, int mode) {
        const ModeSetup &m = kMode[mode];
        b.mode = mode;
        for (int l = 0; l < m.lines; ++l) {
            Line &n = b.line[l];
            const LineSetup &s = m.line[l];
            n.bbd.start(uint32_t(std::lround(s.centre * kChipRate)), float(l) / float(m.lines));
            n.pre = n.pre2 = n.post = LowPass{};
            n.slow = wrap(s.phase);
            n.fast = wrap(s.fast_phase);
            n.w1 = n.w2 = 0.f;
            n.out = 0.f;
            const float a = (s.pan + 1.f) * .25f * kPi;
            n.gl = std::cos(a);
            n.gr = std::sin(a);
            if (n.gl < 1e-6f) n.gl = 0.f;
            if (n.gr < 1e-6f) n.gr = 0.f;
            n.in_r = .5f * (s.pan + 1.f);
            n.in_l = 1.f - n.in_r;
        }
        float power = 0.f;
        for (int l = 0; l < m.lines; ++l) power += b.line[l].gl * b.line[l].gl + b.line[l].gr * b.line[l].gr;
        const float norm = m.level * std::sqrt(2.f / power);
        for (int l = 0; l < m.lines; ++l) {
            const float mid = .5f * (b.line[l].gl + b.line[l].gr) * norm, sd = .5f * (b.line[l].gl - b.line[l].gr) * norm * m.side;
            b.line[l].gl = mid + sd;
            b.line[l].gr = mid - sd;
        }
        update_bank(b, true);
    }

    void control() {
        if (!primed_) for (int p = 0; p < P_COUNT; ++p) sm_[p] = t_[p];
        else for (int p = 1; p < P_COUNT; ++p) {
            sm_[p] += (t_[p] - sm_[p]) * (p == P_SIZE || p == P_DEPTH ? smooth_delay_ : smooth_);
            if (std::fabs(t_[p] - sm_[p]) < 1e-5f) sm_[p] = t_[p];
        }
        const float w = sm_[P_WARMTH];
        cell_.drive = .35f + 2.65f * w * w;
        cell_.bias = .3f * w;
        cell_.off = Cell::th(cell_.bias);
        // Unity small-signal gain, plus make-up so a -12 dBFS peak keeps its level at any warmth.
        const float slope = cell_.drive * (Cell::th(cell_.bias + .01f) - Cell::th(cell_.bias - .01f)) * 50.f;
        const float ref = (Cell::th(.25f * cell_.drive + cell_.bias) - Cell::th(-.25f * cell_.drive + cell_.bias)) * 2.f;
        cell_.gain = 1.f / ref;
        const float fb = .9f * sm_[P_BLOOM] * ref / slope;                 // loop gain .9 at most for small signals, less when loud
        if (primed_) fb_ramp_.to(fb); else fb_ramp_.set(fb);
        const float g = .9f * sm_[P_BLOOM];
        // The wet gain drops at once but comes back slowly, after the energy stored in the loop has gone.
        const float comp = std::sqrt(1.f - g * g);
        bloom_level_ = !primed_ || comp < bloom_level_ ? comp : bloom_level_ + (comp - bloom_level_) * smooth_delay_;

        const int mode = int(std::lround(t_[P_MODE]));
        if (!primed_) {
            start_bank(bank_[cur_], mode);
        } else if (fade_ >= 1.f && mode != bank_[cur_].mode) {    // a change during a fade waits for its end
            cur_ ^= 1;
            start_bank(bank_[cur_], mode);
            fade_ = 0.f;
            fade_in_.set(0.f);
            fade_out_.set(1.f);
            float longest = 0.f;
            for (int l = 0; l < kMode[mode].lines; ++l) longest = std::max(longest, bank_[cur_].line[l].delay_ms);
            hold_ = longest * .0012f;                             // let the new lines fill before they are heard
        }
        fading_ = fade_ < 1.f;                                    // the old bank runs until the ramp has landed
        if (fading_) {
            if (hold_ > 0.f) hold_ -= dt_;
            else fade_ = std::min(1.f, fade_ + fade_step_);
            fade_in_.to(std::sin(fade_ * .5f * kPi));
            fade_out_.to(std::cos(fade_ * .5f * kPi));
        }

        update_bank(bank_[cur_], false);
        if (fading_) update_bank(bank_[cur_ ^ 1], false);

        const float low = kMode[bank_[cur_].mode].low_hz;
        low_hz_ = primed_ ? low_hz_ + (low - low_hz_) * smooth_ : low;
        coef(low_hz_, g_low_, a_low_);
        for (int c = 0; c < 2; ++c) { low_in_[c].flush(); high_wet_[c].flush(); }

        const float a = sm_[P_MIX] * .5f * kPi;
        const float dry = sm_[P_MIX] >= 1.f ? 0.f : std::cos(a), wet = std::sin(a) * bloom_level_;
        if (!primed_) { dry_g_.set(dry); wet_g_.set(wet); width_g_.set(sm_[P_WIDTH]); }
        else { dry_g_.to(dry); wet_g_.to(wet); width_g_.to(sm_[P_WIDTH]); }
        primed_ = true;
    }

    void update_bank(Bank &b, bool first) {
        const ModeSetup &m = kMode[b.mode];
        const float speed = sm_[P_SPEED], depth = depth_curve(sm_[P_DEPTH]), size = sm_[P_SIZE];
        const float shimmer = m.fast_ms * sm_[P_SHIMMER] * std::sqrt(sm_[P_SHIMMER]);
        const float fast_step = m.fast_rate * std::sqrt(speed) * dt_;   // Speed moves the shimmer half as far (in octaves)
        const float wander_a = 1.f - std::exp(-kTwoPi * .35f * dt_);
        const float wander_gain = 1.2f / std::sqrt(wander_a);           // about unit peak after the two smoothers
        const float warm = 14000.f * std::pow(.13f, sm_[P_WARMTH]);
        for (int l = 0; l < m.lines; ++l) {
            Line &n = b.line[l];
            const LineSetup &s = m.line[l];
            if (!first) {
                n.slow = wrap(n.slow + s.rate * speed * dt_);
                n.fast = wrap(n.fast + fast_step);
                n.w1 += wander_a * (random() * wander_gain - n.w1);
                n.w2 += wander_a * (n.w1 - n.w2);
            }
            const float lfo = m.triangle ? 1.f - 4.f * std::fabs(n.slow - .5f) : std::sin(kTwoPi * n.slow);
            const float wander = std::min(1.5f, std::max(-1.5f, n.w2)) * sm_[P_DRIFT];
            const float swing = s.swing * depth, drift_ms = (.25f + .12f * s.centre) * size;
            // The centre moves out when the sway needs more room, so the sway is never clipped.
            const float reach = swing + shimmer + 1.5f * drift_ms * sm_[P_DRIFT] + 1.2f;
            const float centre = std::max(s.centre * size, reach);
            n.delay_ms = centre + swing * lfo + shimmer * std::sin(kTwoPi * n.fast) + drift_ms * wander;
            const float chip = float(n.bbd.cells()) * 1000.f / n.delay_ms;    // samples per second
            const float per_frame = std::min(16.f, chip / rate_);
            const float lvl = 1.f + .12f * wander;
            if (first) { n.rate.set(per_frame); n.level.set(lvl); }
            else { n.rate.to(per_frame); n.level.to(lvl); }
            // The low-passes follow the chip's own sampling rate (longer delay = darker) and Warmth.
            const float limit = std::min(.28f * chip, .42f * rate_);
            coef(limit, n.g_pre, n.a_pre);
            coef(std::min(limit, warm), n.g_post, n.a_post);
            n.bbd.flush();
            for (LowPass *f : {&n.pre, &n.pre2, &n.post}) f->flush();
        }
    }
    void coef(float hz, float &g, float &a) const {
        g = std::tan(kPi * hz / rate_);
        a = 1.f / (1.f + g * (g + 1.41421356f));
    }

    void render(Bank &b, float xl, float xr, float &wl, float &wr) {
        const int n = kMode[b.mode].lines;
        float prev[kLines];
        for (int l = 0; l < n; ++l) prev[l] = b.line[l].out;
        for (int l = 0; l < n; ++l) {
            Line &q = b.line[l];
            // Bloom: each line hears its neighbour, every other one inverted, so the loop spreads out
            // instead of ringing on one pitch.
            const float back = prev[(l + 1) % n] * ((l & 1) ? fb_ : -fb_);
            const float in = q.pre2.run(q.pre.run(xl * q.in_l + xr * q.in_r + back, q.g_pre, q.a_pre), q.g_pre, q.a_pre);
            const float y = q.post.run(q.bbd.step(filters_, in, q.rate.next(), cell_), q.g_post, q.a_post);
            q.out = y;
            const float o = y * q.level.next();
            wl += o * q.gl;
            wr += o * q.gr;
        }
    }

    float rate_ = 48000.f, dt_ = 0.f, smooth_ = 0.f, smooth_delay_ = 0.f, dc_ = 0.f, side_hp_ = 0.f, fade_step_ = 0.f;
    BbdFilters filters_;
    Bank bank_[2];
    Cell cell_{1.f, 0.f, 0.f, 1.f};
    float t_[P_COUNT]{}, sm_[P_COUNT]{};
    uint32_t seed_ = 1, start_seed_ = 1;
    int cur_ = 0, tick_ = 0;
    float fade_ = 1.f, hold_ = 0.f, fb_ = 0.f, bloom_level_ = 1.f;
    bool primed_ = false, fading_ = false;
    Ramp dry_g_, wet_g_, width_g_, fade_in_, fade_out_, fb_ramp_;
    float dcx_[2]{}, dcy_[2]{}, g_low_ = 0.f, a_low_ = 0.f, low_hz_ = 170.f, side_lp_ = 0.f;
    LowPass low_in_[2], high_wet_[2];
};

} // namespace ensemble
