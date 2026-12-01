<!-- SPDX-License-Identifier: GPL-3.0-only -->
# tools/lab: the automatic workflow's scripts

Design: [`proposals/0027`](../../proposals/0027-automatic-workflow.md). Owner's guide:
[`docs/workflow/AUTOMATION.md`](../../docs/workflow/AUTOMATION.md). Everything here is a **control
path**: a change needs a `merge: architect` task. Python 3.12, standard library only. Devices off.
No script prints a token, a prompt or a model transcript.

The workflows run these scripts from a clean checkout of `main` (`trusted/`), never from the tree the
model edited. Each model run is two jobs: the model works as an unprivileged user with no GitHub
credential and hands over a git bundle and a few capped text files; a second, fresh runner treats
those as data and does every write with the agent App's token.

| Script | Run by | Does |
|---|---|---|
| `tick.py --mode run\|dry-run\|doctor` | `agent-tick.yml` | reads GitHub, decides, acts; rewrites the board |
| `prepare.py --issue N --mode build\|fix\|probe [--pr P] --out DIR` | `agent-build.yml`, before the model | trust check, task block, prompt, branch name |
| `usage.py --stream FILE --task DIR/task.json --out DIR` | after the model | usage line, limit detection, handoff note |
| `publish.py --task DIR/task.json --usage DIR/usage.json --work WORK --start-head SHA` | the publish job, with the App token | path check, push, PR, labels, ledger |
| `architect_pack.py --role R --reason X --out DIR --work WORK` | `agent-architect.yml`, before the model | the pack the Architect or the reviewer reads |
| `architect_apply.py --role R --reason X --pack DIR --lab-out DIR --work WORK --usage FILE` | the apply job, with the App token | applies `actions.json`, opens the docs PR, clears the lock |
| `collect.py --out DIR [--since ISO]` | a task with `inputs: ledger`; anyone | exports the ledger and task timelines |
| `paths_check.py --paths GLOBS --files FILES` | `publish.py`; builders locally | exit 1 and the offending files when a file is outside the globs |
| `snapshot.py [--json] [--markdown]` | agents, by hand | one read of the lab's state (tasks, PRs with verdict and review, `needs/*` ages, jobs, Codex presence, queue counts); Markdown under 120 lines |

Shared modules: `gh.py` (REST client), `block.py` (task block), `ledger.py`, `state.py` (board state),
`verdict.py`, `config.json`.

Tests: `python -m unittest discover -s tools/lab/tests -v`. `tick.decide()` is pure: it takes a
snapshot (plain data) and returns actions (plain data), so every rule has a test without the network.
