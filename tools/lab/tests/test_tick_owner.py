# SPDX-License-Identifier: GPL-3.0-only
"""W1b (0034 Stage 2a and Stage 1b): owner answers by section 6.2 behind `owner_answers.enabled`, and the
shadow reader log behind `snapshot_shadow.enabled`. Both default off."""
import io
import os
import unittest
from contextlib import redirect_stdout
from unittest import mock

from helpers import APP, BOARD, NOW, OWNER, cfg, comment, issue, labels_added, pre_v3_cfg, snapshot, t
import tick

QUESTION = "Owner question: keep the old cap or raise it?"
SIGNED = "Raised it.\n\nSigned: claude-architect, 2026-12-02"
ON_BEHALF = "Recorded on behalf of the owner: raise it."


def answers_cfg(enabled=True) -> dict:
    c = cfg()
    c["owner_answers"] = {"enabled": enabled, "close_window_seconds": 120}
    return c


def shadow_cfg(every=6) -> dict:
    c = cfg()
    c["snapshot_shadow"] = {"enabled": True, "every_n_ticks": every}
    return c


def owner_comment(body, minutes_ago=5, app=None) -> dict:
    return {**comment(body, minutes_ago, OWNER), "performed_via_github_app": app}


def gate_item(answer: dict, question=True) -> dict:
    """An item waiting for the owner, an `Owner question:` from Tick, then `answer` as its last comment."""
    found = ([comment(QUESTION, 50)] if question else []) + [answer]
    return issue(1, None, labels=["needs/owner"], label_since={"needs/owner": t(60)}, comments=found,
                 last_comment={"author": answer["author"], "created_at": answer["created_at"],
                               "performed_via_github_app": answer.get("performed_via_github_app")})


def answered(item, c) -> bool:
    actions = tick.decide(snapshot(issues=[item]), c, NOW)[0]
    return "needs/architect" in labels_added(actions, 1)


def flag_state() -> dict:
    return {"flags": {"queue_exhausted": True}, "queue_exhausted_since": t(120)}


def close_rec(close_minutes_ago=10, comments=(), actor=OWNER) -> dict:
    return {"number": 50, "closed_at": t(close_minutes_ago), "closed_by": actor, "close_actor": actor,
            "close_at": t(close_minutes_ago), "performed_via_github_app": None, "comments": list(comments)}


def flag_after(rec, c) -> bool:
    snap = snapshot(state=flag_state())
    snap["owner_closed"] = [rec]
    return tick.decide(snap, c, NOW)[2]["flags"]["queue_exhausted"]


class OwnerAnswers(unittest.TestCase):
    def test_disabled_changes_nothing(self):
        off, absent = answers_cfg(False), cfg()
        absent.pop("owner_answers", None)
        self.assertIsInstance(cfg()["owner_answers"]["enabled"], bool)  # PR-A: type, not value (A227)
        for c in (owner_comment("ok", app="claude"), owner_comment(SIGNED), owner_comment(ON_BEHALF)):
            item = gate_item(c, question=False)
            self.assertTrue(answered(item, off))  # the login alone, as before
            self.assertEqual(tick.decide(snapshot(issues=[item]), off, NOW),
                             tick.decide(snapshot(issues=[item]), absent, NOW))
        rec = close_rec(comments=[owner_comment(SIGNED, 10.5)])
        self.assertFalse(flag_after(rec, off))

    def test_app_posted_comment_is_not_answer(self):
        for app in ("claude", "chatgpt-codex-connector"):
            self.assertFalse(answered(gate_item(owner_comment("Raise it.", app=app)), answers_cfg()), app)

    def test_signed_agent_comment_is_not_answer(self):
        self.assertFalse(answered(gate_item(owner_comment(SIGNED)), answers_cfg()))

    def test_recorded_on_behalf_is_not_answer(self):
        self.assertFalse(answered(gate_item(owner_comment(ON_BEHALF)), answers_cfg()))

    def test_generated_prefix_is_not_answer(self):
        self.assertFalse(answered(gate_item(owner_comment("Changes requested: no")), answers_cfg()))

    def test_typed_comment_answers_open_owner_question(self):
        c = answers_cfg()
        actions = tick.decide(snapshot(issues=[gate_item(owner_comment("Raise it."))]), c, NOW)[0]
        self.assertIn("needs/architect", labels_added(actions, 1))
        self.assertIn({"op": "remove_label", "number": 1, "label": "needs/owner"}, actions)
        self.assertFalse(answered(gate_item(owner_comment("Raise it."), question=False), c))  # no open question
        item = gate_item(owner_comment("Raise it."))
        item["comments"].insert(1, owner_comment("first answer", 30))  # the question was answered already
        self.assertFalse(answered(item, c))

    def body_item(self, answer, author=APP, body=QUESTION):
        item = gate_item(answer, question=False)
        item.update(body=body, author=author, created_at=t(50))
        return item

    def test_owner_reply_answers_question_in_issue_body(self):
        item = self.body_item(owner_comment("Raise it."))
        actions = tick.decide(snapshot(issues=[item]), answers_cfg(), NOW)[0]
        self.assertIn("needs/architect", labels_added(actions, 1))
        # answered once already: the next typed comment has no open question
        item["comments"].insert(0, owner_comment("first answer", 30))
        self.assertFalse(answered(item, answers_cfg()))

    def test_body_question_by_untrusted_author_does_not_count(self):
        item = self.body_item(owner_comment("Raise it."), author="stranger")
        self.assertFalse(answered(item, answers_cfg()))

    def test_signed_reply_to_body_question_is_not_an_answer(self):
        self.assertFalse(answered(self.body_item(owner_comment(SIGNED)), answers_cfg()))
        self.assertFalse(answered(self.body_item(owner_comment("Raise it.", app="claude")), answers_cfg()))

    def test_flag_off_unchanged_for_body_question(self):
        off = answers_cfg(False)
        for c in (owner_comment("Raise it."), owner_comment(SIGNED)):
            self.assertTrue(answered(self.body_item(c), off))  # the login alone, as before
            self.assertEqual(tick.decide(snapshot(issues=[self.body_item(c)]), off, NOW),
                             tick.decide(snapshot(issues=[self.body_item(c, body="plain")]), off, NOW))

    def test_typed_comment_clears_queue_flag(self):
        snap = snapshot(issues=[gate_item(owner_comment("Raise it."))], state=flag_state())
        self.assertFalse(tick.decide(snap, answers_cfg(), NOW)[2]["flags"]["queue_exhausted"])
        snap = snapshot(issues=[gate_item(owner_comment("Raise it.", app="claude"))], state=flag_state())
        self.assertTrue(tick.decide(snap, answers_cfg(), NOW)[2]["flags"]["queue_exhausted"])

    def test_close_with_agent_comment_in_window_is_not_answer(self):
        c = answers_cfg()
        for agent in (owner_comment("Done.", 10.5, app="chatgpt-codex-connector"), owner_comment(SIGNED, 9.5)):
            self.assertTrue(flag_after(close_rec(comments=[agent]), c))
        # outside the window, an agent comment does not count against the close
        self.assertFalse(flag_after(close_rec(comments=[owner_comment(SIGNED, 20)]), c))
        # a record without its close event is not an answer
        rec = close_rec()
        rec["close_at"] = None
        self.assertTrue(flag_after(rec, c))

    def test_bare_close_is_answer(self):
        self.assertFalse(flag_after(close_rec(), answers_cfg()))
        self.assertTrue(flag_after(close_rec(actor="someone"), answers_cfg()))

    def test_snapshot_keeps_app_field(self):
        events = [{"event": "commented", "user": {"login": OWNER}, "body": "hi", "created_at": t(12),
                   "performed_via_github_app": {"slug": "claude"}},
                  {"event": "closed", "actor": {"login": OWNER}, "created_at": t(11),
                   "performed_via_github_app": None}]
        with mock.patch.object(tick.ghmod, "is_trusted", return_value=True):
            since, found, last, _ = tick._timeline(None, 1, events[:1])
        self.assertEqual(found[0]["performed_via_github_app"], "claude")
        self.assertEqual(last["performed_via_github_app"], "claude")

        class GH:
            def get_all(self, path, **kw):
                if path.endswith("/timeline"):
                    return events
                return [{"number": 50, "closed_at": t(11)}] if kw.get("labels") == "needs/owner" else []

            def get(self, path, **kw):
                return {"closed_by": {"login": OWNER}}

        rec = tick._owner_closed(GH(), t(60), OWNER)[0]
        self.assertEqual((rec["close_actor"], rec["close_at"], rec["performed_via_github_app"]), (OWNER, t(11), None))
        self.assertEqual([x["performed_via_github_app"] for x in rec["comments"]], ["claude"])


def raw_issue(n, labels=("status/ready",), author=OWNER) -> dict:
    return {"number": n, "title": f"Task {n}", "body": "", "labels": list(labels), "author": author,
            "updated_at": t(60), "is_pr": False, "label_since": {}, "comments": []}


class ShadowReader(unittest.TestCase):
    ENV = {"OWNER_LOGIN": OWNER, "APP_SLUG": APP[:-len("[bot]")]}

    def old(self) -> dict:
        return snapshot(issues=[issue(40)])

    def read(self, raw, tick_id=12, c=None):
        with mock.patch.dict(os.environ, self.ENV), mock.patch.object(tick.snapmod, "fetch", return_value=raw):
            return tick.shadow_read(None, c or shadow_cfg(), self.old(), NOW, tick_id)

    def test_shadow_logs_differences_and_never_acts(self):
        raw = {"scan": {}, "issues": [raw_issue(40), raw_issue(41)], "prs": [], "runs": [], "codex_line": ""}
        got = self.read(raw)
        self.assertEqual(got["lines"], ["issue #41: open only in new"])
        self.assertEqual(got["n"], 1)
        self.assertIsNone(self.read(raw, tick_id=13))  # not this pass
        self.assertIsNone(self.read(raw, c=cfg()))  # flag off (the default)
        c = shadow_cfg()
        snap = self.old()
        plain = tick.decide(snap, c, NOW)
        snap["shadow"] = got
        actions, md, state = tick.decide(snap, c, NOW)
        self.assertEqual(actions, plain[0])
        self.assertIn("Shadow: 1 differences (tick 12)", md)
        self.assertEqual(state["shadow"], {"tick": 12, "n": 1, "not_compared": []})
        # main prints the lines to the job log and decides the same actions
        with mock.patch.dict(os.environ, {**self.ENV, "GITHUB_RUN_NUMBER": "12"}), \
                mock.patch.object(tick.ghmod, "GitHub"), \
                mock.patch.object(tick, "load_snapshot", return_value=self.old()), \
                mock.patch.object(tick.block, "load_config", return_value=c), \
                mock.patch.object(tick.snapmod, "fetch", return_value=raw), \
                redirect_stdout(io.StringIO()) as out:
            tick.main(["--mode", "dry-run"])
        self.assertIn("Shadow: issue #41: open only in new", out.getvalue())

    def test_shadow_failed_section_not_compared(self):
        raw = {"scan": {"issues": "failed: HTTP 502"}, "issues": [], "prs": [], "runs": [], "codex_line": ""}
        got = self.read(raw)
        self.assertEqual(got["lines"], ["issues: not compared (failed: HTTP 502)"])
        self.assertEqual(got["not_compared"], ["issues"])
        snap = self.old()
        snap["shadow"] = got
        md = tick.decide(snap, shadow_cfg(), NOW)[1]
        self.assertIn("Shadow: 0 differences (tick 12); not compared: issues", md)
        # a read that raises is not compared at all, and never stops the pass
        with mock.patch.dict(os.environ, self.ENV), \
                mock.patch.object(tick.snapmod, "fetch", side_effect=RuntimeError("boom")):
            got = tick.shadow_read(None, shadow_cfg(), self.old(), NOW, 6)
        self.assertIsNone(got["n"])
        snap["shadow"] = got
        md = tick.decide(snap, shadow_cfg(), NOW)[1]
        self.assertIn("Shadow: not compared (tick 6)", md)
        self.assertNotIn("differences", md.split("Shadow:")[1].splitlines()[0])


if __name__ == "__main__":
    unittest.main()
