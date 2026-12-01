# SPDX-License-Identifier: GPL-3.0-only
import copy
import io
import os
import subprocess
import sys
import unittest

import doctor_settings as ds
import gh as ghmod

EXPECT = {"agents_branches": ["main"], "can_approve_pull_request_reviews": False,
          "fork_pr_approval": "all_external_contributors", "required_checks_strict": False,
          "required_lab_verdict": False}
P_ENV, P_BR = "/repos/{repo}/environments/agents", "/repos/{repo}/branches"
P_WF = "/repos/{repo}/actions/permissions/workflow"
P_FORK = "/repos/{repo}/actions/permissions/fork-pr-contributor-approval"
P_REQ = "/repos/{repo}/branches/main/protection/required_status_checks"


def good():
    return {
        P_ENV: {"deployment_branch_policy": {"protected_branches": True, "custom_branch_policies": False}},
        P_BR: [{"name": "main"}],
        P_WF: {"can_approve_pull_request_reviews": False},
        P_FORK: {"approval_policy": "all_external_contributors"},
        P_REQ: {"strict": False, "contexts": ["linux-x64"], "checks": [{"context": "linux-x64"}]},
    }


class Fake:
    def __init__(self, data):
        self.data, self.calls = data, []

    def _v(self, path):
        self.calls.append(path)
        v = self.data[path]
        if isinstance(v, Exception):
            raise v
        return v

    def get(self, path, **params):
        return self._v(path)

    def get_all(self, path, max_items=0, **params):
        return self._v(path)


def run(data, expect=EXPECT):
    lines = []
    fails = ds.run_checks(Fake(data), expect, out=lines.append)
    return fails, lines


class DoctorSettingsTest(unittest.TestCase):
    def test_import_does_nothing(self):
        lab = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        r = subprocess.run([sys.executable, "-c", "import doctor_settings"], capture_output=True, text=True, cwd=lab)
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))

    def test_five_pass_lines(self):
        fails, lines = run(good())
        self.assertEqual(fails, 0)
        self.assertEqual(len(lines), 5)
        self.assertTrue(all(l.startswith("PASS: ") for l in lines), lines)

    def test_only_reads(self):
        f = Fake(good())
        ds.run_checks(f, EXPECT, out=lambda _: None)
        self.assertEqual(sorted(f.calls), sorted([P_ENV, P_BR, P_WF, P_FORK, P_REQ]))

    def mismatch(self, mutate, word):
        d = good()
        mutate(d)
        fails, lines = run(d)
        self.assertEqual(fails, 1, lines)
        bad = [l for l in lines if l.startswith("FAIL")]
        self.assertEqual(len(bad), 1)
        self.assertIn(word, bad[0])
        return bad[0]

    def test_other_protected_branch(self):
        self.mismatch(lambda d: d.update({P_BR: [{"name": "main"}, {"name": "dev"}]}), "agents environment")

    def test_not_protected_only(self):
        self.mismatch(lambda d: d[P_ENV].update({"deployment_branch_policy": None}), "agents environment")

    def test_actions_can_approve(self):
        self.mismatch(lambda d: d[P_WF].update({"can_approve_pull_request_reviews": True}), "Actions can approve")

    def test_fork_setting(self):
        line = self.mismatch(lambda d: d[P_FORK].update({"approval_policy": "first_time_contributors"}), "fork PR")
        self.assertIn("first_time_contributors", line)
        self.assertIn("all_external_contributors", line)

    def test_strict_true(self):
        self.mismatch(lambda d: d[P_REQ].update({"strict": True}), "strict")

    def test_strict_expected_true(self):
        d = good()
        d[P_REQ]["strict"] = True
        fails, _ = run(d, {**EXPECT, "required_checks_strict": True})
        self.assertEqual(fails, 0)

    def test_verdict_in_contexts_or_checks(self):
        want = {**EXPECT, "required_lab_verdict": True}
        self.assertEqual(run(good(), want)[0], 1)
        for key in ("contexts", "checks"):
            d = good()
            d[P_REQ][key] = ([ds.VERDICT_CONTEXT] if key == "contexts" else [{"context": ds.VERDICT_CONTEXT}])
            self.assertEqual(run(d, want)[0], 0, key)
            self.assertEqual(run(d)[0], 1, key)  # present but expected absent

    def test_false_is_a_valid_observation(self):
        fails, lines = run(good())
        self.assertEqual(fails, 0)
        self.assertIn("False", lines[1])

    def test_denied_is_unknown_not_fail(self):
        for status in (401, 403):
            err = ghmod.GitHubError(status, "no", "GET", "x")
            d = {p: err for p in good()}
            fails, lines = run(d)
            self.assertEqual(fails, 0)
            self.assertEqual(len(lines), 5)
            self.assertTrue(all("UNKNOWN: needs an admin read" in l for l in lines), lines)

    def test_denied_one_line_only(self):
        d = good()
        d[P_WF] = ghmod.GitHubError(403, "no")
        fails, lines = run(d)
        self.assertEqual(fails, 0)
        self.assertEqual(sum("UNKNOWN" in l for l in lines), 1)
        self.assertEqual(sum(l.startswith("PASS") for l in lines), 4)

    def test_other_read_error_fails(self):
        d = good()
        d[P_FORK] = ghmod.GitHubError(404, "nf")
        fails, lines = run(d)
        self.assertEqual(fails, 1)
        self.assertIn("FAIL: fork PR approval: read error HTTP 404", lines[2])

    def test_missing_or_malformed_fields_fail(self):
        cases = [
            (P_WF, {}), (P_WF, {"can_approve_pull_request_reviews": "false"}), (P_WF, []),
            (P_FORK, {}), (P_FORK, {"approval_policy": 3}),
            (P_ENV, {}), (P_ENV, {"deployment_branch_policy": {}}),
        ]
        for path, val in cases:
            d = good()
            d[path] = val
            fails, lines = run(d)
            self.assertEqual(fails, 1, (path, val, lines))
        for val in ({}, {"strict": False}, {"strict": False, "contexts": "x", "checks": []},
                    {"strict": False, "contexts": [], "checks": [1]}):
            d = good()
            d[P_REQ] = val
            self.assertGreaterEqual(run(d)[0], 1, val)

    def test_non_dict_required_response(self):
        for val in (None, []):
            d = good()
            d[P_REQ] = val
            fails, lines = run(d)
            self.assertEqual(len(lines), 5, val)
            self.assertEqual(fails, 2, lines)
            self.assertTrue(lines[3].startswith("FAIL") and lines[4].startswith("FAIL"), lines)
            self.assertIn("malformed response", lines[3])
            self.assertIn("malformed response", lines[4])

    def test_malformed_entries_fail_never_pass(self):
        for want in (True, False):
            for contexts, checks in (([123], []), ([], [{}]), ([], [{"context": 5}]), ([], ["x"])):
                d = good()
                d[P_REQ] = {"strict": False, "contexts": contexts, "checks": checks}
                fails, lines = run(d, {**EXPECT, "required_lab_verdict": want})
                self.assertEqual(fails, 1, (want, contexts, checks, lines))
                self.assertTrue(lines[4].startswith("FAIL"), lines)

    def test_missing_required_expectation_key(self):
        e = copy.deepcopy(EXPECT)
        del e["fork_pr_approval"]
        with self.assertRaises(KeyError):
            ds.check_settings(Fake(good()), e)


if __name__ == "__main__":
    unittest.main()
