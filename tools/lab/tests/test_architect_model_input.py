# SPDX-License-Identifier: GPL-3.0-only
"""#1206 (0034 §6.4, W2): agent-architect.yml takes an optional `model` dispatch input, checks it, passes it to
architect_pack.py, and runs the model the pack wrote to task.json."""
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
import architect_pack  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
WF = os.path.join(ROOT, ".github", "workflows", "agent-architect.yml")


def text():
    with open(WF, encoding="utf-8") as f:
        return f.read()


def step(name):
    t = text()
    i = t.index(f"- name: {name}")
    j = t.find("\n      - name: ", i + 1)
    return t[i:j if j > 0 else len(t)]


class ModelInputTest(unittest.TestCase):
    def test_input_is_declared_optional(self):
        inputs = text().split("    inputs:\n", 1)[1].split("\npermissions:", 1)[0]
        self.assertIn('      model:\n        type: string\n        default: ""\n', inputs)

    def test_model_input_is_checked(self):
        line = next(ln.strip() for ln in step("Check inputs").splitlines() if "MODEL_IN" in ln and "=~" in ln)
        ok = ("", "opus", "sonnet", "haiku", "claude-opus-5-5")
        bad = ("Opus", "opus;rm", "gpt-5", "opus sonnet", "$(id)", "claude-" + "x" * 41, "--help")
        for value in ok + bad:
            with self.subTest(value=value):
                r = subprocess.run(["bash", "-c", line + "; echo pass"], env={"MODEL_IN": value, "PATH": os.environ["PATH"]},
                                   capture_output=True, text=True)
                self.assertEqual("pass" in r.stdout, value in ok)

    def test_pack_gets_the_override_only_when_set(self):
        s = step("Work tree (no credentials) and the pack")
        self.assertIn("MODEL_IN: ${{ inputs.model }}", s)
        self.assertIn('${MODEL_IN:+--model "$MODEL_IN"}', s)
        for value, want in (("", []), ("opus", ["--model", "opus"])):
            r = subprocess.run(["bash", "-c", 'printf "%s\\n" x ${MODEL_IN:+--model "$MODEL_IN"}'],
                               env={"MODEL_IN": value, "PATH": os.environ["PATH"]}, capture_output=True, text=True)
            self.assertEqual(r.stdout.split()[1:], want)

    def test_run_settings_come_from_task_json(self):
        s = step("Work tree (no credentials) and the pack")
        self.assertNotIn("config.json", s)
        py = re.search(r"<<'PY' >> \"\$GITHUB_OUTPUT\"\n(.*?)\n\s*PY\n", s, re.S).group(1)
        py = "\n".join(ln.strip() for ln in py.splitlines())
        with tempfile.TemporaryDirectory() as lab:
            cfg = {"architect": {"model": "opus", "max_turns": 150, "budget_usd": 25}}
            for role, model, want in (("architect", None, "opus"), ("architect", "sonnet", "sonnet"),
                                      ("lead", None, architect_pack.LEAD_DEFAULTS["model"]), ("lead", "opus", "opus")):
                st = architect_pack.role_settings(cfg, role, model)
                with open(os.path.join(lab, "task.json"), "w") as f:
                    json.dump({"model": st["model"], "max_turns": st["max_turns"], "budget_usd": st["budget_usd"]}, f)
                out = subprocess.run([sys.executable, "-c", py], env={**os.environ, "LAB": lab},
                                     capture_output=True, text=True, check=True).stdout
                with self.subTest(role=role, model=model):
                    self.assertIn(f"model={want}\n", out)
                    self.assertIn(f"max_turns={st['max_turns']}\n", out)

    def test_model_step_uses_the_pack_output(self):
        self.assertIn("MODEL: ${{ steps.pack.outputs.model }}", step("Model run (as the agent user)"))


if __name__ == "__main__":
    unittest.main()
