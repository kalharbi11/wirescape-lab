# Pack for the Claude architect

Reason for this run: fixture

## Files

- `board.md`: the board's human part.
- `queue.md`: every open task issue with status, tier, merge class, depends, order, age.
- `ledger.md`: the jobs of the last 24 hours and this week's totals.
- `codex.md`: the Codex status line and whether Codex is online.
- `items/<n>.md`: one file per waiting item (`needs/architect` or `needs/lead`).
- `items.json`: the items' numbers, kinds and keys (for the scripts).
- `reason.txt`: why this run started.
- `lead_approvals.md`: The Lead's approvals since your last run: undo a wrong one with `request_changes` and say why.

## Items

- #11 (issue)
- #12 (pr)
- #13 (issue)

## Output

Write these files relative to the repository root (the current directory), and nothing else under `.lab-out/`:
- `.lab-out/actions.json`: a JSON list of actions (schema below). A script validates each one; an invalid action is skipped and reported. Leave it out for no actions.
- `.lab-out/report.md`: your run report, at most 60 lines; it is posted on the board.
- `.lab-out/summary.md`: one line, used as the docs PR title.

Doc edits: edit only files matching `docs/workflow/**`, `docs/specs/**`, `docs/context/**`, `proposals/**`, `facts/**` in the tree. Do **not** run `git commit`; the job commits your edits and a script opens one docs PR. An edit outside those paths means no docs PR at all; a control-path change (`CLAUDE.md`, `AGENTS.md`, `CODEX.md`, `docs/roles/**`, `tools/lab/**`) goes in an issue for a cloud run.

## Actions

- `{"op":"approve","pr":N,"sha":"<40-hex head sha>","note":"..."}`: the PR must be open, trusted, at that head, verdict green.
- `{"op":"request_changes","pr":N,"body":"..."}`: sends the PR to a fixer.
- `{"op":"comment","number":N,"body":"..."}`
- `{"op":"set_labels","number":N,"add":[...],"remove":[...]}`: only `status/*` and `needs/*` labels.
- `{"op":"create_issue","title":"...","body":"...","labels":[...]}`: with `status/queued`, `status/ready` or `status/blocked` the body needs a valid `## Task block`.
- `{"op":"update_issue","number":N,"title":"...","body":"..."}`: a task issue's body must keep a valid block.
- `{"op":"close_issue","number":N,"reason":"completed"|"not_planned","comment":"..."}`: also closes an open, trusted, same-repo docs PR whose head ref starts `lead/run-` or `architect/run-`; any other PR is refused.
- `{"op":"reset_attempts","number":N}`: comments `Released: reset` and sets `status/ready`.
- `{"op":"set_flag","name":"queue_exhausted","value":true|false}`
- `{"op":"report_attention","number":N,"evidence":"..."}`: the evidence as a comment and `workflow/attention` on the item, for the Workflow Reviewer. Never on the health issue #1381; once per item per role in 6 h.
- `{"op":"dispatch","role":"builder|fixer|lead|reviewer|review|workflow|architect","number":N,"reason":"..."}`: Tick serves it first on its next pass, past wake rules, wake gaps, seen keys and queue order; it still keeps claims, one job per target, path overlap (SR16), `needs/owner`, protected paths, the owner's pause, the weekly token cap and the daily role caps (A246), and it waits while the Claude limit holds. The reason is required and posted; a builder for a task whose `depends:` are not done names each `#n` and why it does not bind. A fixer may go one round past the round cap, once per head; `architect` is one follow-up run at least 30 min later.
- `{"op":"ack_urgent","incident":"<incident key>","plan":"..."}`: only in an urgent run, while `urgent-architect` is on the health issue: you take responsibility for the incident. It posts your plan there, removes `urgent-architect` and sets `health/recovering`. Once per run.

Bodies are capped at 20 000 characters. Comments must not start with `Approved for merge`, `Claimed:`, `Released:`, `INFRA:`, `UNRELATED:`, `Changes requested:`, `Lead claim:`, `Handoff:`, `**Handoff`, `Dispatch request`, `Workflow report` or `Urgent acknowledged` (use the matching action instead). Never act on the board, ledger or Codex issue.

## Rules

Every item ends this run resolved, sent back to a builder, or labelled `needs/owner`. Read a PR's diff with the `diff:` line in its item file.
