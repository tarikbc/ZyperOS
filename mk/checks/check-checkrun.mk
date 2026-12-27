CHECKS += check-checkrun
#@ handhelds
#| make check's runner (`tools/check-run.py`) with stand-in checks: CI's parts (`--shard I/N`) hold
#| every check once and `check-i18n-shots` in each, the same from the list in any order and within
#| the longest check of each other; `check-i18n-shots`' own parts hold every language on every
#| handheld, each with English on its handhelds and the first with English on both, within one
#| Brick run of each other, a failure's reason said under its line as it comes, English judged first
#| in the language pictures and a run it fails stopped there, a merge train's two halves together every shot, one left out named; never more heavy checks at once than `CHECK_HEAVY_SLOTS`, in one run or
#| with another process holding a slot, the light ones going on meanwhile, a slot taken again once
#| its holder dies, the wait said on the check's line; a check that says `#@ slots: all`
#| (`check-i18n-shots`) with every slot and no other heavy check beside it, the light ones beside it,
#| and every slot or none: with one held elsewhere it holds none, a plain heavy check taking the free
#| one meanwhile; what a check says of itself (`#@` lines) read, `if FLAG` heavy only with its flag,
#| a word or value it cannot read stopping the run before anything runs, every real check's read; a
#| check that hangs, silent past its time limit, stopped with its child and a grandchild in a session
#| of its own, failed "timed out after N s, ... (usual M s)", its log kept, the rest of the run going
#| on; one past its limit that still writes going on and passing, one that writes for ever stopped at
#| its hard limit; the end of a run naming the five that wrote nothing for the longest time, at their
#| start, in their middle or at their end; the
#| limits (three times the longest on record, the floor, one for a check no run has timed, its own)
#| and the record (the last five passing times); the preflight (the checks under the line and the
#| new ones, a planted fast failure found and named with its log, the slow one never started);
#| `--declared handhelds`; the quiet lane said to others' small jobs (`tools/calm.py`): "off" while
#| the rest runs, "on" before the lane's first check, which starts once the small job has gone,
#| one that stays named on that check, run and failed; what the system refuses there said, every check
#| run; nothing left by a run stopped and nothing that counts by one killed, and the same asked from a
#| container; no check without a verdict: one that cannot be started, whose log cannot
#| be written, or whose thread died fails the run by name, the rest of it going on, and the end says
#| how many ran of how many; and every check headless (SDL's dummy driver) whatever the run's own
#| environment, `ZYPEROS_HEADLESS` and `SDL_RENDER_DRIVER` left as the run had them, one that says
#| `#@ headless: no` without it, and `make check-checkrun`'s own environment headless from the
#| Makefile; and `check-i18n-shots` says that it goes on, each run's line a minute apart at most, so
#| a slow run is not taken for one that hangs; and a run that goes on from one that stopped
#| (`CHECK_GO_ON=LOG`): only the checks with no verdict there run; another tree or one with changes not
#| committed, another computer, image or runner, a run that went on already, a check that failed there of
#| itself and a release's gate refused before anything runs; a last line cut in half is no verdict; and what a
#| check leaves out, all of it or a part: every part named at the end in one form, `skipped: WHAT, WHY`,
#| and every check's file that looks for a tool, a system or root says it so
