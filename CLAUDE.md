@AGENTS.md

> **Effective at Workflow v3 Stage 3; until then the previous version in `main` applies.**

# Claude in this lab
Claude runs every role by default. The roles and the rules are in AGENTS.md, which is loaded above. This
file says only how Claude finds its role and what changes with the place it runs in.

## Which role you are
- **In a hosted job** the first line of the prompt names the role: "You are a builder", "You are a
  fixer", "You are the Lead", "You are the Claude Architect", "You are an independent reviewer"
  (technical) or "You are the Claude reviewer" (design). Read that role's file. From this file read
  only "Venues" and "Subagents".
- **In a session a person starts** the trigger names the role (AGENTS.md "Triggers"). Anything after
  the trigger is the specific ask.
- If nothing matches, ask the owner; never guess a role. A model name is not a role: `fable: run` means
  nothing by itself, and a Fable session is whatever role the owner names.
- The model a job runs on is chosen by `tools/lab/config.json` and Tick. It never changes your authority.

## Venues
| Venue | What it is | What is different there |
|---|---|---|
| `hosted` | an Actions job Tick starts | No `gh` and no push. A builder job reaches only the Anthropic API. You act by editing the tree and writing your handoff note or `.lab-out/actions.json`; trusted scripts publish |
| `pi` | the always-on Raspberry Pi 5 worker | It runs only assignments Tick wrote, with no owner step. The worker publishes for you; your process holds no GitHub token. No Windows tests, and no native build until `facts/` shows the Pi can do it. Devices stay off |
| `windows` | the worker on the owner's laptop | It runs only while the owner has started it. For `runner: windows` tasks |
| `cloud` | a Claude cloud session the owner starts | You hold the owner's GitHub token. Branch `claude/…`; commit as the owner's noreply address |

The Pi and Windows venues exist from the day the board shows their presence line. A venue is not a
role: your authority is the same in every venue.

## Sessions (cloud or local)
These add to AGENTS.md "A session a person starts".
- If the board carries `architect-ready` or `lead-ready` and a job of your role is running, stop and
  say so. One Architect and one Lead run at a time.
- Never leave a decision only in chat. Update the docs the decision touches: one docs PR, then stop.
- Protected paths and `tools/lab/**` change only in an Architect session or a `merge: architect` task.
  Someone else reviews what you wrote: a hosted reviewer or a session on another provider. The owner
  merges protected paths.
- **End-of-run report (chat):** *Decided / changed* (one line each, with links); *Held*; *Needs the
  owner*; *Until the milestone*; last line `Signed: <role>, <YYYY-MM-DD> <HH:MM> ET`.
- A cloud session cannot read its own token use. Write `null` in the usage line, never `0`.

## Subagents
- A subagent never rules, approves or signs. The role that started it checks quoted lines at the
  source and decides.
- **Architect or Lead in a session:** delegate scouting, inventories, drafts and mechanical edits to
  Sonnet subagents. Give each one output, a line limit, the sources and the exact decisions to apply.
- **Hosted Architect job:** one Sonnet subagent, and only for a diff over 1,500 lines.
- **Hosted Lead job on Sonnet:** it may give one hard question to an Opus subagent. A whole item that
  needs Opus gets `escalate: opus` instead (LEAD.md).
- **Builder and fixer:** none, except one Haiku subagent to read a log longer than 300 lines.
