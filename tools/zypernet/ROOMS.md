# Rooms: two handhelds near each other, and over a relay

The launcher uses the same Host and Join controls on seven systems.
The current room has two seats. The host takes seat zero. The guest takes seat one.
The USB power role has no effect on those seats.

## Wireless

1. Select a game. Open **Details > Multiplayer**.
2. Choose **Two Handhelds** if the equipment list opens.
3. Choose **Host** on the first device. Choose **Join** on the second.
4. Select **Wireless** on both. On the guest, choose the host by its name and its game's system.

The host makes a network of its own. Its name says the system and the handheld ([ways.c](../../src/zypernet/launcher/ways.c)), so the guest's list comes from a Wi-Fi scan, before it joins any network.
The password is the same on every ZyperOS handheld. It keeps other devices from joining by accident and it is no secret, so anyone near can take the guest's place while the host waits. The host sees the name of the one that joined.
The guest joins the network of the host that it picked and meets its broker there, in TLS. The first guest takes the seat.
A remote title never selects a file path or replaces the cartridge checksum.
The Wi-Fi that either handheld was on comes back after the room.
Both brokers use the address of that network alone. The cable uses the known peer address on the USB network.

## Private internet test

The supplied [relay](relay.py) uses Python 3.9 or later. It starts on loopback by default.

```sh
python3 -B tools/zypernet/relay.py
```

Use `--bind` with the server's private IPv4 address for a network test.
The default TCP port is 56397. Restrict access to the test devices.
The relay has no public directory, accounts, operator authentication or abuse controls for a public deployment.
Run it on a trusted private network or VPN. The project does not supply a hosted service.

The launcher has no row for this room. `make check-zypernet` runs it between two launcher sessions ([rooms-check.py](rooms-check.py)).

1. Choose **Internet Room** on both devices.
2. Enter the same server IPv4 address. Use `address:port` for a custom port.
   A test launcher can read the address from `ZYPERNET_RELAY`.
3. Give the guest the host's eight-digit room code. It expires after 90 seconds.
4. Enter that code on the guest.
5. Compare the new pairing codes over a separate trusted channel. Reject a mismatch.

The relay sees addresses, traffic size, timing and the initial room request in clear text.
It matches a single host to a single guest. It removes the room on use or expiry.
After `GO`, the two brokers establish their own TLS 1.3 channel and compare a channel-specific code.
The room number alone never authorizes a transfer. The launcher passes the invite through a private socket.
The relay forwards bytes with bounded buffers. It has no command to open an outgoing connection.
Neither device sends a library list. For a private relay room, both players confirm the channel before the host sends the title.

## Nintendo DS

The [DS adapter](ds/README.md) uses DSperate's existing local wireless engine.
Two handhelds check the SHA-256 of the native adapter and cartridge. The browser uses its own build of the same DSperate revision.
The broker holds a matching raw file open on Linux. It processes ZIP files and transfers in 64 KiB blocks.
The cartridge limit is 512 MiB. Temporary RAM storage requires a further 192 MiB of available memory.
Two handhelds require separate approvals for a transfer. The guest verifies the staged bytes before starting.
The game starts after the two-second screensaver preview timer. Press **A** on either handheld to skip the wait.
Press **B** to cancel. The timer runs only after game verification. Open the local wireless menu inside the game.
The game handles its own association, host selection and timing.

The two brokers wait for both local Diatom sockets before forwarding packets.
One Unix sequence packet carries one wireless record. Between two handhelds each record has a number and goes through the same connection as the buttons of the other systems.
A record stays in a ring of 256 KiB until the other side says that it has it. There is no heap allocation for a packet.
Each side asks a question every 250 ms. A link with no answer holds both consoles and comes back by itself ([a link that breaks](MULTIPLAYER.md#a-link-that-breaks)).
Each player who has the game uses their own save, and the BIOS and firmware files that the game has alone.
A copy of the host's game has a temporary save and generated firmware. The guest's adapter keeps the two
[MAC addresses](ds/README.md#one-address-for-two-consoles) apart if they are the same.
**MENU** opens the in-game menu. A pause on one device can interrupt a time-sensitive game on the other.
The [six other systems](MULTIPLAYER.md#a-pause) pause both devices together.

A future core can supply its own packet validation and size limits through `zn_radio_profile`.
Reuse pairing, room selection, transfer approval and cleanup. Implement the console's own wireless semantics in its adapter.
The existing DS packet rules apply only to DSperate. PSP support needs its own adapter.

## Phone or Computer

A DS game offers a separate local room for one browser. This mode uses a trusted LAN or USB link.
The browser runs [DSperate in WebAssembly](ds/web/README.md) on a dedicated worker.
The handheld runs one DS through Diatom. Only the DS page loads the browser core.
Six other systems use the same page and get the game's picture on it. Live N64 games can send the GPU picture to a phone.

1. Choose **Phone or Computer**. Select Wi-Fi, USB Cable or Hotspot.
2. Join the same network. On a hotspot, scan the network code first.
3. Scan the game QR code or open the displayed address. On Wi-Fi the address asks for a four-digit PIN.
   The handheld's hotspot and the USB cable ask for none.
   ZyperOS advertises `http://zyperos.local` when available. A name conflict can add a number.
   **Y** shows the numeric address. ZyperNet uses port 56396 if port 80 is busy.
4. The browser requests the selected game. Approve the copy on the handheld only for a trusted guest.
   Send only games that you have permission to share.
5. The worker checks the uncompressed cartridge with SHA-256. Both consoles start after the countdown.
   Open the game's local wireless menu on each device.

The common File Transfer component draws the QR code and PIN. On Wi-Fi the QR URL contains a random 128-bit key in the fragment.
The browser removes the fragment before it sends the key over the WebSocket.
The local name redirects to the numeric origin. Five wrong PINs in all close the PIN, and the key still works.
The server accepts one guest. From the host's approval on, it shows the page to nobody else.
The host must still approve the transfer. The game has no HTTP download route.

**Use only trusted networks.** This mode uses HTTP and WebSocket without transport encryption.
A device on the network can observe traffic. A guest can keep a copy of any game the host shares.
The supplied worker keeps its cartridge in memory and ends the session on disconnect.
It loads each 64 KiB block directly into the WebAssembly heap.
During play, the browser exchanges wireless packets. It produces the picture, sound and input locally.
The browser must have enough memory for the cartridge and emulator. Large games may exceed a phone's memory.

The phone starts in **Stacked**. **Top Focus** shows the other screen at quarter width.
**Single** shows one screen. **Swap Screens** exchanges the two LCDs in each layout.
Only the visible touch LCD accepts taps and drags, including in the small inset.
The handheld and phone keep separate layout choices. **MIC** simulates a blow without microphone permission.

## Evidence and remaining tests

`make check-zypernet` covers room selection, expiry, the private relay, both transfer decisions, disconnect and packet validation.
`make zypernet-core-test` checks all seven systems in an offline ARM64 Linux container.
The DS tests run two real emulator processes. They read peer button values from emulated ARM7 memory.
They cover direct discovery, the relay, a missing cartridge, disconnect and cleanup.
`sh tools/zypernet/ds/check.sh` checks ordinary frames and command, reply and acknowledgement traffic.

Run `node tools/zypernet/ds/view-check.js` to check all touch coordinates and display pixels.
The [browser checks](ds/web/README.md#complete-browser-test) cover the real server, browser, touch LCD and native DS radio.

The tests use original test programs. They do not establish commercial game compatibility.

**DS timing remains experimental.** The table gives one interleaved comparison on a loaded ARM64 Linux VM.
The test used the same synthetic cartridge, 180 frames and 175 scored command slots per run.
Each cell shows missed slots. The last columns show mean elapsed time on the native host for 180 frames.

| Route | Runs per version | Version 1 | Version 2 | V1 time | V2 time |
|---|---:|---:|---:|---:|---:|
| Two native consoles, direct | 4 | 226 / 700 | 63 / 700 | 3.61 s | 3.31 s |
| Two native consoles, relay | 4 | 216 / 700 | 100 / 700 | 3.41 s | 3.78 s |
| One native console and Chromium | 3 | 408 / 525 | 130 / 525 | 5.14 s | 5.59 s |
| Chromium with four 35 ms stalls | 2 | 157 / 350 | 90 / 350 | 5.49 s | 5.36 s |

The native tests varied the requested start offset between zero, 8 ms, 13 ms and unsynchronized starts.
The browser worker had four artificial stalls only in the last row.
Other work on the host varied during testing. Earlier native runs missed no slots at all.
Version 1 could also count an old reply against the wrong command.
These small samples show a failure mode and a frame-time tradeoff. They cannot predict a physical link's miss rate.
The [timing check](ds/README.md#compare-the-two-paths) reports frame time, actual start offsets and both consoles' results.

A second comparison ran after the other builds finished. It used two runs per version and route.
The native runs requested start offsets of zero and 8 ms. The browser had no artificial stalls.

| Route | Version 1 misses | Version 2 misses | V1 time | V2 time |
|---|---:|---:|---:|---:|
| Two native consoles, direct | 40 / 350 | 0 / 350 | 3.01 s | 3.01 s |
| Two native consoles, relay | 1 / 350 | 0 / 350 | 3.00 s | 3.00 s |
| One native console and Chromium | 2 / 350 | 1 / 350 | 3.00 s | 3.00 s |

All 40 direct misses in version 1 came from one run.
The different conditions and the small sample do not isolate the effect of CPU load.
A missed slot can result from late processing even when the network delivers the reply.

### DS browser broker under CPU load

The DS browser broker only checks its HTTP listener when it has work during play.
A buffered WebSocket message can start another turn immediately.
The broker requests a short normal scheduling slice on Linux when the kernel supports it.
The request applies to the broker process only. It keeps its normal priority and CPU affinity.
See the [Linux scheduler documentation](https://docs.kernel.org/scheduler/sched-eevdf.html).
Other kernels keep their normal scheduling.
The wireless timeout, emulated timestamps, input sampling and picture quality stay the same.

The following comparison used a Linux ARM64 VM and the 180-frame association test.
Each run scored 175 commands. We alternated builds and counted all runs in the comparison.
The times are means of the host's per-run median and 95th percentile.
They measure the interval from the input poll to the video callback.
They exclude touch delivery, waits before the poll, scanout and the physical screen.

| Browser and native host | Original misses | Updated misses | Median before / after | 95th percentile before / after |
|---|---:|---:|---:|---:|
| Separate CPU sets, six runs each | 7 / 1050 | 2 / 1050 | 5.91 / 5.59 ms | 12.65 / 12.65 ms |
| Same CPU set, ten runs each | 181 / 1750 | 168 / 1750 | 18.74 / 19.19 ms | 27.43 / 27.95 ms |

For the separate sets, two load workers shared two CPUs with the host and broker.
Chromium used the other two CPUs. For the shared set, four workers competed with both players on four CPUs.
In one shared batch the new build missed 43 of 700 replies. The previous build missed 19.
Other batches improved. These runs do not establish a consistent latency improvement.
The unchanged direct path between two native instances missed zero of 700 slots in one four-CPU stress run.
The earlier results show that a more heavily loaded host can still miss deadlines.
None of these measurements establishes zero misses on a real link.

Test two physical handhelds with Wi-Fi, USB and a hotspot. Check the game lobby, stylus, audio, power and disconnection.
Measure delay and packet loss over a private wide-area connection before enabling an internet service.
DS games can miss their own reply deadlines even when a relay delivers every byte.
