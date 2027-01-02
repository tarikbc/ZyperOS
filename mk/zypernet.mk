# SPDX-License-Identifier: GPL-3.0-only
# ZyperNet's program (src/zypernet): every connection of a multiplayer game,
# in a process of its own beside the launcher, which starts it. One list of its
# sources, for a handheld (mk/cross.mk) and for the checks (mk/checks).
ZN_CORE = src/zypernet/zypernet.c src/cableid.c
ZN_BROKER = src/zypernet/broker.c src/zypernet/room.c src/zypernet/peer.c src/zypernet/carry.c src/zypernet/gamewire.c src/zypernet/radio.c src/zypernet/cartridge.c \
            src/zypernet/web.c src/zypernet/door.c src/zypernet/ws.c src/zypernet/ds.c src/zypernet/direct.c \
            src/zypernet/stream.c src/zypernet/guest.c src/zypernet/video.c src/zypernet/codec.c src/zypernet/sound.c \
            src/zystream/channel.c src/zystream/stun.c src/httpd.c src/captive.c src/cardwork.c src/sha1.c $(ZN_CORE) diatom/src/zip.c
ZN_BROKER_HEADERS = $(wildcard src/zypernet/*.h) src/httpd.h src/captive.h src/cardwork.h src/sha1.h src/cableid.h \
                    src/monoclock.h src/xfer.h src/zystream/channel.h src/zystream/stun.h
ZN_INCLUDES = -Isrc -Isrc/zypernet -Idiatom/src -Idiatom/include
ZN_LIBS = -lssl -lcrypto -llzma -lz -lm -lpthread
