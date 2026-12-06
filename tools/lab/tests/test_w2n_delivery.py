# SPDX-License-Identifier: GPL-3.0-only
"""W2n (A216): the pack, apply and Tick agree on delivered items and entry keys (live/fallback)."""
import json
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.dirname(__file__))
import architect_apply as aa  # noqa: E402
import architect_pack as ap  # noqa: E402
import tick  # noqa: E402
from helpers import NOW, cfg, issue, snapshot, t  # noqa: E402
from test_tick_surfaces import INBOX, WA, raw as entry_raw, surf, with_surfaces  # noqa: E402

ENV = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-agent", "GITHUB_REPOSITORY": "o/r"}
LEAD = {"enabled": True, "max_failed_launches": 2, "model": "sonnet", "max_turns": 10, "budget_usd": 1}
SURF = {"enabled": True, "inbox_issue": INBOX, "assessment_issue": WA}
FALLBACK = {"lead": {"failed_launches": 2}}


def conf(**kw):
    return dict(cfg(), board_issue=1, ledger_issue=2, codex_issue=3, lead=LEAD, **kw)


def issue_raw(n, *labels):
    return {"number": n, "title": f"T{n}", "body": "", "labels": [{"name": x} for x in labels],
            "user": {"login": "owner"}, "created_at": t(10)}


class Gh:
    """Board state, open issues, and the entry comments per surface issue."""

    def __init__(self, state=None, issues=(), comments=None, failing=()):
        self.state, self.issues, self.comments, self.failing = state or {}, list(issues), comments or {}, set(failing)
        self.calls, self.repo = [], "o/r"

    def get(self, path, **k):
        if path.endswith("/issues/1"):
            return {"body": tick.render_body("board", self.state), "user": {"login": "owner"}, "labels": []}
        if "/issues/comments/" in path:
            cid = int(path.rsplit("/", 1)[1])
            return {"body": next(c["body"] for cs in self.comments.values() for c in cs if c["id"] == cid)}
        return {"body": "", "user": {"login": "owner"}, "labels": []}

    def get_all(self, path, **k):
        if path.endswith("/issues"):
            return self.issues
        n = int(path.split("/")[-2])
        if n in self.failing:
            raise ap.ghmod.GitHubError(500, "boom")
        return self.comments.get(n, [])

    def post(self, path, body=None):
        self.calls.append(("POST", path, body))
        return {}

    def patch(self, path, body=None):
        self.calls.append(("PATCH", path, body))
        return {}

    def delete(self, path):
        self.calls.append(("DELETE", path))


def run_pack(gh, c, role="architect"):
    with tempfile.TemporaryDirectory() as d, mock.patch.object(ap.ghmod, "GitHub", return_value=gh), \
            mock.patch.object(ap.block, "load_config", return_value=c), \
            mock.patch.object(ap.ledger, "read", return_value=[]), mock.patch.dict(os.environ, ENV):
        ap.main(["--out", d, "--work", d, "--role", role, "--reason", "r"])
        with open(os.path.join(d, "pack", "items.json"), encoding="utf-8") as f:
            return json.load(f)


def run_apply(gh, c, rows, role="architect", live_state=None):
    """Run apply on a pack's items.json; -> the arguments update_board and the ledger got."""
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.join(d, "pack"))
        with open(os.path.join(d, "pack", "items.json"), "w") as f:
            json.dump(rows, f)
        with open(os.path.join(d, "actions.json"), "w") as f:
            json.dump([], f)
        # The board as it is at apply time may differ from the pack's decision: that must not matter.
        gh.state = live_state if live_state is not None else gh.state
        with mock.patch.object(aa.ghmod, "GitHub", return_value=gh), \
                mock.patch.object(aa.block, "load_config", return_value=c), \
                mock.patch.object(aa, "build_ctx", return_value={}), \
                mock.patch.object(aa, "docs_pr", return_value="no doc edits"), \
                mock.patch.object(aa, "update_board") as board, mock.patch.object(aa.ledger, "append") as led, \
                mock.patch.object(aa, "summary"), mock.patch.dict(os.environ, ENV):
            aa.main(["--role", role, "--pack", d, "--lab-out", d, "--work", d,
                     "--usage", os.path.join(d, "usage.json")])
    return board.call_args, led.call_args[0][1]


class FallbackItemsTest(unittest.TestCase):
    def test_fallback_pack_item_survives_apply_even_if_board_reads_live(self):
        c = conf()
        gh = Gh(FALLBACK, [issue_raw(11, "needs/lead"), issue_raw(13, "needs/architect")])
        rows = run_pack(gh, c)
        self.assertEqual([r["number"] for r in rows if "number" in r], [11, 13])
        decision = next(r for r in rows if r.get("pack"))
        self.assertIs(decision["lead_live"], False)
        # Apply sees a live board now (a Lead run succeeded since); the pack's decision still rules.
        board, led = run_apply(gh, c, rows, live_state={"lead": {"failed_launches": 0}})
        self.assertEqual(len(led["seen"]), 2)

    def test_live_pack_drops_the_lead_item_in_apply_too(self):
        c = conf()
        gh = Gh({}, [issue_raw(11, "needs/lead"), issue_raw(13, "needs/architect")])
        rows = run_pack(gh, c)
        self.assertEqual([r["number"] for r in rows if "number" in r], [13])
        _, led = run_apply(gh, c, rows, live_state=FALLBACK)
        self.assertEqual(len(led["seen"]), 1)

    def test_load_items_live_overrides_state(self):
        gh = Gh({}, [issue_raw(11, "needs/lead")])
        self.assertEqual([i["number"] for i in ap.load_items(gh, conf(), "architect", {}, live=False)], [11])
        self.assertEqual(ap.load_items(gh, conf(), "architect", FALLBACK, live=True), [])


def filler(c):
    """Queued tasks up to `queue_low`, so the Lead's own queue wake (W1 QFILL) stays quiet."""
    return [issue(900 + i, status="status/queued") for i in range(c["queue_low"])]


class EntryDeliveryTest(unittest.TestCase):
    def setUp(self):
        env = mock.patch.dict(os.environ, ENV)
        env.start()
        self.addCleanup(env.stop)
        self.c = conf(surfaces=SURF)
        self.comments = {INBOX: [{"id": 10, "user": {"login": "owner"}, "body": "New: handoff role:architect\nplease",
                                  "created_at": t(50), "html_url": "u"}], WA: []}
        self.leadc = {INBOX: [{"id": 11, "user": {"login": "owner"}, "body": "New: handoff role:lead\ngo",
                               "created_at": t(50), "html_url": "u"}], WA: []}

    def tick_state(self, ledger_seen, dispatched):
        """Board state Tick holds after the completion: the apply write, by ledger replay."""
        line = {"_comment_id": 5, "t": t(1), "kind": "architect", "role": "architect", "cost_usd": 1.0,
                "run": "9", "seen": ledger_seen}
        state = {"architect": {"last_run_at": t(300), "dispatched_at": t(5), "last_dispatch_at": dispatched}}
        snap = with_surfaces(snapshot(issues=filler(self.c), state=state, ledger=[line]),
                             surf([entry_raw(10, "New: handoff role:architect\nplease", 50)]))
        return tick.decide(snap, self.c, NOW)

    def test_pack_records_delivered_entry_keys_in_ticks_form(self):
        rows = run_pack(Gh({}, comments=self.comments), self.c)
        decision = next(r for r in rows if r.get("pack"))
        self.assertEqual(decision["entries"], ["IB-10"])  # the Architect's wake keys an entry by its plain id
        lead = next(r for r in run_pack(Gh({}, comments=self.leadc), self.c, "lead") if r.get("pack"))
        self.assertEqual(lead["entries"], [tick.item_key({"entry": True, "key": "IB-11", "title": "go"})])
        self.assertEqual(decision["failed_scans"], [])

    def test_entry_only_dispatch_then_completion_no_second_wake(self):
        gh = Gh({}, comments=self.comments)
        rows = run_pack(gh, self.c)
        board, led = run_apply(gh, self.c, rows)
        self.assertEqual(board[0][3], led["seen"])  # same list written to the board and the ledger
        self.assertEqual(len(led["seen"]), 1)
        self.assertEqual(led["seen"], ["IB-10"])
        actions, _, st = self.tick_state(led["seen"], t(40))
        self.assertEqual([a for a in actions if a["op"] == "dispatch"], [])
        self.assertEqual(st["architect"]["seen"], led["seen"])  # ledger replay keeps the entry key
        self.assertIn(led["seen"][0], st["architect_hist"])

    def test_failed_scan_acknowledges_nothing_and_wakes_again(self):
        gh = Gh({}, comments=self.comments, failing={INBOX})
        rows = run_pack(gh, self.c)
        decision = next(r for r in rows if r.get("pack"))
        self.assertEqual((decision["entries"], decision["failed_scans"]), ([], ["inbox"]))
        board, led = run_apply(gh, self.c, rows)
        self.assertEqual(led["seen"], [])
        self.assertTrue(board[0][6])  # update_board is told to drop the dispatch mark

    def test_update_board_drops_dispatch_mark_only_when_a_scan_failed(self):
        body = tick.render_body("board", {"architect": {"last_dispatch_at": t(5)}})
        for undelivered in (False, True):
            gh = Gh()
            gh.get = lambda path, **k: {"body": body}
            with mock.patch.dict(os.environ, ENV):
                aa.update_board(gh, {"board_issue": 1}, "architect", [], {}, False, undelivered)
            written = tick.read_state(gh.calls[-1][2]["body"])
            self.assertEqual("last_dispatch_at" in written["architect"], not undelivered)

    def test_failed_scan_entry_wakes_architect_after_completion(self):
        state = {"architect": {"last_run_at": t(120), "last_dispatch_at": None, "seen": []}}
        snap = with_surfaces(snapshot(issues=filler(self.c), state=state), surf([entry_raw(10, "New: handoff role:architect\nplease", 600)]))
        actions, _, _ = tick.decide(snap, self.c, NOW)
        self.assertEqual(len([a for a in actions if a["op"] == "dispatch"]), 1)


if __name__ == "__main__":
    unittest.main()
