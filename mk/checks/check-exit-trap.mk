CHECKS += check-exit-trap
#| every script in `tools/` and `mk/` with `set -e` and an EXIT trap ends 1 when it stops halfway: its trap
#| ends with the `DONE` guard and its last line is `DONE=1`, since the Mac's bash 3.2 runs the trap with
#| `$?` 0 after an unset name or a `${X:?}` and the script ends 0; and `tools/release.sh`'s own cleanup
#| and trap, run in `/bin/bash` with an unset name after the trap, end 1 (`tools/exit-trap-check.py`)

check-exit-trap:
	@python3 tools/exit-trap-check.py
