# Third-party notices

The tools in this folder build and check ZyperOS on a computer and are not on
the card. They are ZyperOS's own, under its GNU General Public License,
version 3 (`LICENSE`), but for the files below, which keep their own licenses.

## `vendor/moby-seccomp/`

Docker's default seccomp profile, the syscalls a container may make.
`tools/merge-train.py` runs the Linux half of the gate in a container under
it, with the one rule Playwright's Docker guide adds for Chrome's sandbox.

- **The Moby project's** (Docker's open source engine), **Apache License 2.0**,
  full text in `vendor/moby-seccomp/LICENSE`.
- `default.json` from https://github.com/moby/profiles, tag `seccomp/v0.2.4`
  (commit `245180c51918481c0525424b3ee025d2b435d46c`), file
  `seccomp/default.json`, git blob `77df9d19e844f4403e41e401aca25ab28861e317`,
  unchanged. It is the profile Docker Engine 29.9.3 has built in (its `go.mod`:
  `github.com/moby/profiles/seccomp v0.2.4`). `LICENSE` is that tag's, blob
  `d645695673349e3947e8e5ae42332d0ac3164cd7`.
- The rule added to it at run time (clone, setns and unshare allowed, so
  Chrome can make the user namespaces its sandbox needs) is Playwright's, from
  https://playwright.dev/docs/docker and
  https://github.com/microsoft/playwright, `utils/docker/seccomp_profile.json`
  (Apache License 2.0).
