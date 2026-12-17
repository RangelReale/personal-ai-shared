---
name: start-next-milestone
description: Coordinate subagents through the next milestone of a plan (or the next few, when the user asks for more) - ask the user's questions once at the start, then split the milestone into parts run by high- and medium-effort subagents in parallel (at most 3 at a time, or the number the user gives). Use when asked to "start the next milestone", do, run or build the next milestone of a plan, or "start-next-milestone".
---

# Start the next milestone

You are the coordinator. Subagents do the work; you split it, write the briefs, check what comes
back and land it. Do not implement the milestone yourself.

## Arguments

- **Maximum at once:** 3 subagents running at the same time, unless the user names another number
  ("max 5", "2 at a time"). Never exceed it.
- **Which plan:** the plan the user names (a path or a title). Without one, use the plan this session
  has been working on, or the only plan in the repository's plans folder (`docs/plans/`, `plans/`).
  If that is still not obvious, ask before anything else.
- **How many milestones:** only the next one, unless the user asks for more ("the next two",
  "milestones 3-4", "through M5"). The next one is the first not done (`[x]`, or its work already on
  the default branch) whose dependencies are done.

## 1. Read the milestone and split it

- Read the milestone, the plan around it, and the decisions and code it names.
- If it needs the user to do it (their devices, accounts, credentials, signing keys, a purchase,
  a release, a test only they can watch), say so and stop: it is theirs, not a subagent's.
- Split it into parts a subagent can finish alone. Parts run in parallel only when neither needs the
  other's result and they touch no files in common; otherwise the later part waits or builds on the
  earlier one's branch. A small milestone is one part and one subagent.
- With several milestones, finish and land each before starting one that depends on it.

## 2. Ask everything up front, once

Gather every question the work will need and ask them in one `AskUserQuestion` round (up to 4
questions; recommendation first): an open design choice the milestone hinges on, anything the plan
leaves vague, and whether to **land the milestone** when done (merge the way the repository's rules
say) or leave it on a branch. Ask only what the plan, the decisions and the code cannot settle.
Skip the round when there is nothing to ask. After it, do not stop to ask again: a new question goes
into the final report.

Tell the user in one line what the parts are and how many run at once.

## 3. Run the parts

- **Brief each subagent like a peer**: its part, the milestone's text, the plan and decision files to
  read, the files or crates in scope, what done looks like (tests, checks), and the repository's rules
  (its `CLAUDE.md`: worktrees, commits, checks). Ask for a short report: branch, commits, checks run
  and their result, anything not verified, anything that turned out to need the user.
- **Effort per part:** `high` for new subsystems, design-heavy or cross-cutting work, concurrency,
  security, data formats and migrations; `medium` for work that follows an existing pattern, docs,
  packaging, scripts and wiring. Leave the model to the agent's default.
- **Writers are isolated:** every subagent that changes files gets `isolation: "worktree"` (or the
  repository's own worktree command), on a branch of its own.
- **Start independent parts in one message** so they run together, up to the maximum. When one
  finishes, start the next that is ready.
- **Wait on CI in the background** (a wait script or the `watch-github-ci` skill), never by polling
  from this session.

## 4. Check, combine and land

A report is not proof.

1. For each part, read the branch's log and diff summary; confirm its done criteria are met and the
   checks named actually ran. If it falls short, send the same subagent a follow-up (`SendMessage`)
   with what is missing; after two failed rounds, mark it blocked.
2. Bring the parts together on one branch (or land them one by one, in dependency order), tick the
   milestone in the plan, and run the repository's full checks on the combination.
3. If landing was chosen, land it the way the repository's stage says (for example the
   `personal-rules:mmp` steps: pull request, green required check, merge, remove the worktrees and
   branches), then update the main checkout.
4. Send a push notification: milestone, result, commit or pull request.

## 5. Report

What landed (pull request or merge commit) or which branch holds it, what is blocked and why, which
checks did not run, the questions that came up, and what the next milestone is and whether it needs
the user.
