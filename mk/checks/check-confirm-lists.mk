CHECKS += check-confirm-lists
#| the two confirm checks themselves (tools/confirm-check.c, tools/confirm-fit-check.py), which hold the
#| questions by name and no longer by a number written in them: a name planted in the list of
#| questions that lose something, or where B gives no answer, fails the check and is named (no
#| question's, there twice, or of a question it is wrong for); a question the launcher leaves out, or
#| lays out with no row in the table, is named by the fit check, which fails with no name read; and
#| two questions more in the table pass with no edit of the check (tools/confirm-lists-check.py)

check-confirm-lists: $(I18N_SRC)
	@python3 tools/confirm-lists-check.py
