# SPDX-License-Identifier: GPL-3.0-only
"""A small simulator for Tick (proposal 0027 section 7). It applies the actions `tick.decide` returns to a
plain snapshot, and lets a test inject the outside events: a job finished, CI went green or red, the
Architect or the reviewer finished, `main` moved, the owner commented, time passed. It never touches GitHub.

On every tick it checks, whatever the scenario:
  (b) no action repeats in consecutive ticks for the same target unless an outside event touched that target;
  (d) at most `slots` build or fix jobs are in flight;
  and the rules a merge must respect (current head, green verdict, no hold label, approval, design gate).
`settle()` ticks until a tick emits nothing; `quiet()` asserts the next tick is silent too (check c)."""
import copy
import json
from datetime import timedelta

import helpers as H
import state as statemod
import tick

HOLD = tick.HOLD_LABELS


class SimError(AssertionError):
    pass


def _target(a: dict):
    """What an action is about: an issue or PR number, a head sha, or the whole board."""
    if a["op"] in ("add_labels", "remove_label", "swap_status", "comment"):
        return a["number"]
    if a["op"] in ("update_branch", "merge"):
        return a["pr"]
    if a["op"] == "set_status":
        return a["sha"]
    if a["op"] == "dispatch":
        i = a["inputs"]
        return i.get("pr") or i.get("issue") or i.get("role")
    return a.get("run_id") or a.get("text")


def _key(a: dict) -> str:
    a = dict(a)
    if a["op"] == "comment":  # a comment carries its own time
        a["body"] = a["body"].split(";")[0] if a["body"].startswith("Claimed:") else a["body"]
    return json.dumps(a, sort_keys=True)


class Sim:
    def __init__(self, cfg_over: dict | None = None, state: dict | None = None, architect_ago: float = 120):
        self.cfg = {**H.pre_v3_cfg(), **(cfg_over or {})}
        self.now = H.NOW
        self.snap = H.snapshot(state=state or {"architect": {"last_run_at": tick.iso(H.NOW - timedelta(minutes=architect_ago))}})
        self.snap["board"]["labels"] = []
        self.ticks: list[list[dict]] = []
        self.all_actions: list[dict] = []
        self.merged: list[int] = []
        self.events: set = set()
        self.prev: list[dict] = []
        self.dispatched: list[dict] = []
        self.ledger_id = 0
        self.run_id = 0
        self.sha_n = 0
        self.last_md = ""

    # ---------- lookups ----------
    def iso(self) -> str:
        return tick.iso(self.now)

    def issue(self, n: int) -> dict:
        return next(i for i in self.snap["issues"] if i["number"] == n)

    def pr(self, n: int) -> dict:
        return next(p for p in self.snap["prs"] if p["number"] == n)

    def item(self, n: int) -> dict:
        return self.snap["board"] if n == H.BOARD else next(
            x for x in self.snap["issues"] + self.snap["prs"] if x["number"] == n)

    def labels(self, n: int) -> set:
        return set(self.item(n)["labels"])

    def status(self, n: int) -> str | None:
        return next((lb for lb in tick.STATUSES if lb in self.labels(n)), None)

    def state(self) -> dict:
        return statemod.read_state(self.snap["board"]["body"])

    def flight(self, kind: str | None = None) -> list[dict]:
        out = self.snap["runs_in_flight"]
        if kind == "work":
            return [r for r in out if r["workflow"] == tick.BUILD_WF and not r["display_title"].startswith("probe")]
        return out if kind is None else [r for r in out if r["display_title"].startswith(kind)]

    def comments(self, n: int) -> list[str]:
        return [c["body"] for c in self.item(n).get("comments", [])]

    def pr_of(self, issue: int) -> dict | None:
        return next((p for p in self.snap["prs"] if p["task_issue"] == issue), None)

    # ---------- building the world ----------
    def task(self, n: int, status="status/ready", **kw) -> dict:
        i = H.issue(n, status=status, **kw)
        i["updated_at"] = self.iso()
        self.snap["issues"].append(i)
        for lb in i["labels"]:
            i["label_since"][lb] = self.iso()
        return i

    def codex(self, online: bool) -> None:
        self.snap["codex_line"] = (f"codex: state=online; last_seen={self.iso()}" if online
                                   else "codex: state=offline; last_seen=2026-01-01T00:00:00Z")

    def _touch(self, *targets) -> None:
        self.events.update(targets)

    # ---------- outside events ----------
    def advance(self, minutes: float) -> None:
        self.now += timedelta(minutes=minutes)
        self._touch("time")
        if "online" in self.snap["codex_line"] and getattr(self, "_codex_keep", False):
            self.codex(True)

    def keep_codex_online(self) -> None:
        self._codex_keep = True
        self.codex(True)

    def _add_comment(self, n: int, body: str, author=H.APP) -> None:
        item = self.item(n)
        c = {"author": author, "body": body, "created_at": self.iso()}
        if n == H.BOARD:
            self.snap["board_comments"].append(c)
        else:
            item.setdefault("comments", []).append(c)
            item["last_comment"] = {"author": author, "created_at": c["created_at"]}
            item["updated_at"] = self.iso()

    def _label(self, n: int, label: str) -> None:
        item = self.item(n)
        if label not in item["labels"]:
            item["labels"] = sorted(set(item["labels"]) | {label})
            item.setdefault("label_since", {})[label] = self.iso()

    def _unlabel(self, n: int, label: str) -> None:
        item = self.item(n)
        item["labels"] = [lb for lb in item["labels"] if lb != label]
        item.get("label_since", {}).pop(label, None)

    def _take_run(self, title_prefix: str) -> dict:
        for r in self.snap["runs_in_flight"]:
            if r["display_title"].startswith(title_prefix):
                self.snap["runs_in_flight"].remove(r)
                return r
        raise SimError(f"no job in flight for {title_prefix!r}: {[r['display_title'] for r in self.snap['runs_in_flight']]}")

    def _new_sha(self) -> str:
        self.sha_n += 1
        return f"{self.sha_n:07x}" + "b" * 33

    def _ledger(self, line: dict) -> None:
        self.ledger_id += 1
        self.snap["ledger"].append({"_comment_id": self.ledger_id, "_created_at": self.iso(), "t": self.iso(), **line})

    def job_opened_pr(self, n: int, pr_number: int | None = None) -> dict:
        """The build job for task `n` finished and the publish script opened a PR and set status/review."""
        self._take_run(f"build #{n} ")
        self._touch(n)
        p = H.pr(pr_number or n + 100, n, head=self._new_sha(), runs=[], pushed_minutes_ago=0)
        p["head_pushed_at"], p["updated_at"], p["verdict"], p["mergeable_state"] = self.iso(), self.iso(), None, "clean"
        self.snap["prs"].append(p)
        self._touch(p["number"])
        self.swap(n, "status/review")
        self._ledger({"kind": "job", "role": "builder", "issue": n, "outcome": "pr", "tokens": {"output": 10}})
        return p

    def job_no_pr(self, n: int) -> None:
        self._take_run(f"build #{n} ")
        self._touch(n)
        self._add_comment(n, "Handoff: (no new commit)")
        self._ledger({"kind": "job", "role": "builder", "issue": n, "outcome": "no_commit"})

    def job_limit(self, n: int, resets_in_minutes: float) -> None:
        """A Claude limit ended the build: publish.py releases the task and the ledger records the reset time."""
        self._take_run(f"build #{n} ")
        self._touch(n)
        self._add_comment(n, "Released: Claude limit (resets soon).")
        self.swap(n, "status/ready")
        self._ledger({"kind": "job", "role": "builder", "issue": n, "outcome": "limited",
                      "limit": {"hit": True, "text": "limit", "resets_at": tick.iso(self.now + timedelta(minutes=resets_in_minutes))}})

    def swap(self, n: int, to: str) -> None:
        item = self.item(n)
        item["labels"] = [lb for lb in item["labels"] if not lb.startswith("status/")] + [to]

    def ci(self, pr_number: int, conclusion: str) -> None:
        p = self.pr(pr_number)
        self.run_id += 1
        p["runs"] = [H.run(conclusion=conclusion, run_id=self.run_id)]
        p["runs"][0]["created_at"] = self.iso()
        self._touch(pr_number, p["head_sha"])

    def fixer_pushed(self, pr_number: int) -> None:
        p = self.pr(pr_number)
        self._take_run(f"fix #{p['task_issue']} pr {pr_number}")
        p.update(head_sha=self._new_sha(), runs=[], head_pushed_at=self.iso(), verdict=None, mergeable_state="clean")
        self._touch(pr_number)

    def fixer_nothing(self, pr_number: int) -> None:
        p = self.pr(pr_number)
        self._take_run(f"fix #{p['task_issue']} pr {pr_number}")
        self._touch(pr_number)

    def main_moves(self) -> None:
        for p in self.snap["prs"]:
            if p["mergeable_state"] == "clean":
                p["mergeable_state"] = "behind"
        self._touch("main")

    def owner_comments(self, n: int, body="Go ahead.") -> None:
        self._add_comment(n, body, author=H.OWNER)
        self._touch(n)

    def architect_run(self, approve=(), resolve=(), request_changes=()) -> None:
        """The Architect job ends: it approves PRs (comment, label, `needs/architect` off), requests changes
        (comment and `changes-requested`), resolves items
        (their `needs/*` labels off), logs the ledger line with what it saw, and releases the lock."""
        self._take_run("architect ")
        self._touch("architect")
        seen = [tick.item_key(x) for x in self.snap["issues"] + self.snap["prs"]
                if any(lb in x["labels"] for lb in (tick.NA, tick.NL))]
        for n in approve:
            p = self.pr(n)
            self._add_comment(n, f"Approved for merge {p['head_sha'][:7]}")
            self._label(n, "architect-approved")
            self._unlabel(n, tick.NA)
            self._touch(n)
        for n in request_changes:
            self._add_comment(n, "Changes requested:\n1. Do the thing.")
            self._label(n, "changes-requested")
            self._touch(n)
        for n in resolve:
            for lb in (tick.NA, tick.NL):
                self._unlabel(n, lb)
            self._touch(n)
        self._unlabel(H.BOARD, "architect-ready")
        self._ledger({"kind": "architect", "role": "architect", "reason": "sim", "outcome": "ok", "seen": seen})

    def reviewer_run(self, reviewed=()) -> None:
        self._take_run("reviewer ")
        self._touch("reviewer")
        seen = [tick.item_key(x) for x in self.snap["prs"] if tick.ND in x["labels"]]
        for n in reviewed:
            self._unlabel(n, tick.ND)
            self._label(n, "design-reviewed")
            self._touch(n)
        self._ledger({"kind": "architect", "role": "reviewer", "reason": "sim", "outcome": "ok", "seen": seen})

    # ---------- applying Tick's actions ----------
    def _apply(self, a: dict) -> None:
        op = a["op"]
        if op == "add_labels":
            for lb in a["labels"]:
                self._label(a["number"], lb)
        elif op == "remove_label":
            self._unlabel(a["number"], a["label"])
        elif op == "swap_status":
            self.swap(a["number"], a["to"])
            self.item(a["number"])["updated_at"] = self.iso()
        elif op == "comment":
            self._add_comment(a["number"], a["body"])
        elif op == "set_status":
            for p in self.snap["prs"]:
                if p["head_sha"] == a["sha"]:
                    p["verdict"] = {"state": a["state"], "description": a["description"]}
        elif op == "dispatch":
            self._dispatch(a)
        elif op == "update_branch":
            self._update_branch(a)
        elif op == "merge":
            self._merge(a)
        elif op == "rerun_failed":
            pass
        elif op == "note":
            pass
        else:
            raise SimError(f"the simulator does not know action {op!r}")

    def _dispatch(self, a: dict) -> None:
        i = a["inputs"]
        if a["workflow"] == tick.ARCH_WF:
            title = f"{i['role']} {i['reason']}"
        elif i["mode"] == "probe":
            title = "probe"
        else:
            title = f"{i['mode']} #{i['issue']}" + (f" pr {i['pr']}" if i["pr"] else "") + f" attempt {i['attempt']}"
        if any(r["display_title"].split(" attempt")[0] == title.split(" attempt")[0] for r in self.snap["runs_in_flight"]):
            raise SimError(f"job dispatched while the same job is in flight: {title}")
        self.snap["runs_in_flight"].append(H.flight(title, a["workflow"], "queued"))
        self.dispatched.append({"title": title, **i})

    def _update_branch(self, a: dict) -> None:
        p = self.pr(a["pr"])
        if p["head_sha"] != a["expected_head_sha"] or p["mergeable_state"] != "behind":
            raise SimError(f"update_branch on PR {p['number']} which is not a behind head: {p['mergeable_state']}")
        if any(q["number"] != p["number"] and q.get("updating") for q in self.snap["prs"]):
            raise SimError("two branch updates at once")
        was_approved = "architect-approved" in p["labels"]
        # GitHub's web-flow merge commit carries an Architect approval over to the new head.
        p.update(head_sha=self._new_sha(), runs=[], head_pushed_at=self.iso(), verdict=None, mergeable_state="clean",
                 approval_carry=True if was_approved else p.get("approval_carry"), updating=True)
        self._touch(p["number"])

    def _merge(self, a: dict) -> None:
        p = self.pr(a["pr"])
        problems = []
        if a["sha"] != p["head_sha"]:
            problems.append("not the current head")
        if (p.get("verdict") or {}).get("state") != "success" or any(
                r.get("conclusion") != "success" for r in p["runs"]) or not p["runs"]:
            problems.append("verdict is not green")
        if p["mergeable_state"] not in tick.MERGEABLE:
            problems.append(f"mergeable state {p['mergeable_state']}")
        if set(p["labels"]) & set(HOLD):
            problems.append("a needs/* hold label")
        blk = self.block_of(p)
        if blk and blk.merge == "architect" and "architect-approved" not in p["labels"]:
            problems.append("no Architect approval")
        if blk and blk.review == "design-gate" and "design-reviewed" not in p["labels"]:
            problems.append("design gate not passed")
        if problems:
            raise SimError(f"merge of PR {p['number']} is not allowed: {', '.join(problems)}")
        self.snap["prs"].remove(p)
        self.merged.append(p["number"])
        n = p["task_issue"]
        self.snap["issues"].remove(self.issue(n))
        self.snap["deps"][str(n)] = {"state": "closed", "state_reason": "completed"}
        for q in self.snap["prs"]:
            q.pop("updating", None) if q["number"] == p["number"] else None
            if q["mergeable_state"] == "clean":
                q["mergeable_state"] = "behind"
        self._touch(n, p["number"], "main")

    def block_of(self, p: dict):
        i = next((x for x in self.snap["issues"] if x["number"] == p["task_issue"]), None)
        return tick.block.parse_block(i["body"])[0] if i else None

    # ---------- the tick ----------
    def _prepare(self) -> None:
        for i in self.snap["issues"]:
            i["comments_loaded"] = (i["labels"] and any(lb in ("status/ready", "status/in-progress") for lb in i["labels"])
                                    or any(lb.startswith("needs/") for lb in i["labels"]))
        for p in self.snap["prs"]:
            if p.get("updating") and p["runs"]:
                p.pop("updating")

    def tick(self) -> list[dict]:
        self._prepare()
        snap = copy.deepcopy(self.snap)
        actions, md, new_state = tick.decide(snap, self.cfg, self.now)
        self.last_md = md
        # (b) the same action for the same target twice in a row needs an outside event on that target
        prev = {_key(a): a for a in self.prev}
        for a in actions:
            if _key(a) in prev and _target(a) not in self.events:
                raise SimError(f"(b) action repeated without an outside event on its target: {_key(a)}")
        for a in actions:
            self._apply(a)
        self.snap["board"]["body"] = statemod.render_body(md, new_state)
        # (d) never more than `slots` build or fix jobs in flight
        work = self.flight("work")
        if len(work) > self.cfg["slots"]:
            raise SimError(f"(d) {len(work)} jobs in flight, slots is {self.cfg['slots']}: {[r['display_title'] for r in work]}")
        self.ticks.append(actions)
        self.all_actions += actions
        self.prev, self.events = actions, set()
        return actions

    def settle(self, limit: int = 15) -> int:
        """Tick until one emits nothing. A tick that follows Tick's own change is not an outside event, so it
        may still act; but the chain must end."""
        for k in range(limit):
            if not self.tick():
                return k
        raise SimError(f"(c) Tick did not settle in {limit} ticks; last actions: {self.ticks[-1]}")

    def quiet(self) -> None:
        """(c) With no outside event since the last silent tick, the next tick emits no action."""
        actions = self.tick()
        if actions:
            raise SimError(f"(c) a tick with no outside event emitted {actions}")

    def ops(self, op: str) -> list[dict]:
        return [a for a in self.all_actions if a["op"] == op]
