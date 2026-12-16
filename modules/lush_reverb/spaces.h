// SPDX-License-Identifier: GPL-3.0-only
// The six spaces: what a program sets that has no knob of its own. Values come from upstream programs (MIT, see
// LICENSE-MIT.txt). Plate is CloudSeedCore's Programs.h as it is. The others are factory programs of the 2015-2018
// CloudSeed, written for an older version of the algorithm, so they are translations: DESIGN.md says how.
#pragma once
#include "kernel.h"

namespace lush_reverb {
struct Space {
    double early_stages, early_delay_ms, early_mod_ms, early_rate, early_feedback;
    double late_stages, late_delay_ms, late_mod_ms, late_rate, late_feedback;
    double line_mod_ms, line_rate;
    int line_count;
    bool taps_on;
    int tap_count;
    double tap_length_ms, tap_decay;
    float early;      // early level relative to the late one
    float trim;       // evens out the wet level between spaces; measured, see DESIGN.md
    float input_mix;
    double low_freq, cross_seed;
    int seed_tap, seed_diffusion, seed_delay, seed_post;
};
constexpr int kSpaces = 6;
constexpr Space kSpace[kSpaces] = {
    // Plate: "Dark Plate", exactly. Its early section is there but switched off (early_stages 0).
    {0., 37.60299921035767, .3597499802708626, .10679714616015143, .7706999778747559,
     4., 31.59999951720238, .36699999123811725, .058321481837669956, .8506999611854553,
     .6799999624490738, .09468431067180587, 12, false, 50, 986.8329984247684, 1., 0.f, 1.f,
     .2346999943256378f, 193.70896799857084, 0., 333, 184, 218, 365},
    // Mirror: "Through the Looking Glass"
    {8., 69.4, 1.05, .155, .76, 8., 74.35, 1.025, .165, .72, 1.1625, .170, 12, true, 50, 500., .71, 0.f, .55f,
     0.f, 66.9, 0., 301, 189, 161, 501},
    // Fields: "Rubi-Ka Fields"
    {7., 61.3, .3375, .117, .76, 6., 72.55, .8125, .209, .715, .1375, .085, 4, true, 26, 500., 1., 0.f, .45f,
     .325f, 66.9, .57, 301, 189, 161, 501},
    // Plane: "Hyperplane"
    {4., 34.75, .3375, .142, .66, 8., 30.7, .4, .615, .595, 1.35, .351, 9, true, 21, 220., 1., 1.12f, .28f,
     .155f, 81.8, .2, 485, 208, 347, 372},
    // Drift: "Chorus Delay". The original has the same seeds on both sides, which is close to mono; ours is wider.
    {4., 49.15, 1.25, .307, .725, 3., 59.05, 1.55, .307, .66, 1.475, .389, 12, true, 18, 500., .865, 1.18f, .42f,
     0.f, 111.1, .4, 1150, 189, 337, 501},
    // Hall: "The 90s Are Back"
    {5., 73.9, 2.0625, .276, .545, 0., 59.05, 1.55, .151, .66, 1.575, .170, 9, false, 1, 500., .865, 1.79f, .6f,
     0.f, 111.1, .205, 1150, 189, 337, 501},
};
} // namespace lush_reverb
