# Nintendo DS local wireless

Each handheld runs one Nintendo DS. The local game controls its own pad,
touchscreen, microphone, clock and two displays. The broker carries emulated
wireless frames only between paired players in the same room.

Use the game's local multiplayer menu after both games start.
This adapter direct-boots a cartridge on each console, the one that the game
has alone: with the player's BIOS and firmware files, or DSperate's built-in
FreeBIOS and generated firmware without them. The player's own save goes through
the libretro save memory, as alone. A copy of the other player's game has no
save and no such files. The adapter does not use states.
It does not boot the DS menu for Download Play or connect to internet game services.

## Build and test

Run the build from the repository root.

```sh
sh mk/build-dsperate-zypernet.sh --missing
sh tools/zypernet/ds/check.sh vendor/cores/dsperate_zypernet_libretro.so
```

The builder uses the local Linux ARM64 Ubuntu CI image if available.
Otherwise it builds an ARM64 Ubuntu image with GCC 13.3.
Set `ZYPERNET_DS_IMAGE` to select another local image for both commands.
The build checks the source archives, build tools and output by SHA-256.
The broker and adapter need no ENet, libslirp or global multiplayer server.

The build runs `radio-check.cpp` against DSperate's actual `MpTransport` interface.
It checks commands, both reply directions, empty replies, acknowledgements, holds and their ends, invalid packets and disconnection.
It also checks the addresses of two consoles that have the same one (see below).
The separate `check.sh` runs two independent DS consoles on a private socket pair.
It tests both the interpreter and the ARM64 JIT.
The original ARM7 program in `probe.s` transmits button changes and reads the other console's reply from the emulated receive FIFO.
The check reads the received value, count and local value at addresses
`0x02100000`, `0x02100004` and `0x02100008`.
A second program in `association.s` starts a client on association ID 1.
The two ARM7 programs run concurrently during each frame.
The parent counts successful commands. The client counts commands and acknowledgements.
A third program in `address.s` takes each address from the firmware, and the other one's from the frames that it gets.
It looks for the same address in its save, as a game that is tied to one DS does.
These tests do not measure hardware performance or compatibility with commercial games.

## Core interface

After `retro_init`, call `bool retro_zypernet_radio(int fd, unsigned player)` before `retro_load_game`.
Use a connected Unix `SOCK_SEQPACKET` descriptor and a zero-based player number.
The core owns the descriptor only after success.
It closes the descriptor on unload or deinitialization.
Check `bool retro_zypernet_radio_alive(void)` during play and pauses.
It does not consume packets. The core requires the full path to an uncompressed `.nds` cartridge.

Each socket message contains one 16-byte header and an optional DS frame.
Integers in the header use network byte order.

| Bytes | Field |
|---|---|
| 0–1 | ASCII `DS` |
| 2 | Version 3 |
| 3 | 0 data, 1 command, 2 reply, 3 acknowledgement, 4 radio on, 5 radio off, 6 time |
| 4 | Sender seat |
| 5 | Destination seat for a reply, 255 for the room |
| 6 | Command ID, 1 to 255 for CMD, reply and ACK. Zero for other packets. |
| 7 | Association ID, 1 to 15 for a nonempty reply, otherwise zero |
| 8–15 | Emulated DS radio time in microseconds, zero for radio on and off |

The current room supports two seats. The header reserves seat numbers 0 to 15.
The sender of a command can be either player. Only that sender gets the reply.
A zero-length reply with association ID zero means the client has no slot in this command.
The broker forwards timestamps unchanged. Zero is valid.
The Wi-Fi engine synchronizes the client's clock during association.

A DS frame includes its original 12-byte transmit header.
The maximum size is 2048 bytes, or 1024 for a reply.

### One address for two consoles

A game can tie its save to the MAC address of the DS. Pokémon Platinum keeps the address in the save.
If the DS has another one, the game gives no daily events for a day. So each game gets the address that it has alone.

Two handhelds with no firmware file have the same generated address. Two with the same file also have the same one.
On the air the console that joins needs another address, and the guest's adapter gives it (`address.h`):

* A frame to the console that holds the game, from the same address, gets `5a:4e:01` as the last three bytes of its sender.
* A frame to that address gets the console's own address as its receiver.

The adapter does this for the frames that it sends and for the frames that it gets, so the host's adapter needs nothing.
The record does not change. The console that holds the game keeps its own address in each frame, and the other game sees it.
Pokémon Platinum needs that: it encrypts a Wonder Card with the sender's own address, and decrypts it with the address in the beacon.
Nintendo's wireless driver permits it. In the driver of Pokémon Diamond, only the path for infrastructure data compares a frame with the console's own address.
An address in a game's own data goes through as the game wrote it. That is the address which the beacon of that console has.

Two consoles with different addresses keep them, and no frame changes. A guest in a browser has its own fixed address.

### One time for two consoles

The two consoles keep one emulated time, as in melonDS and in DSperate's own LAN transport.
A slow network or a slow console makes the game slow. It does not make the game fail.

* The sender of a command stands still until the other console answers it.
* A client runs to the time that the last acknowledgement gives it. Then it stands still until the host's clock is further.
  The host sends its time (kind 6) before each video frame, for the frames that send nothing else.
* Each command with a client in its mask gets exactly one answer.
  The adapter sends an empty one if the DS does not hear the command, looks for the next frame instead, or does not answer before the last slot ends.
* A hold ends with the record, with the other radio's off, or with the link. It has no time limit.
  Between two handhelds, a link that breaks holds both consoles for up to two minutes. Each record that was on its way comes again ([a link that breaks](../MULTIPLAYER.md#a-link-that-breaks)).
  A browser tells its page nothing about a WebSocket whose network is gone. So the broker sends an empty record after 5 seconds with no other, and the page ends its match after three of those with nothing heard.

An earlier version gave the sender 25 ms and did not hold the client.
A client's clock then ran ahead of the host's. Each command came after the client's game stopped to listen, and the game reported a communication error.

A game also brings the two video frames together, so that the client prepares its answer before the command comes.
It writes the register VCOUNT (`0x04000006`) in the lines 202 to 212, and the next line gets that number.
GBATEK documents the write for linked consoles, and melonDS does it. The pinned DSperate source ignores it.
`web/prepare.py` adds it to both cores. Without it the frames stay where the join left them.
In about half of these places the client answers a command too late, the answer has no data and the host sends again.
Mario Kart DS ends the match when that goes on. `match.s` writes VCOUNT once and counts a gap if the next line has another number.

Byte 6 is the command number, which binds a command, its answer and its acknowledgement.
The number wraps from 255 to 1. Power changes clear the pending requests and retain the counter.
Update the adapters and broker together. The radio rejects frames of another version.
Two handhelds compare their adapters' SHA-256 before the game. For a guest's page from a secure address, a new radio version is a new version of the code on the handheld's screen (`MP_PAGE_VERSION`), which an older page cannot read: it gets the newer page, or it says that it is too old.

Diatom controls presentation speed. The core checks the radio between 1 ms slices of emulated time while the radio runs.
If a hold is longer than a video frame, `retro_run` returns with no picture (`NULL`) and the next call continues the same frame.
`uint64_t retro_zypernet_radio_held(void)` is the length of the present hold in microseconds, or 0.
After one second Diatom says that the other player paused.
Use `bool retro_zypernet_radio_rest(unsigned us)` to sleep between two frames.
It returns true as soon as the other console stands still for this one. The next frame is then due at once.
At the end of a match the core logs one line with the number of commands, the answer times and the holds.

## Compare the two paths

Run the native test with the same generated association cartridge as the browser test.

```sh
sh tools/zypernet/ds/timing.sh --runs 3 --skew-ms 0 8 13 natural
```

Set `ZYPERNET_DS` to select an adapter and `ZYPERNET_DS_IMAGE` to select a local ARM64 CI image.
The two processes communicate through separate brokers over loopback.
The test runs both direct discovery and the private relay by default.
Each JSON line reports the actual start offset, host slot results, client commands and ACKs, frame rates and exit codes.
The two `poll_to_video_us` fields give median and 95th percentile times in microseconds.
They measure the emulator's input poll through its next video callback.
They do not measure physical input latency.

Add up to four competing CPU workers. Use CPU numbers available to the local container.
The test stops the workers on exit. The default starts no load workers.

```sh
ZYPERNET_DS_CPUS=0-3 sh tools/zypernet/ds/timing.sh --load-workers 4 --routes direct --skew-ms 0 8 13 natural
```

For the browser, add `--association-only --load-workers 4` to the complete browser test with `--native`.
The probe reports `POLL` in microseconds and `RADIO` in successful and missed slots.
Use the same CPU assignment and application versions for each comparison.
A missed slot means that the emulated DS did not accept a reply for that command.
It does not prove a network packet was lost. See the [browser test](web/README.md#complete-browser-test) and [results](../ROOMS.md#evidence-and-remaining-tests).
