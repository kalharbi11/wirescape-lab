// SPDX-License-Identifier: GPL-3.0-only
// Ember engine: one stereo instance, one base-rate frame at a time. No SDK dependency.
// Signal flow per side (DESIGN.md): drive -> emphasis -> circuit (4x, ADAA) -> de-emphasis ->
// auto-gain -> filter -> EQ -> width -> mix with the (equally delayed) dry signal -> output.
#pragma once
#include "core.h"

namespace ember {

enum Param : int {
    P_DRIVE, P_CIRCUIT, P_CHARACTER, P_EMPHASIS, P_FILTER_TYPE, P_CUTOFF, P_RESONANCE, P_LOW, P_HIGH,
    P_ENV_ATTACK, P_ENV_RELEASE, P_ENV_DRIVE, P_ENV_FILTER, P_AUTO_GAIN, P_WIDTH, P_OUTPUT, P_MIX, P_COUNT
};
struct Range { float lo, hi, init; };
constexpr Range kRange[P_COUNT] = {
    {0.f, 40.f, 8.f},       // drive dB
    {0.f, 7.f, 3.f},        // circuit (stepped)
    {0.f, 1.f, .5f},        // character
    {-1.f, 1.f, 0.f},       // emphasis
    {0.f, 5.f, 0.f},        // filter_type (stepped)
    {20.f, 20000.f, 1200.f},// cutoff Hz (log)
    {0.f, 1.f, .3f},        // resonance
    {-12.f, 12.f, 0.f},     // low dB
    {-12.f, 12.f, 0.f},     // high dB
    {.5f, 200.f, 5.f},      // env_attack ms (log)
    {5.f, 2000.f, 150.f},   // env_release ms (log)
    {-24.f, 24.f, 0.f},     // env_drive dB
    {-6.f, 6.f, 0.f},       // env_filter octaves
    {0.f, 1.f, 1.f},        // auto_gain
    {0.f, 2.f, 1.f},        // width
    {-24.f, 12.f, 0.f},     // output dB
    {0.f, 1.f, 1.f},        // mix
};
constexpr float kEmphasisSpanDb = 18.f; // emphasis +-1: highs vs lows into the circuit, +-18 dB tilt
constexpr float kEmphasisPivot = 700.f;
constexpr float kEnvFloorDb = -48.f;    // the follower maps -48..0 dBFS to 0..1
constexpr float kFadeMs = 20.f;         // circuit crossfade
constexpr float kSmoothMs = 10.f;

struct Smooth {
    float v = 0.f;
    void to(float t, float a) {
        v += (t - v) * a;
        if (std::fabs(t - v) < 1e-5f * std::max(1.f, std::fabs(t))) v = t;
    }
};

// ITU-R BS.1770 K-weighting (pre-filter shelf + RLB high-pass), coefficients for any rate.
struct KWeight {
    Biquad shelf, hp;
    void clear() { shelf.clear(); hp.clear(); }
    void design(double rate) {
        double f0 = 1681.974450955533, G = 3.999843853973347, Q = .7071752369554196;
        double K = std::tan(kPi * f0 / rate), Vh = std::pow(10.0, G / 20), Vb = std::pow(Vh, .4996667741545416);
        double a0 = 1 + K / Q + K * K;
        shelf.b0 = (Vh + Vb * K / Q + K * K) / a0; shelf.b1 = 2 * (K * K - Vh) / a0; shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelf.a1 = 2 * (K * K - 1) / a0; shelf.a2 = (1 - K / Q + K * K) / a0;
        f0 = 38.13547087602444; Q = .5003270373238773; K = std::tan(kPi * f0 / rate);
        a0 = 1 + K / Q + K * K;
        hp.b0 = 1; hp.b1 = -2; hp.b2 = 1; hp.a1 = 2 * (K * K - 1) / a0; hp.a2 = (1 - K / Q + K * K) / a0;
    }
    float run(float x) { return hp.run(shelf.run(x)); }
};

class Engine {
public:
    void prepare(double rate) {
        rate_ = rate;
        fs4_ = rate * kOS;
        dc_.highpass(8.0, fs4_);
        kw_.design(rate);
        ms_a_ = float(1.0 - std::exp(-1.0 / (1.0 * rate)));      // 1 s mean square
        trim_a_ = float(1.0 - std::exp(-8.0 / (.15 * rate)));    // 150 ms trim glide (updated every 8 frames)
        halfband_taps(63, 8.0, tapsA_);
        halfband_taps(23, 8.0, tapsB_);
        smooth_a_ = float(1.0 - std::exp(-1.0 / (kSmoothMs * .001 * rate)));
        fade_step_ = float(1.0 / (kFadeMs * .001 * rate));
        reset();
    }
    void reset() {
        for (auto &s : side_) {
            s = Side{};
            s.dc.b0 = dc_.b0; s.dc.b1 = dc_.b1; s.dc.a1 = dc_.a1;
            s.kin = kw_;
            s.kwet = kw_;
            s.kin.clear();
            s.kwet.clear();
        }
        for (auto &s : slot_) {
            s.id = -1;
            s.char_seen = -1.f;
            s.ag = 1.f;
            s.ag_seen_drive = -1e9f;
            s.ag_seen_amt = -1.f;
            for (auto &st : s.state) st.clear();
        }
        for (auto &s : sm_) s = Smooth{};
        for (auto &w : ftype_w_) w = 0.f;
        ms_in_ = ms_wet_ = 0.f;
        trim_db_ = trim_target_db_ = 0.f;
        trim_g_ = 1.f;
        trim_phase_ = 0;
        primed_ = false;
        for (int p = 0; p < P_COUNT; ++p) t_[p] = kRange[p].init;
        env_ = 0.f;
        fade_ = 1.f;
        cur_ = 0;
        seen_char_ = seen_emph_ = seen_low_ = seen_high_ = seen_cut_ = seen_res_ = -1e9f;
        seen_att_ = seen_rel_ = seen_lowf_ = seen_highf_ = -1e9f;
        seen_drive_total_ = -1e9f;
        seen_out_ = -1e9f;
        out_gain_ = 1.f;
        filter_active_ = false;
        was_stereo_ = true;
        sqrt_inv_drive_ = 1.0;
    }
    static constexpr uint32_t latency() { return kLatency; }

    // Parameter targets: raw values, clamped here; a non-finite value keeps the previous target.
    void set_target(int p, float v) {
        if (std::isfinite(v)) t_[p] = std::min(kRange[p].hi, std::max(kRange[p].lo, v));
    }
    void set_targets(const float *target) {
        for (int p = 0; p < P_COUNT; ++p) set_target(p, target[p]);
    }
    // One base-rate frame. stereo == false: only the left side runs and both outputs carry it.
    void frame(const float *target, float xl, float xr, bool stereo, float &yl, float &yr, float &env_out) {
        set_targets(target);
        frame(xl, xr, stereo, yl, yr, env_out);
    }
    void frame(float xl, float xr, bool stereo, float &yl, float &yr, float &env_out) {
        const float *t = t_;
        const int circuit = int(std::lround(t[P_CIRCUIT]));
        const int ftype = int(std::lround(t[P_FILTER_TYPE]));
        if (!primed_) {
            for (int p = 0; p < P_COUNT; ++p) sm_[p].v = t[p];
            slot_[0].id = circuit;
            cur_ = 0;
            fade_ = 1.f;
            for (int k = 0; k < kFilterTypes; ++k) ftype_w_[k] = k == ftype ? 1.f : 0.f;
            eq_lowf_.v = kEqLow[circuit];
            eq_highf_.v = kEqHigh[circuit];
            primed_ = true;
        }
        for (int p = 0; p < P_COUNT; ++p)
            if (p != P_CIRCUIT && p != P_FILTER_TYPE && sm_[p].v != t[p]) sm_[p].to(t[p], smooth_a_);
        if (ftype_w_[ftype] != 1.f) for (int k = 0; k < kFilterTypes; ++k) {
            ftype_w_[k] += ((k == ftype ? 1.f : 0.f) - ftype_w_[k]) * smooth_a_;
            if (std::fabs(ftype_w_[k] - (k == ftype ? 1.f : 0.f)) < 1e-5f) ftype_w_[k] = k == ftype ? 1.f : 0.f;
        }

        // Circuit change: the outgoing circuit keeps running in the other slot while it fades out.
        if (circuit != slot_[cur_].id && fade_ < 1.f && circuit == slot_[cur_ ^ 1].id) {
            // Switched back during a fade: reverse it from where it is (no jump).
            cur_ ^= 1;
            fade_ = 1.f - fade_;
        } else if (circuit != slot_[cur_].id && fade_ >= 1.f) { // a new target mid-fade waits for the fade to end
            const int next = cur_ ^ 1;
            slot_[next].id = circuit;
            for (auto &st : slot_[next].state) st.clear();
            slot_[next].char_seen = -1.f;
            slot_[next].ag_seen_drive = -1e9f;
            cur_ = next;
            fade_ = 0.f;
        }
        if (fade_ < 1.f) fade_ = std::min(1.f, fade_ + fade_step_);
        const bool fading = fade_ < 1.f;
        eq_lowf_.to(kEqLow[slot_[cur_].id], smooth_a_);
        eq_highf_.to(kEqHigh[slot_[cur_].id], smooth_a_);

        // Mono -> stereo: the right side sat frozen while mono; start it from silence, not stale state.
        if (stereo && !was_stereo_) {
            Side &r = side_[1];
            r.A.clear(); r.B.clear();
            r.emph.clear(); r.deemph.clear(); r.low.clear(); r.high.clear(); r.dc.clear();
            r.kin.clear(); r.kwet.clear(); r.svf.clear();
            r.wet_sum = 0.f; r.dry_prev = 0.f;
            for (auto &sl : slot_) sl.state[1].clear();
        }
        was_stereo_ = stereo;

        // Sanitise input.
        if (!std::isfinite(xl)) xl = 0.f;
        if (!std::isfinite(xr)) xr = 0.f;
        xl = std::min(kInputLimit, std::max(-kInputLimit, xl));
        xr = std::min(kInputLimit, std::max(-kInputLimit, xr));

        // Envelope follower (linked): peak detector, attack/release one-pole.
        if (sm_[P_ENV_ATTACK].v != seen_att_) {
            seen_att_ = sm_[P_ENV_ATTACK].v;
            env_att_ = float(1.0 - std::exp(-1.0 / (double(seen_att_) * .001 * rate_)));
        }
        if (sm_[P_ENV_RELEASE].v != seen_rel_) {
            seen_rel_ = sm_[P_ENV_RELEASE].v;
            env_rel_ = float(1.0 - std::exp(-1.0 / (double(seen_rel_) * .001 * rate_)));
        }
        const float det = stereo ? std::max(std::fabs(xl), std::fabs(xr)) : std::fabs(xl);
        env_ += (det > env_ ? env_att_ : env_rel_) * (det - env_);
        env_ = flush(env_);
        const float env_db = 20.f * std::log10(env_ + 1e-9f);
        const float e = std::min(1.f, std::max(0.f, (env_db - kEnvFloorDb) / -kEnvFloorDb));
        env_out = e;

        // Drive and auto-gain.
        const float drive_total = std::min(64.f, std::max(-24.f, sm_[P_DRIVE].v + sm_[P_ENV_DRIVE].v * e));
        if (drive_total != seen_drive_total_) {
            seen_drive_total_ = drive_total;
            drive_g_ = db_to_gain(drive_total);
            inv_drive_ = 1.f / drive_g_;
            sqrt_inv_drive_ = std::sqrt(double(inv_drive_));
        }
        const float character = sm_[P_CHARACTER].v;
        for (int s = 0; s < 2; ++s) {
            Slot &sl = slot_[s];
            if (sl.id < 0 || (s != cur_ && !fading)) continue;
            if (sl.char_seen != character &&
                (std::fabs(character - sl.char_seen) >= kCharStep || character == t[P_CHARACTER])) {
                sl.char_seen = character;
                design_circuit(sl.id, character, fs4_, sl.setup);
                for (auto &st : sl.state) st.load(sl.setup); // also re-bases the ADAA on the new shape
                sl.ag_seen_drive = -1e9f;
            }
            if (sl.ag_seen_drive != drive_total || sm_[P_AUTO_GAIN].v != sl.ag_seen_amt) {
                sl.ag_seen_drive = drive_total;
                sl.ag_seen_amt = sm_[P_AUTO_GAIN].v;
                sl.ag = db_to_gain(sm_[P_AUTO_GAIN].v * autogain_db(sl.id, drive_total, character));
            }
        }

        // User emphasis (first-order tilt about the pivot) and its exact inverse.
        if (sm_[P_EMPHASIS].v != seen_emph_) {
            seen_emph_ = sm_[P_EMPHASIS].v;
            const double span = double(kEmphasisSpanDb) * seen_emph_;
            emph_.high_shelf(kEmphasisPivot, std::pow(10.0, span / 20.0), fs4_);
            emph_scale_ = std::pow(10.0, -span / 40.0);
            deemph_ = emph_.inverse();
            emph_on_ = seen_emph_ != 0.f;
            if (!emph_on_) for (auto &sd : side_) { sd.emph.clear(); sd.deemph.clear(); }
            for (auto &sd : side_) {
                auto copy = [](OnePole &d, const OnePole &c) { d.b0 = c.b0; d.b1 = c.b1; d.a1 = c.a1; };
                copy(sd.emph, emph_);
                copy(sd.deemph, deemph_);
            }
        }

        // Filter coefficients (cutoff follows the envelope in octaves).
        const float cutoff = std::min(std::min(20000.f, float(.45 * rate_)),
                                      std::max(16.f, sm_[P_CUTOFF].v * std::exp2(sm_[P_ENV_FILTER].v * e)));
        filter_active_ = ftype_w_[F_OFF] < 1.f;
        if (filter_active_ && (cutoff != seen_cut_ || sm_[P_RESONANCE].v != seen_res_)) {
            seen_cut_ = cutoff;
            seen_res_ = sm_[P_RESONANCE].v;
            const double g = std::tan(kPi * cutoff / fs4_);
            const double q = .6 * std::pow(20.0, double(seen_res_));
            svf_k_ = 1.0 / q;
            svf_a1_ = 1.0 / (1.0 + g * (g + svf_k_));
            svf_a2_ = g * svf_a1_;
            svf_a3_ = g * svf_a2_;
        }
        double c0 = 0, c1 = 0, c2 = 0;
        if (filter_active_) {
            const double k = svf_k_;
            const double w[kFilterTypes] = {ftype_w_[0], ftype_w_[1], ftype_w_[2], ftype_w_[3], ftype_w_[4], ftype_w_[5]};
            c0 = w[F_OFF] + w[F_HIGH] + w[F_NOTCH] + w[F_PEAK];
            c1 = k * (w[F_BAND] - w[F_HIGH] - w[F_NOTCH] + 3.0 * w[F_PEAK]);
            c2 = w[F_LOW] - w[F_HIGH];
        } else {
            for (auto &sd : side_) sd.svf.clear();
        }

        // EQ shelves (corners voiced per circuit).
        if (sm_[P_LOW].v != seen_low_ || eq_lowf_.v != seen_lowf_) {
            seen_low_ = sm_[P_LOW].v;
            seen_lowf_ = eq_lowf_.v;
            OnePole c;
            c.low_shelf(seen_lowf_, std::pow(10.0, seen_low_ / 20.0), fs4_);
            for (auto &sd : side_) { sd.low.b0 = c.b0; sd.low.b1 = c.b1; sd.low.a1 = c.a1; }
        }
        if (sm_[P_HIGH].v != seen_high_ || eq_highf_.v != seen_highf_) {
            seen_high_ = sm_[P_HIGH].v;
            seen_highf_ = eq_highf_.v;
            OnePole c;
            c.high_shelf(seen_highf_, std::pow(10.0, seen_high_ / 20.0), fs4_);
            for (auto &sd : side_) { sd.high.b0 = c.b0; sd.high.b1 = c.b1; sd.high.a1 = c.a1; }
        }
        const bool eq_low_on = sm_[P_LOW].v != 0.f, eq_high_on = sm_[P_HIGH].v != 0.f;
        if (!eq_low_on) for (auto &sd : side_) sd.low.clear();
        if (!eq_high_on) for (auto &sd : side_) sd.high.clear();

        if (sm_[P_OUTPUT].v != seen_out_) {
            seen_out_ = sm_[P_OUTPUT].v;
            out_gain_ = db_to_gain(seen_out_);
        }
        const float mix = sm_[P_MIX].v, width = sm_[P_WIDTH].v;
        const float wcur = fading ? fade_ : 1.f, wprev = 1.f - wcur;
        const int nsides = stereo ? 2 : 1;

        const float inv_emph = float(1.0 / emph_scale_);
        const double drive_emph = double(drive_g_) * emph_scale_;

        // Upsample.
        float os[2][kOS];
        const float in[2] = {xl, xr};
        for (int c = 0; c < nsides; ++c) {
            float a0, a1;
            side_[c].A.interpolate(tapsA_, in[c], a0, a1);
            if constexpr (kOS == 4) {
                side_[c].B.interpolate(tapsB_, a0, os[c][0], os[c][1]);
                side_[c].B.interpolate(tapsB_, a1, os[c][2], os[c][3]);
            } else {
                os[c][0] = a0;
                os[c][1] = a1;
            }
        }
        float wet[2][kOS], dry[2][kOS];
        for (int k = 0; k < kOS; ++k) {
            for (int c = 0; c < nsides; ++c) {
                Side &sd = side_[c];
                const float x = os[c][k];
                dry[c][k] = .5f * (x + sd.dry_prev); // matches the ADAA half-sample delay
                sd.dry_prev = x;
                const float xd = float(x * drive_emph);
                const double u = emph_on_ ? sd.emph.run(xd) : xd;
                double y = 0;
                {
                    Slot &sl = slot_[cur_];
                    y = wcur * sl.ag * run_circuit(sl.id, sl.setup, sl.state[c], u, inv_drive_, sqrt_inv_drive_);
                }
                if (fading) {
                    Slot &sl = slot_[cur_ ^ 1];
                    y += wprev * sl.ag * run_circuit(sl.id, sl.setup, sl.state[c], u, inv_drive_, sqrt_inv_drive_);
                }
                float v = emph_on_ ? sd.deemph.run(float(y)) * inv_emph : float(y);
                v = sd.dc.run(v); // DC blocker, 8 Hz
                sd.wet_sum += v;  // loudness probe (before the trim, the filter and the EQ)
                v *= trim_g_;
                if (filter_active_) v = sd.svf.run(v, svf_a1_, svf_a2_, svf_a3_, c0, c1, c2);
                if (eq_low_on) v = sd.low.run(v);
                if (eq_high_on) v = sd.high.run(v);
                wet[c][k] = v;
            }
            if (stereo && width != 1.f) {
                const float m = .5f * (wet[0][k] + wet[1][k]), s = .5f * (wet[0][k] - wet[1][k]) * width;
                wet[0][k] = m + s;
                wet[1][k] = m - s;
            }
        }
        // Auto-gain, part 2: slow feed-forward loudness trim. K-weighted mean squares of the input and of
        // the circuit output (a 4-sample average decimates it), 1 s time constant, linked; the trim is
        // their ratio, clamped to +-12 dB, held while the input is quieter than -70 dBFS.
        {
            float pin = 0.f, pwet = 0.f;
            for (int c = 0; c < nsides; ++c) {
                Side &sd = side_[c];
                const float ki = sd.kin.run(in[c]);
                const float kw = sd.kwet.run(sd.wet_sum * (1.f / kOS));
                sd.wet_sum = 0.f;
                pin += ki * ki;
                pwet += kw * kw;
            }
            if (nsides == 2) { pin *= .5f; pwet *= .5f; } // per-side mean: mono and stereo see one scale
            ms_in_ = flush(ms_in_ + ms_a_ * (pin - ms_in_));
            ms_wet_ = flush(ms_wet_ + ms_a_ * (pwet - ms_wet_));
            if (++trim_phase_ >= 8) {
                trim_phase_ = 0;
                if (ms_in_ > 1e-7f && ms_wet_ > 1e-12f)
                    trim_target_db_ = std::min(12.f, std::max(-12.f, 10.f * std::log10(ms_in_ / ms_wet_)));
                trim_db_ += (trim_target_db_ - trim_db_) * trim_a_;
                trim_g_ = db_to_gain(sm_[P_AUTO_GAIN].v * trim_db_);
            }
        }
        float out[2] = {0.f, 0.f};
        for (int c = 0; c < nsides; ++c) {
            float v[kOS];
            for (int k = 0; k < kOS; ++k) v[k] = (dry[c][k] + (wet[c][k] - dry[c][k]) * mix) * out_gain_;
            float o;
            if constexpr (kOS == 4) {
                const float p0 = side_[c].B.decimate(tapsB_, v[0], v[1]);
                const float p1 = side_[c].B.decimate(tapsB_, v[2], v[kOS - 1]);
                o = side_[c].A.decimate(tapsA_, p0, p1);
            } else {
                o = side_[c].A.decimate(tapsA_, v[0], v[1]);
            }
            if (!std::isfinite(o)) o = 0.f;
            out[c] = o;
        }
        yl = out[0];
        yr = stereo ? out[1] : out[0];
    }

    // For tests and tools.
    float envelope() const { return env_; }
    int current_circuit() const { return slot_[cur_].id; }

private:
    static constexpr float kInputLimit = 1.0e3f;
    static constexpr float kCharStep = 1.f / 1024.f; // a modulated Character redesigns the circuit in these steps
    struct Side {
        StageA A;
        StageB B;
        OnePole emph, deemph, low, high, dc;
        KWeight kin, kwet;
        float wet_sum = 0.f;
        Svf svf;
        float dry_prev = 0.f;
    };
    struct Slot {
        int id = -1;
        CircuitSetup setup;
        CircuitState state[2];
        float char_seen = -1.f, ag = 1.f, ag_seen_drive = -1e9f, ag_seen_amt = -1.f;
    };
    double rate_ = 48000, fs4_ = 192000;
    float tapsA_[32]{}, tapsB_[12]{};
    Side side_[2];
    Slot slot_[2];
    Smooth sm_[P_COUNT];
    Smooth eq_lowf_, eq_highf_;
    float t_[P_COUNT]{};
    float ftype_w_[kFilterTypes]{};
    float smooth_a_ = .002f, fade_step_ = .001f, fade_ = 1.f;
    int cur_ = 0;
    bool primed_ = false, filter_active_ = false;
    float env_ = 0.f, env_att_ = .1f, env_rel_ = .01f;
    float seen_char_, seen_emph_, seen_low_, seen_high_, seen_cut_, seen_res_, seen_att_, seen_rel_, seen_lowf_, seen_highf_;
    float seen_drive_total_ = -1e9f, seen_out_ = -1e9f;
    float drive_g_ = 1.f, inv_drive_ = 1.f, out_gain_ = 1.f;
    OnePole emph_, deemph_, dc_;
    KWeight kw_;
    float ms_in_ = 0.f, ms_wet_ = 0.f, ms_a_ = 1e-5f, trim_db_ = 0.f, trim_target_db_ = 0.f, trim_g_ = 1.f, trim_a_ = .01f;
    int trim_phase_ = 0;
    double emph_scale_ = 1.0, sqrt_inv_drive_ = 1.0;
    bool was_stereo_ = true;
    bool emph_on_ = false;
    double svf_k_ = 1, svf_a1_ = 1, svf_a2_ = 0, svf_a3_ = 0;
};

} // namespace ember
