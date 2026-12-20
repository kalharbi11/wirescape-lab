// SPDX-License-Identifier: GPL-3.0-only
// Pattern Generator: the curated styles. Original tables written for the workshop (item `sequence-generator`) from
// the grooves in notes/research/sequence-generator.md. Rhythms are musical facts; no table here comes from another
// product (Mutable Instruments Grids' node tables in particular are not used). Check them by ear.
//
// Lane strings, one char per step:
//   '.' rest   '1'..'9' a hit with that weight (9 = anchor, 1-3 = ghost)   'a'..'i' the same weights, alternate sound
//   (open hat, rim, second drum). Bass rhythm adds '-' = tie (holds the note before).
// Bass notes (same length as the rhythm, or null = all '?'): '1'..'7' scale degree, '8' octave, '9' second up an octave,
//   '0' the 7th one octave down, '?' a pick from the palette (first entries most likely), '.' = no note here.
// A lane string's length is its natural cycle (1..32); the generator repeats it up to the chosen bar count, so a 12-step
// lane against 16-step lanes is a polymeter on purpose (minimal, footwork).
// Plain C++17, no SDK.
#pragma once
#include <cstdint>

namespace pgk {

enum Scale : uint32_t {
    kScaleStyle = 0, kMinor, kDorian, kPhrygian, kMajor, kMixolydian, kMinorPent, kMajorPent, kHarmonicMinor, kHijaz,
    kScaleCount
};
inline constexpr const char *kScaleOptions[] = {"style", "minor", "dorian", "phrygian", "major", "mixolydian",
                                                "minor_pent", "major_pent", "harmonic_minor", "hijaz"};
// Seven semitone offsets per scale; pentatonic degrees outside the scale fall on a neighbour.
inline constexpr int8_t kScaleSemis[kScaleCount][7] = {
    {0, 2, 3, 5, 7, 8, 10},  // style (unused: replaced by the style's scale)
    {0, 2, 3, 5, 7, 8, 10},  // minor
    {0, 2, 3, 5, 7, 9, 10},  // dorian
    {0, 1, 3, 5, 7, 8, 10},  // phrygian
    {0, 2, 4, 5, 7, 9, 11},  // major
    {0, 2, 4, 5, 7, 9, 10},  // mixolydian
    {0, 3, 3, 5, 7, 10, 10}, // minor pentatonic
    {0, 2, 4, 4, 7, 9, 9},   // major pentatonic
    {0, 2, 3, 5, 7, 8, 11},  // harmonic minor
    {0, 1, 4, 5, 7, 8, 10},  // hijaz (phrygian dominant), 12-TET
};

struct Bass {
    const char *rhythm = nullptr;
    const char *notes = nullptr;
    const char *palette = "1";
    uint8_t gate = 50;  // % of a step for notes not followed by a tie
};
// Null fields take the style's first variant.
struct Variant {
    const char *label = nullptr;
    const char *low = nullptr, *mid = nullptr, *top = nullptr;
    Bass bass{};
    const char *stabs = nullptr;  // chord stab rhythm (weights)
    const char *prog = nullptr;   // chord root degree per bar, e.g. "14"
};
struct Style {
    const char *id, *name, *group;
    const char *lanes[4];        // lane names for the pane
    uint8_t speed;               // seqk::Speed for every lane (1 = 1/16, 6 = 1/8T)
    uint8_t bar_steps;           // 16, or 12 for 12/8
    uint8_t bars;                // default length in bars
    uint8_t swing[4];            // per lane, 50..75 %
    uint8_t scale;               // Scale
    uint8_t gates[3];            // low, mid, top gate %
    uint16_t bpm_lo, bpm_hi;     // tempo hint for the pane
    uint8_t variants;            // 1..3
    Variant v[3];
};

inline constexpr uint8_t k16 = 1, k8T = 6;

// ------------------------------------------------------------------------------------------------- the styles
// Order = the `style` enum (IDs are permanent once on main).
inline constexpr Style kStyles[] = {
    // ---------------------------------------------------------------- House & disco
    {"house", "House", "House & disco", {"Kick", "Clap", "Hats", "Bass"}, k16, 16, 1, {50, 54, 56, 54}, kDorian,
     {30, 35, 25}, 120, 126, 2,
     {Variant{"Chicago", "9...9...9...9...", "....8.......8...", "5.h35.h35.h35.h3",
              Bass{"..8...7...8...7.", nullptr, "11857", 40}, "......7....6..7.", "1"},
      Variant{"Jack", nullptr, "....8.......8.4.", "3.h.3.h.3.h.3.hh",
              Bass{"9..7..8.9..7..8.", "1..1..8.1..7..5.", "1185", 35}, "..6....7..6.....", "14"}}},
    {"deep_house", "Deep House", "House & disco", {"Kick", "Snap", "Shaker", "Bass"}, k16, 16, 2, {50, 56, 58, 56},
     kDorian, {35, 30, 20}, 118, 124, 2,
     {Variant{"Warm", "9...9...9...9...", "....7.......7..2", "42f242f242f242f2",
              Bass{"9-....7-..8-.6..", "1.....8...1..7..", "1187", 70}, "...6......6..5..", "14"},
      Variant{"Late night", "9...9...9...9..2", nullptr, "3.f.3.f43.f.3.f4",
              Bass{"..8..7..8...7.6.", nullptr, "11857", 55}, "......6.....6...", "16"}}},
    {"tech_house", "Tech House", "House & disco", {"Kick", "Clap", "Hats", "Bass"}, k16, 16, 1, {50, 50, 54, 52},
     kMinor, {30, 30, 20}, 124, 128, 2,
     {Variant{"Rolling", "9...9...9...9...", "....8.......8.5.", "3.h53.h.3.h53.h4",
              Bass{".....7.8..8..77.", nullptr, "11857", 30}, "......7.......6.", "1"},
      Variant{"Groover", nullptr, "....8...2...8...", "4..5..h.4..5..h.",
              Bass{"..7.8..7..7.8..7", nullptr, "1185", 30}, nullptr, nullptr}}},
    {"disco", "Disco", "House & disco", {"Kick", "Snare", "Hats", "Bass"}, k16, 16, 2, {50, 54, 54, 54}, kDorian,
     {30, 35, 25}, 110, 124, 2,
     {Variant{"Octaves", "9...9...9...9...", "....8..3....8..3", "4.h44.h44.h44.h4",
              Bass{"8.78.78.8.78.78.", "1.81.81.1.81.81.", "18", 40}, "..7...7...7...7.", "14"},
      Variant{"Strings", nullptr, nullptr, "5.f.5.f.5.f.5.f.",
              Bass{"8.7.8.7.8.7.8.76", "1.8.1.8.4.8.5.87", "1845", 45}, "7.......6...6...", "16"}}},
    // ---------------------------------------------------------------- Techno
    {"techno", "Techno", "Techno", {"Kick", "Clap", "Hats", "Bass"}, k16, 16, 1, {50, 50, 52, 50}, kMinor,
     {30, 30, 20}, 125, 135, 2,
     {Variant{"Rolling", "9...9...9...9...", "....7.......7...", "5.h35.h35.h35.h3",
              Bass{".777.777.777.777", nullptr, "1118", 45}, "......7........6", "1"},
      Variant{"Detroit", nullptr, "....7...3...7...", "3.h.....3.h.....",
              Bass{"8.77..7.8.77..7.", nullptr, "18573", 40}, "......7.......7.", "17"}}},
    {"minimal", "Minimal", "Techno", {"Kick", "Rim", "Hats", "Bass"}, k16, 16, 1, {50, 54, 56, 54}, kMinor,
     {30, 20, 15}, 124, 130, 2,
     {Variant{"Phasing", "9...9...9...9...", "..b..", "..4...4...4...4.",
              Bass{"9..7..7...7...7.", "1..1..8...1...1.", "18", 60}, "......6.........", "1"},
      Variant{"Clicks", nullptr, "...c..c..c.c", "..5..3..5..3",
              Bass{"9.....7..7......", nullptr, "1187", 45}, nullptr, nullptr}}},
    {"hard_techno", "Hard Techno", "Techno", {"Kick", "Clap", "Ride", "Rumble"}, k16, 16, 1, {50, 50, 50, 50},
     kPhrygian, {35, 30, 30}, 140, 155, 2,
     {Variant{"Rumble", "9...9...9...9...", "....7.......7...", "..h...h...h...h.",
              Bass{".7.6.7.6.7.6.7.6", nullptr, "1112", 35}, nullptr, nullptr},
      Variant{"Zigzag", nullptr, "..6...6...6...6.", "6565656565656565",
              Bass{".77..77..77..77.", nullptr, "1118", 35}, nullptr, nullptr}}},
    {"electro", "Electro", "Techno", {"Kick", "Snare", "Hats", "Bass"}, k16, 16, 1, {50, 50, 52, 50}, kMinor,
     {35, 30, 20}, 120, 135, 2,
     {Variant{"Robot", "9..8..6..6..9..6", "....8.......8..3", "5.5.5.5.5.5.5.5.",
              Bass{"9..7..7.9..7..7.", "1..1..5.1..7..8.", "1157", 40}, "...6......6.....", "1"},
      Variant{"Planet", "9.....6...8..6..", nullptr, "4343434343434343",
              Bass{"9.....7...8..7..", nullptr, "1185", 40}, nullptr, nullptr}}},
    // ---------------------------------------------------------------- UK & breaks
    {"uk_garage", "UK Garage", "UK & breaks", {"Kick", "Snare", "Hats", "Bass"}, k16, 16, 1, {50, 56, 64, 52},
     kMinor, {30, 35, 20}, 128, 135, 2,
     {Variant{"2-step", "9.........8.....", "....8..3....8.2.", "5.34.43.5.34.4.3",
              Bass{".....8-...8-..7.", nullptr, "1513", 60}, "...6.....6....6.", "1"},
      Variant{"Skippy", "9.....7...8.....", nullptr, "5.3.4.h.5.3.4.3.",
              Bass{"9......7..8...7.", nullptr, "1158", 55}, nullptr, nullptr}}},
    {"breaks", "Breaks", "UK & breaks", {"Kick", "Snare", "Hats", "Bass"}, k16, 16, 1, {50, 52, 54, 52}, kMinor,
     {35, 35, 25}, 120, 140, 2,
     {Variant{"Funky", "9.....6...9.....", "....9..3.3..9..3", "5.4.5.4.5.4.5.h.",
              Bass{"9.....7...8.....", nullptr, "1158", 50}, "......6.......6.", "1"},
      Variant{"Big beat", "9..6......9.....", "....9..2.2.29..2", nullptr,
              Bass{"9..7......8..7..", nullptr, "1185", 45}, nullptr, nullptr}}},
    {"jungle", "Jungle / DnB", "UK & breaks", {"Kick", "Snare", "Hats", "Sub"}, k16, 16, 2, {50, 54, 56, 50}, kMinor,
     {35, 35, 20}, 160, 175, 2,
     {Variant{"Amen", "9.........8.....", "....9..3.4..9..3", "4.4.4.4.4.4.4.4.",
              Bass{"9-------8-------7-------8-------", "1.......1.......6.......5.......", "1165", 90},
              "........6.......", "1"},
      Variant{"Rollers", "9.........8..6..", "....9.3..3..9.33", "4343434343434343",
              Bass{"9-----..7-----..", nullptr, "1157", 90}, nullptr, nullptr}}},
    {"halftime", "Half-time", "UK & breaks", {"Kick", "Snare", "Hats", "Sub"}, k16, 16, 1, {50, 50, 54, 50},
     kPhrygian, {35, 40, 20}, 138, 142, 2,
     {Variant{"Dubstep", "9.........7.....", "........9.......", "4.4.4.4.4.4.4.4.",
              Bass{"9-----7-......7.", "1.....2.......1.", "1123", 90}, nullptr, nullptr},
      Variant{"Grime", "9.....7...7.....", "....9.......9...", "5..5..5.5..5..5.",
              Bass{"9..7..7.........", nullptr, "1123", 60}, nullptr, nullptr}}},
    {"footwork", "Footwork", "UK & breaks", {"Kick", "Clap", "Hats", "Bass"}, k16, 16, 1, {50, 50, 50, 50}, kMinor,
     {40, 30, 20}, 155, 165, 2,
     {Variant{"3s", "9..8..8...8.9...", "..7", "4444444444444444",
              Bass{"9.....8...8.....", nullptr, "1157", 50}, nullptr, nullptr},
      Variant{"Juke", "9..8..8..8..8...", ".7....7..7....", "5.35.35.35.3",
              Bass{"9..7..7...7.....", nullptr, "1175", 45}, nullptr, nullptr}}},
    // ---------------------------------------------------------------- Africa
    {"afro_house", "Afro House", "Africa", {"Kick", "Perc", "Shaker", "Bass"}, k16, 16, 1, {50, 52, 56, 54}, kMinor,
     {30, 30, 20}, 118, 126, 2,
     {Variant{"Congas", "9...9...9...9...", "6..5h.6...5.h..3", "3464346434643464",
              Bass{"...8..8...8.....", nullptr, "1157", 50}, "...6..6...6.....", "1"},
      Variant{"Open", nullptr, "....h..3....h..3", "..h...h...h...h.",
              Bass{"..8...8...8...8.", nullptr, "1175", 45}, nullptr, "14"}}},
    {"amapiano", "Amapiano", "Africa", {"Kick", "Clap", "Shaker", "Log drum"}, k16, 16, 2, {50, 56, 60, 58}, kDorian,
     {35, 30, 20}, 108, 115, 2,
     {Variant{"Log drum", "9.......8.....5.", "...........c8..c", "33633363336333h3",
              Bass{"8..7..8...7.7.6.8..7..8...7.9---", "1..1..5...4.3.1.1..1..8...7.5...", "15478", 55},
              "...6..6...6.....", "16"},
      Variant{"Private school", "9.......9.......", "....6.......8...", "3363336333633363",
              Bass{"9..7..7...8..7..8..7..7...8.9---", nullptr, "13457", 55}, "6..6.....6......", "14"}}},
    {"gqom", "Gqom", "Africa", {"Kick", "Tom", "Hats", "Sub"}, k16, 16, 1, {50, 50, 50, 50}, kMinor,
     {40, 30, 20}, 118, 128, 2,
     {Variant{"Broken", "9..8..8...8..84.", "........6..6h..6", "..5...5...5...5.",
              Bass{"9---------------", "1...............", "1", 100}, nullptr, nullptr},
      Variant{"Dark", "9..8..8...8.....", "....h......6...6", "5.....5...5.....",
              Bass{"9-------7-------", "1.......1.......", "12", 100}, nullptr, nullptr}}},
    {"afrobeats", "Afrobeats", "Africa", {"Kick", "Snare", "Shaker", "Bass"}, k16, 16, 1, {50, 54, 56, 52},
     kDorian, {35, 30, 20}, 95, 112, 2,
     {Variant{"Lilt", "9......7..8.....", "...d..d.....9...", "3336336333633363",
              Bass{"9.....8...8...6.", "1.....5...1...8.", "1586", 50}, "...6..6...6...6.", "14"},
      Variant{"Heavy", "9..6......8.....", "....9.......9...", "5.5.5.5.5.5.5.5.",
              Bass{"9..7......8...6.", nullptr, "1158", 50}, nullptr, "16"}}},
    // ---------------------------------------------------------------- Latin & Caribbean
    {"baile_funk", "Baile Funk", "Latin & Caribbean", {"Kick", "Snare", "Perc", "808"}, k16, 16, 1,
     {50, 50, 52, 50}, kPhrygian, {40, 30, 25}, 125, 135, 2,
     {Variant{"Tamborzão", "9..7..8.9..7..8.", "....8.......8.44", "...7..7....7..7.",
              Bass{"9-......8-......", "1.......1.......", "1112", 80}, nullptr, nullptr},
      Variant{"Mandelão", "9..7..8...89..8.", nullptr, "3333333333333333",
              Bass{"9-....8-..8-....", nullptr, "1121", 70}, nullptr, nullptr}}},
    {"dembow", "Dembow", "Latin & Caribbean", {"Kick", "Snare", "Hats", "Bass"}, k16, 16, 1, {50, 50, 52, 50},
     kMinor, {35, 30, 20}, 90, 125, 2,
     {Variant{"Reggaeton", "9...9...9...9...", "...8..7....8..7.", "4.4.4.4.4.4.4.4.",
              Bass{"9-....8....7-...", "1.....1....5....", "1153", 70}, "...6..6....6..6.", "1637"},
      Variant{"Dominicano", "9.......9.......", nullptr, "3434343434343434",
              Bass{"9.....8.....8...", nullptr, "1157", 50}, nullptr, "16"}}},
    {"dancehall", "Dancehall", "Latin & Caribbean", {"Kick", "Snare", "Skank", "Bass"}, k16, 16, 1,
     {50, 52, 54, 52}, kMinor, {35, 30, 25}, 88, 104, 2,
     {Variant{"Riddim", "9.....8...8.....", "....8.......8...", "..6...6...6...6.",
              Bass{"9.....7...7.....", "1.....5...8.....", "1158", 70}, "..6...6...6...6.", "1"},
      Variant{"One drop", "........9.......", "........h.......", "5.5.5.5.5.5.5.5.",
              Bass{"9-..7-..8-......", nullptr, "1157", 70}, nullptr, nullptr}}},
    {"soca", "Soca", "Latin & Caribbean", {"Kick", "Snare", "Iron", "Bass"}, k16, 16, 1, {50, 52, 52, 50}, kMajor,
     {35, 30, 25}, 120, 160, 2,
     {Variant{"Groovy", "9...9...9...9.3.", "....8.......8.44", "6.6.6.6.6.6.6.6.",
              Bass{"9.....8.....7...", nullptr, "1155", 45}, "..6...6...6...6.", "14"},
      Variant{"Power", nullptr, "...7..7....7..7.", "6565656565656565",
              Bass{"9.7.9.7.9.7.9.7.", nullptr, "1185", 35}, nullptr, "15"}}},
    {"cumbia", "Cumbia", "Latin & Caribbean", {"Kick", "Llamador", "Guache", "Bass"}, k16, 16, 1,
     {50, 54, 56, 52}, kMinor, {35, 30, 20}, 85, 105, 2,
     {Variant{"Traditional", "9.......8.......", "....8.......8...", "6333633363336333",
              Bass{"9.......8.....6.", "1.......5.....7.", "157", 55}, "..6...6...6...6.", "15"},
      Variant{"Digital", "9.....6.8.......", "......7.......7.", "4.5.4.5.4.5.4.5.",
              Bass{"9..6....8..6....", nullptr, "1155", 50}, nullptr, "14"}}},
    {"salsa", "Salsa (clave)", "Latin & Caribbean", {"Tumba", "Clave", "Shaker", "Bass"}, k16, 16, 2,
     {50, 50, 52, 50}, kMinor, {35, 20, 20}, 90, 120, 3,
     {Variant{"Son 3-2", "....8.......8.......8.......8...", "9.....8.....8.......8...8.......",
              "5.3.5.3.5.3.5.3.",
              Bass{"-.....8.....7.8--.....8.....7.8-", "......1.....5.4.......4.....8.1.", "154", 80},
              "..6..6..6...6.6.", "15"},
      Variant{"Son 2-3", nullptr, "....8...8.......9.....8.....8...", nullptr, Bass{}, nullptr, nullptr},
      Variant{"Rumba 3-2", nullptr, "9.....8.......8.....8...8.......", nullptr, Bass{}, nullptr, nullptr}}},
    {"bossa", "Bossa Nova", "Latin & Caribbean", {"Surdo", "Clave", "Shaker", "Bass"}, k16, 16, 2,
     {50, 52, 54, 52}, kMajor, {40, 20, 20}, 120, 140, 2,
     {Variant{"Clave", "9.....7.9.....7.", "9.....8.....8.......8.....8.....", "4343434343434343",
              Bass{"9.....8.9.....8.", "1.....5.1.....5.", "15", 60}, "8..6..6...6.6...", "16"},
      Variant{"Samba", "7...9...7...9...", "...7..7...7..7..", "6343634363436343",
              Bass{"9...8...9...8...", "1...5...1...5...", "15", 45}, nullptr, "15"}}},
    // ---------------------------------------------------------------- Arabic & 12/8
    {"maqsum", "Maqsum", "Arabic & 12/8", {"Dum", "Tek", "Ka", "Bass"}, k16, 16, 1, {50, 50, 52, 50}, kHijaz,
     {45, 25, 15}, 90, 120, 2,
     {Variant{"Maqsum", "9.......9.......", "..8...8.....8...", "..3.5.3...5.3.3.",
              Bass{"9-------8-------", "1.......5.......", "15", 100}, "..6...6.....6...", "1"},
      Variant{"Malfuf", "9...............", "......8.....8...", "3.3.3.3.3.3.3.3.",
              Bass{"9.....8.....8...", "1.....5.....1...", "152", 50}, nullptr, nullptr}}},
    {"baladi", "Baladi", "Arabic & 12/8", {"Dum", "Tek", "Ka", "Bass"}, k16, 16, 1, {50, 50, 52, 50}, kHijaz,
     {45, 25, 15}, 90, 120, 2,
     {Variant{"Baladi", "9.7.....9.......", "......8.....8...", "3.3.5.3.3.3.5.3.",
              Bass{"9-......8-......", "1.......5.......", "15", 90}, nullptr, "1"},
      Variant{"Tek 14", nullptr, "......8.....8.6.", "3.33..3.3.33..3.", Bass{}, nullptr, nullptr}}},
    {"saidi", "Saidi", "Arabic & 12/8", {"Dum", "Tek", "Ka", "Bass"}, k16, 16, 1, {50, 50, 52, 50}, kHijaz,
     {45, 25, 15}, 95, 125, 2,
     {Variant{"Saidi", "9.....8.9.......", "..8.........8...", "4.3.3.3.4.3.3.3.",
              Bass{"9.....8.9.......", "1.....5.1.......", "15", 60}, nullptr, "1"},
      Variant{"Rolled", nullptr, nullptr, "4.333.3.4.333.33", Bass{}, nullptr, nullptr}}},
    {"six_eight", "6/8 Bell", "Arabic & 12/8", {"Low", "Bell", "Shaker", "Bass"}, k8T, 12, 1, {50, 50, 50, 50},
     kMinorPent, {40, 20, 15}, 90, 130, 2,
     {Variant{"Bembé", "9..7..9..7..", "8.7.78.7.7.7", "633633633633",
              Bass{"9..7.79..7.7", nullptr, "1457", 50}, "6..6..6..6..", "1"},
      Variant{"Gnawa", "9.....8.....", "8.68.68.68.6", "4.4.4.4.4.4.",
              Bass{"9.7.7.9.7.7.", nullptr, "1475", 45}, nullptr, nullptr}}},
    {"khaleeji", "Khaleeji", "Arabic & 12/8", {"Dum", "Clap", "Ka", "Bass"}, k8T, 12, 1, {50, 50, 50, 50}, kMinor,
     {45, 30, 15}, 85, 110, 2,
     {Variant{"Sway", "9.....8.....", "...8.....8..", "..4..4..4..4",
              Bass{"9.....7.....", nullptr, "154", 60}, nullptr, "1"},
      Variant{"Claps", "9.....8.....", "...8.7...8.7", "4.44.44.44.4", Bass{}, nullptr, nullptr}}},
    // ---------------------------------------------------------------- Euclid (lanes built by the generator)
    {"euclid", "Euclid", "Euclid", {"Low", "Mid", "Top", "Bass"}, k16, 16, 1, {50, 52, 54, 52}, kMinorPent,
     {30, 30, 20}, 90, 140, 1,
     {Variant{"k of 16", nullptr, nullptr, nullptr, Bass{nullptr, nullptr, "11573", 45}, nullptr, "1"}}},
};
inline constexpr uint32_t kStyleCount = sizeof(kStyles) / sizeof(kStyles[0]);
inline constexpr uint32_t kEuclid = kStyleCount - 1;
// A generic stab rhythm when a style has none.
inline constexpr const char *kDefaultStabs = "..6...6...6...6.";

}  // namespace pgk
