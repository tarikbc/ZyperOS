#@ skips: mac linux
CHECKS += check-hare
#| nothing on the file server is reachable without the PIN; the page is named after its link
#| (`/link.js`: the cable's or Wi-Fi's, never kept by a browser), and a web folder from before that
#| still serves its page; an upload or an update's file of an exact multiple of 128 KiB sent with
#| the page's trailer is stored to the byte, one sent plainly as sent, and one with a trailer it
#| cannot make sense of refused, the file of its name kept and no part-file left; an upload cut
#| halfway goes on from where it stopped to the byte (a wrong offset 409 with X-Upload-Have,
#| another file under the same name, a broken writer taken over, the trailer on a resumed tail, the
#| 30-minute keep on a fake clock, DELETE, File Transfer closed and opened again); stopping after the
#| files on their way, an upload on its way goes on and its answer says the handheld is closing
#| (X-Closing), while a new upload or download is refused (503) and `/api/state` says closing; a game in a
#| folder of games listed with its console's cover, a Mac's files never listed (hidden folders shown
#| or not), and a listing of `.media` with no covers named
#| for its pictures; every part-file the server makes is on its list before its first byte and off
#| it once gone (a batch leaves none, a renamed or moved folder's parts followed), and the open
#| removes the dead ones the list names, never a line outside the roots, with "..", through a link,
#| of a link, of no `.part` or with no end, and walks the roots only for a card with no list; the
#| second card (a handheld with a slot for one) a place after ROMs only while cardslot has a state, its
#| tree with no link followed or listed, its own room in `/api/state`, out with why (410) for every
#| route once its state says so, and let go of before Eject: no new upload, the uploads and downloads
#| on it ended, one that says which file it is paused with its part kept on the card; on either card
#| nothing outside it written, deleted or read and the server never held: a `.part` that is a link out
#| (fresh and resumed uploads), a folder swapped for a link between an upload's head and its body, a
#| link renamed, moved into or deleted, a folder with a link in it deleted whole, a socket (a device
#| node as root) and a FIFO for a download, a resume and an upload; a folder the card will not open or
#| describe (a damaged card's EIO; one with no read or search permission stands in) listed in its parent
#| with the rest, and opening it says why
