# zyper-meshnet

The program behind Private Network with NordVPN Meshnet. It joins the handheld to
the player's own Meshnet and carries their devices on `mesh0`, with Nord's own
library, [libtelio](https://github.com/NordSecurity/libtelio) (GPL-3.0-only, and so
is this program). ZyperOS starts it, talks to it on a Unix socket and stops it while
a game runs. It keeps no log.

| File | What |
|---|---|
| `proto.rs` | The lines between ZyperOS and this program |
| `run.rs` | The loop |
| `session.rs` | What happens when |
| `store.rs` | What stays on the card between two starts |
| `api.rs` | The four things asked of Nord's service |
| `tunnel.rs`, `main.rs` | libtelio, and the start |
| `program/` | The crate of the whole: libtelio's version and the lock file |

`./test.sh` runs the tests of everything but the last two rows, on any computer, against
`tools/nord-fake.py`. The image builds the whole from `program/`
(`plastron/buildroot/package/zyper-meshnet`).
