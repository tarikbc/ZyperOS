CHECKS += check-licenses-list
#@ handhelds
#| the card's `Licenses/plastron-packages.md` is the package list of the image's own board, on each image a
#| release builds, as its post-build script makes the folder (`BR2_ROOTFS_POST_SCRIPT_ARGS` names the board)

check-licenses-list:
	@python3 tools/licenses-list-check.py
