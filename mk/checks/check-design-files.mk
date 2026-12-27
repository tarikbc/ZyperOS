CHECKS += check-design-files
#| design/ is the one place a design file is kept: no tracked file outside it is a byte copy of one in it,
#| no font, 3D model or interface sound is kept outside it, and no PNG's text data carries a path of the
#| computer that made it (`tools/design-files-check.py`)

check-design-files:
	@python3 tools/design-files-check.py
