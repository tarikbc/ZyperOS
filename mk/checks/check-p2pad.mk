CHECKS += check-p2pad
#| the play page's pad with no browser (`res/web/play/pad.js`, plain functions: points in, buttons
#| out), on a phone upright and on its side, with and without a notch's safe area: the parts on the
#| screen, clear of the picture and a thumb wide; 5 px beside A, under B and beside the d-pad is
#| that button; between B and A is both and a roll holds a button all the way; two thumbs, a third
#| finger, a finger the system takes away; SELECT and START only from a touch that starts on them;
#| the d-pad's middle comes along with a thumb that drifts, so the way back is short; no flicker on
#| an edge; no point of the two halves does nothing; a game with fewer buttons holds no bit it
#| has not got; and a game with Y, X, B and A (a Super Nintendo's) has the four as a diamond, each
#| key its own and 5 px past it too, both between two neighbours and never two that face each
#| other, a roll from Y to B with a key held all the way, and L and R as bars over the halves
#| that take only a touch that starts on them (needs node; says so and skips without it)

check-p2pad:
	@if ! command -v node > /dev/null 2>&1; then \
		echo "check-p2pad: skipped (needs node)"; \
	else \
		node tools/p2pad-check.js; \
	fi
