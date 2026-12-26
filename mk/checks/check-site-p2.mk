CHECKS += check-site-p2
#@ quiet
#| zyperos.com's Player 2 demo, played in headless Chrome on the site as Cloudflare Pages builds it
#| (`tools/site-p2-check.py`): nothing of it loads before its section comes near; the phone's page
#| is the play page itself (`res/web/play`, byte for byte) and its picture is the handheld's, pixel
#| for pixel, on whole pixels; the whole game by the keyboard, a walk, a jump and two flights, to
#| eight toys and the end; after a real click on the pad, on Start or on the picture the arrows
#| steer Zyper and do not scroll the page, with no focus given by script; touches on a phone, two thumbs at once, and a thumb on the picture
#| scrolls the page; START pauses, SELECT begins again, out of view pauses; Reduce Motion; the
#| valley at night on a dark page; each language has its page for the phone; from a small phone to
#| a wide screen no sideways scroll, the phone whole on the screen and every part of the play page
#| inside it; no script error (needs Chrome)

check-site-p2:
	@python3 tools/site-p2-check.py
