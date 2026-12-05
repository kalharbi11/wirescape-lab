# SPDX-License-Identifier: GPL-3.0-only
"""A261 (#1453): an approval cannot silently override a same-head change request, and Tick never dispatches the
Lead and the review role for one PR in the same pass."""
import unittest

from helpers import APP, HEAD, NOW, cfg, issue, ops, labels_added, pr, run, snapshot, t
import tick

NL = "needs/lead"


def note(body, minutes_ago, cid):
    return {"author": APP, "body": body, "created_at": t(minutes_ago), "id": cid}


def request(cid=101, minutes_ago=20):
    return note("Changes requested:\n2. never-loosen finding\nSigned: claude-review", minutes_ago, cid)


def approval(answers=(), minutes_ago=10, cid=202):
    lines = [f"Approved for merge {HEAD[:7]}", "ok"] + [f"Answers changes {a}: fixed in the pin" for a in answers]
    return note("\n".join(lines + ["Signed: claude-lead", "Lab role: lead"]), minutes_ago, cid)


def green_pr(*comments):
    runs = [run(name, run_id=i) for i, name in enumerate([cfg()["verdict_required_workflow"],
                                                          *cfg()["verdict_optional_workflows"]], 1)]
    p = pr(10, 1, labels=["architect-approved"], comments=list(comments), runs=runs)
    p["changed_paths"] = ["engine/a/x.cpp"]
    return p


def decide(c, p, state=None):
    return tick.decide(snapshot(issues=[issue(1, "status/review", merge="architect", paths="engine/a/**")],
                                prs=[p], state=state), c, NOW)


def merged(actions):
    return len(ops(actions, "merge"))


class Precedence(unittest.TestCase):
    def test_both_configs(self):
        for on in (False, True):
            c = cfg()
            c["merge_check"] = {"enabled": on}
            c["approval_role_marker"] = on
            with self.subTest(merge_check=on):
                self.cases(c)

    def cases(self, c):
        # the #1453 sequence: request, then an approval without an answers line
        actions, md, _ = decide(c, green_pr(request(), approval()))
        self.assertEqual(merged(actions), 0)
        self.assertIn(NL, labels_added(actions, 10))
        self.assertTrue(any("approval does not answer the change request 101" in a.get("body", "")
                            for a in ops(actions, "comment")))
        # naming the request merges
        actions, _, _ = decide(c, green_pr(request(), approval(answers=[101])))
        self.assertEqual(merged(actions), 1)
        # naming another id, or an empty reason, does not
        for body_fix in ("Answers changes 999: x", "Answers changes 101:"):
            a = approval()
            a["body"] = a["body"].replace("ok\n", f"ok\n{body_fix}\n")
            actions, _, _ = decide(c, green_pr(request(), a))
            self.assertEqual(merged(actions), 0, body_fix)
        # every request must be named
        two = [request(101, 30), request(102, 20)]
        self.assertEqual(merged(decide(c, green_pr(*two, approval(answers=[101])))[0]), 0)
        self.assertEqual(merged(decide(c, green_pr(*two, approval(answers=[101, 102])))[0]), 1)
        # a later request voids an earlier approval, even one that named the first
        later = [request(101, 30), approval(answers=[101], minutes_ago=20), request(103, 5)]
        actions, _, _ = decide(c, green_pr(*later))
        self.assertEqual(merged(actions), 0)
        # no request: as today
        self.assertEqual(merged(decide(c, green_pr(approval()))[0]), 1)

    def test_request_on_an_older_head_is_ignored(self):
        p = green_pr(request(minutes_ago=90), approval())
        self.assertEqual(merged(decide(cfg(), p)[0]), 1)

    def test_merge_check_reports_the_reason(self):
        c = cfg()
        c["merge_check"] = {"enabled": True}
        c["approval_role_marker"] = True
        _, md, _ = decide(c, green_pr(request(), approval()))
        self.assertIn("approval does not answer the change request 101", md)


class FakeGH:
    def __init__(self, events):
        self.events = events

    def get_all(self, path, **kw):
        return self.events


def events(*notes):
    return [{"event": "commented", "id": n.get("id"), "user": {"login": n["author"]}, "body": n["body"],
             "created_at": n["created_at"]} for n in notes]


class ThroughTimeline(unittest.TestCase):
    """Comments built by snapshot._timeline, as a live run supplies them, reach decide with their ids."""

    def built(self, *notes):
        import snapshot as snapmod
        return snapmod._timeline(FakeGH(events(*notes)), 10)[1]

    def test_answers_line_merges_through_the_timeline(self):
        self.assertEqual(merged(decide(cfg(), green_pr(*self.built(request(), approval(answers=[101]))))[0]), 1)

    def test_missing_answers_line_does_not_merge(self):
        self.assertEqual(merged(decide(cfg(), green_pr(*self.built(request(), approval())))[0]), 0)

    def test_request_without_an_id_is_unanswerable(self):
        for ev_id in (None,):
            req = request()
            req.pop("id")
            actions, md, _ = decide(cfg(), green_pr(*self.built(req, approval(answers=["None"]))))
            self.assertEqual(merged(actions), 0)
            bodies = [a.get("body", "") for a in ops(actions, "comment")]
            self.assertTrue(any("approval does not answer the change request (request has no id)" in b
                                for b in bodies), bodies)
            self.assertFalse(any("None" in b for b in bodies))
            self.assertIn(NL, labels_added(actions, 10))


class SamePass(unittest.TestCase):
    def test_lead_and_review_not_dispatched_together(self):
        c = cfg()
        c["lead"] = dict(c["lead"], enabled=True)
        c["review_enabled"] = True
        p = green_pr()
        p["labels"] = []
        p["changed_paths"] = ["engine/a/x.cpp"]
        state = {"architect": {"last_run_at": t(600)}}
        c["review_wait_minutes"] = 0  # a review is due at once
        actions, _, new = decide(c, p, state)
        roles = [a["inputs"].get("role") for a in ops(actions, "dispatch")]
        self.assertEqual(roles, ["lead"])
        # next pass: the Lead's lock holds, the review goes
        actions, _, _ = decide(c, p, new)
        self.assertEqual([a["inputs"].get("role") for a in ops(actions, "dispatch")], ["review"])


if __name__ == "__main__":
    unittest.main()
