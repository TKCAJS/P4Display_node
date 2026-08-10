# P4Display_node — working rules

## Git: commit to `main`, never branch

Commit and push directly to `main`. **Do not create feature branches**, and do not
leave work sitting on one. This overrides the general "if on the default branch,
branch first" default — it does not apply to this project.

There is one developer working across several machines, with GitHub as the single
source of truth. Every machine sits on `main` and pulls `main`. Work parked on a
branch is invisible to all of them.

This is not hypothetical. On 2026-08-10 a session on another machine put six
commits on `jc1060-touch-and-render-perf` instead of `main`, including the
verified GT911 touch fix (`e0d70e0`) and the Screen1 quadrant-gauge rewrite
(`4fbcd2c`). The next machine pulled `main`, got nothing, edited a screen and
reflashed — and the touch panel stopped working, because that build predated the
touch fix by a week. The work looked lost until every remote branch was fetched.

If a stray branch does exist, merge it back into `main` and delete it rather than
continuing on it.

At the start of a session: `git pull` on `main` first. If `main` looks older than
expected, check `git branch -r` for stray branches before concluding work is
missing.

## Hardware

Never flash without being asked. `t89_ui` is the 4.3" test-rig board, `t89_ui_1060`
the 7" car display — always pass `-e`, since the default env is `t89_ui` and
flashing the wrong one puts the wrong panel and touch pin map on the board.
