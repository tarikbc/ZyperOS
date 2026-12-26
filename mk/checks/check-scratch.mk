CHECKS += check-scratch
#| the checks' scratch folders (`tools/scratch.py`): gone after a pass or a stop, kept after a failure
#| with the path said, of each kind the newest three and none longer than two days, a killed run's too,
#| and never a folder that is not the helper's; then every Python file read: a folder of
#| `tempfile.mkdtemp` that its own function does not take away in a `finally` or at exit fails; and
#| whatever names a Diatom's socket names a pid file of its own too, never `/tmp/diatom.pid` for all,
#| by which one check's launcher ended another's game

check-scratch:
	@python3 tools/scratch-check.py
