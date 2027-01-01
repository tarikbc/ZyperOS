CHECKS += check-share
# The two ends have 300 s for 4096 files. Keep that transfer off the
# all-core screenshot pool, as for the other heavy checks.
#@ slots: 1
#| Share Games' two ends on the host (`src/share.h`), each over a scratch card, on loopback: the
#| receiver found (WHO, HERE), the offer named and its list posted to File Transfer's server in
#| its share mode, each game judged against the receiver's card (new, Already here by both ends'
#| sums, Another copy here left as it is, No room past the card's room, a BIOS file it lacks for a
#| game that goes, one it has never sent), Not Now said to the sender, Take Them: every file it took
#| there to the byte and nothing it did not take accepted (another path, another size, a listing,
#| a download, a delete, the page; a wrong token), a game on its shelf as each one lands, a
#| connection cut halfway going on from the byte kept, Stop After This Game and Cancel Now (its
#| part deleted there), the Card row changed while a game is Already here, and a game with a
#| percent sign in its name; then plain files and folders (Files' Send to a Handheld,
#| `share_send_paths`): one in a File Transfer root to the same place there and one of the card's
#| top to `Received/`, judged a file at a time (new, Already here by sums, Another copy here never
#| replaced, a file where a folder would go and a folder that is a link there never written
#| through), No room for an item whole with nothing of it made, a cut, Stop After This and Cancel
#| Now, a send stopped halfway into its second file counting the first one's bytes alone from the moment
#| it says its end, names in the ten languages and with `%`, `+`, `#`, `&`, an empty file, 1024 files in one
#| offer and 1025 or 49 items refused before it, the second card to the other's or to
#| `Received/`, and nothing of another card put in its slot since its paths were judged,
#| nor anything written onto another card put in the receiver's slot, or over a file that came to a place, after Take Them;
#| what is never sent from (ZyperOS and what an update keeps beside it, TortOS, Apps, the user data and states, Emulators, Developer, on either
#| card, dot folders, `..`, a link, off the card) refused by the sender, every path judged before a folder is read, what is closed to
#| user 0 with no capability by its mode refused by its own path and left out of its folder,
#| a name the disk opens and its folder does not list refused (on a disk that ignores capitals), and, in a list forged by the check's
#| own client, by the receiver whole (400), its offer over at once; a name is plain bytes, never an escape (`100%.gba`,
#| `a%20b`, `50%25` and `gamelist%2exml` land under exactly those names, and a link that would
#| decode to another names no file of the share), one as long as a card keeps goes and a path too
#| long to ask the server for is refused before anything is sent; a part a share that died left in `Received/` removed by File
#| Transfer's next open, whose page reaches nothing there; where a share may write as the
#| receiving handheld says it (`place_ok`, asked for every file and again at Take Them): a game
#| for a refused folder or a system with no folder here, a BIOS file of a refused name, a plain
#| item into a system of programs or, with nobody to say, under `Bios/`, and a row with one file
#| allowed and one refused, each "not taken here" whole with nothing written or accepted and the
#| send done with the rest; and a share that is over closing by itself: its sender gone while it
#| was asked, taken back before an answer, or ended and never closed, the handheld listens again
#| and hears the next offer; the receiver's Cancel Now and Stop After This said to the sender,
#| which ends stopped at once (before it heard Take Them too, and with the receiver's server gone just
#| after it refused a file), with no folder left for a row that never started; the sender's rows
#| saying what the receiver decided; after Not Now the same address not asked again at once; sizes
#| that would wrap a sum left as No room; WHO to each network's own broadcast address, held to
#| the machine's `getifaddrs`; a sender at another address taken only with the share's token; a game a
#| part of which is here (a send that stopped, no cover, a cover of its own) offered for the rest, the file
#| it starts by never there without the others of a loose disc cut or cancelled halfway,
#| nothing of it replaced, and a part of another copy left as it is; sums that take longer
#| than an offer waits for its sender, and B while they are made; a file that gets shorter on the
#| sender's card as it goes; and a
#| receiver that lies (a server of the check's own): more sums asked for than files offered, a file
#| that is none of the offer, an answer cut in the middle of a line, a Take Them with a file, a
#| row, a size, a place or a token that is none or that the network cut short, more or less of a
#| file held than there is, a port that is none, a file it never takes more of or refuses
#| to speak of; and a
#| sender that lies past its list: a link longer than any path, that begins as a file it was given, a
#| second list that ends after the first was taken, sizes, times and sums that are no numbers, names
#| longer than their room

SHARE_HARE_SRC = src/hare.c src/shotname.c src/sheet.c $(CARD2IO_SRC) src/clients.c src/httpd.c src/cardwork.c src/xfer.c src/card2.c \
                 src/mp4lib.c src/vidname.c src/captive.c src/atomic.c $(HARE_GAME_MEDIA) $(HARE_CARD2_LIB) $(I18N_SRC)

check-share: build-native/share-serve build-native/share-send build-native/portal-serve
	@python3 tools/share-check.py

build-native/share-serve: tools/share-serve.c src/share.c src/share.h src/sendplan.h $(SHARE_HARE_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE -O1 -g -DHARE_PORTS=0 \
	      -DPICK_TMP='"$(CURDIR)/build-native/share-serve-albumpick"' \
	      -DART_NAMES_TMP='"$(CURDIR)/build-native/share-serve-artnames"' \
	      -o $@ tools/share-serve.c src/share.c $(SHARE_HARE_SRC) -lz -lm -lsqlite3 -lpthread

build-native/share-send: tools/share-send.c src/share.c src/share.h src/sendplan.c src/sendplan.h $(SHARE_HARE_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE -O1 -g -DHARE_PORTS=0 \
	      -DPICK_TMP='"$(CURDIR)/build-native/share-send-albumpick"' \
	      -DART_NAMES_TMP='"$(CURDIR)/build-native/share-send-artnames"' \
	      -o $@ tools/share-send.c src/share.c src/sendplan.c $(SHARE_HARE_SRC) -lz -lm -lsqlite3 -lpthread
