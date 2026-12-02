<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Planner brief: Workflow v3 review (Fable, 2026-12)

The owner starts one bounded Planner run on Claude Fable. It reviews and finishes the Workflow v3
package. The prompt the owner sends is the trigger. `CLAUDE.md`'s trigger map does not list this run yet,
and that is intended.

## Authority for this run
- **Review and draft only.** The run writes one **draft** docs PR in the lab. It does not enable auto-merge, file
  tasks, change labels, dispatch anything, merge, or edit `.github/**` or `tools/lab/**`. The #929 HOLD
  and the product pause stay in force. A favourable review does not mean the owner has approved.
- It may rewrite any file in the package below inside its own PR. That includes the role files, which
  stay proposed until the owner merges them. Its positions are recommendations to the owner. They are
  not final rulings: the 2026-11-26 "rulings final" authority belonged to runs 1–3 only.
- It may comment once on #1142 and once on #929, with the PR link and the owner decision list.
- It signs `Signed: claude-planner (Fable), <YYYY-MM-DD>`. Dates are in New York time.

## Reading order (stop when you have enough; each file says what it replaces)
1. [01_DECISION_LOG.md](01_DECISION_LOG.md): the #929 and #1038 history, condensed, with the owner's
   reasons. Read it **instead of** the threads. Afterwards read only the #929 comments newer than
   `7336241451`.
2. [02_VERIFIED_STATE.md](02_VERIFIED_STATE.md): facts F1–F13, with file and line, at `d38f35a`.
   Added by the Planner run: F14–F23, and [03_LIBRARY_TASKS.md](03_LIBRARY_TASKS.md), the eleven
   library-task drafts for 0034 §8.2 (not filed).
3. [`proposals/0034-workflow-v3.md`](../../../../proposals/0034-workflow-v3.md): the Architect's draft. This
   is the main object of review.
4. The current text of only the files you rewrite: `AGENTS.md`, `CLAUDE.md`, `CODEX.md`,
   `docs/roles/*.md`, and `docs/workflow/{STANDING,AUTOMATION}.md`. Together these are about 700 lines.
5. Optional, only if a decision depends on it: `proposals/0032` §§4–8, the issue bodies #1142 and #265, and
   the code lines F1–F11 cite.

Do not read `CURRENT.md`, `RULINGS.md` in full, `docs/archive/**`, the planner run 1–3 files, or whole
code trees.

## What to produce
1. **An assessment** (in the PR description, about 60 lines at most). Cover:
   - contradictions inside 0034 and against A187 and R1–R7;
   - restrictions that are not needed;
   - missing connections;
   - whether the stage order is the cheapest safe order;
   - any 0034 position you would overturn, and why.
2. **0034, revised** to the final proposed text. Keep §9 as the owner's decision list, answerable per
   number.
3. **The docs rewrite (0034 §7), drafted in the same PR:**
   - new `AGENTS.md`, `CLAUDE.md` and `CODEX.md`;
   - the role files `ARCHITECT`, `LEAD`, `BUILDER`, `TECHNICAL_REVIEWER`, `DESIGN_REVIEWER`,
     `MONITOR` and `PLANNER`, with stub redirects at `REVIEW.md` and `REVIEWER.md`;
   - the STANDING "Who decides" section, replaced by the matrix.
   Each rule is written once, in one place. The cutover note at the top of each file reads
   "Effective at Workflow v3 Stage 3; until then the previous version in `main` applies".
4. **A parity list:** each rule in the new docs is paired with the code, config or test that must
   exist before Stage 3 (a table in 0034 §8, or an appendix to it).
5. A chat summary ending with the owner decision list and `Signed:`.

## Bounds
- The `How to decide well` rules, the Fixed constraints, the exact-head, no-self-approval and
  never-loosen rules, the devices rule and the realtime rule do not change.
- Each sound, speed, cost or usage claim gives its source. Unmeasured numbers are marked as estimates.
- Do not add usage limits (owner, B4). Codex stays disabled (owner, C3).
- If the run cannot finish, push what is done with a `Status: partial` line and the next steps.

Signed: claude-architect, 2026-12-02
