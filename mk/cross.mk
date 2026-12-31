# plastron's build runs this (its package/zyperos/zyperos.mk): CC is its
# cross-compiler, and SYSROOT its staging directory, which holds the same SDL2
# and FFmpeg the device's system is built with, so what links is what runs.
BUILD := build
# Every device shares src/*.c; DEVICE picks the device built for.
DEVICE ?= brick
# The string tables are generated, not committed (Makefile, I18N_SRC), so
# they are named on their own: the wildcard is read before they exist. Their
# rule is below the first target.
I18N_TABLES := src/i18n_tables.c
# The device's build (config/device/<id>.mk, from src/device/<id>_build.c):
# the baseline its code is built for, the platform layer it runs (its
# backend: its own, or the one whose board it shares, the Brick's for the
# Smart Pro) and the helpers its payload carries
include config/device/$(DEVICE).mk
MCPU := -mcpu=$(ZYDEV_MCPU)
# and its profile (src/device/profile.h), the one the build is for
# The profile with what it names: its 3D drawing and the core options
# measured on it. Plain data, no SDL: portkeys links the same (below)
# The handhelds this image carries too (config/handhelds: a line "id image",
# the R36S Plus on the R36S's), each with a profile and a drawing of its own
# on the image's build: linked beside its own, and the launcher wears the one
# the boot names (src/profile.c, ZYPEROS_IMAGE_CARRIES below)
ZYDEV_CARRIED := $(shell awk '{ sub(/\#.*/, "") } NF == 2 && $$2 == "$(DEVICE)" { print $$1 }' config/handhelds)
PROFILE_SRC := src/device/$(DEVICE)_profile.c src/device/td_model.c $(wildcard src/device/$(DEVICE)_model.c) \
               $(foreach d,$(ZYDEV_CARRIED),src/device/$(d)_profile.c $(wildcard src/device/$(d)_model.c)) \
               src/device/pixel2_coreopts.c \
               $(filter-out src/device/pixel2_coreopts.c,$(wildcard src/device/$(ZYDEV_BACKEND)_coreopts.c))
# and what reads its sticks for the stick calibration, where its build names
# one (ZYDEV_STICKS, src/device/build.h's `sticks`: src/device/<it>_sticks.c).
# src/zycast/castfind.c reads a TV's answer for Share Screen's list (src/tvfind.c).
SRC := $(I18N_TABLES) $(filter-out $(I18N_TABLES),$(wildcard src/*.c)) $(wildcard src/ds/*.c) src/device/$(ZYDEV_BACKEND).c \
       $(wildcard src/device/$(ZYDEV_BACKEND)_hw.c) $(PROFILE_SRC) src/zycast/castfind.c \
       $(if $(ZYDEV_STICKS),src/device/$(ZYDEV_STICKS)_sticks.c)
CC ?= aarch64-linux-gnu-gcc

VERSION ?= 0.0
CFLAGS := -DZYPEROS_VERSION='"$(VERSION)"' -O2 -ffunction-sections -fdata-sections $(MCPU) -Wall -Wextra -Wno-unused-parameter -std=gnu11 \
          -I$(SYSROOT)/usr/include/SDL2 -D_GNU_SOURCE
# No undefined symbols allowed, in this code or in the libraries it links:
# SYSROOT has SDL and everything SDL needs, so the link checks that ZyperOS uses
# no function the system's libraries lack, and that those libraries resolve.
LDFLAGS := -L$(SYSROOT)/usr/lib -Wl,-rpath-link,$(SYSROOT)/usr/lib
# The functions a start asks for, together at the file's front, where the
# handheld has them measured (binutils 2.43 on takes the list)
ifneq ($(wildcard mk/start-order-$(DEVICE).ld),)
LDFLAGS += -Wl,--section-ordering-file=mk/start-order-$(DEVICE).ld
endif
# liblzma for a CHD's LZMA hunks (src/chd.c): the system's, which FFmpeg
# already needs, so it costs the image nothing
LDLIBS := -lSDL2 -lSDL2_image -lSDL2_ttf -lsqlite3 -lz -llzma -lasound -lpthread -lm

# The ScreenScraper developer pair, from the environment into a GENERATED
# HEADER rather than onto the compile line.
#
# -DSS_DEVPASS='"..."' would work and would put the password in an argument
# make echoes on every build, into the terminal and into any log the build is
# piped to. The header goes under $(BUILD), which is gitignored, is written
# with a 077 umask, and is replaced only when its contents change so an
# unchanged environment does not force a relink.
#
# AN UNSET ENVIRONMENT IS A SUPPORTED BUILD. Both come out empty, ss_have_dev()
# is false, and the launcher scrapes from libretro alone - so a stranger
# cloning this repository gets a launcher that works. The credentials are never
# committed. That keeps them out of public repositories, where they are
# harvested; it is no secret from anyone holding a built card (src/ss.h).
CREDS := $(BUILD)/ss_creds.h
CFLAGS += -I$(BUILD)
# src too, so a device file in src/device/ includes the shared headers by name
CFLAGS += -Isrc
# The device's profile is the one in force (src/profile.c), and its id
# names its card folder (.userdata/<id>), for a platform layer two devices
# share (tools/devices-check.c holds each profile's folder to its id)
CFLAGS += -DZYPEROS_PROFILE=device_profile_$(DEVICE) -DZYPEROS_DEVICE_ID='"$(DEVICE)"'
# and the profiles of the handhelds its image carries, linked beside it
# (src/device/handhelds.h's ZY_CARRIED_BY_<id>, empty for most)
CFLAGS += -DZYPEROS_IMAGE_CARRIES=ZY_CARRIED_BY_$(DEVICE)
# A test kit's build (src/kit.h; docs/building.md, "Test kits"): a VERSION
# with "-kit" in it (tools/release.sh --kit, such as 1.0.7-kit.1) defines
# ZYPEROS_KIT_BUILD and links the device's kit file, src/device/<id>_kit.c,
# where it has one, <id> being its platform layer's (ZYDEV_BACKEND): a
# handheld on another's layer runs that layer's kit. A release's VERSION never
# has it, so a release compiles the same objects with the same line as if
# neither existed (make check-kitbuild). The host's build (mk/native.mk) is
# never a kit.
ifneq ($(findstring -kit,$(VERSION)),)
CFLAGS += -DZYPEROS_KIT_BUILD
SRC += $(wildcard src/device/$(ZYDEV_BACKEND)_kit.c)
endif
# Report a Bug's Board (src/reportlink.h): zyperos.com/board, or for a test
# build the try-out's, `make BOARD_URL=https://.../board`. On the compile line,
# so a build with another one compiles every object again ($(OBJ)/flags); a
# release names none.
ifneq ($(BOARD_URL),)
CFLAGS += -DZYPEROS_BOARD_URL='"$(BOARD_URL)"'
endif

.PHONY: creds
creds:
	@mkdir -p $(BUILD)
	@umask 077; { \
	  echo '/* Generated by the build from the environment. Not in the'; \
	  echo '   repository, and not a secret from anyone holding the card:'; \
	  echo '   see src/ss.h. */'; \
	  printf '#define SS_DEVID   "%s"\n' "$$(printf '%s' "$$SS_DEVID"   | sed 's/[\\"]/\\\\&/g')"; \
	  printf '#define SS_DEVPASS "%s"\n' "$$(printf '%s' "$$SS_DEVPASS" | sed 's/[\\"]/\\\\&/g')"; \
	} > $(CREDS).new
	@cmp -s $(CREDS).new $(CREDS) 2>/dev/null || mv -f $(CREDS).new $(CREDS)
	@rm -f $(CREDS).new

# tools/i18n.py writes the string tables whenever res/strings or the script
# is newer, so a tree fresh from git builds (Makefile, I18N_SRC)
$(I18N_TABLES): res/strings $(wildcard res/strings/*.txt) tools/i18n.py
	@python3 tools/i18n.py
# It writes src/i18n_ids.h as well (committed, and rewritten only when the
# strings' IDs change). Named here as made with the tables, so make looks at
# its time again after the script ran: an object that includes it is
# compared with the new IDs, not with the time make saw before.
src/i18n_ids.h: $(I18N_TABLES) ;

# The launcher: one object a source file, under $(BUILD)/obj, so a change to
# one file compiles that file alone and make -j compiles the rest at once.
# Then one link, the objects in SRC's order and with the flags the single
# command had (CFLAGS too, which the compiler driver can pass on to the
# linker), so the program is the same bytes as when SRC was compiled and
# linked in one command. Each object's headers are the ones its compile read (-MMD, its .d
# file beside it; -MP so a header taken away does not stop the build).
OBJ := $(BUILD)/obj
OBJS := $(patsubst src/%.c,$(OBJ)/%.o,$(SRC))

# The compile line itself (VERSION, CC, SYSROOT and the device's -mcpu among
# it), so a build with another one compiles every object again. Written every
# build and moved into place only when it changed, as the creds header is.
$(OBJ)/flags: FORCE
	@mkdir -p $(@D)
	@printf '%s\n' '$(subst ','\'',$(CC) $(CFLAGS))' > $@.new; \
	 cmp -s $@.new $@ 2>/dev/null || mv -f $@.new $@; rm -f $@.new

# The string tables and the ScreenScraper header before any compile,
# order-only (their times alone rebuild nothing): the first build has no .d
# file to say which object includes them. And src/i18n_ids.h, by that name,
# a prerequisite of every object: an object can reach it as
# src/ds/../i18n_ids.h, which make takes for another file, looked at before
# the script ran, so new IDs would leave that object stale until the next
# build. Half the objects read it, and new IDs are rare.
$(OBJ)/%.o: src/%.c $(OBJ)/flags src/i18n_ids.h | $(I18N_TABLES) $(CREDS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

# The build's own number, in the program's first page: the start's first
# program tells the card's launcher from the image's by that page
$(BUILD)/zyperos.elf: $(OBJS) $(wildcard mk/start-order-$(DEVICE).ld)
	$(CC) $(CFLAGS) $(LDFLAGS) -Wl,--build-id=sha1 -o $@ $(OBJS) $(LDLIBS)

-include $(OBJS:.o=.d)

.PHONY: FORCE
FORCE:

# mp4d, the engine of MP4 (the media player, once the audio player Muse): a
# second binary, not part of zyperos.elf - SRC above is src/*.c, which does not
# descend into src/mp4d/. Linked against the FFmpeg and ALSA in SYSROOT;
# swscale for the odd video whose pictures are not 8-bit 4:2:0 (src/mp4d/vid.c),
# and src/mp4frame.h, the pictures' shared layout, is the launcher's too, as
# src/eqdsp.h, the equalizer's five bands, is, and src/xrunburst.h, its
# underruns in one line a burst, is Diatom's.
# The music index's file (src/mp4index.c, written whole through
# src/atomic.c) is the launcher's too, which loads what MP4 wrote, and
# src/subs.c reads a text track's words for both.
MP4D_SRC := $(wildcard src/mp4d/*.c) src/mp4index.c src/subs.c src/atomic.c
$(BUILD)/mp4d: $(MP4D_SRC) $(wildcard src/mp4d/*.h) src/mp4frame.h src/monoclock.h src/eqdsp.h \
               src/xrunburst.h src/mp4index.h src/mp4ext.h src/subs.h src/atomic.h src/mixbus.h src/mixsession.h src/locallevel.h src/mixlevels.h src/btvol.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Wno-unused-parameter -std=gnu11 \
	      -D_GNU_SOURCE -I$(SYSROOT)/usr/include $(LDFLAGS) -o $@ $(MP4D_SRC) \
	      -lavformat -lavcodec -lavfilter -lswscale -lswresample -lavutil -lasound -lpthread -lm

# zyrec, a screen recording's encoder (src/zyrec/zyrec.c): a program of its
# own beside mp4d, which Diatom starts for the length of one (the path is the
# launcher's word, RUN rec=). The same FFmpeg for the file and its sound, and
# x264 for the picture, linked in: the system has no library of it.
# src/recproto.h is what it and Diatom say to each other. -O3 for the frame's
# conversion (src/zyrec/picture.c), which the compiler makes vectors of.
ZYREC_SRC := $(wildcard src/zyrec/*.c)
X264_A ?= $(SYSROOT)/usr/lib/libx264.a
$(BUILD)/zyrec: $(ZYREC_SRC) $(wildcard src/zyrec/*.h) src/recproto.h src/capshare.h
	mkdir -p $(BUILD)
	$(CC) -O3 $(MCPU) -Wall -Wextra -std=gnu11 \
	      -D_GNU_SOURCE -I$(SYSROOT)/usr/include $(LDFLAGS) -o $@ $(ZYREC_SRC) \
	      $(X264_A) -lavcodec -lswresample -lavutil -lpthread -lm

# zycap, the whole system's picture and sound for a recording or a stream
# (src/zycap/zycap.c, src/capshare.h): the panel by the GPU, the sound from
# the codec's ring. -O3 for the CPU's way with a picture (cpuread.c). On the
# A133 handhelds the panel is a framebuffer and no DRM one: fb/fbdev.c reads
# it by the CPU, in place of the four files of the DRM one, and no GPU library
# is linked. It has the version, since a test version tries something there that
# a release does not: made again for another one (the launcher's flags), so no
# release has a test version's.
ZYCAP_DRM_SRC := $(addprefix src/zycap/,handheld.c panel.c gpu.c cpuread.c)
ifeq ($(ZYDEV_BACKEND),brick)
ZYCAP_SRC := $(filter-out $(ZYCAP_DRM_SRC),$(wildcard src/zycap/*.c)) src/zycap/fb/fbdev.c
ZYCAP_LIBS :=
else
ZYCAP_SRC := $(wildcard src/zycap/*.c)
ZYCAP_LIBS := -lEGL -lGLESv2 -lgbm
endif
$(BUILD)/zycap: $(ZYCAP_SRC) $(wildcard src/zycap/*.h src/zycap/fb/*.h) src/capshare.h src/recplane.h src/sunxi_layer.h $(OBJ)/flags
	mkdir -p $(BUILD)
	$(CC) -O3 $(MCPU) -Wall -Wextra -std=gnu11 -D_GNU_SOURCE -DZYPEROS_VERSION='"$(VERSION)"' \
	      -I$(SYSROOT)/usr/include -I$(SYSROOT)/usr/include/libdrm $(LDFLAGS) -o $@ $(ZYCAP_SRC) \
	      $(ZYCAP_LIBS) -lasound -lpthread -lm

# p2d, NES player 2's server (src/p2d/main.c): a program of its own beside
# the launcher, started by it for a game with a guest, so the network is on
# neither the game's thread nor the launcher's loop. SRC above does not
# descend into src/p2d/; the launcher's httpd and captive.c are linked in
# again, and zlib for the frames.
P2D_SRC := $(wildcard src/p2d/*.c) src/httpd.c src/cardwork.c src/captive.c src/captivedns.c src/sha1.c
$(BUILD)/p2d: $(P2D_SRC) $(wildcard src/p2d/*.h) src/httpd.h src/captive.h src/captivedns.h src/p2share.h \
              src/monoclock.h src/xfer.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Wno-unused-parameter -std=gnu11 \
	      -D_GNU_SOURCE -I$(SYSROOT)/usr/include $(LDFLAGS) -o $@ $(P2D_SRC) -lz -lpthread

# Share Screen's two senders, programs of their own beside the launcher, which
# starts them (src/shareview_screen.c), each with the capture's card (src/zycap/card.c): zystream to browsers (src/zystream/main.c),
# with the launcher's httpd and p2d's SHA-1, and zycast to a TV
# (src/zycast/main.c), with zystream's reader of the capture and its encoder.
# zycast is made only for a handheld whose helpers name it
# (src/device/build.h, DEV_SHARE_TV); make check-zycast builds and tries it on a computer.
# x264 and Opus are linked in, from the sysroot's static libraries: no system
# has a library of either, so a card that is newer than its system still
# shares. OpenSSL and zlib are the system's own, as for System Update.
X264_A ?= $(SYSROOT)/usr/lib/libx264.a
OPUS_A ?= $(SYSROOT)/usr/lib/libopus.a
SCREENSHARE_CFLAGS = -O2 $(MCPU) -Wall -Wextra -Wno-unused-parameter -std=gnu11 -D_GNU_SOURCE \
               -I$(SYSROOT)/usr/include -I$(SYSROOT)/usr/include/opus
ZYSTREAM_SRC := $(wildcard src/zystream/*.c) src/zycap/card.c src/httpd.c src/cardwork.c src/sha1.c
$(BUILD)/zystream: $(ZYSTREAM_SRC) $(wildcard src/zystream/*.h) src/zycap/card.h src/capshare.h src/httpd.h src/sha1.h \
                   src/monoclock.h src/xfer.h
	mkdir -p $(BUILD)
	$(CC) $(SCREENSHARE_CFLAGS) $(LDFLAGS) -o $@ $(ZYSTREAM_SRC) \
	      $(X264_A) $(OPUS_A) -lssl -lcrypto -lz -lpthread -lm

ZYCAST_SRC := $(wildcard src/zycast/*.c) src/zystream/source.c src/zystream/encoder.c src/zycap/card.c src/rajson.c src/mdns.c
$(BUILD)/zycast: $(ZYCAST_SRC) $(wildcard src/zycast/*.h) src/zystream/source.h src/zystream/encoder.h src/zycap/card.h \
                 src/capshare.h src/rajson.h src/mdns.h
	mkdir -p $(BUILD)
	$(CC) $(SCREENSHARE_CFLAGS) $(LDFLAGS) -o $@ $(ZYCAST_SRC) \
	      $(X264_A) $(OPUS_A) -lssl -lcrypto -lpthread -lm

# Registers a do-nothing media player with BlueZ so a headset's absolute
# volume is not dropped, and hands a headset's keys to MP4; see the file.
# Linked against SYSROOT's libdbus, whose arch header lives under lib.
# The handheld's volume keys while a port runs, ZyperOS and Diatom being
# stopped then, and the volume bar over the port (tools/portkeys.c, started by
# launch.sh). The launcher's key repeat and level rules (tools/pkkeys.c), and its bar, its theme rule
# (src/theme.c, for Auto's hours) and the theme file the bar falls back on,
# Date & Time's zone list (src/clock.c), the settings it reads for the bar
# (tools/pkset.c) and SQLite for them, the side lights' line for a level
# (src/sidelights.c), the heat warning's rules (src/heat.c) at Slow Down At's degrees (src/throttle.c), the boost past the top (src/boost.h,
# its gain in src/eqdsp.h's shared file), and the battery run flat's (src/battempty.c);
# no SDL. Over your PICO-8, SELECT's hotkeys by Diatom's own chord rule
# (tools/pkhot.c, diatom/src/chord.c), its keyboard for CTRL-R
# (tools/pkkbd.c), Auto Off's clock (src/idle.c), where PICO-8 draws, for a
# screenshot (src/p8draw.c, src/dmodefit.c), its Next Shader (src/p8fx.c,
# src/p8fx_step.c), and the screenshot's crop, its PNG with zlib and its
# pop-up (tools/pkshot.c), and the pad it gives PICO-8 while it holds the
# joypad for the hotkeys (tools/pkvpad.c), and a port's copy of the joypad
# while it holds the joypad itself (tools/pkcopy.c); a screenshot's buzz and shutter
# (tools/pkfeel.c, the launcher's settings; tools/pkshutter.c, the interface
# sounds' WAV and mix, src/uisound.c, played through src/pcm_out.c's alsa-lib
# output on a thread of its own). Developer SSH for the port's length
# (tools/pkssh.c), on the launcher's own sshlink, its run folder's clean and zyperos.local (src/sshlink.c,
# src/rmtree.c, src/mdns.c). The bar's colors are src/design.h's,
# which osdbar.h, theme.h and themefile.h include, so it is listed beside
# them: a token changed there rebuilds this. The string tables (src/i18n.h)
# because those files name their rows' words through them; read-only data
# with no relocations, so portkeys pays file size, not memory or start time.
# Over your PICO-8, the low-battery disc and On-Screen Stats in one picture
# with the bar (tools/pkover.c): the line src/hud.c's, its settings' words
# src/hudmenu.c's, the battery's rule src/status.c's. The in-game menu on a
# framebuffer panel, its frame kept and put back (tools/pkfb.c). And where the
# display has a layer of its own for the overlay (the A133's display engine,
# tools/pkdev.h's pkdev_layer), the picture on it (tools/pklayer.c) and the
# engine's layer and ION buffers (tools/pklayer_sunxi.c, src/sunxi_layer.h),
# built for every handheld as tools/pkfb.c is. The screenshot's hold, which
# records the screen, through the launcher's own end of it (src/sysrec.c). And the motor run for an app
# that asked for it (tools/pkrumble.c, the rules; the pipe is src/zyrun.h's).
PORTKEYS_SRC_rg35xxsp := src/charging_rule.c
PORTKEYS_SRC := $(PORTKEYS_SRC_$(ZYDEV_BACKEND)) tools/portkeys.c tools/pksend.c src/sendlink.c tools/pkkeys.c tools/pkset.c src/audioout.c src/osdbar.c src/theme.c \
                src/themefile.c src/look.c src/clock.c src/sidelights.c src/i18n.c src/i18n_tables.c src/heat.c src/throttle.c \
                src/powerhold.c tools/pkssh.c src/sshlink.c src/rmtree.c src/mdns.c src/panelgamma.c src/battempty.c \
                tools/pkhot.c diatom/src/chord.c tools/pkkbd.c src/idle.c src/p8draw.c src/dmodefit.c \
                src/p8fx.c src/p8fx_step.c tools/pkover.c src/hud.c src/hudmenu.c src/status.c tools/pkshot.c \
                tools/pkvpad.c tools/pkcopy.c tools/pkmotor.c tools/pkdrew.c tools/pkfeel.c tools/pkrumble.c tools/pkline.c tools/pkshutter.c src/uisound.c src/pcm_out.c src/btvol.c src/menukeys.c src/menubutton.c src/ctl.c \
                src/hotkeys.c src/thermal.c tools/pkdev.c tools/pkdev_$(ZYDEV_BACKEND).c tools/pkfb.c tools/pklayer.c \
                tools/pklayer_sunxi.c src/profile.c src/sysrec.c src/capsay.c src/spawn.c src/recpill.c src/outpad.c src/stickpad.c $(PROFILE_SRC)
# The handheld it is for: its profile (its table of codes, its thermal
# zones, its battery's empty voltage) and how its hardware is driven,
# tools/pkdev_<backend>.c with its levels header (tools/pkdev.h); the R36S's
# is the Pixel 2's file with its own levels (tools/pkdev_r36s.c). And the
# profiles its image carries, the one the boot names worn as the launcher
# wears it (src/profile.c), for its glass: the launcher's canvas on it
$(BUILD)/portkeys: $(PORTKEYS_SRC) tools/pkline.h tools/pksend.h src/sendlink.h tools/pkkeys.h src/keyrepeat.h tools/pkset.h src/osdbar.h src/canvasfit.h src/theme.h src/themefile.h \
                   src/clock.h src/design.h src/look.h src/audioout.h $(wildcard src/device/$(ZYDEV_BACKEND)_levels.h) src/device/rk817_levels.h src/device/usbdac_levels.h \
                   src/pixel2speaker.h \
                   tools/pkdev_pixel2.c \
                   tools/pkdev.h tools/pkdrew.h src/portwhy.h src/portclosed.h tools/pkdrm.h tools/pkfb.h tools/pklayer.h src/sunxi_layer.h src/thermal.h src/device/profile.h src/device/devinput.h src/sidelights.h \
                   src/heat.h src/throttle.h src/portmenu.h src/powerhold.h tools/pkssh.h src/sshlink.h src/rmtree.h src/mdns.h \
                   src/panelgamma.h src/boost.h src/locallevel.h src/eqdsp.h src/battempty.h src/status.h tools/pkhot.h \
                   diatom/src/chord.h tools/pkkbd.h src/idle.h src/p8draw.h src/dmodefit.h src/p8fx.h \
                   tools/pkover.h src/hud.h src/hudglyphs.h src/hudmenu.h tools/pkshot.h tools/pkvpad.h tools/pkcopy.h tools/pkmotor.h diatom/port/brick_motor.h src/portpad.h \
                   src/ctl.h tools/zychord.h tools/pkfeel.h tools/pkrumble.h src/zyrun.h tools/pkshutter.h src/uisound.h src/pcm_out.h src/btvol.h \
                   src/mixbus.h src/mixsession.h src/mixlevels.h src/eq.h \
                   src/device/brick_motorpin.h src/speakerquiet.h src/shareidle.h src/shareevents.h src/screenshare.h src/fileio.h src/device/handhelds.h src/device/evown.h src/device/outread.c src/outpad.h src/stickpad.h tools/pkusb.h \
                   src/sysrec.h src/capshare.h src/capsay.h src/spawn.h \
                   src/recpill.h src/hudglyphs.h src/sharesign.h src/sharetie.h src/recplane.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -std=gnu11 -D_GNU_SOURCE -Isrc -Idiatom/src -Idiatom/include -I$(SYSROOT)/usr/include \
	      -DZYPEROS_PROFILE=device_profile_$(DEVICE) -DZYPEROS_IMAGE_CARRIES=ZY_CARRIED_BY_$(DEVICE) $(LDFLAGS) \
	      -o $@ $(PORTKEYS_SRC) -lsqlite3 -lz -lasound -lpthread -lm

# Your PICO-8's Shader and Border (src/p8fx.h, DESIGN.md 11.55): a library
# pico8_64 loads before the system's SDL2 (LD_PRELOAD, sd/zyperos/PICO-8.sh),
# which draws PICO-8's screen through Diatom's own shaders
# (diatom/port/gles_shaders.h) with the Border under it (Diatom's blur and its
# picture file, diatom/src/border.c), the shaders by Diatom's names for them
# (diatom/src/scale.c). SDL's functions and GL's are looked up as it runs, as
# SDL's renderer looks up GL's, so it links libdl alone: where SDL or GL is not
# what it needs, it loads and does nothing. tools/p8fx-gl-check.py builds the
# same files for the computer it runs on.
P8FX_SRC := src/p8fx/shim.c src/p8fx.c diatom/src/scale.c diatom/src/border.c
$(BUILD)/p8fx.so: $(P8FX_SRC) src/p8fx.h src/strength.h src/i18n_ids.h diatom/port/gles_shaders.h \
                  diatom/src/border.h diatom/src/diatom.h diatom/include/diatom_port.h
	mkdir -p $(BUILD)
	$(CC) -shared -fPIC -fvisibility=hidden -O2 $(MCPU) -Wall -Wextra -Wno-unused-parameter -std=gnu11 -D_GNU_SOURCE \
	      -Isrc -Idiatom/include -Idiatom/src -I$(SYSROOT)/usr/include/SDL2 -I$(SYSROOT)/usr/include \
	      $(LDFLAGS) -o $@ $(P8FX_SRC) -ldl

# MENU+START held a second, back to the home from anything (tools/zyhome.c),
# run by launch.sh beside everything. Its MENU and START, and HOME where a
# handheld has a key for it, are the image's, from its input table
# (src/device/<id>_input.h, its value <ID>_IMAGE_INPUT: every code the pads
# of the handhelds the image carries send, the Brick Pro's HOME on the
# Brick's), which may be its backend's (the Smart Pro's includes
# brick_input.h)
ZYHOME_INPUT := $(shell echo $(DEVICE) | tr a-z A-Z)_IMAGE_INPUT
$(BUILD)/zyhome: tools/zyhome.c tools/zychord.h src/ctl.c src/ctl.h \
                 src/device/$(DEVICE)_input.h $(wildcard src/device/$(ZYDEV_BACKEND)_input.h) \
                 src/device/devinput.h src/device/evcode.h src/device/evown.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -std=gnu11 -Isrc \
	      -DZYHOME_INPUT_H='"device/$(DEVICE)_input.h"' -DZYHOME_INPUT=$(ZYHOME_INPUT) \
	      $(LDFLAGS) -o $@ tools/zyhome.c src/ctl.c

# The two serial halves as one gamepad (tools/sppad.c), which the system's
# start script runs before ZyperOS (plastron's package/zyperos): the
# handheld's own board, tools/sppad_<id>.c, named to it as SP_BOARD
SPPAD_SRC := tools/sppad.c tools/sppad_frame.c tools/sppad_ctl.c tools/sppad_$(DEVICE).c
$(BUILD)/sppad: $(SPPAD_SRC) tools/sppad.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -D_GNU_SOURCE -DSP_BOARD=sp_board_$(DEVICE) \
	      $(LDFLAGS) -o $@ $(SPPAD_SRC)

# This handheld's own place on its USB cable's network (src/cableid.h), for
# plastron's gadget scripts at boot: every device's, part of the system as
# sppad is (plastron's package/zyperos), since they run it before ZyperOS
$(BUILD)/cableid: tools/cableid.c src/cableid.c src/cableid.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -D_GNU_SOURCE $(LDFLAGS) -o $@ tools/cableid.c src/cableid.c

# A port's own root (tools/portroot.c, src/portroot.h): its / the image's
# under a tmpfs, in a mount namespace of its own, which launch.sh's run_port
# starts each port in. Part of the system where the device runs ports (its
# helper "ports"), as the root and the kernel it needs are: plastron's
# package/zyperos puts it in /usr/lib/zyperos, not in the card's payload
$(BUILD)/portroot: tools/portroot.c src/portroot.c src/portroot.h src/portpad.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -Isrc $(LDFLAGS) \
	      -o $@ tools/portroot.c src/portroot.c

# An app's box (tools/zyrun.c, src/zyrun.h): a root of its own, no
# capability and a system call filter around every app, which then runs as
# the same process. Part of the system on every device, as the root the box
# is made from and the kernel that holds it are: plastron's package/zyperos
# puts it in /usr/lib/zyperos, where no card can change it
$(BUILD)/zyrun: tools/zyrun.c src/zyrun.c src/zyrun.h src/cardown.h src/cardruns.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -Isrc $(LDFLAGS) \
	      -o $@ tools/zyrun.c src/zyrun.c

# libzyper, what an app is written against (sdk/, docs/apps.md): the system's
# library on every device, beside its SDL2, so a pack carries none. Its
# soname is libzyper.so.1 for good, and each name is under the level that
# added it (sdk/src/zyper.map); -z defs, so it uses no function the system's
# SDL2, SDL2_ttf (its text, in the system's typeface) and C library lack.
# Nothing of the launcher links it, and it links nothing of the launcher:
# sdk/ is under the MIT license, so that an app can have any open license.
# -fwrapv, as sdk/Makefile builds it: its picture decoder's arithmetic on a
# damaged file's numbers wraps and is never undefined (sdk/src/decode.c)
SDK_SRC := $(sort $(wildcard sdk/src/*.c))
$(BUILD)/libzyper.so.1: $(SDK_SRC) sdk/src/internal.h sdk/src/looks.h sdk/src/cardnames.h sdk/include/zyper/zyper.h \
                        sdk/include/zyper/tokens.h sdk/src/zyper.map
	mkdir -p $(BUILD)
	$(CC) -shared -fPIC -fvisibility=hidden -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -fwrapv \
	      -Isdk/include -I$(SYSROOT)/usr/include/SDL2 $(LDFLAGS) \
	      -Wl,-soname,libzyper.so.1 -Wl,--version-script=sdk/src/zyper.map -Wl,-z,defs \
	      -o $@ $(SDK_SRC) -lSDL2_ttf -lSDL2 -lpthread -lm

# libzyvideo, H.264 and HEVC for an app (sdk/video/, zyper/video.h): the
# system's too, and the one library through which an app reaches the image's
# FFmpeg, whose own names change with each of its versions. A library beside
# libzyper, so that an app with no video loads no decoder
SDK_VIDEO_SRC := $(sort $(wildcard sdk/video/*.c))
$(BUILD)/libzyvideo.so.1: $(SDK_VIDEO_SRC) sdk/video/internal.h sdk/video/zyvideo.map sdk/include/zyper/video.h \
                          sdk/include/zyper/zyper.h $(BUILD)/libzyper.so.1
	mkdir -p $(BUILD)
	$(CC) -shared -fPIC -fvisibility=hidden -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -fwrapv \
	      -Isdk/include -I$(SYSROOT)/usr/include -I$(SYSROOT)/usr/include/SDL2 $(LDFLAGS) \
	      -Wl,-soname,libzyvideo.so.1 -Wl,--version-script=sdk/video/zyvideo.map -Wl,-z,defs \
	      -o $@ $(SDK_VIDEO_SRC) $(BUILD)/libzyper.so.1 -lavcodec -lswscale -lavutil -lSDL2 -lpthread

# An installed app's start (tools/zyapp.c, src/zyapp.h): its pack mounted in
# a mount namespace of its own, its manifest read (src/zypack.c), and zyrun
# started with the command line they give; the pack's words copied out for
# the store; and the app's log held to a size (src/logcap.c, as zyperos.log
# is). Part of the system where the device starts apps (its helper "apps"),
# beside zyrun: plastron's package/zyperos puts it in /usr/lib/zyperos
$(BUILD)/zyapp: tools/zyapp.c tools/zycard.h src/cardlogs.h src/reportcard.h src/safemove.h src/zyapp.c src/zyapp.h src/zyrun.c src/zyrun.h src/cardown.h src/cardruns.h src/zypack.c src/zypack.h src/logcap.c src/logcap.h src/cardask.c src/cardask.h src/cardbios.h src/carddo.c src/carddo.h src/sendkeep.c src/sendkeep.h src/sendask.c src/sendask.h src/sendlink.c src/sendlink.h src/movedkeep.c src/movedkeep.h src/movedlist.c src/movedlist.h src/movedfold.c src/movedfold.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -Isrc $(LDFLAGS) \
	      -o $@ tools/zyapp.c src/zyapp.c src/zyrun.c src/zypack.c src/logcap.c src/cardask.c src/carddo.c src/sendkeep.c src/sendask.c src/sendlink.c src/movedkeep.c src/movedlist.c src/movedfold.c -lpthread

# The app store's engine (store/, docs/apps.md "On the handheld"): the list's
# signature and every pack's SHA-256 with the system's OpenSSL, the downloads
# with its libcurl, as System Update's program below, and the list's and the
# manifest's readers the launcher has (src/appcat.c, src/zypack.c). A program
# of its own, since the launcher links no libcrypto and a download goes on
# when the player leaves the store. Part of the system where the device
# starts apps (its helper "store"), beside zyrun and zyapp: plastron's
# package/zyperos puts it in /usr/lib/zyperos, where no card can change it.
# Never with -DZYSTORE_CHECK, which is the check's build alone
# (mk/checks/check-zystore.mk). No format-truncation warnings, for the reason
# System Update's program has none: every path is bounded (store/main.c, main)
STORE_SRC := store/main.c store/rules.c store/status.c src/appcat.c src/signed/appcat_kept.c \
             src/signed/listsign.c src/zypack.c src/zyapp.c src/atomic.c
$(BUILD)/zystore: $(STORE_SRC) store/store.h src/appcat.h src/appfirst.h src/appneeds.h src/signed/listsign.h src/zypack.h src/zyapp.h src/cardown.h src/cardruns.h src/deepwalk.h src/atomic.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Wno-format-truncation -std=gnu11 -D_GNU_SOURCE \
	      -DZYPEROS_VERSION='"$(VERSION)"' -Isrc -Istore -I$(SYSROOT)/usr/include \
	      $(LDFLAGS) -o $@ $(STORE_SRC) -lcurl -lcrypto

# A port's save states (tools/portstate.c): starts the port's script in a
# number space of its own, and saves and loads its whole tree with CRIU, in
# the store's format that Diatom's cores use (diatom/src/procfile.c). Part of
# the system beside portroot, where the device runs ports: launch.sh starts
# a port through it only when the image has it and the handheld can save
# (src/procstates.h)
PORTSTATE_SRC := tools/portstate.c diatom/src/procfile.c diatom/src/statekey.c diatom/src/statefile.c \
                 diatom/vendor/lz4/lz4.c
$(BUILD)/portstate: $(PORTSTATE_SRC) src/procstates.h src/leftover.h src/safemove.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -iquote src -iquote diatom/src -iquote diatom/vendor/lz4 \
	      $(LDFLAGS) -o $@ $(PORTSTATE_SRC)

$(BUILD)/btplayer: tools/btplayer.c
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -std=gnu11 \
	      -I$(SYSROOT)/usr/include/dbus-1.0 -I$(SYSROOT)/usr/lib/dbus-1.0/include \
	      $(LDFLAGS) -o $@ $< -ldbus-1

# System Update (update/, docs/updates.md): the release list's signature and
# every file's SHA-256 with the system's OpenSSL, the download with its
# libcurl (ranges, one connection kept open), the pack's members with zlib.
# A program of its own, beside the launcher, so a download goes on when the
# player leaves the screen. The version is the launcher's, for its User-Agent.
# No format-truncation warnings: every path is bounded well inside PATH_MAX
# (update/main.c, main), which GCC cannot see through snprintf.
UPDATE_SRC := update/main.c update/manifest.c update/status.c update/slots.c update/channel.c src/signed/listsign.c
$(BUILD)/zyperos-update: $(UPDATE_SRC) update/update.h src/signed/listsign.h src/leftover.h src/safemove.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -std=gnu11 -D_GNU_SOURCE \
	      -DZYPEROS_VERSION='"$(VERSION)"' -I$(SYSROOT)/usr/include \
	      $(LDFLAGS) -o $@ $(UPDATE_SRC) -lcurl -lcrypto -lz

# Board Tests (boardtest/): the program that lists the card's signed tests and
# runs one. It shares System Update's signature check and its version order.
# Never -DZT_HOST, which is the check's build alone. Every library it needs is
# the system's, in /usr/lib: it starts with an empty environment too, as the
# script's words, which are this program under other names, do
TESTS_SRC := $(wildcard boardtest/*.c) update/manifest.c src/signed/listsign.c
$(BUILD)/zyperos-tests: $(TESTS_SRC) boardtest/boardtest.h boardtest/bounds.h boardtest/zytest.h update/update.h src/signed/listsign.h
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -D_GNU_SOURCE -I$(SYSROOT)/usr/include \
	      $(LDFLAGS) -o $@ $(TESTS_SRC) -lcrypto

# The device's programs: the launcher, MP4, zyrec, cableid, zyrun, libzyper, libzyvideo, and its helpers'
# (ZYDEV_HELPERS; Bluetooth sound is files, no program; p8fx is a library;
# ports' program, portroot, goes into the image, the rest of ports are files;
# apps' program, zyapp, goes into the image too, and the store's, zystore)
HELPER_ELF_portkeys := $(BUILD)/portkeys
HELPER_ELF_zyhome := $(BUILD)/zyhome
HELPER_ELF_update := $(BUILD)/zyperos-update
HELPER_ELF_p2d := $(BUILD)/p2d
HELPER_ELF_btplayer := $(BUILD)/btplayer
HELPER_ELF_p8fx := $(BUILD)/p8fx.so
HELPER_ELF_sppad := $(BUILD)/sppad
HELPER_ELF_ports := $(BUILD)/portroot
HELPER_ELF_zycap := $(BUILD)/zycap
HELPER_ELF_zystream := $(BUILD)/zystream
HELPER_ELF_zycast := $(BUILD)/zycast
HELPER_ELF_apps := $(BUILD)/zyapp
HELPER_ELF_store := $(BUILD)/zystore
HELPER_ELF_tests := $(BUILD)/zyperos-tests
.PHONY: device-programs
device-programs: $(BUILD)/zyperos.elf $(BUILD)/mp4d $(BUILD)/zyrec $(BUILD)/cableid $(BUILD)/zyrun $(BUILD)/libzyper.so.1 $(BUILD)/libzyvideo.so.1 $(foreach h,$(ZYDEV_HELPERS),$(HELPER_ELF_$(h))) \
                 $(if $(filter ports,$(ZYDEV_HELPERS)),$(BUILD)/portstate)

# How fast a handheld plays a video through libzyvideo (tools/zyvideo-bench.c),
# for its profile's `video` lines: built by its name, in no image
$(BUILD)/zyvideo-bench: tools/zyvideo-bench.c $(BUILD)/libzyvideo.so.1 $(BUILD)/libzyper.so.1
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -Isdk/include -I$(SYSROOT)/usr/include -I$(SYSROOT)/usr/include/SDL2 \
	      $(LDFLAGS) -o $@ $< $(BUILD)/libzyvideo.so.1 $(BUILD)/libzyper.so.1 -Wl,--allow-shlib-undefined -lSDL2

# How long a sound waits in the system's mix (tools/mixdelay.c), built by its
# name, in no image
$(BUILD)/mixdelay: tools/mixdelay.c
	mkdir -p $(BUILD)
	$(CC) -O2 $(MCPU) -Wall -Wextra -Werror -std=gnu11 -I$(SYSROOT)/usr/include $(LDFLAGS) -o $@ $< -lasound
