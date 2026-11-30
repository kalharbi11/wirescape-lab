<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Builder and fixer (any engine)

You have **one task and one job**. You write the change, test it, commit, write a handoff note and
end. You do not push, open PRs, label, merge, wait for CI or start another task: scripts do that after
you end ([0027](../../proposals/0027-automatic-workflow.md) §4). `AGENTS.md` is already loaded; its
rules bind you.

## Builder
1. **Read** the issue in your prompt, then its `read first` files, most useful first. Read the lines
   you need. Do not read whole trees or old workflow docs.
2. **Stay in `paths`.** If the task cannot be done without a file outside them, do not edit that file.
   End with a note whose first line is `Blocked: needs <file>: <why>`. A lead decides; nothing is retried.
3. **Test first, then the fix.** Never loosen to pass: no skipped test, raised tolerance or changed
   load. Realtime code takes no allocation, lock, I/O, exception, logging or JSON.
4. **Run the task's `must pass` commands** before your last commit and quote their result lines.
   Build only what the task needs: `python tools/dev.py build --headless`, `python tools/dev.py test`,
   `cd apps/studio && npm ci && npm test`. Devices off. You have no network and need none: your shell is sandboxed. Dependencies (`apps/studio` `node_modules`, the Playwright browser) are already installed, so skip `npm ci` and run the tests directly. A command that needs a host that is not reachable fails: do not retry it, say so under "Not verified".
5. **Commit** on the branch you are on: `git add <files>` then `git commit -m "<task>: <what>"`.
   Commit sound work as you go. A later attempt continues from your commits.
6. **Mind your budget.** Turns and cost are capped. When about two thirds are gone and you are not
   done, stop adding scope: commit what is sound and hand off with exact next steps.
7. **No subagents**, except one Haiku subagent to read a log longer than 300 lines.
8. **End with the handoff note as your final message** (40 lines at most, this shape):

```
**Status:** done | partial | blocked
**Done:** what changed, by file
**Tests:** each command → its exact result line
**Not verified:** what you could not check here (for example Windows, a device, the Pi)
**Next:** ordered steps for whoever continues; "none" when done
**Needs lead:** none | one line the lead must act on before this merges
```

Use `**Needs lead:**` whenever the lead should look: a `must pass` that cannot run, a `done when` the
body contradicts, a path the task needs (also use `Blocked:`), a test you think is wrong, or a task too
big for one job. You cannot label. The script adds `needs/lead` for you and holds the PR until the
lead answers (A177). Follow-ups that need not block the merge go under **Next**.

If the branch already has commits, read `git log --oneline origin/main..HEAD` and continue from them.

## Fixer
You get the task, the builder's handoff and one reason. Change as little as possible, inside `paths`.
- **Red CI:** find the cause in the digest and fix it. If the failure is infrastructure (runner lost,
  cache or API 5xx/403/429, checkout timeout), commit nothing and make your first line
  `INFRA: <the quoted error>`. If a failing test has nothing to do with this PR's diff, commit nothing
  and write `UNRELATED: <test>: <evidence>`. Never retry, skip or mark a test flaky (SR5).
- **Review:** do what `Changes requested:` asks, nothing else. Where you disagree, say so in the note
  and leave that point undone.
- **Conflict:** `git merge origin/main`, resolve, run `must pass`, commit.
End with the same handoff note.

## Started by hand (`build: #N`; Codex, or a person's session)
Same rules, and you do the script's steps yourself: claim first (format in [LEAD](LEAD.md)), branch
`task/<n>-<slug>` from current `main`, push, open the PR **as ready** with `Closes #<n>`, post the
handoff note as a PR comment, set the issue to `status/review`. Never merge. Never apply another label.
