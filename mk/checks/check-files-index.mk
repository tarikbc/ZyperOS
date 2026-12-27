CHECKS += check-files-index
#@ handhelds
#| the index of an image's ZyperOS folder (`ZyperOS/.files`, `board/zyperos/files-index.sh`): written
#| after the programs and the cores are stripped, each line the sum and the size of the file that
#| ships, itself not in it, and every board's `post-build.sh` ends with it, so System Update downloads
#| only what changed and Diatom keeps the shipped cores open between games

check-files-index:
	@sh tools/files-index-check.sh
