# SPDX-License-Identifier: GPL-3.0-only
import unittest

import owner_answer as oa

OWNER = "kalharbi11"
BOT = "wirescape-lab-agent"


def c(body, login=OWNER, app=None, at="2026-12-02T10:00:00Z"):
    return {"body": body, "user": {"login": login}, "created_at": at,
            "performed_via_github_app": {"slug": app} if app else None}


def close(at="2026-12-02T10:00:00Z", login=OWNER, app=None):
    return {"event": "closed", "actor": {"login": login}, "created_at": at,
            "performed_via_github_app": {"slug": app} if app else None}


class OwnerAnswerTest(unittest.TestCase):
    def test_typed_owner_comment_is_owner(self):
        x = c("yes, go with option (a)")
        self.assertEqual(oa.classify(x, OWNER), "owner")
        self.assertTrue(oa.is_owner_typed(x, OWNER))

    def test_cloud_claude_app_comment_is_not(self):
        x = c("yes, go with (a)", app="claude")
        self.assertEqual(oa.classify(x, OWNER), "app")
        self.assertFalse(oa.is_owner_typed(x, OWNER))

    def test_chatgpt_on_behalf_is_direction_not_answer(self):
        x = c("Recorded on behalf of the owner: approve", app="chatgpt-codex-connector")
        self.assertEqual(oa.classify(x, OWNER), "app")
        y = c("Recorded on behalf of the owner: approve")
        self.assertEqual(oa.classify(y, OWNER), "on_behalf")
        self.assertTrue(oa.is_owner_direction(y, OWNER))
        self.assertFalse(oa.is_owner_typed(y, OWNER))

    def test_local_cli_signed_comment_is_not(self):
        x = c("Approved by me.\n\nSigned: claude-architect, 2026-12-02")
        self.assertEqual(oa.classify(x, OWNER), "signed")

    def test_generated_prefixes_are_not(self):
        for p in oa.GENERATED_PREFIXES + ("claimed: x", "Lead claim: y"):
            self.assertEqual(oa.classify(c(p + " text"), OWNER), "generated", p)

    def test_dispatch_and_workflow_report_comments_are_not_the_owners_answer(self):
        # WH5's control comments (architect_apply.CONTROL_PREFIXES "dispatch request", "workflow report"), as posted.
        for body in ("Dispatch requested: builder for #12. Tick serves it ahead of its queue, or says here why it "
                     "cannot start.\n\nReason: go",
                     "Dispatch request dropped (builder, requested 12-04 10:00 ET): no free builder slot.",
                     "Workflow report (lead): five PRs red on the same must-pass line",
                     "workflow report acknowledged: in the assessment"):
            self.assertEqual(oa.classify(c(body), OWNER), "generated", body)
            self.assertFalse(oa.answers_owner_question(c(body, at="2026-12-02T10:05:00Z"),
                                                       [c("Owner question: a or b?", login=BOT)], OWNER, {BOT}))

    def test_other_login_is_not(self):
        self.assertEqual(oa.classify(c("hello", login=BOT), OWNER), "other_author")

    def test_answer_needs_open_owner_question(self):
        ans = c("(a)", at="2026-12-02T10:05:00Z")
        q = c("Owner question: a or b?", login=BOT, at="2026-12-02T10:00:00Z")
        self.assertTrue(oa.answers_owner_question(ans, [q], OWNER, {BOT}))
        self.assertFalse(oa.answers_owner_question(ans, [], OWNER, {BOT}))
        self.assertFalse(oa.answers_owner_question(ans, [q], OWNER, {"someone"}))
        self.assertFalse(oa.answers_owner_question(c("(a)", app="claude"), [q], OWNER, {BOT}))

    def test_second_answer_to_same_question_is_not(self):
        q = c("Owner question: a or b?", login=BOT, at="2026-12-02T10:00:00Z")
        a1 = c("(a)", at="2026-12-02T10:05:00Z")
        a2 = c("actually (b)", at="2026-12-02T10:10:00Z")
        self.assertFalse(oa.answers_owner_question(a2, [q, a1], OWNER, {BOT}))

    def test_close_by_owner_alone_counts(self):
        self.assertTrue(oa.is_owner_close(close(), [], OWNER, 120))
        self.assertTrue(oa.is_owner_close(close(), [c("thanks", at="2026-12-02T10:00:30Z")], OWNER, 120))

    def test_close_with_app_field_does_not(self):
        self.assertFalse(oa.is_owner_close(close(app="claude"), [], OWNER, 120))
        self.assertFalse(oa.is_owner_close(close(login=BOT), [], OWNER, 120))

    def test_close_with_signed_comment_in_window_does_not(self):
        sig = c("closing\nSigned: claude-architect", at="2026-12-02T10:01:00Z")
        self.assertFalse(oa.is_owner_close(close(), [sig], OWNER, 120))
        far = c("closing\nSigned: x", at="2026-12-02T10:10:00Z")
        self.assertTrue(oa.is_owner_close(close(), [far], OWNER, 120))


if __name__ == "__main__":
    unittest.main()
