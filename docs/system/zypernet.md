# ZyperNet multiplayer

ZyperNet connects two players on seven systems. The game system and the second player's device determine where the game runs and what crosses the network.

## Choose a setup

In a build with **Multiplayer**, select a game and press **X** for **Details**. Select **Multiplayer**. During play, open **MENU > Game > Multiplayer**. The available choices depend on the game, core and hardware.

| System | Two Handhelds | Phone or Computer | USB Controller | Take Turns |
|---|---|---|---|---|
| NES · SNES | Each handheld runs the same console. The two exchange controller inputs. | The browser controls P2 and can receive the shared picture and sound. | The second controller operates P2. | Both players use the same buttons in turn. |
| Nintendo 64 | Both handhelds use ParallelN64. They exchange buttons and stick positions. | A running game can keep hardware rendering. If video stops, use the phone as a controller. | The second controller operates P2. | Unavailable |
| GB · GBC | Each handheld runs its player's own game on Gambatte, with that player's own save. The two exchange the bytes of the link cable. | The handheld runs both consoles. The browser receives the second picture and sound. | The handheld shows both screens. The controller operates P2. | Unavailable |
| GBA | Each handheld runs two linked consoles and shows its player's screen. | The handheld runs both consoles. The browser receives the second picture and sound. | The handheld shows both screens. The controller operates P2. | Unavailable |
| Nintendo DS | Each handheld runs one DS. The two exchange local wireless packets. | The browser runs a second DS in WebAssembly after the host approves a game copy. | Unavailable | Unavailable |

On GB and GBC, **Two Handhelds** is the Game Boy's link cable. What the players trade stays in their own saves. A game that runs on mGBA starts again on Gambatte from its in-game save, and the page says so before that press. Both handhelds need the same ZyperOS version.

## Connect two handhelds

1. On the host, choose **Two Handhelds** and **Host**.
2. On the guest, choose **Join**. Without a game selected, open **MENU > Connections > Multiplayer**.
3. Choose **Wireless** on both. The host makes a network of its own for the match, also when one of the two is on a Wi-Fi network.
4. The guest picks the host in a list by its name and its game's system. That press is the last one: no code, no PIN and no question follow on either side.
5. The broker checks the core and game content. If the guest has no copy of the game, the host sends one for the match alone. Share only games you have permission to share.

For a wired match, select **USB Cable** on both handhelds. Use a data cable. The host controls P1 regardless of which device supplies power.

Everyone near the two can join the host's network while it is up, and take the guest's place. The host sees the name of the one that joined. Nothing of either handheld but the match answers on that network: Sync, Share Games, Private Network and SSH over Wi-Fi stop from the moment that it comes up until the player's own Wi-Fi is back (`make check-match-reach`). The Wi-Fi that a handheld was on is back after the match, a stop, a start that failed and a crash (`make check-radioback`).

A room over the internet, through a private relay, is in the program and in its checks. The menu does not show it.

## Join from a browser

Choose **Phone or Computer**. Follow the connection steps on the host screen. Scan the QR code, or enter the address that the screen shows. On Wi-Fi the address also asks for the **Game PIN**, which has four digits. The handheld's hotspot and the USB cable ask for no PIN. If the screen shows a name, press **Y** for the IP address.

On Wi-Fi, the DS code opens `zyperos.com/play`. The handheld first asks for that page once, as it does for a download, and sends nothing about you, the game or the match. If the network has no internet, the code opens the handheld's own page. The address and the Game PIN under the code need no internet. Most phones go straight on to the handheld's page. An iPhone with iOS 27 stays there, because Safari runs a page from a plain HTTP address without its compiler. The page connects directly to the handheld with an encrypted WebRTC channel. The website receives neither the game nor the code. After the first visit, the page also opens without internet.

On the handheld's hotspot, this iPhone scans three codes: the network, the handheld's page and then the code for the other page. The phone must have mobile data for its first visit. After the last scan, the iPhone leaves the hotspot for a moment and joins it again. Until the match ends, the other apps on that iPhone have no internet. If the page cannot reach the handheld, turn off mobile data.

On the six streaming systems, the phone needs no game file. When available, the guest can switch **Picture** and **Sound** independently. **Share Screen** lets a spectator watch without controlling the game. On NES, SNES, N64, GB, GBC and GBA, a match between two handhelds stops any active screen share.

> [!WARNING]
> Use the DS browser guest only on a trusted network. The handheld's own page uses unencrypted HTTP and WebSocket. A guest can keep a copy of the game.

For DS, **Devices Connected** means the link is ready. After verification, the game starts in two seconds. **A** starts it immediately. **B** cancels. Open local wireless inside the game on both devices. Use a two-cartridge mode. Download Play and Nintendo online services are unavailable.

## Protect solo progress

A new ZyperNet match uses temporary saves, except GB and GBC on two handhelds and Nintendo DS, which play from each player's own. On Nintendo DS only the in-game save is the player's own: no state is saved or loaded in the match. The launcher keeps a running solo game paused during setup. Cancel to return to the game menu. On NES, SNES and N64, a phone or controller can also join a running game.

In a two-handheld match, press **MENU** for **Continue** and **Quit**. On NES, SNES, N64, GB, GBC and GBA, a pause stops both games, because each one needs the buttons of both players. The other handheld shows **The other player paused** until you continue. Hold **MENU** and **START** for one second to leave at once. When the link between two handhelds breaks, both games wait up to two minutes and go on by themselves when it is steady again ([how](../../tools/zypernet/MULTIPLAYER.md#a-link-that-breaks)). The broker removes temporary files when the session ends.

## Trace a session

- [ZyperNet](../../src/zypernet) owns every multiplayer connection: the rooms, the ways, the browser server, the PIN and the cable between two Game Boys. `make check-zypernet` fails when another file opens one.
- [System profiles](../../src/zypernet/profiles.h) map system tags to cores and transports. The [launcher](../../src/multiplayer_screen.c) selects a route and checks its requirements.
- The [broker](../../src/zypernet/broker.c) handles pairing, game checks and transfers. [Diatom](../../diatom/src/netplay.c) runs the game. The [standalone lab](../../tools/zypernet/README.md) runs separately.
- See the [mode map](../../tools/zypernet/MULTIPLAYER.md), [room lifecycle](../../tools/zypernet/ROOMS.md), [streaming protocol](../../tools/zypernet/STREAMING.md) and [DS browser adapter](../../tools/zypernet/ds/web/README.md).

## Test a change

Run the local checks from the repository root.

```sh
make check-zypernet
```

The DS screen test needs Node.js. Install OpenSSL and liblzma for the broker tests. The local controller checks need SDL2, SDL2_image and SDL2_ttf. Check the output for skipped tests.

Use `make zypernet-core-test` with the [test cores](../../tools/zypernet/cores.py). Test real games on two devices. Check cancellation, a missing game, a dropped connection and the original solo save.
