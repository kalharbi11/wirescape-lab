# SPDX-License-Identifier: GPL-3.0-only
"""W2d (0034 §3.2, §3.1, P7-P10): with `merge_check.enabled`, Tick merges a `merge: architect` PR only with a
role-marked approval, no protected path and, for `tools/lab/**`, an independent review at the head. Off, Tick
is byte-identical to today."""
import json
import unittest

from helpers import APP, HEAD, NOW, OWNER, cfg, comment, issue, labels_added, ops, pre_v3_cfg, pr, run, snapshot, t
import tick

NA, NO = "needs/architect", "needs/owner"


def on_cfg() -> dict:
    c = cfg()
    c["merge_check"] = {"enabled": True}
    c["approval_role_marker"] = True
    return c


def off_cfg(drop=False) -> dict:
    c = pre_v3_cfg()
    if drop:  # the config as it was before W2d: no key at all
        c.pop("merge_check", None)
        c.pop("owner_merge_paths", None)
    else:
        c["merge_check"] = {"enabled": False}
    return c


def approval(role="architect", author=APP, sha=HEAD[:7], minutes_ago=5) -> dict:
    body = f"Approved for merge {sha}\nok\nSigned: claude-{role or 'architect'}"
    if role:
        body += f"\nLab role: {role}"
    return comment(body, minutes_ago, author=author)


def reviewed_ok(sha=HEAD[:7]) -> dict:
    return {"author": APP, "body": f"Reviewed {sha}: ok\nSigned: claude-review", "created_at": t(8), "id": 1}


def approved_pr(changed=("engine/a/x.cpp",), appr=None, labels=(), reviewed=False, **kw):
    runs = [run(name, run_id=i) for i, name in enumerate([cfg()["verdict_required_workflow"],
                                                          *cfg()["verdict_optional_workflows"]], 1)]
    p = pr(10, 1, labels=["architect-approved", *labels], comments=[appr or approval()], runs=runs, **kw)
    p["changed_paths"] = None if changed is None else list(changed)
    if reviewed:
        p["review_evidence"] = {"head_since": t(60), "comments": [reviewed_ok()], "reviews": []}
    return p


def decide(c, *prs_, state=None):
    snap = snapshot(issues=[issue(1, "status/review", merge="architect", paths="engine/a/**")],
                    prs=list(prs_), state=state)
    return tick.decide(snap, c, NOW)


def nxt(md: str) -> str:
    return "\n".join(ln for ln in md.splitlines() if "#10" in ln)


class MergeCheckOff(unittest.TestCase):
    def test_disabled_merges_as_today(self):
        cases = [
            approved_pr(appr=approval(role=None)),                          # no role marker
            approved_pr(changed=(".github/workflows/x.yml",)),              # protected path
            approved_pr(changed=None),                                      # unknown paths
            approved_pr(changed=("tools/lab/tick.py",)),                    # lab tooling, no review
            approved_pr(appr=approval(role="lead"), labels=[NA]),           # lead approval, held anyway
            approved_pr(appr=approval(role="lead"), changed=("proposals/0034-x.md",)),
        ]
        for p in cases:
            with self.subTest(paths=p["changed_paths"], body=p["comments"][0]["body"]):
                before = decide(off_cfg(drop=True), json.loads(json.dumps(p)))
                after = decide(off_cfg(), json.loads(json.dumps(p)))
                self.assertEqual(json.dumps(before, sort_keys=True), json.dumps(after, sort_keys=True))
                self.assertEqual(before[1], after[1])  # board text, byte for byte
        # and the plain case still merges, with or without the key
        for c in (off_cfg(), off_cfg(drop=True)):
            self.assertEqual(len(ops(decide(c, approved_pr(appr=approval(role=None)))[0], "merge")), 1)
            self.assertEqual(len(ops(decide(c, approved_pr(changed=(".github/x.yml",)))[0], "merge")), 1)

    def test_shipped_config_keeps_it_off(self):
        c = cfg()
        self.assertIs(c["merge_check"]["enabled"], True)  # PR-A: the shipped config turns it on (A227)
        self.assertEqual(c["merge_check"]["enabled"], c["approval_role_marker"])
        self.assertEqual(c["owner_merge_paths"], [".github/**", ".claude/**", "docs/roles/**", "AGENTS.md",
                                                  "CLAUDE.md", "CODEX.md"])


class MergeCheckOn(unittest.TestCase):
    def blocked(self, p, why, state=None):
        actions, md, new = decide(on_cfg(), p, state=state)
        self.assertFalse(ops(actions, "merge"))
        self.assertIn(why, nxt(md))
        return actions, md, new

    def test_no_role_marker_blocks(self):
        self.blocked(approved_pr(appr=approval(role=None)), "merge check: no role-marked approval")
        # a marker naming a role that may not approve
        self.blocked(approved_pr(appr=approval(role="review")), "merge check: no role-marked approval")
        # a marker on an owner-login comment is not needed, but a stranger never counts (approval() rule)
        actions, _, _ = decide(on_cfg(), approved_pr(appr=approval(role=None, author=OWNER)))
        self.assertEqual(len(ops(actions, "merge")), 1)

    def test_lead_approval_on_architect_item_blocks(self):
        self.blocked(approved_pr(appr=approval(role="lead"), changed=("proposals/0034-x.md",)),
                     "merge check: a Lead approval on an Architect-only item")
        # needs/architect: the PR is held before the check; the check itself also refuses it
        d = tick._Decider(snapshot(issues=[issue(1, "status/review", merge="architect")],
                                   prs=[approved_pr(appr=approval(role="lead"), labels=[NA])]), on_cfg(), NOW)
        self.assertEqual(d.merge_check(d.prs[10]), "a Lead approval on an Architect-only item")

    def test_protected_path_blocks_and_asks_owner(self):
        p = approved_pr(changed=("engine/a/x.cpp", ".claude/settings.json"))
        actions, _, new = self.blocked(p, "merge check: protected path, the owner merges")
        self.assertEqual(labels_added(actions, 10), [NO])
        self.assertIn({"op": "comment", "number": 10, "body": "Protected path: the owner merges."}, actions)
        # once: the owner removed needs/owner without merging; Tick does not ask again for this head
        actions2, _, _ = decide(on_cfg(), json.loads(json.dumps(p)), state=new)
        self.assertFalse(ops(actions2, "merge"))
        self.assertEqual(labels_added(actions2, 10), [])
        self.assertFalse(ops(actions2, "comment"))
        for path in ("docs/roles/BUILDER.md", "AGENTS.md", "CLAUDE.md", "CODEX.md", ".github/workflows/a.yml"):
            with self.subTest(path=path):
                self.blocked(approved_pr(changed=(path,)), "merge check: protected path")

    def test_unknown_paths_block(self):
        actions, _, _ = self.blocked(approved_pr(changed=None), "merge check: changed paths unknown")
        self.assertEqual(labels_added(actions, 10), [])

    def test_lab_tooling_without_review_blocks(self):
        self.blocked(approved_pr(changed=("tools/lab/tick.py",)), "merge check: tools/lab needs an independent review")
        # a review of another head does not count
        p = approved_pr(changed=("tools/lab/tick.py",))
        p["review_evidence"] = {"head_since": t(60), "comments": [reviewed_ok("bbbbbbb")], "reviews": []}
        self.blocked(p, "merge check: tools/lab needs an independent review")

    def test_mixed_path_pr_takes_strictest_class(self):
        self.blocked(approved_pr(changed=("engine/a/x.cpp", "tools/lab/tick.py")),
                     "merge check: tools/lab needs an independent review")
        actions, _, _ = decide(on_cfg(), approved_pr(changed=("engine/a/x.cpp", "tools/lab/tick.py"), reviewed=True))
        self.assertEqual(len(ops(actions, "merge")), 1)
        # protected beats lab tooling, even when reviewed
        self.blocked(approved_pr(changed=("tools/lab/tick.py", "CLAUDE.md"), reviewed=True),
                     "merge check: protected path")

    def test_all_conditions_met_merges(self):
        for role in ("architect", "lead"):
            tooling = "tools/lab/tick.py" if role == "architect" else "tools/lab/snapshot.py"
            for changed, reviewed in ((("engine/a/x.cpp",), False), ((tooling,), True)):
                with self.subTest(role=role, changed=changed):
                    actions, md, _ = decide(on_cfg(), approved_pr(appr=approval(role=role), changed=changed,
                                                                  reviewed=reviewed))
                    self.assertEqual(ops(actions, "merge"), [{"op": "merge", "pr": 10, "sha": HEAD,
                                                               "title": "PR 10 (#10)"}])
                    self.assertNotIn("merge check", md)
        # A227: a reviewed Lead-marked approval on gate code does not merge
        actions, _, _ = decide(on_cfg(), approved_pr(appr=approval(role="lead"),
                                                     changed=("tools/lab/tick.py",), reviewed=True))
        self.assertFalse(ops(actions, "merge"))

    def test_approved_head_is_merged_head(self):
        """P8 stays: a stale approval does not merge; a verified merge of main carries it."""
        stale = approved_pr(appr=approval(sha="bbbbbbb"), approval_carry=False)
        actions, _, _ = decide(on_cfg(), stale)
        self.assertFalse(ops(actions, "merge"))
        carried = approved_pr(appr=approval(sha="bbbbbbb"), approval_carry=True)
        self.assertEqual(len(ops(decide(on_cfg(), carried)[0], "merge")), 1)


if __name__ == "__main__":
    unittest.main()


def lead_pr(changed, ref=None, appr=None, reviewed=False, labels=()):
    """A tracked PR of class `lead` (a `merge: lead` task, or a run docs branch), green and mergeable."""
    p = approved_pr(changed=changed, reviewed=reviewed, labels=labels)
    p["labels"] = [lb for lb in p["labels"] if lb != "architect-approved"] + list(labels)
    p["comments"] = [appr] if appr else []
    if ref:
        p["head_ref"], p["task_issue"] = ref, None
    return p


def decide_lead(c, p, state=None):
    snap = snapshot(issues=[issue(1, "status/review", merge="lead", paths="engine/a/**")], prs=[p], state=state)
    return tick.decide(snap, c, NOW)


class MergeCheckEveryClass(unittest.TestCase):
    """W2g: the path fence runs on every tracked PR by its actual paths, whatever its class."""

    def blocked(self, p, why, state=None):
        actions, md, new = decide_lead(on_cfg(), p, state)
        self.assertFalse(ops(actions, "merge"))
        self.assertIn(why, nxt(md))
        return actions, md, new

    def merges(self, p, c=None):
        actions, _, _ = decide_lead(c or on_cfg(), p)
        self.assertEqual(len(ops(actions, "merge")), 1)

    def test_misclassified_lead_pr_on_protected_path_asks_owner_once(self):
        p = lead_pr(("AGENTS.md",))
        actions, _, new = self.blocked(p, "merge check: protected path, the owner merges")
        self.assertEqual(labels_added(actions, 10), [NO])
        actions2, _, _ = decide_lead(on_cfg(), json.loads(json.dumps(p)), new)
        self.assertFalse(ops(actions2, "merge"))
        self.assertEqual(labels_added(actions2, 10), [])

    def test_lead_pr_touching_tools_lab_needs_review_and_approval(self):
        self.blocked(lead_pr(("tools/lab/x.py",), reviewed=True), "merge check: no role-marked approval")
        self.blocked(lead_pr(("tools/lab/x.py",), appr=approval(role="lead")),
                     "merge check: tools/lab needs an independent review")
        self.merges(lead_pr(("tools/lab/x.py",), appr=approval(role="lead"), reviewed=True))

    def test_plain_lead_pr_merges(self):
        self.merges(lead_pr(("engine/a/x.cpp",)))

    def test_unknown_paths_block_every_class(self):
        self.blocked(lead_pr(None), "merge check: changed paths unknown")
        self.blocked(lead_pr(None, ref="architect/run-1"), "merge check: changed paths unknown")
        self.blocked(lead_pr(None, ref="lead/run-1"), "merge check: changed paths unknown")

    def test_run_docs(self):
        for role in ("architect", "lead"):
            ref = f"{role}/run-7"
            for bad in (".github/x.yml", "tools/lab/x.py"):
                with self.subTest(role=role, path=bad):
                    self.blocked(lead_pr(("docs/workflow/TASKS.md", bad), ref=ref),
                                 "merge check: run docs outside doc paths")
            with self.subTest(role=role, ok=True):
                self.merges(lead_pr(("docs/workflow/TASKS.md",), ref=ref))

    def test_off_is_unchanged(self):
        for p in (lead_pr(("AGENTS.md",)), lead_pr(None), lead_pr((".github/x.yml",), ref="lead/run-2")):
            with self.subTest(paths=p["changed_paths"]):
                before = decide_lead(off_cfg(drop=True), json.loads(json.dumps(p)))
                after = decide_lead(off_cfg(), json.loads(json.dumps(p)))
                self.assertEqual(json.dumps(before, sort_keys=True), json.dumps(after, sort_keys=True))
                self.assertEqual(len(ops(after[0], "merge")), 1)
