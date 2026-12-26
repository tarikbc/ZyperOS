CHECKS += check-i18n-shots
#@ slots: all
#@ short: SHOTS_ENGLISH
#@ handhelds
#| the main screens in every language and the pseudo-locale, from the host build, as every
#| handheld in `config/handhelds` (`--device`; the Smart Pro's canvas is 1624 units wide,
#| `src/canvas.h`; the Brick's MENU is the word on its key, wider than the Pixel 2's three dots,
#| and a row it has not, such as Strength, is said, not failed; a shot that fails is taken once
#| more, and one that then passes is said as flaky with its first reason): no string from
#| `res/strings` cut, broken past its lines or off the screen in any language, and no string's ink
#| within 3 units of a key's glyph or a more mark (`ui_fit_mark`; five older screens listed as
#| known in the tool until their fixes); and a list of what the pseudo-locale's longer words do
#| not fit; English shot on each handheld whatever `--lang` asks, the others read against it; one set of scratch cards cloned for each language and handheld, shot in a pool of
#| processes, one a core (`--jobs`), every heavy slot of `make check` held meanwhile, what each
#| said read in the handhelds' and languages' order; and a pass kept by the
#| launcher's bytes and the verdict's inputs, so the same again passes at once
#| (`ZYPEROS_SHOTS_CACHE=0` shoots anyway); a gate's own passes apart from those, in the folder
#| `ZYPEROS_SHOTS_PASSES` names: a part that passed there with the same key, whole with all it
#| printed, is said and not shot again, and a release's gate (`CHECK_RELEASE_GATE`) reads and
#| writes none; and the room a taller canvas adds (DESIGN.md 2): each
#| English shot as a handheld another's image carries (the R36S Plus, 1056 x 1056; the Brick Pro,
#| 1184 x 888) against the same shot as that one (the R36S; the Brick), the plain band at the top
#| and at the foot growing by at most
#| half the added height and 16 units, where the 4:3 shot has something near that edge
