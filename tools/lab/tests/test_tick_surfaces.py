# SPDX-License-Identifier: GPL-3.0-only
"""W1a (0034 Stage 1a): Tick folds the inbox and the assessment issue behind `surfaces.enabled`."""
import json
import os
import unittest
from unittest import mock

from helpers import BOARD, NOW, OWNER, cfg, issue, ops, pre_v3_cfg, snapshot, t
import entries
import gh as ghmod
import tick

INBOX, WA = 265, 1195
START, END = tick.ENTRIES_START, tick.ENTRIES_END


def on_cfg(**over) -> dict:
    c = dict(pre_v3_cfg(), **over)  # PR-A: pre-v3 baseline, only surfaces on
    c["surfaces"] = {"enabled": True, "inbox_issue": INBOX, "assessment_issue": WA}
    return c


def off_cfg() -> dict:
    c = pre_v3_cfg()
    c.pop("surfaces", None)
    return c


def raw(cid, body, minutes_ago=10, author=OWNER, issue_n=INBOX) -> dict:
    return {"id": cid, "user": {"login": author}, "body": body, "created_at": t(minutes_ago),
            "html_url": f"https://github.com/x/y/issues/{issue_n}#issuecomment-{cid}"}


def surf(comments=(), body="", scan="ok", number=INBOX, prefix="IB") -> dict:
    return {"number": number, "prefix": prefix, "comments": list(comments), "body": body, "scan": scan}


def with_surfaces(snap, inbox=None, assessment=None) -> dict:
    snap["surfaces"] = {"inbox": inbox or surf(), "assessment": assessment or surf(number=WA, prefix="WA")}
    return snap


def body_edits(actions, n=None):
    return [a for a in ops(actions, "issue_body") if n is None or a["number"] == n]


class FakeGh:
    """Board, codex and the two surface issues; comment lists per surface."""

    def __init__(self, board_state, comments=None, fail=None):
        self.board = {"number": BOARD, "body": tick.render_body("board", board_state), "labels": []}
        self.comments = comments or {}
        self.fail = fail or {}
        self.calls = []
        self.repo = "x/y"

    def get(self, path, **kw):
        self.calls.append(("get", path, kw))
        for n in (INBOX, WA):
            if path.endswith(f"/issues/{n}"):
                if n in self.fail:
                    raise ghmod.GitHubError(self.fail[n], "boom", "GET", path)
                return {"number": n, "body": f"body {n}", "labels": []}
        return self.board if path.endswith(f"/issues/{BOARD}") else {"body": "", "labels": [], "workflow_runs": []}

    def get_all(self, path, **kw):
        self.calls.append(("get_all", path, kw))
        for n in (INBOX, WA):
            if path.endswith(f"/issues/{n}/comments"):
                if n in self.fail:
                    raise ghmod.GitHubError(self.fail[n], "boom", "GET", path)
                return list(self.comments.get(n, []))
        return []


def load(gh, c):
    with mock.patch.object(tick.ledger, "read", return_value=[]), \
            mock.patch.dict(os.environ, {"OWNER_LOGIN": OWNER, "APP_SLUG": "lab-app"}):
        return tick.load_snapshot(gh, c, NOW)


class DisabledTest(unittest.TestCase):
    def test_config_flag_is_off(self):
        s = cfg()["surfaces"]
        self.assertIsInstance(s["enabled"], bool)  # PR-A: type, not value (A227)
        self.assertEqual({k: v for k, v in s.items() if k != "enabled"},
                         {"inbox_issue": 265, "assessment_issue": 1195})

    def test_disabled_changes_nothing(self):
        disabled = pre_v3_cfg()  # PR-A: the key is present, the flag is explicitly off
        self.assertFalse(disabled["surfaces"]["enabled"])
        # snapshot: same keys, no surface read
        gh_a, gh_b = FakeGh({}), FakeGh({})
        a, b = load(gh_a, off_cfg()), load(gh_b, disabled)
        self.assertEqual(set(a), set(b))
        self.assertNotIn("surfaces", b)
        self.assertEqual(gh_a.calls, gh_b.calls)
        # decide: identical actions, board and state, even with surface data in the snapshot
        st = {"surfaces": {"inbox": entries.new_state()}}
        snap = lambda: with_surfaces(snapshot(issues=[issue(1)], state=st),  # noqa: E731
                                     surf([raw(5, "New: question role:owner\nhi")], body="x"))
        self.assertEqual(tick.decide(snap(), off_cfg(), NOW), tick.decide(snap(), disabled, NOW))
        plain = snapshot(issues=[issue(1)], state=st)
        self.assertEqual(tick.decide(plain, off_cfg(), NOW), tick.decide(snap(), disabled, NOW))
        _, md, _ = tick.decide(snap(), disabled, NOW)
        self.assertNotIn("Surfaces", md)


class FoldTest(unittest.TestCase):
    def decide(self, snap, **over):
        return tick.decide(snap, on_cfg(**over), NOW)

    def test_malformed_entry_listed_as_unparsed(self):
        snap = with_surfaces(snapshot(), surf([raw(7, "New: banana role:owner")], body="intro"))
        actions, md, st = self.decide(snap)
        inbox = st["surfaces"]["inbox"]
        self.assertEqual(inbox["unparsed_total"], 1)
        self.assertEqual(inbox["unparsed"][0]["id"], 7)
        self.assertEqual(inbox["cursor"], 7)
        [edit] = body_edits(actions, INBOX)
        self.assertIn("### Unparsed", edit["body"])
        self.assertIn("bad kind", edit["body"])

    def test_resolved_without_link_stays_open(self):
        snap = with_surfaces(snapshot(), surf([raw(10, "New: question role:architect\nwhy?", 30),
                                               raw(11, "Update IB-10: resolved", 20)]))
        _, _, st = self.decide(snap)
        inbox = st["surfaces"]["inbox"]
        self.assertIn("10", inbox["open"])
        self.assertEqual(inbox["closed"], [])
        self.assertEqual(inbox["unparsed"][0]["id"], 11)
        # with a link it closes
        snap = with_surfaces(snapshot(state=st), surf([raw(12, "Update IB-10: resolved #900", 5)]))
        _, _, st = self.decide(snap)
        self.assertEqual(st["surfaces"]["inbox"]["open"], {})
        self.assertEqual(st["surfaces"]["inbox"]["closed"][0]["link"], "#900")

    def test_untrusted_author_ignored(self):
        snap = with_surfaces(snapshot(), surf([raw(10, "New: question role:owner\nx", author="stranger")]))
        _, md, st = self.decide(snap)
        self.assertEqual(st["surfaces"]["inbox"]["open"], {})
        self.assertEqual(st["surfaces"]["inbox"]["ignored_untrusted"], 1)

    def test_api_error_shows_scan_failed_not_empty(self):
        prev = entries.fold(entries.new_state(), [raw(10, "New: question role:owner\nkeep me", 60)], "IB",
                            lambda _: True)
        st0 = {"surfaces": {"inbox": json.loads(json.dumps(prev))}}
        # load_snapshot records the failure and reads nothing for that surface
        gh = FakeGh(st0, comments={WA: [raw(20, "New: flag role:lead\nx", issue_n=WA)]}, fail={INBOX: 502})
        snap = load(gh, on_cfg())
        self.assertEqual(snap["surfaces"]["inbox"]["scan"], "failed: HTTP 502")
        self.assertEqual(snap["surfaces"]["assessment"]["scan"], "ok")
        # decide keeps the previous state and says the scan failed
        actions, md, st = tick.decide(snap, on_cfg(), NOW)
        self.assertEqual(st["surfaces"]["inbox"], st0["surfaces"]["inbox"])
        self.assertEqual(body_edits(actions, INBOX), [])
        surf_line = next(line for line in md.splitlines() if line.startswith("**Surfaces:**"))
        self.assertIn("inbox #265: scan failed", surf_line)
        self.assertNotIn("inbox #265: 0", surf_line)
        self.assertIn("IB-10", md)  # the previous open owner entry is still shown
        self.assertIn("assessment #1195: 1 open", surf_line)

    def test_truncated_read_is_a_failed_scan(self):
        class Trunc(FakeGh):
            def get_all(self, path, **kw):
                if path.endswith(f"/issues/{INBOX}/comments"):
                    raise ghmod.TruncatedRead(path, 1000)
                return super().get_all(path, **kw)
        snap = load(Trunc({}), on_cfg())
        self.assertTrue(snap["surfaces"]["inbox"]["scan"].startswith("failed"))
        _, md, _ = tick.decide(snap, on_cfg(), NOW)
        self.assertIn("inbox #265: scan failed", md)

    def test_only_newer_comments_read(self):
        prev = entries.fold(entries.new_state(), [raw(10, "New: question role:owner\nx", 60)], "IB", lambda _: True)
        st0 = {"surfaces": {"inbox": json.loads(json.dumps(prev))}}
        gh = FakeGh(st0)
        load(gh, on_cfg())
        [inbox_call] = [c for c in gh.calls if c[0] == "get_all" and c[1].endswith(f"/issues/{INBOX}/comments")]
        self.assertEqual(inbox_call[2].get("since"), t(60))
        [wa_call] = [c for c in gh.calls if c[0] == "get_all" and c[1].endswith(f"/issues/{WA}/comments")]
        self.assertNotIn("since", wa_call[2])  # no cursor yet: read all
        # the API's `since` includes the cursor comment again: it is not folded twice
        snap = with_surfaces(snapshot(state=st0), surf([raw(10, "New: question role:owner\nx", 60)]))
        _, _, st = tick.decide(snap, on_cfg(), NOW)
        self.assertEqual(st["surfaces"]["inbox"], st0["surfaces"]["inbox"])

    def test_owner_entry_on_board(self):
        snap = with_surfaces(snapshot(), surf([raw(10, "New: question role:owner\nPick a <name> @someone", 30),
                                               raw(11, "New: handoff role:lead\nnot for owner", 20)]),
                             surf([raw(30, "New: flag role:owner\nflag text", 10, issue_n=WA)], number=WA, prefix="WA"))
        _, md, _ = self.decide(snap)
        lines = md.splitlines()
        sec = lines[lines.index("### Needs the owner") + 1:lines.index("### Jobs in flight")]
        self.assertEqual(len(sec), 2)
        self.assertTrue(sec[0].startswith(f"- [IB-10](https://github.com/x/y/issues/{INBOX}#issuecomment-10)"))
        self.assertIn("question", sec[0])
        self.assertNotIn("@", sec[0])
        self.assertNotIn("<", sec[0])
        self.assertTrue(sec[1].startswith("- [WA-30]("))
        self.assertNotIn("IB-11", "\n".join(sec))
        self.assertIn("**Surfaces:** inbox #265: 2 open; assessment #1195: 1 open", md)

    def test_architect_entry_counts_for_wake(self):
        def wakes(comments, st=None):
            snap = with_surfaces(snapshot(state=st or {"architect": {"last_run_at": t(60), "last_dispatch_at": t(90)}}),
                                 surf(comments))
            actions, _, new = self.decide(snap, architect_batch=1)
            return [a["inputs"]["reason"] for a in ops(actions, "dispatch") if a["workflow"] == tick.ARCH_WF], new
        self.assertEqual(wakes([])[0], [])
        reasons, _ = wakes([raw(10, "New: question role:architect\nwhy?", 5)])
        self.assertEqual(reasons, ["batch"])
        # an owner entry is not an Architect item
        self.assertEqual(wakes([raw(10, "New: question role:owner\nwhy?", 5)])[0], [])
        # an entry the Architect already had a run to see does not wake it again
        reasons, _ = wakes([raw(10, "New: question role:architect\nwhy?", 120)])
        self.assertEqual(reasons, [])

    def test_entry_seen_by_dispatch_not_by_run_end(self):
        def wakes(minutes_ago, arch):
            snap = with_surfaces(snapshot(state={"architect": arch}),
                                 surf([raw(10, "New: question role:architect\nwhy?", minutes_ago)]))
            actions, _, new = tick.decide(snap, on_cfg(architect_batch=1), NOW)
            return [a["inputs"]["reason"] for a in ops(actions, "dispatch") if a["workflow"] == tick.ARCH_WF], new
        # posted after the last dispatch but before that run ended: the run's pack never had it, so it wakes
        reasons, new = wakes(60, {"last_dispatch_at": t(90), "last_run_at": t(30)})
        self.assertEqual(reasons, ["batch"])
        self.assertEqual(new["architect"]["last_dispatch_at"], NOW.strftime("%Y-%m-%dT%H:%M:%SZ"))
        # posted before the last dispatch: seen, no wake
        self.assertEqual(wakes(120, {"last_dispatch_at": t(90), "last_run_at": t(30)})[0], [])
        # no dispatch recorded: not seen, whatever last_run_at says
        self.assertEqual(wakes(120, {"last_run_at": t(30)})[0], ["batch"])

    def test_lead_entry_counts_for_lead(self):
        def run(comments, minutes_ago):
            snap = with_surfaces(snapshot(state={"architect": {"last_run_at": t(600)}}),
                                 surf([raw(10, comments, minutes_ago)]))
            actions, _, _ = tick.decide(snap, on_cfg(), NOW)
            return [a["inputs"]["reason"] for a in ops(actions, "dispatch") if a["workflow"] == tick.ARCH_WF]
        # Lead not active (Codex offline): after lead_wait_minutes the Architect takes it
        self.assertEqual(run("New: handoff role:lead\nplease", 50), ["lead"])
        # younger than the wait: not a `lead` wake (a needs/lead item would only count as starved work too)
        self.assertNotIn("lead", run("New: handoff role:lead\nplease", 10))
        with mock.patch.object(tick._Decider, "lead_counts", autospec=True, return_value=False) as lc:
            snap = with_surfaces(snapshot(), surf([raw(10, "New: handoff role:lead\nplease", 10)]))
            tick.decide(snap, on_cfg(), NOW)
        L = lc.call_args[0][1]
        self.assertEqual(len(L), 1)
        self.assertEqual(L[0]["key"], "IB-10")

    def test_body_outside_markers_unchanged(self):
        before, after = "Intro text\n\nmore <!-- other -->\n", "\nTrailing notes\n"
        body = f"{before}{START}\nold table\n{END}{after}"
        snap = with_surfaces(snapshot(), surf([raw(10, "New: question role:owner\nx")], body=body))
        actions, _, st = tick.decide(snap, on_cfg(), NOW)
        [edit] = body_edits(actions, INBOX)
        new = edit["body"]
        self.assertTrue(new.startswith(before + START))
        self.assertTrue(new.endswith(END + after))
        self.assertIn("IB-10", new)
        # markers missing: appended once at the end, the text kept as it was
        snap = with_surfaces(snapshot(), surf(body="Just intro"))
        [edit] = body_edits(tick.decide(snap, on_cfg(), NOW)[0], INBOX)
        self.assertTrue(edit["body"].startswith("Just intro\n\n" + START))
        self.assertEqual(edit["body"].count(START), 1)
        self.assertTrue(edit["body"].endswith(END + "\n"))
        # the appended body is stable on the next pass
        snap = with_surfaces(snapshot(), surf(body=edit["body"]))
        self.assertEqual(body_edits(tick.decide(snap, on_cfg(), NOW)[0], INBOX), [])
        # a stray end marker earlier in the text does not make it append again and again
        stray = f"see {END} here\n{START}\n{entries.render(entries.new_state(), 'IB')}{END}\n"
        snap = with_surfaces(snapshot(), surf(body=stray))
        self.assertEqual(body_edits(tick.decide(snap, on_cfg(), NOW)[0], INBOX), [])

    def test_body_not_rewritten_when_unchanged(self):
        st0 = entries.fold(entries.new_state(), [raw(10, "New: question role:owner\nx", 60)], "IB", lambda _: True)
        body = f"Intro\n{START}\n{entries.render(st0, 'IB')}{END}\n"
        state = {"surfaces": {"inbox": json.loads(json.dumps(st0))}}
        snap = with_surfaces(snapshot(state=state), surf([raw(10, "New: question role:owner\nx", 60)], body=body))
        actions, _, _ = tick.decide(snap, on_cfg(), NOW)
        self.assertEqual(body_edits(actions, INBOX), [])
        # a body that could not be read is never written
        snap = with_surfaces(snapshot(), surf([raw(10, "New: question role:owner\nx")], body=None))
        self.assertEqual(body_edits(tick.decide(snap, on_cfg(), NOW)[0], INBOX), [])

    def test_state_roundtrip_int_ids(self):
        snap = with_surfaces(snapshot(), surf([raw(10, "New: question role:owner\nx", 30)]))
        _, md, st = tick.decide(snap, on_cfg(), NOW)
        # through the board body (JSON): keys become strings, loading turns them back into ints
        body = tick.render_body(md, st)
        loaded = tick.load_surface(tick.read_state(body)["surfaces"]["inbox"])
        self.assertEqual(list(loaded["open"]), [10])
        # an update on the next pass finds the entry by its integer ID
        snap = with_surfaces(snapshot(), surf([raw(11, "Update IB-10: resolved #5", 5)]))
        snap["board"]["body"] = body
        _, _, st2 = tick.decide(snap, on_cfg(), NOW)
        self.assertEqual(st2["surfaces"]["inbox"]["open"], {})
        self.assertEqual(st2["surfaces"]["inbox"]["closed_total"], 1)
        # an unchanged pass leaves the state equal to what was read (no spurious change)
        snap = with_surfaces(snapshot(), surf([]))
        snap["board"]["body"] = body
        _, _, st3 = tick.decide(snap, on_cfg(), NOW)
        self.assertEqual(st3["surfaces"], tick.read_state(body)["surfaces"])
        self.assertEqual(tick.load_surface(None), entries.new_state())

    def test_apply_writes_issue_body(self):
        class G:
            def __init__(self):
                self.patched = []

            def patch(self, path, body):
                self.patched.append((path, body))
        g = G()
        tick.apply_one(g, {"op": "issue_body", "number": INBOX, "body": "B"}, on_cfg())
        self.assertEqual(g.patched, [(f"/repos/{{repo}}/issues/{INBOX}", {"body": "B"})])


if __name__ == "__main__":
    unittest.main()
