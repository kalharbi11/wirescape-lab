# SPDX-License-Identifier: GPL-3.0-only
"""W2m (0034 §6.7): Tick posts one archive record of the pre-v3 checkpoints on the ledger and links it."""
import copy
import json
import unittest

from helpers import NOW, issue, snapshot, t
import ledger
import tick

V3 = t(100)
SHA = "b" * 40


def line(cid, eid, start_mins, dur=0):
    ln = {"_comment_id": cid, "v": 2, "event_id": eid, "kind": "job", "role": "builder", "issue": 3,
          "t": tick.iso(NOW - tick.timedelta(minutes=start_mins) + tick.timedelta(seconds=dur)),
          "tokens": {"input": 10, "output": 5}, "cost_usd": 1.0, "pool": "claude"}
    if dur:
        ln["duration"] = dur
    return ln


def cks(v3=True):
    out = [{"name": "post-879", "t": t(300)}, {"name": "plan-1", "t": t(200)}]
    if v3:
        out.append({"name": "v3", "t": V3, "sha": SHA})
    return out


def run(lines, state=None, checkpoints=None, now=NOW):
    cfg = dict(tick.block.load_config(), usage_baseline=None,
               usage_checkpoints=cks() if checkpoints is None else checkpoints)
    return tick.decide(snapshot(issues=[issue(1)], state=state, ledger=lines), cfg, now)


def posts(actions):
    return [a for a in actions if a["op"] == "comment" and a["number"] == tick.block.load_config()["ledger_issue"]]


def parsed(action):
    return json.loads(action["body"].split("```json\n")[1].split("\n```")[0])


LINES = [line(1, "1:1", 280), line(2, "2:1", 250), line(3, "3:1", 150), line(4, "4:1", 50)]


def posted_line(action, cid=99):
    return {**parsed(action), "_comment_id": cid}


class ArchiveTest(unittest.TestCase):
    def test_no_v3_entry_changes_nothing(self):
        a, md, st = run(LINES, checkpoints=cks(v3=False))
        self.assertEqual(posts(a), [])
        self.assertNotIn("checkpoint_archive", st)
        self.assertNotIn("Archive", md)
        self.assertIn("Since post-879", md)

    def test_before_the_boundary_nothing(self):
        a, md, st = run(LINES, checkpoints=[*cks(v3=False), {"name": "v3", "t": t(-10), "sha": SHA}])
        self.assertEqual(posts(a), [])
        self.assertNotIn("checkpoint_archive", st)

    def test_one_post_at_the_boundary(self):
        a, md, st = run(LINES)
        self.assertEqual(len(posts(a)), 1)
        rec = parsed(posts(a)[0])
        self.assertEqual(rec["kind"], "archive")
        self.assertEqual(rec["boundary"], V3)
        self.assertEqual(rec["sha"], SHA)
        self.assertEqual(st["checkpoint_archive"]["boundary"], V3)
        self.assertIsNone(st["checkpoint_archive"]["comment_id"])

    def test_totals_equal_archive_record(self):
        a, _, st = run(LINES)
        cps = st["checkpoints"]
        periods = [("post-879", cps["post-879"]["start"]), ("plan-1", cps["plan-1"]["start"])]
        totals = {w: {k: v for k, v in cps[n].items() if k != "meter_scanned"} for n, w in periods}
        want = {"kind": "archive", **ledger.archive_record(periods, totals, V3), "sha": SHA}
        self.assertEqual(parsed(posts(a)[0]), want)
        self.assertEqual([c["totals"]["jobs"] for c in want["checkpoints"]], [3, 1])

    def test_no_second_post_on_rerun(self):
        a, _, st = run(LINES)
        again = run(LINES, state=copy.deepcopy(st))
        self.assertEqual(posts(again[0]), [])
        found = run([*LINES, posted_line(posts(a)[0])], state=st)
        self.assertEqual(posts(found[0]), [])
        self.assertEqual(found[2]["checkpoint_archive"]["comment_id"], 99)
        self.assertEqual(posts(run([*LINES, posted_line(posts(a)[0])], state=found[2])[0]), [])

    def test_no_second_post_on_lost_state(self):
        a, _, _ = run(LINES)
        a2, md, st = run([*LINES, posted_line(posts(a)[0])], state=None)
        self.assertEqual(posts(a2), [])
        self.assertEqual(st["checkpoint_archive"]["comment_id"], 99)
        self.assertIn("**Archive (before v3):**", md)

    def test_board_link_and_live_lines(self):
        a, _, st = run(LINES)
        _, md, st = run([*LINES, posted_line(posts(a)[0])], state=st)
        self.assertIn("**Archive (before v3):** https://github.com/", md)
        self.assertIn("#issuecomment-99", md)
        self.assertNotIn("Since post-879", md)
        self.assertNotIn("Since plan-1", md)
        self.assertIn("Since v3", md)
        self.assertNotIn("late lines", md)

    def test_late_completion_never_reposts_and_is_counted(self):
        a, _, st = run(LINES)
        arch = posted_line(posts(a)[0])
        _, _, st = run([*LINES, arch], state=st)
        late = line(100, "9:1", 150, dur=300)  # started in plan-1, completed after the archive
        a3, md, st3 = run([*LINES, arch, late], state=st)
        self.assertEqual(posts(a3), [])
        self.assertEqual(st3["checkpoints"]["plan-1"]["jobs"], 2)
        self.assertIn("archived totals exclude 1 late lines", md)
        a4, _, _ = run([*LINES, arch, late], state=st3)
        self.assertEqual(posts(a4), [])

    def test_failed_post_is_undone(self):
        a, _, st = run(LINES)
        err = [(x, "HTTP 500" if x["op"] == "comment" else None) for x in a]
        tick.reconcile_dispatches(None, tick.block.load_config(), st, err)
        self.assertNotIn("checkpoint_archive", st)


if __name__ == "__main__":
    unittest.main()
