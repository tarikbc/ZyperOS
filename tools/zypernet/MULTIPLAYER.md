# Multiplayer

The launcher uses one menu and one set of pages for every system. ZyperNet owns every connection to another player.
Its program is [src/zypernet](../../src/zypernet), and [src/zypernet/launcher](../../src/zypernet/launcher) is the launcher's side of it.
No other file opens a multiplayer connection, serves the guest's page or makes a PIN for it. [owner-check.py](owner-check.py) holds the source to that in `make check-zypernet`.
Diatom runs the game. A browser opens one page for every system (`res/web/play`). For Nintendo DS that page runs its own DS (`res/web/ds`).

| What the players have | Where to start | How the game runs |
|---|---|---|
| Two handhelds | Host and Join, then Wireless | The host makes a network for the match, whatever Wi-Fi the two are on. Each runs its own copy. |
| Two handhelds and a USB data cable | Host and Join, then USB Cable | USB power direction does not assign a player. |
| A guest without a selected game | MENU > Connections > Multiplayer | The guest checks its library after pairing. |
| A phone or a computer on NES, SNES, N64, GB, GBC or GBA | Phone or Computer, then Wi-Fi, hotspot or USB | Browser controls P2. Wi-Fi, hotspot and USB network availability depend on the device. |
| A USB controller on NES, SNES, N64, GB, GBC or GBA | USB Controller | P1 uses the handheld. P2 uses the controller. The handheld must support USB controllers. |
| One handheld and a game that takes turns | Take Turns, on a system of `SAME_SYSTEMS` in `src/zypernet/launcher/seats.c` | Both ports read the same buttons. |
| Two GB or GBC players, with their own saves, in one game or in two editions | Two Handhelds, then Host and Join | Each handheld runs its own game on Gambatte with its own save. |
| Two handhelds with a Nintendo DS game | Two Handhelds, then Host and Join | Both players open local wireless in the game. Each one with the game plays from their own in-game save. |
| A handheld and a browser for Nintendo DS | Phone or Computer, then Wi-Fi, hotspot or USB | The host approves the game copy. A WebAssembly worker runs the guest DS. |
| A spectator | Share Screen | The viewer has no input. |

## Starting a game

Open Multiplayer from game details or the Game tab. Choose the equipment first.
The note under the selected row explains the effect. B returns to the previous choice.
During solo play, the launcher keeps the running game paused while it checks the selected connection.
Two handhelds ask nothing after the guest's pick. Each page says before it what the match does to the game and its saves.
A DS phone guest must connect and request the game first.
Canceling setup leaves the solo game in the game menu.

The launcher waits for a verified session before it requests a stop.
It keeps the same broker, network and temporary directory across the save.
A failed save or stop cancels the new start and releases the connection.
The launcher checks for a broker disconnect again after the save.

The streaming modes for GB, GBC and GBA need the linked core before a browser can join.
The launcher checks Wi-Fi, starts the selected hotspot or waits for the USB network before it asks about the match.
It passes that connection to ZyperNet after the save. A USB controller must still be present at confirmation.
For NES, SNES and N64, an extra controller or a phone can join the running game.

On the code page, **B** stops the connection and **MENU** returns to the game and leaves it waiting.
A browser that joins while the page or the menu is open closes both, and the game goes on.
The menu opens on the way last used on the network. Wi-Fi asks for the key of the QR code or a four-digit PIN. The hotspot and the cable ask for neither.
This is the same for every system. On a DS the host also approves the copy of the game.
Five wrong PINs in all close the PIN. The QR code still works, and the next session has a new PIN.

For two handhelds, follow these steps.

1. The host selects a game. The guest selects a game or joins from Connections.
2. Both choose **Wireless** or **USB Cable**. The guest's page lists the handhelds near it. **A** on one joins its network.
3. The broker checks the core and game. It can find identical bytes under another name.
4. If the guest has no copy, the host sends one for the match alone.
   Send only games that you have permission to share. No save, BIOS or core travels with the game.
5. The guest verifies the copy. Both sides must pass the checks before play.
   **Starting** stays on both screens until the first frame of the match.
   Press **MENU** and select **Quit** to leave, or hold **MENU** and **START** together for one second.

### A pause

On NES, SNES, N64, GB, GBC and GBA, each game needs the buttons of both players for every frame.
A pause on one handheld therefore stops both games at the same point of play.
The player who pressed **MENU** sees the in-game menu. What a match cannot do is gray in it: states, Reset, cheats and core settings. The other one sees **The other player paused**.
That player can change the volume and the brightness, open a menu with **MENU**, or end the match with **X**.
When both menus are open, the game goes on after both players continue.
A closed lid pauses the match too. POWER turns off that handheld and ends the match.
The other handheld then says **The other player left.**
On Nintendo DS, a pause stops only that player's console.

### A link that breaks

This is for each match between two handhelds, by USB cable and on Wireless.

1. A broker that hears nothing for 750 ms says `AWAY` to its launcher. Each game stops, because it needs the buttons of both players for every frame. A DS stops at its next radio command, or as soon as it is further than the other console's clock. A Game Boy stops at its next byte on the link cable.
2. Diatom keeps its connection to the broker. The broker keeps each message until the other one says that it has it.
3. After two seconds both handhelds show **Link lost** with the time that is left. A Game Boy game that needs no byte at that moment gets a `PAUSE` from its launcher then.
4. The guest looks for the host again. On Wireless its Wi-Fi joins the host's network again first, if it lost it, and the launcher tells the broker the address that it has then. The host's network can also be the one that went, because its Wi-Fi adapter lost contact. The launcher then makes the same network again as soon as an adapter is in: the same name, the same password and the same radio address. Each side proves with a secret of the match's first connection that it is the same player. Any other handheld is let go.
5. Each side says how many messages it has. The other side sends the missing ones again. No state of a game crosses. A message is the buttons of one frame, one record of the DS's radio, or bytes of the link cable.
6. Each side asks four questions, one each 250 ms. A question without an answer starts the count again. After four answers in a row on both sides, the broker says `BACK` and the games go on.
7. After two minutes without a steady link, the match ends with **Link lost**. A Game Boy game with its own save stays held, and its player chooses **Link Again**, **Keep Playing** or **Quit**.

A match cannot wait in these cases:

- The other handheld is off, or its ZyperNet stopped. Its game is gone. The first handheld waits for the two minutes, or until **X**.
- The match is through a private relay. The relay ends the two connections together.

The code is in [carry.c](../../src/zypernet/carry.c). `make check-match-holds` is its test. It plays the DS on Linux only, because the DS link needs the packet sockets of Linux.

## What runs on each side

NES, SNES and N64 map P1 and P2 to one console on each handheld.
GB, GBC and GBA use the linked mGBA core. Each handheld runs both machines
and presents its own side. A browser gets P2 video and sound from the host.
Two GBA machines run at the same time, each on its own thread. In a match, the other player's machine draws no picture.
See [Two GBA machines](#two-gba-machines).
Both players use the same game in these fresh sessions.
No peer video travels between handhelds.
The launcher uses a two-frame input delay on these six systems.
Each end compares the two consoles' memories as the match runs, and a difference ends it. The compare reads a sixtieth of the memory each frame.
Diatom writes one line at the end of a match, `ZyperNet match:` in `zyperos.log`. It has the frames, how many waited for the other handheld and for how long, and this console's own time for a frame.
A link that is late shows in the waits. A handheld that is too slow for the game shows in its own time, and the other one then waits for it.
On other systems with two controller ports, the same **Multiplayer** row offers **USB Controller** and **Take Turns**.
The list has only the rows that the game, its core and the handheld can do (`hub_rows` in `src/multiplayer_screen.c`).

The broker stages the selected game in a private directory. A match uses temporary saves, but for the two kinds below.
It reads no save and no resume point, and it writes none.
A solo game that was running ends before the match as Quit ends it, with its save and its resume point.
Both stay as they are, however the match ends. Cancellation and disconnect remove the session files.
The default single-player cores stay in place. Two Game Boys on two handhelds play from each player's own save, so they are not such a match.

On Nintendo DS each console is a whole one, and the radio does not ask for the same memory on both. Each player who has the game plays it from their own in-game save, and the rest is as in every match.
The launcher gives Diatom the save's folder (`battery=`) and the game under the name that it has on the card, so the file is the one of the game alone. Diatom reads it at the start and writes it as in any game: whole, renamed into place, at most a second after the game wrote.
Sync stands still from before the match until after it. A guest's copy has no such folder, so nothing of it is read or written.
The DS has the firmware of the game alone too, and so the same MAC address. A game can tie its save to it, as Pokémon Platinum does. [One address for two consoles](ds/README.md#one-address-for-two-consoles) says how two with the same address meet.

### Two GBA machines

Both handhelds must reach the same memory in both machines, or the match ends. The adapter is [gba/core.c](gba/core.c).

- Each machine has a thread. One handheld's scheduler is not the other's, so nothing in a game may depend on which thread is faster.
- The two machines share only the words that they say over the emulated cable. Each word has a time on one emulated clock.
- P1's machine says each serial mode and each transfer. P2's machine waits until all words up to its next step of 1024 cycles are here. It takes each word at its exact cycle.
- P1's machine waits for P2's word at the end of a transfer. It sees a new serial mode of P2 after 8192 cycles, in its look at every 4096 cycles. mGBA's own cable is 4096 to 12288 cycles late there.
- No machine looks whether a word is there. It waits for the word. The result is therefore the same at any speed of the threads.
- Both machines stop at the same cycle at the end of P1's picture. The next buttons and the compare of the memory come there.
- A machine that nobody sees has mGBA's renderer that draws nothing. This does not change its memory.
- With a browser or a USB controller, the handheld draws both pictures. The copy for the browser is 75 KB a frame, and ZyperNet's process makes the video.

GB and GBC machines meet at each cycle of a transfer, so both run on one thread.

`sh tools/zypernet/gba/check.sh core.so 20000` compares the memory of both machines over both seats, with and without the second picture, with busy threads beside them and on one CPU.
Add a real game and a file with its buttons to check a match in it: `sh tools/zypernet/gba/check.sh core.so 20000 Skyland.gba tools/zypernet/gba/skyland.keys`.

### Two Game Boys

Two handhelds join two Game Boy or Game Boy Color games, each on Gambatte with its own save. The players know it as the Link Cable.
The two games can be two editions. They talk as two Game Boys do.

- The two meet as every other match does, in TLS ([broker.c](../../src/zypernet/broker.c)). Once both games are held where they take the cable, each launcher gets its end and gives it to Diatom with `SETLINK`, and Diatom gives it to the core.
- Over the air a byte goes through ZyperNet's program, in that TLS. On a USB cable the two games have a TCP connection of their own, opened with a key that went through the TLS.
- A guest who has the host's game plays its own copy from its own save. One who has none gets a copy for the match, with no save beside it.
- The emulated cable stays in the core ([gambatte-link.patch](../../mk/patches/gambatte-link.patch)): the transfers, a pause on both sides and a transfer made again after a lost link.
- Both handhelds need the same ZyperOS version. If two versions differ, the guest's page says so.
- When the link breaks, the two games wait as in each other match ([A link that breaks](#a-link-that-breaks)). Over the air the game keeps its end of the connection. On a USB cable the two games get a new TCP connection with a new key ([gamewire.c](../../src/zypernet/gamewire.c)), and the core makes the last transfer again on it.
- After two minutes, or when the other player leaves, the launcher ends the connection. The core then holds the game for **Link Again**, **Keep Playing** or **Quit**.
- A game that is quit while the link holds it runs no further. No byte that nobody sent reaches it.

Run `make check-link-desk` for two launchers with two real games and two saves. It needs Gambatte built for the computer (`sh tools/gblink-core.sh`).

### Nintendo 64

Two handhelds use ParallelN64. Each handheld sends digital buttons and both analog sticks for its player.
Each handheld draws its own picture with its own GPU, with the options of a game alone. No picture goes over the link.
Two GPUs do not give the same pixels, so none of them may reach the console's memory ([the core's patch](../../mk/patches/parallel-n64-same-memory.patch)).
A game that draws with its last picture, for a pause menu or a trail, looks the same as alone.
A game whose own program reads pixels out of the picture gets dark ones.
A computer that gives a core no GPU draws in software. It can play with another such computer, and not with a handheld.
Use **Wireless** or **USB Cable**.
Only two controller ports participate. N64 has no **Take Turns** mode.

The broker accepts compatible `.z64`, `.n64` and `.v64` games, including ZIP files.
It converts a private copy to big-endian cartridge order before comparing SHA-256.
Different byte orders of the same game can match. The original file stays unchanged.
An uncompressed cartridge must contain 4 KiB to 64 MiB and a whole number of 32-bit words.

For browser video, select the game and press **X** for **Details**.
Select **Multiplayer > Phone or Computer**. This starts a temporary ParallelN64 game.
You can also join a running game from **MENU > Game > Multiplayer**.
Both paths support phone video with hardware rendering. Controls remain available if video capture fails.
See [Nintendo 64 controls](STREAMING.md#nintendo-64-controls).

### Nintendo DS

Nintendo DS runs one console on each device. Each player controls both screens and the stylus on their own handheld.
The broker sends the game's local wireless frames. The game runs its own multiplayer lobby.
The current room has two seats. This mode excludes Download Play and Nintendo online services.
Before it joins, the page measures the core's speed with SHA-256. Below 20 MB/s it names another browser to use.
The invitation then stays unused. Safari on iOS 27 interprets WebAssembly on a plain HTTP page and measures about 7 MB/s.

An iPhone with iOS 27 therefore plays on `https://zyperos.com/play/`. This is the same page from a secure address.

- On a Wi-Fi network that leads to that address, the QR code opens it. Every other phone goes on to the handheld's page.
- The launcher calls Wi-Fi a way to the internet as soon as it is joined, and that proves nothing. It therefore asks for the page itself (`src/zypernet/launcher/page.c`), once in each session, only for a browser on Wi-Fi, and for ten seconds at most. The request has the page's address and the same User-Agent as every download: `ZyperOS`, its version and the project's address. It has nothing about the handheld, the game or the session.
- The QR code opens the handheld's page until the answer is there, and it changes once. It stays as it is without an answer, after a redirect, with a certificate that the handheld does not trust, and after any status but 200. A phone that scanned the first code goes on.
- On the hotspot and the USB cable, the QR code opens the handheld's page. An iPhone that is too slow there asks for the other code, and the handheld shows it.
- The code after the `#` has the system, the way, the handheld's address and ports, the key and the SHA-256 of its certificate. A browser does not send it to a server.
- The page connects to the handheld with WebRTC and a data channel. The browser refuses another certificate. The handheld answers only a check that the key signed, and the page then sends the key as on its own socket.
- Anybody can make a code, so the page takes only the addresses that a handheld takes for its own: 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16 and 169.254.0.0/16. For any other address it opens nothing and asks for a new scan. On a network with another address, the handheld opens no data channel and shows only the code for its own page.
- The site gets no game, key, address or radio data. Its content security policy permits only its own files.
- After the first visit, the phone keeps the page and opens it without internet. Safari removes it after seven days of browsing without a visit to it.
- The phone keeps the page only as a whole set. Each file must have the SHA-256 that `sw.js` names, so half of a deployment is never kept. Other response headers alone also make a newer page.
- A newer page takes effect on the next visit. This is also true when the kept page failed. If the page cannot read a code, it gets the newer page or says that it is too old.
- Safari uses WebRTC only on the network with the default route. The hotspot has no internet, so an iPhone keeps that route on mobile data. The next section is for this case.
- The address with the PIN always opens the handheld's page. Both stay on the screen for as long as it waits for a guest. Five wrong PINs in all close this way.

### An iPhone on the hotspot

iOS asks each network that it joins for `http://captive.apple.com/hotspot-detect.html`. The word Success makes it a network with internet, and then the default route. The hotspot's DNS gives the handheld's address for every name, so the question comes to ZyperNet's server.

1. The page opens on mobile data. It waits until the phone keeps it, because the phone has no internet after the next steps.
2. If WebRTC does not connect in three seconds, the page navigates to `/play/kept/` and the first eight digits of the certificate's sum. The handheld answers `204 No Content`, so the browser stays on the page.
3. From then on, the server answers Success to this phone. All other phones and all other checks get the same answer as before. The launcher names the hotspot to the server (`--hotspot`). On another network, the server never answers Success.
4. The server sends `KEPT` and the phone's address to the launcher. The launcher tells hostapd to deauthenticate that phone. The phone joins again and asks again.
5. The page tries a new connection every five seconds. After nine tries it gives the last advice: turn off mobile data.
6. When another phone joins the game, the answer Success and the request to join again end. While a guest is in, no other phone gets them.

Apple does not document this check as an interface. If iOS asks in another way, steps 4 and 5 change nothing on the phone, and the last advice stays true. A test on an iPhone must show that it joins again by itself and moves its default route. The server writes each question and its answer to the log.

To test a page that is not on zyperos.com yet, put its address in the Makefile's `PLAY_URL`, on a branch with a test's version. A release, a candidate or a kit does not build with one.

`src/zypernet/direct.c` has the handheld's side, and `site/play` has the page's. A build without usrsctp has no data channel. It shows only the handheld's page.

The guest browser never asks for a local cartridge. The host approves the transfer before any cartridge bytes leave.
The DS lobby says **Devices Connected**. The game starts after two seconds.
Either handheld can press A to skip the wait. B cancels before launch.
Each player must still open local wireless in the game.
The handheld shows one reminder after the first visible frame. **MENU** retains the reminder.
The browser shows its reminder until the first input or the end of the display period. **Screens** retains it.
The first touch still reaches the game.
See [Rooms](ROOMS.md) for connection paths, pairing and timing limits.

## When A friend can play appears

Each ordinary launch can show one four-second **Multiplayer** suggestion.
The launcher checks the evidence when the first game frame becomes visible.
A signal that arrives by this check can qualify the current launch.
The launcher records a later signal for that game in the local library.
It first uses this evidence at the next launch. A late signal never interrupts play with a new suggestion.

Press **MENU** while the suggestion shows to select **Multiplayer**.
Press **A** to open the choices.
Opening **Multiplayer** cancels a pending suggestion for this run only.
The launcher skips the suggestion during active multiplayer and temporary matches.
There is no limit per system. The launcher ignores the old reminder settings.

| Evidence | Systems | What the launcher accepts |
|---|---|---|
| Library | All seven | The stored number of players permits two. Examples include `2`, `1-4` and `2+`. |
| Cartridge | SNES | The Fetch filename and cartridge header check can qualify a game without library metadata. |
| Live core | GBA | Ordinary mGBA starts a transfer in multiplayer serial mode. |
| Live core | Nintendo DS | Ordinary DSperate reports a local host beacon or an association. |

For GBA and DS, the launcher saves a new detection when the game ends.
It stores one record per system and file path in the card’s library.
The record uses a path digest, the file size, the modification time and a sample of the file.
The sample covers the first 512 bytes. ZIP files also contribute up to 512 bytes from the end.
Moving or changing the file can require another detection. The sample cannot detect every edit.
This lookup never replaces the full game checksum during pairing.

Diatom polls the optional `retro_zypernet_multiplayer` export on the emulation thread.
Only ordinary resident games can send the one-line `MULTIPLAYER` event.
A request can precede a connection. The event carries no game title, address or player data.
Generic pad reads, GB and GBC printer traffic, idle GBA serial modes and ordinary DS Wi-Fi traffic do not qualify.
The suggestion does not confirm compatibility or a connected player.
Some games lack evidence. The menu stays available in either case.
The suggestion never starts a session or accepts a transfer.

Run `make -C diatom check-multiplayer` for the event tests.
Run `make check-resident check-db check-zypernet` for the launcher checks.

Run `make check-match-desk` for two launchers and two copies of Diatom in a match with each other.
It presses the keys of both handhelds, ends the match in four ways and compares every save and state.
Run `make check-ds-desk` on Linux for two DS, and what is on each card after the match.
Run `make check-match-menu` for the menu over such a match, row by row, and for what it sends to Diatom.

For a full desktop run, build the launcher with `make native`.
Run `make -C diatom check-multiplayer` and then `python3 -B tools/zypernet/hint-desk.py`.
The test starts the real launcher and Diatom on a temporary card with a test core.
It checks the launch evidence, the Fetch fallback, MENU focus and reminder behavior across launches.
Run `python3 -B tools/zypernet/pause-desk.py` to check cancellation and missing connections in the paused game.
The test checks that the original game continues without a reload.

## Checks

Run `make check-zypernet` for protocol, broker and launcher tests.
Run `make zypernet-core-test` with the ARM cores for the Diatom checks.
The tests use original test programs. Test actual games, USB role changes,
hotspot recovery and frame timing on two handhelds before release.
