// SPDX-License-Identifier: GPL-3.0-only
// Check C6 for the Wavefolder (core2 port): the same patches around app/'s module and the core2 one, compared
// bit for bit. Not built by app/; app/local/wavefolder/core2_trial.sh runs it in a core2 build.
#include "wirescape/c6/rig.h"

void c6_cases(c6::Suite &suite) {
    // Defaults (West), a poly sine: the plain row path.
    suite.add("west defaults", [](c6::Patch &p) { p.connect(p.sine(110, .8f, .02f), "in"); });
    // Every curve, hard folded, with symmetry.
    const char *modes[] = {"serge", "lockhart", "triangle", "sine"};
    for (int m = 1; m <= 4; ++m)
        suite.add(modes[m - 1], [m](c6::Patch &p) {
            p.connect(p.sine(220, 1, .03f), "in");
            p.param("mode", float(m));
            p.param("fold", .9f);
            p.param("symmetry", .3f);
        });
    // Fold and symmetry modulated at audio rate, per voice (the complex-oscillator use).
    suite.add("audio-rate fold", [](c6::Patch &p) {
        p.connect(p.sine(110, .7f, .05f), "in");
        p.modulate(p.sine(330, 1, .1f), "fold", .4f);
        p.modulate(p.sine(2, 1, .2f), "symmetry", .3f);
    });
    // The second input, its level, blend and output level, with live changes and a mode change (crossfade).
    suite.add("in b, blend, live", [](c6::Patch &p) {
        p.connect(p.saw(110, .5f, .01f), "in");
        p.connect(p.sine(165, .6f), "in_b");
        p.param("b_level", .5f);
        p.param("blend", .6f);
        p.param("output", -6);
        p.param_at(.15, "fold", .8f);
        p.param_at(.25, "mode", 2);
        p.param_at(.35, "blend", 1);
    });
    // Constant inputs: a level per voice (DC in, blocked on the folded path), and nothing patched (sleep).
    suite.add("constant in", [](c6::Patch &p) {
        p.connect(p.level(.5f, .1f), "in");
        p.param("symmetry", .5f);
    });
    suite.add("unpatched", [](c6::Patch &p) { p.param("symmetry", .5f); });
    // A mono source into a wide module.
    suite.add("mono in, wide module", [](c6::Patch &p) {
        p.connect(p.width(p.sine(220, .8f), 1), "in");
        p.module_voices();
    });
}
