// SPDX-License-Identifier: GPL-3.0-only
// Tape engine: one stereo instance, one frame at a time. No SDK dependency. See DESIGN.md.
//
//   in --+--> drive + hysteresis (2x) --> head loss + wear --> [ tape: ~12 s ] --> play head --> bump --> out
//        ^                                                          |
//        +------ repeats <-- smear <---------- echo head -----------+
//
// Both heads ride one transport. Normally the play head sits a few ms behind the record head. A pull changes
// the transport's speed (drag, stop, rewind), so the head falls behind; then it has to run fast to catch up.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace tape {

enum Param : int {
    P_OFTEN, P_PULL, P_MOTION, P_WEIGHT, P_CATCH, P_TUNING, P_SNAG, P_VARY, P_REACT, P_HOLD,
    P_DRIVE, P_AGE, P_WEAR, P_WOW, P_FLUTTER,
    P_TIME, P_REPEATS, P_SMEAR, P_ECHO, P_SPREAD, P_OUTPUT, P_MIX, P_COUNT
};

constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxLag = 8.0;  // seconds the play head may fall behind
constexpr double kMaxEcho = 4.0; // seconds between the heads
constexpr double kMargin = .2;   // wow, splice, momentum and interpolation room
constexpr int kTick = 16;        // control rate divider
constexpr int kTaps = 16, kPhases = 128, kBands = 4;
constexpr int kDiffusers = 4;
constexpr float kDiffuserMs[2][kDiffusers] = {{13.7f, 29.3f, 47.1f, 73.9f}, {15.1f, 31.7f, 43.3f, 79.7f}};
constexpr float kDiffuserSum = .1669f; // seconds, mean of the two sides

inline float flush(float x) { return std::fabs(x) < 1e-18f ? 0.f : x; }
inline float clamp(float x, float lo, float hi) { return std::min(hi, std::max(lo, x)); }
inline float from_db(float db) { return std::pow(10.f, db * .05f); }
inline float smoothstep(float x) { x = clamp(x, 0.f, 1.f); return x * x * (3.f - 2.f * x); }

struct Rng {
    uint32_t s = 99991;
    float uni() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) * (1.f / 16777216.f); }
    float bi() { return 2.f * uni() - 1.f; }
    float tri() { const float a = uni(); return a - uni(); } // -1..1, peaked at 0
    float expo() { return -std::log(1.f - uni() * .9995f); } // mean 1
};

// Smooth random curve: a new random point every 1/rate seconds, joined by smoothsteps. -1..1.
struct Drift {
    float a = 0.f, b = 0.f, t = 1.f;
    float step(float advance, Rng &r) {
        t += advance;
        if (t >= 1.f) { t -= std::floor(t); a = b; b = r.bi(); }
        return a + (b - a) * smoothstep(t);
    }
};

// Jiles-Atherton hysteresis, after ChowTape (Jatin Chowdhury, GPL-3.0; DAFx-19). The model is rate-independent,
// so it is written here in dH instead of dH/dt: no sample-rate term. Midpoint (RK2) solver, double precision.
struct Hysteresis {
    static constexpr double Ms = 1.0, alpha = 1.6e-3, k = .47875, c = .80, nc = 1.0 - c;
    static constexpr double a = Ms / 3.2; // shape: where the tape starts to bend
    double M = 0.0, H = 0.0;
    void clear() { M = H = 0.0; }
    static double slope(double m, double h, double dh) {
        const double q = (h + alpha * m) / a;
        double l, ld; // Langevin function and its derivative
        if (std::fabs(q) < 1e-3) {
            l = q / 3.0;
            ld = 1.0 / 3.0;
        } else {
            const double co = 1.0 / std::tanh(q), iq = 1.0 / q;
            l = co - iq;
            ld = iq * iq - co * co + 1.0;
        }
        const double diff = l * Ms - m, dir = dh >= 0.0 ? 1.0 : -1.0;
        const double f1 = dir * diff > 0.0 ? nc * diff / (nc * dir * k - alpha * diff) : 0.0;
        const double f2 = c * Ms / a * ld;
        return (f1 + f2) / (1.0 - alpha * f2);
    }
    double run(double h) {
        const double dh = h - H;
        const double k1 = slope(M, H, dh) * dh;
        const double next = M + slope(M + .5 * k1, H + .5 * dh, dh) * dh;
        M = std::min(1.2 * Ms, std::max(-1.2 * Ms, next));
        H = h;
        return M;
    }
};

// Linear-phase half-band, 31 taps (Kaiser), for the 2x stage around the hysteresis.
struct HalfBand {
    static constexpr int N = 8, L = 2 * N, K = L - 1; // N odd taps on each side
    float up[L]{}, d0[L]{}, d1[L]{};
    int p = 0, q = 0;
    void clear() { *this = HalfBand{}; }
    void interpolate(const float *h, float x, float &a, float &b) {
        up[p] = x;
        float s = 0.f;
        for (int i = 0; i < N; ++i) s += h[i] * (up[(p + L - (N - 1 - i)) & K] + up[(p + L - (N + i)) & K]);
        a = up[(p + L - N) & K];
        b = 2.f * s;
        p = (p + 1) & K;
    }
    float decimate(const float *h, float a, float b) {
        d0[q] = a;
        d1[q] = b;
        float s = 0.f;
        for (int i = 0; i < N; ++i) s += h[i] * (d1[(q + L - (N - 1 - i)) & K] + d1[(q + L - (N + i)) & K]);
        const float y = .5f * d0[(q + L - (N - 1)) & K] + s;
        q = (q + 1) & K;
        return y;
    }
};

class Engine {
public:
    enum Phase { IDLE, PULLING, SNAGGED, WAITING, CHASING };

    static uint32_t tape_length(double rate) { return uint32_t(std::ceil((kMaxLag + kMaxEcho + kMargin) * rate)) + 64; }
    static uint32_t diffuser_length(double rate) { return uint32_t(std::ceil(.085 * rate)) + 8; }
    static constexpr size_t kKernelFloats = size_t(kBands) * (kPhases + 1) * kTaps;
    static size_t floats_needed(double rate) {
        return 2 * size_t(tape_length(rate)) + 2 * size_t(kDiffusers) * diffuser_length(rate) + kKernelFloats;
    }

    // `memory` holds floats_needed(rate) floats and stays valid for the engine's life. Not realtime.
    void prepare(double rate, float *memory, uint32_t seed) {
        rate_ = rate;
        dt_ = 1.0 / rate;
        size_ = tape_length(rate);
        dsize_ = diffuser_length(rate);
        kernel_ = memory;
        memory += kKernelFloats;
        for (auto &l : line_) { l = memory; memory += size_; }
        for (auto &side : diff_)
            for (auto &d : side) { d = memory; memory += dsize_; }
        seed_ = (seed * 2654435761u) ^ 99991u;
        if (!seed_) seed_ = 99991u;
        design();
        calibrate();
        reset();
    }
    void reset() {
        for (auto *l : line_) std::fill_n(l, size_, 0.f);
        for (auto &side : diff_)
            for (auto *d : side) std::fill_n(d, dsize_, 0.f);
        w_ = dw_ = 0;
        rng_.s = seed_;
        for (int c = 0; c < 2; ++c) {
            hyst_[c].clear();
            hb_[c].clear();
            lp1_[c] = lp2_[c] = hp_[c] = dcx_[c] = dcy_[c] = b1_[c] = b2_[c] = 0.f;
            pos_[c] = pos_step_[c] = feedback_[c] = 0.f;
            wow_drift_[c] = wob_[c] = scrape_[c] = oxide_[c] = Drift{};
            crease_[c] = Crease{};
            wear_g_[c] = 1.f;
            wear_step_[c] = 0.f;
            wow_ph_[c] = c * .37;
            fl_ph_[c] = c * .21;
        }
        speed_ = mid_ = target_ = 1.0;
        lag_ = reel_ = 0.0;
        phase_ = IDLE;
        fade_ = 1.f;
        fade_jump_ = 0.0;
        progress_ = 0.f;
        threshold_ = 1.f;
        patience_ = 6.f;
        armed_ = false;
        env_ = slow_ = peak_ = floor_ = quick_ = heard_ = 0.f;
        since_onset_ = 1.f;
        onset_ = above_ = spoken_ = gate_ = gate_rise_ = clock_hi_ = clock_rise_ = false;
        smear_ph_ = 0.0;
        pulls_ = 0;
        worn_ = 0.f;
        tick_ = 0;
        primed_ = false;
    }

    void set_target(int p, float v) { t_[p] = std::isfinite(v) ? v : 0.f; }
    bool wants_params() const { return tick_ == 0; } // parameters are read on this frame

    void frame(float xl, float xr, float gate, float clock, bool clocked, float &yl, float &yr) {
        const float x[2] = {std::isfinite(xl) ? clamp(xl, -16.f, 16.f) : 0.f, std::isfinite(xr) ? clamp(xr, -16.f, 16.f) : 0.f};
        listen(std::max(std::fabs(x[0]), std::fabs(x[1])));
        // Edges are looked for every frame, so a one-sample trigger is never missed.
        const bool held = (gate_ ? gate > .1f : gate >= .5f) || t_[P_HOLD] >= .5f;
        if (held && !gate_) gate_rise_ = true;
        gate_ = held;
        const bool hi = clock_hi_ ? clock > .1f : clock >= .5f;
        if (hi && !clock_hi_) clock_rise_ = true;
        clock_hi_ = hi;
        if (tick_ == 0) control(clocked);
        tick_ = (tick_ + 1) % kTick;

        // Transport: two one-poles in a row give the reels their mass.
        mid_ += (target_ - mid_) * mass_a_;
        speed_ += (mid_ - speed_) * mass_a_;
        lag_ = std::max(0.0, lag_ + 1.0 - speed_);
        reel_ += .4 * speed_ * dt_;
        if (fade_ < 1.f) fade_ = std::min(1.f, fade_ + fade_step_);
        for (int p : kSmoothed) sm_[p] += (goal_[p] - sm_[p]) * smooth_a_;
        echo_len_ += (echo_goal_ - echo_len_) * echo_a_;

        // Record: what comes in, plus the repeats, goes onto the tape.
        for (int c = 0; c < 2; ++c) line_[c][w_] = record(c, x[c] + feedback_[c]);

        // Play.
        const double fast = std::fabs(speed_);
        const double band = fast > 1.0 ? std::min(double(kBands - 1) - 1e-6, 2.0 * std::log2(fast)) : 0.0;
        // A slow tape plays softer and a stopped one is silent; it also keeps slowed-down bass from rumbling.
        const float alive = smoothstep(float(fast) * (1.f / .14f)) * std::sqrt(std::min(1.f, float(fast)));
        float play[2], echo[2];
        for (int c = 0; c < 2; ++c) {
            pos_[c] += pos_step_[c];
            const double at = lag_ + pos_[c];
            play[c] = alive * head(c, at, band);
            echo[c] = alive * head(c, at + echo_len_ * (c ? echo_skew_ : 1.0), band);
        }
        smear(echo);
        float out[2];
        for (int c = 0; c < 2; ++c) {
            feedback_[c] = flush(echo[c] * sm_[P_REPEATS] * loop_trim_);
            const float y = play[c] + echo[c] * sm_[P_ECHO];
            const float dc = y - dcx_[c] + dc_r_ * dcy_[c];
            dcx_[c] = y;
            dcy_[c] = flush(dc);
            // Head bump: a band-pass added back. Playback side, so the repeats never build up bass.
            const float v3 = dc - b2_[c], v1 = bump_a1_ * b1_[c] + bump_a2_ * v3, v2 = b2_[c] + bump_a2_ * b1_[c] + bump_a3_ * v3;
            b1_[c] = flush(2.f * v1 - b1_[c]);
            b2_[c] = flush(2.f * v2 - b2_[c]);
            const float wet = dc + sm_[P_AGE] * .5f * bump_k_ * v1;
            out[c] = (x[c] + (wet - x[c]) * sm_[P_MIX]) * sm_[P_OUTPUT];
            if (!std::isfinite(out[c])) out[c] = 0.f;
        }
        if (++w_ >= size_) w_ = 0;
        yl = out[0];
        yr = out[1];
    }

    double speed() const { return speed_; }
    float reel() const { return float(reel_ - std::floor(reel_)); } // turns of the reels, for the display
    double behind() const { return lag_ * dt_; } // seconds
    bool pulled() const { return phase_ != IDLE; }
    Phase phase() const { return phase_; }
    float worn() const { return worn_; } // 0..1, how far the tape is off the head right now
    uint32_t pulls() const { return pulls_; }

private:
    static constexpr int kSmoothed[] = {P_REPEATS, P_ECHO, P_OUTPUT, P_MIX, P_AGE, P_DRIVE};
    struct Crease { float t = 1.f, step = 0.f, amount = 0.f; };

    // ---- listening to the playing ---------------------------------------------------------------------------
    void listen(float a) {
        quick_ += (a - quick_) * (a > quick_ ? quick_up_ : quick_down_);
        slow_ += (a - slow_) * slow_a_;
        env_ += (a - env_) * (a > env_ ? quick_up_ : env_down_);
        peak_ = std::max(env_, peak_ * peak_fall_);
        floor_ = std::min(floor_, env_);
        if (!spoken_ && env_ > 1.5f * floor_ + .004f) { // a phrase has begun since the last one ended
            spoken_ = true;
            peak_ = env_; // measured against itself, not against the phrase before
        }
        if (quick_ > 2.2f * slow_ + .003f) {
            if (!above_ && since_onset_ > .09f) {
                onset_ = true;
                since_onset_ = 0.f;
            }
            above_ = true;
        } else if (quick_ < 1.8f * slow_ + .002f) {
            above_ = false;
        }
        since_onset_ = std::min(10.f, since_onset_ + float(dt_));
        heard_ = a > 8e-4f ? 2.f : std::max(0.f, heard_ - float(dt_));
        quick_ = flush(quick_);
        slow_ = flush(slow_);
        env_ = flush(env_);
        peak_ = flush(peak_);
    }

    // ---- the transport --------------------------------------------------------------------------------------
    bool free_tuning() const { return t_[P_TUNING] < .5f; }

    // Where the lag would settle if the motor were set to normal speed now: the lag minus the momentum still in
    // the reels. It changes by exactly (1 - target) per frame, so a move lands where it should at any weight.
    double landing() const { return lag_ - mass_ * ((mid_ - 1.0) + (speed_ - 1.0)); }

    void start(float accent, bool by_hand) {
        const float vary = clamp(t_[P_VARY], 0.f, 1.f);
        const float pull = clamp(t_[P_PULL], .02f, 4.f) * std::exp2(vary * 1.3f * rng_.tri()) * accent;
        const float m = clamp(t_[P_MOTION] + vary * .4f * rng_.tri(), 0.f, 1.f);
        if (free_tuning()) {
            pull_speed_ = m < .5f ? .82f * (1.f - 2.f * m) : -2.5f * (2.f * m - 1.f);
            top_speed_ = 2.f;
        } else {
            const bool fifths = t_[P_TUNING] >= 1.5f;
            pull_speed_ = m < .35f ? (fifths ? 2.f / 3.f : .5f) : m < .6f ? 0.f : m < .85f ? -1.f : (fifths ? -1.5f : -2.f);
            top_speed_ = fifths ? 1.5f : 2.f;
        }
        // Heavy reels need time to answer, so a short pull grows with Weight until its shape can be heard.
        const double reach = std::max(double(pull) * rate_, 1.7 * mass_ * (1.0 - double(pull_speed_)));
        goal_lag_ = std::min(kMaxLag * rate_, std::max(0.0, landing()) + reach);
        const float lazy = 1.f - clamp(t_[P_CATCH], 0.f, 1.f);
        wait_ = 5.f * lazy * lazy * std::exp2(vary * rng_.tri());
        held_ = 0.f;
        armed_ = false;
        threshold_ = std::max(.05f, 1.f + vary * (rng_.expo() - 1.f));
        progress_ = std::min(.8f * threshold_, (6.f - patience_) * t_[P_OFTEN] / 60.f); // waiting for a note counts too
        patience_ = 6.f;
        ++pulls_;
        phase_ = PULLING;
        if (!by_hand && rng_.uni() < t_[P_SNAG]) {
            // The tape catches: the same moment again and again, each a little slower, then it lets go.
            phase_ = SNAGGED;
            slice_ = double(.05f + .22f * std::min(1.f, pull) * (.4f + .6f * rng_.uni())) * rate_;
            left_ = 2 + int(rng_.uni() * 4.f);
            travelled_ = 0.0;
            snag_speed_ = 1.f;
            then_pull_ = rng_.uni() < .4f;
        }
    }

    void decide(bool clocked, float tick_s) {
        // The count runs on during a pull, so How Often stays true; a busy tape carries over part of a wait at most.
        if (heard_ > 0.f && !armed_) progress_ = std::min(progress_ + t_[P_OFTEN] / 60.f * tick_s, phase_ == IDLE ? 1e6f : .8f * threshold_);
        if (gate_rise_) {
            start(1.f, true);
        } else if (phase_ == IDLE && t_[P_OFTEN] > 0.f && heard_ > 0.f) {
            const float react = clamp(t_[P_REACT], -1.f, 1.f);
            if (!armed_ && progress_ >= threshold_) {
                armed_ = true;
                patience_ = 6.f;
                const bool reacts = rng_.uni() < std::fabs(react);
                wants_ = !reacts ? 0 : react > 0.f ? 1 : -1;
                onset_ = false;
            }
            if (armed_) {
                patience_ -= tick_s;
                if (wants_ == 1 && onset_) wants_ = 0;
                if (wants_ == -1 && spoken_ && env_ < .4f * peak_) {
                    wants_ = 0;
                    spoken_ = false;
                    peak_ = floor_ = env_;
                }
                if (patience_ <= 0.f) wants_ = 0;
                if (wants_ == 0 && (!clocked || clock_rise_ || patience_ < -4.f)) {
                    // With React up, a loud note pulls further than a soft one.
                    const float loud = clamp((20.f * std::log10(quick_ + 1e-6f) + 24.f) / 18.f, -1.f, 1.f);
                    start(std::exp2(std::max(0.f, react) * loud), false);
                }
            }
        }
        gate_rise_ = clock_rise_ = onset_ = false;
    }

    void move(float tick_s) {
        const double land = landing();
        switch (phase_) {
        case IDLE:
            target_ = 1.0 + std::min(.01, std::max(0.0, land) / (.4 * rate_));
            break;
        case PULLING:
            target_ = pull_speed_;
            held_ += tick_s;
            if (gate_) {
                if (land >= kMaxLag * rate_) target_ = 1.0; // as far back as it goes: stay there until let go
            } else if (land >= goal_lag_) {
                if (land > goal_lag_ + .05 * rate_) wait_ = 0.f; // a held pull comes back when let go
                phase_ = WAITING;
                target_ = 1.0;
            }
            break;
        case SNAGGED:
            target_ = snag_speed_;
            travelled_ += speed_ * kTick;
            if (travelled_ >= slice_ && fade_ >= 1.f) {
                if (left_-- > 0 && lag_ + travelled_ < kMaxLag * rate_) {
                    fade_jump_ = travelled_; // splice back to where the slice began
                    lag_ += travelled_;
                    fade_ = 0.f;
                    travelled_ = 0.0;
                    snag_speed_ *= .99f - .09f * t_[P_VARY] * rng_.uni();
                } else if (then_pull_) {
                    goal_lag_ = std::min(kMaxLag * rate_, goal_lag_ + lag_);
                    phase_ = PULLING;
                } else {
                    phase_ = WAITING;
                }
            }
            break;
        case WAITING:
            target_ = 1.0;
            wait_ -= tick_s;
            if (wait_ <= 0.f) phase_ = CHASING;
            break;
        case CHASING: {
            const double room = std::max(0.0, land);
            const double lazy = 1.0 - double(clamp(t_[P_CATCH], 0.f, 1.f));
            const double ease = (free_tuning() ? .22 * std::pow(10.0, lazy) : .03) * rate_;
            target_ = 1.0 + std::min(double(top_speed_) - 1.0, room / ease);
            if (room <= .01 * ease + 8.0) {
                phase_ = IDLE;
            }
            break;
        }
        }
    }

    // ---- control rate ---------------------------------------------------------------------------------------
    void control(bool clocked) {
        const float tick_s = float(kTick * dt_), rate = float(rate_);
        goal_[P_REPEATS] = clamp(t_[P_REPEATS], 0.f, 1.1f);
        goal_[P_ECHO] = clamp(t_[P_ECHO], 0.f, 1.f);
        goal_[P_OUTPUT] = from_db(clamp(t_[P_OUTPUT], -24.f, 12.f));
        goal_[P_MIX] = clamp(t_[P_MIX], 0.f, 1.f);
        goal_[P_AGE] = clamp(t_[P_AGE], 0.f, 1.f);
        goal_[P_DRIVE] = clamp(t_[P_DRIVE], 0.f, 24.f);
        const float smear_to = clamp(t_[P_SMEAR], 0.f, 1.f);
        if (!primed_) {
            for (int p : kSmoothed) sm_[p] = goal_[p];
            smear_ = smear_to;
        }
        smear_ += (smear_to - smear_) * std::min(1.f, tick_s / .05f);

        const double mass = rate_ * .012 * std::pow(40.0, double(clamp(t_[P_WEIGHT], 0.f, 1.f)));
        mass_a_ = 1.0 - std::exp(-1.0 / mass);
        mass_ = 1.0 / mass_a_ - 1.0; // what a discrete one-pole still travels per unit of speed
        decide(clocked, tick_s);
        move(tick_s);

        // Saturation gain and its makeup.
        const float db = sm_[P_DRIVE], at = db / 24.f * float(kMakeup - 1);
        const int i = std::min(kMakeup - 2, int(at));
        drive_g_ = from_db(db);
        makeup_ = makeup_table_[i] + (makeup_table_[i + 1] - makeup_table_[i]) * (at - float(i));
        loop_trim_ = quiet_table_[i] + (quiet_table_[i + 1] - quiet_table_[i]) * (at - float(i));

        // Echo head, moved closer by what the smear adds, so the rhythm holds.
        const double time = double(clamp(t_[P_TIME], .04f, 4.f));
        const float want_scale = float(std::min(1.0, .55 * time / double(kDiffuserSum)));
        const float spread = clamp(t_[P_SPREAD], 0.f, 1.f);
        blend_ = smoothstep(smear_ / .15f);
        echo_goal_ = (time - double(blend_ * want_scale * kDiffuserSum)) * rate_;
        echo_skew_ = 1.0 + .011 * double(spread);
        if (!primed_) {
            echo_len_ = echo_goal_;
            scale_ = want_scale;
        }
        scale_ += (want_scale - scale_) * std::min(1.f, tick_s / .12f);
        smear_g_ = .30f + .40f * smear_;
        smear_turn_ = smear_ * spread * .8f;
        smear_norm_ = 1.f / std::sqrt(1.f - 2.f * smear_turn_ * (1.f - smear_turn_) * (1.f - .8660254f));

        // Wow, flutter and scrape are position errors at the head, sized by the speed error they cause.
        const float wow = clamp(t_[P_WOW], 0.f, 1.f), fl = clamp(t_[P_FLUTTER], 0.f, 1.f);
        const float wow_amp = .036f * wow * std::sqrt(wow) / float(2 * kPi * .55) * rate;
        const float fl_amp = .006f * fl * std::sqrt(fl) / float(2 * kPi * 7.0) * rate;
        const float rest = .0022f * rate + 10.f + 1.15f * wow_amp + 2.2f * fl_amp;
        rest_ = primed_ ? rest_ + (rest - rest_) * std::min(1.f, tick_s / .3f) : rest;
        float err[2];
        for (int c = 0; c < 2; ++c) {
            const float wander = wow_drift_[c].step(tick_s * .7f, rng_);
            wow_ph_[c] += double(tick_s * (.55f + .16f * wander));
            wow_ph_[c] -= std::floor(wow_ph_[c]);
            const float am = .7f + .3f * wob_[c].step(tick_s * 1.7f, rng_);
            fl_ph_[c] += double(tick_s * 3.05f * (1.f + .03f * wander));
            fl_ph_[c] -= std::floor(fl_ph_[c]);
            const double f = 2 * kPi * fl_ph_[c];
            err[c] = wow_amp * (.55f * float(std::sin(2 * kPi * wow_ph_[c])) + .45f * wander) +
                     fl_amp * (am * float(std::sin(2 * f) + .35 * std::sin(3 * f + 1.0) + .3 * std::sin(5 * f + 2.0)) +
                               .18f * scrape_[c].step(tick_s * 47.f, rng_));
        }
        err[1] = err[0] + (err[1] - err[0]) * spread;
        for (int c = 0; c < 2; ++c) {
            const float goal = std::max(rest_ + err[c], 10.f);
            if (!primed_) pos_[c] = goal;
            pos_step_[c] = (goal - pos_[c]) / float(kTick);
        }
        age_and_wear(tick_s, spread);
        primed_ = true;
    }

    // Wear is spacing loss: dirt or a crease lifts the tape off the head, so the highs go first, then the level.
    void age_and_wear(float tick_s, float spread) {
        const float wear = clamp(t_[P_WEAR], 0.f, 1.f), age = goal_[P_AGE];
        if (wear > 0.f && rng_.uni() < 2.6f * wear * std::sqrt(wear) * tick_s) {
            const float u = rng_.uni(), v = rng_.uni();
            const float amount = (.25f + .95f * u * u + .3f * wear) * std::sqrt(wear);
            const float step = tick_s / (.05f + .5f * v * v + .15f * wear);
            const int side = rng_.uni() < .5f ? 0 : 1;
            for (int c = 0; c < 2; ++c)
                if (crease_[c].t >= 1.f) crease_[c] = Crease{0.f, step, amount * (c == side ? 1.f : 1.f - .8f * spread)};
        }
        worn_ = 0.f;
        const float fc = 19000.f * std::pow(2600.f / 19000.f, age);
        for (int c = 0; c < 2; ++c) {
            const float o = .5f + .5f * oxide_[c].step(tick_s * .45f, rng_);
            float d = .45f * wear * o * o;
            if (crease_[c].t < 1.f) {
                crease_[c].t += crease_[c].step;
                const float s = std::sin(float(kPi) * std::min(1.f, crease_[c].t));
                d += crease_[c].amount * s * s;
            }
            worn_ = std::max(worn_, d);
            const float lift = std::exp(-3.1f * d), gain = std::exp(-1.5f * d);
            lp1_a_[c] = pole(fc * lift);
            lp2_a_[c] = pole(std::min(2.f * fc, 21000.f) * lift);
            if (!primed_) wear_g_[c] = gain;
            wear_step_[c] = (gain - wear_g_[c]) / float(kTick);
        }
        worn_ = std::min(1.f, worn_);
        hp_a_ = pole(14.f + 70.f * age * age);
    }
    float pole(float hz) const { return 1.f - std::exp(-6.2831853f * std::min(hz, .45f * float(rate_)) * float(dt_)); }

    // ---- signal path ----------------------------------------------------------------------------------------
    float record(int c, float x) {
        float a, b;
        hb_[c].interpolate(half_, x * drive_g_, a, b);
        a = float(hyst_[c].run(double(a)));
        b = float(hyst_[c].run(double(b)));
        const float y = hb_[c].decimate(half_, a, b) * makeup_;
        lp1_[c] = flush(lp1_[c] + (y - lp1_[c]) * lp1_a_[c]);
        lp2_[c] = flush(lp2_[c] + (lp1_[c] - lp2_[c]) * lp2_a_[c]);
        hp_[c] = flush(hp_[c] + (lp2_[c] - hp_[c]) * hp_a_);
        wear_g_[c] += wear_step_[c];
        return (lp2_[c] - hp_[c]) * wear_g_[c];
    }

    // Windowed sinc, `back` frames behind the write position. Above normal speed the kernel narrows
    // (half-octave bands, interpolated), so fast catch-ups don't alias.
    float read(int c, double back, double band) const {
        back = std::min(std::max(back, 9.0), double(size_) - 24.0);
        double p = double(w_) - back;
        if (p < 0.0) p += double(size_);
        const int i = int(p);
        const float f = float(p - double(i)) * float(kPhases);
        const int ph = std::min(kPhases - 1, int(f));
        const float u = f - float(ph);
        const int b = int(band);
        const float v = float(band - double(b));
        const float *k0 = kernel_ + (size_t(b) * (kPhases + 1) + size_t(ph)) * kTaps, *k1 = k0 + kTaps;
        float wrapped[kTaps];
        const float *src = line_[c];
        const int size = int(size_), first = i - kTaps / 2 + 1;
        if (first >= 0 && first + kTaps <= size) {
            src += first;
        } else {
            for (int n = 0; n < kTaps; ++n) {
                int j = first + n;
                if (j < 0) j += size;
                else if (j >= size) j -= size;
                wrapped[n] = line_[c][j];
            }
            src = wrapped;
        }
        float s = 0.f;
        for (int n = 0; n < kTaps; ++n) s += src[n] * (k0[n] + (k1[n] - k0[n]) * u);
        if (v > 0.f) {
            k0 += size_t(kPhases + 1) * kTaps;
            k1 += size_t(kPhases + 1) * kTaps;
            float s2 = 0.f;
            for (int n = 0; n < kTaps; ++n) s2 += src[n] * (k0[n] + (k1[n] - k0[n]) * u);
            s += (s2 - s) * v;
        }
        return s;
    }
    float head(int c, double back, double band) const {
        const float y = read(c, back, band);
        if (fade_ >= 1.f) return y;
        const float old = read(c, back - fade_jump_, band);
        return old + (y - old) * smoothstep(fade_);
    }

    // Repeats diffuser: four all-passes a side, the sides turned into each other, lengths slowly moving.
    void smear(float (&x)[2]) {
        if (blend_ > 0.f) {
            float y[2] = {x[0], x[1]};
            smear_ph_ += dt_ * .31;
            if (smear_ph_ >= 1.0) smear_ph_ -= 1.0;
            const float tri = float(4.0 * std::fabs(smear_ph_ - .5) - 1.0);
            for (int s = 0; s < kDiffusers; ++s) {
                for (int c = 0; c < 2; ++c) {
                    const float sway = ((s + c) & 1 ? .22f : -.22f) * tri * smear_;
                    const float len = std::max(4.f, (kDiffuserMs[c][s] * scale_ + sway) * .001f * float(rate_));
                    const int n = int(len);
                    const float *d = diff_[c][s];
                    const auto tap = [&](int age) {
                        const int j = int(dw_) - age;
                        return d[j < 0 ? j + int(dsize_) : j];
                    };
                    const float t0 = tap(n), z = t0 + (tap(n + 1) - t0) * (len - float(n));
                    const float v = flush(y[c] + smear_g_ * z);
                    diff_[c][s][dw_] = v;
                    y[c] = z - smear_g_ * v;
                }
                const float l = .8660254f * y[0] - .5f * y[1], r = .5f * y[0] + .8660254f * y[1];
                y[0] = (y[0] + (l - y[0]) * smear_turn_) * smear_norm_;
                y[1] = (y[1] + (r - y[1]) * smear_turn_) * smear_norm_;
            }
            for (int c = 0; c < 2; ++c) x[c] += (y[c] - x[c]) * blend_;
        } else { // clear the lines as they pass, so turning Smear up never plays old sound
            for (auto &side : diff_)
                for (auto *d : side) d[dw_] = 0.f;
        }
        if (++dw_ >= dsize_) dw_ = 0;
    }

    // ---- design ---------------------------------------------------------------------------------------------
    static double bessel(double x) {
        double s = 1, t = 1;
        for (int k = 1; k < 25; ++k) {
            t *= x / (2 * k);
            s += t * t;
        }
        return s;
    }
    void design() {
        const double cut[kBands] = {.94, .66, .46, .33};
        for (int b = 0; b < kBands; ++b)
            for (int p = 0; p <= kPhases; ++p) {
                float *k = kernel_ + (size_t(b) * (kPhases + 1) + size_t(p)) * kTaps;
                double sum = 0;
                for (int n = 0; n < kTaps; ++n) {
                    const double x = n - (kTaps / 2 - 1) - double(p) / kPhases, r = x / (kTaps / 2);
                    const double win = std::fabs(r) >= 1 ? 0 : bessel(6.0 * std::sqrt(1 - r * r)) / bessel(6.0);
                    k[n] = float((std::fabs(x) < 1e-9 ? cut[b] : std::sin(kPi * cut[b] * x) / (kPi * x)) * win);
                    sum += double(k[n]);
                }
                for (int n = 0; n < kTaps; ++n) k[n] = float(double(k[n]) / sum);
            }
        double h[HalfBand::N], sum = 0;
        for (int i = 0; i < HalfBand::N; ++i) {
            const double x = 2 * i + 1, r = x / (2 * HalfBand::N);
            h[i] = std::fabs(std::sin(kPi * x / 2)) * (i & 1 ? -1.0 : 1.0) / (kPi * x) * bessel(7.0 * std::sqrt(1 - r * r));
            sum += 2 * h[i];
        }
        for (int i = 0; i < HalfBand::N; ++i) half_[i] = float(h[i] * .5 / sum);
        const auto a = [&](double seconds) { return float(1 - std::exp(-dt_ / seconds)); };
        smooth_a_ = a(.015);
        echo_a_ = double(a(.16));
        fade_step_ = float(dt_ / .007);
        dc_r_ = float(1 - 2 * kPi * 7 * dt_);
        quick_up_ = a(.002);
        quick_down_ = a(.06);
        env_down_ = a(.18);
        slow_a_ = a(.25);
        peak_fall_ = float(std::exp(-dt_ / 6.0));
        const float g = float(std::tan(kPi * std::min(.45, 85.0 * dt_)));
        bump_k_ = 1.f / .9f;
        bump_a1_ = 1.f / (1.f + g * (g + bump_k_));
        bump_a2_ = g * bump_a1_;
        bump_a3_ = g * bump_a2_;
    }
    // Level out = level in for a 0.2-peak tone at every drive, measured on the model itself. Quieter sound comes
    // out louder than that (it is compressed less), so the repeats are trimmed by the difference: at Repeats 1
    // a quiet echo holds its level and a loud one settles.
    void calibrate() {
        for (int i = 0; i < kMakeup; ++i) {
            const double g = double(from_db(24.f * float(i) / float(kMakeup - 1)));
            makeup_table_[i] = float(1.0 / model_gain(g, .2));
            quiet_table_[i] = float(std::min(1.0, model_gain(g, .2) / model_gain(g, .01)) * .988);
        }
    }
    static double model_gain(double drive, double level) {
        Hysteresis h;
        double s = 0;
        const int n = 256;
        for (int j = 0; j < 3 * n; ++j) {
            const double u = std::sin(2 * kPi * j / n), y = h.run(drive * level * u);
            if (j >= 2 * n) s += y * u;
        }
        return 2.0 * s / n / level;
    }

    static constexpr int kMakeup = 13;
    double rate_ = 48000, dt_ = 1.0 / 48000;
    uint32_t size_ = 0, dsize_ = 0, w_ = 0, dw_ = 0, seed_ = 99991;
    float *kernel_ = nullptr, *line_[2]{}, *diff_[2][kDiffusers]{};
    float half_[HalfBand::N]{}, makeup_table_[kMakeup]{}, quiet_table_[kMakeup]{};
    float t_[P_COUNT]{}, goal_[P_COUNT]{}, sm_[P_COUNT]{};
    Rng rng_;
    // transport
    double speed_ = 1, mid_ = 1, target_ = 1, lag_ = 0, reel_ = 0, mass_ = 1, mass_a_ = 1, goal_lag_ = 0;
    Phase phase_ = IDLE;
    float pull_speed_ = 0, top_speed_ = 2, wait_ = 0, held_ = 0, snag_speed_ = 1;
    double slice_ = 0, travelled_ = 0, fade_jump_ = 0;
    float fade_ = 1, fade_step_ = .001f, progress_ = 0, threshold_ = 1, patience_ = 6;
    int left_ = 0, wants_ = 0;
    bool then_pull_ = false, armed_ = false, gate_ = false, gate_rise_ = false, clock_hi_ = false, clock_rise_ = false;
    uint32_t pulls_ = 0;
    // listening
    float env_ = 0, slow_ = 0, peak_ = 0, floor_ = 0, quick_ = 0, heard_ = 0, since_onset_ = 1;
    float quick_up_ = 0, quick_down_ = 0, env_down_ = 0, slow_a_ = 0, peak_fall_ = 1;
    bool onset_ = false, above_ = false, spoken_ = false;
    // heads and wear
    float pos_[2]{}, pos_step_[2]{}, rest_ = 0;
    double wow_ph_[2]{}, fl_ph_[2]{};
    Drift wow_drift_[2], wob_[2], scrape_[2], oxide_[2];
    Crease crease_[2];
    float wear_g_[2]{1, 1}, wear_step_[2]{}, worn_ = 0;
    double echo_len_ = 0, echo_goal_ = 0, echo_a_ = 0, echo_skew_ = 1, smear_ph_ = 0;
    float smear_ = 0, smear_g_ = 0, smear_turn_ = 0, smear_norm_ = 1, blend_ = 0, scale_ = 1, feedback_[2]{};
    // tone
    Hysteresis hyst_[2];
    HalfBand hb_[2];
    float drive_g_ = 1, makeup_ = 1, loop_trim_ = 1, lp1_[2]{}, lp2_[2]{}, hp_[2]{}, lp1_a_[2]{}, lp2_a_[2]{}, hp_a_ = 0;
    float dcx_[2]{}, dcy_[2]{}, dc_r_ = .999f, b1_[2]{}, b2_[2]{};
    float bump_k_ = 1, bump_a1_ = 1, bump_a2_ = 0, bump_a3_ = 0, smooth_a_ = .002f;
    int tick_ = 0;
    bool primed_ = false;
};

} // namespace tape
