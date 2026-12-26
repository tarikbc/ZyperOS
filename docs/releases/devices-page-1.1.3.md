# The Devices page at 1.1.3

`make site-features` writes what each handheld does from the tag v1.1.3. The
page needs these beside it, in the same pull request. `make check-blog` names
each one that is missing, but for the two marked with a star. This file goes
out with that pull request.

- **The R36H Pro Max:**
  - `config/feature-gaps`: its line in work becomes a `seen` line, and what
    nobody has tried on one gets an `untried` line. \* File Transfer over the
    cable and Sound on a USB-C DAC are among them, or the table says that
    they work.
  - `config/handheld-names`: a `runs | r36h-pro-max` line with its board,
    HL-R45H-V22, in place of its `work` line, and that board off the R46H's.
  - `site/handhelds/r36h-pro-max.html`: a `data-feature` on each row of its
    "What works" table.
- **The R46H,** once an owner has seen a picture on its screen: its line in
  `config/feature-gaps` from `work` to `seen`, with the report, and `work:`
  out of `site/handhelds/r46h.html`. Then its place on the site's list and in
  the README (`make check-port-complete` asks for both).
- **The R36 Ultra X:** its board comes by itself, on the R36 Ultra's line. \*
  It gets a card of its own with its page.
- **The number of handhelds:** it is the count of the page's cards, so it
  moves with them. `make check-blog` names each text and picture that says
  another one: README.md, the home page, its nine languages and the numbers
  picture, which `python3 tools/readme-art.py` draws.
- **Translations** in `site/i18n/pages/`, nine languages: "How long POWER is
  held to turn it on", "0.1 to 0.5 s" and "Slow Down At".
