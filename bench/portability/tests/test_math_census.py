# SPDX-License-Identifier: GPL-3.0-only
"""Math census scanner tests on a small fixture tree; no toolchain needed."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import math_census as mc

DSP = r'''// SPDX-License-Identifier: GPL-3.0-only
#pragma once
struct Osc {
    double phase = 0;
    void prepare(double rate) { table = std::sin(rate); }       // not on the path
    void reset() { phase = std::cos(0.0); }                      // per event (reset)
    void event(const Ev& e) { f = 440 * std::pow(2., e.k / 12.); }
    double shape(double x) { return std::exp(x); }               // helper of the sample loop
    double blockwise(double x) { return sqrt(x); }               // helper called once per block
    void process(Block& b) {
        double g = std::log(b.gain());                           // per block
        k = blockwise(g);
        for (uint32_t c = 0; c < b.channels(); ++c) {
            m = std::tan(c * 1.0);                               // per block (channel loop)
            for (uint32_t i = 0; i < b.frames(); ++i) {
                out[i] = std::sin(phase);                        // per sample
                out[i] += shape(phase);
                phase = fmod(phase + 1.0, 6.28);
                // std::sin(commented) "std::sin(string)"
                s = sinf(x) + obj.sin(x) + my_sin(x) + std::sqrt(f);
            }
        }
        for (uint32_t k = lo; k < hi; ++k) q = std::pow(x, 2.0);  // unresolved bound
    }
};
double unreached_helper(double x) { return std::sqrt(x); }
'''


class CensusTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        (root / "modules/osc").mkdir(parents=True)
        (root / "modules/quiet").mkdir()
        (root / "modules/osc/dsp.h").write_text(DSP)
        (root / "modules/osc/tests.cpp").write_text("double t(){return std::sin(1.);}\n")
        (root / "modules/quiet/dsp.h").write_text("void process(Block&b){b.copy();}\n")
        self.root = root
        self.res = mc.census(root)

    def tearDown(self):
        self.tmp.cleanup()

    def sites(self, kind):
        return {(s.line, s.call): s for s in self.res.sites if s.status == kind}

    def test_every_module_folder_listed_and_tests_excluded(self):
        self.assertEqual(self.res.modules, ["osc", "quiet"])
        self.assertFalse([s for s in self.res.sites if "tests.cpp" in s.file])

    def test_rate_classes(self):
        r = self.sites("resolved")
        rate = {k[1] + "@" + s.function: s.rate for k, s in r.items()}
        self.assertEqual(rate["std::cos@reset"], "per event")
        self.assertEqual(rate["std::pow@event"], "per event")
        self.assertEqual(rate["std::log@process"], "per block")
        self.assertEqual(rate["std::tan@process"], "per block")
        self.assertEqual(rate["std::sin@process"], "per sample")
        self.assertEqual(rate["fmod@process"], "per sample")
        self.assertEqual(rate["std::exp@shape"], "per sample")
        self.assertEqual(rate["sqrt@blockwise"], "per block")

    def test_unresolved_and_not_reached(self):
        un = self.sites("unresolved")
        self.assertEqual([(s.call, s.function) for s in un.values()], [("std::pow", "process")])
        nr = {(s.call, s.function) for s in self.res.sites if s.status == "not reached"}
        self.assertEqual(nr, {("std::sin", "prepare"), ("std::sqrt", "unreached_helper")})

    def test_lookalikes_ignored(self):
        calls = [s.call for s in self.res.sites]
        self.assertNotIn("sinf", calls)
        self.assertNotIn("my_sin", calls)
        self.assertNotIn("obj.sin", calls)
        # comment and string occurrences are not sites
        self.assertEqual(sum(1 for s in self.res.sites if s.line == 20), 1)  # only std::sqrt(f)

    def test_double_hint(self):
        r = self.sites("resolved")
        self.assertTrue(r[(16, "std::sin")].double_hint.startswith("yes"))
        self.assertEqual(self.sites("unresolved")[(23, "std::pow")].double_hint[:3], "yes")

    def test_render_is_deterministic_and_lists_empty_module(self):
        a = mc.render(self.res, "a" * 40, "2026-12-05")
        b = mc.render(mc.census(self.root), "a" * 40, "2026-12-05")
        self.assertEqual(a, b)
        self.assertIn("`quiet`", a)
        self.assertIn("no calls", a)
        self.assertIn("a" * 40, a)


if __name__ == "__main__":
    unittest.main()
