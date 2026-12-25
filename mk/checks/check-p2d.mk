CHECKS += check-p2d
#| p2d, player 2's server, on the host against a feed of frames over real sockets: the page, `/`
#| and a phone's internet check sent to it, `/i18n.js` in the handheld's language or English;
#| anything but a WebSocket request on `/p2ws` refused, and any Origin but the page's own; frames
#| 30 a second and more while acked, never more than 2 unacked; the first guest told it is player 2
#| with the NES's buttons (509) or the share's (`p2d-feed --buttons`), its pad those buttons only,
#| let go after a second of silence and when it leaves; a second told it is taken while the first
#| plays on, and every newcomer told so even in a burst with no room to be told from; with
#| `--players 3` two browsers as players 2 and 3, each its own pad, bit in `guests` and frames
#| (unpacked to the feed's picture), a third taken, a freed port the next newcomer's; with `--moves`
#| (a system after the NES) frames with moves and WIDE ones, each to the pixel what the feed drew,
#| and with none the frames of more than 256 colors not sent and no new flag written; a guest
#| silent 5 s with a frame unacked dropped and one that acks kept; pings answered, a message the
#| page never sends closing it; the share removed, its magic cleared or a SIGTERM, the guest told
#| the game ended and p2d gone within a second, and gone with 1 after 5 s with no share; the DNS
#| answer; `p2d-feed`'s buttons, players and `--rgba` frames; with `--pin` (the network) the PIN
#| asked first, nothing to or from a browser before the right one, a wrong one told the tries left,
#| an address that waits 30 s after five in a row (the right PIN then too) while another address
#| plays and has its own count (`tools/p2door-check.c`, several addresses at once), no PIN taken
#| after ten in all for the PIN, from any addresses, 30 s later too, that count kept in `--wrong`'s
#| file and a p2d started again going on from it (a stop and a start gives no new count), a
#| browser silent at the door closed after 5 s, no PIN in the log, and with no `--pin` an `N` is
#| nothing
