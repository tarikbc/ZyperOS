# What each handheld has

<!-- tools/feature-matrix.py writes this file (make feature-matrix): edit the sources it names, never here -->

Every handheld in `config/handhelds`, one column each, and what it has, made by `tools/feature-matrix.py` from the files that say it: the handheld's profile (`src/device/<id>_profile.c`), its image's build (`src/device/<image>_build.c`) and Buildroot config (its flavor's defconfig and fragments), `config/devices`, the installers' data, its page and the site. `config/handheld-facts` holds what a real unit said of itself in a log pack, each with where that log is. `config/feature-gaps` says by hand what none of them does: why a cell is no Yes, in plain words, whether that is the hardware or work not done yet, and what waits for a try on a real one. `make check-feature-matrix` fails while this file is not what those files say, while a cell that is no Yes has no reason, while a profile field, a build helper or a plastron package has no row, and while a handheld's profile says it has what its image lacks the part for. A new handheld gets its column by itself; a new feature adds its row in `tools/feature-matrix.py` ([what a new handheld needs](porting.md#what-a-new-handheld-needs)).

- **Yes**, or how it has it: it is there.
- **Partly**, or how much: it has some of it.
- **Not tried yet**: it is built, and waits for somebody to try or measure it on a real one.
- **Not known yet**: a fact of the hardware that only a real unit can say, and no log pack of one was read for it yet. The handheld runs ZyperOS all the same.
- **Not built yet**: the handheld could have it, and ZyperOS does not do it there yet.
- **No (hardware)**: the handheld lacks the part it needs.
- **No (by choice)**: it is left out on purpose, on every handheld.
- **In work**, under "Coming in 1.1.3": it is being made and is not in main yet (`config/feature-coming`). **Tried** there: somebody tried it on that handheld, and its record says so.

The goal is every feature on every handheld, so only the hardware closes a cell: every Not built yet and Not tried yet is open work, and help with one is welcome. Each says why, and what it waits for, under the tables.

**In work**, with no column yet: nobody is known to have seen a picture on them, so nothing here can say that a feature works there. The column comes with the report of an owner who saw one, named in `config/feature-gaps`.

- **R46H**: 1.1.2 starts on it and its screen stays dark. ([Board #229](https://zyperos.com/board/229)) ([pull request #1177](https://github.com/tarikbc/ZyperOS/pull/1177)) ([pull request #1215](https://github.com/tarikbc/ZyperOS/pull/1215))
- **R36Max**: its card can be written, and nobody has started one on a real unit yet. ([Board #230](https://zyperos.com/board/230)) ([pull request #1359](https://github.com/tarikbc/ZyperOS/pull/1359))

A handheld another's image carries (the R36S Plus on the R36S's, the R36H on the R36S's, the Powkiddy RGB20S on the R36S's, the TrimUI Brick Pro on the Brick's, the R36H Pro Max on the R36S's, the R36 Ultra X on the R36S's, the R36 Ultra on the R36S's, the R36 Pro on the R36S's, the RX6H on the R36S's, the K36 on the R36S's, the R36XX on the R36S's) has a column of its own: its profile is its own, its image's build and config the other's.

The R36S's column holds for its clone boards too, which wear its profile: R36S-V12 Variant 1 · Panel 3 A, R36S-V12 Variant 1 · Panel 8 A, R36S-V12 Type 2 · Panel 1 A, R36S-V12 Variant 2 · Panel 1, R36S-V12 Variant 2 · Panel 1 A, R36S-V12 Variant 3 · Panel 3, R36S-V12 Variant 3 · Panel A, G80C-MB or G80CA-MB · Panel 8, G80C-MB or G80CA-MB · Panel 9, R36S-V12 EE clone · Panel 1, R36S EE clone · Panel 4, Y3506_V05_20251215 · 2551 (Panel 3), Y3506_V05_20251215 · 2601 (Panel 5), Y3506 · Panel 1, Y3506 · Panel 2, Y3506 · Panel 4, Y3506_V04_20250529 · 2548 (Panel 2), Y3506_V06_20260120 (Panel 2). In one row it may not: Video in apps was measured on the R36S's own board, and a clone board with a slower memory measures itself as an app first asks.

## Connections

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Wi-Fi | USB adapter | Built in | Built in | USB adapter | Built in | USB adapter | Built in | Built in | USB adapter | USB adapter | Built in | Built in | Built in | Built in | USB adapter | USB adapter | USB adapter | Built in |
| Hotspot (Wi-Fi File Transfer with no network) | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Bluetooth | No (hardware) | Yes | Yes | No (hardware) | Not built yet | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |
| Bluetooth from a USB adapter | Not tried yet | No (hardware) | No (hardware) | Not tried yet | Not built yet | Yes | No (hardware) | Not built yet | Not tried yet | Not tried yet | No (hardware) | Not built yet | Not built yet | Not built yet | Yes | Yes | Yes | Not built yet |
| NES in a friend's browser | Yes | Yes | Yes | Yes | Not tried yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Super Nintendo in a friend's browser | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Nintendo 64 video in a friend's browser | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Two handhelds in one game | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Link Cable over Wi-Fi | Yes | Yes | Yes | Yes | Not tried yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Link Cable over one USB-C cable | Yes | Not tried yet | Not built yet | Yes | Not built yet | Not tried yet | Not built yet | Not tried yet | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Sync | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Private Network with Meshnet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Share Games | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Private Network with Tailscale | Yes | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Album backup to Immich | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Album on Wi-Fi File Transfer's page | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Share Screen | Yes | Yes | Yes | Yes | Not tried yet | Yes | Not tried yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Lossless Share Screen | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Share Screen on a TV | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| USB Wi-Fi adapter turned off with the handheld | Yes | No (hardware) | No (hardware) | Yes | No (hardware) | Yes | No (hardware) | No (hardware) | Not tried yet | Not tried yet | No (hardware) | No (hardware) | No (hardware) | No (hardware) | Yes | Yes | Yes | No (hardware) |
| Flash Drive | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| A phone's internet over USB | Yes | Yes | Not built yet | Yes | Not built yet | Not tried yet | Not built yet | Not tried yet | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| An iPhone's internet over USB | Not tried yet | Not tried yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| USB pads and keyboards | Not tried yet | Not tried yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Sound on a USB-C DAC | Yes | Not built yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not tried yet | Not tried yet | Not built yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet |
| File Transfer over the cable | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| SSH over the cable | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |

## Controls

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Home | MENU+START | MENU+START | MENU+START | MENU+START | MENU+START | MENU+START | HOME key | MENU+START | MENU+START | MENU+START | HOME key | MENU+START | MENU+START | MENU+START | MENU+START | MENU+START | MENU+START | MENU+START |
| Brightness | MENU+VOL | F1/F2 | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | F1/F2 | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL | MENU+VOL |
| Battery on the lights (L2+R2) | Yes | Yes | Yes | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |
| Stick calibration | No (hardware) | No (hardware) | Yes | Yes | No (hardware) | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Rumble | Yes | Yes | Yes | With a motor you add | Not tried yet | Yes | Yes | With a motor you add | No (hardware) | Yes | Yes | Not tried yet | Not built yet | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |
| Quick Settings (SELECT) | Bluetooth by its page | Wi-Fi and Bluetooth by their page | Wi-Fi and Bluetooth by their page | Wi-Fi and Bluetooth by their page | Wi-Fi by its page | Wi-Fi and Bluetooth by their page | Wi-Fi and Bluetooth by their page | Wi-Fi by its page | Wi-Fi and Bluetooth by their page | Wi-Fi and Bluetooth by their page | Wi-Fi and Bluetooth by their page | Wi-Fi by its page | Wi-Fi by its page | Wi-Fi by its page | Wi-Fi and Bluetooth by their page | Wi-Fi and Bluetooth by their page | Wi-Fi and Bluetooth by their page | Wi-Fi by its page |
| MENU on a handheld with no MENU key | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| FN Switch | No (hardware) | Mute | Nothing | No (hardware) | No (hardware) | No (hardware) | Mute | No (hardware) | No (hardware) | No (hardware) | Mute | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |

## Display

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Screen | 640x480 | 1024x768 | 1280x720 | 640x480, 720x720 or 1024x768 | 640x480 | 640x480 | 1280x720 | 720x720 | 640x480 | 640x480 | 1024x768 | 1024x768 | 1024x768 | 720x720 | 640x480 | 640x480 | 640x480 | 640x480 |
| Screen Colors and Night Mode | Yes | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| GPU shaders | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| GPU consoles (N64, Dreamcast, PSP, Saturn) | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| PSP on Vulkan | Yes | Not built yet | Not built yet | Yes | Not built yet | Not tried yet | Not built yet | Not tried yet | Yes | Yes | Not built yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Album | Yes | Yes | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Album: Select Several, Sort By and slideshow music | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Recording the whole screen | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Clock screensaver | Yes | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Picture on a TV | No (hardware) | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | Not built yet | No (hardware) | No (hardware) | No (hardware) | Not built yet | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |
| Russian language | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |

## Sound

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Music player | Yes | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Yes | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Shows and films in MP4 | Yes | Yes | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| One video player in MP4 and Album | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Immich videos in the video player | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Fast Forward Sound | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Rewind and Slow Motion | Yes | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Clips from a rewind | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Game Volume | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Speakers | Mono | Stereo | Stereo | Mono | Mono | Mono | Stereo | Mono | Mono | Mono | Stereo | Mono | Mono | Mono | Mono | Mono | Mono | Mono |
| Headphones noticed when they go in | Yes | Yes | Yes | No (hardware) | Yes | Yes | Not tried yet | Not built yet | Not built yet | Not built yet | Yes | No (hardware) | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet |
| Volume boost | 6 cells | 6 cells | 6 cells | 4 of 6 cells | 6 cells | 6 cells | 6 cells | 4 of 6 cells | 4 of 6 cells | 4 of 6 cells | 6 cells | 4 of 6 cells | 4 of 6 cells | 4 of 6 cells | 4 of 6 cells | 4 of 6 cells | 4 of 6 cells | 4 of 6 cells |
| Improved Speaker | Not built yet | Not built yet | Yes | Not built yet | Yes | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet |
| Equalizer over ports | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |

## Power and lights

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Charge Limit | Yes | Yes | Not tried yet | No (hardware) | Not built yet | No (hardware) | Not built yet | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |
| A full battery turns it off | No (by choice) | No (by choice) | No (by choice) | Not tried yet | No (by choice) | Not tried yet | No (by choice) | Not tried yet | Not tried yet | Not tried yet | No (by choice) | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Saves before the battery cuts out | 3.45 V | 3.40 V | 3.40 V | Not tried yet | Not tried yet | Not tried yet | 3.40 V | Not tried yet | Not tried yet | Not tried yet | 3.40 V | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| LED Lights | All 6 parts | All 6 parts | All 6 parts | 4 of 6 parts | No (hardware) | No (hardware) | All 6 parts | 4 of 6 parts | Not tried yet (4 of 6 parts) | 4 of 6 parts | All 6 parts | Not tried yet (4 of 6 parts) | Not tried yet (4 of 6 parts) | 4 of 6 parts | Not tried yet (4 of 6 parts) | Not tried yet (4 of 6 parts) | Not tried yet (4 of 6 parts) | Not tried yet (4 of 6 parts) |
| LED Lights' Color | No (hardware) | No zones | Yes, 3 zones | One light, two colors | No (hardware) | No (hardware) | Yes, 3 zones | One light, two colors | Not tried yet (One light, two colors) | One light, two colors | Yes, 4 zones | Not tried yet (One light, two colors) | Not tried yet (One light, two colors) | One light, two colors | Not tried yet (One light, two colors) | Not tried yet (One light, two colors) | Not tried yet (One light, two colors) | Not tried yet (One light, two colors) |
| Hardware watchdog | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| A kernel that starts sooner | Yes | Yes | Yes | Yes | Yes | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| The last home first at a start | Yes | Not built yet | Not built yet | Yes | Not built yet | Not built yet | Not built yet | Not tried yet | Not tried yet | Not tried yet | Not built yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| A loader that starts sooner | Not built yet | Not built yet | Not built yet | With DDR3 memory | Not built yet | Not built yet | Not built yet | With DDR3 memory | With DDR3 memory | With DDR3 memory | Not built yet | With DDR3 memory | With DDR3 memory | With DDR3 memory | With DDR3 memory | With DDR3 memory | With DDR3 memory | With DDR3 memory |
| How long POWER is held to turn it on | 0.1 to 0.5 s | Not tried yet (0.1 to 2.0 s) | Not tried yet (0.1 to 2.0 s) | 0.1 to 0.5 s | Not tried yet (0.1 to 2.0 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 2.0 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 2.0 s) | 0.1 to 0.5 s | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) | Not tried yet (0.1 to 0.5 s) |
| Safe power off from a freeze | Not built yet | Not tried yet (Held 6 s) | Not tried yet (Held 6 s) | Not built yet | Not built yet | Not built yet | Not tried yet (Held 6 s) | Not built yet | Not built yet | Not built yet | Not tried yet (Held 6 s) | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet | Not built yet |
| Temperature | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Slow Down At | 85 C | Not tried yet (63 C) | Not tried yet (80 C) | 90 C | Not built yet | 85 C | Not tried yet (70 C) | 85 C | 85 C | 85 C | Not tried yet (63 C) | 85 C | 85 C | 85 C | 85 C | 85 C | 85 C | 85 C |
| Sleep | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) | No (by choice) |
| Zyper's bubble after a restart opens Report a Bug | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Closing the lid | No (hardware) | No (hardware) | No (hardware) | No (hardware) | Not tried yet | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |

## Storage

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| A card without its closed files says what to do | No (hardware) | Yes | Yes | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | Yes | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |
| Second card slot | No (hardware) | No (hardware) | No (hardware) | TF2 | TF2 | TF2 | No (hardware) | TF2 | TF2 | Not tried yet (TF2) | No (hardware) | Not tried yet (TF2) | No (hardware) | No (hardware) | TF2 | No (hardware) | TF2 | TF2 |

## Games and ports

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Search page and All Games | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Free games on a new card | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Beehive packs | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| MSX2 cartridges start with no BIOS brought | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| PortMaster ports | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Rumble in ports | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | No (hardware) | Not tried yet | Not tried yet | Not tried yet | Not built yet | No (hardware) | No (hardware) | No (hardware) | No (hardware) | No (hardware) |
| 32-bit ports | Yes | Not tried yet | Not tried yet | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Desktop OpenGL for ports | Yes | Not built yet | Not built yet | Yes | Not tried yet | Yes | Not built yet | Yes | Yes | Yes | Not built yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Vulkan for ports | Not tried yet | Not built yet | Not built yet | Not tried yet | Not built yet | Not tried yet | Not tried yet (Games made with FNA) | Not tried yet | Not tried yet | Not tried yet | Not built yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| App store | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Files, with its text editor | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Book reader | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Music beside apps | Yes | Not tried yet | Not tried yet | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Not tried yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Video in apps | Not tried yet | Not tried yet | Not tried yet | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Save states for Java games | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Save states in ports | 1 port | Not built yet | Not built yet | Not tried yet (1 port) | Not built yet | Not tried yet (1 port) | Not built yet | Not tried yet (1 port) | Not tried yet (1 port) | Not tried yet (1 port) | Not built yet | Not tried yet (1 port) | Not tried yet (1 port) | Not tried yet (1 port) | Not tried yet (1 port) | Not tried yet (1 port) | Not tried yet (1 port) | Not tried yet (1 port) |
| PICO-8 Shader and Border | Yes | Yes | Yes | Yes | Not built yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| A screenshot as a game's cover | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| Screen recording | Yes | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not built yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet | Not tried yet |
| System Update | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Board Tests | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |

## Developer Tools

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| GPIO page | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| The USB port's 5 V | `otg_switch` | `axp2202-drivevbus` | `axp2202-drivevbus` | `vcc_host` | `usb0-vbus` | `otg_switch` | Not built yet | `vcc_host` | `vcc_host` | `vbus_otg` | `axp2202-drivevbus` | `vcc_host` | `vcc_host` | `vcc_host` | `vcc_host` | `vcc_host` | `vcc_host` | `vcc_host` |

## Hardware and drivers

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Chip | Rockchip RK3326 | Allwinner A133 | Allwinner A133 | Rockchip RK3326 | Allwinner H700 | Rockchip RK3326 | Allwinner A523 | Rockchip RK3326 | Rockchip RK3326 | Rockchip RK3326 | Allwinner A133 | Rockchip RK3326 | Rockchip RK3326 | Rockchip RK3326 | Rockchip RK3326 | Rockchip RK3326 | Rockchip RK3326 | Rockchip RK3326 |
| Memory | 1 GB | 1 GB | 1 GB | 1 GB | 1 GB | 1 GB | 1 GB | 1 GB | 1 GB | 1 GB | 1 GB | Not known yet | Not known yet | Not known yet | Not known yet | Not known yet | Not known yet | Not known yet |
| Kernel | Linux 7.1.2 | Linux 4.9, the maker's | Linux 4.9, the maker's | Linux 7.1.2 | Linux 7.2 | Linux 7.1.2 | Linux 5.15, the maker's | Linux 7.1.2 | Linux 7.1.2 | Linux 7.1.2 | Linux 4.9, the maker's | Linux 7.1.2 | Linux 7.1.2 | Linux 7.1.2 | Linux 7.1.2 | Linux 7.1.2 | Linux 7.1.2 | Linux 7.1.2 |
| GPU | Mali-G31 MC1 | PowerVR Rogue GE8300 | PowerVR Rogue GE8300 | Mali-G31 MC1 | Mali-G31 MC1 | Mali-G31 MC1 | Mali-G57 | Mali-G31 MC1 | Mali-G31 MC1 | Mali-G31 MC1 | PowerVR Rogue GE8300 | Mali-G31 MC1 | Mali-G31 MC1 | Mali-G31 MC1 | Mali-G31 MC1 | Mali-G31 MC1 | Mali-G31 MC1 | Mali-G31 MC1 |
| GPU driver | Mesa Panfrost 26.2.6, open | PowerVR 1.19, the maker's | PowerVR 1.19, the maker's | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | Mali r32p0, the maker's | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | PowerVR 1.19, the maker's | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open | Mesa Panfrost 26.2.6, open |
| OpenGL ES | 3.1 | 3.2 | 3.2 | 3.1 | Not known yet | 3.1 | 3.2 | 3.1 | 3.1 | 3.1 | 3.2 | 3.1 | 3.1 | 3.1 | 3.1 | 3.1 | 3.1 | 3.1 |
| Desktop OpenGL in the driver | Yes | Not built yet | Not built yet | Yes | Yes | Yes | Not built yet | Yes | Yes | Yes | Not built yet | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Vulkan | PanVK, Mesa's | Not built yet | Not built yet | PanVK, Mesa's | Not built yet | PanVK, Mesa's | Not tried yet (Mali, the maker's) | PanVK, Mesa's | PanVK, Mesa's | PanVK, Mesa's | Not built yet | PanVK, Mesa's | PanVK, Mesa's | PanVK, Mesa's | PanVK, Mesa's | PanVK, Mesa's | PanVK, Mesa's | PanVK, Mesa's |

## Material

| Feature | Pixel 2 | Brick | Smart Pro | R36S | RG35XX SP | G350 | Smart Pro S | R36S Plus | R36H | RGB20S | Brick Pro | R36H Pro Max | R36 Ultra X | R36 Ultra | R36 Pro | RX6H | K36 | R36XX |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Its 3D model | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its 3D drawing (menu and tutorial) | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its poster and thumb | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its picture in the Music player | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its page on the site | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes, In testing | Yes, In testing | Yes | Yes | Yes | Yes | Yes |
| Its share picture | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its README pictures | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Its blog or launch article | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| In the user guide | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| ZyperOS Installer | Yes | Yes | Yes | Yes | Yes | Yes | Yes | On the R36S's card | On the R36S's card | Yes | Yes | On the R36S's card | On the R36S's card | On the R36S's card | On the R36S's card | On the R36S's card | On the R36S's card | On the R36S's card |
| Its developer page | Not yet | Not yet | Yes | Yes | Yes | Yes | Yes | On the R36S's | On the R36S's | On the R36S's | Yes | On the R36S's | On the R36S's | On the R36S's | On the R36S's | On the R36S's | On the R36S's | On the R36S's |
| In a release | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Not yet | Not yet | Yes | Not yet | Not yet | Yes | Yes |

## Why not

The reason for each cell that is no Yes, for people who test; what the tool read for it is folded under it.

### Wi-Fi

- **GKD Pixel 2, BatleXP G350, R36H, Powkiddy RGB20S** (USB adapter): it has no Wi-Fi inside, so it takes a USB adapter.
- **R36S, R36 Pro, RX6H, K36** (USB adapter): most have no Wi-Fi inside and take a USB adapter, and a few have one soldered on.

<details><summary>How the table knows</summary>

Yes where the profile's `wifi` is `DEV_WIFI_BUILTIN`, Partly (a USB adapter) where it is `DEV_WIFI_ADAPTER`, No where it is `DEV_WIFI_NONE`.

- GKD Pixel 2: no radio of its own: Wi-Fi comes from a USB adapter in its port (its profile's `wifi` is `DEV_WIFI_ADAPTER`)
- R36S, R36 Pro, RX6H, K36: on the R36XX, the R36S's card with a chip of its own, two owners have joined a network with it; A USB adapter on the OTG port, as the Pixel 2 takes one (docs/devices/r36s.md, "Wi-Fi"). Most boards have no radio of their own; some, the R36S-V22 for one, have an RTL8723BU soldered on the OTG port's own USB lines, which the system sees as an adapter in that port (rtl8xxxu, rtlwifi/rtl8723bu_nic.bin), so the answer is the same for both (`src/device/r36s_profile.c`, `.wifi`)
- BatleXP G350: No built-in radio; takes a USB Wi-Fi adapter on the top USB-C port (as on the Pixel 2 and R36S) (`src/device/g350_profile.c`, `.wifi`)
- R36H: A USB adapter on the OTG port, as the Pixel 2 takes one (docs/devices/r36s.md, "Wi-Fi"). Most boards have no radio of their own; some, the R36S-V22 for one, have an RTL8723BU soldered on the OTG port's own USB lines, which the system sees as an adapter in that port (rtl8xxxu, rtlwifi/rtl8723bu_nic.bin), so the answer is the same for both (`src/device/r36s_profile.c`, `.wifi`)
- Powkiddy RGB20S: A USB adapter on the OTG port, as the R36S takes one: no tree for it names a radio, and its listings say an external Wi-Fi module. Tried on a unit with an RTL8821CU, as a hotspot and joining a network (`src/device/rgb20s_profile.c`, `.wifi`)

</details>

### Hotspot (Wi-Fi File Transfer with no network)

- **R36H Pro Max** (Not tried yet): its own chip joined a network on the one unit tried; its hotspot has not been seen there.
- **R36 Ultra X** (Not tried yet): its Wi-Fi joins a network, and nobody has used its own network yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra, R36XX** (Not tried yet): the built-in Wi-Fi chip needs a hotspot test.
- **R36 Pro, RX6H, K36** (Not tried yet): a USB Wi-Fi adapter needs a hotspot test on this handheld.

<details><summary>How the table knows</summary>

Yes where it has Wi-Fi and its image carries hostapd (the "has" line's `hostapd`, `plat_system_has`).

</details>

### Bluetooth

- **GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): it has no Bluetooth radio.
- **Anbernic RG35XX SP** (Not built yet): its Wi-Fi chip has Bluetooth too, and ZyperOS does not run that half yet. ([Board #126](https://zyperos.com/board/126))

<details><summary>How the table knows</summary>

Yes where the profile's `bluetooth` is true.

- GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its profile leaves `bluetooth` off (no Bluetooth)
- Anbernic RG35XX SP: the chip is an RTL8821CS; its image has no driver or tools for the radio; The RTL8821CS is on the board (plastron's kernel and firmware); no Bluetooth radio is built (`src/device/rg35xxsp_profile.c`, `.bluetooth`)

</details>

### Bluetooth from a USB adapter

- **GKD Pixel 2** (Not tried yet): it is built in, and nobody has played sound from a Pixel 2 through an adapter yet. ([Board #126](https://zyperos.com/board/126)) ([pull request #1459](https://github.com/tarikbc/ZyperOS/pull/1459))
- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (No (hardware)): it has Bluetooth of its own.
- **R36S** (Not tried yet): it is built in, and nobody has played sound from an R36S through an adapter yet. ([Board #126](https://zyperos.com/board/126)) ([pull request #1459](https://github.com/tarikbc/ZyperOS/pull/1459))
- **Anbernic RG35XX SP, R36S Plus, R36H Pro Max, R36 Ultra X, R36 Ultra, R36XX** (Not built yet): nothing has been made for an adapter on it yet. ([Board #126](https://zyperos.com/board/126))
- **R36H** (Not tried yet): it is built in, and nobody has played sound from an R36H through an adapter yet. ([Board #126](https://zyperos.com/board/126)) ([pull request #1459](https://github.com/tarikbc/ZyperOS/pull/1459))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has played sound from an RGB20S through an adapter yet. ([Board #126](https://zyperos.com/board/126)) ([pull request #1459](https://github.com/tarikbc/ZyperOS/pull/1459))

<details><summary>How the table knows</summary>

Yes where the profile's `usb_bluetooth` is true, on a handheld whose Wi-Fi is a USB adapter.

- TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, R36S Plus, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36XX: its Wi-Fi is built in, so nothing has been made for an adapter (`usb_bluetooth` in its profile)

</details>

### NES in a friend's browser

- **Anbernic RG35XX SP** (Not tried yet): nobody has played it on an RG35XX SP yet. ([Board #449](https://zyperos.com/board/449)) ([pull request #1593](https://github.com/tarikbc/ZyperOS/pull/1593))
- **BatleXP G350** (Not tried yet): nobody has played it on a G350 yet.
- **R36H Pro Max** (Not tried yet): on, and nobody has played it on one.
- **R36 Ultra X** (Not tried yet): nobody has played it on an R36 Ultra X yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not tried yet): nobody has played it on the R36 Ultra yet.
- **R36 Pro** (Not tried yet): nobody has played it on the R36 Pro yet.
- **RX6H** (Not tried yet): nobody has played it on the RX6H yet.
- **K36** (Not tried yet): nobody has played it on the K36 yet.
- **R36XX** (Not tried yet): nobody has played it on the R36XX yet.

<details><summary>How the table knows</summary>

Yes where the profile's `guests` is true (built and tried on it).

- Anbernic RG35XX SP: `guests` is on in `rg35xxsp_profile.c`, and `hostapd` is in its image
- BatleXP G350: `guests` is on in `g350_profile.c`, and `hostapd` is in its image

</details>

### Super Nintendo in a friend's browser

- **TrimUI Brick** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on a Brick yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **TrimUI Smart Pro** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on a Smart Pro yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **R36S** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on an R36S yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **Anbernic RG35XX SP** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on an RG35XX SP yet. ([Board #394](https://zyperos.com/board/394)) ([Board #449](https://zyperos.com/board/449)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425)) ([pull request #1593](https://github.com/tarikbc/ZyperOS/pull/1593))
- **BatleXP G350** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on a G350 yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **TrimUI Smart Pro S** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on a Smart Pro S yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **R36S Plus** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on an R36S Plus yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **R36H** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on an R36H yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **Powkiddy RGB20S** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on an RGB20S yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **TrimUI Brick Pro** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on a Brick Pro yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **R36H Pro Max** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on an R36H Pro Max yet. ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **R36 Ultra X** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on an R36 Ultra X yet. ([Board #272](https://zyperos.com/board/272)) ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **R36 Ultra** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on the R36 Ultra yet. ([Board #272](https://zyperos.com/board/272)) ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **R36 Pro** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on the R36 Pro yet. ([Board #272](https://zyperos.com/board/272)) ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **RX6H** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on the RX6H yet. ([Board #272](https://zyperos.com/board/272)) ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **K36** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on the K36 yet. ([Board #272](https://zyperos.com/board/272)) ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))
- **R36XX** (Not tried yet): it is the same as in NES games, and nobody has played a Super Nintendo game with a phone on the R36XX yet. ([Board #272](https://zyperos.com/board/272)) ([Board #394](https://zyperos.com/board/394)) ([pull request #1425](https://github.com/tarikbc/ZyperOS/pull/1425))

<details><summary>How the table knows</summary>

Yes where a Nintendo game is (the profile's `guests`) and a Super Nintendo game was played with a phone on it.

- TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: `guests` is on in its profile, and `src/zypernet/launcher/browser.c` has both of the console's cores

</details>

### Nintendo 64 video in a friend's browser

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): the full path needs a game with a phone on this handheld.

<details><summary>How the table knows</summary>

The image includes GPU frame capture and the phone controller server. Video requires a game frame up to 640 × 480.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: Diatom can copy GPU frames for `zypernet`

</details>

### Two handhelds in one game

- **GKD Pixel 2** (Not tried yet): it is built in, and nobody has played a match on a Pixel 2 and another handheld yet.
- **TrimUI Brick** (Not tried yet): it is built in, and nobody has played a match on a Brick and another handheld yet.
- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has played a match on a Smart Pro and another handheld yet.
- **R36S** (Not tried yet): it is built in, and nobody has played a match on an R36S and another handheld yet.
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and nobody has played a match on an RG35XX SP and another handheld yet.
- **BatleXP G350** (Not tried yet): it is built in, and nobody has played a match on a G350 and another handheld yet.
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and nobody has played a match on a Smart Pro S and another handheld yet.
- **R36S Plus** (Not tried yet): it is built in, and nobody has played a match on an R36S Plus and another handheld yet.
- **R36H** (Not tried yet): it is built in, and nobody has played a match on an R36H and another handheld yet.
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has played a match on an RGB20S and another handheld yet.
- **TrimUI Brick Pro** (Not tried yet): it is built in, and nobody has played a match on a Brick Pro and another handheld yet.
- **R36H Pro Max** (Not tried yet): it is built in, and nobody has played a match on an R36H Pro Max and another handheld yet.
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has played a match on an R36 Ultra X and another handheld yet.
- **R36 Ultra** (Not tried yet): it is built in, and nobody has played a match on the R36 Ultra and another handheld yet.
- **R36 Pro** (Not tried yet): it is built in, and nobody has played a match on the R36 Pro and another handheld yet.
- **RX6H** (Not tried yet): it is built in, and nobody has played a match on the RX6H and another handheld yet.
- **K36** (Not tried yet): it is built in, and nobody has played a match on the K36 and another handheld yet.
- **R36XX** (Not tried yet): it is built in, and nobody has played a match on the R36XX and another handheld yet.

<details><summary>How the table knows</summary>

Yes where the two can reach each other (the profile's `link_wifi` or `link_cable`) and a match was played on it.

</details>

### Link Cable over Wi-Fi

- **Anbernic RG35XX SP** (Not tried yet): nobody has played it on an RG35XX SP yet. ([pull request #1593](https://github.com/tarikbc/ZyperOS/pull/1593))
- **BatleXP G350** (Not tried yet): nobody has played it on a G350 yet.
- **R36H Pro Max** (Not tried yet): on, and nobody has played it on one.
- **R36 Ultra X** (Not tried yet): nobody has played it on an R36 Ultra X yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not tried yet): nobody has played it on the R36 Ultra yet.
- **R36 Pro** (Not tried yet): nobody has played it on the R36 Pro yet.
- **RX6H** (Not tried yet): nobody has played it on the RX6H yet.
- **K36** (Not tried yet): nobody has played it on the K36 yet.
- **R36XX** (Not tried yet): nobody has played it on the R36XX yet.

<details><summary>How the table knows</summary>

The two make a wireless network of their own (the row Hotspot says where one was seen). Yes where the profile's `link_wifi` is true.

- Anbernic RG35XX SP: `link_wifi` is on in `rg35xxsp_profile.c`
- BatleXP G350: `link_wifi` is on in `g350_profile.c`

</details>

### Link Cable over one USB-C cable

- **TrimUI Brick** (Not tried yet): nobody has joined a Brick and another handheld with a cable yet.
- **TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.
- **BatleXP G350** (Not tried yet): nobody has played it on a G350 yet.
- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen another handheld on that port yet.
- **TrimUI Brick Pro** (Not tried yet): nobody has joined a Brick Pro and another handheld with a cable yet.
- **R36H Pro Max** (Not tried yet): its USB ports have not been tried.
- **R36 Ultra X** (Not tried yet): it works on the R36S, and nobody has tried it on an R36 Ultra X yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not tried yet): it works on the R36S, and nobody has tried it on the R36 Ultra yet.
- **R36 Pro** (Not tried yet): it works on the R36S, and nobody has tried it on the R36 Pro yet.
- **RX6H** (Not tried yet): it works on the R36S, and nobody has tried it on the RX6H yet.
- **K36** (Not tried yet): it works on the R36S, and nobody has tried it on the K36 yet.
- **R36XX** (Not tried yet): the built-in Wi-Fi chip shares the USB lines, and a test must confirm access to an external device.

<details><summary>How the table knows</summary>

Yes where the profile's `link_cable` is true: a port that can be the host for the other one.

- TrimUI Brick: `link_cable` is on in `brick_profile.c`, and `usbrole` makes its port a host
- TrimUI Smart Pro: Not on the USB cable: its kernel is the Brick's, with the USB host (src/device/brick_profile.c), but its AXP2202's Type-C logic is off (TrimUI's own tree: pmu_usb_typec_used 0), so usbrole never sees a sink on its port and never makes it the host; and whether another handheld's port takes it for a sink to feed is not known (`src/device/smartpro_profile.c`, `.link_cable`)
- Anbernic RG35XX SP: its board's `etc/default/usbrole` says `ROLE=device`; Not on the USB cable: usbrole never makes its port the host (board/rg35xxsp's /etc/default/usbrole, ROLE=device) (`src/device/rg35xxsp_profile.c`, `.link_cable`)
- BatleXP G350: `link_cable` is on in `g350_profile.c`, and `usbrole` makes its port a host (`ROLE=demand`)
- TrimUI Smart Pro S: Not on the USB cable: its port's role is its Type-C chip's (HUSB311), which no driver of this system runs yet, so usbrole could never make it the host (`src/device/smartpros_profile.c`, `.link_cable`)
- R36S Plus: `link_cable` is on in `r36splus_profile.c`, and its port is a host (`ROLE=host`, the R36S's image)
- TrimUI Brick Pro: `link_cable` is on in `brickpro_profile.c`, and `usbrole` makes its port a host

</details>

### Sync

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image carries Syncthing (the "has" line's `syncthing`).

</details>

### Private Network with Meshnet

- **TrimUI Brick** (Not tried yet): it is built in, and nobody has signed in on a Brick yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has signed in on a Smart Pro yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **R36S** (Not tried yet): it is built in, and nobody has signed in on an R36S yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and nobody has signed in on an RG35XX SP yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **BatleXP G350** (Not tried yet): it is built in, and nobody has signed in on a G350 yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and nobody has signed in on a Smart Pro S yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **R36S Plus** (Not tried yet): it is built in, and nobody has signed in on an R36S Plus yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **R36H** (Not tried yet): it is built in, and nobody has signed in on an R36H yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has signed in on an RGB20S yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **TrimUI Brick Pro** (Not tried yet): it is built in, and nobody has signed in on a Brick Pro yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **R36H Pro Max** (Not tried yet): it is built in, and nobody has signed in on an R36H Pro Max yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has signed in on an R36 Ultra X yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has signed in on the R36 Ultra yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **R36 Pro** (Not tried yet): it is built in, and nobody has signed in on the R36 Pro yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **RX6H** (Not tried yet): it is built in, and nobody has signed in on the RX6H yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **K36** (Not tried yet): it is built in, and nobody has signed in on the K36 yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))
- **R36XX** (Not tried yet): it is built in, and nobody has signed in on the R36XX yet. ([Board #246](https://zyperos.com/board/246)) ([pull request #1265](https://github.com/tarikbc/ZyperOS/pull/1265))

<details><summary>How the table knows</summary>

Yes where its image carries the Meshnet program (the "has" line's `meshnet`) and its kernel has the tunnel it needs (`CONFIG_TUN`).

</details>

### Share Games

- **GKD Pixel 2** (Not tried yet): it is built in, and nobody has sent a game from a Pixel 2 yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **TrimUI Brick** (Not tried yet): it is built in, and nobody has sent a game from a Brick yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has sent a game from a Smart Pro yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **R36S** (Not tried yet): it is built in, and nobody has sent a game from an R36S yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and nobody has sent a game from an RG35XX SP yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **BatleXP G350** (Not tried yet): it is built in, and nobody has sent a game from a G350 yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and nobody has sent a game from a Smart Pro S yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **R36S Plus** (Not tried yet): it is built in, and nobody has sent a game from an R36S Plus yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **R36H** (Not tried yet): it is built in, and nobody has sent a game from an R36H yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has sent a game from an RGB20S yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **TrimUI Brick Pro** (Not tried yet): it is built in, and nobody has sent a game from a Brick Pro yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **R36H Pro Max** (Not tried yet): on, and nobody has sent a game from one yet.
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has sent a game from an R36 Ultra X yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has sent a game from the R36 Ultra yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **R36 Pro** (Not tried yet): it is built in, and nobody has sent a game from the R36 Pro yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **RX6H** (Not tried yet): it is built in, and nobody has sent a game from the RX6H yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **K36** (Not tried yet): it is built in, and nobody has sent a game from the K36 yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))
- **R36XX** (Not tried yet): it is built in, and nobody has sent a game from the R36XX yet. ([Board #19](https://zyperos.com/board/19)) ([pull request #901](https://github.com/tarikbc/ZyperOS/pull/901))

<details><summary>How the table knows</summary>

Yes where it has Wi-Fi (the profile's `wifi`) or a USB-C port that can be the host for the other handheld (`link_cable`).

</details>

### Private Network with Tailscale

- **TrimUI Brick** (Not tried yet): it is built in, and nobody has signed in on a Brick yet. ([Board #246](https://zyperos.com/board/246))
- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has signed in on a Smart Pro yet. ([Board #246](https://zyperos.com/board/246))
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and nobody has signed in on an RG35XX SP yet. ([Board #246](https://zyperos.com/board/246))
- **BatleXP G350** (Not tried yet): it is built in, and nobody has signed in on a G350 yet. ([Board #246](https://zyperos.com/board/246))
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and nobody has signed in on a Smart Pro S yet. ([Board #246](https://zyperos.com/board/246))
- **R36S Plus** (Not tried yet): it is built in, and nobody has signed in on an R36S Plus yet. ([Board #246](https://zyperos.com/board/246))
- **R36H** (Not tried yet): it is built in, and nobody has signed in on an R36H yet. ([Board #246](https://zyperos.com/board/246))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has signed in on an RGB20S yet. ([Board #246](https://zyperos.com/board/246))
- **TrimUI Brick Pro** (Not tried yet): it is built in, and nobody has signed in on a Brick Pro yet. ([Board #246](https://zyperos.com/board/246))
- **R36H Pro Max** (Not tried yet): it is built in, and nobody has signed in on an R36H Pro Max yet. ([Board #246](https://zyperos.com/board/246))
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has signed in on an R36 Ultra X yet. ([Board #246](https://zyperos.com/board/246))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has signed in on the R36 Ultra yet. ([Board #246](https://zyperos.com/board/246))
- **R36 Pro** (Not tried yet): it is built in, and nobody has signed in on the R36 Pro yet. ([Board #246](https://zyperos.com/board/246))
- **RX6H** (Not tried yet): it is built in, and nobody has signed in on the RX6H yet. ([Board #246](https://zyperos.com/board/246))
- **K36** (Not tried yet): it is built in, and nobody has signed in on the K36 yet. ([Board #246](https://zyperos.com/board/246))
- **R36XX** (Not tried yet): it is built in, and nobody has signed in on the R36XX yet. ([Board #246](https://zyperos.com/board/246))

<details><summary>How the table knows</summary>

Yes where its image carries the Tailscale program (the "has" line's `tailscale`) and its kernel has the tunnel it needs (`CONFIG_TUN`).

</details>

### Album backup to Immich

- **TrimUI Brick** (Not tried yet): it is built in, and nobody has backed up from a Brick yet. ([Board #57](https://zyperos.com/board/57))
- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has backed up from a Smart Pro yet. ([Board #57](https://zyperos.com/board/57))
- **R36S** (Not tried yet): it is built in, and nobody has backed up from an R36S yet. ([Board #57](https://zyperos.com/board/57))
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and nobody has backed up from an RG35XX SP yet. ([Board #57](https://zyperos.com/board/57))
- **BatleXP G350** (Not tried yet): it is built in, and nobody has backed up from a G350 yet. ([Board #57](https://zyperos.com/board/57))
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and nobody has backed up from a Smart Pro S yet. ([Board #57](https://zyperos.com/board/57))
- **R36S Plus** (Not tried yet): it is built in, and nobody has backed up from an R36S Plus yet. ([Board #57](https://zyperos.com/board/57))
- **R36H** (Not tried yet): it is built in, and nobody has backed up from an R36H yet. ([Board #57](https://zyperos.com/board/57))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has backed up from an RGB20S yet. ([Board #57](https://zyperos.com/board/57))
- **TrimUI Brick Pro** (Not tried yet): it is built in, and nobody has backed up from a Brick Pro yet. ([Board #57](https://zyperos.com/board/57))
- **R36H Pro Max** (Not tried yet): it is built in, and nobody has backed up from an R36H Pro Max yet. ([Board #57](https://zyperos.com/board/57))
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has backed up from an R36 Ultra X yet. ([Board #57](https://zyperos.com/board/57))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has backed up from the R36 Ultra yet. ([Board #57](https://zyperos.com/board/57))
- **R36 Pro** (Not tried yet): it is built in, and nobody has backed up from the R36 Pro yet. ([Board #57](https://zyperos.com/board/57))
- **RX6H** (Not tried yet): it is built in, and nobody has backed up from the RX6H yet. ([Board #57](https://zyperos.com/board/57))
- **K36** (Not tried yet): it is built in, and nobody has backed up from the K36 yet. ([Board #57](https://zyperos.com/board/57))
- **R36XX** (Not tried yet): it is built in, and nobody has backed up from the R36XX yet. ([Board #57](https://zyperos.com/board/57))

<details><summary>How the table knows</summary>

Yes where it has Wi-Fi, built in or by an adapter (the profile's `wifi`).

</details>

### Album on Wi-Fi File Transfer's page

- **TrimUI Brick** (Not tried yet): it is built in, and nobody has opened it from a Brick yet. ([Board #281](https://zyperos.com/board/281))
- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has opened it from a Smart Pro yet. ([Board #281](https://zyperos.com/board/281))
- **R36S** (Not tried yet): it is built in, and nobody has opened it from an R36S yet. ([Board #281](https://zyperos.com/board/281))
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and nobody has opened it from an RG35XX SP yet. ([Board #281](https://zyperos.com/board/281))
- **BatleXP G350** (Not tried yet): it is built in, and nobody has opened it from a G350 yet. ([Board #281](https://zyperos.com/board/281))
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and nobody has opened it from a Smart Pro S yet. ([Board #281](https://zyperos.com/board/281))
- **R36S Plus** (Not tried yet): it is built in, and nobody has opened it from an R36S Plus yet. ([Board #281](https://zyperos.com/board/281))
- **R36H** (Not tried yet): it is built in, and nobody has opened it from an R36H yet. ([Board #281](https://zyperos.com/board/281))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has opened it from an RGB20S yet. ([Board #281](https://zyperos.com/board/281))
- **TrimUI Brick Pro** (Not tried yet): it is built in, and nobody has opened it from a Brick Pro yet. ([Board #281](https://zyperos.com/board/281))
- **R36H Pro Max** (Not tried yet): it is built in, and nobody has opened it from an R36H Pro Max yet. ([Board #281](https://zyperos.com/board/281))
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has opened it from an R36 Ultra X yet. ([Board #281](https://zyperos.com/board/281))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has opened it from the R36 Ultra yet. ([Board #281](https://zyperos.com/board/281))
- **R36 Pro** (Not tried yet): it is built in, and nobody has opened it from the R36 Pro yet. ([Board #281](https://zyperos.com/board/281))
- **RX6H** (Not tried yet): it is built in, and nobody has opened it from the RX6H yet. ([Board #281](https://zyperos.com/board/281))
- **K36** (Not tried yet): it is built in, and nobody has opened it from the K36 yet. ([Board #281](https://zyperos.com/board/281))
- **R36XX** (Not tried yet): it is built in, and nobody has opened it from the R36XX yet. ([Board #281](https://zyperos.com/board/281))

<details><summary>How the table knows</summary>

Yes where it has Wi-Fi, built in or by an adapter (the profile's `wifi`).

</details>

### Share Screen

- **Anbernic RG35XX SP** (Not tried yet): a tester of 1.1.3-rc.1 on an RG35XX SP said that it did not work, and nobody has tried it there since. ([Board #96](https://zyperos.com/board/96))
- **TrimUI Smart Pro S** (Not tried yet): a tester of 1.1.3-rc.1 on a Smart Pro S said that it did not work, and nobody has tried it there since. ([Board #96](https://zyperos.com/board/96))
- **R36S Plus** (Not tried yet): it is built in, and nobody has shared the screen of an R36S Plus yet. ([Board #96](https://zyperos.com/board/96))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has shared the screen of the R36 Ultra yet. ([Board #96](https://zyperos.com/board/96))
- **R36 Pro** (Not tried yet): it is built in, and nobody has shared the screen of the R36 Pro yet. ([Board #96](https://zyperos.com/board/96))
- **RX6H** (Not tried yet): it is built in, and nobody has shared the screen of the RX6H yet. ([Board #96](https://zyperos.com/board/96))
- **K36** (Not tried yet): it is built in, and nobody has shared the screen of the K36 yet. ([Board #96](https://zyperos.com/board/96))
- **R36XX** (Not tried yet): it is built in, and nobody has shared the screen of the R36XX yet. ([Board #96](https://zyperos.com/board/96))

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_ZYSTREAM`: the screen and the sound live in a browser.

- Anbernic RG35XX SP: its display is DRM, which `zycap` reads, and the sign is on the cursor window its kernel gives it (`patches/linux/0165-drm-sun4i-the-h616s-third-channel-is-the-cursor-plane.patch`)
- TrimUI Smart Pro S: its display is DRM, which `zycap` reads, and the sign is on a free layer of it (`src/recplane.c`)

</details>

### Lossless Share Screen

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): the full path needs a browser test with this handheld.

<details><summary>How the table knows</summary>

The image includes the browser sender and usrsctp. The browser must support a WebRTC data channel.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: `zystream` uses the WebRTC data channel

</details>

### Share Screen on a TV

- **GKD Pixel 2** (Not tried yet): it is built in, and no real TV has shown the picture of a Pixel 2 yet. ([Board #96](https://zyperos.com/board/96))
- **TrimUI Brick** (Not tried yet): it is built in, and no real TV has shown the picture of a TrimUI Brick yet. ([Board #96](https://zyperos.com/board/96))
- **TrimUI Smart Pro** (Not tried yet): it is built in, and no real TV has shown the picture of a TrimUI Smart Pro yet. ([Board #96](https://zyperos.com/board/96))
- **R36S** (Not tried yet): it is built in, and no real TV has shown the picture of an R36S yet. ([Board #96](https://zyperos.com/board/96))
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and no real TV has shown the picture of an RG35XX SP yet. ([Board #96](https://zyperos.com/board/96))
- **BatleXP G350** (Not tried yet): it is built in, and no real TV has shown the picture of a G350 yet. ([Board #96](https://zyperos.com/board/96))
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and no real TV has shown the picture of a Smart Pro S yet. ([Board #96](https://zyperos.com/board/96))
- **R36S Plus** (Not tried yet): it is built in, and no real TV has shown the picture of an R36S Plus yet. ([Board #96](https://zyperos.com/board/96))
- **R36H** (Not tried yet): it is built in, and no real TV has shown the picture of an R36H yet. ([Board #96](https://zyperos.com/board/96))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and no real TV has shown the picture of an RGB20S yet. ([Board #96](https://zyperos.com/board/96))
- **TrimUI Brick Pro** (Not tried yet): it is built in, and no real TV has shown the picture of a TrimUI Brick Pro yet. ([Board #96](https://zyperos.com/board/96))
- **R36H Pro Max** (Not tried yet): it is built in, and no real TV has shown the picture of an R36H Pro Max yet. ([Board #96](https://zyperos.com/board/96))
- **R36 Ultra X** (Not tried yet): it is built in, and no real TV has shown the picture of an R36 Ultra X yet. ([Board #96](https://zyperos.com/board/96))
- **R36 Ultra** (Not tried yet): it is built in, and no real TV has shown the picture of the R36 Ultra yet. ([Board #96](https://zyperos.com/board/96))
- **R36 Pro** (Not tried yet): it is built in, and no real TV has shown the picture of the R36 Pro yet. ([Board #96](https://zyperos.com/board/96))
- **RX6H** (Not tried yet): it is built in, and no real TV has shown the picture of the RX6H yet. ([Board #96](https://zyperos.com/board/96))
- **K36** (Not tried yet): it is built in, and no real TV has shown the picture of the K36 yet. ([Board #96](https://zyperos.com/board/96))
- **R36XX** (Not tried yet): it is built in, and no real TV has shown the picture of the R36XX yet. ([Board #96](https://zyperos.com/board/96))

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_ZYCAST`, which one line, `DEV_SHARE_TV`, gives to each image with `DEV_HELPER_ZYSTREAM`; the profile's `speaker_quiet` says what goes silent while the TV plays.

</details>

### USB Wi-Fi adapter turned off with the handheld

- **TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, R36S Plus, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36XX** (No (hardware)): its Wi-Fi is built in, so it has no adapter to turn off.
- **R36H** (Not tried yet): it is built in, and nobody has turned an R36H off with an adapter in it and looked yet. ([Board #289](https://zyperos.com/board/289)) ([pull request #1040](https://github.com/tarikbc/ZyperOS/pull/1040))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has turned an RGB20S off with an adapter in it and looked yet. ([Board #289](https://zyperos.com/board/289)) ([pull request #1040](https://github.com/tarikbc/ZyperOS/pull/1040))

<details><summary>How the table knows</summary>

Yes where its Wi-Fi is a USB adapter (the profile's `wifi`) and its kernel turns the adapter off at power-off (the rtw88 patch among its kernel's patches).

- TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, R36S Plus, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36XX: its Wi-Fi is no USB adapter (`wifi` in its profile)

</details>

### Flash Drive

- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen a computer on that port yet.
- **R36H Pro Max** (Not tried yet): its USB ports have not been tried.
- **R36 Ultra X** (Not tried yet): it works on the R36S, and nobody has tried a computer on an R36 Ultra X's port yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not tried yet): it works on the R36S, and nobody has tried a computer on the R36 Ultra's port yet.
- **R36 Pro** (Not tried yet): it works on the R36S, and nobody has tried a computer on the R36 Pro's port yet.
- **RX6H** (Not tried yet): it works on the R36S, and nobody has tried a computer on the RX6H's port yet.
- **K36** (Not tried yet): it works on the R36S, and nobody has tried a computer on the K36's port yet.
- **R36XX** (Not tried yet): the built-in Wi-Fi chip shares the USB lines, and a test must confirm access to an external device.

<details><summary>How the table knows</summary>

Yes where its image carries usbdrive (the "has" line's `usbdrive`) and its start script runs it (`HAS_USBDRIVE` in `sd/<image>/device.sh`).

- R36S Plus: `usbdrive` is in the R36S's image, which it runs (`board/r36s/usbdrive.h`, `HAS_USBDRIVE=1`)

</details>

### A phone's internet over USB

- **TrimUI Smart Pro** (Not built yet): its USB port gives no power, so a phone does not start on it.
- **Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.
- **BatleXP G350** (Not tried yet): nobody has tried a phone on a G350 yet.
- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen a phone on that port yet.
- **R36H Pro Max** (Not tried yet): the R36S's, not tried there either.
- **R36 Ultra X** (Not tried yet): it works on the R36S, and nobody has tried a phone on an R36 Ultra X's port yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not tried yet): it works on the R36S, and nobody has tried a phone on the R36 Ultra's port yet.
- **R36 Pro** (Not tried yet): it works on the R36S, and nobody has tried a phone on the R36 Pro's port yet.
- **RX6H** (Not tried yet): it works on the R36S, and nobody has tried a phone on the RX6H's port yet.
- **K36** (Not tried yet): it works on the R36S, and nobody has tried a phone on the K36's port yet.
- **R36XX** (Not tried yet): the built-in Wi-Fi chip shares the USB lines, and a test must confirm access to an external device.

<details><summary>How the table knows</summary>

Yes where its port can be a USB host (usbrole's `ROLE` in its board's `etc/default/usbrole`) and its kernel has the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`).

- TrimUI Smart Pro: the Type-C logic of its AXP2202 is off, as in TrimUI's own tree, and its kernel leaves out the driver of a phone's network; its kernel leaves out the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`)
- Anbernic RG35XX SP, TrimUI Smart Pro S: its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)
- BatleXP G350: `CONFIG_USB_NET_RNDIS_HOST=m` in `board/px2/linux-px2.config`, and `usbrole` makes its port a host (`ROLE=demand`)
- R36S Plus: `CONFIG_USB_NET_RNDIS_HOST=m` in `board/px2/linux-px2.config`, and its port is a host (`ROLE=host`, the R36S's image)

</details>

### An iPhone's internet over USB

- **GKD Pixel 2, TrimUI Brick, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36** (Not tried yet): nobody has tried an iPhone on it yet.
- **TrimUI Smart Pro** (Not built yet): its USB port gives no power, and its image does not have the part that pairs with an iPhone.
- **Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.
- **R36XX** (Not tried yet): the built-in Wi-Fi chip shares the USB lines, and a test must confirm access to an external device.

<details><summary>How the table knows</summary>

Yes where an Android phone's is, the image has the part that pairs with an iPhone (`usbmuxd`) and its kernel has the driver of an iPhone's network (`CONFIG_USB_IPHETH`).

- GKD Pixel 2: `BR2_PACKAGE_USBMUXD` in `px2_defconfig`, and `CONFIG_USB_IPHETH` in its kernel
- TrimUI Brick, TrimUI Brick Pro: `BR2_PACKAGE_USBMUXD` in `brick_defconfig`, and `CONFIG_USB_IPHETH` in its kernel
- TrimUI Smart Pro: its kernel leaves out the driver of a phone's network (`CONFIG_USB_NET_RNDIS_HOST`)
- R36S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36: `BR2_PACKAGE_USBMUXD` in `r36s_defconfig`, and `CONFIG_USB_IPHETH` in its kernel
- Anbernic RG35XX SP, TrimUI Smart Pro S: its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)
- BatleXP G350: `BR2_PACKAGE_USBMUXD` in `g350_defconfig`, and `CONFIG_USB_IPHETH` in its kernel

</details>

### USB pads and keyboards

- **GKD Pixel 2** (Not tried yet): nobody has plugged one into a GKD Pixel 2 yet. ([Board #402](https://zyperos.com/board/402))
- **TrimUI Brick** (Not tried yet): nobody has plugged one into a Brick yet. ([Board #402](https://zyperos.com/board/402))
- **TrimUI Smart Pro** (Not built yet): its USB port gives no power, and its system leaves out the driver.
- **R36S** (Not tried yet): a gamepad did not work in a test of 1.1.3-rc.1 on an R36S clone board, and nobody has seen one work. ([Board #402](https://zyperos.com/board/402))
- **Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.
- **BatleXP G350** (Not tried yet): nobody has plugged one into a G350 yet. ([Board #402](https://zyperos.com/board/402))
- **R36S Plus** (Not tried yet): nobody has plugged one into an R36S Plus yet. ([Board #402](https://zyperos.com/board/402))
- **R36H** (Not tried yet): nobody has plugged one into an R36H yet. ([Board #402](https://zyperos.com/board/402))
- **Powkiddy RGB20S** (Not tried yet): nobody has plugged one into an RGB20S yet. ([Board #402](https://zyperos.com/board/402))
- **TrimUI Brick Pro** (Not tried yet): nobody has plugged one into a Brick Pro yet. ([Board #402](https://zyperos.com/board/402))
- **R36H Pro Max** (Not tried yet): its USB ports have not been tried. ([Board #402](https://zyperos.com/board/402))
- **R36 Ultra X** (Not tried yet): nobody has plugged one into an R36 Ultra X yet. ([Board #402](https://zyperos.com/board/402))
- **R36 Ultra** (Not tried yet): nobody has plugged one into the R36 Ultra yet. ([Board #402](https://zyperos.com/board/402))
- **R36 Pro** (Not tried yet): nobody has plugged one into the R36 Pro yet. ([Board #402](https://zyperos.com/board/402))
- **RX6H** (Not tried yet): nobody has plugged one into the RX6H yet. ([Board #402](https://zyperos.com/board/402))
- **K36** (Not tried yet): nobody has plugged one into the K36 yet. ([Board #402](https://zyperos.com/board/402))
- **R36XX** (Not tried yet): the built-in Wi-Fi chip shares the USB lines, and a test must confirm access to an external device. ([Board #402](https://zyperos.com/board/402))

<details><summary>How the table knows</summary>

Yes where its port can be a USB host, its kernel has `CONFIG_USB_HID` and the profile's `usb_port.pads` is on.

- TrimUI Smart Pro: its kernel leaves out USB keyboards and pads (`CONFIG_USB_HID`)
- Anbernic RG35XX SP: its kernel has the drivers; its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)
- TrimUI Smart Pro S: its port is never a USB host (its board's `etc/default/usbrole`, `ROLE=device`)

</details>

### Sound on a USB-C DAC

- **TrimUI Brick, TrimUI Brick Pro** (Not built yet): its system leaves out USB sound.
- **TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): its USB port only connects to a computer for now.
- **R36S** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on an R36S yet.
- **BatleXP G350** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on a G350 yet.
- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has tried a DAC on that port yet.
- **R36H** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on an R36H yet.
- **Powkiddy RGB20S** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on an RGB20S yet.
- **R36 Ultra X** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on an R36 Ultra X yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on the R36 Ultra yet.
- **R36 Pro** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on the R36 Pro yet.
- **RX6H** (Not tried yet): it works on the Pixel 2, and nobody has tried a DAC on the RX6H yet.
- **R36XX** (Not tried yet): the built-in Wi-Fi chip shares the USB lines, and a test must confirm access to an external device.

<details><summary>How the table knows</summary>

Yes where its port can be a USB host and its kernel has `CONFIG_SND_USB_AUDIO`.

- TrimUI Brick, TrimUI Brick Pro: nothing on its board tells that a DAC is in, so `plat_usb_audio_present` says no too; its kernel's config leaves out `CONFIG_SND_USB_AUDIO`
- TrimUI Smart Pro: its kernel's config leaves out `CONFIG_SND_USB_AUDIO`
- R36S, R36S Plus, R36H, Powkiddy RGB20S: `CONFIG_SND_USB_AUDIO=y` in `board/px2/linux-px2.config`, and its port is a host (`ROLE=host`, `board/r36s`)
- Anbernic RG35XX SP, TrimUI Smart Pro S: its board's `etc/default/usbrole` says `ROLE=device`
- BatleXP G350: `CONFIG_SND_USB_AUDIO=y` in `board/px2/linux-px2.config`, and `usbrole` makes its port a host (`ROLE=demand`)

</details>

### File Transfer over the cable

- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen a computer on that port yet.
- **R36 Ultra X** (Not tried yet): it works on the R36S, and nobody has tried a computer on an R36 Ultra X's port yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not tried yet): it works on the R36S, and nobody has tried a computer on the R36 Ultra's port yet.
- **R36 Pro** (Not tried yet): it works on the R36S, and nobody has tried a computer on the R36 Pro's port yet.
- **RX6H** (Not tried yet): it works on the R36S, and nobody has tried a computer on the RX6H's port yet.
- **K36** (Not tried yet): it works on the R36S, and nobody has tried a computer on the K36's port yet.
- **R36XX** (Not tried yet): the built-in Wi-Fi chip shares the USB lines, and a test must confirm access to an external device.

<details><summary>How the table knows</summary>

Yes where its board's `usbgadget` script gives the cable a network of its own.

- R36S Plus: the R36S's image, which it runs, gives the cable its network (`S40usbgadget`)

</details>

### SSH over the cable

- **R36S Plus** (Not tried yet): its Wi-Fi shares the USB port's lines, and nobody has seen a computer on that port yet.
- **R36H Pro Max** (Not tried yet): its USB ports have not been tried; SSH over Wi-Fi worked on one.
- **R36 Ultra X** (Not tried yet): it works on the R36S, and nobody has tried a computer on an R36 Ultra X's port yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not tried yet): it works on the R36S, and nobody has tried a computer on the R36 Ultra's port yet.
- **R36 Pro** (Not tried yet): it works on the R36S, and nobody has tried a computer on the R36 Pro's port yet.
- **RX6H** (Not tried yet): it works on the R36S, and nobody has tried a computer on the RX6H's port yet.
- **K36** (Not tried yet): it works on the R36S, and nobody has tried a computer on the K36's port yet.
- **R36XX** (Not tried yet): the built-in Wi-Fi chip shares the USB lines, and a test must confirm access to an external device.

<details><summary>How the table knows</summary>

Yes where its image carries dropbear (its flavor's `IMAGE_NEEDS`) and the cable has its network.

</details>

### Home

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile's chords have `home_key` (a HOME key) or `home_chord` (MENU+START held).

</details>

### Brightness

Every handheld has it.

<details><summary>How the table knows</summary>

F1/F2 where the profile's `chords.bright` is `DEV_BRIGHT_KEYS`, else MENU with a volume key.

</details>

### Battery on the lights (L2+R2)

- **R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): it has no lights that can show the battery's four levels.

<details><summary>How the table knows</summary>

Yes where the profile's `chords.battery_chord` is true.

- R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its profile leaves `chords.battery_chord` off (L2+R2 flashes the level on lights of its own)

</details>

### Stick calibration

- **GKD Pixel 2, TrimUI Brick, Anbernic RG35XX SP** (No (hardware)): it has no sticks.

<details><summary>How the table knows</summary>

Yes where the profile's `stick_gains` is true.

- GKD Pixel 2, TrimUI Brick, Anbernic RG35XX SP: its profile leaves `stick_gains` off (no sticks whose reader takes a gain)

</details>

### Rumble

- **R36S, R36S Plus** (With a motor you add): it has no motor of its own, and one its owner adds works once the switch for it is on in ZyperOS Installer.
- **Anbernic RG35XX SP** (Not tried yet): nobody has felt it on an RG35XX SP yet. ([pull request #1593](https://github.com/tarikbc/ZyperOS/pull/1593))
- **R36H** (No (hardware)): it has no motor.
- **R36H Pro Max** (Not tried yet): its board has a motor's line, and nothing shook on the one unit tried: whether it has a motor is not known.
- **R36 Ultra X** (Not built yet): its board has a line for a motor, and ZyperOS does not drive it yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): the board has no motor for ZyperOS to drive.

<details><summary>How the table knows</summary>

Yes where the profile's `rumble` is true, With a motor you add where the installer has a switch for one.

- R36S, R36S Plus: the Board step's "Has a rumble motor"; its profile's `rumble` is off, and the installer's Board step has a switch for a motor its owner added (`motor` in the installers' data)
- Anbernic RG35XX SP: the pad's driver (`FF_RUMBLE`, `5-rocknix-joypad.patch`), on the motor its tree names
- R36H, R36 Ultra, R36 Pro, RX6H, K36, R36XX: None: ROCKNIX's R36S joypad sets no rumble and its tree has no pwm-vibrator (`src/device/r36s_profile.c`, `.rumble`)
- R36H Pro Max: Its overlay names a motor's line, but the unit tried gave no vibration at any strength: on once one is felt (`src/device/r36hpromax_profile.c`, `.rumble`)
- R36 Ultra X: A motor's line in its stock tree (gpio0 PB7) that our tree does not drive: that tree and arkos4clone's give it opposite levels, and no unit has said which is right (docs/devices/r36s.md) (`src/device/r36ultrax_profile.c`, `.rumble`)

</details>

### Quick Settings (SELECT)

- **GKD Pixel 2** (Bluetooth by its page): the tile of a radio opens the page with its switch, until the tile's own switch was seen to work on a real one.
- **TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, TrimUI Smart Pro S, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36 Pro, RX6H, K36** (Wi-Fi and Bluetooth by their page): the tile of a radio opens the page with its switch, until the tile's own switch was seen to work on a real one.
- **Anbernic RG35XX SP, R36S Plus, R36H Pro Max, R36 Ultra X, R36 Ultra, R36XX** (Wi-Fi by its page): the tile of a radio opens the page with its switch, until the tile's own switch was seen to work on a real one.

<details><summary>How the table knows</summary>

Yes on every handheld: the launcher's own. Where the profile's `tile_switches` leaves Wi-Fi or Bluetooth out, A on that tile opens the page with the switch.

- GKD Pixel 2: `tile_switches` in its profile; its profile's `tile_switches` is off for Bluetooth
- TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, TrimUI Smart Pro S, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36 Pro, RX6H, K36: `tile_switches` in its profile; its profile's `tile_switches` is off for Wi-Fi and Bluetooth
- Anbernic RG35XX SP, R36S Plus, R36H Pro Max, R36 Ultra X, R36 Ultra, R36XX: `tile_switches` in its profile; its profile's `tile_switches` is off for Wi-Fi

</details>

### MENU on a handheld with no MENU key

Every handheld has it.

<details><summary>How the table knows</summary>

Yes on every handheld: the launcher's own. The tutorial's MENU lesson finds a unit whose key is missing, and the button the player answers with is MENU from then on (`mb_no_key`, `src/menubutton.h`).

</details>

### FN Switch

- **GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): it has no such switch.

<details><summary>How the table knows</summary>

Yes where the profile's `fn_switch` is true; the cell names `fn_switch_job`, its job on a new card.

- GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its profile leaves `fn_switch` off (no FN switch)
- Anbernic RG35XX SP: no side switch (`src/device/rg35xxsp_profile.c`, `.fn_switch`)

</details>

### Screen

Every handheld has it.

<details><summary>How the table knows</summary>

The panel's pixels as the launcher draws them (the profile's `screen`, turned), and each other panel its boards have (its `panel_twin`, and that one's own).

</details>

### Screen Colors and Night Mode

- **Anbernic RG35XX SP** (Not tried yet): nobody has seen its colors change on an RG35XX SP yet. ([pull request #1375](https://github.com/tarikbc/ZyperOS/pull/1375)) ([pull request #1593](https://github.com/tarikbc/ZyperOS/pull/1593))

<details><summary>How the table knows</summary>

Yes where the profile's `screen_colors` is true (a gamma table between the frame and the panel): both rows follow it (`plat_night_here`).

- Anbernic RG35XX SP: its kernel gives the timing controller's gamma table (`patches/linux/0164-drm-sun4i-the-lcd-tcon-gamma-table.patch`)

</details>

### GPU shaders

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile's `gpu_shaders` is true (Diatom's old screens are a GPU's pass).

</details>

### GPU consoles (N64, Dreamcast, PSP, Saturn)

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile's `gpu_frames` is true.

</details>

### PSP on Vulkan

- **TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): it draws PSP with OpenGL ES, as before. ([Board #95](https://zyperos.com/board/95)) ([Board #140](https://zyperos.com/board/140))
- **BatleXP G350** (Not tried yet): it is built in, and nobody has played a PSP game with it on a G350 yet. ([Board #140](https://zyperos.com/board/140)) ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))
- **R36S Plus** (Not tried yet): it is built in, and nobody has played a PSP game with it on an R36S Plus yet. ([Board #140](https://zyperos.com/board/140)) ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has played a PSP game with it on an R36 Ultra X yet. ([Board #140](https://zyperos.com/board/140)) ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has played a PSP game with it on the R36 Ultra yet. ([Board #140](https://zyperos.com/board/140)) ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))
- **R36 Pro** (Not tried yet): it is built in, and nobody has played a PSP game with it on the R36 Pro yet. ([Board #140](https://zyperos.com/board/140)) ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))
- **RX6H** (Not tried yet): it is built in, and nobody has played a PSP game with it on the RX6H yet. ([Board #140](https://zyperos.com/board/140)) ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))
- **K36** (Not tried yet): it is built in, and nobody has played a PSP game with it on the K36 yet. ([Board #140](https://zyperos.com/board/140)) ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))
- **R36XX** (Not tried yet): it is built in, and nobody has played a PSP game with it on the R36XX yet. ([Board #140](https://zyperos.com/board/140)) ([pull request #1091](https://github.com/tarikbc/ZyperOS/pull/1091))

<details><summary>How the table knows</summary>

Yes where its image carries PanVK, Mesa's Vulkan driver, and the loader that finds it. The PSP's core draws with OpenGL ES everywhere else, and there too when Vulkan does not start.

- TrimUI Brick, TrimUI Brick Pro: its image does not carry PanVK, Mesa's Vulkan for the Mali-G31: no file of its config (`plastron/buildroot/configs/brick_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_MESA3D_PX2_PANVK`
- TrimUI Smart Pro: its image does not carry PanVK, Mesa's Vulkan for the Mali-G31: no file of its config (`plastron/buildroot/configs/smartpro_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_MESA3D_PX2_PANVK`
- Anbernic RG35XX SP: its image does not carry PanVK, Mesa's Vulkan for the Mali-G31: no file of its config (`plastron/buildroot/configs/rg35xxsp_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/zyperos/sharescreen.config`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32.config`, `plastron/buildroot/board/rg35xxsp/rg35xxsp.config`) sets `BR2_PACKAGE_MESA3D_PX2_PANVK`
- TrimUI Smart Pro S: its image does not carry PanVK, Mesa's Vulkan for the Mali-G31: no file of its config (`plastron/buildroot/configs/smartpros_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_MESA3D_PX2_PANVK`

</details>

### Album

- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has used it on a Smart Pro yet. ([Board #57](https://zyperos.com/board/57))
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has used it on an R36 Ultra X yet. ([Board #57](https://zyperos.com/board/57))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has used it on the R36 Ultra yet. ([Board #57](https://zyperos.com/board/57))
- **R36 Pro** (Not tried yet): it is built in, and nobody has used it on the R36 Pro yet. ([Board #57](https://zyperos.com/board/57))
- **RX6H** (Not tried yet): it is built in, and nobody has used it on the RX6H yet. ([Board #57](https://zyperos.com/board/57))
- **K36** (Not tried yet): it is built in, and nobody has used it on the K36 yet. ([Board #57](https://zyperos.com/board/57))
- **R36XX** (Not tried yet): it is built in, and nobody has used it on the R36XX yet. ([Board #57](https://zyperos.com/board/57))

<details><summary>How the table knows</summary>

Yes on every handheld: shared code, with nothing of the hardware in it.

</details>

### Album: Select Several, Sort By and slideshow music

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): it is the same on every handheld, and nobody has tried these on it yet. ([Board #638](https://zyperos.com/board/638))

<details><summary>How the table knows</summary>

Yes on every handheld: shared code, with nothing of the hardware in it. Select Several in Album's MENU, Sort By on Y, and music in the slideshow beside MP4's queue.

</details>

### Recording the whole screen

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): it is built in, and is off until a game is measured to keep its speed under it. ([Board #343](https://zyperos.com/board/343))

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_ZYCAP`: the home, the menus, heavier games and ports; and `rec_measured` says that a game was measured on that handheld to keep its speed under it.

- GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: it is in its image, and on in test versions alone: its profile's `rec_measured` has no `REC_SCREEN`, so nobody measured what it costs a game on it
- TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro: its panel is read by the CPU (src/zycap/fb/fbdev.c); it is in its image, and on in test versions alone: its profile's `rec_measured` has no `REC_SCREEN`, so nobody measured what it costs a game on it
- Anbernic RG35XX SP, TrimUI Smart Pro S: `zycap` reads its DRM display; it is in its image, and on in test versions alone: its profile's `rec_measured` has no `REC_SCREEN`, so nobody measured what it costs a game on it

</details>

### Clock screensaver

- **TrimUI Brick** (Not tried yet): it is built in, and nobody has seen it on a Brick yet. ([Board #403](https://zyperos.com/board/403))
- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has seen it on a Smart Pro yet. ([Board #403](https://zyperos.com/board/403))
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and nobody has seen it on an RG35XX SP yet. ([Board #403](https://zyperos.com/board/403))
- **BatleXP G350** (Not tried yet): it is built in, and nobody has seen it on a G350 yet. ([Board #403](https://zyperos.com/board/403))
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and nobody has seen it on a Smart Pro S yet. ([Board #403](https://zyperos.com/board/403))
- **R36S Plus** (Not tried yet): it is built in, and nobody has seen it on an R36S Plus yet. ([Board #403](https://zyperos.com/board/403))
- **R36H** (Not tried yet): it is built in, and nobody has seen it on an R36H yet. ([Board #403](https://zyperos.com/board/403))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has seen it on an RGB20S yet. ([Board #403](https://zyperos.com/board/403))
- **TrimUI Brick Pro** (Not tried yet): it is built in, and nobody has seen it on a Brick Pro yet. ([Board #403](https://zyperos.com/board/403))
- **R36H Pro Max** (Not tried yet): it is built in, and nobody has seen it on an R36H Pro Max yet. ([Board #403](https://zyperos.com/board/403))
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has seen it on an R36 Ultra X yet. ([Board #403](https://zyperos.com/board/403))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has seen it on the R36 Ultra yet. ([Board #403](https://zyperos.com/board/403))
- **R36 Pro** (Not tried yet): it is built in, and nobody has seen it on the R36 Pro yet. ([Board #403](https://zyperos.com/board/403))
- **RX6H** (Not tried yet): it is built in, and nobody has seen it on the RX6H yet. ([Board #403](https://zyperos.com/board/403))
- **K36** (Not tried yet): it is built in, and nobody has seen it on the K36 yet. ([Board #403](https://zyperos.com/board/403))
- **R36XX** (Not tried yet): it is built in, and nobody has seen it on the R36XX yet. ([Board #403](https://zyperos.com/board/403))

<details><summary>How the table knows</summary>

Yes on every handheld: shared code, with nothing of the hardware in it.

</details>

### Picture on a TV

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): it has no video output.
- **TrimUI Smart Pro S** (Not built yet): its USB-C port can carry a picture, and ZyperOS does not use it yet.
- **TrimUI Brick Pro** (Not built yet): its back USB-C port can carry a picture, and ZyperOS does not use it yet. ([Board #88](https://zyperos.com/board/88))

<details><summary>How the table knows</summary>

Yes where its device file moves the picture to a display that is plugged in (`plat_display_changed`).

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its device file moves the picture to no other display (`plat_display_changed`)
- TrimUI Smart Pro S: DisplayPort through its HUSB311 Type-C chip; its device file moves the picture to no other display (`plat_display_changed`)

</details>

### Russian language

Every handheld has it.

<details><summary>How the table knows</summary>

Yes on every handheld: the launcher's own. MENU, the tutorial and Zyper speak it, drawn in Inter, as Lexend has no Cyrillic (`design/fonts/ru-menu.ttf`).

</details>

### Music player

- **TrimUI Brick** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on a Brick yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **TrimUI Smart Pro** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on a Smart Pro yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **Anbernic RG35XX SP** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on an RG35XX SP yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **BatleXP G350** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on a G350 yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **TrimUI Smart Pro S** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on a Smart Pro S yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **R36S Plus** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on an R36S Plus yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **R36H** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on an R36H yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **Powkiddy RGB20S** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on an RGB20S yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **R36 Ultra X** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on an R36 Ultra X yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **R36 Ultra** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on the R36 Ultra yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **R36 Pro** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on the R36 Pro yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **RX6H** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on the RX6H yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **K36** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on the K36 yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))
- **R36XX** (Not tried yet): it is the same on every handheld, and nobody has opened its Library on the R36XX yet. ([Board #311](https://zyperos.com/board/311)) ([pull request #1121](https://github.com/tarikbc/ZyperOS/pull/1121))

<details><summary>How the table knows</summary>

Yes on every handheld: the launcher's own. MP4's Library with its artists, albums and playlists, lyrics and the Sleep Timer (`src/mp4index.c`).

</details>

### Shows and films in MP4

- **TrimUI Smart Pro** (Not tried yet): it is the same on every handheld, and nobody has played a show on a Smart Pro yet.
- **Anbernic RG35XX SP** (Not tried yet): it is the same on every handheld, and nobody has played a show on an RG35XX SP yet.
- **BatleXP G350** (Not tried yet): it is the same on every handheld, and nobody has played a show on a G350 yet.
- **TrimUI Smart Pro S** (Not tried yet): it is the same on every handheld, and nobody has played a show on a Smart Pro S yet.
- **R36S Plus** (Not tried yet): it is the same on every handheld, and nobody has played a show on an R36S Plus yet.
- **R36H** (Not tried yet): it is the same on every handheld, and nobody has played a show on an R36H yet.
- **Powkiddy RGB20S** (Not tried yet): it is the same on every handheld, and nobody has played a show on an RGB20S yet.
- **R36H Pro Max** (Not tried yet): it is the same on every handheld, and nobody has played a show on an R36H Pro Max yet.
- **R36 Ultra X** (Not tried yet): it is the same on every handheld, and nobody has played a show on an R36 Ultra X yet.
- **R36 Ultra** (Not tried yet): it is the same on every handheld, and nobody has played a show on the R36 Ultra yet.
- **R36 Pro** (Not tried yet): it is the same on every handheld, and nobody has played a show on the R36 Pro yet.
- **RX6H** (Not tried yet): it is the same on every handheld, and nobody has played a show on the RX6H yet.
- **K36** (Not tried yet): it is the same on every handheld, and nobody has played a show on the K36 yet.
- **R36XX** (Not tried yet): it is the same on every handheld, and nobody has played a show on the R36XX yet.

<details><summary>How the table knows</summary>

Yes on every handheld: the launcher's own. Videos/ as shows with their seasons, films and Continue Watching (`src/vidwatch.c`); the profile's `video_big` is the smallest video measured as too big for it.

</details>

### One video player in MP4 and Album

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): it is the same on every handheld, and nobody has tried the shared player on it yet. ([Board #637](https://zyperos.com/board/637)) ([pull request #1690](https://github.com/tarikbc/ZyperOS/pull/1690))

<details><summary>How the table knows</summary>

Yes on every handheld: the launcher's own. Both apps open it: rewind and fast forward on L2 and R2, and for recordings and clips one picture at a time and slow motion, a loop and the VHS Effect.

</details>

### Immich videos in the video player

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): nobody has played a video from an Immich server in the shared player on it yet. ([Board #637](https://zyperos.com/board/637))

<details><summary>How the table knows</summary>

Yes where it has Wi-Fi, built in or by an adapter (the profile's `wifi`): Album opens a video of your Immich server in the same player.

</details>

### Fast Forward Sound

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): listening through speed changes still needs a handheld test. ([Board #14](https://zyperos.com/board/14))

<details><summary>How the table knows</summary>

Diatom plays the samples a core supplies at the speed the game reaches.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: see `design/audio-testing.md`

</details>

### Rewind and Slow Motion

- **TrimUI Brick** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on a Brick yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **TrimUI Smart Pro** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on a Smart Pro yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **Anbernic RG35XX SP** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on an RG35XX SP yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **BatleXP G350** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on a G350 yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **TrimUI Smart Pro S** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on a Smart Pro S yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **R36H** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on an R36H yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **Powkiddy RGB20S** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on an RGB20S yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **TrimUI Brick Pro** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on a Brick Pro yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **R36H Pro Max** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on an R36H Pro Max yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **R36 Ultra X** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on an R36 Ultra X yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **R36 Ultra** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on the R36 Ultra yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **R36 Pro** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on the R36 Pro yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **RX6H** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on the RX6H yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **K36** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on the K36 yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))
- **R36XX** (Not tried yet): it is the same on every handheld, and nobody has tried a game with it on the R36XX yet. ([pull request #1665](https://github.com/tarikbc/ZyperOS/pull/1665))

<details><summary>How the table knows</summary>

Yes on every handheld: Diatom keeps the game's last moments in memory, and systems.cfg's `rewind|` lines say which systems rewind from the start. Not for a system whose cores draw with the GPU. X in a rewind keeps the last half minute as a clip, which Album plays in the same core, for each core that was measured to play it as it was (`diatom/src/clipcores.h`).

</details>

### Clips from a rewind

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): it is the same on every handheld, and nobody has saved and played a clip on it yet. ([Board #588](https://zyperos.com/board/588)) ([pull request #1690](https://github.com/tarikbc/ZyperOS/pull/1690))

<details><summary>How the table knows</summary>

Yes on every handheld: X while you hold Rewind saves the last 30 seconds, Album plays it and the game can be played on from any moment. Only with an emulator that was measured to play one back (`diatom/src/clipcores.h`).

</details>

### Game Volume

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): playing music and a game together still needs a handheld test. ([Board #126](https://zyperos.com/board/126))

<details><summary>How the table knows</summary>

A song and a game at once: Quick Settings has the game's level under the song when the launcher, Diatom and mp4d share one output.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: see `design/audio-testing.md`

</details>

### Speakers

Every handheld has it.

<details><summary>How the table knows</summary>

Mono where the profile's `speaker_mono` is true, else stereo; a mono case can have two speakers on the one path.

</details>

### Headphones noticed when they go in

- **R36S, R36H Pro Max** (No (hardware)): its jack gives no signal, so headphones play and no mark shows.
- **TrimUI Smart Pro S** (Not tried yet): nobody has plugged headphones into a Smart Pro S yet.
- **R36S Plus, R36H, Powkiddy RGB20S** (Not built yet): the R36S's card reads no jack, and nobody has looked whether this one gives a signal.
- **R36 Ultra X** (Not built yet): its jack gives a signal, and the R36S's card does not read it yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (Not built yet): the jack signal still needs confirmation and the launcher cannot show a headphone mark. ([Board #220](https://zyperos.com/board/220))
- **R36 Pro** (Not built yet): the jack signal still needs confirmation and the speaker stays on with headphones. ([Board #319](https://zyperos.com/board/319))
- **RX6H** (Not built yet): the sound switch can read the jack but the launcher cannot show a headphone mark yet. ([pull request #1557](https://github.com/tarikbc/ZyperOS/pull/1557))
- **K36** (Not built yet): the launcher cannot show a headphone mark and the jack signal needs a test. ([pull request #798](https://github.com/tarikbc/ZyperOS/pull/798))
- **R36XX** (Not built yet): the launcher cannot show a headphone mark and the jack signal needs a test. ([pull request #769](https://github.com/tarikbc/ZyperOS/pull/769))

<details><summary>How the table knows</summary>

Yes where its device file reads the jack (`RK_JACK`, `plat_headphones_present`): the headphones' mark and their own volume.

- R36S, R36H Pro Max: gpio2 PC6 reads high with a plug in and with none; `src/device/r36s.c` says `RK_JACK 0`
- TrimUI Smart Pro S: `smartpros.c` reads the jack (`RK_JACK 1`)
- R36S Plus, R36H, Powkiddy RGB20S, R36 Ultra X, R36 Ultra, R36 Pro, K36, R36XX: `src/device/r36s.c` says `RK_JACK 0`
- RX6H: The newer switch uses JACK_PROVEN for this board; `src/device/r36s.c` says `RK_JACK 0`

</details>

### Volume boost

- **R36S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (4 of 6 cells): four steps are as loud as its speaker goes and still sounds good.

<details><summary>How the table knows</summary>

The profile's `boost_vol_cells`, or every handheld's 6 where it gives none; Partly where it gives fewer.

- R36S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: Four of the boost's 3 dB cells: 12 dB over its top is test.7's first cell, as far as I want it (r36s_levels.h) (`src/device/r36s_profile.c`, `.boost_vol_cells`)

</details>

### Improved Speaker

- **GKD Pixel 2, TrimUI Brick, R36S, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not built yet): nobody has made a tuning for its speaker yet.

<details><summary>How the table knows</summary>

Yes where a tuning was made for its speaker (`res/speaker/<id>.tune`); Partly where its jack is not read, so headphones get the speaker's tuning too.

- GKD Pixel 2: docs/speaker-tuning.md says how one is made; no `res/speaker/pixel2.tune`
- TrimUI Brick: docs/speaker-tuning.md says how one is made; no `res/speaker/brick.tune`
- R36S: docs/speaker-tuning.md says how one is made; no `res/speaker/r36s.tune`
- BatleXP G350: docs/speaker-tuning.md says how one is made; no `res/speaker/g350.tune`
- TrimUI Smart Pro S: docs/speaker-tuning.md says how one is made; no `res/speaker/smartpros.tune`
- R36S Plus: docs/speaker-tuning.md says how one is made; no `res/speaker/r36splus.tune`
- R36H: docs/speaker-tuning.md says how one is made; no `res/speaker/r36h.tune`
- Powkiddy RGB20S: docs/speaker-tuning.md says how one is made; no `res/speaker/rgb20s.tune`
- TrimUI Brick Pro: docs/speaker-tuning.md says how one is made; no `res/speaker/brickpro.tune`
- R36H Pro Max: docs/speaker-tuning.md says how one is made; no `res/speaker/r36hpromax.tune`
- R36 Ultra X: docs/speaker-tuning.md says how one is made; no `res/speaker/r36ultrax.tune`
- R36 Ultra: docs/speaker-tuning.md says how one is made; no `res/speaker/r36ultra.tune`
- R36 Pro: docs/speaker-tuning.md says how one is made; no `res/speaker/r36pro.tune`
- RX6H: docs/speaker-tuning.md says how one is made; no `res/speaker/rx6h.tune`
- K36: docs/speaker-tuning.md says how one is made; no `res/speaker/k36.tune`
- R36XX: docs/speaker-tuning.md says how one is made; no `res/speaker/r36xx.tune`

</details>

### Equalizer over ports

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image carries zyperos-eq.

</details>

### Charge Limit

- **TrimUI Smart Pro** (Not tried yet): it works on the Brick, and nobody has seen it stop a charge on a Smart Pro yet.
- **R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): it charges through a chip of its own, which ZyperOS cannot stop.
- **Anbernic RG35XX SP, TrimUI Smart Pro S** (Not built yet): the driver of its charger cannot stop at a level yet.

<details><summary>How the table knows</summary>

Yes where its kernel's charger driver takes a limit (a patch adds `charge_control_end_threshold`), unless the profile's `no_charge_limit` is true (a charger the system cannot stop).

- TrimUI Smart Pro: its kernel has the Brick's charge limit (`0047-AXP2202-a-charge-limit.patch`)
- R36S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X: No Charge Limit: its DC port feeds a charger of its own, beside the RK817's, and no line in its stock tree turns it off. With a charger in, the RK817's charger says CHRG_OFF and its input reads 0 V while the battery's current stops being negative (test.8, 2026-11-30), so the RK817's limit holds nothing (docs/devices/r36s.md, "Charging") (`src/device/r36s_profile.c`, `.no_charge_limit`)
- Anbernic RG35XX SP: an AXP717; its charger's driver has no limit to set: no patch of its kernel adds `charge_control_end_threshold`
- BatleXP G350: No Charge Limit: proven on real hardware (2026-12-07) that charging goes through an external charger IC (dc-charger/online=1 while rk817-charger/online=0 and in=0 V), so RK817's charge-control threshold cannot stop charging (same hardware pattern as R36S). (`src/device/g350_profile.c`, `.no_charge_limit`)
- TrimUI Smart Pro S: its charger's driver has no limit to set: no patch of its kernel adds `charge_control_end_threshold`
- R36 Ultra: Only the R36S itself was measured at 90 C. (`src/device/r36ultra_profile.c`, `.no_charge_limit`)
- R36 Pro: Only the R36S itself was measured at 90 C. (`src/device/r36pro_profile.c`, `.no_charge_limit`)
- RX6H: Only the R36S itself was measured at 90 C. (`src/device/rx6h_profile.c`, `.no_charge_limit`)
- K36: Only the R36S itself was measured at 90 C. (`src/device/k36_profile.c`, `.no_charge_limit`)
- R36XX: Only the R36S itself was measured at 90 C. (`src/device/r36xx_profile.c`, `.no_charge_limit`)

</details>

### A full battery turns it off

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro** (No (by choice)): its power chip charges the battery, so it does not need this.
- **R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): nobody has seen one turn off after a full charge yet.
- **R36 Ultra X** (Not tried yet): nobody has seen one turn off after a full charge yet. ([Board #272](https://zyperos.com/board/272))

<details><summary>How the table knows</summary>

Yes where its charger is a chip of its own beside the power chip, which the handheld's draw keeps from ending the charge (`RK_DC_ENDS_OFF`): on the dark charging screen and the dark home, after ten minutes at the end of the charge.

- GKD Pixel 2: `plat_charge_over` is for a charger beside that chip (`src/device/pixel2.c`); `src/device/pixel2.c` says `RK_DC_ENDS_OFF 0`
- TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro: `plat_charge_over` is for a charger beside that chip (`src/device/pixel2.c`); its device file has no `plat_charge_over`
- R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S: docs/devices/r36s.md says not tried on a unit

</details>

### Saves before the battery cuts out

- **R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): the battery's level alone turns it off until somebody measures how low its battery really goes.

<details><summary>How the table knows</summary>

The profile's `batt_empty_mv`: under it, the launcher saves and powers off; No where it gives none.

- R36S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: the voltage where it cuts out under load; None until a real R36S's cutoff is measured: ROCKNIX's battery table for it (rk3326-gameconsole-r3xs.dtsi, the BSP's curve) puts 3.38 V at 20%, under the design minimum its trees give (3.50 V in its 20260901 release, 3.40 V since), so the Pixel 2's 3.45 V would power it off with a fifth of the battery left. The level's rule alone. (`src/device/r36s_profile.c`, `.batt_empty_mv`)
- Anbernic RG35XX SP: the voltage where it cuts out under load; None until a real SP's cutoff is measured: the level's rule alone (`src/device/rg35xxsp_profile.c`, `.batt_empty_mv`)
- BatleXP G350: the voltage where it cuts out under load; None until a real G350's battery cutoff is measured under load (`src/device/g350_profile.c`, `.batt_empty_mv`)

</details>

### LED Lights

- **R36S, R36S Plus, Powkiddy RGB20S** (4 of 6 parts): its one light shows charging, low battery and files moving, and cannot show levels.
- **Anbernic RG35XX SP, BatleXP G350** (No (hardware)): it has no lights that ZyperOS can set.
- **R36H** (Not tried yet (4 of 6 parts)): nobody has seen its light on yet.
- **R36H Pro Max** (Not tried yet (4 of 6 parts)): one light beside the glass in the maker's picture, not seen lit.
- **R36 Ultra X** (Not tried yet (4 of 6 parts)): nobody has said what its light shows yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (4 of 6 parts): the single light can show red, blue or off but cannot show a level. ([Board #220](https://zyperos.com/board/220))
- **R36 Pro, RX6H, K36, R36XX** (Not tried yet (4 of 6 parts)): a test must confirm the colors on the handheld.

<details><summary>How the table knows</summary>

The parts of MENU > LED Lights the profile's `side_lights` shows: Yes for all 6, Partly for some, No for none.

- R36S, R36S Plus, R36 Ultra, R36 Pro, RX6H, K36, R36XX: Its one light, red or green on one line (gpio2 PB5) and never dark, shows what a colour can say: the charging (red, green when full), the low battery's red flash, files moving and Done, the sparkle. Not Battery Level's four steps or the volume's eight (docs/devices/r36s.md, "The light") (`src/device/r36s_profile.c`, `.side_lights`)
- Anbernic RG35XX SP: its profile leaves `side_lights` off (no lights of its own)
- BatleXP G350: No side LEDs on the G350: hide MENU > Side Lights (`src/device/g350_profile.c`, `.side_lights`)
- R36H: `side_lights` in `r36h_profile.c`; The V21's tree has the R36S V21's light line (the BSP charger's bat_low_gpio, gpio2 PB5); the V20's has none, as the R36S V12's. Not yet seen lit on an R36H (`src/device/r36h_profile.c`, `.side_lights`)
- Powkiddy RGB20S: One light, on the R36S's line (gpio2 PB5): its tree keeps that one and deletes the other, as it has only the one (`src/device/rgb20s_profile.c`, `.side_lights`)
- R36H Pro Max: The R36S's light line; its case has one light beside the glass. Its colours are not reported yet (`src/device/r36hpromax_profile.c`, `.side_lights`)
- R36 Ultra X: One card slot, on its right side: the lines the R36S has TF2 on are its Wi-Fi chip's here (its overlay's sdio) (`src/device/r36ultrax_profile.c`, `.side_lights`)

</details>

### LED Lights' Color

- **GKD Pixel 2, Anbernic RG35XX SP, BatleXP G350** (No (hardware)): it has no lights of more than one color that ZyperOS can set.
- **TrimUI Brick** (No zones): all its lights have one color together, until somebody says which light is where.
- **R36S, R36S Plus, Powkiddy RGB20S** (One light, two colors): it has one light, red or green. ([Board #275](https://zyperos.com/board/275)) ([pull request #1260](https://github.com/tarikbc/ZyperOS/pull/1260))
- **R36H** (Not tried yet (One light, two colors)): nobody has seen its light on yet.
- **R36H Pro Max** (Not tried yet (One light, two colors)): not seen lit on one.
- **R36 Ultra X** (Not tried yet (One light, two colors)): nobody has said what its light shows yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra** (One light, two colors): the single light can show red, blue or off but cannot show a level. ([Board #220](https://zyperos.com/board/220))
- **R36 Pro, RX6H, K36, R36XX** (Not tried yet (One light, two colors)): a test must confirm the colors on the handheld.

<details><summary>How the table knows</summary>

Yes where the profile's `rgb_lights` is true, with the zones of its `light_zones`; Partly where it names no zones, or where its one light has two colors (`one_light`).

- GKD Pixel 2, Anbernic RG35XX SP, BatleXP G350: its profile leaves `rgb_lights` off (its lights are not RGB)
- TrimUI Brick: RGB, with Color, Effect and Brightness at rest; no zones, since which LED is where is not seen on a unit yet (`src/device/brick_profile.c`, `.rgb_lights`)
- R36S, R36S Plus: its two LEDs share one line, so one of them is always lit; on its clone boards whose light can go dark, Color has Off too: the board's own tree says which, two board types were seen dark on units, and the others are from their stock files alone; ...on one LED of two colours: LED Lights' Color where its tree names them (`src/device/r36s_profile.c`, `.one_light`)
- R36H: `one_light` in `r36h_profile.c`; The V21's tree has the R36S V21's light line (the BSP charger's bat_low_gpio, gpio2 PB5); the V20's has none, as the R36S V12's. Not yet seen lit on an R36H (`src/device/r36h_profile.c`, `.one_light`)
- Powkiddy RGB20S: its two LEDs share one line, so one of them is always lit; on its clone boards whose light can go dark, Color has Off too: the board's own tree says which, two board types were seen dark on units, and the others are from their stock files alone; One light, on the R36S's line (gpio2 PB5): its tree keeps that one and deletes the other, as it has only the one (`src/device/rgb20s_profile.c`, `.one_light`)
- R36H Pro Max: The R36S's light line; its case has one light beside the glass. Its colours are not reported yet (`src/device/r36hpromax_profile.c`, `.one_light`)
- R36 Ultra X: One card slot, on its right side: the lines the R36S has TF2 on are its Wi-Fi chip's here (its overlay's sdio) (`src/device/r36ultrax_profile.c`, `.one_light`)
- R36 Ultra, R36 Pro, RX6H, K36, R36XX: ...on one LED of two colours: LED Lights' Color where its tree names them (`src/device/r36s_profile.c`, `.one_light`)

</details>

### Hardware watchdog

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image carries hwdog.

</details>

### A kernel that starts sooner

- **BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): it is in its image, and nobody has started one with it yet. ([Board #353](https://zyperos.com/board/353))

<details><summary>How the table knows</summary>

Yes where its image carries the kernel compressed, about half as large: U-Boot reads it from the card in less time.

- BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: the R36S's kernel and the same U-Boot

</details>

### The last home first at a start

- **TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): its first program is made for the R36S and the GKD Pixel 2 so far, and each handheld needs its own picture and power chip in it.
- **R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): it is in the R36S's image, which it runs, and nobody has tried it on one yet.

<details><summary>How the table knows</summary>

Yes where its image carries zystart: after a normal power-off, the home as it was last is on the screen while the system still starts.

- TrimUI Brick, TrimUI Brick Pro: its image does not carry zystart: no file of its config (`plastron/buildroot/configs/brick_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_ZYSTART`
- TrimUI Smart Pro: its image does not carry zystart: no file of its config (`plastron/buildroot/configs/smartpro_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_ZYSTART`
- Anbernic RG35XX SP: its image does not carry zystart: no file of its config (`plastron/buildroot/configs/rg35xxsp_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/zyperos/sharescreen.config`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32.config`, `plastron/buildroot/board/rg35xxsp/rg35xxsp.config`) sets `BR2_PACKAGE_ZYSTART`
- BatleXP G350: its image does not carry zystart: no file of its config (`plastron/buildroot/configs/g350_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/zyperos/usb-radio.config`, `plastron/buildroot/board/zyperos/sharescreen.config`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32.config`, `plastron/buildroot/board/g350/g350.config`) sets `BR2_PACKAGE_ZYSTART`
- TrimUI Smart Pro S: its image does not carry zystart: no file of its config (`plastron/buildroot/configs/smartpros_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_ZYSTART`

</details>

### A loader that starts sooner

- **GKD Pixel 2, BatleXP G350** (Not built yet): its second loader is made for the R36S so far, and each chip and memory needs its own.
- **TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): its second loader is made for the R36S so far, and this chip has another first loader.
- **R36S, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (With DDR3 memory): it is made for the RK3326 with DDR3, and a board of the family with another chip or memory (the R36 Ultra X) keeps the first loader.
- **R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max** (With DDR3 memory): it is for its boards with DDR3 memory, as in the R36S's image, which it runs.

<details><summary>How the table knows</summary>

Yes where a second loader beside today's starts the kernel, on the chip and memory it was built for.

- GKD Pixel 2: its image does not carry quickload: no file of its config (`plastron/buildroot/configs/px2_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/zyperos/usb-radio.config`, `plastron/buildroot/board/zyperos/sharescreen.config`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32.config`, `plastron/buildroot/board/px2/zystart.config`) sets `BR2_PACKAGE_QUICKLOAD`
- TrimUI Brick, TrimUI Brick Pro: its image does not carry quickload: no file of its config (`plastron/buildroot/configs/brick_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_QUICKLOAD`
- TrimUI Smart Pro: its image does not carry quickload: no file of its config (`plastron/buildroot/configs/smartpro_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_QUICKLOAD`
- R36S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: quickload asks the chip for an RK3326 with DDR3 (`chip`), and its line `BOARDS` has all
- Anbernic RG35XX SP: its image does not carry quickload: no file of its config (`plastron/buildroot/configs/rg35xxsp_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/zyperos/sharescreen.config`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32.config`, `plastron/buildroot/board/rg35xxsp/rg35xxsp.config`) sets `BR2_PACKAGE_QUICKLOAD`
- BatleXP G350: its image does not carry quickload: no file of its config (`plastron/buildroot/configs/g350_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/zyperos/usb-radio.config`, `plastron/buildroot/board/zyperos/sharescreen.config`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32.config`, `plastron/buildroot/board/g350/g350.config`) sets `BR2_PACKAGE_QUICKLOAD`
- TrimUI Smart Pro S: its image does not carry quickload: no file of its config (`plastron/buildroot/configs/smartpros_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_QUICKLOAD`

</details>

### How long POWER is held to turn it on

- **TrimUI Brick** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on a Brick yet. ([Board #345](https://zyperos.com/board/345))
- **TrimUI Smart Pro** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on a Smart Pro yet. ([Board #345](https://zyperos.com/board/345))
- **Anbernic RG35XX SP** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on an RG35XX SP yet. ([Board #345](https://zyperos.com/board/345))
- **BatleXP G350** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on a G350 yet. ([Board #345](https://zyperos.com/board/345))
- **TrimUI Smart Pro S** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on a Smart Pro S yet. ([Board #345](https://zyperos.com/board/345))
- **R36S Plus** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an R36S Plus yet. ([Board #345](https://zyperos.com/board/345))
- **R36H** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an R36H yet. ([Board #345](https://zyperos.com/board/345))
- **Powkiddy RGB20S** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an RGB20S yet. ([Board #345](https://zyperos.com/board/345))
- **TrimUI Brick Pro** (Not tried yet (0.1 to 2.0 s)): nobody has tried the times on a Brick Pro yet. ([Board #345](https://zyperos.com/board/345))
- **R36 Ultra X** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on an R36 Ultra X yet. ([Board #345](https://zyperos.com/board/345))
- **R36 Ultra** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on the R36 Ultra yet. ([Board #345](https://zyperos.com/board/345))
- **R36 Pro** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on the R36 Pro yet. ([Board #345](https://zyperos.com/board/345))
- **RX6H** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on the RX6H yet. ([Board #345](https://zyperos.com/board/345))
- **K36** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on the K36 yet. ([Board #345](https://zyperos.com/board/345))
- **R36XX** (Not tried yet (0.1 to 0.5 s)): it works on the R36S, and nobody has tried it on the R36XX yet. ([Board #345](https://zyperos.com/board/345))

<details><summary>How the table knows</summary>

The times of the power chip the profile's `pwron` names: MENU > Power Button > Turn On.

- TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, TrimUI Smart Pro S, TrimUI Brick Pro: from its chip's datasheet

</details>

### Safe power off from a freeze

- **GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not built yet): holding POWER in a freeze cuts the power without saving the card first.
- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not tried yet (Held 6 s)): nobody has held POWER through a freeze on one yet. ([Board #250](https://zyperos.com/board/250))

<details><summary>How the table knows</summary>

Yes where its inittab gives hwdog `-p`: POWER held that long saves the card and turns it off, before the power chip cuts the power itself.

- GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: how long its power chip takes to cut it is to be read first; its inittab gives `hwdog` no `-p`

</details>

### Temperature

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile names its `thermal_zones`.

</details>

### Slow Down At

- **TrimUI Brick** (Not tried yet (63 C)): the menu has 58 and 63 degrees, and nobody has picked one on a Brick yet. ([pull request #1351](https://github.com/tarikbc/ZyperOS/pull/1351))
- **TrimUI Smart Pro** (Not tried yet (80 C)): the menu has 70, 75 and 80 degrees, and nobody has picked one on a Smart Pro yet. ([pull request #1351](https://github.com/tarikbc/ZyperOS/pull/1351))
- **Anbernic RG35XX SP** (Not built yet): it slows down when it is hot at a heat of its own, which no menu row moves yet.
- **TrimUI Smart Pro S** (Not tried yet (70 C)): the menu has 60, 65 and 70 degrees, and nobody has picked one on a Smart Pro S yet. ([pull request #1351](https://github.com/tarikbc/ZyperOS/pull/1351))
- **TrimUI Brick Pro** (Not tried yet (63 C)): the menu has 58 and 63 degrees, and nobody has picked one on a Brick Pro yet. ([pull request #1351](https://github.com/tarikbc/ZyperOS/pull/1351))

<details><summary>How the table knows</summary>

Yes where the profile's `throttle` names its kernel's trip; the cell is where it stands on a new card. Its choices go up from there on an RK3326, and down on a TrimUI handheld, where "Getting hot" stays at its own degrees.

- Anbernic RG35XX SP: its kernel's trips are at other degrees than the RK3326's; its profile's `throttle` is left out: its kernel's own trips stay as they are

</details>

### Sleep

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (by choice)): Auto Off and POWER turn it off, and the next start comes back to the game.

<details><summary>How the table knows</summary>

Yes where the launcher suspends the system (`/sys/power/state`).

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: nothing in the launcher suspends the system

</details>

### Zyper's bubble after a restart opens Report a Bug

Every handheld has it.

<details><summary>How the table knows</summary>

Yes on every handheld: the launcher's own. Zyper says the last start's restart on the home, and X opens Report a Bug (`tools/restartkey-check.py` walks it).

</details>

### Closing the lid

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): it has no lid.
- **Anbernic RG35XX SP** (Not tried yet): its sleep and its wake have not been tried on one yet.

<details><summary>How the table knows</summary>

Yes where its device file reads its lid's switch (`SW_LID`).

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, R36S, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its device file reads no lid switch (`SW_LID`)

</details>

### A card without its closed files says what to do

- **GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): its card has no closed files, which only the TrimUI handhelds need.

<details><summary>How the table knows</summary>

Yes where its card needs closed files (`closed` in the installers' data) and its image's boot screen carries the picture for a card without them (`closed-missing.bin` under `package/splash`).

- GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its card has no closed files (`closed` in the installers' data, `make installer-data`)

</details>

### Second card slot

- **GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro, R36 Ultra X, R36 Ultra, RX6H** (No (hardware)): it has one card slot.
- **Powkiddy RGB20S** (Not tried yet (TF2)): nobody has tried a card in it yet.
- **R36H Pro Max** (Not tried yet (TF2)): no card has been tried in it.

<details><summary>How the table knows</summary>

The second slot's name where the profile's `card_slots` is 2.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro, R36 Ultra X, R36 Ultra, RX6H: one card slot (its profile's `card_slots`)
- Powkiddy RGB20S: `card_slots` is 2 in `rgb20s_profile.c`, and `cardslot` is in the R36S's image, which it runs

</details>

### Search page and All Games

- **GKD Pixel 2** (Not tried yet): it is the same on every handheld, and nobody has opened it on a Pixel 2 yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **TrimUI Brick** (Not tried yet): it is the same on every handheld, and nobody has opened it on a Brick yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **TrimUI Smart Pro** (Not tried yet): it is the same on every handheld, and nobody has opened it on a Smart Pro yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **R36S** (Not tried yet): it is the same on every handheld, and nobody has opened it on an R36S yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **Anbernic RG35XX SP** (Not tried yet): it is the same on every handheld, and nobody has opened it on an RG35XX SP yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **BatleXP G350** (Not tried yet): it is the same on every handheld, and nobody has opened it on a G350 yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **TrimUI Smart Pro S** (Not tried yet): it is the same on every handheld, and nobody has opened it on a Smart Pro S yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **R36S Plus** (Not tried yet): it is the same on every handheld, and nobody has opened it on an R36S Plus yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **R36H** (Not tried yet): it is the same on every handheld, and nobody has opened it on an R36H yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **Powkiddy RGB20S** (Not tried yet): it is the same on every handheld, and nobody has opened it on an RGB20S yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **TrimUI Brick Pro** (Not tried yet): it is the same on every handheld, and nobody has opened it on a Brick Pro yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **R36 Ultra X** (Not tried yet): it is the same on every handheld, and nobody has opened it on an R36 Ultra X yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **R36 Ultra** (Not tried yet): it is the same on every handheld, and nobody has opened it on the R36 Ultra yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **R36 Pro** (Not tried yet): it is the same on every handheld, and nobody has opened it on the R36 Pro yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **RX6H** (Not tried yet): it is the same on every handheld, and nobody has opened it on the RX6H yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **K36** (Not tried yet): it is the same on every handheld, and nobody has opened it on the K36 yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))
- **R36XX** (Not tried yet): it is the same on every handheld, and nobody has opened it on the R36XX yet. ([Board #27](https://zyperos.com/board/27)) ([Board #90](https://zyperos.com/board/90)) ([pull request #1111](https://github.com/tarikbc/ZyperOS/pull/1111))

<details><summary>How the table knows</summary>

Yes on every handheld: the launcher's own. All Games as a shelf of every system's games, and a Search page with covers (`src/search_page.c`).

</details>

### Free games on a new card

- **GKD Pixel 2** (Not tried yet): nobody has started a new card with them on a Pixel 2 yet. ([Board #292](https://zyperos.com/board/292))
- **TrimUI Brick** (Not tried yet): nobody has started a new card with them on a Brick yet. ([Board #292](https://zyperos.com/board/292))
- **TrimUI Smart Pro** (Not tried yet): nobody has started a new card with them on a Smart Pro yet. ([Board #292](https://zyperos.com/board/292))
- **R36S** (Not tried yet): nobody has started a new card with them on an R36S yet. ([Board #292](https://zyperos.com/board/292))
- **Anbernic RG35XX SP** (Not tried yet): nobody has started a new card with them on an RG35XX SP yet. ([Board #292](https://zyperos.com/board/292))
- **BatleXP G350** (Not tried yet): nobody has started a new card with them on a G350 yet. ([Board #292](https://zyperos.com/board/292))
- **TrimUI Smart Pro S** (Not tried yet): nobody has started a new card with them on a Smart Pro S yet. ([Board #292](https://zyperos.com/board/292))
- **R36S Plus** (Not tried yet): nobody has started a new card with them on an R36S Plus yet. ([Board #292](https://zyperos.com/board/292))
- **R36H** (Not tried yet): nobody has started a new card with them on an R36H yet. ([Board #292](https://zyperos.com/board/292))
- **Powkiddy RGB20S** (Not tried yet): nobody has started a new card with them on an RGB20S yet. ([Board #292](https://zyperos.com/board/292))
- **TrimUI Brick Pro** (Not tried yet): nobody has started a new card with them on a Brick Pro yet. ([Board #292](https://zyperos.com/board/292))
- **R36H Pro Max** (Not tried yet): nobody has started a new card with them on an R36H Pro Max yet. ([Board #292](https://zyperos.com/board/292))
- **R36 Ultra X** (Not tried yet): nobody has started a new card with them on an R36 Ultra X yet. ([Board #292](https://zyperos.com/board/292))
- **R36 Ultra** (Not tried yet): nobody has started a new card with them on the R36 Ultra yet. ([Board #292](https://zyperos.com/board/292))
- **R36 Pro** (Not tried yet): nobody has started a new card with them on the R36 Pro yet. ([Board #292](https://zyperos.com/board/292))
- **RX6H** (Not tried yet): nobody has started a new card with them on the RX6H yet. ([Board #292](https://zyperos.com/board/292))
- **K36** (Not tried yet): nobody has started a new card with them on the K36 yet. ([Board #292](https://zyperos.com/board/292))
- **R36XX** (Not tried yet): nobody has started a new card with them on the R36XX yet. ([Board #292](https://zyperos.com/board/292))

<details><summary>How the table knows</summary>

Yes where its card's image has them in the second system slot (`starter.squashfs` in its board's `genimage.cfg`): a new card's first start copies them to the games partition (`res/starter/games.txt`).

</details>

### Beehive packs

- **GKD Pixel 2** (Not tried yet): it is the same on every handheld, and nobody has played a pack on a Pixel 2 yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **TrimUI Brick** (Not tried yet): it is the same on every handheld, and nobody has played a pack on a Brick yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **TrimUI Smart Pro** (Not tried yet): it is the same on every handheld, and nobody has played a pack on a Smart Pro yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **R36S** (Not tried yet): it is the same on every handheld, and nobody has played a pack on an R36S yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **Anbernic RG35XX SP** (Not tried yet): it is the same on every handheld, and nobody has played a pack on an RG35XX SP yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **BatleXP G350** (Not tried yet): it is the same on every handheld, and nobody has played a pack on a G350 yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **TrimUI Smart Pro S** (Not tried yet): it is the same on every handheld, and nobody has played a pack on a Smart Pro S yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **R36S Plus** (Not tried yet): a Saturn pack played on an R36 Plus with builds of the cores that its author made, and nobody has played one with the cores on the card yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **R36H** (Not tried yet): it is the same on every handheld, and nobody has played a pack on an R36H yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **Powkiddy RGB20S** (Not tried yet): it is the same on every handheld, and nobody has played a pack on an RGB20S yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **TrimUI Brick Pro** (Not tried yet): it is the same on every handheld, and nobody has played a pack on a Brick Pro yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **R36H Pro Max** (Not tried yet): it is the same on every handheld, and nobody has played a pack on an R36H Pro Max yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **R36 Ultra X** (Not tried yet): it is the same on every handheld, and nobody has played a pack on an R36 Ultra X yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **R36 Ultra** (Not tried yet): it is the same on every handheld, and nobody has played a pack on the R36 Ultra yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **R36 Pro** (Not tried yet): it is the same on every handheld, and nobody has played a pack on the R36 Pro yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **RX6H** (Not tried yet): it is the same on every handheld, and nobody has played a pack on the RX6H yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **K36** (Not tried yet): it is the same on every handheld, and nobody has played a pack on the K36 yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))
- **R36XX** (Not tried yet): it is the same on every handheld, and nobody has played a pack on the R36XX yet. ([Board #435](https://zyperos.com/board/435)) ([pull request #860](https://github.com/tarikbc/ZyperOS/pull/860))

<details><summary>How the table knows</summary>

Yes on every handheld: the four Beehive cores and the `beehive` packer go on every card (`mk/payload.sh`), and five shelves start a `.hive` on them (`config/systems.cfg`).

</details>

### MSX2 cartridges start with no BIOS brought

- **GKD Pixel 2** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on a Pixel 2 yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **TrimUI Brick** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on a Brick yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **TrimUI Smart Pro** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on a Smart Pro yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **R36S** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on an R36S yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **Anbernic RG35XX SP** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on an RG35XX SP yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **BatleXP G350** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on a G350 yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **TrimUI Smart Pro S** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on a Smart Pro S yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **R36S Plus** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on an R36S Plus yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **R36H** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on an R36H yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **Powkiddy RGB20S** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on an RGB20S yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **TrimUI Brick Pro** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on a Brick Pro yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **R36H Pro Max** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on an R36H Pro Max yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **R36 Ultra X** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on an R36 Ultra X yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **R36 Ultra** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on the R36 Ultra yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **R36 Pro** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on the R36 Pro yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **RX6H** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on the RX6H yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **K36** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on the K36 yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))
- **R36XX** (Not tried yet): its card has the free BIOS, and nobody has started a cartridge with it on the R36XX yet. ([Board #316](https://zyperos.com/board/316)) ([pull request #1174](https://github.com/tarikbc/ZyperOS/pull/1174))

<details><summary>How the table knows</summary>

Yes on every handheld: the payload has blueMSX's three C-BIOS machines beside its core (`mk/payload.sh`), and `launch.sh` copies them into Bios.

</details>

### PortMaster ports

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image's build carries PortMaster (`DEV_HELPER_PORTS`) and portkeys over a port (`DEV_HELPER_PORTKEYS`).

</details>

### Rumble in ports

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not tried yet): it rumbles in games, and nobody has said yet that it does in a port. ([Board #128](https://zyperos.com/board/128)) ([pull request #1168](https://github.com/tarikbc/ZyperOS/pull/1168))
- **R36S, R36S Plus** (Not tried yet): a motor its owner adds is on its pad, and nobody has said yet that it rumbles in a port.
- **Anbernic RG35XX SP** (Not tried yet): nobody has felt it on an RG35XX SP yet. ([Board #117](https://zyperos.com/board/117)) ([pull request #1593](https://github.com/tarikbc/ZyperOS/pull/1593))
- **BatleXP G350, Powkiddy RGB20S** (Not tried yet): it rumbles in games, and nobody has said yet that it does in a port.
- **R36H** (No (hardware)): it has no motor.
- **R36H Pro Max** (Not tried yet): its board has a motor's line, and nothing shook on the one unit tried: whether it has a motor is not known.
- **R36 Ultra X** (Not built yet): its board has a line for a motor, and ZyperOS does not drive it yet. ([Board #272](https://zyperos.com/board/272))
- **R36 Ultra, R36 Pro, RX6H, K36, R36XX** (No (hardware)): the board has no motor for ZyperOS to drive.

<details><summary>How the table knows</summary>

Yes where it runs ports and the profile's `rumble` is true, or its owner can add a motor: a port plays on portkeys' copy of the pad, which has the motor (`tools/pkcopy.c`).

- TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro: on portkeys' copy of the pad (`tools/pkcopy.c`), by PH3, its motor's line
- R36S, R36S Plus: the pad's driver offers rumble to a port (`FF_RUMBLE`, `5-rocknix-joypad.patch`), on the motor of `board-motor.dts`
- Anbernic RG35XX SP, BatleXP G350: the pad's driver offers rumble to a port (`FF_RUMBLE`, `5-rocknix-joypad.patch`), on the motor its tree names
- TrimUI Smart Pro S: on portkeys' copy of the pad (`tools/pkcopy.c`), by its `pwm-vibrator`
- R36H, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its profile's `rumble` is off
- Powkiddy RGB20S: the pad's driver offers rumble to a port (`FF_RUMBLE`, `5-rocknix-joypad.patch`), on the motor of `board-rgb20s.dts`

</details>

### 32-bit ports

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not tried yet): nobody has said yet how a 32-bit port runs on it. ([Board #81](https://zyperos.com/board/81))

<details><summary>How the table knows</summary>

Yes where its image carries the 32-bit libraries (`lib32`).

- TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro: its image has the libraries (`ports-lib32gl.config`), which draw through `gl32/`

</details>

### Desktop OpenGL for ports

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): the driver of its graphics chip is its maker's, which has no desktop OpenGL.
- **Anbernic RG35XX SP** (Not tried yet): nobody has played a port that needs it on an RG35XX SP yet. ([Board #117](https://zyperos.com/board/117))

<details><summary>How the table knows</summary>

Yes where it runs ports and its image carries libglvnd, which gives a port Mesa's desktop OpenGL.

- TrimUI Brick, TrimUI Brick Pro: its image does not carry libglvnd, desktop OpenGL's library: no file of its config (`plastron/buildroot/configs/brick_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_LIBGLVND`
- TrimUI Smart Pro: its image does not carry libglvnd, desktop OpenGL's library: no file of its config (`plastron/buildroot/configs/smartpro_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_LIBGLVND`
- Anbernic RG35XX SP: libglvnd is in its image
- TrimUI Smart Pro S: its image does not carry libglvnd, desktop OpenGL's library: no file of its config (`plastron/buildroot/configs/smartpros_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_LIBGLVND`

</details>

### Vulkan for ports

- **GKD Pixel 2** (Not tried yet): it drew two games with the part put in by hand, and nobody has picked it from the menu yet.
- **TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro** (Not built yet): the graphics driver of its chip's maker has no Vulkan. ([Board #95](https://zyperos.com/board/95))
- **R36S** (Not tried yet): it drew three games with the parts put in by hand, and nobody has picked it from the menu yet.
- **Anbernic RG35XX SP** (Not built yet): its image does not have the parts that these ports draw with.
- **BatleXP G350** (Not tried yet): nobody has started a port with it on a G350 yet.
- **TrimUI Smart Pro S** (Not tried yet (Games made with FNA)): nobody has started a game made with FNA with it on a Smart Pro S yet. ([Board #95](https://zyperos.com/board/95))
- **R36S Plus** (Not tried yet): nobody has started a port with it on an R36S Plus yet.
- **R36H** (Not tried yet): nobody has started a port with it on an R36H yet.
- **Powkiddy RGB20S** (Not tried yet): nobody has started a port with it on an RGB20S yet.
- **R36H Pro Max** (Not tried yet): nobody has started a port with it on an R36H Pro Max yet.
- **R36 Ultra X** (Not tried yet): nobody has started a port with it on an R36 Ultra X yet.
- **R36 Ultra** (Not tried yet): nobody has started a port with it on the R36 Ultra yet.
- **R36 Pro** (Not tried yet): nobody has started a port with it on the R36 Pro yet.
- **RX6H** (Not tried yet): nobody has started a port with it on the RX6H yet.
- **K36** (Not tried yet): nobody has started a port with it on the K36 yet.
- **R36XX** (Not tried yet): nobody has started a port with it on the R36XX yet.

<details><summary>How the table knows</summary>

Yes where it runs ports and its image carries ZyperOS's FNA3D, which draws a port made with FNA with Vulkan when the player picks it on the port's details, and the second Mesa (`package/mesa3d-vulkan`), which does it for the others. Partly where its Vulkan driver is its GPU maker's: FNA3D draws with that one.

- GKD Pixel 2: FNA3D (`BR2_PACKAGE_FNA3D=y`) and the second Mesa (`BR2_PACKAGE_MESA3D_VULKAN=y`) are in its image, and a start with no picture goes back to OpenGL
- TrimUI Brick, TrimUI Brick Pro: `package/pvr-ge8300` installs no Vulkan library and no loader file; its image does not carry ZyperOS's FNA3D: no file of its config (`plastron/buildroot/configs/brick_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_FNA3D`
- TrimUI Smart Pro: `package/pvr-ge8300` installs no Vulkan library and no loader file; its image does not carry ZyperOS's FNA3D: no file of its config (`plastron/buildroot/configs/smartpro_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_FNA3D`
- R36S, BatleXP G350: `BR2_PACKAGE_FNA3D=y` and `BR2_PACKAGE_MESA3D_VULKAN=y` in its image's defconfig
- Anbernic RG35XX SP: `BR2_PACKAGE_FNA3D` and `BR2_PACKAGE_MESA3D_VULKAN`, and a Vulkan driver for its graphics chip; its image does not carry ZyperOS's FNA3D: no file of its config (`plastron/buildroot/configs/rg35xxsp_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/zyperos/sharescreen.config`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32.config`, `plastron/buildroot/board/rg35xxsp/rg35xxsp.config`) sets `BR2_PACKAGE_FNA3D`
- TrimUI Smart Pro S: `BR2_PACKAGE_FNA3D=y` and `BR2_PACKAGE_VULKAN_LOADER=y` in its image's defconfig, over the Vulkan half of the maker's driver; the second Mesa (`package/mesa3d-vulkan`), for the other ports, needs the open kernel driver of its GPU
- R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X: both parts are in the R36S's image, which it runs
- R36 Ultra, R36 Pro, RX6H, K36, R36XX: the R36S image includes both FNA3D and Vulkan for other ports

</details>

### App store

- **GKD Pixel 2** (Not tried yet): it opens every app, and nobody has run Limit Test on a Pixel 2 yet. ([Board #124](https://zyperos.com/board/124)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Brick** (Not tried yet): it opens every app, and nobody has run Limit Test on a Brick yet. ([Board #124](https://zyperos.com/board/124)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Smart Pro** (Not tried yet): it opens every app, and nobody has run Limit Test on a Smart Pro yet. ([Board #124](https://zyperos.com/board/124)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **Anbernic RG35XX SP** (Not tried yet): it opens every app, and nobody has run Limit Test on an RG35XX SP yet. ([Board #124](https://zyperos.com/board/124)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **BatleXP G350** (Not tried yet): it opens every app, and nobody has run Limit Test on a G350 yet. ([Board #124](https://zyperos.com/board/124)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Smart Pro S** (Not tried yet): it opens every app, and nobody has run Limit Test on a Smart Pro S yet. ([Board #124](https://zyperos.com/board/124)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_STORE` and it starts apps: `HAS_APPS=1` in its device.sh, and `APPS_OPEN=1`, which opens every app in a release too. Not tried yet until Limit Test passed on one.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S: `zyapp` and `zystore` are in its image, and its kernel states level 1

</details>

### Files, with its text editor

- **GKD Pixel 2** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on a Pixel 2. ([Board #22](https://zyperos.com/board/22)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Brick** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on a Brick. ([Board #22](https://zyperos.com/board/22)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Smart Pro** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on a Smart Pro. ([Board #22](https://zyperos.com/board/22)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **Anbernic RG35XX SP** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on an RG35XX SP. ([Board #22](https://zyperos.com/board/22)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))

<details><summary>How the table knows</summary>

Yes where it starts apps, as for the App store: Files is one.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP: `zyapp` is in its image

</details>

### Book reader

- **GKD Pixel 2** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on a Pixel 2. ([Board #253](https://zyperos.com/board/253)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Brick** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on a Brick. ([Board #253](https://zyperos.com/board/253)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Smart Pro** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on a Smart Pro. ([Board #253](https://zyperos.com/board/253)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **Anbernic RG35XX SP** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on an RG35XX SP. ([Board #253](https://zyperos.com/board/253)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **BatleXP G350** (Not tried yet): it is an app of the store, and nobody has said yet that it opens on a G350. ([Board #253](https://zyperos.com/board/253)) ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))

<details><summary>How the table knows</summary>

Yes where it starts apps, as for the App store: Books is one.

- GKD Pixel 2, TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, BatleXP G350: `zyapp` is in its image

</details>

### Music beside apps

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not tried yet): MP4 stops as an app starts there, until somebody has heard a song and an app together on it.

<details><summary>How the table knows</summary>

Yes where it starts apps and its device.sh says `APP_MIX=1`: MP4 plays on while an app is open, and the app is heard as Game Volume says, as over a port. Anywhere else MP4 ends as an app starts.

- TrimUI Brick, TrimUI Brick Pro: MP4 ends as an app starts, which has the sound card for itself: nobody heard the two together on it yet (no `APP_MIX=1` in `sd/brick/device.sh`)
- TrimUI Smart Pro: MP4 ends as an app starts, which has the sound card for itself: nobody heard the two together on it yet (no `APP_MIX=1` in `sd/smartpro/device.sh`)
- TrimUI Smart Pro S: MP4 ends as an app starts, which has the sound card for itself: nobody heard the two together on it yet (no `APP_MIX=1` in `sd/smartpros/device.sh`)

</details>

### Video in apps

- **GKD Pixel 2** (Not tried yet): it is measured, and nobody has seen an app play video on a Pixel 2 yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Brick** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on a Brick yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Smart Pro** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on a Smart Pro yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **Anbernic RG35XX SP** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an RG35XX SP yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **BatleXP G350** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on a G350 yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Smart Pro S** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on a Smart Pro S yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **R36S Plus** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an R36S Plus yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **R36H** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an R36H yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **Powkiddy RGB20S** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an RGB20S yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **TrimUI Brick Pro** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on a Brick Pro yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **R36H Pro Max** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an R36H Pro Max yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **R36 Ultra X** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an R36 Ultra X yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **R36 Ultra** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an R36 Ultra yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **R36 Pro** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an R36 Pro yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **RX6H** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an RX6H yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **K36** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on a K36 yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))
- **R36XX** (Not tried yet): it measures what it plays for an app, and nobody has seen an app play video on an R36XX yet. ([pull request #1635](https://github.com/tarikbc/ZyperOS/pull/1635))

<details><summary>How the table knows</summary>

Yes where it starts apps: a handheld whose profile has no `video` measures itself at an app's first question (`sdk/video/measure.c`).

- GKD Pixel 2: `video` is in `pixel2_profile.c`
- TrimUI Brick, TrimUI Smart Pro, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: `measure.h264` is in its image

</details>

### Save states for Java games

- **TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): nobody has saved and loaded a Java game on one yet. ([Board #80](https://zyperos.com/board/80))

<details><summary>How the table knows</summary>

Yes where its image carries CRIU, which writes a running Java game to files and starts it again from them.

- TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro: its image has CRIU (`BR2_PACKAGE_ZYPEROS_CRIU`), which writes the game to files and makes it again, and `package/zyperos-oneclock` for its clocks
- R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its image has CRIU (`BR2_PACKAGE_ZYPEROS_CRIU`), which writes the game to files and makes it again

</details>

### Save states in ports

- **GKD Pixel 2** (1 port): a port comes on the list once somebody has saved and loaded it on one. ([Board #80](https://zyperos.com/board/80))
- **TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro** (Not built yet): its graphics driver does not let go of a port yet, and its kernel stops the clock of a saved one. ([Board #80](https://zyperos.com/board/80))
- **R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet (1 port)): nobody has saved and loaded a port on one yet. ([Board #80](https://zyperos.com/board/80))
- **Anbernic RG35XX SP** (Not built yet): its image has no SDL2 that can save a port yet. ([Board #80](https://zyperos.com/board/80))
- **TrimUI Smart Pro S** (Not built yet): the closed driver of its graphics chip does not let go of a port, so nothing can be saved. ([Board #80](https://zyperos.com/board/80))

<details><summary>How the table knows</summary>

The ports on `sd/zyperos/portstates.txt`, each saved and loaded on a real handheld first, where its image carries CRIU.

- GKD Pixel 2: the ports on `sd/zyperos/portstates.txt`
- TrimUI Brick, TrimUI Brick Pro: `package/sdl2-states` and the clock library in `tools/portstate.c`; its image does not carry the SDL2 that lets go of the display: no file of its config (`plastron/buildroot/configs/brick_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_SDL2_STATES`
- TrimUI Smart Pro: `package/sdl2-states` and the clock library in `tools/portstate.c`; its image does not carry the SDL2 that lets go of the display: no file of its config (`plastron/buildroot/configs/smartpro_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_SDL2_STATES`
- R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its image has CRIU and the SDL2 for it (`package/sdl2-states`), for the ports on `sd/zyperos/portstates.txt`; the ports on `sd/zyperos/portstates.txt`
- Anbernic RG35XX SP: `package/sdl2-states`; its image does not carry the SDL2 that lets go of the display: no file of its config (`plastron/buildroot/configs/rg35xxsp_defconfig`, `plastron/buildroot/board/zyperos/zyperos.config`, `plastron/buildroot/board/zyperos/sharescreen.config`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32.config`, `plastron/buildroot/board/rg35xxsp/rg35xxsp.config`) sets `BR2_PACKAGE_SDL2_STATES`
- TrimUI Smart Pro S: the open driver (Panfrost with Mesa); its image does not carry the SDL2 that lets go of the display: no file of its config (`plastron/buildroot/configs/smartpros_defconfig`, `plastron/buildroot/board/zyperos/ports.config`, `plastron/buildroot/board/zyperos/ports-lib32gl.config`, `plastron/buildroot/board/zyperos/sharescreen.config`) sets `BR2_PACKAGE_SDL2_STATES`

</details>

### PICO-8 Shader and Border

- **Anbernic RG35XX SP** (Not built yet): nobody has tried your own PICO-8 as a port there yet. ([Board #117](https://zyperos.com/board/117))

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_P8FX`.

- Anbernic RG35XX SP: `DEV_HELPER_P8FX` is off in `rg35xxsp_build.c`; its image's build (`src/device/rg35xxsp_build.c`) carries no `DEV_HELPER_P8FX`

</details>

### A screenshot as a game's cover

- **TrimUI Brick** (Not tried yet): it is built in, and nobody has tried it on a Brick yet. ([Board #21](https://zyperos.com/board/21))
- **TrimUI Smart Pro** (Not tried yet): it is built in, and nobody has tried it on a Smart Pro yet. ([Board #21](https://zyperos.com/board/21))
- **R36S** (Not tried yet): it is built in, and nobody has tried it on an R36S yet. ([Board #21](https://zyperos.com/board/21))
- **Anbernic RG35XX SP** (Not tried yet): it is built in, and nobody has tried it on an RG35XX SP yet. ([Board #21](https://zyperos.com/board/21))
- **BatleXP G350** (Not tried yet): it is built in, and nobody has tried it on a G350 yet. ([Board #21](https://zyperos.com/board/21))
- **TrimUI Smart Pro S** (Not tried yet): it is built in, and nobody has tried it on a Smart Pro S yet. ([Board #21](https://zyperos.com/board/21))
- **R36S Plus** (Not tried yet): it is built in, and nobody has tried it on an R36S Plus yet. ([Board #21](https://zyperos.com/board/21))
- **R36H** (Not tried yet): it is built in, and nobody has tried it on an R36H yet. ([Board #21](https://zyperos.com/board/21))
- **Powkiddy RGB20S** (Not tried yet): it is built in, and nobody has tried it on an RGB20S yet. ([Board #21](https://zyperos.com/board/21))
- **TrimUI Brick Pro** (Not tried yet): it is built in, and nobody has tried it on a Brick Pro yet. ([Board #21](https://zyperos.com/board/21))
- **R36H Pro Max** (Not tried yet): it is built in, and nobody has tried it on an R36H Pro Max yet. ([Board #21](https://zyperos.com/board/21))
- **R36 Ultra X** (Not tried yet): it is built in, and nobody has tried it on an R36 Ultra X yet. ([Board #21](https://zyperos.com/board/21))
- **R36 Ultra** (Not tried yet): it is built in, and nobody has tried it on the R36 Ultra yet. ([Board #21](https://zyperos.com/board/21))
- **R36 Pro** (Not tried yet): it is built in, and nobody has tried it on the R36 Pro yet. ([Board #21](https://zyperos.com/board/21))
- **RX6H** (Not tried yet): it is built in, and nobody has tried it on the RX6H yet. ([Board #21](https://zyperos.com/board/21))
- **K36** (Not tried yet): it is built in, and nobody has tried it on the K36 yet. ([Board #21](https://zyperos.com/board/21))
- **R36XX** (Not tried yet): it is built in, and nobody has tried it on the R36XX yet. ([Board #21](https://zyperos.com/board/21))

<details><summary>How the table knows</summary>

Yes on every handheld: shared code, with nothing of the hardware in it.

</details>

### Screen recording

- **TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not tried yet): it is built in, and a release keeps it off until a recording in a game is measured on it. ([Board #343](https://zyperos.com/board/343))
- **R36 Ultra X** (Not built yet): it has no list of systems to record yet. ([Board #343](https://zyperos.com/board/343))

<details><summary>How the table knows</summary>

Yes where the profile's `rec_systems` lists its systems and `rec_measured` says that a recording was measured on that handheld to cost a game nothing; a list alone is the test one, which no release has.

- TrimUI Brick, TrimUI Smart Pro, R36S, Anbernic RG35XX SP, BatleXP G350, TrimUI Smart Pro S, R36S Plus, R36H, Powkiddy RGB20S, TrimUI Brick Pro, R36H Pro Max, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its list of systems is the test one, on in test versions alone: its profile's `rec_measured` has no `REC_GAMES`, so nobody measured a game's recording on it
- R36 Ultra X: its profile has no `rec_systems`

</details>

### System Update

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_UPDATE`.

</details>

### Board Tests

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where its image's build carries `DEV_HELPER_TESTS`.

</details>

### GPIO page

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile has its `gpio` table.

</details>

### The USB port's 5 V

- **TrimUI Smart Pro S** (Not built yet): its USB port gives no power yet.

<details><summary>How the table knows</summary>

The regulator the profile's `usb_5v` names.

- TrimUI Smart Pro S: The port's 5 V: none in this image. Its tree keeps the USB-C port the gadget's alone (plastron's board/smartpros dts: usbc0's usb_port_type 0, the HUSB311 Type-C chip and the OTG port's host off), so nothing gives 5 V out. (`src/device/smartpros_profile.c`, `.usb_5v`)

</details>

### Chip

Every handheld has it.

<details><summary>How the table knows</summary>

The chip its image is built for: the `SOC` of its flavor (`plastron/buildroot/board/<board>/*.flavor`).

</details>

### Memory

- **R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (Not known yet): nobody has read it from one yet.

<details><summary>How the table knows</summary>

What a unit's kernel saw, to the gigabyte: its `memory` line in `config/handheld-facts`, from a log pack. No file of the tree says it, and boards that wear one profile can differ.

- GKD Pixel 2: its kernel saw 988 MB: a unit said it (read from one on 2026-12-26, Linux 7.1.2)
- TrimUI Brick: its kernel saw 976 MB: a unit said it (Board item 310)
- TrimUI Smart Pro: its kernel saw 976 MB: a unit said it (a log pack of 2026-12-14, ZyperOS 1.1.2-rc.2)
- R36S: its kernel saw 988 MB: a unit said it (Board item 243); clone boards that wear its profile can have another amount: 1992 MB (a log pack of 2026-12-17, ZyperOS 1.1.2-rc.3) and 737 MB (a log pack of 2026-12-28, ZyperOS 1.1.2-rc.3) were seen
- Anbernic RG35XX SP: its kernel saw 979 MB: a unit said it (Board item 257)
- BatleXP G350: its kernel saw 988 MB: a unit said it (a log pack of 2026-12-23, ZyperOS 1.1.2)
- TrimUI Smart Pro S: its kernel saw 990 MB: a unit said it (Board item 325)
- R36S Plus: its kernel saw 988 MB: a unit said it (a log pack of 2026-12-14, ZyperOS 1.1.2-rc.2)
- R36H: its kernel saw 988 MB: a unit said it (a log pack of 2026-12-18, ZyperOS 1.1.2-rc.3)
- Powkiddy RGB20S: its kernel saw 988 MB: a unit said it (a log pack of 2026-12-14, Linux 7.1.2)
- TrimUI Brick Pro: it has 1024 MB: from our own page of it, not read from a unit (`docs/devices/brickpro.md`)
- R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: no line of `config/handheld-facts` says how much memory its kernel sees: no log pack of one was read for it

</details>

### Kernel

Every handheld has it.

<details><summary>How the table knows</summary>

The Linux its image runs: `BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE` where plastron builds it from that version's source; else its chip maker's kernel, by the first two numbers of its headers' version, `BR2_DEFAULT_KERNEL_VERSION`.

- GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: plastron builds it from that version's source (`BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE`)
- TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro: its chip maker's kernel, as the comment over `BR2_DEFAULT_KERNEL_VERSION` says; its headers are 4.9.337's
- TrimUI Smart Pro S: its chip maker's kernel, as the comment over `BR2_DEFAULT_KERNEL_VERSION` says; its headers are 5.15.147's

</details>

### GPU

Every handheld has it.

<details><summary>How the table knows</summary>

The GPU as its driver names it on a unit: its `gpu` line in `config/handheld-facts`, from a log pack; without one, the GPU that its image's driver is for alone.

- GKD Pixel 2: a unit said it (a log pack of 2026-12-03, ZyperOS 1.1.1-link.1)
- TrimUI Brick: a unit said it (Board item 310)
- TrimUI Smart Pro, R36S Plus: a unit said it (a log pack of 2026-12-14, ZyperOS 1.1.2-rc.2)
- R36S: a unit said it (Board item 243)
- Anbernic RG35XX SP: a unit said it (Board item 257)
- BatleXP G350: a unit said it (a log pack of 2026-12-23, ZyperOS 1.1.2)
- TrimUI Smart Pro S: a unit said it (Board item 325)
- R36H: a unit said it (a log pack of 2026-12-18, ZyperOS 1.1.2-rc.3)
- Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its image is the R36S's, and a unit of that one said it (Board item 243); no log of its own yet
- TrimUI Brick Pro: its image is the Brick's, and a unit of that one said it (Board item 310); no log of its own yet

</details>

### GPU driver

Every handheld has it.

<details><summary>How the table knows</summary>

The driver its image carries, its version and whose it is: Mesa (`package/mesa3d-px2`, open source) or the chip maker's own (`package/pvr-ge8300`, `package/mali-g57`), each with the version in its `.mk`.

- GKD Pixel 2, R36S, Anbernic RG35XX SP, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: `BR2_PACKAGE_MESA3D_PX2` in its image, version 26.2.6 in `package/mesa3d-px2/mesa3d-px2.mk`
- TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro: `BR2_PACKAGE_PVR_GE8300` in its image, version 1.19.6345021 in `package/pvr-ge8300/pvr-ge8300.mk`
- TrimUI Smart Pro S: `BR2_PACKAGE_MALI_G57` in its image, version r32p0-01eac1 in `package/mali-g57/mali-g57.mk`

</details>

### OpenGL ES

- **Anbernic RG35XX SP** (Not known yet): nobody has read it from one yet.

<details><summary>How the table knows</summary>

The OpenGL ES version its driver gives on a unit: its `gles` line in `config/handheld-facts`, from a log pack.

- GKD Pixel 2: a unit said it (a log pack of 2026-12-03, ZyperOS 1.1.1-link.1)
- TrimUI Brick: a unit said it (Board item 310)
- TrimUI Smart Pro, R36S Plus: a unit said it (a log pack of 2026-12-14, ZyperOS 1.1.2-rc.2)
- R36S: a unit said it (Board item 243)
- Anbernic RG35XX SP: no line of `config/handheld-facts` says which OpenGL ES its driver gives: no log pack of one was read for it
- BatleXP G350: a unit said it (a log pack of 2026-12-23, ZyperOS 1.1.2)
- TrimUI Smart Pro S: a unit said it (Board item 325)
- R36H: a unit said it (a log pack of 2026-12-18, ZyperOS 1.1.2-rc.3)
- Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: its image is the R36S's, and a unit of that one said it (Board item 243); no log of its own yet
- TrimUI Brick Pro: its image is the Brick's, and a unit of that one said it (Board item 310); no log of its own yet

</details>

### Desktop OpenGL in the driver

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Smart Pro S, TrimUI Brick Pro** (Not built yet): the driver of its graphics chip is its maker's, which has no desktop OpenGL.

<details><summary>How the table knows</summary>

Yes where its driver is Mesa built with desktop OpenGL (`-Dopengl=true` in `package/mesa3d-px2/mesa3d-px2.mk`). What a port gets of it is the row Desktop OpenGL for ports.

- TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro: the chip itself could: Mesa has open drivers for the Mali-G57 (Panfrost) and, unfinished, for the GE8300 (its PowerVR driver); its driver is `package/pvr-ge8300`, which brings OpenGL ES alone
- TrimUI Smart Pro S: the chip itself could: Mesa has open drivers for the Mali-G57 (Panfrost) and, unfinished, for the GE8300 (its PowerVR driver); its driver is `package/mali-g57`, which brings OpenGL ES alone

</details>

### Vulkan

- **TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro** (Not built yet): the maker's driver as ZyperOS carries it has no Vulkan part.
- **Anbernic RG35XX SP** (Not built yet): its graphics driver is built with no Vulkan part yet. ([Board #95](https://zyperos.com/board/95))
- **TrimUI Smart Pro S** (Not tried yet (Mali, the maker's)): nobody has started a program with it on a Smart Pro S yet. ([Board #95](https://zyperos.com/board/95))

<details><summary>How the table knows</summary>

The Vulkan driver its image carries: one of Mesa's (`-Dvulkan-drivers=` in `package/mesa3d-px2/mesa3d-px2.mk`), or a maker's driver that installs its library and its loader file.

- GKD Pixel 2, R36S, BatleXP G350, R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX: `-Dvulkan-drivers=` in `package/mesa3d-px2/mesa3d-px2.mk`, as its image's options give it
- TrimUI Brick, TrimUI Smart Pro, TrimUI Brick Pro: its driver's package (`package/pvr-ge8300`) installs no Vulkan library and no loader file
- Anbernic RG35XX SP: plastron's Mesa is built with no Vulkan driver for its image (`-Dvulkan-drivers=` in `package/mesa3d-px2/mesa3d-px2.mk`)
- TrimUI Smart Pro S: the maker's library answers a Vulkan loader, and its loader file (`package/mali-g57/vulkan.json`) is in its image for games made with FNA; `package/mali-g57/vulkan.json`, for a start with Vulkan alone, and the loader in its image

</details>

### Its 3D model

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `design/handhelds/models/` has its own `.glb` and the script that makes it (the `model` part of a complete port).

</details>

### Its 3D drawing (menu and tutorial)

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the profile has a `model` of its own.

</details>

### Its poster and thumb

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `design/handhelds/models/` has its own `-poster.webp` and `-thumb.png`.

</details>

### Its picture in the Music player

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `design/handhelds/models/` has its own `-music.png`.

</details>

### Its page on the site

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `site/devices.json` has its entry, or `site/handhelds/` a page with its name.

</details>

### Its share picture

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `site/og/` has the picture a link to its page shows, in each language (the `card` part).

</details>

### Its README pictures

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where README.md names it under "The handhelds", and `res/readme/` has the screenshots of a handheld with its own image (the `readme` and `row` parts).

</details>

### Its blog or launch article

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where a post of `site/blog/`, or a draft there, names it (the `blog` part).

</details>

### In the user guide

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where `docs/guide.md` names it (the `guide` part).

</details>

### ZyperOS Installer

Every handheld has it.

<details><summary>How the table knows</summary>

Yes where the installers' data has its row, or its image's boards or boot files name it.

</details>

### Its developer page

- **GKD Pixel 2, TrimUI Brick** (Not yet): what is known about its hardware is on no page of its own yet.
- **R36S Plus, R36H, Powkiddy RGB20S, R36H Pro Max, R36 Ultra X, R36 Ultra, R36 Pro, RX6H, K36, R36XX** (On the R36S's): what is known about its hardware is in the R36S's notes.

<details><summary>How the table knows</summary>

Yes where `docs/devices/<id>.md` is there.

- GKD Pixel 2: no `docs/devices/pixel2.md`
- TrimUI Brick: no `docs/devices/brick.md`
- R36S Plus: no `docs/devices/r36splus.md`; `docs/devices/r36s.md` names the R36S Plus
- R36H: no `docs/devices/r36h.md`; `docs/devices/r36s.md` names the R36H
- Powkiddy RGB20S: no `docs/devices/rgb20s.md`; `docs/devices/r36s.md` names the Powkiddy RGB20S
- R36H Pro Max: no `docs/devices/r36hpromax.md`; `docs/devices/r36s.md` names the R36H Pro Max
- R36 Ultra X: no `docs/devices/r36ultrax.md`; `docs/devices/r36s.md` names the R36 Ultra X
- R36 Ultra: no `docs/devices/r36ultra.md`; `docs/devices/r36s.md` names the R36 Ultra
- R36 Pro: no `docs/devices/r36pro.md`; `docs/devices/r36s.md` names the R36 Pro
- RX6H: no `docs/devices/rx6h.md`; `docs/devices/r36s.md` names the RX6H
- K36: no `docs/devices/k36.md`; `docs/devices/r36s.md` names the K36
- R36XX: no `docs/devices/r36xx.md`; `docs/devices/r36s.md` names the R36XX

</details>

### In a release

- **R36H Pro Max, R36 Ultra X, R36 Pro, RX6H** (Not yet): it comes with 1.1.3, and 1.1.2 is the newest release.

<details><summary>How the table knows</summary>

Yes where `config/devices` lists it, or the image that carries it.

- R36H Pro Max, R36 Ultra X, R36 Pro, RX6H: `site/release.json`'s `latest`, and its page's `since`

</details>
