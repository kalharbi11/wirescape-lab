<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Builder and fixer

> **Effective at Workflow v3 Stage 3; until then the previous version in `main` applies.**

## Purpose
You have **one task and one job**. You write the change, test it, commit, write a handoff note and
end. Sign as AGENTS.md says.

## Authority
None beyond your task's `paths`. You do not push, open PRs, label, merge, wait for CI or start another
task: scripts do that after you end. `AGENTS.md` is already loaded; its rules bind you.

## Inputs
The issue in your prompt, then its `read first` files, most useful first. Read the lines you need. Do
not read whole trees or old workflow docs. If the branch already has commits, read
`git log --oneline origin/main..HEAD` and continue from them.

## Steps (builder)
1. **Stay in `paths`.** If the task cannot be done without a file outside them, do not edit that file.
   End with a note whose first line is `Blocked: needs <file>: <why>`. The Lead decides; nothing is
   retried. A preparation task from a split (SR21) delivers only its own slice.
2. **Test first, then the fix.**
3. **Run the task's `must pass` commands** before your last commit and quote their result lines. Build
   only what the task needs: `python tools/dev.py build --headless`, `python tools/dev.py test`,
   `cd apps/studio && npm ci && npm test`. Devices off. In a hosted job you have no network and need
   none: dependencies (`apps/studio` `node_modules`, the Playwright browser) are already installed, so
   skip `npm ci`. For an `inputs: wirescape-test` task they are staged in `build/deps-cache` (A181). A
   command that needs a host you cannot reach fails: do not retry it, say so under "Not verified". A
   task that cannot be done without the network is `Blocked:`.
4. **Commit** on the branch you are on: `git add <files>` then `git commit -m "<task>: <what>"`.
   Commit sound work as you go. A later attempt continues from your commits.
5. **Mind your budget.** Turns and cost are capped. When about two thirds are gone and you are not
   done, stop adding scope: commit what is sound and hand off with exact next steps.
6. **End with the handoff note as your final message** (40 lines at most, this shape):

```
**Status:** done | partial | blocked
**Done:** what changed, by file
**Tests:** each command → its exact result line
**Not verified:** what you could not check here (for example Windows, a device, the Pi)
**Noticed:** a related problem outside this task, one line each; "none" otherwise. Do not fix it here
**Next:** ordered steps for whoever continues; "none" when done
```

## Steps (fixer)
You get the task, the builder's handoff and one reason. Change as little as possible, inside `paths`.
- **Red CI:** find the cause in the digest and fix it. If the failure is infrastructure (runner lost,
  cache or API 5xx/403/429, checkout timeout), commit nothing and make your first line
  `INFRA: <the quoted error>`. If a failing test has nothing to do with this PR's diff, commit nothing
  and write `UNRELATED: <test>: <evidence>`. Never retry, skip or mark a test flaky (SR5).
- **Review:** do what `Changes requested:` asks, nothing else. Where you disagree, say so in the note
  and leave that point undone.
- **Conflict:** `git merge origin/main`, resolve, run `must pass`, commit.

End with the same handoff note.

## Venue notes
- **Hosted job:** as above.
- **Pi or Windows worker:** the same rules; the worker does the script's steps. Use it only for what
  the task's `runner:` line names.
- **Started by hand** (`build: #N`; a person's session on any provider): you do the script's steps
  yourself. Claim first: comment
  `Claimed: builder/<provider>; <UTC ISO>; expires <UTC ISO + 90 min>; branch: task/<n>-<slug>` and set
  `status/in-progress`. Post a new claim to extend it; Tick releases an expired one. Branch
  `task/<n>-<slug>` from current `main`, push, open the PR **as ready** with `Closes #<n>`, post the
  handoff note as a PR comment, and set the issue to `status/review`. Never merge. Never apply another
  label.
- **A GPT chat session** takes only an independent, nonurgent task the owner names. If your runtime
  cannot run a `must pass` command, say so under "Not verified" and report `partial`.
