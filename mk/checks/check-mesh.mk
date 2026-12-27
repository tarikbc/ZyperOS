#@ skips: mac
CHECKS += check-mesh
#@ quiet
#@ handhelds
#| Private Network's parts that need no handheld (`src/meshrule.c`, `src/meshline.c`): when its program
#| may run (never in a game, never without a network or on a Wi-Fi that has the private network's own
#| addresses, 100.64.0.0/10; under 5% off the charger and while Getting hot it waits: 4% waits, 5%
#| runs) and the row's words for each; its status lines read (one cut anywhere, or of another shape,
#| leaves the last one; more devices than the page keeps, a long name cut between letters); a token as
#| a copy brings it (spaces, line ends, capitals) and what is none; one sealed by the page that the code opened (`src/meshseal.h`), and none that was changed, cut or sealed for another code; after a scan no open one; where a waiting sign-in goes, a new token refused while the known devices connect among them; which hosts the private network
#| carries (a listed device's address while it is up, never a name or a home's address); the devices page's focus, which stays on its device when others come or go; its interface,
#| which stays up through a lost Wi-Fi and a game, is no way to the internet; the log's line on how fast
#| a File Transfer connection was (`src/meshspeed.c`). Its engine
#| (`src/meshd.c`) with a stand-in for the program (`tools/mesh-fake.py`): nothing runs before a
#| sign-in, nor before the launcher's start is over unless the player opens it; stopped at every pass of a game and gone on after it; ended on such a Wi-Fi, turned off,
#| signed out (told first, killed when it answers nothing, its folder gone) and at the launcher's end;
#| a sign-out cut at any step is signed out at the next start, with nothing on the card, and a sign-in cut before it was one leaves nothing there either;
#| not started again pass after pass when it ends by itself; no pass waits for it; no token, name or
#| address on a command line or in the log; the word that names the network (`mesh_network`), the same
#| after a restart and another after each sign-in. And the program and the kernel's tunnel (`CONFIG_TUN`) in
#| every image a release builds whose handheld has a way to a network and a sum for each source it is built from (`tools/mesh-image-check.py`)

check-mesh: build-native/mesh-check build-native/meshd-check
	@./build-native/mesh-check
	@./build-native/meshd-check tools/mesh-fake.py
	@python3 tools/mesh-image-check.py

MESH_CHECK_SRC := src/meshrule.c src/meshline.c src/meshseal.c src/meshspeed.c src/cableid.c src/rajson.c
MESH_NET_SRC := src/net.c src/urlenc.c

build-native/mesh-check: tools/mesh-check.c $(MESH_CHECK_SRC) $(MESH_CHECK_SRC:.c=.h) $(MESH_NET_SRC) src/net.h $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(MEDIA_SAN) \
	      -DZYPEROS_VERSION='"check"' \
	      -o $@ tools/mesh-check.c $(MESH_CHECK_SRC) $(MESH_NET_SRC) $(I18N_SRC)

MESHD_CHECK_SRC := $(MESH_CHECK_SRC) src/meshd.c src/meshsvc.c src/meshsvc_meshnet.c src/db.c src/spawn.c

build-native/meshd-check: tools/meshd-check.c tools/meshd-waits.h $(MESHD_CHECK_SRC) src/meshd.h src/meshsvc.h $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(MEDIA_SAN) $(shell sdl2-config --cflags 2>/dev/null) \
	      -include tools/meshd-waits.h -o $@ tools/meshd-check.c $(MESHD_CHECK_SRC) $(I18N_SRC) -lsqlite3 -lpthread
