CHECKS += check-mp4-cover-looks
#@ slots: 1
#| MP4 looks on the card for an album's cover once, not once a frame while the album's card waits for
#| its picture (src/mp4_screen.c's cover_file): the real launcher against the stand-in daemon, three
#| albums each with a large cover.png in its folder; the looks the launcher counts for the desk are no
#| more than three an album until every picture is in, and none while a direction is held after that
#| (tools/mp4cover-check.py)

check-mp4-cover-looks: native
	@python3 tools/mp4cover-check.py
