CHECKS += check-sync
#| Sync's parts that need no handheld (`src/syncpair.c`, `src/syncrule.c`, `src/synclists.c`,
#| `src/syncgroups.c`, `src/syncfolders.c`, `src/syncconfl.c`): the six digits both handhelds show
#| when they pair (vectors from Python's hashlib, the same whichever asked, none for one device
#| twice or what is no ID); when Syncthing may run (never in a game, never without a network, a
#| phone's tethering one, under 20% off the charger and while Getting hot it waits); the ring, a
#| sync cut short in warning until it finishes, and the row's words; Favorites and Play Time
#| between two handhelds' own libraries (a favorite and its removal travel, the newer word wins,
#| a session added on the other and listed only by the one that played it, a second pass writes
#| nothing); the settings of the groups on (a shipped value never takes back a choice, a group
#| off takes nothing, nothing of one handheld's hardware in any file, the accounts only with
#| their group, the networks only the ones a handheld lacks); the folders other devices see (one
#| a system, the PSP's one, the states' without the library, Staggered for 30 days); two saves
#| of one game kept newer first, the pick under the save's name and the other in the older
#| copies, and one put back; the folders shared only with the devices the player confirmed (and the
#| handhelds a confirmed computer introduced), a pairing done only when Syncthing says so, a datagram's
#| "no" only from the pairing's address, and a REST path with a game's name in it encoded (a space, a
#| control byte or a # refused)

check-sync: build-native/sync-check
	@./build-native/sync-check

SYNC_CHECK_SRC := src/syncpair.c src/syncrule.c src/synclists.c src/syncgroups.c src/syncfolders.c \
                  src/syncconfl.c src/syncfile.c src/syncpeers.c src/stapi.c src/cableid.c src/db.c src/atomic.c

build-native/sync-check: tools/sync-check.c $(SYNC_CHECK_SRC) $(SYNC_CHECK_SRC:.c=.h) $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(MEDIA_SAN) \
	      -o $@ tools/sync-check.c $(SYNC_CHECK_SRC) $(I18N_SRC) -lsqlite3 -lpthread
