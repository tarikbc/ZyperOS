CHECKS += check-lockground
#| One lock for the whole system, its background picked by what is under it (DESIGN.md 11.61): the
#| real launcher in desk mode's dummy window on the README's media card as a Pixel 2 against a
#| stand-in daemon (check-pico8-mp4's, which answers STOP and can show a video). MENU+L2 on the home
#| gives the lock over the home's own picture blurred (round the panel the locked shot follows the
#| home shot smoothed, and is no flat ground); MENU+L2 on Now Playing with a song playing gives the
#| lock over Now Playing drawn live (the song's new title drawn under the panel while locked), as X
#| on Now Playing does; MENU+L2 on a video playing keeps the screen lit after the panel goes and
#| the daemon showing its picture, and over the video paused the screen goes dark and the daemon is
#| told nobody sees it (VIDEO show=0). Each lock opens with SELECT+START. Every wait is for an
#| event (a log line, a string drawn, the daemon sent a command, the screen lit or dark), never a
#| time

# 1.1.1-rc.11: MENU+L2 in MP4 locked over a blank page instead of MP4's live
# lock, and MENU+L2 on the home locked over the theme's plain ground
check-lockground: native
	@python3 tools/lockground-check.py
