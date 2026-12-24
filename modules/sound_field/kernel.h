// SPDX-License-Identifier: GPL-3.0-only
// Sound Field kernel: clouds of grains over a surface of recordings, with a slow drift, a tone control and a small
// space. SDK-free and allocation-free: the caller owns all memory and passes recordings as plain sample views, so a
// file loader can feed it later. Original code; DESIGN.md names the ideas it builds on.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace sound_field {
constexpr uint32_t kClouds = 4, kTiles = 7, kVoices = 128;
constexpr uint32_t kChunk = 64; // control-rate step, counted across blocks, so block size doesn't change the sound
constexpr float kTileW = .30f, kTileH = .26f, kAspect = 1.5f;
constexpr double kTau = 6.283185307179586;

// A recording as plain memory. `channels` is 1 or 2 (interleaved). Reading wraps from the last frame to the first.
struct SampleView {
    const int16_t *samples = nullptr;
    uint32_t frames = 0;
    float rate = 0;
    uint32_t channels = 1;
    float gain = 1;
};
struct CloudSettings {
    float x, y, reach, size, density, pitch, spread, level;
};
struct TileSettings {
    SampleView view;
    bool live;
    float x, y;
};
struct FieldSettings {
    std::array<CloudSettings, kClouds> clouds;
    std::array<TileSettings, kTiles> tiles;
    float drift, drift_rate, scatter, reverse, tone, space, level; // level is linear gain
    bool playing = true; // false: no new grains, and the sounding ones fade; the space rings out
    bool always = false; // clouds that find no sound under them play the nearest tile, and start at full strength
};

// PCG32 in its public reference form (O'Neill 2014).
class Dice {
    uint64_t state_ = 0, inc_ = 1;

public:
    void seed(uint64_t seed, uint64_t stream) noexcept {
        state_ = 0;
        inc_ = (stream << 1) | 1;
        next();
        state_ += seed;
        next();
    }
    uint32_t next() noexcept {
        const uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_;
        const uint32_t x = uint32_t(((old >> 18) ^ old) >> 27), r = uint32_t(old >> 59);
        return (x >> r) | (x << ((32 - r) & 31));
    }
    float uni() noexcept { return float(next() >> 8) * (1.f / 16777216.f); }
    float bi() noexcept { return uni() * 2.f - 1.f; }
};

// Rises smoothly from 0 at a tile's edge to 1 once `edge` of its extent is passed. u in 0..1.
inline float edge_gain(float u, float edge) noexcept {
    const float d = std::min(u, 1.f - u) / edge;
    if (d <= 0.f) return 0.f;
    if (d >= 1.f) return 1.f;
    return d * d * (3.f - 2.f * d);
}

// Where a point falls across a tile (0..1 = the recording's start to end), and how loud the tile is there.
inline float tile_place(const TileSettings &t, float x) noexcept { return (x - t.x) / kTileW + .5f; }
inline float tile_gain(const TileSettings &t, float x, float y) noexcept {
    return edge_gain(tile_place(t, x), .08f) * edge_gain((y - t.y) / kTileH + .5f, .3f);
}

// Folds v back and forth into lo..hi, so that points beyond an edge spread over the inside instead of piling up on it.
inline float fold(float v, float lo, float hi) noexcept {
    const float span = hi - lo, t = std::fmod(std::abs(v - lo), 2.f * span);
    return lo + (t <= span ? t : 2.f * span - t);
}

// Fixed-length stereo tape for the live input. The record head keeps its place between takes.
class LiveTape {
    int16_t *data_ = nullptr;
    uint32_t frames_ = 0, head_ = 0, held_ = 0, clean_ = 0; // clean_: frames already wiped since a reset
    uint32_t quiet_ = UINT32_MAX;                           // frames recorded since the last audible one
    float rate_ = 0, fade_ = 0, step_ = 0;
    bool filled_ = false;
    static int16_t to16(float v) noexcept { return int16_t(std::lrintf(std::clamp(v, -1.f, 1.f) * 32767.f)); }

public:
    static constexpr double kSeconds = 12.0;
    static uint32_t frames_for(double rate) noexcept { return uint32_t(rate * kSeconds); }
    void attach(int16_t *stereo, uint32_t frames, double rate) noexcept {
        data_ = stereo;
        frames_ = frames;
        rate_ = float(rate);
        step_ = float(1.0 / (0.005 * rate));
        clean_ = frames;
    }
    void reset() noexcept {
        if (filled_) clean_ = 0;
        head_ = held_ = 0;
        fade_ = 0;
        filled_ = false;
        quiet_ = UINT32_MAX;
    }
    // Once per chunk, before that chunk's writes: notes where the head is, and after a reset wipes the old sound a piece
    // at a time (a reset can come from the render thread). The wipe runs 32 times faster than the head, so it never
    // touches new sound, and the tape reads as empty until it is done.
    void hold() noexcept {
        held_ = head_;
        if (clean_ >= frames_) return;
        const uint32_t n = std::min(kChunk * 32, frames_ - clean_);
        std::memset(data_ + size_t(clean_) * 2, 0, size_t(n) * 2 * sizeof(int16_t));
        clean_ += n;
    }
    // Takes fade in and out over 5 ms, blending with what is already on the tape.
    void write(float l, float r, bool recording) noexcept {
        if (!data_) return;
        fade_ = recording ? std::min(1.f, fade_ + step_) : std::max(0.f, fade_ - step_);
        if (fade_ <= 0.f) return;
        int16_t *p = data_ + size_t(head_) * 2;
        p[0] = to16(float(p[0]) * (1.f / 32767.f) * (1.f - fade_) + std::clamp(l, -1.f, 1.f) * fade_);
        p[1] = to16(float(p[1]) * (1.f / 32767.f) * (1.f - fade_) + std::clamp(r, -1.f, 1.f) * fade_);
        if (std::max(std::abs(l), std::abs(r)) > .001f) quiet_ = 0;
        else if (quiet_ != UINT32_MAX) ++quiet_;
        if (++head_ == frames_) head_ = 0;
        filled_ = true;
    }
    bool filled() const noexcept { return filled_ && clean_ >= frames_; }
    // Something louder than -60 dB is still on the tape.
    bool audible() const noexcept { return filled() && quiet_ < frames_; }
    bool recording() const noexcept { return fade_ > 0.f; }
    uint32_t head() const noexcept { return head_; }
    float head_position() const noexcept { return frames_ ? float(head_) / float(frames_) : 0.f; }
    SampleView view() const noexcept { return filled() ? SampleView{data_, frames_, rate_, 2} : SampleView{}; }
    // Moves a grain's start (and shortens the grain if it must) so that it never crosses the record head, whether
    // or not the head is moving. `step` is signed tape frames per output frame. The head may already be up to one
    // chunk past the place hold() noted, hence the guard.
    void keep_clear(double &start, double step, uint32_t &length) const noexcept {
        const double n = frames_, guard = 2.0 * kChunk + 8.0 + std::abs(step) * 2.0;
        const double low = std::min(0.0, step - 1.0), high = std::max(0.0, step);
        const double longest = (n - 2 * guard) / std::max(high - low, 1e-9);
        if (double(length) > longest) length = uint32_t(std::max(1.0, longest));
        double ahead = std::fmod(start - held_, n);
        if (ahead < 0) ahead += n;
        const double first = guard - low * length, last = std::max(first, n - guard - high * length);
        start = std::fmod(held_ + std::clamp(ahead, first, last), n);
    }
};

// Two-pole state-variable filter (trapezoidal), Butterworth.
class TwoPole {
    float a1_ = 1, a2_ = 0, a3_ = 0, s1_ = 0, s2_ = 0;
    static constexpr float kDamp = 1.41421356f;

public:
    struct Out {
        float low, high;
    };
    void reset() noexcept { s1_ = s2_ = 0; }
    void tune(float hz, float rate) noexcept {
        const float g = std::tan(3.14159265f * std::clamp(hz / rate, 1e-5f, .45f));
        a1_ = 1.f / (1.f + g * (g + kDamp));
        a2_ = g * a1_;
        a3_ = g * a2_;
    }
    Out step(float in) noexcept {
        in += 1e-18f; // keeps the states out of the denormal range in silence
        const float v3 = in - s2_, v1 = a1_ * s1_ + a2_ * v3, v2 = s2_ + a2_ * s1_ + a3_ * v3;
        s1_ = 2.f * v1 - s1_;
        s2_ = 2.f * v2 - s2_;
        return {v2, in - kDamp * v1 - v2};
    }
};

// The built-in space: short diffusion into eight modulated, damped delay lines with a Householder mix.
class Space {
    static constexpr uint32_t kLines = 8, kDiff = 4;
    static constexpr std::array<double, kLines> kLineMs{41.3, 47.9, 53.1, 61.7, 68.9, 77.3, 86.1, 97.7};
    static constexpr std::array<double, kDiff> kDiffMs{5.3, 8.7, 13.1, 19.9};
    struct Line {
        float *data = nullptr;
        uint32_t size = 0, at = 0;
        float damp = 0, gain = 0, delay = 0;
    };
    std::array<Line, kLines> lines_{};
    std::array<std::array<Line, kDiff>, 2> diff_{};
    std::array<float, kLines> offset_{}, offset_step_{};
    float rate_ = 48000, damp_ = .5f, depth_ = 0, low_l_ = 0, low_r_ = 0, low_c_ = 0;
    double phase_ = 0;
    static uint32_t count(double ms, double rate) noexcept { return uint32_t(ms * .001 * rate) + 1; }
    static uint32_t line_size(uint32_t i, double rate) noexcept { return count(kLineMs[i] + 2.0, rate) + 4; }
    static float allpass(Line &d, float in) noexcept {
        float &cell = d.data[d.at];
        const float out = cell - .6f * in;
        cell = in + .6f * out;
        if (++d.at == d.size) d.at = 0;
        return out;
    }

public:
    static size_t floats(double rate) noexcept {
        size_t n = 0;
        for (uint32_t i = 0; i < kLines; ++i) n += line_size(i, rate);
        for (double ms : kDiffMs) n += count(ms, rate) + count(ms * 1.07, rate);
        return n;
    }
    void attach(float *memory, double rate) noexcept {
        rate_ = float(rate);
        depth_ = float(.0008 * rate);
        for (uint32_t i = 0; i < kLines; ++i) {
            lines_[i].data = memory;
            lines_[i].size = line_size(i, rate);
            lines_[i].delay = float(kLineMs[i] * .001 * rate);
            memory += lines_[i].size;
        }
        for (uint32_t c = 0; c < 2; ++c)
            for (uint32_t i = 0; i < kDiff; ++i) {
                diff_[c][i].data = memory;
                diff_[c][i].size = count(kDiffMs[i] * (c ? 1.07 : 1.0), rate);
                memory += diff_[c][i].size;
            }
        damp_ = 1.f - std::exp(float(-kTau * 4200.0 / rate));
        low_c_ = 1.f - std::exp(float(-kTau * 120.0 / rate));
    }
    void reset() noexcept {
        const auto clear = [](Line &l) {
            if (l.data) std::fill_n(l.data, l.size, 0.f);
            l.at = 0;
            l.damp = 0;
        };
        for (auto &l : lines_) clear(l);
        for (auto &c : diff_)
            for (auto &l : c) clear(l);
        phase_ = 0;
        low_l_ = low_r_ = 0;
        offset_.fill(0);
        offset_step_.fill(0);
    }
    // Once per chunk: the decay follows the amount (2.5 s to 9 s), and the lines drift by up to 0.8 ms.
    void control(float amount) noexcept {
        const double decay = 2.5 + 6.5 * amount;
        phase_ += double(kChunk) / rate_;
        if (phase_ >= 1000.0) phase_ -= 1000.0; // every rate below is a multiple of 0.001 Hz, so this is seamless
        for (uint32_t i = 0; i < kLines; ++i) {
            lines_[i].gain = float(std::pow(10.0, -3.0 * kLineMs[i] * .001 / decay));
            const float target = depth_ * float(std::sin(kTau * ((.11 + .037 * i) * phase_ + i * .125)));
            offset_step_[i] = (target - offset_[i]) / float(kChunk);
        }
    }
    void step(float l, float r, float &out_l, float &out_r) noexcept {
        low_l_ += low_c_ * (l - low_l_) + 1e-20f; // keeps rumble out of the tail
        low_r_ += low_c_ * (r - low_r_) + 1e-20f;
        l -= low_l_;
        r -= low_r_;
        for (uint32_t i = 0; i < kDiff; ++i) {
            l = allpass(diff_[0][i], l);
            r = allpass(diff_[1][i], r);
        }
        std::array<float, kLines> v;
        float sum = 0;
        for (uint32_t i = 0; i < kLines; ++i) {
            auto &d = lines_[i];
            offset_[i] += offset_step_[i];
            const float back = d.delay + offset_[i];
            const uint32_t whole = uint32_t(back);
            const float frac = back - float(whole);
            const uint32_t a = d.at >= whole ? d.at - whole : d.at + d.size - whole;
            const uint32_t b = a ? a - 1 : d.size - 1;
            const float y = d.data[a] + frac * (d.data[b] - d.data[a]);
            d.damp += damp_ * (y - d.damp) + 1e-20f;
            v[i] = d.damp * d.gain;
            sum += v[i];
        }
        sum *= 2.f / kLines;
        out_l = out_r = 0;
        for (uint32_t i = 0; i < kLines; ++i) {
            auto &d = lines_[i];
            (i & 1 ? out_r : out_l) += (i & 2 ? -v[i] : v[i]);
            d.data[d.at] = (i & 1 ? r : l) * .5f + v[i] - sum;
            if (++d.at == d.size) d.at = 0;
        }
    }
};

// The newest grain of a cloud, for the Studio pane.
struct GrainMark {
    float x = 0, y = 0;
    uint32_t count = 0;
};

class Field {
    struct Voice {
        SampleView view;
        double at = 0, step = 0;
        uint32_t age = 0, length = 0, cloud = 0;
        float left = 0, right = 0;
        bool on = false;
    };
    struct Cloud {
        double wait = 0; // output frames until the next grain
        float level = 0, ramp_from = 0, ramp_step = 0, x = .5f, y = .5f;
        std::array<double, 6> drift{};
        bool active = false;
        GrainMark mark;
    };
    static constexpr uint32_t kTable = 1024;
    std::array<float, kTable + 2> hann_{};
    std::array<Voice, kVoices> voices_{};
    std::array<Cloud, kClouds> clouds_{};
    std::array<TwoPole, 2> low_{}, high_{};
    std::array<std::array<float, kChunk>, kClouds> bus_l_{}, bus_r_{};
    Space space_;
    Dice dice_;
    uint64_t seed_ = 1;
    double rate_ = 48000;
    uint32_t chunk_at_ = 0;
    float tone_ = 0, wet_ = 0, wet_step_ = 0, gain_ = 1, gain_step_ = 0, smooth_ = .1f;
    bool primed_ = false;

    // Four-point cubic (Catmull-Rom) between q and r.
    static float cubic(float f, float p, float q, float r, float t) noexcept {
        return q + .5f * f * (r - p + f * (2.f * p - 5.f * q + 4.f * r - t + f * (3.f * (q - r) + t - p)));
    }
    static double every(const CloudSettings &c, double rate) noexcept {
        return std::max(1.0, double(c.size) * rate / c.density);
    }

    void read_grain(Voice &v, uint32_t from, uint32_t frames, float *left, float *right) noexcept {
        const int16_t *s = v.view.samples;
        const uint32_t n = v.view.frames, count = std::min(frames - from, v.length - v.age);
        const bool stereo = v.view.channels == 2;
        const float scale = float(kTable) / float(v.length);
        double at = v.at;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t k = std::min(uint32_t(at), n - 1);
            const float f = float(at - double(k));
            const uint32_t a = k ? k - 1 : n - 1, c = k + 1 < n ? k + 1 : 0, d = c + 1 < n ? c + 1 : 0;
            const float w = float(v.age + i) * scale;
            const uint32_t wi = std::min(uint32_t(w), kTable);
            const float window = hann_[wi] + (w - float(wi)) * (hann_[wi + 1] - hann_[wi]);
            if (stereo) {
                left[from + i] += cubic(f, s[a * 2], s[k * 2], s[c * 2], s[d * 2]) * window * v.left;
                right[from + i] += cubic(f, s[a * 2 + 1], s[k * 2 + 1], s[c * 2 + 1], s[d * 2 + 1]) * window * v.right;
            } else {
                const float y = cubic(f, s[a], s[k], s[c], s[d]) * window;
                left[from + i] += y * v.left;
                right[from + i] += y * v.right;
            }
            at += v.step;
            if (at >= n) at -= n;
            else if (at < 0) at += n;
        }
        v.at = at;
        v.age += count;
        if (v.age >= v.length) v.on = false;
    }

    // Moves a point that found no sound onto the tile nearest to its cloud, well inside its faded edges. The cloud's own
    // scatter is kept, folded into that tile. Without any sound on the field the point stays where it is.
    static void seek(const FieldSettings &s, const Cloud &cloud, float &px, float &py) noexcept {
        constexpr float kInX = kTileW * .44f, kInY = kTileH * .3f;
        float nearest = 1e9f, x = px, y = py;
        for (const auto &t : s.tiles) {
            if (!t.view.samples || t.view.frames < 64) continue;
            const float qx = std::clamp(cloud.x, t.x - kInX, t.x + kInX), qy = std::clamp(cloud.y, t.y - kInY, t.y + kInY);
            const float away = std::hypot(qx - cloud.x, (qy - cloud.y) / kAspect);
            if (away >= nearest) continue;
            nearest = away;
            x = fold(qx + px - cloud.x, t.x - kInX, t.x + kInX);
            y = fold(qy + py - cloud.y, t.y - kInY, t.y + kInY);
        }
        px = x;
        py = y;
    }

    // Starts a cloud as if it had been playing all along, so a long grain's slow rise isn't heard as a late start.
    // The cloud's level rises from 0 at this moment, which hides the grains' sudden entry.
    void start_bed(const FieldSettings &s, const LiveTape &tape, uint32_t index, uint32_t frames) noexcept {
        const double gap = every(s.clouds[index], rate_), length = double(s.clouds[index].size) * rate_;
        start_grain(s, tape, index, 0, frames, std::min(gap, length) * .5);
        for (double age = gap * 1.5; age < length; age += gap) start_grain(s, tape, index, 0, frames, age);
        clouds_[index].wait = gap * .5;
    }

    void start_grain(const FieldSettings &s, const LiveTape &tape, uint32_t index, uint32_t offset, uint32_t frames,
                     double age = 0) noexcept {
        const auto &c = s.clouds[index];
        auto &cloud = clouds_[index];
        // A cloud that only partly covers a tile looks for sound under it: the best of a few points, so that grains
        // which land beside the tiles don't tear holes in the texture.
        float px = 0, py = 0, best = -1.f;
        for (int tries = 0; tries < 5 && best < .5f; ++tries) {
            const float radius = c.reach * std::sqrt(dice_.uni()), angle = float(kTau) * dice_.uni();
            const float x = cloud.x + radius * std::cos(angle), y = cloud.y + radius * kAspect * std::sin(angle);
            float found = 0;
            for (const auto &t : s.tiles)
                if (t.view.samples) found += tile_gain(t, x, y);
            if (found > best) {
                best = found;
                px = x;
                py = y;
            }
        }
        if (s.always && best < .35f) seek(s, cloud, px, py);
        const float stretch = 1.f + .35f * s.scatter * dice_.bi();
        const bool backwards = dice_.uni() < s.reverse;
        const float pan = std::clamp(c.spread * dice_.bi(), -1.f, 1.f);
        const double ratio = std::exp2(double(c.pitch) / 12.0) * (backwards ? -1.0 : 1.0);
        // More grains at once must not mean louder: a raised-cosine grain carries 3/8 of the power of a steady sound.
        const float even = 1.f / std::sqrt(std::max(1.f, .375f * c.density));
        bool heard = false;
        for (const auto &t : s.tiles) {
            const auto &view = t.view;
            if (!view.samples || view.frames < 64) continue;
            const float weight = tile_gain(t, px, py);
            if (weight < 1e-3f) continue;
            auto free = std::find_if(voices_.begin(), voices_.end(), [](const Voice &x) { return !x.on; });
            if (free == voices_.end()) break; // never cut a sounding grain
            Voice &g = *free;
            const double n = view.frames;
            g.step = std::clamp(ratio * view.rate / rate_, -n * .25, n * .25); // one wrap test per frame is enough
            g.length = uint32_t(std::max(8.0, double(c.size) * stretch * rate_));
            // The grain is loudest at its middle, so the middle is what lands on the chosen point.
            g.at = std::fmod(tile_place(t, px) * n - g.step * .5 * g.length, n);
            if (g.at < 0) g.at += n;
            if (t.live) tape.keep_clear(g.at, g.step, g.length);
            if (age > 0) { // already under way: move it on to where it would be by now
                if (age >= g.length) continue;
                g.at = std::fmod(g.at + g.step * age, n);
                if (g.at < 0) g.at += n;
            }
            if (!(g.at >= 0 && g.at < n)) g.at = 0;
            g.view = view;
            g.age = uint32_t(age);
            g.cloud = index;
            g.on = true;
            const float turn = (pan + 1.f) * .78539816f;
            const float gain = weight * even * view.gain * (1.f / 32768.f) * (view.channels == 2 ? 1.41421356f : 1.f);
            g.left = std::cos(turn) * gain;
            g.right = std::sin(turn) * gain;
            heard = true;
            read_grain(g, offset, frames, bus_l_[index].data(), bus_r_[index].data());
        }
        if (heard) cloud.mark = {std::clamp(px, 0.f, 1.f), std::clamp(py, 0.f, 1.f), cloud.mark.count + 1};
    }

    void control(const FieldSettings &s) noexcept {
        // Each cloud wanders on its own slow figure: three sines per axis whose rates never line up.
        static constexpr std::array<double, 6> speed{1.0, .618, 1.732, .871, .523, 1.414};
        static constexpr std::array<float, 3> share{.55f, .30f, .15f};
        const auto glide = [this](float from, float to) {
            const float next = from + smooth_ * (to - from);
            return !primed_ || std::abs(next - to) < 1e-5f ? to : next;
        };
        for (uint32_t k = 0; k < kClouds; ++k) {
            auto &c = clouds_[k];
            const auto &p = s.clouds[k];
            float dx = 0, dy = 0;
            for (uint32_t i = 0; i < 6; ++i) {
                c.drift[i] += double(kChunk) * s.drift_rate * speed[i] * (1.0 + .13 * k) / rate_;
                c.drift[i] -= std::floor(c.drift[i]);
                (i < 3 ? dx : dy) += share[i % 3] * float(std::sin(kTau * c.drift[i]));
            }
            c.x = std::clamp(p.x + .22f * s.drift * dx, 0.f, 1.f);
            c.y = std::clamp(p.y + .22f * s.drift * dy, 0.f, 1.f);
            const float target = s.playing ? p.level * p.level : 0.f;
            const float next = !primed_ && s.always ? smooth_ * target : glide(c.level, target);
            c.ramp_from = primed_ ? c.level : s.always ? 0.f : target;
            c.ramp_step = (next - c.ramp_from) / float(kChunk);
            c.level = next;
            c.wait = std::min(c.wait, every(p, rate_) * 1.9); // a shortened grain doesn't wait out the old long gap
        }
        tone_ = glide(tone_, s.tone);
        const float low = 18000.f * std::pow(400.f / 18000.f, std::max(0.f, -tone_));
        const float high = 40.f * std::pow(2000.f / 40.f, std::max(0.f, tone_));
        for (uint32_t c = 0; c < 2; ++c) {
            low_[c].tune(low, float(rate_));
            high_[c].tune(high, float(rate_));
        }
        if (!primed_) {
            wet_ = s.space;
            gain_ = s.level;
        }
        wet_step_ = (glide(wet_, s.space) - wet_) / float(kChunk);
        gain_step_ = (glide(gain_, s.level) - gain_) / float(kChunk);
        space_.control(wet_); // the glided amount, so the decay moves smoothly too
        primed_ = true;
    }
    // Straight up to 0.7, then bends so that the output never passes 1.
    static float ceiling(float x) noexcept {
        const float a = std::abs(x);
        return a <= .7f ? x : std::copysign(.7f + .3f * std::tanh((a - .7f) * (1.f / .3f)), x);
    }

public:
    static size_t space_floats(double rate) noexcept { return Space::floats(rate); }
    void prepare(float *space_memory, double rate, uint64_t seed) noexcept {
        rate_ = rate;
        seed_ = seed;
        smooth_ = 1.f - std::exp(float(-double(kChunk) / (.030 * rate)));
        for (uint32_t i = 0; i < hann_.size(); ++i)
            hann_[i] = float(.5 - .5 * std::cos(kTau * std::min(i, kTable) / double(kTable)));
        space_.attach(space_memory, rate);
    }
    void reset() noexcept {
        dice_.seed(seed_, 54);
        for (auto &v : voices_) v.on = false;
        for (auto &c : clouds_) {
            c = Cloud{};
            for (auto &p : c.drift) p = dice_.uni();
        }
        for (uint32_t c = 0; c < 2; ++c) {
            low_[c].reset();
            high_[c].reset();
        }
        space_.reset();
        chunk_at_ = 0;
        primed_ = false;
    }
    // Frames until the settings are read again: kChunk means now. A render call may ask for fewer, never more.
    uint32_t until_control() const noexcept { return kChunk - chunk_at_; }

    void render(const FieldSettings &s, const LiveTape &tape, uint32_t frames, float *left, float *right) noexcept {
        if (chunk_at_ == 0) control(s);
        for (uint32_t k = 0; k < kClouds; ++k) {
            std::fill_n(bus_l_[k].data(), frames, 0.f);
            std::fill_n(bus_r_[k].data(), frames, 0.f);
        }
        for (auto &v : voices_)
            if (v.on) read_grain(v, 0, frames, bus_l_[v.cloud].data(), bus_r_[v.cloud].data());
        for (uint32_t k = 0; k < kClouds; ++k) {
            auto &c = clouds_[k];
            const bool active = s.playing && s.clouds[k].level > 0.f, begins = active && !c.active;
            c.active = active;
            if (!active) {
                // Ready to speak soon after it returns, but switching it on and off can't pile up grains.
                c.wait = std::max(0.0, c.wait - double(frames));
                continue;
            }
            if (begins && s.always &&
                std::none_of(voices_.begin(), voices_.end(), [k](const Voice &v) { return v.on && v.cloud == k; }))
                start_bed(s, tape, k, frames);
            while (c.wait < double(frames)) {
                start_grain(s, tape, k, uint32_t(std::max(0.0, c.wait)), frames);
                // Even spacing first; scatter only loosens it.
                c.wait += std::max(1.0, every(s.clouds[k], rate_) * (1.0 + .9 * s.scatter * dice_.bi()));
            }
            c.wait -= frames;
        }
        for (uint32_t i = 0; i < frames; ++i) {
            float l = 0, r = 0;
            for (uint32_t k = 0; k < kClouds; ++k) {
                const float g = clouds_[k].ramp_from + clouds_[k].ramp_step * float(chunk_at_ + i + 1);
                l += bus_l_[k][i] * g;
                r += bus_r_[k][i] * g;
            }
            l = high_[0].step(low_[0].step(l).low).high;
            r = high_[1].step(low_[1].step(r).low).high;
            wet_ += wet_step_;
            gain_ += gain_step_;
            float wl = 0, wr = 0;
            space_.step(l, r, wl, wr);
            const float dry = 1.f - .45f * wet_;
            left[i] = ceiling((l * dry + wl * wet_) * gain_);
            right[i] = ceiling((r * dry + wr * wet_) * gain_);
        }
        chunk_at_ += frames;
        if (chunk_at_ >= kChunk) chunk_at_ = 0;
    }
    const GrainMark &mark(uint32_t cloud) const noexcept { return clouds_[cloud].mark; }
    float cloud_x(uint32_t cloud) const noexcept { return clouds_[cloud].x; }
    float cloud_y(uint32_t cloud) const noexcept { return clouds_[cloud].y; }
};
} // namespace sound_field
