# Apps

Apps and games made for ZyperOS, published by the people who make them, and
installed on the handheld from one catalog: the way the Flipper Zero has its
`.fap` apps. It began as a pack format for Godot games.

**This is the contract.** Apps come with ZyperOS 1.1.3. A part that is not
built yet is marked planned, and it stops being planned in the change that
builds it, which edits this file in the same commit. Where a choice is still
open, it says so.

What is decided:

- An app is one `.zyper` file. Installed apps live in the card's `Apps`
  folder and show on an Apps shelf.
- The store is a list. Each app lists what it asks for, and asks once.
- One official catalog. No money in it.
- Apps are open source, and the catalog builds each one from its source.
- People submit with a pull request; each app gets an item on the
  [ZyperOS Board](https://zyperos.com/board).
- Every app runs in a box. A machine reviews and publishes; a maintainer
  decides only what it flags, on the Board.
- The Ports shelf and PortMaster stay as they are. Apps imports no port.

The screens are in [DESIGN.md](../design/DESIGN.md) 11.102 to 11.105.

## The pack

A `.zyper` file is one squashfs image, compressed with xz, mounted read only
and never unpacked: it installs at once, takes its room once, and the app
cannot change it. Every ZyperOS image already mounts squashfs through a loop
device for PortMaster's runtimes.

```
block-drop-32.zyper           one squashfs file
├── zyper.manifest            text, one key a line
├── icon.png                  the shelf's icon
├── shots/1.png ... 5.png     pictures of it, 4:3
├── bin/aarch64/block-drop    the program
├── lib/aarch64/              libraries its API level does not give
├── data/                     its read-only files
├── i18n/es.txt ...           its own words, one file a language
├── LICENSE, licenses/        one file for each part it carries
└── game.pck                  a Godot game, in place of bin/
```

| Rule | |
|---|---|
| CPU | aarch64 with the system's glibc. `bin/<arch>/` leaves room for another. |
| Libraries | Of the system, only those its API level names (`sdk/abi/needed-1.txt`: the C library, SDL2, SDL2_ttf, libzyper, libzyvideo for video, and libcurl for HTTP and HTTPS). Every other library it needs it carries: as source in `parts/<name>`, which `zyper build` makes a piece of the program with none of its names in any other library's sight (`sdk/docs/libraries.md`), or in its own `lib/aarch64/`. `zyper check` and the catalog refuse a pack that needs anything else, and name it. |
| Size | 100 MB a pack, a shared runtime apart. More only by a maintainer's yes. |
| Icon | Pixel art on a flat plate: a square PNG that is a whole-number scale of a 16, 24, 32, 48 or 64 grid, at most 32 colors, its four corners one color (the plate), no words. ZyperOS rounds the corners. |
| Pictures | One to five, 4:3, at 640 x 480 or 1024 x 768, taken from the app itself. |
| Paths | An app reads and writes only the folders the SDK names (`zy_dir`). A pack that names another path is refused. |
| Signature | None in the pack. The catalog signs the list, and the list holds each pack's size and SHA-256, so the same bytes check out from any mirror. |

### zyper.manifest

Text, one key a line, as System Update's lists are (docs/updates.md): the
handheld needs no JSON or YAML parser. The handheld reads past a key it does
not know, so an older ZyperOS reads a newer pack; the catalog's robot and
`zypack-check FILE` refuse one, since a misspelled `asks` would be lost in
silence. One space after the key, no empty line, 255 bytes a line and 8192 a
file at most, LF or CRLF.

Every manifest has `id`, `name`, `by`, `kind`, `what`, `line`, `version`,
`build`, `api`, `runtime`, `license` and `source`, each once; `exec` with
`runtime native` and never with another. `asks`, `folder`, `memory`,
`control` and `needs` are there when the app needs them.

```
zyper-pack 1
id block-drop
name Block Drop
by kaori
kind games
what Puzzle game
line Falling blocks, forty lines, one more try.
version 3.2.0
build 32
api 1
runtime native
exec bin/aarch64/block-drop
license GPL-3.0-or-later
source https://git.example.org/kaori/block-drop
asks rumble When a line clears
asks lights They count your lines
memory 192
control a Rotate
control b Drop
```

The pack, its names and its addresses in this file are made up.

| Key | What it is |
|---|---|
| `zyper-pack` | The format, first line. A change an old reader must not read past changes this number. |
| `id` | Lower case letters, digits and dashes, 3 to 32, the first a letter. Unique in the catalog and never given to another app. Its folder's name on the card. |
| `name` | As the shelf shows it, 24 characters at most. |
| `by` | Who made it, as the store shows it. |
| `kind` | `games`, `apps` or `tools`: its tab in the store. |
| `what` | Two or three words for what it is ("Puzzle game"). |
| `line` | One sentence, 60 characters at most, for the store's list. |
| `version` | For people. |
| `build` | A whole number that only grows. The handheld compares builds, never versions. |
| `api` | The lowest API level it needs (below). |
| `runtime` | `native`, or a shared runtime's name (`godot-4`). |
| `exec` | The program, inside the pack. Not for a runtime's games. |
| `license` | An SPDX name of an open license; its text is `LICENSE`. |
| `source` | The public repository it is built from. |
| `asks` | One line for each thing it asks for beyond its own folder: `rumble`, `lights`, `internet` or `card`, then the maker's reason in 60 characters at most, which the handheld shows. `lights` is the handheld's LEDs: the player reads **LEDs** (in each language, MENU > LED Lights' own word for them). A card folder is asked for by `folder`, not here. `card` is the whole card (The whole card, below). |
| `folder` | One folder at the top of the card that is the player's and that the app uses (`Books`). See Card folders. |
| `memory` | The most memory it means to use, in MB, 1 to 4096. With none the robot's start check holds it to 256. |
| `control` | A button and what it does, for the in-game menu's All Controls. The buttons: `a b x y l1 r1 l2 r2 l3 r3 start select up down left right dpad lstick rstick`. |
| `needs` | Hardware it cannot work without (`stick`). The store hides it on a handheld that lacks it. |

Its words for the store's page (the longer text, what is new in this
version) are `about.txt` and `news.txt` beside the manifest, plain text, and
each language's beside its `i18n` file.

## What an app can use

The SDK is one C header, `zyper.h`, and one system library, `libzyper`,
beside the SDL2 every ZyperOS image ships. It is under the MIT license, so a
maker picks any open license for the app. The first level is for C and C++;
Godot games come through a shared runtime and a plugin, once a Godot 4 game
has been measured on these handhelds.

It is in [sdk/](../sdk/README.md): `sdk/include/zyper/zyper.h`, included as
`<zyper/zyper.h>`, the tokens beside it (`<zyper/tokens.h>`), the library's
source, and a first app, `sdk/examples/hello-buttons`. Three pieces of level 1
are built: the core (the screen, the buttons and the sticks, an app's folder
and its saves, its life), the look (glyphs, the tokens, text, the theme
and the language, the key legend, the question), and what an app with files
and pages needs (a typeface of its own, pictures, the keyboard, the status
bar, the panel's size, the motor, the system's sounds). And the system's
side of them: the card for an app that asks for all of it, the second card
as it comes and goes, what the system changes at a card's top and in Bios
for such an app, the folder picker, staying awake. The table below says
which rows are there; the rest is planned, and `zyper.h` lists it. `make sdk`
builds the library and the example for a computer, where the keyboard is the
buttons and the app's folders are beside the program.

A maker's command, `sdk/bin/zyper`, is built too: a new app from a template,
its build for a computer and for the handhelds, a run as any handheld, the
catalog's checks, the pack and a push to a handheld. Its pages are
[sdk/docs](../sdk/docs/README.md), from a first app in a window on.

An app asks what the handheld has, never which handheld it is: there is no
device name to test, which is the launcher's own rule for device code
(docs/porting.md) made true by the API.

| Area | Level 1 | Asks for | In the SDK |
|---|---|---|---|
| Buttons | The buttons as the profile maps them, and as printed. The library hands an app the buttons a game plays with and leaves out the system's (MENU, the volume keys, POWER). SELECT is handed over too, and an app gives it no job of its own; one that shows a game another computer runs sends it on to that game, whose button it is. An app that reads the pad's nodes itself sees every key of the pad, those too (The box, below): it can act on none of them for the system. | nothing | there |
| Sticks | With the player's calibration; `zy_has` says whether there are any. | nothing | there |
| Screen | The canvas, 768 units high and as wide as the panel's shape makes it (1024 units on 4:3, 1365 on 16:9, 768 on 1:1), with 24 units of safe room at each edge, already turned for a panel mounted turned. An app draws with SDL2's renderer on OpenGL ES 2, or with an OpenGL ES 2 context of its own. | nothing | there |
| Glyphs and look | Each button's glyph as this handheld prints it, the tokens, Lexend, the theme and the language, the question with two answers, the key legend, the bottom sheet over a page. | nothing | there |
| Its own type | A TrueType or OpenType face of its pack, or the system's, at any size up to 400 pixels an em, bold and italic: measured, broken into lines and drawn a page at a time from one texture a face. A long line cut with its sign, or sliding under the cursor. | nothing | there |
| Pictures | PNG, JPEG and BMP, made no larger than asked as they open; none over 8192 pixels a side or 64 megapixels. | nothing | there |
| The keyboard | The system's own, over the app's frame: a text, a name's rules, a suffix that is not typed, characters to refuse, a longest length. | nothing | there |
| Status bar | The clock as the player writes it and the battery, where the system's screens have them; a pop-up line under them. | nothing | there |
| The panel's size | Its lit area in millimeters, so a page's letters are one size to the eye on every handheld. | nothing | there |
| Lists | A list's cursor and window, moved as the system's lists move. | nothing | there |
| The system's sounds | Move, accept, back, deny, edge and reward, in the player's voice and silent with UI Sounds Off. | nothing | there |
| Sound | A stream into the system's mix, through the same equalizer and volume boost as ports. The volume of the sound card stays the system's: an app cannot set a control of its mixer. The equalizer, the boost and a volume made in software are steps of the default device, and an app that opens the card's playback node itself plays past them. No microphone: a box has no capture node. | nothing | SDL's audio on its default device goes through them, and how soon a sound is heard is the size of the buffer the app asks SDL for (`sdk/docs/sound.md`); a call of its own is planned |
| Video | H.264 and HEVC, decoded in the app's own process: units in, a texture out, with a low delay for a stream somebody plays with (Video, below). `zy_video_can` says what this handheld was measured to play, and no where nobody has measured it. | nothing | there |
| Its folder | Its saves and settings; a write is whole or not at all. | nothing | there |
| Life | Pause (MENU, the lock), resume, quit: it gets a moment to save. A paused app is stopped whole, so the other end of a connection hears nothing from it and may close it: the app connects again at `ZY_EV_RESUME`. | nothing | there |
| Battery, keep awake | The level and the charger; holding Auto Off for a timer or a video. | nothing | there |
| Rumble | The motor, at MENU > Sound > Rumble's level, run by the system for the app (The motor, below). Nothing where there is none. | `rumble` | there |
| LEDs | The handheld's LEDs, the ones MENU > LED Lights sets. An app drives no LED: it gives a sign, a thing done or a thing to cheer (`zy_light`), of those this handheld's LEDs have (`zy_light_has`), and the system shows it by the player's LED settings, one a second at the most. A battery warning always wins. A bar with a value of the app's own is planned. The manifest's word is `lights`; the player reads **LEDs**. | `lights` | there |
| Internet | Sockets (TCP and UDP), the system's certificates file (`zy_ca_file`) and a name lookup no frame waits for (`zy_lookup_start`): there. libcurl is in the API level's promise, for HTTP and HTTPS, and `zy_net` says the network's state (off, on with no network, up) with an event when it changes. An app that wants a network it has not got says so (`zy_net_wanted`), and the menu over it has Turn On Wi-Fi (Wi-Fi over an app, below). It is the handheld's whole network, its own address and the home network included (What `internet` reaches, below). | `internet` | there |
| A card folder | The one folder its manifest names. | `folder` | there |
| The folder picker | A folder of the card's the player chooses in a list the system draws, four at most. | nothing: the player's choice is the yes | there |
| The whole card | The card's top and the player's folders on it, and the second card where there is one, as a file manager needs them. The system's own folders are hidden and the ones it runs programs from are read only. A folder made, renamed or removed at a card's top and a BIOS file put into Bios are asked of the system, which does them after it has held the name to its rules. | `card` | there |

The look is the system's own, from the same sources: the colors and the
sizes are the design tokens' (`<zyper/tokens.h>`, written by `make design`),
a theme with the player's accent and background is the launcher's own
arithmetic written out as numbers, and a button's glyph is drawn from what
the handheld's profile says of its cap. An app's words are its own, a file a
language in its pack (`i18n/<language>.txt`, `key = text` a line), read
through `zy_tr` with English and then the key as what it falls back to. The
keyboard's own words are the launcher's strings written out
(`sdk/src/words.h`, `make sdk-facts`), and the status bar is the top bar's
measures.

The library reads pictures with stb_image (`sdk/src/third_party/`, public
domain or MIT), with its PNG, JPEG and BMP readers alone. A picture is
someone else's file: its size is read from its header and checked before
anything is decoded, the decoder's memory is held to what a picture of that
size can need (a PNG that says 1 x 1 and inflates to 200 MB is refused with
half a megabyte held), and `make check-sdk` opens thousands of damaged
copies under the sanitizers.

Later levels: USB devices, achievements, the Link Cable's link.

### Video

`libzyvideo.so.1` is a system library of its own beside `libzyper`, with its
own header (`<zyper/video.h>`) and its own list of names
(`sdk/abi/zyvideo-1.txt`), so an app that shows no video loads no decoder.

The decoder behind it is the image's FFmpeg, on the CPU. An app never links
FFmpeg itself: its libraries change their names with every major version, so
the level promises `libzyvideo.so.1` alone and `zyper check` refuses the
others. No image's FFmpeg has a part under the GPL, so an app keeps the
license it has.

A stream from the network is someone else's file, and a decoder is a large
reader of it. It runs in the app's process and in its box, and nothing of
the system's decodes for an app, so a stream that breaks the decoder breaks
that app alone. The box gives an app no decoder device.

What a handheld plays is measured on it (`tools/zyvideo-bench.c`) and is in
its facts, a line a size, `video h264 640 480 60 low-delay`: 95 units in 100
decoded, copied to a texture and drawn in three quarters of a picture's time,
at the bitrate a game is sent with. A handheld with no line plays no video,
and `zy_video_can` says so; nobody guesses for it. Low delay has lines of its
own, since the cores can then share only the slices of one picture, and
`zy_video_can` is asked with the flags the video is opened with.

- **`zy_video_put` decodes on the thread that calls it**, any one thread of
  the app's, and returns when it is done: it can say at once that a unit was
  broken. `zy_video_take` is the app's thread's, runs beside it and waits
  for no decoding. The app ends its thread before `zy_video_close`.
  `<zyper/video.h>` has the whole list of what may run at the same time.
- **After a broken or a missing unit every put says false** until one with a
  key picture, and nothing is decoded meanwhile. The app asks its sender for
  a key picture then.
- **A sender is asked for four slices a picture** and no B pictures. A
  picture in one slice is decoded by one core; the facts are measured with
  both, and a line is what four slices reach.
- **The menu stops the app in the middle of whatever it does**, a put too,
  and it goes on from there. The video stays good; the connection may not
  (Start, pause, quit, below).

`make check-zyvideo` decodes damaged streams under the sanitizers, 600 copies
of each of five, and holds the library to its list of names.

### The whole card

`asks card` is the strongest thing an app can ask for. The card holds the
player's games, saves, music and pictures, and it also holds the system: its
programs and settings, the accounts the player signed in to, every other
app's saves, and folders whose files the system runs with every right,
outside any box. An app that could write one of those would be root at the
player's next press on a port. The rule the layers below keep is one
sentence: **an app never makes code run outside its box.** So:

- **In the catalog it is always a maintainer's decision**, for an app's
  first use of it and for every version after, never the robot's and never
  ZyperBot's (How a decision is made, below). An app that only needs the
  player's books or pictures names one `folder`, or asks for the folder
  picker, and needs no `card`.
- **The player is asked**, as for every permission, with the maker's reason.
- **The box has a card in three layers** (`src/zyrun.h`, "A card in the
  box", lists every place and where the system runs it; `tools/zycard.h`
  makes them, outside the box, on a stage the box follows: below). The
  names are one table, `src/cardown.h`, matched in any case of their
  letters, as the card's own filesystem holds them:

| At the card's top | An app with `card` |
|---|---|
| The top itself | Lists it and reads the files at it. Makes, renames and removes nothing there by its own hand: no new `ZyperOS.next`, no second folder of games in another case. It asks the system (What the system changes for an app, below). The logs Report a Bug saved, which a version before 1.1.3 left there, are moved into `ZyperOS/logs` before the app has the card (`src/cardlogs.h`); where they cannot be, a Roll Back that waits for them among the reasons, the app starts without that card. |
| `ZyperOS`, every folder named `ZyperOS.` and more (what System Update stages or keeps), `TortOS`, `Apps`, `Developer`, every dot folder (`.userdata` among them) | An empty folder in its place: neither read nor written. |
| `Emulators`, `Bios`, and on a second card whose top is its games root `Ports` and the folders of the systems whose games are programs | Read, never written: the system runs programs from them. A BIOS file a system lists goes into `Bios` through the system. |
| `Roms` | Read only at its own top; each system's folder in it is the app's to write, but `Ports` in any case and the folders of the systems whose games are programs (`J2ME`, `OpenBOR`: below), which are read and never written. |
| Every other folder (`Saves`, `Music`, `Screenshots`, the player's own) | Read and written, but for `Saves/openbor`, which is read and never written (below). |

**Games that are programs.** Most games are data: an emulator reads them
into a machine of its own, and nothing the emulator means a game to do
leaves that machine. Some are not. A Java game is a jar that a real Java
machine runs with nothing held back, so it starts any program. An OpenBOR
game's scripts write a file at any path, and OpenBOR reads loose files
beside its saves in place of a game's own, scripts among them. The system
runs both with every right, so their folders are read only for an app, as
Ports is and for the same reason: `Roms/J2ME`, `Roms/OpenBOR` and
`Saves/openbor`, in every games root, at the top of a card that is its own
games root, and under each name EmulationStation has for the shelf. The
keeper makes `Saves/openbor` where a card has `Saves` and no such folder,
so that it is never an app's to make. The player adds, renames and deletes
such games with File Transfer or a card reader. Which systems these are is
not a list in the code: every system in `config/systems.cfg` says what its
games are, `files|TAG|data` or `files|TAG|programs`, the kept folders are
generated from those lines (`src/cardruns.h`, `make sdk-facts`), and a
system added without the line stops the build's checks. The library says
why such a folder is read only (`zy_card_in_kind`: `ZY_IN_PROGRAMS`), so a
file manager tells the player in its own words and keeps no list.

A standalone Flycast's saves, `Saves/flycast`, are not such a folder. The
one script Flycast can run (a Lua script, with all of Lua's libraries) and
the setting that names one are read from its settings folder alone, which
is in `Emulators/Flycast`, and `Emulators` is read only for every app.
What it keeps in `Saves/flycast` (memory cards, the console's flash) it
reads as data, so an app with the card can back those up and put them
back.

**What `card` still is.** The games, saves, cheats, borders and covers an
app with `card` writes are read later by an emulator, a port or the
launcher, which run with every right and in no box. A fault in one of them
that a file can reach is that app's to try, as it is any downloaded game's.
Nothing holds that but the maintainer's look at every version of such an
app. An emulator in a box of its own is later work.

Nothing is run from any of it, and no set-id file or device node on it
counts. A write where it is not the app's fails as on a read-only disk
(EROFS). A folder comes into its layer only as a folder of the card's own,
never through a link. And an app makes no link: the box refuses `symlink`
and `link` to every app, with or without `card`. That matters on a second
card with ext4, whose filesystem has links (the system card's exFAT has
none): a link among the games would be followed by the launcher, an
emulator or a port, outside any box. A link the player already had there
is a name like any other to an app with `card`: it can rename it or remove
it, and it then leads where the player made it lead. The system's own
doer and its layers follow none. What comes to the card's top after the app started
shows as the top does, read only: nothing of the system's own is made there
while an app runs but System Update's staged system, which is signed.

**Who makes the layers.** Neither card is bound in the box by the box
itself. `zyapp` leaves a small keeper outside it for an app that has the
card: a process in the system's own mount namespace, which holds a stage
for the box, a small tmpfs the system's namespace shares, with each card in
its layers on a folder of its own. The box has the stage as a slave of
that, at `/media/.cards`, read only, and `/media/Card` and `/media/Card 2`
are links to the two folders. What the keeper mounts on the stage or takes
off it, the kernel mounts and takes off in the box in the same step. A
mount keeps the flags it has when it is copied, so a layer is never made on
the stage and then given its flags: it is made aside, with every flag it is
to have, and bound on in one step. The keeper ends with the app, and its
stage with it.

**The second card**, on a handheld with two slots, is the app's too while it
is in and its games are used (MENU > Storage's answer for that card), at
`/media/Card 2`, in the same layers. A card first put in while the app runs
is the app's at its next start, once the player has answered for it. It
comes and goes while an app runs: `ZY_EV_CARD` says when. The system's own
unmount has to reach the app's box, or Eject would say "ejected" with the
filesystem still mounted in there, and a card pulled out would stay a dead
mount for as long as the app ran: a bind of it in the box is a mount the
unmount never reaches (`make check-zyrun` shows it, on a loop device). So
the keeper puts the card on the stage while cardslot's state file says it
is mounted, and takes it off when it does not. A file the app keeps open on
a card that left reads on, or fails as the card's device does, until the
app closes it: that much is the app's own to let go of, and it ends with
the app. The keeper holds no file of a card between two requests, and ends
a copy from the second card before it takes the card off.

**What the system changes for an app.** A file manager still has to make a
folder for the player at a card's top, rename one, remove an empty one, and
put a BIOS file where a system looks for it. A top the app could write is
a top where it makes `Developer/authorized_keys` or a `ZyperOS.next` the
next start runs, and some files in `Bios` are programs. So both stay read
only, and the app asks the keeper, which does the change from outside the
box (`src/cardask.h`, `src/carddo.h`):

| Asked | Done when | Never |
|---|---|---|
| A folder made at a card's top | The name is nobody's by the one table (`src/cardown.h`: none the box hides or keeps, no games root, none of the system's folders of the player's files such as `Saves` and `Music`, no dot name, no name Windows keeps for a device), in any case of its letters; the card's filesystem takes it as written (255 bytes of UTF-8 at the most, no control character, no quote, star, slash of either kind, colon, angle bracket, question mark or bar, no space at either end, no dot at its end); and nothing has it. | The short name FAT keeps beside a long one (`DEVELO~1` for `Developer`), on any card. |
| A folder or a loose file there renamed | Both names are nobody's and the new one is free. | Over something that is there (`renameat2` with `RENAME_NOREPLACE`). A link. |
| An empty folder or a loose file there removed | Its name is nobody's. | A folder with anything in it. A link. |
| A file put into `Bios` | Its name there is one a system's configuration lists as a BIOS file, in any case: the names of `config/systems.cfg`'s disc bios fields and bios lines, which is what the launcher's "needs Bios/..." line under a game reads, and of its `firmware-of` lines, the files a system runs without (`gba_bios.bin`, the DS's dumps), which the launcher asks for under no game and the library calls optional; all written into the keeper as it is built (`tools/cardgen.py`, `src/cardbios.h`). The file is one the app can read: it is looked for in the card as the box has it, a part at a time, never through a link. It is 64 MB at the most (the largest a system lists is 2 MB). | A name in a place of `Bios` the system runs programs from (your PICO-8, the J2ME runtime). Over a file that is there, unless the request says so. Half a file: it is copied to a part's name in the folder, written out, and renamed. |
| A BIOS file removed | The same names. | A link, a folder, your PICO-8. |

A folder made or renamed is the app's to write at once: the keeper gives it
its layer on the stage as it makes it, and the box follows. A folder it
renames or removes has its layer taken off first, since the kernel renames
no folder something is mounted on where it is asked.

The way in is two pipes on the stage, as the motor has one (The motor,
below): the app writes a request into the first and cannot read it; it
reads the answer from the second and cannot write it. A request is 1024
bytes, fixed, one write; anything else in the pipe is dropped. One request
at a time: a copy into Bios is done a piece at a turn of the keeper's loop,
and a request that comes meanwhile is answered "busy". While a copy runs
the keeper says how far it is in the answers' pipe, four times a second at
the most (16 bytes: the request's number, the bytes copied, the bytes
there are), which the library gives the app as `ZY_EV_CARD_PROGRESS`; a
copy that is over sooner has its answer alone. Nothing in a
request is a path the keeper opens as it is written. A name at a card's
top is one name given to a call on the open top, and one that is already
there is taken from the folder's own list, so a FAT short name names
nothing. Every folder under the top and the file to copy are opened
beneath the folder they start from with no link followed: `openat2` with
`RESOLVE_BENEATH` and `RESOLVE_NO_SYMLINKS` where the kernel has it (Linux
5.6; the handhelds that start apps run 5.15 and 7), and on an older kernel
one open a part with `O_NOFOLLOW`, none of them `..`. `make check-zyapp`
holds every refusal, a link at each place, and a folder swapped for a link
while the copy is asked for, on any computer.

The library's side is `zy_card_top_make`, `zy_card_top_rename`,
`zy_card_top_remove`, `zy_card_bios_put` and `zy_card_bios_remove`: none
waits for the card, each returns the request's number, and the result is
the event `ZY_EV_CARD_DONE`. `zy_card_own` says whether a name is the
system's, `zy_card_in_kind` why a folder one level in is read only (a games
root's ports, or a system whose games are programs), and
`zy_card_bios_known` and `zy_card_bios_list` answer from the library's own
copy of the list, so an app keeps no list of any of them.

The keeper ends with the app, and the kernel tells it: it is a child of the
process that becomes the app, and asks for a signal at its parent's end
(`PR_SET_PDEATHSIG`, in every kernel a handheld runs). So the stage goes at
once however the app ended, also while a child of the app still runs, and
an app that closes every file it has ends nothing. One thing to know: the
kernel's parent is the app's first thread. An app whose `main` ends with
`pthread_exit` while other threads go on loses its card for the rest of
that run. An app can do nothing else with its keeper: it can signal its own
process alone, and a wait for its children only says the keeper has ended.

Not tried on a handheld yet: any of it.

### What the system tells an app

The library links no table of handhelds. What it knows of the one it runs on
is a text file, `key value` a line, written from that handheld's profile
(`sdk/facts/<id>.txt`, `make sdk-facts`): the screen's pixels and shape, the
pad's name, each button's key code, what is printed on it and its cap (its
shape, and the mark on one that carries a mark and no word), the sticks'
axes and dead middle, the panel's lit area in millimeters, whether it has a
motor and LEDs. Every image
has them in `/usr/share/zyperos/sdk/facts/`. A new handheld is a new file,
and no app is built again for it.

| In the environment | |
|---|---|
| `ZY_FACTS` | The facts file of the handheld the launcher wears. With none, the image's own, `default.txt` there. |
| `ZY_APP_DIR`, `ZY_DATA_DIR` | The pack and the app's own folder, as the box has them (`/app`, `/data`). |
| `ZY_CACHE_DIR` | Its cache (`/cache`). |
| `ZY_ALLOWED` | What the player allowed it of what it asks for, words with spaces between them. |
| `ZY_PICKED`, `ZY_PICKER` | The folders the player picked for it, by their names under `/media`; and whether the system shows its folder picker when the app asks. |
| `ZY_AWAKE` | The file an app says it is to be kept awake by. |
| `ZY_NET_WANTED` | The file an app says it wants the network by, only for an app with `internet`. |
| `ZY_RUMBLE` | The pipe an app writes its wishes for the motor into, only for an app that asked for `rumble` and was allowed it. |
| `ZY_PAUSED` | The same pipe, for every app: where the SDK's library says that a pause is taken (The motor, below). |
| `ZY_THEME`, `ZY_TONE`, `ZY_ACCENT` | The look that is on, in the words the settings keep: `light` or `dark` (Auto already turned into one of them), that theme's background, and the accent. With none, the themes as they ship. |
| `ZY_LANG` | The player's language, as the system names it (`pt-BR`). With none, English. |
| `ZY_FONTS` | The folder of the system's faces. With none, the image's own copy, `/usr/share/zyperos/card/ZyperOS`. |
| `ZY_CLOCK` | MENU > Clock: `12` or `24`. With none, 24. |
| `TZ` | MENU > Clock's time zone, by its name in `/usr/share/zoneinfo`. With none, UTC. |
| `ZY_SOUNDS`, `ZY_SOUND_LEVEL` | The folder of the voice MENU > UI Sounds has on (`.../res/sounds/wood`), and how loud its sounds are, 0 to 100. With either missing, or UI Sounds Off, an app's `zy_sound` is silent. |
| `ZY_RUMBLE_LEVEL` | MENU > Sound > Rumble as a percent of what an app asks, as it was when the app started: 0, 35, 65 or 100. What an app may show; the system reads the level itself for each run of the motor. With none, 100. |
| `ZY_BATTERY_ICON` | MENU > Battery Icon, in the setting's own words. With none, the charge in the battery. |

The launcher says what the player set as it hands the app over, in one
small file (`src/appenv.h`): the theme as it is at that moment, Auto already
turned into light or dark, with its tone and accent, the language, the
clock's form and zone, UI Sounds' voice and level (neither with UI Sounds Off), the
motor's level, the battery icon, and the facts of the handheld it wears.
`zyapp` makes the app's environment of it, in the system image where no
card can change it. It takes a line only when its name is one of those
variables and its value is inside that name's rule: a word, a number, or a
path under the image's own `/usr/share/zyperos`, which is all an app's box
has of the system. Any other line is passed over and said in the log, so a
file nobody meant to write gives an app nothing. An app started by hand,
with no file, has the library's defaults. A start again (the folder picker)
has the same file.

What an app has of the card is under `/media`: its manifest's folder at
`/media/<Folder>`, each folder the player picked for it by its name, and
for an app with `card` the card at `/media/Card` and the second card at
`/media/Card 2`, both links into the keeper's stage at `/media/.cards`.
`ZY_CARD_ASK` and `ZY_CARD_SAID` name the stage's two pipes.

Three signals are an app's life, and the library gives them as events:
`SIGUSR1` before the system stops it (MENU's menu over it, the lock), 100 ms
ahead, so it saves; `SIGCONT` when it runs again; `SIGTERM` to leave,
2 s before it is ended. An app sends none of the stopping signals nor
`SIGCONT` itself, to itself or to anything (Stopped is stopped, below).
What the pad sent while it was stopped was pressed in the system's menu:
the system empties the pad's queues before the app goes on, and the library
reads past what is left. On Linux 4.9 the system cannot empty them, and the
menu takes the pad for itself while it is up instead. A fourth event has no
signal: `ZY_EV_CARD`, the second card in or out, which the library finds by
looking at the card's place in the box, twice a second at the most. A
fifth is the keeper's answer: `ZY_EV_CARD_DONE`.

**Auto Off counts over an app**, as on the system's own screens: MENU >
Auto Off's time with no button pressed, and the app is told to leave, has
its 2 s to save, and the handheld turns off. An app the player only watches
(a timer, a slide show, a long copy) says `zy_keep_awake`: while that is on
and the app goes on showing frames, the library moves the time of one file
in the box's own `/tmp`, every 10 s, and portkeys, outside the box, takes a
time that moved as somebody there. An app that stops showing frames, is
paused under the in-game menu, or ends holds nothing. That is the library's
rule: the system reads the file's time and does not count frames, so an app
that moves the file by its own hand holds Auto Off while it runs, which the
catalog's look at an app is there to see. POWER and a battery run flat are
never held.

**Wi-Fi over an app.** An app turns Wi-Fi neither on nor off: the player
does, in the menu MENU opens over the app. An app that needs the network
and has none (`zy_net`) says `zy_net_wanted`: a file in the box's own
`/tmp`, there while it wants it. portkeys looks for the file through the
app's root as it opens the menu, and tells the menu's process
(`--net-wanted`), which reads for itself, from the app's folder, whether the
player allowed it the internet, and from the system whether there is a
network. Then the menu has one row more, right under Continue: **Turn On
Wi-Fi**, or **Wi-Fi** where it is on and joined to nothing. A on it is what
Report a Bug's Turn On Wi-Fi does: the saved network joined, 15 s at most,
or MENU > Wi-Fi's list. With a network joined the menu closes and the app
goes on, with `ZY_EV_NET`. All an app can do with the file is show or hide
that row; it draws nothing over the app and turns nothing on by itself.

### API levels

One whole number. A level only adds: `libzyper.so.1` keeps every function it
ever had, each under the level that added it (`ZYPER_1`), and a check
compares its exported names with a list in the repository
(`sdk/abi/zyper-1.txt`, `make check-sdk`) and fails on one removed or
changed. An app says its level to the library as it opens (`zy_open`), and a
library of a lower level refuses it in words. A pack says the lowest level
it needs; a handheld runs every pack at or under its own, and the store hides
the rest. A level changes only when the SDK grows, not with each release.

## The box

Every app, one from the store or one pushed over the cable, starts through
`zyrun`, which builds the box and then becomes the app. The box needs no
second user, so an app can write its own folder on a card that only root
writes, and open the graphics driver as ports do.

| | What an app has | What holds it |
|---|---|---|
| Files | Its pack read only, its own folder and its cache, its card folder if it names one, the folders the player picked for it, the system's libraries read only, and the device nodes for the screen, sound and buttons. No Roms, no Saves, no settings, no accounts, no other app; with `card`, the card in its layers (The whole card, above) and still no settings, no accounts and no other app. | A mount namespace of its own, as a port's root is (tools/portroot.c); nothing else is in it. Each mount in it is the box's own, but the cards' stage, which follows the system's. |
| The system's own files | `/sys` read only: Mesa finds the graphics driver through it, and an app with none gets no picture ("EGL not initialized"). It is all of `/sys`: the handheld's addresses on a network (MAC), the card's serial number and the battery are read there. A `/proc` of its own processes alone, with no kernel settings in it, on Linux 5.8 and later; on an older kernel the whole `/proc`, read only, with the other processes hidden (What differs by kernel, below). | The read-only flag on that mount; `subset=pid` and `hidepid=4` on `/proc` where the kernel has them. |
| Devices | The nodes for the screen, opened as ever; none made, renamed or removed. For sound, each card's control node and playback streams and the timer the mix waits on, and no other node: no capture stream (the microphone), no sequencer, no MIDI. The pad's nodes to read and never to write or change: a write to one is a press, which every reader of the pad would take for the player's, the system's MENU and POWER among them. The sound card's mixer as the system left it. | The screen's bound read only: a node on a read-only mount still opens for writing. The sound's made anew in the box's own /dev, by the list in `src/zyrun.h`, the timer another user's and read only. The pad's each made anew in the box's own /dev, another user's, with no write bit, which user 0 with no capability cannot write, change or replace (`src/zyrun.h`, "The device nodes", has every node and why). The frame buffer's node the same way, and only on a handheld whose SDL asks it for the screen's size (its device.sh says `APP_FB=1`: the TrimUI Brick, Brick Pro and Smart Pro): read, never written, and of its calls the one that reads the screen's mode. A pad that comes later (Bluetooth) is in the box at the app's next start. A node's mode does not hold its ioctls, which the pad's driver and the sound card's control answer however the file was opened: those are the filter's (below). |
| Rights | Root's user number with every capability dropped, for good. It cannot mount, load a module, set the clock or change another process. | The capability sets, the bounding set and no_new_privs. |
| System calls | No network unless it has `internet`; a pair of local sockets joined to each other is a stream or a sequenced packet, never a datagram (which could be sent to a local socket of the system's), and has no name without `internet`. No link made. No message queue. No signal that stops or continues a process, sent by any call or by the kernel later (Stopped is stopped, below). A call newer than the filter's list answers "not there". Of the pad's calls every one that changes it for the system: no grab, no effect for its motor, no other key for a button, no other range for a stick, no other repeat (every ioctl of the pad's kind with the write direction, but the three that touch only the caller's own open file). Of the sound card's control node the calls that change the card: no control set, locked, made or taken away. Of the frame buffer's calls every one but the read of its mode: no other mode, no pan, no screen turned off. No signal to another process, by `kill` or by making it a file's owner; no other process's limits, CPUs or priority; no new namespace, by `unshare` or by `clone`; no ptrace, mount, bpf, reboot or module call; nothing typed into a terminal. | A seccomp filter, set before the app starts. |
| Open files | The three standard ones. | Every other one closed before the box is built. |
| Memory | It goes first when memory runs out, before the launcher. The shared memory and semaphores it made (the sound's mix is made of them, and they are the whole system's) are removed when it has ended, however it ended, and what was there before it is removed before it starts. | Its out-of-memory score; `zyapp sweep`, which `run_app` runs before the start and after every end. |
| The system's keys | MENU, the volume keys and POWER are acted on outside the box, as over a port (tools/portkeys.c); MENU+START held still goes home. An app sees those presses on the pad's nodes, as it sees every key: one pad is one node, and the system's keys are keys of the pad. It can press none, grab none and change none. | The pad's nodes are read only, and the filter refuses every call that changes a pad. |

An app is one process with threads. A thread starts through `clone` (the
filter answers `clone3` with "not there", and the C library falls back),
and a thread's priority or CPUs set by its own id are refused, which SDL
takes as a no. A child an app forks can signal the app's own process and
nothing else, itself included, since the filter knows one process id.
What an app does with the pad is never taken as the player's doing: it
cannot write the pad, and nothing the system decides (the folder picker,
Auto Off) rests on a key an app could have made.

**Stopped is stopped.** For the in-game menu and MENU's lock the system
stops an app's whole process group with one signal. No process of an app
can leave that group, and the kernel stops a process that is being made at
that moment with the rest. What keeps a stopped app stopped is the filter:
nothing in a box can have `SIGCONT` sent, or a stopping signal. `kill`,
`tgkill` and `sigqueue` refuse the five; `clone` takes no signal for the
parent but none and `SIGCHLD`; `prctl(PR_SET_PDEATHSIG)` refuses the five;
`timer_create` takes no `sigevent` (a timer by signal is `SIGALRM`:
`alarm`, `setitimer`, `timer_create(clock, NULL, ...)`; use a `timerfd`
for the rest); message queues are refused whole. So an app cannot stop
itself either (`raise(SIGSTOP)` is refused). The handhelds' kernels are
built without control groups, so there is no freezer behind this: the
filter is the wall, and `make check-zyrun` tries every way from inside.

**What `internet` reaches.** The handhelds' kernels have no network
namespace, so an app with `internet` is on the handheld's own network: it
reaches the internet, every device of the home network, and the handheld's
own address (127.0.0.1). What listens there while an app runs, and what
each asks a caller for:

| Listens | When | Asks for |
|---|---|---|
| Developer Mode's SSH (dropbear, port 22) | Developer Mode on, and a computer on the cable or SSH over Wi-Fi on | A key from the card's `Developer` folder, which no app reads. No password while an app runs. |
| The name `zyperos.local` (port 5353) | Developer Mode on | Nothing. It answers with the handheld's address and nothing else. |
| Addresses for the cable (udhcpd, port 67) | A computer on the cable in Developer Mode | Nothing. It hands the computer its address. |

Nothing else of the system listens while an app runs. File Transfer and its
PIN, Sync and its page, Player 2 and the launcher's own socket end with
the launcher, before an app starts, and `run_app` ends a Sync that a
launcher which crashed left behind, since Sync's page is on the handheld's
own address with no login. No service of the system takes a caller for
trusted because it is on the handheld. An app with `internet` can also read
the network's names and addresses (the interfaces, their MAC addresses, the
neighbours it has talked to), and listen on a port above 1023 while it
runs. An app without `internet` has no socket at all.

**How many processes.** An app has 512 processes and threads at once, all
of them counted together, and no more. The next `fork`, and the next
thread (`pthread_create`, `SDL_CreateThread`), fails with `EAGAIN`, as it
does for any program at a limit; the app goes on with those it has. An app
with SDL, sound, the library's picture threads and a fetch has under
thirty, and a Java or Mono runtime a few tens more. The limit is there so
that an app which makes them without end, by a fault or on purpose, cannot
take the last of the kernel's (about 8,000 on a handheld with 1 GB) and
leave the launcher, the menu or launch.sh none to start.

It is the kernel's own limit for a set of processes, the pids controller
of cgroup v2 (`CONFIG_CGROUPS`, `CONFIG_CGROUP_PIDS`). The system's start
mounts cgroup2 once at `/sys/fs/cgroup`; `zyapp start` makes a group for
the run, `/sys/fs/cgroup/zyperos-apps/app.<process>`, sets its `pids.max`
and moves in the one process that is about to become the app, so all the
app starts is born there. Nothing else is ever moved: the launcher, the
emulator, portkeys, the in-game menu, every game and port and the cards'
keeper stay in the root group, which gets no limit. No file of a group is
in a box and `mount` is refused, so an app cannot leave its group or lift
the limit. After the app's end the group is removed (`zyapp sweep`). The
usual limit, `RLIMIT_NPROC`, would hold nothing: the kernel counts it by
user and leaves out the first user, which an app is.

On a kernel built without the controller no app starts: `zyrun --probe`
answers no, with the reason in the log, and so does `zyapp start` on a
handheld. `make check-zyapp` lists the handhelds whose kernel is still
without it at every run, and a kernel that states a level for apps is not
built without it (Which handhelds start apps, below).

**What the box does not hold.** Said plainly, so nobody counts on it:

- **Room on the card.** exFAT has no quotas. Any app can fill the card
  through its own folder; a full card costs other programs their writes
  (a save that does not land, settings that are not remembered, an empty
  log) until the player removes the app, which Remove App does whatever
  the app left, at any depth.
- **The processor.** Nothing limits how much of it an app takes. An app
  that keeps every core busy makes the handheld slow. The system's own key
  readers run before every ordinary process (portkeys beside an app, and
  MENU+START's watcher), so MENU still stops the app at once and opens the
  menu, whose Quit ends it: TERM, and 2 s later one kill of its group,
  which ends every process of it. MENU+START held and POWER end it too.
- **The system's sounds over an app.** The sound's mix is memory that
  every program playing into it shares (alsa-lib's dmix), and a program
  that joins takes the sound's format from that memory as it finds it. So
  no program of the system's joins the mix while an app has it: the in-game
  menu over an app is silent, and so is the shutter of MENU's Screenshot
  (its pop-up shows the picture taken). Over a port both sound as ever.
  The volume's pop is played by the app's own equalizer plugin and stays.
- **An app's own word.** An app that asks to be kept awake holds Auto Off
  while it runs (above).

### What differs by kernel

The box is the same program on every handheld, and asks the kernel that
runs for what it has. Two kinds of kernel run on the handhelds.

| | Linux 5.15 and 7 | Linux 4.9 (the TrimUI handhelds) |
|---|---|---|
| `/proc` in the box | The app's own processes and nothing else. | The whole `/proc`, read only. |
| A call of another architecture | Ends the process. | Ends the thread that made it, which for a 32-bit program is the process. |
| A path the keeper opens for a request | One call that follows no link (`openat2`). | One open a part, each with `O_NOFOLLOW`. |
| The pad after the menu | Its queues emptied before the app goes on. | The menu takes the pad for itself while it is up. |
| An app's processes at its end | The signals to its process group, and the kernel's own kill of its group of processes (`cgroup.kill`, from Linux 5.14), which asks no process number. | The signals to its process group, which no process of an app can leave. |

On Linux 4.9 an app reads in `/proc` what every program of user 0 with no
capability reads there, but for the other processes, which are hidden from
it (`hidepid=2`, "On Linux 4.9" below): its own processes; the
network's tables (`/proc/net`: addresses, routes, the neighbours' MAC
addresses, open ports), with or without `internet`; the kernel's settings
and its symbols; the processor's and the board's names. It reads no other
process's environment, memory, open files, root or mappings, which need
the right to trace a process that has more rights than the app has, and it
writes nothing there. The programs of the system's that run beside an app
are given no secret on their command line: Developer Mode's SSH takes keys
only there, and is told so by a flag. `make check-zyrun` tries each of
these from inside on such a kernel.

**The sound card's mixer.** The control node of `/dev/snd` is the card's
mixer: the system's volume, its output switch. alsa-lib opens that node for
reading and writing before it opens any stream, and gives up the stream
when it cannot, so a control node made read only would leave an app with no
sound; and it would hold nothing, since the kernel's control code answers a
call without asking how the file was opened. So the node stays as it is and
the filter refuses the calls that change the card (a control written,
locked, added, replaced or removed, its scale changed). What an app's sound
goes through needs none of them: its default device is the equalizer's
plugin into the system's mix, and of that only the mix's card asks the
control node anything, one call that is the open file's own. Sound in the
box was heard on a Pixel 2 and an R36S before this rule; it is to be heard
again there with it.

**An SDL program and the pad.** SDL opens a joystick for reading and
writing first, "so we can do rumble", and for reading alone when that fails
(SDL 2.32.10, `SDL_sysjoystick.c`), so the pad is SDL's joystick and game
controller in the box. Its rumble call then fails and says so, and its
haptic code, which opens for both ways or not at all, lists no device. An
app runs the motor with `zy_rumble`.

### The motor

A motor is run by a write to the pad, and the pad is never an app's to
write. So the system runs it for an app: portkeys, which is beside every
app and outside its box.

- `run_app` makes a folder for the run with a pipe in it, before it starts
  either. portkeys reads the pipe (`--rumble`). It is the app's one pipe to
  portkeys, and every app has it: `zyapp` hands the folder on to `zyrun`,
  and `zyrun` puts it in the box read only, the pipe another user's with
  only the bit that lets it be written. `ZY_PAUSED` names it for every app.
- **The motor is a word of its own.** For an app that asks for `rumble` and
  was allowed it, `zyapp` says so twice before the app runs: to `zyrun`
  with `--motor`, which gives the app `ZY_RUMBLE`, the pipe's name for the
  motor; and to portkeys with a file beside the pipe that holds the one
  word `motor`. It writes that file new, or removes it, at every start, so
  nothing of the app before is left. portkeys takes a wish only where it
  reads that word. No file, or anything else in it, is no: a true wish
  from an app without the permission is read and dropped.
- **The pause is taken.** Before an app is stopped for the in-game menu it
  is told, and it has 100 ms to save and to bring its sound to rest. The
  SDK's library then writes a second record into the pipe, a mark and
  three zero bytes, once its last frame is shown; portkeys stops the app
  at that word and does not stand the whole 100 ms. An app's own code
  writes nothing for it. An app built with an older library, or a busy
  one, is stopped after the 100 ms, as before.
- **A wish** is 4 bytes: a mark, a strength from 0 to 100, a length in
  milliseconds up to 5 s. A strength or a length of 0 is a stop. Anything
  else in the pipe is dropped.
- **What becomes of it is the system's** (`tools/pkrumble.h`). The strength
  is times MENU > Sound > Rumble's level as the settings have it, not as
  the app was told: Off runs nothing. The pipe is read 20 times a second at
  the most, and the last wish of a read is the one that counts, so an app
  that writes without end changes nothing and finds the pipe full. The
  motor runs 10 s in a row at the most, and after that half of the time.
- **It stops** at the end of its length, at a wish of nothing, the moment
  the app is stopped for the in-game menu or the lock, the moment the app's
  end of the pipe closes (it ended, however), and when portkeys ends. A
  wish from before the menu that was not read by then is thrown away, so
  no motor starts for it when the app goes on.
- **The motor itself** is the one the system buzzes for the volume's top:
  the input device that says it rumbles (the pad's force feedback, or a
  vibrator's own), with the kernel ending the effect at its length; where a
  handheld's motor is a pin, its own device code runs it. The library's
  `zy_rumble` writes the wish and is true when the pipe took it.

Not tried on a handheld yet: the motor felt from an app, and stopped under
the in-game menu.

Later, with no change to any app: process, IPC and network namespaces,
memory limits, Landlock.

### Start, pause, quit

This part is built: `tools/zyapp.c`, `run_app` in `sd/zyperos/launch.sh`, and
`--app` in `tools/portkeys.c`, and the Apps shelf that asks for it
(`src/apps_screen.c`, below).

- **Before a start**, where the image has the store's engine, `run_app` asks
  it whether the store stopped this build (`zystore gate`, On the handheld
  below). An app starts on its yes alone. A stopped one does not start, the
  log has the store's reason, and the launcher comes back; and one whose
  question got no answer (the engine crashed, or was killed for memory) does
  not start either, since that is no yes. While an app runs its id is in
  `/tmp/zyperos_app_running`, so no update takes its pack from under it.
- **Start.** `zyapp start` mounts `Apps/<id>/app.zyper` in a mount namespace
  of its own, on a loop device it sets up read only, so nothing is left to
  unmount when the app ends, however it ends. It reads the manifest, and does
  not start a pack whose `id` is not its folder's name, one that needs a later
  API level, or a `runtime` other than `native` (those come later). Then it
  becomes `zyrun` with only what the manifest asks for and the player
  allowed: `Apps/<id>/allowed` holds the player's yes, one word a line
  (`rumble`, `lights`, `internet`, `card`, `folder`). With no file an app has
  its own folder and its cache and nothing more. `ZY_ALLOWED` in the app's
  environment names what it has. `run_app` hands zyapp the launcher's file of
  what the player set (`--env`), the equalizer's files (`--eq`), cardslot's
  state file on a handheld with a second slot (`--card2`), the folder with
  the motor's pipe (`--rumble`), the folder with the LEDs' pipe (`--lights`:
  handed on to the box only for an app with `lights`; portkeys reads the
  pipe and passes one sign a second at the most to the system's LED
  program), the system's certificates file (`--ca`:
  the card's `ZyperOS/cacert.pem`, which zyapp hands on to the box only for
  an app with `internet`; the box binds it read only at
  `/etc/zyperos-ca.pem` and names it in `ZY_CA_FILE`, which `zy_ca_file`
  gives the app), and `--picker`. It never hands it a script
  for the buttons: `zyapp start --computer --keys FILE` is for the catalog's start test
  of a pack, which is how the system gives an app a script on a handheld
  (the file read only in the box at `/run/zyperos/keys`, its pictures in
  `/cache/shots`), and no start from the shelf has that word.
- **Pause.** Before an app is stopped for the in-game menu or the lock, its
  process is sent `SIGUSR1`, if it has a handler for it, and has 100 ms to
  save and go quiet. Then the app and everything it started is stopped, its
  whole process group, and stays stopped until the system lets it go on
  (Stopped is stopped, above). `SIGCONT` is resume. An app that has no
  handler is stopped at once. The other end of a connection hears nothing
  from a stopped app and may close it, so an app with one connects again at
  `ZY_EV_RESUME`.
- **Quit.** `SIGTERM`, from Quit in the in-game menu, MENU+START held, or
  POWER. What is left 2 s later is killed, and the log says so.
- **Its output** goes to `Apps/<id>/log.txt`, as it wrote it, held to 256 KB
  (its start, a line counting what went, its newest lines), and the first
  64 KB of each run to the launcher's log too. There each line of it begins
  with the app's id and a bar, is written whole, is 512 bytes long at the
  most (a longer one goes on in lines marked `|+`), and has every control
  byte replaced, so nothing an app writes reads as a line of the system's.
  Where no pipe can be made for it the app runs with no log.

- **The folder picker.** An app that calls `zy_pick_folder` leaves a
  request in its own folder and ends with a status of its own (86).
  `run_app` then ends portkeys, starts the launcher for the list alone
  (`--pick-folder`, `src/pickfolder.h`), and starts the app again with the
  same words. The list is the card's folders a pick may be; A writes the
  choice to `Apps/<id>/folders`, B leaves it. The picker is the player's
  and never an app's way to stay: an app whose end was asked for (Quit,
  MENU+START, POWER) is ended whatever it answers; it is started again only
  after A or B in the list, never after a list that was not shown or that
  POWER ended; an app that asks again after the player's B, in the same
  run, is ended; and one run shows the list four times at the most. Nothing
  an app does in its box is taken as the player's doing: the list is the
  system's own screen, shown once the app has ended. A card with no folder
  an app may be given has no list: the picker's page then says so in one
  line, B closes it, and the app starts again as after a B in the list.
- **Its sound** goes through the player's equalizer and the volume boost,
  as a port's does: `run_app` writes the same ALSA files a port has
  (`eq-port.sh`), and the box has them and the launcher's bands read only
  where the plugin and alsa-lib look for them.

An app started from its shelf has a port's
loading screen with its icon on it, its play time is kept as a port's is
(the launcher hands the play over with the app, and `run_app` closes it as
the app ends), and the shelf comes back on it.

Tried on a Pixel 2 and an R36S with a first cut of the box (2026-12-22),
started from the Ports shelf as a port is: a program in it drew with
OpenGL ES 2 on Panfrost, played sound, read the pad and saved 1 MB to its
folder on the card; MENU stopped it under the in-game menu and Continue let
it go on; and 25 ways out (the games, the settings, the card's device, a
socket, a signal to init, ptrace, mount, a device node, the clock, the
backlight, the kernel's settings) were each refused. Not tried yet: a
TrimUI handheld's driver, and the 4.9 kernel.

### Which handhelds start apps

Four things say it, and none is a handheld's name. Where one of them is
missing or says nothing, the handheld has no apps.

**What the image carries** is said when it is built: zyrun and zyapp in
`/usr/lib/zyperos`, `apps` in the "has" line of `/etc/zyperos/system`, and
`HAS_APPS=1` in the card folder's device.sh. An image carries them where
the handheld has portkeys, which is an app's MENU, its POWER and its way
home: the RG35XX SP has none yet, so its image has no zyapp and it starts
no apps until it does.

**Whether the kernel can hold a box** only the kernel that runs can say, so
it is asked: the card's launch.sh runs `zyrun --probe` when the first app is
started (`apps_probe`), never at a start of the handheld, which runs no
program for apps. The answer is kept in the system's own folder on the
card, under the kernel's own line, the image's version and the level asked, so a later start
reads one small file and asks nobody, and a new kernel or system is asked
again. A no that may be over at the next start (the question could not be
asked, no cgroup2 was mounted) is not kept. Until the answer is known, the
launcher shows what the image says. The probe
gives up new rights and takes a system call filter in a process of its own,
makes a mount namespace in a second one, looks for loop devices, squashfs
and the limit on an app's processes, and reads the kernel's level (below).
The one thing it mounts is a procfs, over `/tmp` in that process alone, gone
with it. It leaves nothing, takes milliseconds, and says
what is missing in one line, which goes into the log. Where the
answer is no, the launcher is given the system's file without `apps` and
`store` in its "has" line: no store and no Apps in **MENU > Storage**, on a
card full of apps too, and an app asked for over the cable is refused with
the kernel's reason in the log. In their place the line has one word more,
`apps-closed`, first in it, and with it the launcher keeps Apps on the home for one page:
"Apps are not ready on this handheld yet." (DESIGN.md 11.102). The word
opens nothing: no app of the card is read, no list is asked for and nothing
is fetched. Apps is no game with it: a card with no game keeps the empty home
and its steps to copy games. A handheld whose device.sh says `HAS_APPS=0` has the same page.
A system older than its ZyperOS folder, with no zyrun or no zyapp in it,
gets no such word and shows no Apps, since System Update brings them.

**The kernel's level.** What a config cannot say is whether a kernel has
the repairs an app's box needs, so the kernel states it: `zyapps=N` in its
version text (`uname -v`), written there by its build from the board's
`linux/apps-level`. The handheld's device.sh names the level its apps need
(`APPS_KERNEL`), and zyrun refuses a kernel that states less or states
nothing. A line that is not there, or that is no number, is a no as well,
said before any kernel is asked. `zyapp start` asks the running kernel once
more at every start, and starts nothing when it is handed no level at all. The number goes up, in the kernel and in device.sh
together, when a box comes to need more of a kernel than it did.

The word is a promise, so the build that writes it checks it. One list,
plastron's `board/zyperos/apps-level.needs`, has the kernel options the
box needs of every kernel that states a level, and the kernel's build holds
the config the kernel was made with to that list: with one option missing it
stops, and there is no image. The number is each kernel's own: it goes up for
a repair of that kernel, which no option shows.
That says what the kernel was built with. That it does it is seen on the
handheld, at its first app's start (below).

**The first app.** A box that was never tried on a handheld is not one a
release offers. device.sh's `APPS_TRIED` is the Board item where the first
app started on that handheld is written down, with what Limit Test
(`tools/limit-test/`, on a test card, where `tools/limit-test-card.sh` puts
it, and in no release and no catalog) said there: 512
threads and then 512 programs reached and the next one refused, a new program
after them, and nothing of it left behind. While it is empty a release has no
apps there. A test card's build (`-test.N`) has them, on a kernel that states
the level, so that the first app can be started at all. A release candidate
(`-rc.N`) goes to everybody on the Test channel, so there Apps and the store
open for the first packs alone: launch.sh knows Books and Files, which the
store has, and Limit Test, which a tester copies to the card by hand, each by
the SHA-256 of its one pack (`APPS_FIRST_PACKS`), not by a folder's name, and
no other app starts. So a new build of Books or Files waits in the catalog
until a release candidate names it. An app that launch.sh refuses, or that
does not start, is named once over the shelf as the launcher comes back, with
why (`/tmp/zyperos_app_no`). With no sum there a release candidate
opens Apps for nobody. Nor do the launcher and zystore (which
reads the sums in `ZYPEROS_APPS_FIRST`) open another
pack for its name and picture there, which would mount it: it reads the word
`apps-first` in the has line, and an app whose files are not beside its pack
is on the shelf by its id.

Which handhelds start apps, as built today:

| Handheld | Apps | Why |
|---|---|---|
| Pixel 2, the R36S family (R36S, R36S Plus, R36H, RGB20S, R46H), G350, Brick, Brick Pro, Smart Pro, Smart Pro S | once a first app was started on it | Their images carry the tools (`HAS_APPS=1`). A release has no apps there until its kernel has the limit on processes and states its level, and a first app was started on it (`APPS_TRIED`). [feature-matrix.md](feature-matrix.md) says which have it. |
| RG35XX SP | not yet | Its image has no portkeys, so an app there would have no MENU, no POWER and no way home (`HAS_APPS=0`). |

`make check-zyapp` has a row for each handheld: that it has the tools or
not, and what its kernel as built answers. `make check-appslevel` holds each
kernel's level to the one its device.sh names, and `make check-app-run`
starts launch.sh with each handheld's own device.sh over a kernel that
states none, one that states less, and with no line. The one thing
the probe cannot ask without a mount is a pack's compression, so that check
fails for a kernel that would pass the probe with no xz for squashfs.

On Linux 4.9 a box is the same box, with these differences, none of them
run on such a handheld yet:

- `/proc` there has no `subset=pid` (Linux 5.8), so the box has the whole
  `/proc`, read only, with the system's other processes hidden: an app
  sees its own processes, and neither the name nor the command line of
  another. It writes nothing there: no kernel setting, no `sysrq-trigger`.
  The hiding is `hidepid=2` with a group no process is in. On those
  kernels it is a setting of the system's whole process list, so the image
  makes it where it mounts `/proc` at boot (the Brick's `inittab`, which
  the Brick Pro and the Smart Pro share), the same with an app and without
  one; the system's own programs, user 0 with every right, see all as
  before. zyrun tells the two kinds of `/proc` apart by what was mounted
  (is `sys` in it?), never by the mount's answer, reads the hiding and
  the read-only flag back from its own mount, and builds no box where one
  does not hold; `zyrun --probe` mounts the same way and answers no.
- A call of another architecture (a 32-bit program in a pack) ends the
  thread that made it, the answer every kernel has, where a newer kernel
  ends the process by an answer of its own (Linux 4.14; zyrun asks the
  kernel which it has). On a handheld that is the program's end all the
  same: a process there makes calls of one architecture from its exec on,
  and an exec leaves it one thread. The call is never made under either.
- The picture goes through a vendor's EGL there and not through KMS, and
  SDL's driver for it asks the frame buffer for the screen's size, so the
  box has `/dev/fb0` (above). The vendor's library is closed and was read
  by its strings only: what it opens in a box is known once an app has
  drawn in one.

## On the card

| Place | What is there |
|---|---|
| `Apps/<id>/app.zyper` | The pack. |
| `Apps/<id>/zyper.manifest`, `icon.png`, `about.txt`, `news.txt` | The pack's manifest, icon and texts, copied out at install for the shelf and the app's page, which mount no pack. What starts an app is the pack's own manifest. |
| `Apps/<id>/allowed` | What the player said yes to, one word a line. Written by the store; for a pushed pack by `zyper push`, with everything its manifest asks for. |
| `Apps/<id>/folders` | The folders the player picked for it in the folder picker, one name a line, four at most, the newest last. Written by the launcher. |
| `Apps/<id>/from-card` | An empty file beside a pack `zyper push` put there over the cable in Developer Mode: the store offers it no update and never says it left. |
| `Apps/<id>/data/` | Its own folder: saves and settings. Remove App takes it. |
| `Apps/<id>/cache/` | What it can make again, made at its first start. Storage may empty it. |
| `Apps/<id>/log.txt` | Its output, carried by Download logs. |
| `Apps/.partial/<id>-<build>.zyper` | A download not checked yet. Never started from. A try that was cut goes on from it. |
| `Apps/.runtimes/` | Shared runtimes, each downloaded once. |
| `Apps/.store/apps-<level>.txt` | The last good list, as its bytes came. Its signature is checked again at every read. |
| `Apps/.store/state.txt` | A line for each installed app with something to say: `<id> stopped <reason>`, `<id> update <new version>`, `<id> left`. For the shelf's line under an app. |
| `Apps/.store/status` | What the store's engine is doing, for the store's screens (store/store.h). |
| `Apps/.store/art/<id>/` | The icons and pictures the store has shown: `icon.png`, `1.png` to `5.png`. |
| `<Folder>/` | A card folder an app names (below). |

### Card folders

An app whose files are the player's own, a book reader's books, names one
folder in its manifest: `folder Books`. Install makes it at the top of the
card. File Transfer shows it as a place of its own after Music, Audiobooks and
Videos, over Wi-Fi and the USB cable (`xfer_set_folders`, src/xfer.h), sixteen
apps' folders at most. Remove App
leaves it, since what is in it is the player's. The app opens on it and says
where to put files when it is empty; nothing is asked at the first start. For
files kept somewhere else, the app has the system's folder picker
(`zy_pick_folder`): the player chooses a folder at the card's top in a list
the system draws, and the app has it at `/media/<its name>` from then on,
four at most, a fifth taking the oldest one's place. A pick needs no
permission, the choice being the player's own; it is never one of the
card's own folders by the table an app with the whole card is held to
(`src/cardown.h`: not `Roms`, whose ports the system runs, not a staged
`ZyperOS`, not `Emulators`, not a dot folder), never a folder inside
another, and never a link. Each line of the file is held to that again at
every start, since the file is the card's and anybody can write it.

A folder's name is plain words in Title Case: letters, digits and single
spaces, 32 at most. The system's own folders are never an app's, in any case
of their letters, since the card holds "books" and "Books" to be one folder:
Roms, Saves, Bios, Music, Audiobooks, Videos, Menu Music, Save States, Apps,
ZyperOS, Cheats, Collections, Screenshots, Emulators, Licenses, Borders,
Overlays, Developer, Windows's System Volume Information, the names Windows
keeps for devices (CON, NUL, COM1 and their like), and every dot folder. Two
apps may name the same folder.

## The catalog

A public repository, `ZyperOS-Apps`. A maker needs a public git repository and
a GitHub account.

It holds no app and no pack. An app is one small text file there,
`apps/<id>/app.txt`, that says where its source is and which commit to take;
the catalog fetches that commit, builds it, checks it and puts it in the
list. So what a player installs was built from source everybody can read, by
a machine that is neither the maker's nor mine, and anyone who builds the
same commit gets the same file, byte for byte.

| In the repository | |
|---|---|
| `apps/<id>/app.txt` | One entry an app. |
| `stops.txt`, `left.txt` | Builds that must not start, and apps that left. The Board writes them. |
| `sdk-image.txt`, `sdk/Dockerfile` | The container every app is built in, named by its digest, and the ZyperOS commit its SDK is from. |
| `tools/` | The checks, the list and its signing. Each runs on a maker's computer as it runs in a workflow, and `tools/selftest` runs the whole path on one computer with a key it makes for the run. |
| `rulesets/`, `.github/` | `main`'s rules, who owns which file, and the workflows. |

The packs, the icons and the pictures are files of the catalog's releases,
and the list names each by its size and SHA-256.

It is built, and nothing of it is live: no list is published, and two parts
wait on this repository. The container's compiler must be the one ZyperOS's
releases are built with. plastron writes it as one file
(`make -C plastron sdk-toolchain`), and no release carries that file yet:
until an image is built from one, `sdk-image.txt` holds a placeholder and
no app is built. And the start test needs a released QEMU image with the
parts that start an app, which none has: until then the report says the
start was skipped, and why, never that it passed.

### How a maker submits

1. Make the app with the SDK. Run it on the computer as each shape of
   handheld (`zyper run --as <handheld>`), then on a real handheld in
   Developer Mode (`zyper push`, over the cable).
2. Make `zyper check --strict` pass. It is most of what the catalog checks,
   and a warning there is a refusal here.
3. Publish the source under an open license, and tag the version.
4. Open a pull request that adds one small file, `apps/<id>/app.txt`, and
   nothing else: one app a pull request. The form asks which handheld it was
   tested on, what each permission is for, and how much of it a language
   model wrote.
5. Read the robot's report, fix what it finds in your own repository, tag
   again, and push the new tag and commit to the same pull request.

```
id        block-drop
source    https://git.example.org/kaori/block-drop
tag       v3.2.0
commit    3f1c9e0d2b7a4c58e6f1a9d0b2c3e4f5a6b7c8d9
subdir    .
tested    pixel2
```

| Line | |
|---|---|
| `id` | The id in the app's `zyper.manifest`, and the folder's name. |
| `source` | The repository: an `https://` address anyone can clone. |
| `tag` | The version's tag. |
| `commit` | The commit the tag points at, its full hash. The tag can move; the hash cannot, and an entry whose tag no longer points at it is refused. |
| `subdir` | The folder of the repository that holds `zyper.manifest`. `.` for its top. |
| `tested` | The handhelds it was run on, by their ids, with a space between them. |

Everything else (the name, the version, the build number, what it asks for,
the license) is read from the source's `zyper.manifest` at that commit. Two
more lines exist, and neither is the maker's to add: `board`, the number of
the app's item on the ZyperOS Board, which the Board writes; and `allow
process-start`, for an app that has to start another program, which a
maintainer decides.

An update is the same file with a new tag and commit, and a higher `build` in
the manifest: the handheld compares builds, never versions.

What the source has to bring:

- **Its pictures.** One to five in `shots/`, `1.png` up to `5.png`, each
  640 x 480 or 1024 x 768. These are the pictures the store shows: they go
  into the pack, and the list names each. `sdk/examples/hello-buttons` has
  two, and the script that takes them from the app itself.
- **Everything the build needs.** The build has no network: no download in a
  build step, no submodule.
- **Nothing of the machine.** The same commit must make the same pack
  twice. A date, a random number or a path of the computer compiled in makes
  two packs, and is refused. A source that brings a `build` folder is
  refused too: that folder is `zyper`'s own to make.

`zyper` is built ([sdk/docs/commands.md](../sdk/docs/commands.md)).
`zyper check` holds an app to the rows below that need no build farm: the
manifest by the handheld's own reader, the icon and the pictures, the
license against a list of open ones by their SPDX names (`sdk/licenses.txt`),
the size, the program, and the lint's paths as a search of the source
(`--strict` refuses what it finds). `zyper pack` builds the app for the
handhelds anew every time, never from a build folder it finds, and makes the
same bytes from the same files. A pack file is somebody's, so `zyper check`
holds one to its size and to its own list before it reads any file in it:
one over 100 MB, with a link, a device, a fifo, a socket or a setuid file in
it, or of more than 1 GB once laid out, is refused and not laid out. It
reads the icon rule as it is drawn, each cell of the grid one color, and
takes an icon of 1024 pixels a side and 256 KB at most, which is what
`zyapp extract` copies. `zyper push` copies the pack to
`Apps/<id>/app.zyper`, has the handheld's `/usr/lib/zyperos/zyapp extract`
copy its manifest and icon out beside it, writes everything it asks for to
`Apps/<id>/allowed`, one word a line, and marks it with an empty
`Apps/<id>/from-card`; it refuses a handheld whose system has no `zyapp`,
which is every release so far.

### What the robot checks, on every push

Each row is a tool of the catalog's, and each says what it does with
`--help` and runs on a maker's computer too.

| Check | | Tool |
|---|---|---|
| Entry | The file's lines. The `id` free, or this repository's already. The source an `https://` address of a public host. The commit a full hash. Nothing else in the pull request but that one file. | `tools/entry-check` |
| Source | The tag points at the commit, and that one commit is fetched: over https alone, with no credential and no hook. | `tools/build-app` |
| Build | From the commit, in the SDK's container, with no network, twice: both packs must be the same bytes, so anyone can build it and get the same hash. | `tools/build-app` |
| Manifest, icon, pictures, program | `zyper check --strict`, on the source and on the pack: every key, a known level, runtime and permissions, an open license with its file, the icon rule, pictures at their sizes, programs that are aarch64 with no setuid bit and look for their libraries inside the pack. A build higher than the one in the store. | `tools/build-app` |
| Lint | Only the SDK's folders. No network call without `internet`. No other program started. A manifest whose `source` is the repository it was built from. A pack of 100 MB at most. | `tools/lint-app` |
| Start | In the release's QEMU image, in the box: a first picture within 20 s, pause and resume answered, quit within 2 s, memory under its manifest's line (256 MB with none). | `tools/start-test` |
| Pictures of it | At 4:3, 16:9 and 1:1 (640 x 480, 1280 x 720 and 720 x 720), from the computer build. | `tools/shots` |

What the start measures. The app is put on the VM's card as `zyper push`
puts it and started as the launcher starts it, so the box is the handheld's
own. The first picture is the screen itself, as QEMU shows it: the app has
shown one once the screen is no longer what it was before the start. Pause
is a handler for the pause signal, the app alive 100 ms after one and then
stopped; resume is the app running again; quit is the app gone within 2 s
of being told; and memory is the most its processes held, added up. A place
that cannot run the VM writes that the start was skipped, and why.

The pictures at three shapes are for whoever reviews, to see that the app
draws on each. The store's pictures are the pack's own `shots/`.

A program's libraries against its level's list are not checked yet: `zyper
check` holds a program to looking inside its pack alone.

Its report is one comment on the pull request: the size, the level, what it
asks for with what is new marked, the pictures, the lint's findings, the
start, and a link to the source's changes since the version in the store. A
check that did not run is said as missing and a start that was not tried as
skipped: neither counts as passed. The same facts go to the Board as a file
(`report.json`), which it reads in place of the comment's words.

A pull request's jobs have no secret and no write token, and the app's code
is built and run only in a container with no network. That run is not what
gates a merge: GitHub runs a pull request's workflows from the pull
request's own copy, which it can change. The required status, `checks`, is
set from `main` after the run, by a workflow that checks out nothing of the
pull request, and only for one that changes one `app.txt` and nothing else.
A change to the catalog's own files needs its owner's review instead.

The signing key is never in a job that runs a pack's code.

### How a decision is made

A machine decides when it is sure, in the open, and a maintainer can undo it.
Automation may always stop or hold. It publishes only when every check
passes, and nothing is a yes by default.

| Step | Who decides | Where it shows |
|---|---|---|
| A new app, a new version | The robot's checks, then ZyperBot, which reads the report's facts and a summary of the source's changes. Its whole answer is clear or flag, with reasons from a fixed list. Out 48 hours after a clear. | The app's Board item, and To review, with a way to hold it |
| ZyperBot is not sure, or names a reason | A maintainer | To review, as one row, with the reasons |
| A first use of `internet` by an app, a process start | A maintainer, always, whatever ZyperBot answers | The same |
| Any version of an app that asks for `card` | A maintainer, always: never the robot, never ZyperBot, and no standing decision changes it | The same |
| What the Board finds by itself: a lint note, a source that moved, a maker with a stop in the past, a sender who is not the maker, an id the store had before | A maintainer | The same |
| A sender who is not the owner of the source (the account its address names on GitHub) | A maintainer, every time, until one approved a version of that app from that account and that source, and it was merged | The same |
| Two pull requests that end at the same commit | A maintainer: the first one's 48 hours stop until one sets it aside | The same, as one row that names both |
| A report of the checks that cannot be trusted | Nobody can approve it. A maintainer refuses it, or its maker pushes again | The same |
| The merge | Nobody: the Board merges what it approved, by squash, naming the commit that was reviewed. One GitHub does not take is a maintainer's row | The item's decisions |
| Signing | Nobody: it follows the merge | The item's decisions |
| A report of an app, by anyone | It stops the 48 hours at once. A maintainer stops the app, refuses the version, approves it, or sets the report aside | The app's Board item, and To review |
| A rule, such as what a permission allows | A maintainer, once | A standing decision, held by a Board item |

**The Board is the record.** Every approval, refusal, hold, stop and undo is
a row on the Board, with who or what made it and why, and the app's item
lists them. The catalog's repository follows it: the Board sets the pull
request's status `board/decision`, merges it, and writes the `stop` and
`left` lines and an entry's `board` line. A maintainer never has to open
GitHub.

**What the Board decides on.** A pull request that changes one
`apps/<id>/app.txt` and nothing else, as GitHub lists its files; whose last
commit has the commit status `checks`, green, set from the catalog's `main`
by GitHub Actions' own account, known by its number (never a check run: a
pull request can bring a job of that name); and whose report, from the run that status points to,
is of this app and of the commit of the source the entry names. The Board
asks GitHub for each of these itself, when the report comes in and again
right before it says yes. Anything else is no decision.

**A yes is one commit's.** The 48 hours, ZyperBot's answer and a
maintainer's approval belong to the commit that was reviewed. A new commit
on the pull request has no status, no clock and no review: it is decided
again from the start. Before the status goes green the Board reads the pull
request again, and sets it only when that commit is still its last and its
base is still `main`. The merge is of that commit too, as the Board held it
at the yes: a pull request that ends elsewhere by then, or an app someone
reported since, is not merged. A maintainer's yes, no or set-aside is for
the commit and the reports their page showed, and is refused for another.

**What a person left on an app stays on it.** A report, a maintainer's hold
and a refusal belong to the app, not to a commit or a pull request: pushing,
closing or opening a new pull request does not shed them. While one is open
every version of the app is a maintainer's. A maintainer answers them by
approving a version, or by setting them aside.

**Whose an id is.** An id is its maker's from the day a version is
published: the maker is the account whose pull request was merged and
published first. Before that it is only lent to the sender of the version
being decided, and an app that was never in the store gives it up when it is
taken back or refused: opening a pull request holds no name. A version that
is merged and not in the store yet holds the id until its publish, which
goes by what was merged.

ZyperBot reads what a maker wrote, so words in a submission can try to talk
it into a yes. Four things limit that: the robot's checks read no words; the
Board reads the report by its grammar and never a pull request's title or
text; ZyperBot's answer can only be clear or flag, and a clear never
approves a first `internet`, `card` or a process start; and the box holds
whatever gets through.

**An app's Board item** is made in its sender's name when its checks first
pass, in the Board's Apps area, so the 48 hours are in the open: anyone can
read what it is, its size, what it asks for and why, and report it. A new
version is a comment in the same item. Bugs and ideas for the app go there,
Report a Bug on the handheld can name the app, and the list carries the
item's number.

**Undo.** A maintainer can take back ZyperBot's clear while it waits, and a
refusal. An approval is merged at once, so it can be taken back only when
GitHub did not take the merge. What is taken back is held for a maintainer,
and never goes out by itself after that. After the merge, the way back is a
stop. The item says In the store only when the catalog's publish run ended
well.

### Leaving

- **The maker takes it out:** on the app's Board item, or with a pull
  request that deletes the entry, which the Board approves and merges when
  its maker sent it. The Board writes the id to `left.txt`. It is no longer
  offered, and copies on handhelds keep working and say No longer in the
  store.
- **Abandoned:** broken, and no answer from its maker on its Board item in 14
  days. A maintainer takes it out on the item. The same.
- **Unsafe:** a maintainer's Stop on the item, with a reason and the build:
  a `stop` line, signed at once with no 48 hours. A handheld that reads the
  new list refuses to start that build and older ones, says why, and offers
  the safe version or Remove. A handheld that is never on a network does not
  hear of it.

A leave and a stop can be undone on the item: the Board takes the line out
again, and the app is where it was.

## The list

One signed text file for each API level, `apps-<level>.txt`, at the catalog's
`releases/latest/download/`, in the form System Update's lists have
(docs/updates.md): text, one record a line, unknown keywords read past, the
signature over every byte up to and including the `end` line.

```
zyper-catalog 1
seq 1842
api 1
app block-drop 32 3.2.0
name Block Drop
by kaori
kind games
what Puzzle game
line Falling blocks, forty lines, one more try.
asks rumble When a line clears
asks lights They count your lines
runtime native
size 1887436 2201000
sha256 9f2c...e41a
url .../releases/download/c1842/block-drop-32.zyper
icon <sha256> <size> <url>
shot <sha256> <size> <url>
tested pixel2 brick r36s
license GPL-3.0-or-later
source https://git.example.org/kaori/block-drop
board 345
end-app
runtime godot-4 <sha256> <size> <url>
left dice-tray
stop moss-quest 9 It sent data it did not say it would.
end 14
sign <key id> <base64 Ed25519 signature>
```

- `seq` only grows. A handheld refuses a
  list older than the one it keeps, so an old list cannot hide a `stop`.
  Every list is published as a release of the catalog named `c<seq>`, and
  the latest release is the one handhelds read.
- The records are in the order of their ids. An app that needs a later level
  is not in a lower level's list.
- `size` is the pack's bytes, then its bytes on the card: the pack, and the
  files the handheld copies out beside it at install (the manifest, the
  icon, `about.txt` and `news.txt`).
- `url` is in the release that first had the pack,
  `.../releases/download/c<seq>/<id>-<build>.zyper`, and stays there: a
  later list carries the record as it was signed, address and all. So a
  list names files of older releases, and those releases have to stay.
- `icon` is the pack's own `icon.png`, and each `shot` one of the pack's own
  `shots/`, in their order: `<id>-<build>.icon.png` and
  `<id>-<build>.<n>.png` beside the pack. They are files of their own,
  fetched when a row or a page first shows them, each checked against its
  SHA-256.
- `tested` and `board` are the entry's, written again with every list:
  the handhelds its maker ran it on, and its item on the Board.
- `stop <id> <build> <reason>`: that build and every older one do not start.
  A stop is published at once, on the list handhelds have, with nothing else
  new in it.
- `left <id>`: no longer offered; installed copies keep working.
- `end` counts the `app` records.

`built.txt`, beside the lists in each release, is the catalog's own note of
what every offered app was built from: its id, build, commit, the pack's
SHA-256 and its level, a line an app. No handheld reads it. The catalog
makes the next list from the last one published and that file: an app
whose entry still names the commit it was published from is not built
again, and its record is carried.

Before a list is signed it is read back by this repository's own reader,
built from `tools/appcat-check.c` by the rule `make check-appcat` uses: the
catalog keeps no second copy of a list's rules. The same program says, for
a list, each app as offered or stopped, and whether a handheld that keeps
one list would keep another (`make check-appcat`).

A merge publishes in three jobs, each with only what its step needs. The
first builds what changed, which must be the bytes the pull request's
report showed, and makes the lists. The second signs: it gets the lists'
text and nothing else, no pack, no source, no picture. The third has a
token that writes and no key: it verifies the signed lists against the
public keys every image carries, and each file against the signed lists,
then makes the release.

### The key

A key of the store's own, Ed25519, never System Update's: its public half is
`res/apps/keys/<key id>.pem`, put in the image at `/etc/zyperos/catalog-keys/`
where the card cannot change it. The private half is in a protected
environment of the catalog's repository, read by the one job that signs, and
signs only what the Board approved. With it, someone could offer apps in the box and never a system.
It is rotated as update keys are: a new key is trusted from the first image
that carries it. An image with no key of the store's has no store: its
"has" line says `store` only when it has both the store's engine and a key.

The store's key is `9923659954e11063`
(`res/apps/keys/9923659954e11063.pem`): an image built from here on trusts
the lists it signs, and says `store` where it has the engine.

## On the handheld

The launcher links no crypto library, so everything here that needs a
signature or a checksum is done by a program beside it, as System Update's
is: `zystore` (`store/`, in the image at `/usr/lib/zyperos/zystore` beside
zyrun and zyapp, where no card can change it). The launcher starts it and
reads what it writes. `store/store.h` has its commands, every exit status
and the status file's lines.

| Command | What it does |
|---|---|
| `zystore refresh` | Steps 1 and 2: the list fetched, verified against the image's keys, kept. |
| `zystore state` | Writes `Apps/.store/state.txt` from the kept list and the apps on the card. |
| `zystore install ID --allow "WORDS" [--build N] [--folder NAME]` | Step 4. The words are what the player said yes to, of `rumble`, `lights`, `internet`, `card` and `folder`; `--build` and `--folder` say which record that yes was for. Where the list's record is another build, or names another card folder, the yes does not stand: status 6, nothing fetched. Each word is held by itself: an app that asks for `card` is not installed or updated without that word, whatever else was said yes to. |
| `zystore update ID --allow "WORDS" [--build N] [--folder NAME]` | Step 6, for one app, now, held to the record the same way. |
| `zystore auto` | Step 6 by itself: the list once a day at most, then each update that asks for nothing new. |
| `zystore remove ID` | Step 7. |
| `zystore art ID [ID ...]` | Their icons and pictures into `Apps/.store/art/<id>/`, each checked: every app's icon first, then the pictures of the first app, then the next one's. |
| `zystore gate ID` | Whether the app may start: status 0 for yes, which is the one status `launch.sh` starts an app on; 5 for a build the list stops, with the reason. |

This program is built, with its check (`make check-zystore`). It has run on
a computer only, with a stand-in for `zyapp extract`; nothing of it has run
on a handheld yet. Not built: shared runtimes (an app whose `runtime` is not
`native` is not installed).

**The store's screens are built** (`src/store_screen.c`, `src/store_page.c`;
DESIGN.md 11.103 to 11.105; `make check-store-ui`), and have run on a computer
only, with a stand-in for zystore. They start zystore and draw what it
leaves on the card, and wait for nothing in a frame:

- zystore is started detached, as System Update's program is, so a download
  goes on when its page is left and when a game starts. One copy runs at a
  time, so what the launcher asks for waits its turn: an install or an
  update first, and a look for pictures or `auto` that is running is told to
  stop for it (SIGTERM, which keeps what came). The launcher follows the
  copy it started by its pid and reads its last word from the status file.
- The launcher reads the kept list for what it shows, and checks no
  signature: it links no crypto library. Every install, update and start
  goes through zystore, which checks that file again before it believes a
  line of it.
- **Filter (step 3)** is the launcher's: Games, Apps and Tools list the
  records of their kind whose level is at or under the handheld's, whose
  every `needs` word the handheld has (`stick`: a stick of either side, from
  its profile, never its name), and whose build the catalog did not stop.
- **Pictures**: one `zystore art` for the app under the cursor and the four
  either side of it, the cursor's first, each app once while the list is
  the same. It gets all their icons first and then the pictures, the
  cursor's app before the others, up to four files at a time over
  connections it keeps. Each file is held to its size and SHA-256 by itself
  and gets its name when it passes, and the status file's count goes up, so
  the launcher shows it then and does not wait for the look's end. A look
  that has nothing of the app the cursor is on now is told to stop, and one
  for that app starts. They are read and decoded on a thread, each held to a
  picture's size from its own header before it is decoded, as an icon is.
- **A yes is for the rows that were on the screen, of the record they were
  made from, and nothing wider.** Install App and Update App are one rule
  (`stm_question_of`, `yes_ask`): the question is made from the app's
  record in the kept list as the card has it now, and what a yes grants is
  the bits of the rows it showed, that record's build, and its card
  folder's name. zystore is given all three (`--allow`, `--build`,
  `--folder`) and holds the signed list to them again, so the launcher is
  not the only guard. The kept list's file is looked at before the question
  and again after the yes: where it changed, the list is read again and the
  question is put again from the new record before anything is asked of
  zystore.
- **The whole card is asked in plain words.** An app that asks for `card`
  has a row of its own, The whole card, with the maker's reason, on its
  page and in both questions, and under the rows the system's own sentence:
  "It can see, change and delete your games, saves and other files.
  ZyperOS's own folders stay hidden." Its page's Asks for counts it. Where
  the app names a card `folder` too, the question has one row for both, The
  whole card's, since the folder is inside the card, and a yes grants both
  words (zystore is told `card folder`): the app's own folder at
  `/media/<Folder>` is the `folder` word's to give, and zystore would ask
  again for a word it was not told. An update that adds a folder to an app
  that has the card already asks for the folder alone.
- **Rows that do not fit a question stand in a window** (DESIGN.md 11.105):
  none is cut, Up and Down move it, and Install or Update answers only once
  its end was shown. Until then that answer reads Next, and A on it shows
  the next row.
- **Install (step 4)**: an app that asks for nothing is installed with
  `--allow ""` and no question.
- **Update (step 6)** on a page: `zystore update ID --allow "" --build N`
  first. Where it ends with status 6, the Update App question is made from
  the list's record and the status file's `more`: every word of `more` must
  be a row of that record, and its `build` the record's. Where they are not
  (the status names a thing the record has no row for, another build, or
  nothing at all), no question is put: the list is read again and zystore
  asked again, twice at most, and then nothing is granted.
- **A download with no network** (status 8) is kept to go on: as the network
  comes, then after 2, 4, 8 ... up to 32 minutes, never over a phone's
  mobile data. What waits is kept in the handheld's settings
  (`store.waits`: the command, the id, and the consent it was started with,
  its words, its build and its card folder), so it goes on after a game.
  Before it goes on, by itself or at A, that consent is held to the list's
  record again, read from the card: a record of another build or another
  card folder drops it, and the question comes again.
- **`zystore auto`** is started from the launcher's 2 s clock (the one
  System Update's look runs on), never from a game's: each time the network
  comes unless one was started in the last 5 minutes, once a day, and after
  the store was left with an update waiting. The last start is kept in the
  handheld's settings (`store.auto_at`); one that ended with no network does
  not count, and the time before it is put back.
- **A list that no network could bring is asked for once more**, by itself,
  when the network comes: when the launcher sees the network gone and then
  back, or when the handheld gets a new lease (its name servers are written
  again, `/etc/resolv.conf`). An address comes a moment before the name
  servers do, so with no name server there it does not ask. Nothing asks
  again by the clock. It is the store's `refresh` while the store is open,
  and `zystore auto` elsewhere.
- **`zystore state`** is asked for when the Apps shelf is built and
  `state.txt` is older than the kept list, once for each list. The shelf is
  read again whenever zystore ends something that changes an app or what
  the store says of one.
- An app's page has the list's `line` before the app is installed, and the
  pack's `about.txt` and `news.txt` once it is: the list carries no longer
  text and no news of a version that waits.

1. **Fetch.** The store downloads its level's list over the system's TLS, on
   a network slot of its own, and keeps the last good copy, so the list opens
   with no network. The launcher asks for it each time the store opens.
2. **Verify.** The signature against the image's keys; `seq`.
3. **Filter.** Its level at or under the handheld's, its `needs` met.
4. **Install.** The question lists what it asks for, once, the whole card
   with what it means; an app that asks for nothing has no question.
   Download into `Apps/.partial`; size and
   SHA-256 against the list; the manifest inside against the list's id, build,
   API level, runtime, card folder and permissions with their reasons; one
   rename into `Apps/<id>/`. A runtime comes once, the same way. Not under
   200 MB of free room, as Downloads. An install is refused when the record
   asks for something the player's words do not cover. A step that fails
   leaves nothing of the download in `Apps/<id>`.
5. **Start.** The launcher steps aside as for a port; `zyapp` mounts the pack
   and `zyrun` builds the box (Start, pause, quit, above); MENU opens the
   in-game menu over it (Continue, Quit, All Controls from its `control`
   lines).
6. **Update.** By itself on Wi-Fi: as the network comes, once a day, and
   after the store was left with one waiting; never for an app that is
   running, never during a game. An update that asks for more
   waits, and asks before it installs; No keeps the old version. The new
   pack takes the old one's place by one rename after it is checked; the
   app's data, its allowed words and its card folder stay, and an update
   that fails leaves the older build as it was.
7. **Remove.** Remove App's question; its folder and saves go, its card
   folder stays.

**The Apps shelf is built** (`src/apps_screen.c`, `src/appshelf.c`,
`src/appstate.c`, `src/appicon.c`; DESIGN.md 11.102; `make check-apps-shelf`),
where the image's "has" line says `apps`. It has run on a computer only: no
handheld has drawn it yet. What it does today:

- It lists the folders of `Apps/` that are apps: a name that is an id, a
  folder of its own (never a link), a plain `app.zyper` in it. The dot
  folders are never apps. An app's name, what it is and its icon are the
  `zyper.manifest` and `icon.png` beside its pack; where they are missing or
  older than the pack, the launcher runs `zyapp extract` for them, off the
  frame, and shows the app by its id meanwhile. A manifest that does not
  read, or that is another app's, shows as Broken: it does not start, and it
  can be removed. An icon is held to an icon's size from its own header
  before it is decoded, and is a PNG or nothing.
- The line under an app's name is its `what`, From the card for a pack with a
  `from-card` file, or what `Apps/.store/state.txt` says of it: Update,
  Stopped, No longer in the store. A stopped app's icon is grey and A on it
  says why, with the list's own reason. That file is only what the shelf
  shows; when it is there and cannot be read the shelf shows no states and
  the log says so.
- A starts an app (step 5). X on an app of the store's is its page in the
  store, where the system has one; on any other app it is its details: its
  version, its size on the
  card, who made it, what it asks for with the maker's reasons, its license,
  and Remove App (step 7, without `zystore remove`: the launcher takes
  `Apps/<id>` away itself, from the Apps folder's own handle, so nothing
  outside it can go). MENU > Storage has Apps as a row, and Remove App from
  its page.
- Get Apps, the store's entry, is drawn only where the "has" line says
  `store`: an image with the store's engine and the store's key. A on it
  opens the store.

**What stops a stopped app** is `zystore gate`, which `launch.sh` asks before
every start. It answers from the kept list, when its signature still
passes, and from the build the pack itself says it is. It never reads
`state.txt` or the manifest beside the pack, which are on the card and
anybody's to change. Where a stop line names the app and its pack does not
say which build it is (no manifest in it that reads, another app's pack), it
does not start either. An app with no stop line starts with no look at its
pack. `launch.sh` starts an app only when the gate itself said yes: any
other end of it, a crash among them, starts nothing. A card whose kept
list is gone or no longer verifies starts its apps, as a handheld that was
never on a network does: the stop is heard again at the next refresh.

Packs from the card are for Developer Mode only: `zyper push` puts one in
`Apps/<id>/`, marked as from the card. It runs in the same box, the shelf
says From the card under its name, and its page in the store's Installed
tab says Not checked by ZyperOS. Nobody is asked for it: `zyper push`
writes every word its manifest asks for to `Apps/<id>/allowed`, `card` as
any other, since whoever pushed it wrote that manifest. Its details and its
page list what it asks for, The whole card among them.

## Apps and PortMaster

| | PortMaster (as it is) | Apps |
|---|---|---|
| Whose | The PortMaster team's catalog and app | ZyperOS's own catalog, in the launcher |
| What | PC games and engines ported to many handhelds | Apps and games made for ZyperOS with the SDK, open source |
| Gets in by | A pull request with the built port | A pull request with a pointer to the source; the catalog builds it |
| Runs as | root, the whole card | In the box, its own folder |
| Checked by | HTTPS and MD5 | A signed list and SHA-256 |
| Shelf | Ports | Apps |
