<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0040: What the 2026-12-05 production window teaches, and the first fixes

Status: **accepted** (owner, 2026-12-05 21:42Z on #1534: steps 1–6, the Lead model change included).
Steps 1–6 are in force (rulings A275–A280, [RULINGS](../docs/workflow/RULINGS.md)); written by
claude-architect, 2026-12-05, cloud session. Source: the owner's `architect:run` sessions of 2026-12-05 ET
asking for a review of the two reports linked on #1381: the evidence report (branch
`claude/ecstatic-hypatia-13aqm6`, `facts/workflow/production-cycle-evidence-2026-12-05.md`, commit
`054fd26`) and the Fable run's analysis (`reports/workflow-analysis-2026-12-05.md`, `b16940f`).

Method: twelve Sonnet scouts checked the evidence report against the ledger (#856), `main`, the PR records
and `tools/lab/**`, and checked each Fable claim and fix against the code. The Architect read their
summaries and checked the deciding lines at the source. Window: 2026-12-05 06:05Z–15:43Z (01:05–10:43 ET).

## 1. Findings
1. **The evidence report is accurate.** Every headline number reproduces from #856 (102 hosted jobs,
   $38.62; Lead $12.57, 20 of 28 runs on Opus; 62 branch updates on the nine DSP PRs; 16 of 23 fixers
   pushed nothing; 14 Lead runs before the first approval). Its §13.3 docs conflict is real (#1501 went
   dirty after #1502 merged; #1474, #1487, #1497, #1499, #1501 closed unmerged).
2. **Where the nine DSP PRs (#1488–#1496) waited** (about 51 PR-hours; partly inferred from comment times):
   benchmark declaration 35%, CI running on a new head 23%, independent review 13%, Lead hold 10%,
   fixer 5%, branch update or merge 4%, red `main` 3%, Lead approval while green 2%, design review 0%.
3. **The declaration wait came from the plan's shape.** MIX-0 (#1483) merged stubs of all nine modules,
   so each real module was compared with its own stub (+174% to +1858%). A module with no stub in base is
   reported "new, head-only" on its own PR and held to +1% from the next PR on
   (`bench/m1/paired.py:143-180`, `:181-216`). LOGIC-0 (#1531, PR #1533) repeats the stub pattern for six
   modules.
4. **Builders cannot run the native build.** The step that stages `build/deps-cache` runs only for tasks
   with `inputs: wirescape-test` (`.github/workflows/agent-build.yml`, "Native dependency sources", A181).
   Every MIX builder, and the LOGIC-0 builder, handed off `partial`, and each such PR waits on a Lead hold.
   The nine DSP PRs are `merge: lead`: Tick merges them on green alone (`tick.py:1132-1144`), so with a
   `done` handoff the Lead has no step on them.
5. **The Lead is the largest cost everywhere.** Since v3 started: $47.64 of $123.11 (39%); 42% outside the
   window; Opus is 87% of Lead cost on every day. The pack goes to Opus when any one item has 2 attempts,
   2 fix rounds, heavy effort, `escalate: opus`, or is stale or failed (`tick.py:2120-2138`,
   `model_select.py:25-45`). In the window 18 of 28 Lead runs only routed or restated a block ($7.89).
6. **A merge of `main` by Tick resets the per-head records.** Review, fixer guard, Lead and Architect wake
   keys and the stuck label are all keyed on the exact head; only the approval carries over
   (`approval_carries`, `tick.py:269-283`). 25 of 26 re-reviews were on merge-of-`main` heads (4 of 10
   review jobs, $1.79). 12-05 had 66 branch updates against 2 and 16 on the two days before.
7. **Two Tick defects.** (a) `main_moved` (`tick.py:1313-1315`) compares dates, not ancestry: #1493's merge
   head missed a declaration that landed 2 s later and waited 39 min. (b) A trusted `Changes requested:`
   comment without the `changes-requested` label never reaches a fixer (`tick.py:1234`): #1496 waited
   134 min.
8. **A canary would not have helped.** MIX-0 was one; it hit the offline build and the plan did not change.
   The red `main` came from MIX-0 with TEST-PIN #1484, not from siblings. All three problems were
   knowable from the repo when the plan was filed.

## 2. The Fable proposal, item by item
| Item | Decision | Reason |
|---|---|---|
| Q1 canary | replaced by §3 step 1 | A filing-time check finds what a canary finds, without idling slots (A218) |
| Q2 Lead on Sonnet | kept, as step 3 | `opus_after` alone is not enough: stale and failed also escalate |
| Q3 fewer full reviews | dropped | Reverses the owner's 0037 §6; full reviews wrote A265, A268 and A274; $10.77 since v3 |
| Q4 fixer stop | folded into step 5 | The no-push guard exists; it resets on a Tick-made head |
| Q5 quieter Lead wakes | folded into step 5 | Same cause |
| Q6 fewer branch updates | dropped | The unblocking declarations were docs-only commits; updates are the only combined-state test |
| Q7 build deps | kept, as step 2 | Not a runner image: one `if:` in `agent-build.yml` |
| Q8 one file per ruling | deferred | A267 already serialises Architect docs PRs |
| M1 automatic ceiling | dropped | Not needed once a module carries no stub baseline (§1.3); close to "never loosen to pass" |
| M2 shared-red breaker | deferred | Revisit after step 5 |
| M3, M4, M5 | deferred | |
| Lead role B or D | deferred | Decide after one cycle with the wake reason logged (steps 3 and 5) |

## 3. Steps
**Now (on approval)**
1. **Filing check and the LOGIC set** (design record; the Architect writes it).
   - For any plan that fans out three or more siblings, the filer writes in the scaffold issue, for each
     check the sibling paths trigger: does a correct PR pass it without another role, and does every
     `must_pass` line run on the hosted builder? A "no" is fixed or ruled before the siblings are filed.
   - LOGIC-1 to LOGIC-6: the stub-baseline red is expected. Once all six PRs have an M1 number, one
     Architect run declares all six (A268 `basis: stub`, 1.3 × measured, rounded up to 50) in one docs PR.
     Overturned if a graph or fixed row is red on a LOGIC PR.
2. **Stage native build deps for every native task** (`.github/workflows/agent-build.yml`, the
   "Native dependency sources" `if:` widened to task paths under `native/ engine/ host/ modules/ sdk/
   tests/native`; about one line; protected, so the owner merges after an independent review).
   Stopgap until it merges: `inputs: wirescape-test` in the LOGIC task blocks. Proof: the next native
   builder hands off `done`. Overturned if the sandboxed build still needs the network.
3. **The Lead goes to Opus only on purpose** (task, `merge: architect`; `tools/lab/model_select.py`,
   `tick.py` `lead_pack_model`, tests). Only `escalate: opus` and heavy effort pick Opus; attempts, fix
   rounds, stale and failed no longer do. The Lead dispatch records the model reason. Models need the
   owner's word (A227). Overturned if Sonnet Lead approvals are later undone by the Architect.

**Next (one Tick PR at a time; they share `tick.py`)**

4. Fix the two defects of §1.7: decide "main moved" by ancestry (`behind_by`); route a trusted
   `Changes requested:` newer than the last dispatch to a fixer without the label.
5. **A merge of `main` is the same content.** Where `approval_carries` holds, the fixer no-push guard, the
   Lead and Architect wake keys and the stuck label carry to the new head, unless the verdict changed.
   Lead dispatch records `fresh` and `wake`.
6. Review carry-over on merge-of-`main` heads, by a ruling; `tools/lab/**` PRs stay exact-head.

**Later:** a design note on stub scaffolds versus self-registering module PRs; the Lead role after one
cycle with wake reasons; the shared-red breaker only if still needed.

## 4. Expected effect (estimate, not a measurement)
The same 9.6-hour cycle under steps 1–5, from per-role means on #856:

| Agent | Window | Expected |
|---|---|---|
| Lead | 28 | 10–16 |
| Architect | 12 | 6–8 |
| Builders | 19 | 19 |
| Fixers | 23 | 7–10 |
| Independent review | 9 | 5–9 (5 only with step 6) |
| Workflow reviewer | 10 | about 5 (stable cadence) |
| Total jobs, cost | 102, $38.62 | about 52–67, $19–24 |

Measured after the first LOGIC batch, using the model and wake reasons that steps 3 and 5 record.

## 5. Not measured
Cloud Architect session usage; whether `deps-cache` alone makes the sandboxed build work; whether Sonnet
Lead judgement on approvals holds; the per-run cause of the 20 Opus Lead runs (not recorded today).

## 6. Needs the owner
1. Approve this proposal: steps 1–3 now, steps 4–6 next.
2. Your word on the Lead model change in step 3 (A227).
3. Merge the step 2 workflow PR once it has an independent review.
4. Whether to land the evidence report as its own facts PR.

Signed: claude-architect, 2026-12-05
