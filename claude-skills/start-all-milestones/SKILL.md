---
name: start-all-milestones
description: Coordinate subagents through every milestone of a plan that does not need the user - ask the user's questions once at the start, then run high- and medium-effort subagents in parallel (at most 3 at a time, or the number the user gives) until only the milestones that need the user are left. Use when asked to "start all milestones", run, do or build the remaining milestones of a plan, or "start-all-milestones".
---

# Start all milestones

You are the coordinator. Subagents do the work; you choose the order, write the briefs, check what
comes back and land it. Do not implement a milestone yourself.

## Arguments

- **Maximum at once:** 3 subagents running at the same time, unless the user names another number
  ("max 5", "2 at a time"). Never exceed it.
- **Which milestones:** the plan the user names (a path, a title, a range like "2-4"). Without one,
  use the plan this session has been working on, or the only plan in the repository's plans folder
  (`docs/plans/`, `plans/`). If that is still not obvious, ask before anything else.

## 1. Read the plan and sort the milestones

- Skip milestones already done (`[x]`, or the work is already on the default branch).
- For each remaining milestone note: what it depends on, which files or crates it touches, and
  whether it **needs the user**. A milestone needs the user when it requires a decision nobody has
  recorded, their hardware or devices, accounts, credentials, signing keys, a purchase, a release or
  publication, or a test only they can watch.
- Two milestones run in parallel only when neither needs the other's result and they touch no files
  in common. Otherwise the later one waits.

## 2. Ask everything up front, once

Gather every question the run will need and ask them in one `AskUserQuestion` round (up to 4
questions; recommendation first). Typical ones: an open design choice a milestone hinges on, which
of the user's milestones they will do themselves, and **whether to land each milestone as it
finishes** (merge the way the repository's rules say, so later milestones build on it) or leave each
on its own branch. Ask only what cannot be settled from the plan, the decisions and the code. After
this round, do not stop to ask again: a new question becomes a milestone that needs the user.

Tell the user in one line which milestones will run, in what order and how many at once, and which
are left for them.

## 3. Run the milestones

- **Brief each subagent like a peer**: the milestone's text, the plan and decision files to read,
  the files or crates in scope, what done looks like (tests, checks, the milestone ticked in the
  plan), and the repository's rules (its `CLAUDE.md`: worktrees, commits, checks). Ask for a short
  report: branch, commits, checks run and their result, anything not verified, anything that turned
  out to need the user.
- **Effort per milestone:** `high` for new subsystems, design-heavy or cross-cutting work,
  concurrency, security, data formats and migrations; `medium` for work that follows an existing
  pattern, docs, packaging, scripts and wiring. Leave the model to the agent's default.
- **Writers are isolated:** every subagent that changes files gets `isolation: "worktree"` (or the
  repository's own worktree command), on a branch of its own.
- **Start independent milestones in one message** so they run together, up to the maximum. When one
  finishes, start the next that is ready.
- **Wait on CI in the background** (a wait script or the `watch-github-ci` skill), never by polling
  from this session.

## 4. Check and land each result

A report is not proof. For each finished milestone:

1. Read the branch's log and diff summary; confirm the milestone's done criteria are met and the
   checks named actually ran.
2. If it is incomplete or broken, send the same subagent a follow-up (`SendMessage`) with what is
   missing. After two failed rounds, mark the milestone blocked and move on.
3. If landing was chosen, land it the way the repository's stage says (for example
   `personal-rules:mmp` steps: pull request, green required check, merge, remove the worktree and
   branch), then update the main checkout so the next worktree starts from it.
4. Send a push notification: milestone, result, commit or pull request.

A blocked milestone blocks only its dependents; keep running everything else.

## 5. Report

When nothing runnable is left: what landed (milestone, pull request or merge commit), what is on a
branch only, what is blocked and why, which checks did not run, and the milestones left for the
user, each with the one thing they need to do. Send a push notification with the counts.
