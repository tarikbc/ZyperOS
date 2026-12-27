#!/bin/sh
# The start's first program (plastron's package/zystart) and what goes with
# it, with no device: its questions (zystart-check.c), the room behind the
# image through a power cut (startroom-check.c), its word after the icons'
# pixels (starticons-check.c), its count of late homes (startlate-check.c),
# the launcher's words the same
# as launch.sh's, and its place in an image (start-first.sh) on a small one.
#
#   sh tools/zystart-check.sh        (make check-zystart)
set -eu
cd "$(dirname "$0")/.."
P=plastron/buildroot
Z=$P/package/zystart/src
T=$(mktemp -d)
cleanup() {
	exit_rc=$?
	rm -rf "$T"
	# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap cleanup EXIT
fail() { echo "zystart-check: $1" >&2; exit 1; }
FLAGS="-std=gnu11 -Wall -Wextra -g -fsanitize=address,undefined"

${CC:-cc} $FLAGS -I$Z -Isrc -o "$T/check" tools/zystart-check.c
mkdir "$T/d"
"$T/check" "$T/d"
${CC:-cc} $FLAGS -o "$T/room" tools/startroom-check.c
"$T/room"

# The word after the icons' pixels: startearly.c's own functions on a made-up
# card, and once more without the wait, which must be red
mkdir "$T/i"
sed -n '/^\/\* Made by the image/,/^void start_early(/p' src/startearly.c | sed -e '$d' -e 's#"/etc/zyperos/start-room"#"start-room"#' \
	-e 's#"/proc/cmdline"#"cmdline"#' -e 's#"root=/dev/#"root=#g' > "$T/startearly.part.h"
${CC:-cc} $FLAGS -Wno-unused-function -Isrc -I"$T" -o "$T/icons" tools/starticons-check.c
(cd "$T/i" && "$T/icons") || fail "the word does not wait for the icons' pixels"
mkdir "$T/p"
grep -q '^	if (!died && !__atomic_load_n(&icons_over' "$T/startearly.part.h" || fail "the wait for the pixels is not where the planted red takes it out"
sed '/^	if (!died && !__atomic_load_n(&icons_over/d' "$T/startearly.part.h" > "$T/p/startearly.part.h"
${CC:-cc} $FLAGS -Wno-unused-function -Isrc -I"$T/p" -o "$T/planted" tools/starticons-check.c
if (cd "$T/i" && "$T/planted") > "$T/said"; then fail "a word given before the pixels passes"; fi
grep -q '^RED asked before the pixels' "$T/said" || fail "the planted red is another one: $(cat "$T/said")"

# The word as the first program itself writes it, with a launcher that shows
# its home late or never and stays or ends: zystart.c's own functions, on a
# made-up card. Then each of its parts taken out, which must be red
mkdir "$T/l"
sed -n '/^static void launcher_wait/,/^}/p; /^static int launcher_ends/,/^}/p; /^static pthread_mutex_t word_one/,/^static void \*word_watch/p; /^static void \*word_watch/,/^}/p; /^static int end_asked/,/^}/p; /^static void launcher_rest/,/^}/p' \
	$Z/zystart.c | awk '!(/^static void \*word_watch/ && n++)' | sed -e 's#"/dev/#"#g' -e 's#"/tmp/#"#g' > "$T/l/rest.part.h"
late() { ${CC:-cc} $FLAGS -Isrc -I"$1" -o "$1/late" tools/startlate-check.c -lpthread && mkdir -p "$1/c" && "$1/late" "$1/c"; }
# They wait more than they work, so all of them run at once
planted() { # NUMBER WANTED-RED SED
	mkdir "$T/l$1"; sed "$3" "$T/l/rest.part.h" > "$T/l$1/rest.part.h"; echo "$2" > "$T/l$1/want"
	if cmp -s "$T/l/rest.part.h" "$T/l$1/rest.part.h"; then fail "planted red $1 changes nothing"; fi
	(if late "$T/l$1"; then echo PASSES; fi) > "$T/l$1/said" 2>&1 &
}
planted 1 "late, then the launcher falls" 's/ || word_is_late()//'
planted 2 "late, a game, then the launcher falls" 's/while (!over \&\& !home_shown()) over = launcher_ends/over = launcher_ends/; s/if (!(over = launcher_ends(l, 10000, 0)))/if (home_shown() \&\& !(over = launcher_ends(l, 10000, 0)))/'
planted 3 "late, and it stays" 's/if (!is_way(PLAIN)) word_late();//'
planted 4 "late, and the watch looks after the end" 's/word_ended |= ended;//'
planted 5 "late, seen only after the end" 's/if (over \&\& (there/if (!home_shown() \&\& (there/'
planted 6 "late, then USB Drive is asked for" 's/there("zyperos_usbdrive")/0/'
late "$T/l" || { wait; fail "the first program's count of late homes"; }
wait
for i in 1 2 3 4 5 6; do
	if grep -q '^PASSES' "$T/l$i/said"; then fail "planted red $i passes"; fi
	grep -q "^RED $(cat "$T/l$i/want")" "$T/l$i/said" || fail "planted red $i is another one: $(cat "$T/l$i/said")"
done

# The kernel drops all but ten of a file's lines in 5 s until it is told not
# to: the first program tells it while it has /proc, before its first line, and
# not once that is gone. Without the call, red
log_first() {
	sed -n '/^static void ask(void)/,/^}/p' "$1" | awk '
		/mount\("proc"/ && !/umount/ { p = NR } /log_whole\(\);/ { w = NR }
		/umount\("\/proc"\)/ { u = NR } /say\(/ && !s { s = NR }
		END { exit !(p && w > p && u > w && s > w) }'
}
grep -q '"/proc/sys/kernel/printk_devkmsg"' "$Z/zystart.c" && log_first "$Z/zystart.c" || fail "the kernel's limit on the log's lines is not lifted before the first one"
grep -v 'log_whole();' "$Z/zystart.c" > "$T/log.red.c"
if log_first "$T/log.red.c"; then fail "a start that leaves the limit on is not found"; fi

# Nothing asks the display through /dev/fb0 before the home: such a call holds
# the frame buffer's lock until the panel's power-on is over, and the launcher
# waits at its open. Asked of the code without its comments, of the first
# program and of the launcher's first picture; and a planted call is found
code_of() { awk '{ s = $0; o = ""
	while (s != "") {
		if (c) { i = index(s, "*/"); if (!i) break; s = substr(s, i + 2); c = 0 }
		else { i = index(s, "/*"); if (!i) { o = o s; break } o = o substr(s, 1, i - 1); s = substr(s, i + 2); c = 1 }
	}
	print o }' "$@"; }
asks_panel() { grep -oE 'FBIO_WAITFORVSYNC|FBIOPAN_DISPLAY|FBIOBLANK|FBIOPUT_[A-Z]+|FBIO_CURSOR' "$1"; }
code_of "$Z/zystart.c" "$Z"/*.h > "$T/fb"
sed -n '/^void plat_first_panel(/,/^static bool take_back(/p' src/device/pixel2.c > "$T/first.c"
grep -q '"/dev/fb0"' "$T/first.c" && grep -q '^static void pic_whole(' "$T/first.c" || fail "the launcher's first picture is not where this check reads it"
code_of "$T/first.c" src/startearly.c >> "$T/fb"
grep -q '"/dev/fb0"' "$T/fb" || fail "the first program no longer draws in /dev/fb0: this check reads nothing"
asks_panel "$T/fb" > "$T/said" && fail "waits for the panel with the frame buffer's lock before the home: $(tr '\n' ' ' < "$T/said")"
{ cat "$T/fb"; echo '	ioctl(fd, FBIO_WAITFORVSYNC, &crtc);'; } > "$T/fb.red"
asks_panel "$T/fb.red" > /dev/null || fail "a planted wait for the panel is not found"
echo "zystart: nothing waits for the panel at the frame buffer before the home"

# Each word that launch.sh and the handheld's device.sh export before the
# launcher, but PATH and what they work out themselves, is zystart's too
for d in "$Z"/*.h; do
	id=$(sed -n 's/^#define DEV "\(.*\)"$/\1/p' "$d")
	[ -n "$id" ] || continue
	[ -f "sd/$id/device.sh" ] || fail "no sd/$id/device.sh for $d"
	SDCARD=/mnt/SDCARD
	(
		export SDCARD ZYPEROS_DIR=$SDCARD/ZyperOS
		LOG=/dev/null
		. "sd/$id/device.sh" > /dev/null 2>&1
		eval "$(sed -n '/^export BIOS_PATH=/,/^export ZYPEROS_DIATOM_SOCKET=/p' sd/zyperos/launch.sh)"
		env | grep -E '^(BIOS_PATH|ROMS_PATH|SAVES_PATH|CORES_PATH|SHARED_USERDATA_PATH|LOGS_PATH|USERDATA_PATH|HOME|SDCARD|ZYPEROS_[A-Z_]*)=' |
			grep -v '^ZYPEROS_DIR=' | sort
	) > "$T/theirs"
	printf '#define _GNU_SOURCE\n#include <stdio.h>\n#include "%s"\n' "$(basename "$d")" > "$T/words.c"
	sed -n '/^#define CARD "/p; /^#define USERDATA /p; /^#define ZYPEROS CARD/p; /^#define GATE "/p; /^#define SHADERS "/p
		/^static const char \*const words\[\]/,/^};/p' $Z/zystart.c >> "$T/words.c"
	cat >> "$T/words.c" <<'EOF'
int main(void)
{
	for (size_t i = 0; i < sizeof words / sizeof *words; i++) printf("%s=%s\n", words[i][0], words[i][1]);
	for (size_t i = 0; i < sizeof dev_words / sizeof *dev_words; i++) printf("%s=%s\n", dev_words[i][0], dev_words[i][1]);
	return 0;
}
EOF
	${CC:-cc} -I$Z -o "$T/words" "$T/words.c"
	"$T/words" | grep -v '^PATH=\|^SHELL=\|^USER=\|^MESA_\|^ZYPEROS_GATE\|^ZYPEROS_VIDTHREAD=' | sort > "$T/ours"
	diff "$T/theirs" "$T/ours" || fail "$id: launch.sh's words (<) and zystart's (>) differ"
	# The program itself needs Linux's headers, the display's among them:
	# where one is missing it says so
	if [ "$(uname -s)" != Linux ]; then
		echo "zystart: skipped here: the program for the $id compiles on Linux"
	elif ! printf '#include <stdint.h>\n#include <drm/drm.h>\n#include <drm/drm_mode.h>\n' | ${CC:-cc} -fsyntax-only -x c - 2> /dev/null; then
		echo "zystart: skipped here: the program for the $id needs drm/drm.h, and this computer has none"
	else
		${CC:-cc} -std=gnu11 -O2 -static -Wall -Wextra -Werror -I$Z -iquote src -iquote $P/package/splash/src \
			-DDEVICE_H="\"$(basename "$d")\"" -o "$T/zystart" $Z/zystart.c -lpthread || fail "$id: zystart does not compile"
		echo "zystart: the program compiles for the $id"
	fi
	[ -f "$P/board/$id/start-hot.txt" ] || fail "no list of what the $id's start reads"
	echo "zystart: the $id's launcher has launch.sh's $(wc -l < "$T/ours" | tr -d ' ') words"
done

# Its place in an image: one that has the lines it changes, one that lost one
R=$T/root
image() {
	rm -rf "$R"
	mkdir -p "$R/sbin" "$R/etc" "$R/bin" "$R/usr/lib/zyperos"
	cp $P/board/zyperos/rootfs-overlay/etc/inittab "$R/etc/"
	ln -s ../bin/busybox "$R/sbin/init"
	python3 -I - "$R" <<'EOF'
import struct, sys
R = sys.argv[1]
names = b"\0.text\0.dynsym\0.shstrtab\0"
body = b"\1" * 300000
def head(name, kind, flags, off, size): return struct.pack("<IIQQQQIIQQ", name, kind, flags, 0, off, size, 0, 0, 1, 0)
at = 64
secs = head(0, 0, 0, 0, 0) + head(7, 11, 2, at, 5000) + head(1, 1, 6, at + 5000, len(body) - 5000) + head(15, 3, 0, at + len(body), len(names))
elf = b"\x7fELF\2\1\1" + b"\0" * 9 + struct.pack("<HHIQQQIHHHHHH", 3, 183, 1, 0, 0, at + len(body) + len(names), 0, 64, 0, 0, 64, 4, 3)
open(R + "/bin/one", "wb").write(elf + body + names + secs)
open(R + "/usr/lib/zyperos/zystart", "wb").write(b"program" + b"ZYHOT1\0\0" + b"\0" * (8 + 40 * 72 + 120 * 4) + b"end")
EOF
	printf 'bin/one 32767\netc/inittab 32766\n' > "$T/sort"
	printf '# a list\nbin/one .dynsym:0-1 .text:60-70\n' > "$T/hot"
}
first() { sh $P/board/zyperos/start-first.sh "$R" "$T/sort" "$T/hot" $P/package/splash/r36s; }
image
first > "$T/said" || fail "start-first.sh: $(cat "$T/said")"
[ -x "$R/sbin/init" ] && [ ! -L "$R/sbin/init" ] || fail "no first program in /sbin/init's place"
[ "$(grep -c 'early.mounts' "$R/etc/inittab")" = 2 ] || fail "inittab's two mounts are not asked for"
[ "$(cut -d' ' -f1 "$T/sort" | tr '\n' ' ')" = "sbin/init usr/lib/zyperos/logo-dark.pic usr/lib/zyperos/logo-light.pic bin/one usr/share/zyperos/card/ZyperOS/menu.ttf usr/share/zyperos/card/ZyperOS/title.ttf etc/inittab " ] ||
	fail "the image's file order: $(cat "$T/sort")"
[ -s "$R/etc/zyperos/start-room" ] || fail "no start-room"
grep -q '^start-hot: 0 KB for the launcher, 512 KB for the graphics, 1 parts$' "$T/said" || fail "the parts: $(cat "$T/said")"
image
sed -i.old '/mount -a/d' "$R/etc/inittab"
if first > /dev/null 2>&1; then fail "an inittab without its mounts passes"; fi
image
echo 'bin/two .text:0-1' >> "$T/hot"
if first > /dev/null 2>&1; then fail "a list with a file that is not in the image passes"; fi
head -c 5000 /dev/zero > "$T/small"
sh $P/board/zyperos/start-size.sh "$T/small" src/startword.h > /dev/null || fail "a small image is refused"
sed 's/^#define ROOM_WORD .*/#define ROOM_WORD 1/' src/startword.h > "$T/word.h"
if sh $P/board/zyperos/start-size.sh "$T/small" "$T/word.h" > /dev/null 2>&1; then fail "an image over the room passes"; fi
echo "zystart: its place in an image is right"
DONE=1
