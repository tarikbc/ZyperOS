<p align="center">
  <img src="docs/diatom-card.png" alt="diatom: a minimal libretro frontend" width="100%">
</p>

A minimal libretro frontend for low-power ARM Linux handhelds (~1GB RAM). It is
the emulator behind [ZyperOS](https://github.com/tarikbc/ZyperOS), which
drives it over a Unix socket, and an open base for any other firmware that
wants one. It lives in ZyperOS's repository, in this `diatom/` folder, with
its own Makefile and license, since 2026-11-04 (before that, tarikbc/diatom).
It began as Eric Reinsmidt's [diatom](https://github.com/ericreinsmidt/diatom)
and keeps his notices.

**Mozilla Public License 2.0** ([LICENSE](LICENSE)). Diatom's own files stay
open: whoever changes them and shares the result shares their changes too. But
the license stops at Diatom's files, so Diatom can still host cores under any
license - which is what `libretro.h` is permissive for - and it loads whatever
core it is handed and ships none of them. It was MIT until 2026-10-25.

**Status: running on hardware, shipping in ZyperOS.** It runs the libretro
cores on ZyperOS's shelf, on the TrimUI Brick and the GKD Pixel 2. Six of those
cores are pinned and measured here ([CORES.md](CORES.md)): `fceumm` (NES),
`snes9x2010` (SNES), `mgba` (Game Boy, Game Boy Color, GBA),
`genesis_plus_gx` (Genesis, Master System, Game Gear), `mednafen_pce_fast`
(PC Engine, HuCard and CD) and `pcsx_rearmed` (PlayStation, measured in a
container and not yet on a device). The others, `mednafen_ngp` for the two
Neo Geo Pocket systems among them, are pinned by ZyperOS
(`mk/fetch-vendor.sh`) and not yet measured here.

    diatom --core snes9x2010_libretro.so --rom parodius.sfc

A Nintendo DS core's frame is two screens, top over bottom. Told so
(`--screens 2`, or `screens=2` on the launcher's RUN), diatom cuts it in two
and lays the screens out - stacked, one large with the other small beside it,
or one at a time, the top one alone to start - and gives a pad with no touch
panel a stylus. L1 and R1 are the DS's L and R. L2 brings the other screen
in front; R2 turns the stylus on (the bottom screen comes in front), the
d-pad moves a cursor over it and A touches, and R2 again goes back
(`src/screens.h`, THE BUTTONS). Played with DSperate on the GKD Pixel 2.

    diatom --core dsperate_libretro.so --rom mkds.nds --screens 2 --layout focus

Standalone is the primary mode. A launcher driving a resident diatom over a
Unix socket is an
additional mode, not the fundamental one - designing for a program that stands
alone is a stricter test than designing for one embedder.

---

## ZyperNet

The resident runs a match between two handhelds, as it runs every other game.
The broker supplies a verified, uncompressed game file and a private Unix socket.
Only a resident that advertises `match=1` in `READY` accepts this mode.
Use tab separators between the fields below.

    RUN	core=/cores/fceumm_libretro.so	rom=DIR/game.nes	paused=1	temporary=1	match=DIR/play.sock	system=nes	seat=0	saves=DIR/saves

Replace `DIR` with the path to the private session directory. Give it mode 0700 and the socket mode 0600.
Use seat 0 for the host and 1 for the guest.
The host controls port 0 and the guest controls port 1 on both machines.
Diatom checks the game bytes, core binary, settings, frame rate and initial RAM with the other machine.
It loads the core again before and after a match, so no memory of another game comes into it.
Save states, cheats, rewind, speed changes and reset are off.
Volume, brightness, mute, MENU, POWER and the lid work as in any game.
Hold MENU and START together for one second to end play.

A frame runs when the pads of both players are here. Without the other pad, Diatom still reads its keys and the launcher's lines.
A pause on one machine holds the other one too. So does a link that breaks. After two seconds with no word from the other machine, Diatom sends `PAUSED for=link`.
The program at the other end of `match=` ends the match. It closes the connection to Diatom.

| Line | What it means |
|---|---|
| `PAUSED` | This player's pause. `RESUME` ends it. |
| `PAUSED for=link` | The other player paused, or the link to that one is broken. |
| `LINKMENU on=1` | In a match, it is the other player's pause. `on=0` takes it back. |
| `LINKBACK` | The other player continued, or the link is back. The launcher sends `RESUME`. |
| `EXIT reason=linklost` | The match is over: the other player left, or the link did not come back. |
| `EXIT reason=differs` | The two games are not in the same state any more. |
| `ERROR code=linklost`, `differs`, `left`, `match` or `temporary` | The match did not start. The launcher still has the display. |

| System | Core | Game file |
|---|---|---|
| `nes` | FCEUmm | `game.nes` |
| `snes` | Snes9x 2010 | `game.sfc` |
| `gb` | mGBA ZyperNet | `game.gb` |
| `gbc` | mGBA ZyperNet | `game.gbc` |
| `gba` | mGBA ZyperNet | `game.gba` |
| `n64` | ParallelN64 | `game.z64` |

The linked mGBA core runs both consoles on each machine. Each player sees their own screen.
All three warmup frames use neutral controllers and count as network ticks.
Each new tick reads the local controller once.
Matches use empty system and save directories.
N64 uses the fixed [ParallelN64 profile](../src/zypernet/n64.h) and two independent controllers.
The N64 input sample includes four signed axes. The broker supplies a big-endian cartridge.
N64 phone sessions support game-only capture from the GPU. Controls remain available if video capture fails.
A match cannot load or write the player's saves, resume states, cheats or achievements.
Display, filter, strength, audio channel and left stick settings are each player's own.
RAM checks cannot detect every CPU or clock difference.

### Local multiplayer requests

An ordinary mGBA or DSperate game can request local multiplayer.
Diatom sends the launcher one `MULTIPLAYER` line without fields during live play, after `RUNNING`.
The optional core function `retro_zypernet_multiplayer()` reports a transfer attempt.
The event does not confirm a peer or start a match.
A reset or a state load does not repeat the notice.
Temporary matches and standalone games do not send it.

Run `make check-multiplayer` in `diatom/` to test the event with a stub core.
To test both ordinary cores on Linux, use a directory with matching native libraries.

```sh
python3 test/multiplayer.py build/desktop/diatom build/desktop/stubcore.so build/desktop/multiplayer-stub.so /path/to/cores
```

### A phone or a USB controller

The resident protocol advertises `temporary=1` in `READY`.
The launcher checks this field before it sends `RUN` with `temporary=1`, `paused=1` and `saves` set to a private directory.
Diatom uses this directory for both core paths. It bypasses battery and state files.
`preview` can name a file in this directory, for the picture under the launcher's menu. Any other path is refused.
The launcher sends `PAUSE` after its startup commands. Diatom then replies `PAUSED`.
Use `SETGUEST` with a session ID for a browser or `SETUSB2` for a controller. Send `RESUME` to play.
Diatom answers `GUEST` with the same `id=`. The shared file holds it too, so a late answer or an old file is never taken for another session.
The launcher owns the private directory and removes it after `EXIT`.

For a linked mGBA game, the browser receives only the second screen and its sound at 32,768 Hz.
A USB controller uses the right screen on the handheld. The handheld plays the first console's sound.
NES and SNES players share one game screen.
The existing Gambatte Link Cable mode keeps its own games and saves.

### DS radio

The DS adapter runs one independent console per handheld.
The brokers carry local wireless packets between them.
Only a resident that advertises both `temporary=1` and `radio=1` in `READY` accepts this mode.
Use tab separators between the fields below.

    RUN	core=/cores/dsperate_zypernet_libretro.so	rom=/games/test.nds	screens=2	temporary=1	saves=/tmp/match/private	radio=/tmp/match/play.sock	seat=0

Use seat 0 for the host and 1 for the guest.
The broker supplies each player with a verified raw NDS file. This mode uses built-in firmware.
Each player has a whole console, so a player can use their own battery save.
For that, `READY` has `battery=1` and `RUN` has `battery=` with the absolute path of the folder of that save.
Diatom reads and writes the save there as in a game played alone. The name of `rom` gives the name of the file.
Without `battery=` no save is read or written. States, cheats and options stay off in both cases.
A match with `match=` refuses `battery=`, because both handhelds must start alike.
The adapter accepts its local nonblocking packet socket after initialization and before it opens the game.
The launcher supplies a private save directory and a private directory for the socket.
The socket must belong to the current user. Give it mode 0600.
The adapter owns the socket until it unloads.
Diatom keeps its normal two-screen layout, local controls, stylus and microphone.
It disables save states, cheats, rewind, speed changes and reset.
A failed radio setup returns `ERROR code=radio` before the first frame.
A lost link during play or pause returns `EXIT reason=linklost`.

On Linux, run `make check-zypernet-radio` to check the socket and controller settings with the test core.
To test the actual adapter, supply a synthetic cartridge and run the following command.

    python3 test/zypernet-radio.py build/desktop/diatom build/desktop/stubcore.so /cores/dsperate_zypernet_libretro.so /tmp/radio.nds

The full Linux test runs two brokers and two instances of Diatom.
It checks direct discovery and a private relay on loopback, including the paused start and a disconnect.
The original ARM7 test program records the other player's button and received packet count in each console's own RAM.

    make check-zypernet-ds ZN_CORES=/cores

### Checks

Run the headless tests from this directory.

    make check-zypernet

The optional Linux check needs GNU ld, OpenSSL 3 and native builds of all three cores.
Use the [dual GBA build](../mk/build-mgba-zypernet.sh) for `mgba_zypernet_libretro.so`.
Set `ZN_CORES` to the directory with that file, `fceumm_libretro.so` and `snes9x2010_libretro.so`.

    make check-zypernet-cores ZN_CORES=/cores

The check verifies local USB and browser output with zipped GB, GBC and GBA cartridges.
It also runs two brokers and two resident Diatom processes on loopback with original test games.
One of the two played other games before the match, and the same game with a save. The heap of that one holds no zeros.
The match must be the same on both, and the save, the state and the game played alone after it must be as before.
It repeats each match with a test executable that checks the controllers, GBA serial replies and local GBA screen.
The ZyperNet runtime links the GPL-3.0-only protocol and checksum sources from ZyperOS.

## Building

    make                        desktop (SDL2), for iteration
    make check                  the checks below; run before committing

The devices' builds are [plastron](../plastron/)'s:
its Buildroot builds Diatom for the TrimUI Brick and the GKD Pixel 2 with its
own compiler and SDL2 (`PORT=brick` or `PORT=pixel2`, SDL2 found with
pkg-config), from this working tree.

`make check` is not advice. It fails on a port including `libretro.h`,
on a launcher file copied into `port/` no longer matching ZyperOS's `src/`,
on documented core measurements describing binaries the
project no longer ships, on any sample rate stated as current truth that the
generated core facts do not record, on a RetroAchievements address failing to
reach the byte it names, on a zip or a protocol line read past its buffer,
on a save state that does not come back byte for byte from its packed file
or an old one no longer read, on the launcher protocol not reaching the
socket, on
the launcher state plane end to end against the stub core, and on the port's
audio contract. Each of those exists because the rule it guards decayed the
moment nothing failed when it was broken.

One suite sits outside it because it needs a build, and is named here so it
does not quietly stop being run:

    make conform-check          determinism, RSS, allocations (~20s, no device)

`conform` is where the memory claims stop being claims: the frame loop
**allocates nothing** (the count is identical at N and 2N frames). Measured on
a Brick, diatom peaks at **8.2 to 8.4 MB** with FCEUmm running.

## Layout

| Path | What it is |
|---|---|
| `src/` | The host: core loading, environment callbacks, frame loop, resampling, saves, the launcher protocol, volume and brightness, a DS frame's two screens and its stylus, and what runs now for the device's tools (`now.h`) |
| `port/` | Per-device backends. `desktop` (SDL2), `brick` (raw fbdev) and `pixel2` (GLES on KMS). Pixels, samples, buttons, time, and the hardware under the levels - nothing else |
| `include/diatom_port.h` | The one load-bearing seam, and the rules that keep it honest |
| `test/stubcore.c` | A libretro core that is not an emulator, so the frontend can be exercised with no third-party binary |
| `tools/` | The checks, and the allocation counter `conform` links in |
| `test/` | The stub core, and the suites that exercise the frontend against it |
| `docs/reference/core-facts.md` | What the shipped cores actually report, measured on the device rather than transcribed |
