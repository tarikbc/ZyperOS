CHECKS += check-installer-data
#@ handhelds
#| ZyperOS Installer for Android's data (`android/app/src/main/assets/installer-data.json`): the
#| handhelds, the R36S's boards, the update's span and the closed files' lists, as
#| `tools/installer-data.py` writes them from `config/handhelds`, the profiles and the desktop
#| installer's tables (whose cargo tests hold the same file); and what each R36S board's stock
#| device tree says, with the test trees of both, from the overlays (`tools/stock_boards.py`)

check-installer-data:
	@python3 tools/installer-data.py --check

# The file written again, after a handheld, a board or a closed-file rule changes
installer-data:
	python3 tools/installer-data.py
