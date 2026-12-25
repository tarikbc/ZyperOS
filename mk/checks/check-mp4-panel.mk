CHECKS += check-mp4-panel
#@ slots: 1
#| MENU inside a song's Details closes the Details alone (DESIGN.md 11.92): the real launcher in desk
#| mode's dummy window on the README's media card, against check-pico8-mp4's stand-in daemon. X on a
#| song of an album's page opens its Details, MENU closes them, X opens them again and they stay
#| open, and MENU on the page opens MP4's menu (tools/mp4panel-check.py)

check-mp4-panel: native
	@python3 tools/mp4panel-check.py
