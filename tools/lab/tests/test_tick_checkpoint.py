# SPDX-License-Identifier: GPL-3.0-only
"""W2l (0034 §6.7, §8.2): the fold attributes each run by its start at the `v3` checkpoint."""
import copy
import hashlib
import json
import unittest

from helpers import NOW, issue, snapshot, t
import tick

V3 = t(100)  # the cutover merge


def line(cid, eid, start_mins, dur=0, **over):
    """A v2 job line that started `start_mins` ago and ran `dur` seconds (so it completed at start + dur)."""
    ln = {"_comment_id": cid, "v": 2, "event_id": eid, "kind": "job", "role": "builder", "issue": 3,
          "t": tick.iso(NOW - tick.timedelta(minutes=start_mins) + tick.timedelta(seconds=dur)),
          "tokens": {"input": 10, "output": 5}, "cost_usd": 1.0, "pool": "claude"}
    if dur:
        ln["duration"] = dur
    ln.update(over)
    return ln


def cks(v3=True):
    out = [{"name": "post-879", "t": t(300)}]
    if v3:
        out.append({"name": "v3", "t": V3})
    return out


def fold(lines, state=None, checkpoints=None):
    cfg = dict(tick.block.load_config(), usage_baseline=None,
               usage_checkpoints=cks() if checkpoints is None else checkpoints)
    snap = snapshot(issues=[issue(1)], state=state, ledger=lines)
    return tick.decide(snap, cfg, NOW)


def recs(new):
    """The checkpoint records, without `meter_scanned` (existing bookkeeping: set one pass after a backfill)."""
    return {n: {k: v for k, v in r.items() if k != "meter_scanned"} for n, r in new["checkpoints"].items()}


class CheckpointFoldTest(unittest.TestCase):
    def test_no_v3_entry_is_byte_identical(self):
        lines = [line(1, "1:1", 250), line(2, "2:1", 120, dur=60, pool="codex"), line(3, "3:1", 30),
                 line(4, "3:1", 29), line(5, "4:1", 20, tokens=None, pool=None),
                 {"_comment_id": 6, "t": t(10), "kind": "job", "role": "builder", "tokens": {"input": 1}}]
        out = fold(lines, checkpoints=cks(v3=False))
        blob = json.dumps(out, sort_keys=True, default=str)
        self.assertNotIn("by_pool", blob)
        self.assertNotIn("unattributed", blob)
        self.assertEqual(hashlib.sha256(blob.encode()).hexdigest(), GOLDEN)

    def test_crossing_run_counts_in_earlier_period(self):
        # started 110 min ago (before v3 at 100), completed 90 min ago (after it)
        new = fold([line(1, "1:1", 110, dur=1200)])[2]
        self.assertEqual(recs(new)["post-879"]["jobs"], 1)
        self.assertEqual(recs(new)["v3"]["jobs"], 0)
        self.assertEqual(recs(new)["v3"]["by_pool"], {})

    def test_line_at_boundary_counts_v3(self):
        new = fold([line(1, "1:1", 100)])[2]
        self.assertEqual((recs(new)["post-879"]["jobs"], recs(new)["v3"]["jobs"]), (0, 1))

    def test_line_without_start_is_unattributed(self):
        bad = line(1, "1:1", 10, t="garbage")
        new = fold([bad, line(2, "2:1", 10)])[2]
        self.assertEqual(recs(new)["v3"]["unattributed"], 1)
        self.assertEqual((recs(new)["v3"]["jobs"], recs(new)["post-879"]["jobs"]), (1, 0))

    def test_late_completion_reconciled_once(self):
        crossing = line(2, "2:1", 110, dur=1200)
        first = fold([line(1, "1:1", 50)])[2]
        again = fold([line(1, "1:1", 50), crossing], state=first)[2]
        self.assertEqual((recs(again)["post-879"]["jobs"], recs(again)["v3"]["jobs"]), (1, 1))
        # the same line posted twice, and a later Tick, change nothing
        twice = fold([line(1, "1:1", 50), crossing, dict(crossing, _comment_id=3)], state=again)[2]
        self.assertEqual(recs(twice), recs(again))

    def test_replay_deterministic(self):
        lines = [line(1, "1:1", 250), line(2, "2:1", 110, dur=1200), line(3, "3:1", 60),
                 line(4, "4:1", 50, pool=None), line(5, "5:1", 40, tokens=None, pool="codex"),
                 line(6, "5:1", 39, tokens=None, pool="codex"), line(7, "7:1", 30, t="bad")]
        whole = recs(fold(lines)[2])
        st = None
        for chunk in (lines[:2], lines[:5], lines):
            st = fold(chunk, state=st)[2]
        self.assertEqual(recs(st), whole)
        lost = fold(lines, state=None)[2]  # state lost: replay from empty
        self.assertEqual(recs(lost), whole)
        again = fold(lines, state=copy.deepcopy(st))[2]  # same lines, kept state
        self.assertEqual(recs(again), whole)

    def test_duplicate_event_id_counts_once(self):
        new = fold([line(1, "1:1", 50), line(2, "1:1", 50)])[2]
        self.assertEqual(recs(new)["v3"]["jobs"], 1)
        self.assertEqual(recs(new)["v3"]["tokens"], 15)

    def test_by_pool_and_unknown(self):
        lines = [line(1, "1:1", 50), line(2, "2:1", 50, pool="codex"), line(3, "3:1", 50, pool=None, tokens=None),
                 line(4, "4:1", 50, pool=None), line(5, "5:1", 50, pool="codex", tokens=None)]
        for ln in lines[3:4]:
            del ln["pool"]  # missing, not null
        v3 = recs(fold(lines)[2])["v3"]
        self.assertEqual(v3["by_pool"]["claude"], {"jobs": 1, "tokens": 15, "output": 5, "cache_read": 0})
        self.assertEqual(v3["by_pool"]["codex"], {"jobs": 2, "tokens": 15, "output": 5, "cache_read": 0,
                                                  "tokens_unreported": 1})
        self.assertEqual(v3["by_pool"]["unknown"], {"jobs": 2, "tokens": 15, "output": 5, "cache_read": 0,
                                                    "tokens_unreported": 1})
        self.assertEqual(v3["tokens_unreported"], 2)
        self.assertNotIn(None, v3["by_pool"])
        self.assertNotIn("0", v3["by_pool"])

    def test_week_and_day_unchanged(self):
        lines = [line(1, "1:1", 250), line(2, "2:1", 110, dur=1200), line(3, "3:1", 60), line(4, "4:1", 30, t="bad")]
        with_v3 = fold(lines)[2]
        without = fold(lines, checkpoints=cks(v3=False))[2]
        self.assertEqual(with_v3["week"], without["week"])
        self.assertEqual(with_v3["day"], without["day"])
        self.assertEqual(recs(with_v3)["post-879"]["jobs"], 2)  # while the week still counts by event time


GOLDEN = "339ff7c7a159d5a8fc140f66a07d8c00390d3ff9fa917787475b363f06584185"  # from tick.py before W2l

if __name__ == "__main__":
    unittest.main()
