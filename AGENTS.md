# Notes for coding agents

The developer docs start at [docs/index.md](docs/index.md), and
[docs/nav.txt](docs/nav.txt) lists every page and its file.

Read [CONTRIBUTING.md](CONTRIBUTING.md) first. Its rule "Root cause, not
workarounds" is binding for every change here:

- Prove the cause from evidence before a fix, and say proven or likely.
- Check how upstream Linux, the stock firmware and the other firmwares for
  the handheld do it, and do the same.
- No delays or grace periods against races, no retry loops, no restart
  watches, no ignored errors, no limits lowered by guess, no device names in
  shared conditions, no checks turned off.
- If only a workaround is possible, stop and ask the maintainer first, and
  name it as a workaround in the pull request.
- Fill in every section of the pull request template.
- A pull request is ready once `make preflight` passes on main with it
  merged; one that adds a handheld, or a row of one in a shared file, also
  passes `make check-handhelds` (docs/building.md).
- Before a change that shows something on a screen, read
  [The design system](docs/system/design.md): use its tokens and the parts in
  `src/ds/`, and run `make check-design` and `make check-ds`. How it looks is
  agreed on the Board first.
- Open no window on the computer you run on: the checks are headless, and
  desk mode driven from a shell is `tools/desk run --headless`.
