# Russian UI faces

The Regular and SemiBold TrueType subsets hold Latin, the Cyrillic block and
the punctuation and characters ZyperOS writes. They are derived from
Inter v4.1 (https://github.com/rsms/inter) and named ZyperOS
Russian UI. Lexend, the UI's face, has no Cyrillic, so in Russian every
role is drawn in these. See OFL-Inter.txt for the license and
russian-fonts.json for the exact source and output hashes.

To regenerate with the licensed variable font and fontTools, run
`python3 tools/russian-font.py /path/to/InterVariable.ttf`. The fontTools
dependency is build-only; the runtime opens the committed TrueType files.
