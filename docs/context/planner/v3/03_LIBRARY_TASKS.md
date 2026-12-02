<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Workflow v3 library tasks: issue drafts (0034 §8.2)

> **Status: filed by the Architect on 2026-12-02 (owner accepted D11 (a)).** Earlier status: drafts. Filing them is the owner's decision D11 (a) in
> [0034](../../../../proposals/0034-workflow-v3.md) §9. Written by an Opus subagent of the Planner run
> (2026-12-02) from the code at `main` `d38f35a`. The Planner checked the header's claims at the source
> (`test_collect.py:103`, `tick.py:943,968,1377`) and folded its corrections into 0034 §8.2. Whoever files
> them checks each body once more, and files each from its `=== ISSUE: <title> ===` line to the next.

Drafted read-only on `claude/workflow-v3-planner` (worktree at `d38f35a`-era `main` plus the package). Nothing is filed.

## Header

**Overlap check.** As written in §8.2 the eleven `paths` sets are disjoint, but V3-01 cannot be built inside them.
`tools/lab/tests/test_collect.py:101-104` asserts today's silent cut: `self.assertEqual(len(g.get_all("/x")), 1000)`
over 1,500 items. Once the default raises, that line fails, so V3-01 must edit `test_collect.py`, which is
V3-18's "its test". **Split used below:** V3-01 owns `tools/lab/tests/test_collect.py` (that one assertion only).
V3-18 puts its cases in a new `tools/lab/tests/test_collect_pilot.py` and does not touch `test_collect.py`.
After this change no file appears in two tasks, and no two `paths` overlap under `block.paths_overlap`, which compares literal prefixes.
No task lists `tools/lab/tick.py`, `tools/lab/config.json` or `.github/**`.

**Order.** 250 to 260. The lowest open task today is S1c at 306. The WR queue sits at 350 to 356 and the product rows at 401 to 405.
So v3 runs first (D9), and no open row sorts before it. Within the band, the Stage 0 to 3 tasks come first and fill the eight
slots: V3-01, V3-13 (heavy, longest), V3-10, V3-11, V3-15, V3-14, V3-12, V3-16. Then come V3-18, V3-17 and V3-19.

**What I found wrong or impossible in 0034 §8.2 / §8.3:**
1. V3-01 paths miss `tools/lab/tests/test_collect.py` (see above; `test_collect.py:103`).
2. V3-11 "tests both" (§6.2): whether GitHub Mobile shows no app, and whether a close event carries the app field. These are
   live API observations. A builder's model step has no network and no `gh` (§4 venue table, F20 for build jobs), so no
   unit test can show them. V3-11 codes the conservative rule. The observation itself needs a session that samples
   the API and files `facts/` (owner-started, or the Pi later). W1 must not trust close events alone until that fact exists.
3. V3-17 "reads state through `snapshot.py`": `snapshot.fetch` (`snapshot.py:191-222`) reads no board comments, so it cannot see the
   claim records Tick writes. Adding a reader there edits V3-15's file. In the draft below, V3-17 uses `snapshot.build` for
   tasks and has its own small claim reader. W5 can move that reader into `snapshot.py`.
4. V3-16 "needs no wiring task … the `v3` checkpoint is one config line": adding a checkpoint is one line
   (`usage_checkpoints`, `tick.py:167-177`). But "a run that crosses the boundary counts where it started" needs Tick's
   fold to use a run's start time instead of `t`, which is a `tick.py` change. Posting the one archive comment is an act
   (by hand or W2). V3-16 delivers pure helpers for both. W2 (or the Stage 3 switch PR) must call them.
5. V3-19: Tick checks only `runner == "local"` (`tick.py:943,968,1377`). A valid `runner: pi` or `runner: windows`
   would be dispatched to a hosted builder before W4. In the draft, `block.py` accepts the two new values only when
   `cfg.get("worker", {}).get("enabled", False)` is true. That is the §8.1 Stage 6 rollback key.
6. V3-13: the Lead's `approve` must refuse by changed files (§6.4, P5). `architect_apply.item_info` (`:320-345`) reads no PR
   files, so the task adds that read, for the `lead` role only. `main()` calls `architect_pack.load_items(gh, cfg, role)`
   (`:465`), so a full `--role lead` run works only after V3-14 has merged too. Unit tests do not need it. `request_run`
   (§6.4 op list) belongs to Stage 6 (§6.5) and is left out of V3-13.
7. V3-14 lists `tests/test_review_role.py` for P22. The draft keeps the old prompt paths valid by choosing the new
   role-file name only when that file exists in the work tree. `test_review_role.py:139` then stays green unedited, so
   V3-14 uses a new `test_architect_pack.py` instead.
8. "Changes nothing a current run does" (§8.2) holds for V3-13 and V3-14 only if each new visible behaviour sits behind
   a key that is off by default. The keys are listed in the report at the end.

House notes: WR tasks used `runner: any`, `review: none` and `python3 -m unittest …`. Codex is off, so `any` means hosted,
and the drafts keep `any`. `must_pass` uses `python -m …` as briefed; the build job has `python` from setup-python
(`agent-build.yml:93-95`). The task block cannot hold section numbers, because `read_first` is a list of paths, so each body has a
"Read first" line that names the 0034 sections.

## TASKS.md section draft

## Workflow v3 library tasks (0034 §8.2)
Library tasks: each adds or extends one module and its test. None edits `tick.py`, `config.json` or `.github/**`, so
nothing calls them until a wiring task (W1 to W5) does. Paths are disjoint, so all eleven may run at once. All are
`merge: architect`, `release: auto`, `depends: none`. 0034 is PROPOSED; D11 (a) lifts the HOLD for these tasks only.

| Order | Issue | Task | Tier | Merge | Depends |
|---|---|---|---|---|---|
| 250 | V3-01 | `gh.get_all` raises at its cap unless the caller opts in (Stage 0, P3) | standard | architect | — |
| 251 | V3-13 | `architect_apply`: the `lead` op list and refusals, role marker, Lead docs PR, `Merge main:`, `needs/lead` for the design reviewer (P4–P7, P17, P18) | heavy | architect | — |
| 252 | V3-10 | `entries.py`: parse, fold and render inbox and assessment entries (P20) | standard | architect | — |
| 253 | V3-11 | `owner_answer.py`: §6.2 owner-typed answers as pure functions (P19) | standard | architect | — |
| 254 | V3-15 | `snapshot.py`: item classes, unlabelled items, scan status, difference function (P21) | standard | architect | — |
| 255 | V3-14 | `architect_pack`: the `lead` pack and prompt, recovery list, pause line, new role-file names (P13, P22, P25) | standard | architect | — |
| 256 | V3-12 | `model_select.py`: the Lead's model rule (P15) | standard | architect | — |
| 257 | V3-16 | `ledger.py`: `venue`, `pool`, `duration`, `escalation`; checkpoint helpers (P23) | standard | architect | — |
| 258 | V3-18 | `collect.py`: the Lead pilot report (P24) | standard | architect | — |
| 259 | V3-17 | `lab_worker.py`: the external worker core (§6.5) | heavy | architect | — |
| 260 | V3-19 | `block.py`: `runner: pi`, `runner: windows`, `local` as an old name | standard | architect | — |

=== ISSUE: V3-01: get_all fails loudly at its cap ===
**`gh.get_all` raises when a read would be cut at its cap, unless the caller opts in.**

0034 is PROPOSED. This task builds a library change that runs on every read. It is the one v3 task that changes behaviour
on purpose (Stage 0, P3, F8).

## What
1. In `tools/lab/gh.py`, add `class TruncatedRead(GitHubError)`. Its message names the path (no query, no token) and the cap. Its `status` is `0`.
2. `GitHub.get_all(self, path, max_items=MAX_ITEMS, *, truncate=False, **params)`. `truncate` is keyword-only and never
   goes into the URL. After the loop, more items exist if `len(items) > max_items` or if a `rel="next"` link is still pending.
   In that case raise `TruncatedRead`, unless `truncate=True`, which returns `items[:max_items]` exactly as today.
   A list of exactly `max_items` with no next link returns normally.
3. Change `tools/lab/tests/test_collect.py:103` only. With the default, the 1,500-item read now raises `TruncatedRead`.
   With `truncate=True` it returns 1,000. Keep the `ledger.read` assertion on the next line unchanged.

## Why
`get_all` returns `items[:max_items]` with no error (`gh.py:72-82`), so a long list is cut silently (F8). §5 relies on
complete reads, and the inbox is an always-open issue.

## Callers (none is edited by this task)
`TruncatedRead` is a `GitHubError`, so every `except ghmod.GitHubError` handler treats it as a failed read.
- `tick.py:1536` (`_changed_paths`, `max_items=MAX_CHANGED_FILES`): it already pre-checks `changed_files <= 3000` and
  catches `GitHubError` → `None`. The result is unchanged.
- `ledger.py:128` (`LEDGER_MAX` 20,000; #856 has 996 comments today): unchanged until 20,000 lines.
- Default-cap readers: `tick.py:1480,1488,1511,1558,1570,1583,1594,1603`; `architect_pack.py:73,159,179,180,334`;
  `architect_apply.py:336`; `snapshot.py:182,195,206`; `prepare.py:185,192,206`; `collect.py:64,65,87,88,92,95`;
  `doctor_settings.py:60`; `codex_worker.py:763,766,773`. Today every one of these reads is far below 1,000 (41 open issues;
  the board has 158 comments). None needs to opt in to keep today's results. A cut there would now end the pass instead of
  giving a silently wrong answer. That is the Stage 0 intent.
- Test fakes (`test_tick.py`, `test_tick_scenarios.py`, `test_doctor_settings.py`, `codex_worker.FakeGitHub`) take `**kw`
  or `max_items`, so they accept the new keyword.

## Tests first (new `tools/lab/tests/test_gh.py`; patch `GitHub._request` as `test_collect.py:93-101` does)
- `test_exact_cap_without_next_returns_all`
- `test_over_cap_raises_truncated_read` (message has the path and cap, not the token)
- `test_truncate_true_keeps_todays_cut`
- `test_explicit_max_items_is_honoured` (3,000)
- `test_truncated_read_is_a_github_error`
- `test_dict_pages_are_unwrapped` (`{"workflow_runs": [...]}`)
- `test_truncate_is_not_sent_as_a_query_parameter`
- `test_short_list_unchanged`

## Not allowed
No edit to `tick.py`, `config.json`, any other caller, or `.github/**`. No skipped or weakened test. The only edit in
`test_collect.py` is the one assertion. No change to retries or headers.

## Done when
A read past its cap raises `TruncatedRead` unless the caller passed `truncate=True`. The lab suite is green, and
`test_tick.py` (`_changed_paths`) and `test_collect.py` (ledger 1,500 lines) prove the other callers unchanged.

**Read first:** 0034 §5 (last bullet), §8.1 Stage 0, §8.3 P3; `02_VERIFIED_STATE.md` F8.

## Task block
```
paths: tools/lab/gh.py, tools/lab/tests/test_gh.py, tools/lab/tests/test_collect.py
read_first: proposals/0034-workflow-v3.md, docs/context/planner/v3/02_VERIFIED_STATE.md, tools/lab/gh.py, tools/lab/tests/test_collect.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: get_all raises TruncatedRead past its cap unless truncate=True, and the lab suite is green.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 250
review: none
```

=== ISSUE: V3-13: Lead op list, role marker and Lead docs PR in architect_apply ===
**`architect_apply.py` learns the `lead` role: its ops, its refusals, a role marker on approvals, and its docs PR.**

0034 is PROPOSED. This task builds library code that nothing calls yet: no workflow passes `--role lead` until S-B and W2.

## What (all in `tools/lab/architect_apply.py`)
1. `LEAD_OPS = ARCHITECT_OPS`. `SIGNERS["lead"] = "claude-lead"`. In `check_action` (`:85`), an unknown role gets **no** ops
   (today it gets `REVIEWER_OPS`).
2. Lead `set_labels`: add only `needs/architect`, `needs/owner`, `needs/design-review` or `status/*`; remove only
   `needs/lead` or `status/*`. The Lead can never remove `needs/architect`.
3. Lead `approve` is refused when the PR carries `needs/architect`, or when any changed file (including a rename's
   `previous_filename`) matches the protected class or the design record. Read the files in `item_info` only when the role is
   `lead`: `get_all(.../pulls/{n}/files, max_items=3000)` and compare the count to `changed_files`. An unreadable or
   short list refuses. Pass `role` into `build_ctx` (`role=None` keeps today's calls). Protected:
   `cfg.get("owner_merge_paths", [".github/**", ".claude/**", "docs/roles/**", "AGENTS.md", "CLAUDE.md", "CODEX.md"])`.
   Design record: `cfg.get("design_record_paths", ["proposals/**", "docs/workflow/STANDING.md",
   "docs/context/CONSTRAINTS.md", "docs/workflow/milestones/**"])`. Match with `block.glob_match`.
4. `Merge main:` (`:148`) is allowed for `architect` and `lead`.
5. Role marker: `ROLE_MARKER = "Lab role: "`. When `cfg.get("approval_role_marker", False)` is true, `apply_action`'s `approve`
   adds a last line `Lab role: <role>` after the signature. Also add the pure `approval_role(body) -> str | None` for W2.
   **Always on:** any model-written text (comment, request_changes, review, prep, create/update body, close comment, approve
   note) that matches `(?im)^\s*lab[ -]?role\s*:` is refused.
6. The design reviewer may add `needs/lead` (F11, P17) only when `cfg.get("reviewer_needs_lead", False)` is true.
7. `docs_pr` for `lead`: the files must match `cfg.get("lead_doc_paths", ["docs/workflow/TASKS.md", "docs/workflow/CURRENT.md",
   "facts/**"])`, on the branch `lead/run-<id>` with the title `Lead run <date>: …`. The Architect's docs PR is unchanged. `report_text` says "Lead run".

## Why
§3, §6.4, P4–P7, P17, P18. Roles are separated only by op list today, and an unknown role gets the reviewer list (F15).

## Tests first (add to `tools/lab/tests/test_architect_apply.py`; reuse `info`, `CTX`, `run`, `FakeGitHub`)
- `test_lead_accepts_each_lead_op`
- `test_lead_cannot_remove_needs_architect_or_add_needs_lead`
- `test_lead_approve_refused_on_needs_architect`
- `test_lead_approve_refused_on_protected_file`, `…_on_design_record_file`, `…_on_renamed_protected_file`
- `test_lead_approve_refused_when_files_unreadable_or_short`
- `test_unknown_role_gets_no_ops`, `test_review_and_reviewer_cannot_approve`
- `test_merge_main_allowed_for_lead_refused_for_reviewer`
- `test_marker_written_only_with_flag`, `test_model_text_with_marker_refused_for_every_op`, `test_approval_role_parses`
- `test_reviewer_needs_lead_only_with_flag`
- `test_lead_docs_pr_paths_and_branch`, `test_architect_docs_pr_unchanged`

## Not allowed
No edit to `architect_pack.py`, `tick.py`, `config.json` or `.github/**`. No `request_run` op (Stage 6). With every new key
absent, the Architect, reviewer and review runs must post the same comments, labels and PRs as today. No skipped or weakened test.

## Done when
The new tests pass, and `test_architect_apply.py` and `test_review_role.py` stay green with no edits to their existing cases.

**Read first:** 0034 §3, §3.1, §3.2, §6.4, §8.3 P4–P7, P17, P18; F11, F15, F18.

## Task block
```
paths: tools/lab/architect_apply.py, tools/lab/tests/test_architect_apply.py
read_first: proposals/0034-workflow-v3.md, tools/lab/architect_apply.py, tools/lab/tests/test_architect_apply.py, tools/lab/block.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: The lead role has its op list and refusals, the marker and needs/lead are behind their keys, and the lab suite is green.
effort: heavy
merge: architect
depends: none
release: auto
runner: any
order: 251
review: none
```

=== ISSUE: V3-10: Parse inbox and assessment entries ===
**A new `tools/lab/entries.py` parses, folds and renders entries on the inbox (#265) and the workflow assessment issue.**

0034 is PROPOSED. This task builds a library that nothing calls yet (W1 wires it).

## What
Pure functions over raw REST comments (`id`, `user.login`, `body`, `created_at`, `html_url`). `trusted` is a parameter that defaults to `gh.is_trusted`.
1. `parse(comment, prefix)`, where `prefix` is `"IB"` or `"WA"`. It returns an entry, an update, or an unparsed record.
   - New: the first line is `New: <question|handoff|flag> role:<architect|lead|owner>`, with optional `urgent` and
     `refs:#a,#b` in any order, each at most once. Words are case-insensitive. The entry's ID is the comment ID. Keep kind,
     role, urgent, refs, author, created_at, url and the first 100 characters of the rest.
   - Update: the first line is `Update <prefix>-<id>: resolved <link>` or `… deferred <link>`. A link is an `https://` URL
     or `#<n>`. Without a link, or with the wrong prefix, it is unparsed and the entry stays open.
   - Any other trusted comment is unparsed, with a reason.
2. `fold(state, comments, prefix, trusted=…) -> new_state`. It reads only comments with `id > state["cursor"]`, in ID order.
   The state holds `cursor`, `open` (id → entry), `closed` (the last 20: id, status, link, at), `unparsed` (the last 50) and
   `unparsed_total`. An update for an unknown or already closed ID is unparsed. Untrusted comments only increase
   `ignored_untrusted`. Nothing is dropped silently: a cut list keeps its total. The function is pure and does not change its input.
3. `render(state, prefix) -> str`: the Markdown tables for the issue body (Open, Recently closed, Unparsed), with IDs shown as
   `IB-<id>`/`WA-<id>`, or "none".
4. `owner_entries(state)`, `role_entries(state, role)` and `since_param(state)` (the `created_at` of the cursor comment, for the API `since`).

## Why
§5 entry grammar. Nothing reads #265 today (F7, F13). This is P20, and its tests are the Stage 1a acceptance tests.

## Tests first (new `tools/lab/tests/test_entries.py`; style of `test_snapshot.py`)
- `test_new_entry_minimal`, `test_new_entry_urgent_and_refs_any_order`
- `test_bad_kind_or_role_or_duplicate_token_is_unparsed`
- `test_resolved_with_link_closes`, `test_deferred_with_link_closes`
- `test_resolved_without_link_stays_open_and_is_listed`
- `test_wrong_prefix_or_unknown_id_is_unparsed`
- `test_only_newer_than_cursor_are_read`, `test_fold_twice_is_idempotent`
- `test_untrusted_ignored_and_counted`
- `test_caps_keep_totals`, `test_render_shows_ib_and_wa_ids`, `test_owner_entries`

## Not allowed
No edit to any existing file. No network in tests. No new labels (D4). No skipped test.

## Done when
`entries.py` and its tests exist, and the lab suite is green. Today's runs are unchanged because nothing imports the module.

**Read first:** 0034 §5 (Entry grammar), §8.1 Stage 1a, §8.3 P20, Appendix C item 7; F7, F8, F13.

## Task block
```
paths: tools/lab/entries.py, tools/lab/tests/test_entries.py
read_first: proposals/0034-workflow-v3.md, tools/lab/snapshot.py, tools/lab/state.py, tools/lab/gh.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: entries.py parses, folds and renders entries as 0034 section 5 says, and the lab suite is green.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 252
review: none
```

=== ISSUE: V3-11: Recognise owner-typed answers ===
**A new `tools/lab/owner_answer.py` decides whether a comment or a close came from the owner's own hand (§6.2).**

0034 is PROPOSED. This task builds a library that nothing calls yet (W1 wires it).

## What
Pure functions over raw REST comments and timeline events. The owner login is a parameter.
1. `classify(comment, owner_login) -> str`. It returns one of `other_author`, `app` (a non-empty
   `performed_via_github_app`), `on_behalf` (the body starts with `Recorded on behalf of the owner`), `signed` (a line matches
   `(?m)^\s*Signed:\s*\S`), `generated` (the body starts with a prefix in `GENERATED_PREFIXES`), or `owner`. The first match wins,
   in that order. `GENERATED_PREFIXES` covers `tick.PR_PREFIXES`, `architect_apply.CONTROL_PREFIXES`, `Review prep:`,
   `Reviewed `, `Owner question:`, `Merge main:`, `New:`, `Update IB-`, `Update WA-` and `Claim:`. Copy them as literals; do not import those modules.
2. `is_owner_typed(comment, owner_login) -> bool` is `classify(...) == "owner"`. `is_owner_direction(...)` is true for `on_behalf`.
3. `answers_owner_question(comment, earlier_comments, owner_login, trusted)` is true when the comment is owner-typed and an
   earlier trusted `Owner question:` comment on the same item has no owner-typed comment between it and this one.
4. `is_owner_close(event, comments, owner_login, window_seconds)` takes a timeline `closed` event. It is true only when the
   actor is the owner, the event's `performed_via_github_app` is empty, and no comment by the owner login within
   `window_seconds` of the close is `app`, `signed` or `generated`. Callers pass `cfg.get("owner_close_window_seconds", 120)`.

## Why
Tick counts any comment from the owner login as the owner's (F4, `tick.py:1243-1256,1264-1273`). The app field separates
cloud Claude (`claude`) and ChatGPT (`chatgpt-codex-connector`) from typed comments (F14). This is P19 and the Stage 2a acceptance.

## Out of scope (needs the network)
Whether GitHub Mobile posts with no app, and whether a close event carries the app field, are live API facts. A builder
cannot sample them. Use the F14 shapes as fixtures, and say in the handoff that a session must file the fact.

## Tests first (new `tools/lab/tests/test_owner_answer.py`)
- `test_typed_owner_comment_is_owner` (shape of F14 7266105821)
- `test_cloud_claude_app_comment_is_not` (`claude`), `test_chatgpt_on_behalf_is_direction_not_answer`
- `test_local_cli_signed_comment_is_not` (no app, `Signed:` line)
- `test_generated_prefixes_are_not`, `test_other_login_is_not`
- `test_answer_needs_open_owner_question`, `test_second_answer_to_same_question_is_not`
- `test_close_by_owner_alone_counts`, `test_close_with_app_field_does_not`, `test_close_with_signed_comment_in_window_does_not`

## Not allowed
No edit to existing files. No network. No skipped test.

## Done when
The module and its tests exist, and the lab suite is green.

**Read first:** 0034 §6.2, §8.1 Stage 2a, §8.3 P19; F4, F14.

## Task block
```
paths: tools/lab/owner_answer.py, tools/lab/tests/test_owner_answer.py
read_first: proposals/0034-workflow-v3.md, docs/context/planner/v3/02_VERIFIED_STATE.md, tools/lab/tick.py, tools/lab/architect_apply.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: owner_answer.py classifies comments and closes as 0034 section 6.2 says, and the lab suite is green.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 253
review: none
```

=== ISSUE: V3-15: Item classes and scan status in snapshot.py ===
**`tools/lab/snapshot.py` classes each item (§6.3), lists unlabelled items, records scan status, and compares itself with the old readers.**

0034 is PROPOSED. This task extends a library that nothing imports (F7). Only its CLI runs, and only by hand.

## What
1. `classify(item, now, cfg) -> {"class", "role", "why"}`, where the class is `actionable`, `stale`, `waiting` or `none`. Pure.
   - PR: verdict `pending` for longer than `cfg["verdict_stuck_minutes"]` since the head push → `stale`, role `lead`. A
     shorter pending verdict, a fixer job in flight (`fix #<task> pr <n>`), or red with fix rounds left → `waiting`. Green
     with `needs/architect`, or a changed file in the design record (`cfg.get("design_record_paths", [...])`, same default
     as V3-13) → `actionable`, role `architect`. Green with `needs/lead`, or green `merge: architect` with `reviewed ok`
     at the head and no approval → `actionable`, role `lead`.
   - Issue: `needs/architect` → architect; `needs/lead` → lead; `needs/owner` → `waiting`. `status/in-progress` whose latest
     trusted `Claimed:` (`tick._CLAIM` shape) expired more than `claim_grace_minutes` ago → `stale`. A latest trusted
     comment starting `Released: dispatch failed` → `stale`. A `depends` issue still open → `waiting`.
2. `fetch` reads timelines for `status/in-progress` issues too, and reads `/pulls/{n}/files` for trusted PRs. Each section
   (codex, issues, prs, runs) is wrapped. On `GitHubError` the section is empty, and `raw["scan"][section] = "failed: HTTP <s>"`.
3. `summarize` adds `class`/`role` to each need and PR, a list `unlabelled` (actionable items that lack their role's
   `needs/*` label), and `scan`. `render_markdown` puts `Scan failed: <sections>` first. When `issues` failed it shows
   "unknown", not 0, for the counts.
4. `differences(new, old) -> list[str]`. It is pure. `old` has the shape of `tick.load_snapshot` (see `tests/helpers.py:snapshot`).
   It compares open item numbers, label sets, PR head SHAs, verdict states and `needs/*` pairs, and returns one sorted line per difference.

## Why
§6.3 classes, P21 ("a failed scan is shown as failed"), and Stage 1b's shadow comparison.

## Tests first (add to `tools/lab/tests/test_snapshot.py`; reuse its `issue`, `pr`, `cm`)
- `test_pending_verdict_waiting_then_stale`, `test_live_fixer_is_waiting`
- `test_green_needs_architect_and_design_record_go_to_architect`
- `test_green_reviewed_merge_architect_goes_to_lead_and_is_unlabelled`
- `test_expired_claim_and_failed_dispatch_are_stale`, `test_open_dependency_is_waiting`
- `test_failed_section_shows_scan_failed_not_zero`
- `test_differences_none_when_equal`, `test_differences_lists_label_head_and_verdict_changes`

## Not allowed
No edit to `tick.py`, `architect_pack.py` or `config.json`. Keep every current `summarize` key and value. No skipped test.

## Done when
The new tests pass, and the existing `test_snapshot.py` cases pass unedited.

**Read first:** 0034 §6.3, §8.1 Stages 1a and 1b, §8.3 P21; F7, F16.

## Task block
```
paths: tools/lab/snapshot.py, tools/lab/tests/test_snapshot.py
read_first: proposals/0034-workflow-v3.md, tools/lab/snapshot.py, tools/lab/tests/helpers.py, tools/lab/tick.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: snapshot.py classes items, lists unlabelled ones, reports a failed scan and diffs against the old shape; lab suite green.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 254
review: none
```

=== ISSUE: V3-14: Lead pack, recovery list and role-file names in architect_pack ===
**`tools/lab/architect_pack.py` writes a `lead` pack, a recovery list, and finds the role files under their v3 names.**

0034 is PROPOSED. This task builds library code that nothing calls yet: no workflow passes `--role lead` until S-B and W2.

## What
1. `ROLE_LABELS["lead"] = ("needs/lead",)`. `select_items(..., "lead")` drops any item that also carries `needs/architect`.
   `load_items(..., "lead")` also adds green same-repo `merge: architect` task PRs that carry no `needs/*` label (reuse
   `_green_architect_pr`). When `cfg.get("lead", {}).get("enabled", False)` is true, the `architect` role no longer selects
   `needs/lead`, so the packs are disjoint (P13). When it is false, selection is exactly as today.
2. `recovery_items(issues_with_comments, prs_with_status, now, cfg)`. It is pure. It finds `status/in-progress` issues whose
   latest trusted `Claimed:` (`tick._CLAIM`) expired more than `claim_grace_minutes` ago, issues whose latest trusted comment
   starts `Released: dispatch failed`, and PRs whose `lab/verdict` has been pending longer than `verdict_stuck_minutes`.
   The pack writes `recovery.md` for `lead` always. It writes it for `architect` only when `cfg.get("pack_recovery", False)` is true.
3. `ACTIONS_LEAD`: the §6.4 ops, with the `set_labels` limits of V3-13. Its README (`render_readme(role, items, gates, reason,
   *, paused=False, recovery=None)`) says: edit only `lead_doc_paths`; `approve` is refused on `needs/architect`, the
   protected class and the design record; when `paused` (the board has `agents/paused`), do not file, release or reset tasks (P25).
4. `role_file(role, work)`. The v3 names are `TECHNICAL_REVIEWER.md` (review), `DESIGN_REVIEWER.md` (reviewer) and `LEAD.md`
   (lead). Each is used only if `docs/roles/<name>` exists under `work`; otherwise use today's name. `main` builds the prompt
   with it. `PROMPTS` keeps today's text, so `test_review_role.py:139` stays true.
5. `main`: `--role lead` is accepted. Settings come from `cfg.get(role)`, falling back to `{"model": "sonnet", "max_turns": 100,
   "budget_usd": 10}`. An optional `--model` overrides the model, so W2 can pass V3-12's choice.
6. The design reviewer's README lists `needs/lead` only when `cfg.get("reviewer_needs_lead", False)` is true (P17).

## Why
§6.1 (disjoint packs, recovery), §6.4, §7 (file names), P13, P17, P22, P25.

## Tests first (new `tools/lab/tests/test_architect_pack.py`)
- `test_lead_selects_needs_lead_not_needs_architect`
- `test_architect_selection_unchanged_when_lead_disabled`, `test_packs_disjoint_when_lead_enabled`
- `test_recovery_expired_claim_failed_dispatch_stuck_verdict`
- `test_lead_readme_lists_lead_ops_and_pause_line`
- `test_role_file_prefers_new_name_only_if_present`
- `test_lead_settings_fallback_and_model_override`
- `test_reviewer_readme_needs_lead_only_with_flag`

## Not allowed
No edit to `architect_apply.py`, `tick.py`, `config.json`, `docs/roles/**` or the existing test files. The output for
`architect`, `reviewer` and `review` must not change while the new keys are absent. `test_architect_apply.py:144`
(`render_readme("architect", [], set(), "batch")`) must stay green. No skipped test.

## Done when
The new tests pass, and `test_review_role.py` and `test_architect_apply.py` stay green unedited.

**Read first:** 0034 §6.1, §6.4, §7, §8.3 P13, P17, P22, P25; F1, F11.

## Task block
```
paths: tools/lab/architect_pack.py, tools/lab/tests/test_architect_pack.py
read_first: proposals/0034-workflow-v3.md, tools/lab/architect_pack.py, tools/lab/tests/test_review_role.py, tools/lab/tick.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: architect_pack writes a lead pack with recovery and pause lines, finds v3 role files, and today's packs are unchanged.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 255
review: none
```

=== ISSUE: V3-12: The Lead's model rule ===
**A new `tools/lab/model_select.py` picks Sonnet or Opus for a lead run (§6.4).**

0034 is PROPOSED. This task builds a library that nothing calls yet (W2 wires it).

## What
1. `lead_model(*, attempts, fix_rounds, effort, escalate, item_class, cfg) -> tuple[str, str | None]`. It returns
   `(model, reason)`. The base model is `cfg.get("lead", {}).get("model", "sonnet")`. The escalation model is
   `cfg.get("lead", {}).get("escalation_model", "opus")`. The threshold is `cfg.get("lead", {}).get("opus_after", 2)`. The
   reasons are checked in this order, and the first true one wins: `attempts` (attempts ≥ threshold), `fix_rounds` (fix
   rounds ≥ threshold), `heavy` (effort is `heavy`), `escalate` (a lead run asked), `stale` or `failed` (the §6.3 class).
   With none true, it returns `(base, None)`. The reason goes into the ledger's `escalation` field (V3-16).
2. `escalation_requested(comments, since, trusted) -> bool` is true when a trusted comment newer than `since` has a line
   that is exactly `escalate: opus` (case-insensitive).
3. Bad inputs (None, negative, bool) count as 0 or not set. Never raise.

## Why
§6.4 "Model" and C4: no AI router, a fixed rule. This is P15.

## Tests first (new `tools/lab/tests/test_model_select.py`)
- `test_default_is_sonnet_with_no_reason`
- `test_each_trigger_picks_opus_with_its_reason` (one case per reason)
- `test_reason_order_when_several_hold`
- `test_config_overrides_models_and_threshold`
- `test_bad_inputs_do_not_raise`
- `test_escalation_comment_newer_and_trusted_only`

## Not allowed
No edit to existing files. No skipped test.

## Done when
The module and its tests exist, and the lab suite is green.

**Read first:** 0034 §6.4 (Model), §6.3 (classes), §8.3 P15.

## Task block
```
paths: tools/lab/model_select.py, tools/lab/tests/test_model_select.py
read_first: proposals/0034-workflow-v3.md, tools/lab/tick.py, tools/lab/gh.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: model_select.py returns the 0034 section 6.4 model and reason for every trigger, and the lab suite is green.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 256
review: none
```

=== ISSUE: V3-16: Ledger venue, pool, duration and escalation ===
**`tools/lab/ledger.py` gains the four v3 fields and pure helpers for the `v3` checkpoint.**

0034 is PROPOSED. This task builds library code. The new fields are written only when a config key turns them on, so today's lines stay byte-identical.

## What
1. Add `VENUES = ("hosted", "pi", "windows", "cloud", "chatgpt")` and `POOLS = ("claude", "codex", "chatgpt-subscription")`.
2. `v3_fields(line, env=None) -> dict`. `venue` is the line's value if valid; otherwise `"hosted"` when `GITHUB_ACTIONS ==
   "true"`; otherwise `None`. `pool` is the line's value if valid; otherwise `claude` for engine `claude` and `codex` for
   engine `codex`; otherwise `None`. `duration` is in seconds: the line's number, else `duration_ms / 1000` when that is a
   reported number (`reported_number`), else `None`. `escalation` is a string or `None`. Unknown is `None`, never 0 (A189).
3. `append` merges `v3_fields` only when `block.load_config().get("ledger_v3_fields", False)` is true.
4. `run_start(line)` is `t − duration` when both are known, else `t`. `period_of(line, periods)` takes `periods` in the
   shape of `tick.usage_periods` and returns the latest period whose start ≤ `run_start(line)`.
5. `archive_record(periods, totals, boundary) -> dict`: one frozen record with each earlier checkpoint's start, end (the
   next start or `boundary`) and totals. Totals may be `None`. It is pure; posting it is not this task's job.

## Why
§6.7 and P23. The ledger has `event_id`, `role`, `model` and `by_model` but no `venue` or `pool` (F9, F23).
"Counts where it started" needs `run_start`. W2 or the Stage 3 switch makes Tick's fold use it.

## Tests first (new `tools/lab/tests/test_ledger.py`; reuse the `Posted` pattern of `test_dispatched_by.py:16`)
- `test_append_unchanged_without_flag` (byte-identical body)
- `test_append_adds_four_fields_with_flag`
- `test_unknown_values_are_null_not_zero`, `test_invalid_venue_or_pool_is_null`
- `test_duration_from_duration_ms`, `test_hosted_from_github_actions_env`
- `test_run_start_and_period_of_boundary_run_counts_where_it_started`
- `test_archive_record_start_end_totals`

## Not allowed
No edit to `tick.py`, `config.json`, `usage.py` or `publish.py`. `event_id` and `to_v2` stay unchanged. No skipped test.

## Done when
The new tests pass, and `test_ledger_identity.py` and `test_dispatched_by.py` stay green unedited.

**Read first:** 0034 §6.7, §8.3 P23; F9, F23; `tools/lab/tick.py:167-177` (`usage_periods`).

## Task block
```
paths: tools/lab/ledger.py, tools/lab/tests/test_ledger.py
read_first: proposals/0034-workflow-v3.md, tools/lab/ledger.py, tools/lab/tests/test_dispatched_by.py, tools/lab/tick.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: ledger.py writes the four v3 fields only with ledger_v3_fields on, has the checkpoint helpers, and the lab suite is green.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 257
review: none
```

=== ISSUE: V3-18: Lead pilot report from the ledger ===
**`tools/lab/collect.py` gains a pilot report: what the Lead resolved, what it handed over, and tokens per item by model beside the Architect.**

0034 is PROPOSED. This task builds a report that nothing runs yet. Without the new flag, `collect.py` output is unchanged
(the build job's export step at `agent-build.yml:157-165` uses it).

## What
1. `pilot_report(lines, start, end, baseline_days=7) -> str`. It is pure. Lead runs are lines with `kind: architect` and
   `role: lead`; Architect runs are those with `role: architect`. Items are the numbers in each run's `seen` keys
   (`<n>:<ident>:<labels>`, `tick.item_key`).
   - **Resolved by the Lead:** an item seen by a lead run in the window and not seen by an Architect run after it.
   - **Handed over:** an item seen by an Architect run after a lead run saw it.
   - **Tokens per item by model:** each run's `by_model` tokens, split evenly over its seen items. Report the Lead in the
     window, the Architect in the window, and the Architect over `baseline_days` before `start`. Use `ledger.sum_reported`:
     an unreported value prints "not reported", never 0.
   - Then list the lead runs (time, model, `escalation`, items).
2. `main` gets `--pilot START[,END]`, which also writes `OUT/pilot.md`. Without it, the files written are exactly today's.

## Why
§6.4 Pilot and P24: the pilot numbers must be readable. The seven-day meter reading and reverts traced to a lead approval
are outside the ledger and stay with W2.

## Tests first (new `tools/lab/tests/test_collect_pilot.py`; build lines like `test_collect.py:14-26`)
- `test_resolved_and_handed_over`
- `test_tokens_split_per_item_by_model`
- `test_architect_baseline_before_start`
- `test_unreported_tokens_print_not_reported`
- `test_window_bounds`
- `test_main_without_pilot_writes_todays_files_only`

## Not allowed
Do not edit `tools/lab/tests/test_collect.py`: V3-01 owns it. No edit to `ledger.py` or `tick.py`. No change to
`summarise` output. No skipped test.

## Done when
The new tests pass, and `test_collect.py` stays green.

**Read first:** 0034 §6.4 (Pilot), §6.7, §8.3 P24; F23.

## Task block
```
paths: tools/lab/collect.py, tools/lab/tests/test_collect_pilot.py
read_first: proposals/0034-workflow-v3.md, tools/lab/collect.py, tools/lab/ledger.py, tools/lab/tests/test_collect.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: collect.py --pilot writes the pilot report, default output is unchanged, and the lab suite is green.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 258
review: none
```

=== ISSUE: V3-17: Worker core for the Pi and the Windows laptop ===
**A new `tools/lab/lab_worker.py`: the external worker's core (§6.5), with provider adapters, venues, typed outcomes, a token-free model process and no run caps.**

0034 is PROPOSED. This task builds a library that nothing runs yet. W4 adds Tick's side (writing the claim record, fencing,
presence lines). `codex_worker.py` stays as it is.

## What
1. **Assignments.** `parse_claim(body)` reads `Claim: #<n> epoch:<e> holder:<role>/<provider>/<venue> expires:<ISO>`.
   `holder:none` means released. `current_claims(comments, app_login)` keeps only comments by the App login (only Tick writes
   claims) and takes the highest epoch per item. Two records with the same epoch make that item a conflict: skip it and report it.
   `my_assignments(claims, venue, now)` keeps the unexpired ones for this venue. Claims are read with one strict `get_all` on
   the board comments. Tasks are read with `snapshot.build`.
2. **Adapters.** `ClaudeAdapter` builds `argv(prompt, model)` from `cfg.get("claude_command", "claude -p")` plus `--model`.
   `CodexAdapter` reuses `codex_worker.codex_argv` and is enabled only if `cfg.get("codex", {}).get("enabled", False)`.
3. **Outcomes.** `Outcome` is a `str` Enum with `offline`, `launch`, `auth`, `limit`, `ok`. `classify(started, exit_code, tail,
   reachable)`: no GitHub → `offline`; the process did not start, or its provider is off → `launch`; an auth pattern → `auth`;
   `cfg.get("limit_regex", codex_worker.DEFAULTS["limit_regex"])` → `limit`; exit 0 → `ok`.
4. **Token-free model process.** `model_env(environ, cfg)` drops `GH_TOKEN`, `GITHUB_TOKEN`, every `GH_*`/`GITHUB_*` name, and
   `cfg.get("worker", {}).get("strip_env", [])`. `Runner(codex_worker.ProcessRunner)` overrides only `start`, using the adapter argv and `env=model_env(...)`.
5. **Plan.** `plan(state, assignments, now, cfg)` is pure. It starts work up to `cfg.get("worker", {}).get("slots", 1)` and has
   **no** 5-hour or weekly caps (F3, B4). It drops a run whose claim is gone or superseded.
6. **CLI.** `--venue {pi,windows} --config PATH [--once] [--dry-run]`, with fakes in dry run. It makes no GitHub writes:
   outcomes go to the local state file and the log. W4 posts them.

## Tests first (new `tools/lab/tests/test_lab_worker.py`; fakes like `codex_worker.FakeGitHub`/`FakeRunner`)
- `test_claim_parse_and_latest_epoch_wins`, `test_same_epoch_is_conflict`, `test_owner_written_claim_ignored`
- `test_released_and_expired_not_assigned`, `test_other_venue_not_assigned`
- `test_no_run_caps` (ten assignments in five hours all start as slots free)
- `test_model_env_has_no_github_token`, `test_runner_passes_stripped_env` (a `sys.executable` child prints its env)
- `test_each_outcome` (offline, launch, auth, limit, ok), `test_codex_off_is_launch`
- `test_dry_run_once`

## Not allowed
No edit to `codex_worker.py`, `snapshot.py`, `tick.py`, `publish.py`, `config.json` or `.github/**`. No push, PR or comment
from the worker in this task. No device or audio access. No skipped test.

## Done when
The module and its tests exist, `test_codex_worker.py` is unchanged and green, and the lab suite is green.

**Read first:** 0034 §6.1 (External workers), §6.5, §8.1 Stage 6; F2, F3.

## Task block
```
paths: tools/lab/lab_worker.py, tools/lab/tests/test_lab_worker.py
read_first: proposals/0034-workflow-v3.md, tools/lab/codex_worker.py, tools/lab/snapshot.py, tools/lab/tests/test_codex_worker.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: lab_worker.py plans claimed work per venue with typed outcomes, no run caps and no GitHub token in the model env.
effort: heavy
merge: architect
depends: none
release: auto
runner: any
order: 259
review: none
```

=== ISSUE: V3-19: runner pi and runner windows in the task block ===
**`tools/lab/block.py` accepts `runner: pi` and `runner: windows`, with `local` kept as the old name for `windows`.**

0034 is PROPOSED. This task builds library code. The new values are refused until the worker is enabled, so no current run changes.

## What
1. `ENUMS["runner"]` becomes `("any", "cloud", "local", "pi", "windows")`.
2. In `parse_block`, `pi` and `windows` are an error (`runner pi needs the worker (Stage 6)`) unless
   `load_config().get("worker", {}).get("enabled", False)` is true. `local` stays valid and **is stored as written**. Tick,
   `snapshot.py` and `codex_worker.py` compare against `"local"` (`tick.py:943,968,1377`; `snapshot.py:137`; `codex_worker.py:285`).
3. Add `venue_of(runner) -> str`: `local` and `windows` → `windows`; `pi` → `pi`; `cloud` → `hosted`; `any` → `any`.

## Why
§6.5 Triggers and D10. Before W4, Tick would send a `runner: pi` or `runner: windows` task to a hosted builder, because it
tests only `local`. The config gate keeps such a task from being filed early.

## Tests first (add to `tools/lab/tests/test_block.py`; patch `block.load_config` or `block._CONFIG` as needed)
- `test_pi_and_windows_refused_while_worker_off`
- `test_pi_and_windows_accepted_with_worker_on`
- `test_local_still_parses_and_is_kept_as_local`
- `test_venue_of_each_value`
- `test_bad_runner_still_refused` (keep `runner: gpu`)

## Not allowed
No edit to `tick.py`, `snapshot.py`, `codex_worker.py` or `config.json`. Do not rewrite `local` to `windows` at parse time.
No skipped test.

## Done when
The new tests pass, and `test_block.py`, `test_tick.py` and `test_codex_worker.py` stay green.

**Read first:** 0034 §6.5 (Triggers), §8.1 Stage 6, §9 D10.

## Task block
```
paths: tools/lab/block.py, tools/lab/tests/test_block.py
read_first: proposals/0034-workflow-v3.md, tools/lab/block.py, tools/lab/tests/test_block.py, tools/lab/tick.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: runner pi and windows parse only with worker.enabled, local is unchanged, and the lab suite is green.
effort: standard
merge: architect
depends: none
release: auto
runner: any
order: 260
review: none
```

## Choices the drafter made where 0034 was silent
Each is a default the Architect may change when filing.
1. `runner: any` and `review: none`, as the WR tasks used. While Codex is off, `any` means a hosted job.
2. Keys that default to off, each read with `cfg.get`: `approval_role_marker`, `reviewer_needs_lead`,
   `lead.enabled`, `pack_recovery`, `ledger_v3_fields`, `worker.enabled`.
3. Default lists read with `cfg.get`: `owner_merge_paths`, `design_record_paths` (a new name),
   `lead_doc_paths`.
4. The role marker is a last line `Lab role: <role>`. Model text that matches `lab[ -]?role:` is refused.
5. The Lead's docs PR uses the branch `lead/run-<id>`. Tick does not merge it before W2.
6. Entries: words are case-insensitive; tokens come in any order; a link is an `https://` URL or `#n`; the
   folded state keeps the last 20 closed and the last 50 unparsed entries.
7. Owner answers: a fixed list of generated prefixes, and a 120-second window around a close
   (`owner_close_window_seconds`).
8. The Lead's model rule: two or more attempts, or two or more fix rounds, counted separately.
9. Ledger: `duration` in seconds; `venue` is `hosted` when `GITHUB_ACTIONS` is set.
10. Pilot report: tokens are split evenly over a run's items; the Architect baseline is the 7 days before
    the pilot.
11. Worker: `holder:none` releases a claim; two claims with the same epoch are a conflict and the item is
    skipped; the runner reuses `codex_worker.ProcessRunner`.

Signed: claude-planner (Fable), 2026-12-02
