# SPDX-License-Identifier: GPL-3.0-only
"""0034 §8.1 acceptance, first half (W2k-a, #1262): rows 1a, 2a, 3 and P7, whose code is merged.

Every row runs with the stage's flags ON. `v3_cfg()` below is the fixture config: the shipped config with
`surfaces`, `owner_answers`, `lead` and `merge_check` enabled, plus the two `architect_apply` flags
(`approval_role_marker`, `reviewer_needs_lead`). A green suite with the flags off is not activation evidence.

Rows that an existing test already proves with the flag on are not copied: `existing()` runs the named test
here, so the row fails if that test fails or is renamed. Rows that need the flags together are written here.
The checkpoint and W2n rows are W2k-b (#1236), at the end of the file. Results are in docs/workflow/V3_ACCEPTANCE.md.
"""
import copy
import io
import json
import os
import unittest
from unittest import mock

from helpers import APP, HEAD, NOW, cfg, comment, issue, labels_added, ops, pr, run as ci_run, snapshot, t
import architect_apply as aa
import test_architect_apply as taa
import test_tick_checkpoint as ttc
import test_tick_checkpoint_archive as ttca
import test_tick_merge_check as tmc
import test_w2n_delivery as w2n
import tick

NL = "needs/lead"


def v3_cfg() -> dict:
    c = cfg()
    c["surfaces"] = {"enabled": True, "inbox_issue": 265, "assessment_issue": 1195}
    c["owner_answers"] = {"enabled": True, "close_window_seconds": 120}
    c["lead"] = dict(c["lead"], enabled=True)
    c["merge_check"] = {"enabled": True}
    c["approval_role_marker"] = True
    c["reviewer_needs_lead"] = True
    return c


def existing(case: type, *names: str) -> None:
    """Run existing test methods and require them all to pass (no copy, no skip)."""
    suite = unittest.TestSuite(case(n) for n in names)
    for n in names:
        assert hasattr(case, n), f"{case.__name__}.{n} no longer exists"
    out = io.StringIO()
    result = unittest.TextTestRunner(stream=out, verbosity=0).run(suite)
    if not result.wasSuccessful():
        raise AssertionError(f"{case.__name__} {names} failed:\n{out.getvalue()}")


def _owner(module, name: str) -> type:
    """The TestCase class in `module` that defines test `name`."""
    for obj in vars(module).values():
        if isinstance(obj, type) and issubclass(obj, unittest.TestCase) and name in vars(obj):
            return obj
    raise AssertionError(f"{module.__name__} has no test {name}")


def filler(c):
    """Queued tasks up to `queue_low`, so the Lead's own queue wake (W1 QFILL) stays quiet."""
    return [issue(900 + i, status="status/queued") for i in range(c["queue_low"])]


class Fixture(unittest.TestCase):
    def test_fixture_flags_are_on_and_shipped_config_untouched(self):
        c = v3_cfg()
        for key in ("surfaces", "owner_answers", "lead", "merge_check"):
            self.assertTrue(c[key]["enabled"], key)
        self.assertTrue(c["approval_role_marker"] and c["reviewer_needs_lead"])
        # the fixture copies; it never edits the shipped file (PR-A: type, not value, A227)
        c["lead"]["enabled"] = "mutated"
        self.assertIsNot(c["lead"], cfg()["lead"])
        self.assertIsInstance(cfg()["lead"]["enabled"], bool)


class Row1a(unittest.TestCase):
    """Surfaces: test_tick_surfaces.FoldTest (its on_cfg sets surfaces.enabled)."""

    def test_1a_malformed_entry_listed(self):
        import test_tick_surfaces as m
        existing(m.FoldTest, "test_malformed_entry_listed_as_unparsed")

    def test_1a_resolved_without_link_stays_open(self):
        import test_tick_surfaces as m
        existing(m.FoldTest, "test_resolved_without_link_stays_open")

    def test_1a_api_error_shows_scan_failed_not_empty(self):
        import test_tick_surfaces as m
        existing(m.FoldTest, "test_api_error_shows_scan_failed_not_empty", "test_truncated_read_is_a_failed_scan")

    def test_1a_only_newer_comments_read(self):
        import test_tick_surfaces as m
        existing(m.FoldTest, "test_only_newer_comments_read")


class Row2a(unittest.TestCase):
    """Owner answers: test_tick_owner.OwnerAnswers (its answers_cfg sets owner_answers.enabled)."""

    def test_2a_app_agent_and_on_behalf_comments_are_not_answers(self):
        import test_tick_owner as m
        existing(m.OwnerAnswers, "test_app_posted_comment_is_not_answer", "test_signed_agent_comment_is_not_answer",
                 "test_recorded_on_behalf_is_not_answer")

    def test_2a_close_with_agent_comment_is_not_an_answer(self):
        import test_tick_owner as m
        existing(m.OwnerAnswers, "test_close_with_agent_comment_in_window_is_not_answer")

    def test_2a_null_never_becomes_zero(self):
        """§6.7 ledger fields (A189): an unknown value is null, never 0 (test_ledger, test_ledger_identity)."""
        import test_ledger as a
        import test_ledger_identity as b
        existing(_owner(a, "test_unknown_values_are_null_not_zero"), "test_unknown_values_are_null_not_zero")
        for name in ("test_null_and_zero_preserved", "test_missing_key_and_invalid_values_become_null"):
            existing(_owner(b, name), name)


class Row3Apply(unittest.TestCase):
    """The Lead's apply rules: test_architect_apply.LeadTest (ctx and cfg carry the flags)."""

    def test_3_each_lead_op_accepted(self):
        existing(taa.LeadTest, "test_lead_accepts_each_lead_op", "test_lead_ops_and_signer")

    def test_3_each_architect_only_op_refused(self):
        existing(taa.LeadTest, "test_lead_cannot_remove_needs_architect_or_add_needs_lead",
                 "test_lead_approve_refused_on_needs_architect", "test_lead_approve_refused_on_protected_file")

    def test_3_design_reviewer_may_add_needs_lead_with_flag_on(self):
        a = {"op": "set_labels", "number": 40, "add": [NL], "remove": ["needs/design-review"]}
        ctx = {**taa.LEAD_CTX, "reviewer_needs_lead": v3_cfg()["reviewer_needs_lead"]}
        valid, skipped = aa.validate([a], "reviewer", taa.LEAD_PACK, ctx)
        self.assertEqual((len(valid), skipped), (1, []))
        existing(taa.LeadTest, "test_reviewer_needs_lead_only_with_flag")  # and only with the flag

    def test_3_review_role_cannot_approve(self):
        existing(taa.LeadTest, "test_review_and_reviewer_cannot_approve")


class Row3Merge(unittest.TestCase):
    """Tick's merge decisions with the full v3 fixture config (merge_check on, role marker written)."""

    def decide(self, p, c=None):
        return tmc.decide(c or v3_cfg(), p)

    def test_3_push_after_approval_is_not_merged(self):
        stale = tmc.approved_pr(appr=tmc.approval(sha="bbbbbbb"), approval_carry=False)
        self.assertFalse(ops(self.decide(stale)[0], "merge"))
        self.assertEqual(len(ops(self.decide(tmc.approved_pr())[0], "merge")), 1)  # control: same PR, head approved

    def test_3_protected_file_pr_is_not_merged_in_any_class(self):
        for path in (".github/workflows/x.yml", "AGENTS.md", "docs/roles/LEAD.md", ".claude/settings.json"):
            with self.subTest(class_="architect", path=path):
                actions, md, _ = self.decide(tmc.approved_pr(changed=(path,)))
                self.assertFalse(ops(actions, "merge"))
                self.assertIn("protected path", tmc.nxt(md))
            with self.subTest(class_="lead", path=path):
                actions, md, _ = tmc.decide_lead(v3_cfg(), tmc.lead_pr((path,)))
                self.assertFalse(ops(actions, "merge"))
                self.assertIn("protected path", tmc.nxt(md))
            with self.subTest(class_="lead run docs", path=path):
                actions, _, _ = tmc.decide_lead(v3_cfg(), tmc.lead_pr(("docs/workflow/TASKS.md", path), ref="lead/run-3"))
                self.assertFalse(ops(actions, "merge"))

    def test_3_design_reviewer_still_dispatched_on_needs_design_review(self):
        c = v3_cfg()
        snap = snapshot(issues=[issue(1, "status/review", review="design-gate")] + filler(c),
                        prs=[pr(10, 1, labels=["needs/design-review"])],
                        state={"reviewer": {"last_run_at": t(300)}, "architect": {"last_run_at": t(60)}})
        actions, _, new = tick.decide(snap, c, NOW)
        got = [a["inputs"] for a in ops(actions, "dispatch") if a["inputs"].get("role") == "reviewer"]
        self.assertEqual([(g["role"], g["reason"]) for g in got], [("reviewer", "gate")])
        self.assertFalse([a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "lead"])
        self.assertEqual(new["day"]["reviewer_runs"], 1)


class Row3Model(unittest.TestCase):
    def test_3_opus_chosen_on_each_trigger(self):
        import test_tick_lead_model as m
        existing(m.LeadModelTest, "test_each_trigger_picks_opus", "test_default_is_sonnet",
                 "test_below_threshold_stays_sonnet", "test_pending_verdict_dated_from_status_like_the_pack")


class Row3LedgerFold(unittest.TestCase):
    def test_3_lead_ledger_line_leaves_architect_state_unchanged(self):
        """W2h #1233: lock, seen and sightings unchanged, any order, on replay (cites LeadLedgerFoldTest)."""
        import test_tick_lead_wake as m
        existing(m.LeadLedgerFoldTest, "test_lead_line_leaves_architect_state_alone",
                 "test_order_independent_and_idempotent", "test_later_lead_dispatch_keeps_its_lock",
                 "test_reviewer_and_review_folds_unchanged", "test_no_lead_lines_no_lead_state")


class Row3StaleWake(unittest.TestCase):
    """W2f2 #1239: a PR whose lab/verdict has been pending past `verdict_stuck_minutes`, and nothing else."""

    def stale_pr_snap(self, state, status_ago):
        task = issue(60, status="status/review")
        p = pr(61, 60, runs=[ci_run(status="in_progress", minutes_ago=status_ago)], pushed_minutes_ago=status_ago,
               verdict={"state": "pending", "description": "x", "since": t(status_ago)})
        return snapshot(issues=[task] + filler(v3_cfg()), prs=[p], state=state)

    @staticmethod
    def lead_runs(actions):
        return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "lead"]

    def test_3_stale_pr_verdict_wakes_live_lead_once(self):
        c = v3_cfg()
        stuck = c["verdict_stuck_minutes"]
        arch = {"architect": {"last_run_at": t(60)}}
        # Not yet stale: no run.
        young = tick.decide(self.stale_pr_snap(dict(arch), stuck - 30), c, NOW)[0]
        self.assertEqual(self.lead_runs(young), [])
        # Stale and alone: the live Lead wakes once, the Architect does not.
        actions, _, new = tick.decide(self.stale_pr_snap(dict(arch), stuck + 30), c, NOW)
        self.assertEqual(len(self.lead_runs(actions)), 1)
        self.assertFalse([a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "architect"])
        # A second tick with no change starts no run, with the run still locked ...
        again = tick.decide(self.stale_pr_snap(json.loads(json.dumps(new)), stuck + 30), c, NOW)[0]
        self.assertEqual(self.lead_runs(again), [])
        # ... and after the run has ended and the gap has passed: the same state is not woken twice.
        done = json.loads(json.dumps(new))
        done["lead"]["dispatched_at"], done["lead"]["last_run_at"] = None, t(200)
        later = tick.decide(self.stale_pr_snap(done, stuck + 30), c, NOW)[0]
        self.assertEqual(self.lead_runs(later), [])


class RowP7(unittest.TestCase):
    """P7 on path: `architect_apply` writes the approval, Tick's `merge_check` reads it."""

    def written_approval(self, role, c) -> dict:
        gh = taa.FakeGitHub()
        action = {"op": "approve", "pr": 10, "sha": HEAD, "note": "ok"}
        with mock.patch.object(aa, "et_date", return_value="2026-12-02"):
            aa.apply_action(gh, action, role, [], c)
        method, path, body = gh.calls[0]
        self.assertTrue(path.endswith("/issues/10/comments"), path)
        return {"author": APP, "body": body["body"], "created_at": t(5)}

    def test_p7_architect_apply_approval_is_merged_by_tick(self):
        c = v3_cfg()
        for role in ("architect", "lead"):
            with self.subTest(role=role):
                written = self.written_approval(role, c)
                self.assertIn(f"Lab role: {role}", written["body"])
                p = tmc.approved_pr(appr=written)
                if role == "lead":  # a lead approval merges a `merge: lead` PR, not an architect one
                    actions, _, _ = tmc.decide_lead(c, tmc.lead_pr(("tools/lab/x.py",), appr=written, reviewed=True))
                else:
                    actions, _, _ = tmc.decide(c, p)
                self.assertEqual(len(ops(actions, "merge")), 1, written["body"])

    def test_p7_unmarked_app_approval_is_refused(self):
        c = v3_cfg()
        c["approval_role_marker"] = False  # what an App approval looks like before the marker existed
        unmarked = self.written_approval("architect", c)
        self.assertNotIn("Lab role", unmarked["body"])
        actions, md, _ = tmc.decide(v3_cfg(), tmc.approved_pr(appr=unmarked))
        self.assertFalse(ops(actions, "merge"))
        self.assertIn("merge check: no role-marked approval", tmc.nxt(md))


# ---- W2k-b (#1236): checkpoint rows (owner #1243, A212, A214; W2l #1244/#1267, W2m #1250/#1275) ----

V3_T = ttca.V3
V3_SHA = ttca.SHA


def ck_cfg() -> dict:
    """The v3 fixture config plus the three checkpoints; the last is the `v3` entry with its merge sha."""
    c = dict(v3_cfg(), usage_baseline=None)
    c["usage_checkpoints"] = ttca.cks()
    return c


def ck_tick(lines, state=None, now=NOW):
    return tick.decide(snapshot(issues=[issue(1)], state=state, ledger=lines), ck_cfg(), now)


def ck_recs(new):
    return ttc.recs(new)


def ck_lines():
    """Four runs before the boundary, a crossing run, three after it (two pools, a duplicate, an unknown)."""
    mk = ttca.line
    return [mk(1, "1:1", 280), mk(2, "2:1", 150),
            mk(3, "3:1", 110, dur=1200),                        # crossing: starts before, ends after
            dict(mk(4, "4:1", 50), pool="codex"),
            dict(mk(5, "5:1", 40), pool="chatgpt-subscription"),
            dict(mk(6, "5:1", 39), pool="chatgpt-subscription"),  # replayed line: same event id
            dict(mk(7, "7:1", 30), tokens=None)]                # unknown usage


def ck_archive_posts(actions):
    return ttca.posts(actions)


class RowCheckpoint(unittest.TestCase):
    """Each row runs through `tick.decide` with the v3 fixture config (all stage flags on)."""

    def test_checkpoint_v3_entry_starts_meter_and_archive_carries_sha(self):
        existing(_owner(ttca, "test_one_post_at_the_boundary"), "test_one_post_at_the_boundary",
                 "test_totals_equal_archive_record")
        existing(ttc.CheckpointFoldTest, "test_line_at_boundary_counts_v3")
        actions, _, st = ck_tick(ck_lines())
        self.assertEqual(st["checkpoints"]["v3"]["start"], V3_T)
        posts = ck_archive_posts(actions)
        self.assertEqual(len(posts), 1)
        rec = ttca.parsed(posts[0])
        self.assertEqual((rec["kind"], rec["boundary"], rec["sha"]), ("archive", V3_T, V3_SHA))
        self.assertEqual(st["checkpoint_archive"]["boundary"], V3_T)

    def test_checkpoint_fresh_v3_meter_counts_only_runs_started_after_boundary(self):
        existing(ttc.CheckpointFoldTest, "test_line_at_boundary_counts_v3")
        before = ck_recs(ck_tick(ck_lines()[:3])[2])
        after = ck_recs(ck_tick(ck_lines())[2])
        self.assertEqual(before["v3"]["jobs"], 0)
        self.assertEqual(after["v3"]["jobs"], 3)  # codex, chatgpt (once) and the unknown-usage run
        for name in ("post-879", "plan-1"):  # the earlier totals stop moving once later runs arrive
            self.assertEqual(before[name], after[name], name)

    def test_checkpoint_v3_boundary_replay_crossing_run_counts_where_it_started(self):
        existing(ttc.CheckpointFoldTest, "test_crossing_run_counts_in_earlier_period",
                 "test_late_completion_reconciled_once", "test_replay_deterministic",
                 "test_week_and_day_unchanged")
        crossing = ck_lines()[2]
        plan = ck_recs(ck_tick([crossing])[2])["plan-1"]
        self.assertEqual(plan["jobs"], 1)  # started in plan-1, finished after v3
        self.assertEqual(ck_recs(ck_tick([crossing])[2])["v3"]["jobs"], 0)
        lines = ck_lines()
        whole = ck_tick(lines)[2]
        st = None
        for chunk in (lines[:2], lines[:5], lines):  # replay in growing chunks
            st = ck_tick(chunk, state=st)[2]
        self.assertEqual(ck_recs(st), ck_recs(whole))
        self.assertEqual(ck_recs(ck_tick(lines, state=None)[2]), ck_recs(whole))  # state lost
        without = tick.decide(snapshot(issues=[issue(1)], ledger=lines),
                              dict(ck_cfg(), usage_checkpoints=ttca.cks(v3=False)), NOW)[2]
        self.assertEqual((whole["week"], whole["day"]), (without["week"], without["day"]))

    def test_checkpoint_duplicate_and_replayed_lines_counted_once(self):
        existing(ttc.CheckpointFoldTest, "test_duplicate_event_id_counts_once")
        lines = ck_lines()
        once = ck_recs(ck_tick(lines)[2])
        twice = ck_recs(ck_tick(lines + [dict(lines[3], _comment_id=90), dict(lines[2], _comment_id=91)],
                                state=copy.deepcopy(ck_tick(lines)[2]))[2])
        self.assertEqual(once, twice)
        self.assertEqual(once["v3"]["by_pool"]["chatgpt-subscription"]["jobs"], 1)

    def test_checkpoint_unknown_usage_stays_null_and_is_split_by_pool(self):
        existing(ttc.CheckpointFoldTest, "test_by_pool_and_unknown")
        v3 = ck_recs(ck_tick(ck_lines())[2])["v3"]
        self.assertEqual(sorted(v3["by_pool"]), ["chatgpt-subscription", "claude", "codex"])
        self.assertEqual(v3["by_pool"]["codex"]["jobs"], 1)
        self.assertEqual(v3["by_pool"]["chatgpt-subscription"]["jobs"], 1)
        self.assertEqual(v3["by_pool"]["claude"]["jobs"], 1)  # the unknown-usage line is a claude run
        self.assertEqual(v3["tokens_unreported"], 1)  # counted as unreported, never added as 0 tokens
        self.assertEqual(v3["by_pool"]["claude"]["tokens_unreported"], 1)
        self.assertEqual(v3["tokens"], 30)  # two reported runs of 15; the null run adds nothing
        self.assertNotIn(None, v3["by_pool"])

    def test_checkpoint_archive_posted_once_and_board_links_it(self):
        existing(ttca.ArchiveTest, "test_no_second_post_on_rerun", "test_no_second_post_on_lost_state",
                 "test_late_completion_never_reposts_and_is_counted", "test_board_link_and_live_lines",
                 "test_failed_post_is_undone")
        lines = ck_lines()
        a, md, st = ck_tick(lines)
        self.assertEqual(len(ck_archive_posts(a)), 1)
        self.assertEqual(ck_archive_posts(ck_tick(lines, state=copy.deepcopy(st))[0]), [])  # rerun
        posted = ttca.posted_line(ck_archive_posts(a)[0])
        a2, md2, st2 = ck_tick(lines + [posted], state=st)
        self.assertEqual(ck_archive_posts(a2), [])
        self.assertIn("**Archive (before v3):** https://github.com/", md2)
        self.assertIn("#issuecomment-99", md2)
        lost = ck_tick(lines + [posted], state=None)  # lost state: the posted record is found on the ledger
        self.assertEqual(ck_archive_posts(lost[0]), [])
        late = ttca.line(100, "9:1", 150, dur=300)  # started in plan-1, completed after the archive
        a3, _, st3 = ck_tick(lines + [posted, late], state=st2)
        self.assertEqual(ck_archive_posts(a3), [])
        self.assertEqual(ck_archive_posts(ck_tick(lines + [posted, late], state=st3)[0]), [])


class ArchiveGh:
    """A stateful fake of what a whole Tick pass reads and writes: board body, ledger comments, nothing else.
    `fail_ledger_posts` makes a comment post on the ledger fail with HTTP 500 (the archive post)."""

    def __init__(self, lines):
        self.repo = "o/r"
        self.board = tick.render_body("board", {})
        self.comments = [self._comment(ln["_comment_id"], {k: v for k, v in ln.items() if k != "_comment_id"})
                         for ln in lines]
        self.fail_ledger_posts = False
        self.reads = []  # `since` of each ledger read

    @staticmethod
    def _comment(cid, line):
        return {"id": cid, "user": {"login": f"{os.environ['APP_SLUG']}[bot]"}, "created_at": line.get("t") or t(1),
                "body": "```json\n" + json.dumps(line) + "\n```"}

    def ledger_posts(self):
        return [c for c in self.comments if '"kind":"archive"' in c["body"].replace(" ", "")]

    def get(self, path, **kw):
        if path.endswith(f"/issues/{NBOARD}"):
            return {"number": NBOARD, "body": self.board, "labels": []}
        if "/actions/" in path:
            return {"workflow_runs": []}
        return {"body": "", "labels": []}

    def get_all(self, path, **kw):
        if path.endswith(f"/issues/{NLEDGER}/comments"):
            self.reads.append(kw.get("since"))
            return [c for c in self.comments if not kw.get("since") or c["created_at"] >= kw["since"]]
        return []

    def post(self, path, body=None):
        if path.endswith(f"/issues/{NLEDGER}/comments"):
            if self.fail_ledger_posts:
                raise tick.ghmod.GitHubError(500, "boom", "POST", path)
            cid = 1000 + len(self.comments)
            self.comments.append(self._comment(cid, json.loads(body["body"].split("```json\n")[1].split("\n```")[0])
                                               | {"t": t(0.5)}))
            return {"id": cid}
        return {}

    def patch(self, path, body=None):
        if path.endswith(f"/issues/{NBOARD}"):
            self.board = body["body"]
        return {}

    put = delete = post


def full_pass(gh, c=None):
    """One real pass: load_snapshot (whole ledger read when due), decide, apply, write_board."""
    c = c or ck_cfg()
    snap = tick.load_snapshot(gh, c, NOW)
    actions, md, new = tick.decide(snap, c, NOW)
    results = tick.apply(gh, actions, c)
    tick.write_board(gh, c, snap, md, new, results)
    return actions, tick.read_state(gh.board)


NBOARD, NLEDGER = 855, 856


class ArchiveFullPassTest(unittest.TestCase):
    """A225: the archive rows through `load_snapshot`, not through hand-built snapshots."""

    def setUp(self):
        env = mock.patch.dict(os.environ, {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"})
        env.start()
        self.addCleanup(env.stop)
        for target in ("append",):
            patch = mock.patch.object(tick.ledger, target)
            patch.start()
            self.addCleanup(patch.stop)

    @staticmethod
    def archive_comments(a):
        return [x for x in a if x["op"] == "comment" and x["number"] == NLEDGER]

    def test_checkpoint_archive_lost_state_keeps_cursor_reads_whole_ledger_and_does_not_repost(self):
        gh = ArchiveGh(ttca.LINES)
        a1, st1 = full_pass(gh)
        self.assertEqual(len(self.archive_comments(a1)), 1)
        self.assertEqual(len(gh.ledger_posts()), 1)
        a2, st2 = full_pass(gh)  # the post is now on the ledger: found, recorded, not repeated
        self.assertEqual(self.archive_comments(a2), [])
        self.assertEqual(st2["checkpoint_archive"]["comment_id"], gh.ledger_posts()[0]["id"])
        # Lose the archive state but keep the ledger cursor.
        lost = {k: v for k, v in st2.items() if k != "checkpoint_archive"}
        self.assertTrue(lost.get("ledger_cursor"))
        gh.board = tick.render_body("board", lost)
        gh.reads.clear()
        a3, st3 = full_pass(gh)
        self.assertIn(None, gh.reads)  # load_snapshot read the whole ledger, not just the recent window
        self.assertEqual(self.archive_comments(a3), [])
        self.assertEqual(len(gh.ledger_posts()), 1)
        self.assertEqual(st3["checkpoint_archive"]["comment_id"], gh.ledger_posts()[0]["id"])

    def test_checkpoint_archive_failed_post_clears_state_shows_retry_and_posts_once_next_pass(self):
        gh = ArchiveGh(ttca.LINES)
        gh.fail_ledger_posts = True
        a1, st1 = full_pass(gh)
        self.assertEqual(len(self.archive_comments(a1)), 1)  # attempted ...
        self.assertEqual(gh.ledger_posts(), [])  # ... and failed
        self.assertNotIn("checkpoint_archive", st1)  # the persisted state does not claim a post
        self.assertIn("pre-v3 archive: post failed", gh.board)
        self.assertIn("will retry next tick", gh.board)
        gh.fail_ledger_posts = False
        a2, st2 = full_pass(gh)
        self.assertEqual(len(self.archive_comments(a2)), 1)
        self.assertEqual(len(gh.ledger_posts()), 1)
        a3, st3 = full_pass(gh)
        self.assertEqual(self.archive_comments(a3), [])
        self.assertEqual(len(gh.ledger_posts()), 1)  # exactly one in total
        self.assertEqual(st3["checkpoint_archive"]["comment_id"], gh.ledger_posts()[0]["id"])


# ---- W2k-b (#1236): W2n delivery rows (A216; W2n #1255/#1264) ----

class RowW2n(unittest.TestCase):
    """Pack, apply and Tick together, with the v3 fixture flags on (`surfaces`, `lead`)."""

    def setUp(self):
        env = mock.patch.dict(os.environ, w2n.ENV)
        env.start()
        self.addCleanup(env.stop)
        self.c = dict(v3_cfg(), board_issue=1, ledger_issue=2, codex_issue=3, lead=w2n.LEAD, surfaces=w2n.SURF)
        self.inbox = w2n.INBOX

    def entry(self, cid, role):
        return {"id": cid, "user": {"login": "owner"}, "body": f"New: handoff role:{role}\nplease",
                "created_at": t(50), "html_url": "u"}

    def test_w2n_two_failed_lead_launches_fallback_pack_and_apply_agree(self):
        existing(w2n.FallbackItemsTest, "test_fallback_pack_item_survives_apply_even_if_board_reads_live",
                 "test_live_pack_drops_the_lead_item_in_apply_too", "test_load_items_live_overrides_state")
        gh = w2n.Gh(w2n.FALLBACK, [w2n.issue_raw(11, NL), w2n.issue_raw(13, "needs/architect")],
                    comments={self.inbox: [self.entry(10, "lead")], w2n.WA: []})
        rows = w2n.run_pack(gh, self.c)
        decision = next(r for r in rows if r.get("pack"))
        self.assertIs(decision["lead_live"], False)
        self.assertEqual([r["number"] for r in rows if "number" in r], [11, 13])  # needs/lead carried
        self.assertEqual(len(decision["entries"]), 1)  # the role:lead entry is carried too
        # Apply sees a live board now; the pack's fallback decision still rules and re-derives the same set.
        _, led = w2n.run_apply(gh, self.c, rows, live_state={"lead": {"failed_launches": 0}})
        self.assertEqual(len(led["seen"]), 3)
        self.assertIn(decision["entries"][0], led["seen"])

    def test_w2n_entry_only_dispatch_pack_apply_next_tick_no_second_wake(self):
        existing(w2n.EntryDeliveryTest, "test_pack_records_delivered_entry_keys_in_ticks_form",
                 "test_entry_only_dispatch_then_completion_no_second_wake")
        case = w2n.EntryDeliveryTest("test_entry_only_dispatch_then_completion_no_second_wake")
        case.c = self.c
        gh = w2n.Gh({}, comments={self.inbox: [self.entry(10, "architect")], w2n.WA: []})
        rows = w2n.run_pack(gh, self.c)
        board, led = w2n.run_apply(gh, self.c, rows)
        self.assertEqual(led["seen"], ["IB-10"])
        self.assertEqual(board[0][3], led["seen"])
        actions, _, st = case.tick_state(led["seen"], t(40))
        self.assertEqual([a for a in actions if a["op"] == "dispatch"], [])
        self.assertEqual(st["architect"]["seen"], ["IB-10"])  # the delivered key stays in `seen`

    def test_w2n_failed_scan_not_delivered_then_wakes_after_a_good_scan(self):
        """One run, start to finish: the inbox scan fails, the assessment scan delivers a different entry."""
        existing(w2n.EntryDeliveryTest, "test_failed_scan_acknowledges_nothing_and_wakes_again",
                 "test_update_board_drops_dispatch_mark_only_when_a_scan_failed",
                 "test_failed_scan_entry_wakes_architect_after_completion")
        wa_entry = {**self.entry(20, "architect"), "body": "New: handoff role:architect\nassessment"}
        ib_entry = self.entry(10, "lead")  # the inbox entry is for the Lead
        gh = w2n.Gh({}, comments={self.inbox: [ib_entry], w2n.WA: [wa_entry]}, failing={self.inbox})
        rows = w2n.run_pack(gh, self.c)
        decision = next(r for r in rows if r.get("pack"))
        self.assertEqual((decision["entries"], decision["failed_scans"]), (["WA-20"], ["inbox"]))
        board, led = w2n.run_apply(gh, self.c, rows)
        self.assertEqual(led["seen"], ["WA-20"])  # only the entry that was really read is delivered
        self.assertTrue(board[0][6])  # and the dispatch mark is dropped (something was not delivered)
        line = {"_comment_id": 5, "t": t(1), "kind": "architect", "role": "architect", "cost_usd": 1.0,
                "run": "9", "seen": led["seen"]}

        def full_tick(state):
            snap = snapshot(issues=filler(self.c), state=state, ledger=[line])
            with mock.patch.object(tick.ledger, "read", return_value=[line]):
                snap["surfaces"] = tick._read_surfaces(gh, self.c, state)
            return tick.decide(snap, self.c, NOW)

        def woken(actions):
            return sorted(a["inputs"]["role"] for a in actions if a["op"] == "dispatch")

        arch = {"architect": {"last_run_at": t(300), "dispatched_at": t(5), "last_dispatch_at": t(40)}}
        # A full Tick after completion, the inbox still failing: nothing is woken, the delivered key stays seen.
        actions, _, st = full_tick(arch)
        self.assertEqual(woken(actions), [])
        self.assertEqual(st["architect"]["seen"], ["WA-20"])
        # The inbox scan recovers: the Lead is woken for IB-10; the architect is not woken for WA-20 again.
        gh.failing = set()
        actions, _, st = full_tick(json.loads(json.dumps(st)))
        self.assertEqual(woken(actions), ["lead"])
        self.assertIn("WA-20", st["architect"]["seen"])
        # And once that run is in flight, nothing is woken a second time for either key.
        actions, _, st = full_tick(json.loads(json.dumps(st)))
        self.assertEqual(woken(actions), [])


if __name__ == "__main__":
    unittest.main()
