#@ skips: mac
CHECKS += check-patch-context
#| each change in our patches, wherever they lie (`tools/patch-context-check.py`), has as many
#| unchanged lines below it as above it. GNU patch, which the builds call with no fuzz, takes a
#| change with fewer below as the end of the file, looks only there and refuses it, while macOS's
#| patch and git apply take it: the fault shows only when a kernel is built. A real end of a file,
#| as diff writes it, is right. Where patch is GNU's, the rule is tried on it too

check-patch-context:
	@python3 tools/patch-context-check.py
