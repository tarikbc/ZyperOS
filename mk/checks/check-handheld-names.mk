CHECKS += check-handheld-names
#@ handhelds
#| the names people know a handheld by and the words printed on its board (`config/handheld-names`),
#| which the site's Devices page finds a handheld by: every page of `site/handhelds` and every board
#| of the installer is in one line, no board is in two, and a name two lines share has its line that
#| tells them apart; and every Not tested of the page's table (`site/features.json`, and that file's
#| `untried:`) has its reason, the file or driver in the image that makes it possible

check-handheld-names:
	@python3 mk/handheld_names.py --check
