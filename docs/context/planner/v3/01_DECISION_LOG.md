<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Workflow v3: decision log, 2026-11-29 to 2026-12-02

This file condenses about 110,000 characters of #929 and the plan-0032 thread on #1038. Read it instead
of those threads. Each entry gives the source link, what was decided or asked, and the owner's reasons in
their own words where those reasons explain a choice. Under "Superseded by" a later entry replaces an
earlier one. **Status words:** *ruled* = binding and in force; *direction* = the owner's wish for v3,
held under the #929 HOLD; *input* = an agent's analysis.

Every comment on #929 and #1038 is posted from the owner's GitHub login. Use the signature line to tell
who wrote it (see 02, fact F4). "Recorded on behalf of the owner by ChatGPT" means the owner dictated it.

## A. Before #929 became the workflow thread

**A1. Directive of 2026-11-29 (#929 body; `04_OWNER_DIRECTIVE_2026-11-29.md` on the PR branch). Ruled:
plan 0028, A156.** Keep building without waiting on the owner. Promote modules continuously. M6 and M8
are ongoing work. Studio, panels, scripting and stability come first. The owner's review is a follow-up,
not a gate. The owner answered "1-yes, 2-yes" (plan 0028 and GC-2). Since then the owner has **paused
product work** after the tasks already running finish
([7327103790](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7327103790)). The pause is
still in force.

**A2. Plan 0032, the "fable:run" of 2026-12-01 (#1038 review 6126121795;
[`proposals/0032`](../../../../proposals/0032-workflow-revision.md)). This is the initial plan this pack
reviews.** What it found: 1.3% of scheduled Ticks were delivered; four separate pieces of code each work
out "what is waiting"; `CURRENT.md` was 136 KB; the lab suite ran in no CI job; Architect runs had a median of
923k tokens, and 6 runs held only lead items. Its principles: one dispatcher and one live state; scripts
find work and models do bounded work; local machines add capacity and are never a dependency; timers
measure elapsed time; try a mechanism before ruling on it; four kinds of document, each with one home.
Stage 1 is WR-1 to WR-13. Stage 2 is one snapshot and small documents. Stage 3 is roles and the laptop.

**A3. Owner clarifications on #1038, 2026-12-01 10:04Z. Direction, kept as the reasons behind v3.**
- "I want fewer moving parts, not more." Improve and reuse the existing local dispatcher before building
  new infrastructure.
- Local Claude is for "additional execution capabilities and flexibility … We've needed local Architect
  sessions quite often, and right now I have to manually launch all of them. I want to reduce that
  dependency on me."
- "Neither local Codex nor local Claude should become a single point of failure." Keep four failures
  distinct: device offline, launch failed, auth failed, limit reached.
- "We don't necessarily need to preserve the existing structure just because we've already implemented
  it." Codex should not feel obliged to take routine builder work. "I don't want to introduce excessive
  restrictions before we have real evidence of usage problems." "I also don't want us to make agents so
  narrowly scoped that they lose the ability to identify related problems."
- The board must tell apart in review, changes requested, correction underway, and ready for the owner.
  (Fixed since by WR-4 and WR-5.)
- Rewriting the docs is "one of the bigger priorities". "I don't want us to keep adding more instructions
  every time we discover a problem without reconsidering the existing instructions as a whole."
- Keeping docs current: a Haiku helper is acceptable, but "I prefer an approach that avoids unnecessary
  inference."

**A4. Owner answers to 0032, 2026-12-01 13:10Z. Ruled.** R1 = B: the Architect does lead work; revisit
after a week of numbers. R2 = A: another engine reviews control paths and the owner merges them. R3 =
yes. R4 (one laptop dispatcher for both CLIs) = **undecided**. R5 = yes: no per-run CURRENT entry. R6 =
yes: tools/lab and docs PRs merge on a Codex `Reviewed ok` plus a green lab suite. R7 = yes: workflow
experiments run in wirescape-test. Review rule: Codex may do Architect reviews, and so may Sonnet (Haiku
for small checks). The Architect is needed only when a result differs from what was expected or touches
dependencies, design or contracts.

**A5. A187, roles revision, 2026-12-01. Ruled, live.** The ladder is owner → Architect (needed only for
(a) a deviation, (b) a change beyond the task, (c) a new design or rule, (d) acceptance, (e) approving
work Codex wrote) → Codex lead while online (settles and approves the rest; not its own work, not
`.github/**`, not role files) → independent reviewer (findings only). The owner merges `.github/**` and
role files after another engine's review. *Superseded in part by C6 (direction):* Codex is disabled by
default, so in v3 the "Codex lead" rung becomes a provider-neutral Lead.

## B. #929 as the workflow thread (2026-12-01)

**B1. Cross-repo autonomy, local dispatch, shared inbox, reviewer escalation
([7326229462](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7326229462)). Direction.**
- A pull-based delegation bridge: the Lab records a request; the receiving repository's trusted script
  validates it and runs it with its own Tick and credentials; results come back by read-only polling.
  Stable IDs, dedup, path allowlist, provenance. No cross-repo write token in any model job.
- One Python dispatcher with Codex and Claude adapters.
- One shared Architect/lead inbox (consider #265); routine questions are answered on the existing item.
- Deterministic classification of every `needs/*` item. "Do not wake a model just to inspect healthy CI."
- Fix owner-answer detection: agent comments posted under the owner's login are not owner decisions
  (seen on #1036).
- An hourly gpt-reviewer as backup. Reviewers may request an urgent Architect run. Suggested trigger:
  fewer than 3 build or fix tasks running **and** at least 2 Architect-blocked items, **or** a whole
  lane or pipeline blocked.
- Separate usage pools. Rename `gpt-lead` to `codex-lead`.

**B2. HOLD ([7326770264](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7326770264)).
In force.** B1 and everything after it are for review only. Nothing is implemented, queued or dispatched
until the owner explicitly approves after review. "Do not treat a favorable review as owner approval."

**B3. Pre-Fable handoffs, input.** codex-lead
[7327103790](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7327103790) and the
Architect [7328423575](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7328423575),
which carries ten questions for Fable. These security gaps may apply to the lab too:
1. Settings on a PR head can add hooks that run outside the sandbox.
2. The Read tool can see `/proc/self/environ`, so model-written public output needs a trusted secret scan.

These are verified for the lab in 02, fact F6.

**B4. Workflow v3 owner note
([7328747852](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7328747852)). Direction.**
- An owner-started session in any role is a legitimate temporary assignment. It records engine, venue and
  scope, and grants no permanent authority.
- A Claude lead acts as fallback. Only one lead owns an item at a time, with safe takeover.
- **Observe usage; do not restrict it.** No new quotas or scheduling rules until the owner has seen
  several days of data. Running out of provider quota is an availability state, not a policy.
- A versioned workflow and ledger cutover. Archive old versions and do not double-count.
- A permanent workflow-monitoring issue, separate from the board, the ledger and the inbox. Entries have
  an ID, severity, status and owner flag. Both startup scanners read it, and a failed scan is never
  shown as empty.
- Relax over-strict role text so that leads can review and the Architect can cover lead work. Approving
  routine validation is not a waiver and not a merge.
- Temporary GPT builders: owner-started, nonurgent tasks only. Five hours idle is a *flag*, not an
  automatic reclaim.

**B5. codex-lead re-review
([7328970313](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7328970313)). Input,
verified.** Code gaps: claim release, label-only scanners, owner-answer authentication, the old signature
and caps, and the #1125 `needs/lead` mismatch. 02 confirms each one at current main.

**B6. Two document inventories by gpt-reviewer
([7329620233](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7329620233),
[7329669966](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7329669966)). Input.**
These are condensed as checklist A1–A24 and B1–B28 in #1142. 0034 Appendix A maps each line to a
section.

## C. The last owner directions (2026-12-02). These supersede earlier ones where they conflict.

**C1. Draft holder #1142 (Architect, owner 2026-12-02).** #929 remains the working thread. #1142 holds
the final package once its entry criteria are met.

**C2. A197 (ruled, workshop).** "A model-written report is only a diagnostic." Claims about boundaries,
claims, takeover and monitoring must come from trusted deterministic state.

**C3. Repository-first, provider-neutral roles
([7335229503](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7335229503)). Direction,
and it supersedes Codex-first.**
1. Claude repository agents are the default workforce in every role. Codex stays prepared but is
   **disabled until the owner asks**. "Codex availability alone is not authorization to dispatch it."
2. Provider is not a role. There is one definition per role. `CLAUDE.md` and `CODEX.md` are short
   provider entrypoints.
3. GPT chat agents remain an optional manual route: no worker and no trigger.
4. Minimise external execution. Normal work and recovery must run with both laptop CLIs offline. The
   workshop is the venue for workflow experiments. When external execution is needed, Claude is the
   default provider. "Do not assume an unattended cloud dispatch route is available until validated."
5. The board shows separate local and cloud Claude presence. Availability, role assignment and dispatch
   authorisation are three separate things.
6. A universal `MONITOR.md`, run on the owner's schedule, never a dependency.

**C4. Lead execution
([7335930931](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7335930931)). Direction.**
- Sonnet by default and Opus for known complexity. A deterministic script chooses the model. No Haiku
  lead and no AI routing layer.
- A Sonnet lead may use Opus subagents, delegate work to builders, or ask for an Opus lead run.
- The model does not change the role's authority.

**C5. Monitor modes
([7336182224](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7336182224)). Direction.**
One `MONITOR.md` with two modes:
- `gpt-monitor-review`, about every 3 hours: missing reviews, workflow health, the assessment issue.
- `gpt-monitor-docs`, about hourly: reconciles docs after merges and rulings; does no PR reviews.

Both may comment, prepare doc corrections, fix verified stale state at its source, and request
escalation. Neither may create new authority.

**C6. Consolidated Claude-first summary
([7336241451](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7336241451)). The
owner's accepted baseline for review.** It has a role table (Architect Opus; Lead Sonnet/Opus;
builders by tier; technical reviewer Sonnet; design reviewer Opus; Monitor GPT; Planner Fable; Owner)
and the continuous-development loop. Its state surfaces: board = live; ledger = usage; inbox =
operational; assessment issue = workflow flags. It ends with twelve flags to resolve before activation.
Its assessment: "the primary optimization is an autonomous Claude Lead handling routine operations so
Opus Architect runs focus on actual design authority." Schedules, renames, model defaults and run
estimates are recommendations, not rules.

## D. Still in force while v3 is drafted
- The #929 HOLD (B2) and the product pause (A1).
- A187, which is live. Its Codex rung is unused while Codex is offline, so today the Architect does lead
  work (R1-B).
- R2, R5, R6 and R7 as ruled. R4 is undecided; C3.4 narrows it to a Claude-first, opt-in route.
- Fixes to reliability and security already under way continue under #1038 §9 approval ("credential
  isolation", "Tick reliability", "usage accounting").

## E. Thread state after this log
These later comments are not covered above. Read only those newer than
[7336241451](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7336241451).

Signed: claude-architect, 2026-12-02
