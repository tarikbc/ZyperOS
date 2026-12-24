CHECKS += check-mp4-fail
#@ slots: 1
#| what MP4 keeps when a file will not open and when its daemon dies (src/mp4c.c): the real launcher
#| against a stand-in daemon that lets its client go as the first song runs out, refuses the album's
#| second song and then dies while the third plays: the album goes on after the song nobody heard
#| end, the refused song is not counted as played, the daemon started anew is asked to play the third
#| song again from the second it was heard at, not from 0, and one that dies on it again at once is
#| not asked a third time (tools/mp4fail-check.py)

check-mp4-fail: native
	@python3 tools/mp4fail-check.py
