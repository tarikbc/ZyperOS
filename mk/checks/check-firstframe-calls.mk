CHECKS += check-firstframe-calls
#| what `src/main.c`'s main() calls before the home's first frame is the kept list
#| (`tools/firstframe-calls.txt`): a new call there fails until it is behind `late_work_may()`
#| (`src/latework.h`) or in the list with a word on why, and a name that main() no longer calls fails too

check-firstframe-calls:
	@python3 tools/firstframe-calls-check.py
