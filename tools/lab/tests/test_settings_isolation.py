# SPDX-License-Identifier: GPL-3.0-only
"""0034 Stage 0 (F6, F20): model jobs ignore the tree's settings, hooks and MCP servers; the tree's
`.claude/**` and `.mcp.json` are protected; the architect and review roles have the egress limit.

The live check (real `claude` against a stub API, planted hooks and `.mcp.json`) is settings_canary.py,
run by agent-canary.yml. These tests pin the same command lines without a binary.
"""
import json
import os
import sys
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
import block  # noqa: E402
import settings_canary as canary  # noqa: E402

ROOT = canary.ROOT


def workflow(name):
    with open(os.path.join(canary.WORKFLOWS, name), encoding="utf-8") as f:
        return f.read()


class CommandLineTest(unittest.TestCase):
    def test_every_job_type_ignores_tree_settings(self):
        for job, (wf, role) in canary.JOBS.items():
            with self.subTest(job=job):
                argv = canary.claude_argv(workflow(wf), role)
                self.assertEqual(argv[argv.index("--setting-sources") + 1], "user")
                self.assertIn("--strict-mcp-config", argv)
                self.assertNotIn("--mcp-config", argv)
                self.assertEqual(json.loads(argv[argv.index("--settings") + 1]), {"disableAllHooks": True})
                self.assertEqual(argv[argv.index("--permission-mode") + 1], "dontAsk")

    def test_role_branches_still_evaluate(self):
        rev = canary.claude_argv(workflow("agent-architect.yml"), "reviewer")
        arc = canary.claude_argv(workflow("agent-architect.yml"), "architect")
        self.assertIn("WebFetch", rev[rev.index("--allowedTools") + 1])
        self.assertIn("WebFetch", arc[arc.index("--disallowedTools") + 1])

    def test_without_isolation_drops_only_the_isolation_flags(self):
        argv = canary.claude_argv(workflow("agent-build.yml"), "")
        bare = canary.without_isolation(argv)
        self.assertNotIn("--setting-sources", bare)
        self.assertNotIn("--settings", bare)
        self.assertEqual(len(argv) - len(bare), 5)  # --setting-sources user --strict-mcp-config --settings {..}


class EgressTest(unittest.TestCase):
    def test_architect_workflow_limits_egress_except_for_the_reviewer(self):
        text = workflow("agent-architect.yml")
        model = text.split("\n  model:\n", 1)[1].split("\n  apply:\n", 1)[0]
        egress = model.index("- name: Egress limit for the agent user")
        self.assertLess(egress, model.index("- name: Model run"))
        self.assertGreater(egress, model.index("- name: Give the tree to the agent user"))  # installs done first
        step = model[egress:model.index("- name: Model run")]
        self.assertIn("if: inputs.role != 'reviewer'", step)
        for rule in ("-d 160.79.104.0/23 -j ACCEPT", "-d 2607:6bc0::/48 -j ACCEPT", "--uid-owner agent -j REJECT",
                     "egress limit not in force"):
            self.assertIn(rule, step)


class LeadRoleTest(unittest.TestCase):
    """S-B (0034 §6.4, Stage 3): the lead role is a job with the Architect's isolation and egress limit."""

    def test_lead_is_a_dispatchable_role_with_the_canary(self):
        text = workflow("agent-architect.yml")
        self.assertIn("options: [architect, lead, reviewer, review, workflow]", text)
        self.assertEqual(canary.JOBS["lead"], ("agent-architect.yml", "lead"))
        self.assertIn("job: [build, fix, probe, architect, lead, reviewer, review]", workflow("agent-canary.yml"))

    def test_lead_has_no_web_tools(self):
        argv = canary.claude_argv(workflow("agent-architect.yml"), "lead")
        self.assertIn("WebFetch", argv[argv.index("--disallowedTools") + 1])
        self.assertNotIn("WebFetch", argv[argv.index("--allowedTools") + 1])

    def test_lead_docs_bundle_and_branch(self):
        text = workflow("agent-architect.yml")
        self.assertEqual(text.count('[ "$ROLE" = "architect" ] || [ "$ROLE" = "lead" ]'), 2)
        self.assertIn('git checkout -B "${ROLE}/run-${GITHUB_RUN_ID}" FETCH_HEAD', text)


class ProtectedPathsTest(unittest.TestCase):
    def test_config(self):
        with open(os.path.join(ROOT, "tools", "lab", "config.json"), encoding="utf-8") as f:
            cfg = json.load(f)
        for key in ("control_paths", "never_dispatch_paths"):
            for p in (".claude/**", ".mcp.json"):
                self.assertIn(p, cfg[key], key)
        for f in (".claude/settings.json", ".claude/settings.local.json", ".claude/agents/x.md", ".mcp.json"):
            self.assertTrue(block.touches([f], cfg["never_dispatch_paths"]), f)
            self.assertTrue(block.touches([f], cfg["control_paths"]), f)


if __name__ == "__main__":
    unittest.main()
