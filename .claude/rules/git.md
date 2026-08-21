# Git — HARD RULES

## G1. Commit your work

Do commit. Don't wait to be asked.

- Keep commits small. One commit = one unit of work.
- When a unit of work is done, commit it.

## G2. Commit message format

- One line. No body.
- Use a Conventional Commits type prefix: `feat: ...`, `fix: ...`, etc.
- No parentheses `()` — type prefix only, no scope. So `feat: ...`, never `feat(parser): ...`.
- No emojis.
- No `Co-Authored-By` trailer. Never attribute the commit to Claude, anywhere.

## G3. Push is allowed here

This repo is private (`github.com/LarsLT/RGB-led-Lamp`) and you have push rights on
every branch. Push your commits when a unit of work is done. This is a deliberate
exception to the other LarsLT firmware repos, where pushing is the human's job.

## G4. Pull requests

You may create pull requests with `gh pr create` (and write the PR body) when work is
ready for review. Since you can push, you push the branch yourself first.

PR bodies follow the same hygiene as commits (G2): no emojis, no Claude attribution or
"Generated with" footer. Plain description only.

The human reviews and merges. Don't merge PRs yourself.

## G5. Diffs

`git diff` is allowed whenever it's useful or the user asks.

## G6. Branching

`main` is the working branch for now. The project is a scaffold with no released
firmware, so commit straight to `main` rather than opening a branch per change.

Branch when the work is genuinely risky or long-running (a Matter bring-up that leaves
the lamp unflashable mid-way, a partition change). Branch off `main` and say so.
Revisit this once there is hardware and a firmware people rely on.

## G7. Explain how you addressed each review comment

When a PR change addresses review feedback, say what you changed and why on the PR, per
comment. Don't just push a fix silently. Reply on the specific review comment thread
with a one or two line explanation: what the comment asked, what you changed, and the
reasoning if it isn't obvious. The reviewer should be able to follow the fix without
re-reading the whole diff.

Push the fix commit, then post the explanations on the threads.

## G8. React to and resolve review comments left on the PR

When the user leaves review comments on the PR (on GitHub), work through them one by
one. For each comment:

- Implement the change (commit and push, per G3), or, if you disagree,
  reply with the reasoning instead of silently ignoring it.
- Reply on the thread explaining what you did (G7).
- Resolve / close the conversation once it's handled, so the open-comment count
  reflects what is actually left to do.

Use the `gh` CLI for replying and resolving. Never merge the PR yourself (G4).
