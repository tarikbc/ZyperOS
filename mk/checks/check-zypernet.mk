CHECKS += check-zypernet
#@ skips: mac linux
#| ZyperNet multiplayer on NES, SNES, Nintendo 64, GB, GBC, GBA and Nintendo DS. Two launchers and their brokers meet over loopback.
#| The guest picks the host by its name and nothing is asked after it: one that says nothing, one that speaks another
#| protocol and another version take no seat. Through a private relay both players compare a code.
#| A player who leaves says so, and is not over before the word is there: in each kind of match, on a wire that is
#| slow and goes away with the one who left, by the game, a signal or the launcher's end, the other launcher hears
#| of a player and not of a lost link; one that dies or a link that broke says nothing (`tools/zypernet/leave-check.py`).
#| DS checks cover cartridge streaming and radio packets.
#| A browser as the guest is `check-zypernet-web`'s and `check-zypernet-stream`'s.
#| Tests cover matching and missing games, a copy cut in its middle, cancellation and private session cleanup.
#| A simulated resident checks the phone, USB controller and Take Turns paths.
#| The tests check session setup, ROM transfers, checksums, controller ports,
#| late inputs, lost connections, state differences and video pacing for each guest.
#| The launcher's one request for the DS guest's page meets a site that is there, is down, sends on to
#| another one, is silent or has a certificate that nobody signed.
#| No source outside `src/zypernet` opens a connection between two players, serves the guest's page or makes its
#| PIN (`tools/zypernet/owner-check.py`): the connections and servers that are something else are listed there,
#| each with what it is for, and one of every kind that is put in must be found.

ZN_HEADERS = src/zypernet/zypernet.h src/zypernet/compare.h src/zypernet/framepace.h src/zypernet/capture.h src/cableid.h
ZN_DL = $(if $(filter Linux,$(shell uname -s)),-ldl,)

ZN_SDL := $(shell pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null && echo yes)
check-zypernet: $(ZN_OUT)/zypernet-check $(if $(ZN_TLS),$(ZN_OUT)/zypernet $(ZN_OUT)/zn-launcher-check $(ZN_OUT)/zn-page-check $(ZN_OUT)/zn-radio-check $(ZN_OUT)/zn-cartridge-check) \
                $(if $(ZN_SDL),$(ZN_OUT)/zn-local-check)
	@python3 -B $(ZN_LAB)/owner-check.py
	@$<
	@if command -v node >/dev/null; then node $(ZN_LAB)/ds/view-check.js; else echo "skipped: DS screen layouts, Node required"; fi
ifeq ($(ZN_TLS),yes)
	@$(ZN_OUT)/zn-radio-check
	@python3 -B $(ZN_LAB)/relay-check.py
	@python3 -B $(ZN_LAB)/cartridge-check.py $(ZN_OUT)/zn-cartridge-check
	@python3 $(ZN_LAB)/broker-check.py $(ZN_OUT)/zypernet
	@python3 -B $(ZN_LAB)/linked-check.py $(ZN_OUT)/zypernet
	@python3 -B $(ZN_LAB)/leave-check.py $(ZN_OUT)/zypernet
	@python3 -B $(ZN_LAB)/rooms-check.py $(ZN_OUT)/zn-launcher-check $(abspath $(ZN_OUT)/zypernet)
	@python3 -B $(ZN_LAB)/page-check.py $(ZN_OUT)/zn-page-check
else
	@echo "skipped: ZyperNet broker tests, OpenSSL and liblzma required"
endif
ifeq ($(ZN_SDL),yes)
	@$(ZN_OUT)/zn-local-check
else
	@echo "skipped: local multiplayer controls, SDL2 headers required"
endif

$(ZN_OUT)/zn-cartridge-check: $(ZN_LAB)/cartridge-check.c src/zypernet/cartridge.c src/zypernet/cartridge.h
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -o $@ $(filter %.c,$^) $$(pkg-config --cflags --libs libcrypto) -lz

# A pulse of 1 s and not the handheld's 5 s: three missed ones end a pair, and
# the check waits for that. At 200 ms an end that a busy computer left alone
# for 0.6 s ended too, and took the live pair with it.
$(ZN_OUT)/zn-radio-check: $(ZN_LAB)/radio-check.c src/zypernet/peer.c src/zypernet/heard.c src/cableid.c src/zypernet/radio.c src/zypernet/radio.h \
                          src/zypernet/peer.h src/zypernet/heard.h
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -DZN_RADIO_PULSE_MS=1000 -o $@ $(filter %.c,$^) $$(pkg-config --cflags --libs openssl)

$(ZN_OUT)/zn-launcher-check: $(ZN_LAB)/launcher-check.c src/zypernet/launcher/session.c src/zypernet/launcher/session.h src/zypernet/launcher/ways.h \
                             src/design.h src/zypernet/profiles.h src/spawn.c src/spawn.h FORCE
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -D_GNU_SOURCE -o $@ $(filter %.c,$^)

# The launcher's request for the guest's page, with the check as the site
$(ZN_OUT)/zn-page-check: $(ZN_LAB)/page-check.c src/zypernet/launcher/page.c src/zypernet/launcher/page.h src/zypernet/launcher/session.h \
                         src/net.c src/net.h src/monoclock.h
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -D_GNU_SOURCE -DZYPEROS_VERSION='"0.0.0"' -include stdlib.h -DMP_PAGE='getenv("ZN_TEST_PAGE")' -DMP_PAGE_WAIT_S=1 \
	      -o $@ $(filter %.c,$^)

$(ZN_OUT)/zn-local-check: $(ZN_LAB)/local-check.c src/multiplayer_local.c src/zypernet/launcher/session.c src/zypernet/launcher/session.h \
                          src/multiplayer_local.h src/zypernet/launcher/seats.h src/zypernet/profiles.h src/rmtree.c src/spawn.c FORCE
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -D_GNU_SOURCE -Wno-unused-parameter -o $@ $(filter %.c,$^) \
	      $$(pkg-config --cflags sdl2 SDL2_image SDL2_ttf)

$(ZN_OUT)/zypernet-check: $(ZN_LAB)/test.c $(ZN_CORE) $(ZN_HEADERS) $(ZN_SEATS) src/zypernet/launcher/seats.h FORCE
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -D_GNU_SOURCE -o $@ $< $(ZN_CORE) $(ZN_SEATS)

# No panel or window. Test the share shader against exact pixel values.
ifeq ($(shell uname -s),Linux)
ifeq ($(shell pkg-config --exists egl glesv2 gbm 2>/dev/null && test -f /usr/include/linux/udmabuf.h && echo yes),yes)
check-zypernet: check-zycap-gpu
.PHONY: check-zycap-gpu
check-zycap-gpu: $(ZN_OUT)/zycap-gpu-check
	@LIBGL_ALWAYS_SOFTWARE=1 $<
$(ZN_OUT)/zycap-gpu-check: tools/zycap-gpu-check.c src/zycap/gpu.c src/zycap/gpu.h src/zycap/source.h src/zycap/panel.h src/zypernet/capture.h
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -D_GNU_SOURCE -o $@ $< $$(pkg-config --cflags --libs egl glesv2 gbm)
endif
endif

# Developer binaries only. No launcher, image or default Diatom build links these.
.PHONY: zypernet-lab zypernet-core-test
zypernet-lab: $(ZN_OUT)/zypernet-lab

$(ZN_OUT)/zypernet-lab: $(ZN_LAB)/lab.c src/zypernet/radio.c src/zypernet/peer.c src/zypernet/heard.c src/zypernet/peer.h $(ZN_LAB)/play.c \
                         $(ZN_LAB)/play.h $(ZN_CORE) $(ZN_HEADERS) diatom/src/zip.c FORCE
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -DZN_SDL -Idiatom/include -Idiatom/src -o $@ \
	      $< src/zypernet/peer.c src/zypernet/heard.c src/zypernet/radio.c $(ZN_LAB)/play.c $(ZN_CORE) diatom/src/zip.c \
	      $$(pkg-config --cflags --libs openssl liblzma sdl2) -lz -lm $(ZN_DL)

zypernet-core-test:
	@python3 $(ZN_LAB)/cores.py
