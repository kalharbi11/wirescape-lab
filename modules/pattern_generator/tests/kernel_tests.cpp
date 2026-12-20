// SPDX-License-Identifier: GPL-3.0-only
// Pattern Generator kernel tests: dsp/ only, no SDK. Style tables are well formed; every style, variant and setting
// gives a valid Sequencer pattern; the same seed gives the same pattern; curated anchors land where the research says;
// density, mutate, fills, evolve and reset behave; the Sequencer kernel plays what was built.
#include "../dsp/generator.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "pattern generator kernel test line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

using namespace pgk;
namespace {

struct Built {
    std::unique_ptr<seqk::Pattern> p = std::make_unique<seqk::Pattern>();
    uint8_t swing[kLanes]{};
};
Built build(const Generator &g, const Settings &s) {
    Built b;
    g.build(s, *b.p, b.swing);
    return b;
}
uint32_t style_index(const char *id) {
    for (uint32_t i = 0; i < kStyleCount; ++i) if (!std::strcmp(kStyles[i].id, id)) return i;
    CHECK(!"unknown style");
    return 0;
}
std::vector<uint32_t> hits(const seqk::Pattern &p, uint32_t lane, bool only_sure = true) {
    std::vector<uint32_t> v;
    const auto &t = p.tracks[lane];
    for (uint32_t i = 0; i < t.length; ++i) {
        const auto &s = t.steps[i];
        if (s.kind == seqk::kNote && (!only_sure || (s.chance == 100 && s.condition == seqk::kAlways))) v.push_back(i);
    }
    return v;
}
bool same(const seqk::Pattern &a, const seqk::Pattern &b) { return std::memcmp(&a, &b, sizeof(a)) == 0; }

void valid(const seqk::Pattern &p, const uint8_t (&swing)[kLanes]) {
    CHECK(p.format == seqk::kFormat);
    for (uint32_t t = 0; t < seqk::kTracks; ++t) {
        const auto &tr = p.tracks[t];
        CHECK(tr.length >= 1 && tr.length <= 64 && tr.count == 64 && tr.speed < seqk::kSpeedCount);
        CHECK(swing[t] >= 50 && swing[t] <= 75);
        bool any = false;
        for (uint32_t i = 0; i < 64; ++i) {
            const auto &s = tr.steps[i];
            CHECK(s.kind <= seqk::kTie && s.condition <= seqk::kNotFirst);
            CHECK(s.key_count >= 1 && s.key_count <= 5 && s.gate >= 1 && s.gate <= 100 && s.chance <= 100);
            CHECK(s.cond_a >= 1 && s.cond_a <= s.cond_b && s.cond_b <= 8);
            CHECK(std::isfinite(s.velocity) && s.velocity >= 0 && s.velocity <= 1);
            for (auto k : s.keys) CHECK(k >= 0 && k <= 127);
            if (i >= tr.length) CHECK(s.kind == seqk::kRest);
            if (s.kind == seqk::kTie) CHECK(i > 0 || tr.length > 1);
            any |= s.kind == seqk::kNote;
        }
        (void)any;
    }
}

void tables_are_well_formed() {
    CHECK(kStyleCount == 30 && !std::strcmp(kStyles[kEuclid].id, "euclid"));
    for (uint32_t i = 0; i < kStyleCount; ++i) {
        const Style &st = kStyles[i];
        CHECK(st.id && st.name && st.group && st.variants >= 1 && st.variants <= 3);
        CHECK((st.speed == k16 && st.bar_steps == 16) || (st.speed == k8T && st.bar_steps == 12));
        CHECK(st.bars >= 1 && st.bars <= 4 && st.scale > kScaleStyle && st.scale < kScaleCount);
        for (auto w : st.swing) CHECK(w >= 50 && w <= 75);
        for (uint32_t j = 0; j < i; ++j) CHECK(std::strcmp(kStyles[j].id, st.id) != 0);
        for (uint32_t k = 0; k < st.variants; ++k) {
            const Variant &v = st.v[k];
            CHECK(v.label);
            for (const char *lane : {v.low, v.mid, v.top, v.stabs}) {
                if (!lane) continue;
                const uint32_t n = slen(lane);
                CHECK(n >= 1 && n <= 32);
                for (uint32_t c = 0; c < n; ++c) CHECK(lane[c] == '.' || weight_of(lane[c]));
            }
            if (i != kEuclid && k == 0) CHECK(v.low && v.mid && v.top && v.bass.rhythm);
            if (v.bass.rhythm) {
                const uint32_t n = slen(v.bass.rhythm);
                CHECK(n >= 1 && n <= 32);
                for (uint32_t c = 0; c < n; ++c) CHECK(v.bass.rhythm[c] == '.' || v.bass.rhythm[c] == '-' || weight_of(v.bass.rhythm[c]));
                if (v.bass.notes) CHECK(slen(v.bass.notes) == n);
                CHECK(v.bass.gate >= 1 && v.bass.gate <= 100);
            }
            for (const char *c = v.bass.palette; c && *c; ++c) CHECK(*c >= '0' && *c <= '9');
            for (const char *c = v.prog; c && *c; ++c) CHECK(*c >= '1' && *c <= '7');
        }
    }
}

void every_style_and_setting_is_valid() {
    Generator g;
    g.reset(7);
    uint32_t built = 0;
    for (uint32_t st = 0; st < kStyleCount; ++st)
        for (uint32_t v = 1; v <= 3; ++v)
            for (uint32_t lane4 = 0; lane4 < 2; ++lane4)
                for (uint32_t len = 0; len < 4; ++len)
                    for (float d : {0.f, .5f, 1.f})
                        for (float m : {0.f, 1.f}) {
                            Settings s;
                            s.style = st; s.variant = v; s.lane4 = lane4; s.length = len; s.density = d; s.mutate = m;
                            s.fills = m; s.shuffle = 2 * m; s.key = st % 12; s.scale = st % kScaleCount;
                            s.octave = 1 + st % 4;
                            auto b = build(g, s);
                            valid(*b.p, b.swing);
                            ++built;
                        }
    CHECK(built == kStyleCount * 3 * 2 * 4 * 3 * 2);
    // Garbage settings are clamped, never invalid.
    Settings bad;
    bad.style = 999; bad.variant = 0; bad.density = NAN; bad.mutate = -3; bad.evolve = INFINITY; bad.fills = 7;
    bad.shuffle = -1; bad.key = 99; bad.scale = 77; bad.octave = 0; bad.lane4 = 9; bad.length = 12;
    auto b = build(g, bad);
    valid(*b.p, b.swing);
}

void same_seed_same_pattern() {
    Generator a, b, c;
    a.reset(42); b.reset(42); c.reset(43);
    Settings s;
    s.style = style_index("afro_house"); s.mutate = .6f; s.density = .7f;
    CHECK(same(*build(a, s).p, *build(b, s).p));
    CHECK(!same(*build(a, s).p, *build(c, s).p));
    // Evolve is deterministic too.
    a.evolve(.5f); b.evolve(.5f);
    CHECK(a.generation() == 1 && same(*build(a, s).p, *build(b, s).p));
}

void curated_anchors() {
    Generator g;
    g.reset(1);
    Settings s;  // density 50, mutate 0: the curated groove
    s.fills = 0;
    auto house = build(g, s);
    CHECK((hits(*house.p, 0) == std::vector<uint32_t>{0, 4, 8, 12}));          // four on the floor
    CHECK((hits(*house.p, 1) == std::vector<uint32_t>{4, 12}));                // clap on 2 and 4
    CHECK(house.p->tracks[0].steps[0].keys[0] == 36 + 9);                      // kick on the key's root (A)
    CHECK(house.p->tracks[2].steps[2].keys[0] == 60 + kAltOffset);             // offbeat open hat
    CHECK(house.swing[0] == 50 && house.swing[2] == 56);                       // kick straight, hats shuffle
    s.style = style_index("dembow");
    CHECK((hits(*build(g, s).p, 1) == std::vector<uint32_t>{3, 6, 11, 14}));   // the dembow snare
    s.style = style_index("baile_funk");
    CHECK((hits(*build(g, s).p, 0) == std::vector<uint32_t>{0, 3, 6, 8, 11, 14}));  // tamborzão 3-3-2-3-3-2
    s.style = style_index("uk_garage");
    CHECK((hits(*build(g, s).p, 0) == std::vector<uint32_t>{0, 10}));          // 2-step kick
    s.style = style_index("salsa");
    auto salsa = build(g, s);
    CHECK(salsa.p->tracks[1].length == 32);
    CHECK((hits(*salsa.p, 1) == std::vector<uint32_t>{0, 6, 12, 20, 24}));    // son clave 3-2
    s.variant = 2;
    CHECK((hits(*build(g, s).p, 1) == std::vector<uint32_t>{4, 8, 16, 22, 28}));  // 2-3
    s.variant = 3;
    CHECK((hits(*build(g, s).p, 1) == std::vector<uint32_t>{0, 6, 14, 20, 24}));  // rumba 3-2
    s.variant = 1;
    s.style = style_index("bossa");
    CHECK((hits(*build(g, s).p, 1) == std::vector<uint32_t>{0, 6, 12, 20, 26}));  // bossa clave
    s.style = style_index("maqsum");
    auto maq = build(g, s);
    CHECK((hits(*maq.p, 0) == std::vector<uint32_t>{0, 8}) && (hits(*maq.p, 1) == std::vector<uint32_t>{2, 6, 12}));
    s.style = style_index("six_eight");
    auto bell = build(g, s);
    CHECK(bell.p->tracks[1].speed == seqk::k8T && bell.p->tracks[1].length == 12);
    CHECK((hits(*bell.p, 1) == std::vector<uint32_t>{0, 2, 4, 5, 7, 9, 11}));  // the standard bell
    s.style = style_index("minimal");
    CHECK(build(g, s).p->tracks[1].length == 15);                              // a 5-step rim against 16
    // Bass: house offbeats on the root, in octave 2.
    s.style = style_index("house");
    auto hb = build(g, s);
    CHECK((hits(*hb.p, 3) == std::vector<uint32_t>{2, 6, 10, 14}) && hb.p->tracks[3].steps[2].keys[0] == 45);
    // Chords: 4 keys from the scale, around C3 + key.
    s.lane4 = 1;
    auto hc = build(g, s);
    const auto &st = hc.p->tracks[3].steps[hits(*hc.p, 3)[0]];
    CHECK(st.key_count == 4 && st.keys[0] == 48 + 9 && st.keys[1] == 48 + 9 + 3 && st.keys[2] == 48 + 9 + 7);
    // Euclid: density sets k.
    s.lane4 = 0;
    s.style = kEuclid;
    s.density = 1.f / 3.f;  // k = 2 + 2 = 4 on the low lane
    CHECK((hits(*build(g, s).p, 0) == std::vector<uint32_t>{0, 4, 8, 12}));
}

void density_mutate_fills() {
    Generator g;
    g.reset(3);
    Settings s;
    s.style = style_index("afro_house");
    s.fills = 0;
    auto count = [&](const Settings &x, uint32_t lane) { return hits(*build(g, x).p, lane, false).size(); };
    s.density = 0;
    const size_t lo = count(s, 2);
    s.density = .5f;
    const size_t mid = count(s, 2);
    s.density = 1;
    const size_t hi = count(s, 2);
    CHECK(lo < mid && mid <= hi);
    s.density = 0;
    CHECK((hits(*build(g, s).p, 0) == std::vector<uint32_t>{0, 4, 8, 12}));  // anchors survive density 0
    // Mutate below 80 % never moves an anchor (weight 9).
    s.density = .5f;
    s.mutate = .75f;
    for (uint32_t seed = 0; seed < 50; ++seed) {
        g.reset(seed);
        const auto h = hits(*build(g, s).p, 0, false);
        for (uint32_t a : {0u, 4u, 8u, 12u}) CHECK(std::find(h.begin(), h.end(), a) != h.end());
    }
    // Mutate changes something for most seeds.
    s.style = style_index("techno");
    uint32_t differs = 0;
    for (uint32_t seed = 0; seed < 20; ++seed) {
        g.reset(seed);
        Settings z = s; z.mutate = 0;
        differs += !same(*build(g, s).p, *build(g, z).p);
    }
    CHECK(differs >= 18);
    // Fills: conditional hits in the last bar only, on bar 4 of 4 for a 1-bar lane.
    g.reset(1);
    Settings f;
    f.fills = 1;
    auto b = build(g, f);
    bool any = false;
    for (uint32_t i = 0; i < 16; ++i) {
        const auto &st = b.p->tracks[1].steps[i];
        if (st.condition == seqk::kAOfB) { CHECK(i >= 12 && st.cond_a == 4 && st.cond_b == 4); any = true; }
    }
    CHECK(any);
    f.length = 2;  // 2 bars: the fill is on bar 2, every other loop
    b = build(g, f);
    for (uint32_t i = 0; i < 32; ++i) {
        const auto &st = b.p->tracks[1].steps[i];
        if (st.condition == seqk::kAOfB) CHECK(i >= 28 && st.cond_a == 2 && st.cond_b == 2);
    }
}

void evolve_and_reset() {
    Generator g;
    g.reset(5);
    Settings s;
    s.style = style_index("tech_house");
    s.evolve = 0;
    const auto base = build(g, s);
    g.evolve(0);
    CHECK(same(*build(g, s).p, *base.p));  // Evolve 0: locked
    s.evolve = .6f;                          // mutate floor .21: audible
    const auto e0 = build(g, s);
    uint32_t changes = 0;
    for (int k = 0; k < 8; ++k) {
        const auto before = build(g, s);
        g.evolve(s.evolve);
        changes += !same(*build(g, s).p, *before.p);
    }
    CHECK(changes >= 6 && g.generation() == 9);
    g.reset(5);
    CHECK(g.generation() == 0 && same(*build(g, s).p, *e0.p));  // reset = back to generation 0
    // Restore.
    Generator h;
    uint32_t d[kLanes][kMaxSteps];
    std::memcpy(d, g.dice(), sizeof(d));
    g.evolve(1);
    std::memcpy(d, g.dice(), sizeof(d));
    CHECK(h.restore(g.seed(), g.generation(), d) && same(*build(h, s).p, *build(g, s).p));
    CHECK(!h.restore(kMaxSeed + 1, 0, d));
}

// The Sequencer kernel plays what was built: kicks on the beat for house at 120 BPM.
void sequencer_plays_it() {
    Generator g;
    g.reset(1);
    Settings s;
    s.fills = 0;
    auto b = build(g, s);
    seqk::Sequencer seq;
    seq.prepare(48000, 1);
    seqk::Controls c;
    for (uint32_t t = 0; t < 4; ++t) c.swing_offset[t] = float(b.swing[t]) - 50.f;
    constexpr uint32_t kN = 96000;  // two seconds at 120 BPM = four beats
    std::vector<float> gate(kN);
    seqk::Outputs o;
    double beats[256];
    for (uint32_t done = 0; done < kN; done += 256) {
        for (uint32_t i = 0; i < 256; ++i) beats[i] = double(done + i + 1) * 2. / 48000.;
        o.gate[0][0] = gate.data() + done;
        seq.process(b.p.get(), c, beats, UINT32_MAX, std::min<uint32_t>(256, kN - done), o);
    }
    std::vector<size_t> rises;
    for (size_t i = 0; i < gate.size(); ++i) if (gate[i] > .5f && (i == 0 || gate[i - 1] <= .5f)) rises.push_back(i);
    CHECK(rises.size() == 5);  // beats 0..4: the last frame reaches beat 4
    for (size_t k = 0; k < rises.size(); ++k) CHECK(std::abs(double(rises[k]) - double(k) * 24000.) < 30.);
}

void preview_codes() {
    Generator g;
    g.reset(1);
    Settings s;
    s.fills = 0;
    auto b = build(g, s);
    CHECK((Generator::preview(*b.p, s, 0, 0) & 7) == 4);                  // loud kick
    CHECK(Generator::preview(*b.p, s, 0, 1) == 0);                        // rest
    CHECK((Generator::preview(*b.p, s, 2, 2) >> 3) == 1);                 // open hat = alternate sound
    CHECK((Generator::preview(*b.p, s, 3, 2) >> 3) == 12);                // bass root: 12 above root - 12
    CHECK(Generator::preview(*b.p, s, 0, 40) == 0 && Generator::preview(*b.p, s, 9, 0) == 0);
}
}  // namespace

int main() {
    tables_are_well_formed();
    every_style_and_setting_is_valid();
    same_seed_same_pattern();
    curated_anchors();
    density_mutate_fills();
    evolve_and_reset();
    sequencer_plays_it();
    preview_codes();
    std::puts("pattern generator kernel tests passed");
    return 0;
}
