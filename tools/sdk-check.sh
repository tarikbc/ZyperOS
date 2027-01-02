#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-sdk: the app SDK (sdk/): one header and one library an app for
# ZyperOS is written against, under the MIT license, with its example.
#
# 1. The facts: sdk/facts/<id>.txt is what each handheld's profile says
#    (tools/sdkfacts.c, built by the Makefile before this runs), one file a
#    handheld in config/handhelds and no other, each button with its cap.
#    The look: sdk/src/looks.h is what the launcher's own arithmetic writes
#    (tools/sdklook.c), and sdk/include/zyper/tokens.h what the design
#    tokens write (design/tools/designdef.py). The keyboard's words:
#    sdk/src/words.h is what res/strings/keyboard.txt says in every language
#    (tools/sdkwords.py). The names at a card's top that are the system's
#    and the BIOS names: sdk/src/cardnames.h is what the system's own table
#    and config/systems.cfg say (tools/cardgen.py), with the design each
#    folder of a card wears, from the launcher's own places for it; a
#    size's units, sdk/src/sizes.h, what the launcher's strings say. The
#    system's art is where the library looks for it, and no copy of it is
#    in sdk/. Every name the library reads from the environment is in the
#    header's list.
# 2. The line between the two licenses: every source file under sdk/ says
#    MIT, none includes a file from outside sdk/, and no code there names a
#    handheld (the names are in the facts alone). What sdk/ carries of
#    another project (sdk/src/third_party/) is the one file it names, byte
#    for byte as its project published it, with its license beside it, and
#    THIRD-PARTY-LICENSES.md and sdk/README.md say so.
# 3. The library and the example build on this computer with -Werror
#    (sdk/Makefile), and the header is read alone by a C and a C++ compiler.
# 4. The names: preserve the first interface. The two sheet calls have
#    level 2 defaults and old version aliases on Linux. Keep libzyper.so.1.
#    Test historical clients when SDK_ABI_HISTORY names the fixture root.
# 5. The library itself, with no window (tools/sdk-check.c): the core, the
#    system's look (the theme, the words, text, shapes, glyphs, the legend,
#    the question, pictures of frames), and what a file manager and a book
#    reader need (a typeface of the app's own and how fast it sets a page,
#    pictures, the keyboard, the battery, the clock and the status bar, the
#    panel's size, the motor, a list's cursor, a line too long for its
#    place, the sounds, the pop-up line), and the card (the whole card, the
#    second card's event, a card's room, the picked folders, the picker,
#    staying awake), and what a first real app found missing (a script for
#    the buttons and the clock that counts frames under it, the queue
#    between two reads, what a question does with the events that come
#    while it is open, the notice, the legend measured, a key on the
#    accent, the lift, lines and filled shapes, a picture with round
#    corners, the game title's role, every long line sliding, the keyboard
#    on a square screen, a text the app refuses at Done). And its picture
#    decoder alone,
#    under the sanitizers, on thousands of damaged pictures and on a PNG of
#    1 x 1 whose data inflates to 200 MB, which it refuses while it holds
#    a few megabytes at the most (tools/sdk-check.fuzz.c): its vector code
#    and its plain C both, each built with -fwrapv as the library is.
# 6. The example's pack: its manifest read by the handheld's own reader
#    (tools/zypack-check.c), its icon by the icon rule, and, where
#    mksquashfs is, the pack built twice to the same bytes. And the four
#    examples beside it (list-and-details, saves, network, video): each a whole
#    app's folder, keeping the rule for A, B and X, and driven by scripts
#    for the buttons with no window, its saves and its pictures held to
#    what the script did; the network one against a server of the check's
#    own on this computer, never the internet, and its fetch's two threads
#    alone under the thread and the address sanitizers, with no SDL in
#    that build (tools/sdk-check.leave.c).
# 7. The image: every device builds libzyper.so.1 and carries it with the
#    facts, and the faces it draws text in are where it looks for them.
set -u
cd "$(dirname "$0")/.."
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
B=build-native/sdk
mkdir -p "$B"

# 1.
echo "the facts"
if [ ! -x build-native/sdkfacts ]; then
	bad "build-native/sdkfacts is not built (make check-sdk builds it)"
else
	rm -rf "$B/facts" && mkdir -p "$B/facts"
	./build-native/sdkfacts "$B/facts" || bad "tools/sdkfacts.c failed"
	stale=0
	for f in "$B"/facts/*.txt; do
		n=${f##*/}
		cmp -s "$f" "sdk/facts/$n" || { bad "sdk/facts/$n is not what its profile says (make sdk-facts)"; stale=1; }
	done
	for f in sdk/facts/*; do
		[ -f "$B/facts/${f##*/}" ] || { bad "$f is no handheld's (make sdk-facts writes one a handheld)"; stale=1; }
	done
	ids=$(awk '{ sub(/#.*/, "") } NF { print $1 }' config/handhelds)
	for id in $ids; do
		[ -f "sdk/facts/$id.txt" ] || { bad "no sdk/facts/$id.txt (make sdk-facts)"; stale=1; }
	done
	[ $stale = 0 ] && ok "sdk/facts holds each handheld as its profile says: $(echo $ids | wc -w | tr -d ' ') files"
	nocap=
	for f in sdk/facts/*.txt; do
		[ "$(grep -c '^button ' "$f")" = "$(grep -c '^cap ' "$f")" ] || nocap="$nocap ${f##*/}"
	done
	[ -z "$nocap" ] && ok "and each button there has its cap's line" || bad "a button with no cap line in:$nocap"
fi
echo "the look"
if [ ! -x build-native/sdklook ]; then
	bad "build-native/sdklook is not built (make check-sdk builds it)"
elif ./build-native/sdklook "$B/looks.h"; then
	# The words and the shape exactly; each color to one step a channel,
	# since src/look.c works in floats and two computers' math libraries
	# may round a last bit apart
	out=$(python3 - "$B/looks.h" sdk/src/looks.h <<'PY'
import re, sys
a, b = (open(p).read() for p in sys.argv[1:3])
hexes = re.compile(r"0x([0-9a-f]{6})")
if hexes.sub("0x", a) != hexes.sub("0x", b):
    sys.exit("its words or its shape are not what tools/sdklook.c writes")
far = [(x, y) for x, y in zip(hexes.findall(a), hexes.findall(b))
       if any(abs(int(x[i:i + 2], 16) - int(y[i:i + 2], 16)) > 1 for i in (0, 2, 4))]
if far:
    sys.exit("%d of its colors are not what src/look.c works out, the first %s for %s" % (len(far), far[0][1], far[0][0]))
print(len(hexes.findall(a)))
PY
	) && ok "sdk/src/looks.h holds every theme, tone and accent as src/look.c works them out: $out colors" ||
		bad "sdk/src/looks.h is stale (make sdk-facts): $out"
else
	bad "tools/sdklook.c failed"
fi
out=$(python3 - <<'PY'
import sys
sys.path.insert(0, "design/tools")
import designdef
sys.exit(0 if open("sdk/include/zyper/tokens.h").read() == designdef.sdk_tokens_h() else 1)
PY
) && ok "sdk/include/zyper/tokens.h is what design/tools/designdef.py writes" ||
	bad "sdk/include/zyper/tokens.h is not what design/tools/designdef.py writes (make design) $out"
python3 tools/cardgen.py sdk "$B/cardnames.h" && cmp -s "$B/cardnames.h" sdk/src/cardnames.h &&
	ok "sdk/src/cardnames.h holds the names at a card's top that are the system's and the BIOS names the systems list: $(grep -c '^	{ "' sdk/src/cardnames.h | tr -d ' ') BIOS names" ||
	bad "sdk/src/cardnames.h is not what tools/cardgen.py writes from src/cardown.h and config/systems.cfg (make sdk-facts)"
python3 tools/sdkwords.py "$B/words.h" && cmp -s "$B/words.h" sdk/src/words.h &&
	ok "sdk/src/words.h holds the keyboard's words as res/strings/keyboard.txt has them: $(grep -c '^	/\* ' sdk/src/words.h | tr -d ' ') languages" ||
	bad "sdk/src/words.h is not what tools/sdkwords.py writes from res/strings/keyboard.txt (make sdk-facts)"
python3 tools/sdkwords.py --sizes "$B/sizes.h" && cmp -s "$B/sizes.h" sdk/src/sizes.h &&
	ok "sdk/src/sizes.h holds a size's units and decimal mark as res/strings/sysmenu.txt and menu.txt have them: $(grep -c '^	/\* ' sdk/src/sizes.h | tr -d ' ') languages" ||
	bad "sdk/src/sizes.h is not what tools/sdkwords.py --sizes writes from res/strings/sysmenu.txt and menu.txt (make sdk-facts)"
# The system's art: each key the library knows has its still where the
# payload takes the art from, the image's copy of it is where the library
# looks, and an app's box has that place read only
miss=
for k in $(sed -n '/^static const char \*const ZY__ART_KEYS/,/^};/p' sdk/src/cardnames.h | grep -o '"[A-Z0-9]*"' | tr -d '"'); do
	[ -f "design/systems/system-icons/$k-still.png" ] || miss="$miss $k"
done
art=$(sed -n 's/^#define ART_IMAGE "\(.*\)"$/\1/p' sdk/src/art.c)
[ -z "$miss" ] && [ "$art" = /usr/share/zyperos/card/ZyperOS/system-icons ] &&
	grep -q '^cp "$ROOT/design/systems/system-icons/"\*.png "$P/system-icons/"' mk/payload.sh &&
	grep -q 'bind_in("/usr", "/usr", MS_RDONLY);' tools/zyrun.c &&
	ok "the system's art: each of the $(sed -n '/^static const char \*const ZY__ART_KEYS/,/^};/p' sdk/src/cardnames.h | grep -o '"[A-Z0-9]*"' | wc -l | tr -d ' ') designs has its still, the payload carries them, and libzyper looks in the image's copy, which the box has read only with /usr" ||
	bad "the system's art is not where libzyper looks for it ($art), or a design has no still:$miss"
for f in $(sed -n '/^static const struct {$/,$p' sdk/src/cardnames.h | sed -n '/ZY__ART_TOP/,/^};/p' | grep -o '{ "[^"]*"' | sed 's/{ "//;s/"//' | tr ' ' '_'); do
	grep -q "X(\"$(echo "$f" | tr '_' ' ')\")" src/cardown.h || miss="$miss $f"
done
[ -z "$miss" ] && ok "and each of the card's folders that wears a design is a name of the system's own table (src/cardown.h)" ||
	bad "a card folder with a design is not in src/cardown.h:$miss"
[ -s sdk/art-notice.txt ] && grep -q 'not under its MIT' sdk/art-notice.txt && grep -q 'cp art-notice.txt $@' sdk/Makefile &&
	! ls sdk/art sdk/src/*.png sdk/template/*still* > /dev/null 2>&1 &&
	ok "sdk/ carries no copy of the art: its build copies the stills beside a program on a computer, with the notice that says whose they are" ||
	bad "sdk/art-notice.txt is not there, or sdk/ carries a copy of the system's art"

# 2.
echo "the license line"
n=0
miss=
for f in $(find sdk -type f \( -name '*.c' -o -name '*.h' -o -name '*.py' -o -name '*.sh' -o -name '*.map' \
	-o -name Makefile \) -not -path 'sdk/src/third_party/*' | sort); do
	n=$((n + 1))
	head -3 "$f" | grep -q 'SPDX-License-Identifier: MIT' || miss="$miss $f"
done
[ -z "$miss" ] && [ $n -gt 0 ] && ok "each of sdk/'s $n source files says SPDX-License-Identifier: MIT" ||
	bad "no MIT line at the top of:$miss"
[ -f sdk/LICENSE ] && grep -q '^MIT License$' sdk/LICENSE && cmp -s sdk/LICENSE sdk/examples/hello-buttons/LICENSE &&
	ok "sdk/LICENSE is the MIT license, and the example carries it" ||
	bad "sdk/LICENSE or the example's LICENSE is not the MIT license"
out=$(grep -rn -E '^[[:space:]]*#[[:space:]]*include[[:space:]]*"[^"]*\.\./' sdk --include='*.c' --include='*.h')
[ -z "$out" ] && ok "no file there includes one from outside sdk/" || bad "an include that leaves sdk/: $out"
out=$(grep -rn 'GPL' sdk --include='*.c' --include='*.h' --include='*.py' --include='*.sh' --include='*.map' --include=Makefile)
[ -z "$out" ] && ok "and none says GPL" || bad "GPL named in sdk/'s code: $out"
# The handhelds' names, from the facts themselves: an id as a word, a name whole
named=
for f in sdk/facts/*.txt; do
	id=$(sed -n 's/^id //p' "$f")
	name=$(sed -n 's/^name //p' "$f")
	for w in "$id" "$name"; do
		hit=$(grep -rniwF --include='*.c' --include='*.h' --include='*.sh' --include='*.py' \
			--include='*.map' --include=Makefile --include=zyper.manifest \
			-e "$w" sdk/include sdk/src sdk/examples sdk/Makefile | head -1)
		[ -n "$hit" ] && named="$named [$w: $hit]"
	done
done
[ -z "$named" ] && ok "no code in sdk/ names a handheld" || bad "a handheld named in sdk/'s code:$named"
# What is another project's: one decoder, as its project published it
T=sdk/src/third_party
STB=594c2fe35d49488b4382dbfaec8f98366defca819d916ac95becf3e75f4200b3
sum=$( (sha256sum "$T/stb_image.h" 2> /dev/null || shasum -a 256 "$T/stb_image.h") | cut -d' ' -f1)
[ "$(ls $T | tr '\n' ' ')" = "stb_image-LICENSE.txt stb_image.h " ] && [ "$sum" = $STB ] &&
	ok "sdk/src/third_party holds stb_image.h alone, byte for byte nothings/stb's at d14d46f, and its license" ||
	bad "sdk/src/third_party is not stb_image.h as published (sha256 $STB) with stb_image-LICENSE.txt beside it"
grep -q '^ALTERNATIVE A - MIT License$' "$T/stb_image-LICENSE.txt" && grep -q '^ALTERNATIVE B - Public Domain' "$T/stb_image-LICENSE.txt" &&
	[ "$(tail -39 "$T/stb_image.h" | sed -n '1,37p')" = "$(cat "$T/stb_image-LICENSE.txt")" ] &&
	ok "its license is the file's own last lines: public domain, or MIT" ||
	bad "$T/stb_image-LICENSE.txt is not the license at the end of stb_image.h"
grep -q 'sdk/src/third_party/stb_image.h' THIRD-PARTY-LICENSES.md && grep -q 'd14d46f' THIRD-PARTY-LICENSES.md &&
	grep -q 'src/third_party/stb_image.h' sdk/README.md &&
	ok "THIRD-PARTY-LICENSES.md and sdk/README.md name it" ||
	bad "THIRD-PARTY-LICENSES.md and sdk/README.md do not both name sdk/src/third_party/stb_image.h"
only=$(sed -n 's/^#define \(STBI_ONLY_[A-Z]*\)$/\1/p' sdk/src/decode.c | tr '\n' ' ')
[ "$only" = "STBI_ONLY_PNG STBI_ONLY_JPEG STBI_ONLY_BMP " ] && grep -q '^#define STBI_NO_STDIO$' sdk/src/decode.c &&
	grep -q '^#define STB_IMAGE_STATIC$' sdk/src/decode.c && grep -q '^#define STBI_MAX_DIMENSIONS ZY_IMAGE_SIDE$' sdk/src/decode.c &&
	[ "$(grep -l 'stb_image.h"' sdk/src/*.c)" = sdk/src/decode.c ] &&
	ok "it is built into one file, with its PNG, JPEG and BMP readers alone, its names kept there and its size limit set" ||
	bad "sdk/src/decode.c does not build stb_image.h as this check holds it ($only)"

if [ -n "${SDK_ABI_HISTORY:-}" ]; then
	[ "$(uname -s)" = Linux ] || bad "historical SDK clients require Linux"
	pkg-config --exists sdl2 SDL2_ttf || bad "historical SDK clients require SDL2 and SDL2_ttf"
fi
python3 -I tools/sdk-levels.py || bad "the SDK level, launcher, library lists or version map disagree"

# 3.
echo "the build on this computer"
if ! pkg-config --exists sdl2 SDL2_ttf 2> /dev/null; then
	echo "  skipped: no SDL2 and SDL2_ttf development files here; the library, its names and its run are not checked"
	[ $fails = 0 ] || echo "sdk: $fails failed"
	[ $fails = 0 ]
	exit
fi
SDL_CFLAGS=$(pkg-config --cflags sdl2 SDL2_ttf)
SDL_LIBS=$(pkg-config --libs sdl2 SDL2_ttf)
if make --no-print-directory -C sdk BUILD="../$B" CC="${CC:-cc}" > "$B/build.log" 2>&1; then
	ok "libzyper, hello-buttons and the three other examples build with -Werror (sdk/Makefile)"
else
	bad "sdk/Makefile does not build: $(tail -20 "$B/build.log")"
	echo "sdk: $fails failed"
	exit 1
fi
printf '#include <zyper/zyper.h>\n#include <zyper/tokens.h>\n#if ZY_API != 2\n#error Wrong SDK level\n#endif\nint main(void) { zy_typing t; zy_scroll l; t.most = 0; l.count = 0; return ZY_TYPE_TITLE > ZY_TYPE_CHROME && ZY_TO_END > 0 && ZY_SOUNDS == 6 && !t.most && !l.count ? 0 : 1; }\n' > "$B/alone.c"
${CC:-cc} -std=c99 -pedantic -Wall -Wextra -Werror -Isdk/include -fsyntax-only "$B/alone.c" 2> "$B/alone.log" &&
	ok "zyper.h and tokens.h are read alone as C99, with no SDL header" ||
	bad "zyper.h and tokens.h do not compile alone as C99: $(cat "$B/alone.log")"
cp "$B/alone.c" "$B/alone.cc"
if command -v "${CXX:-c++}" > /dev/null 2>&1; then
	${CXX:-c++} -std=c++11 -Wall -Wextra -Werror -Isdk/include -fsyntax-only "$B/alone.cc" 2> "$B/alone.log" &&
		ok "and as C++" || bad "zyper.h does not compile as C++: $(cat "$B/alone.log")"
fi

# Every name the library reads from the environment is in the header's
# list and in the README's table: none is read that nobody was told of
miss=
envs=$(grep -oh 'getenv("ZY_[A-Z0-9_]*")' sdk/src/*.c | sed 's/getenv("\(.*\)")/\1/' | sort -u)
for v in $envs; do
	sed -n '/What the library reads from the environment/,$p' sdk/include/zyper/zyper.h | grep -q "^ \*   $v " || miss="$miss $v(zyper.h)"
	grep -q "\`$v\`" sdk/README.md || miss="$miss $v(README.md)"
done
[ -n "$envs" ] && [ -z "$miss" ] &&
	ok "each of the $(echo $envs | wc -w | tr -d ' ') names libzyper reads from the environment is in zyper.h's list and in sdk/README.md's table" ||
	bad "a name libzyper reads from the environment that nobody is told of:$miss"

# 4.
echo "the names"
printf '#include "zyapp.h"\n#if ZYAPP_API != 2\n#error Wrong launcher level\n#endif\n' > "$B/launcher-level.c"
${CC:-cc} -std=gnu11 -Isrc -fsyntax-only "$B/launcher-level.c" ||
	bad "the launcher must accept level 2"
# zy_clock_set goes by the system's own rule (src/clock.c's clock_is_set)
y=$(sed -n 's/^#define ZY_CLOCK_SET_YEAR \([0-9]*\)$/\1/p' sdk/src/internal.h)
[ -n "$y" ] && grep -q "return tm.tm_year + 1900 >= $y;" src/clock.c &&
	ok "zy_clock_set's year is the launcher's own: a date is set from $y on (src/clock.c)" ||
	bad "zy_clock_set's year (${y:-none}) is not src/clock.c's clock_is_set's"
# The system's libraries the level promises (sdk/abi/needed-1.txt): plain
# names, each once, and what is promised is in every image
grep -v '^#' sdk/abi/needed-1.txt | grep -v '^$' > "$B/needed.want"
if [ -s "$B/needed.want" ] && ! grep -qv '^[A-Za-z0-9_+.-]*\.so\(\.[0-9]*\)*$' "$B/needed.want" &&
	[ "$(sort -u "$B/needed.want" | wc -l)" = "$(wc -l < "$B/needed.want")" ]; then
	ok "sdk/abi/needed-1.txt names $(wc -l < "$B/needed.want" | tr -d ' ') libraries of the system, each a plain name, each once"
else
	bad "sdk/abi/needed-1.txt has a line that is no library's name, or a name twice"
fi
if grep -qE '^lib(ssl|crypto)\.so' "$B/needed.want"; then
	bad "sdk/abi/needed-1.txt promises the TLS library, whose name changes with its major version"
else
	ok "the TLS library is not promised: its name changes with its major version, an app carries its own"
fi
if grep -qx 'libcurl.so.4' "$B/needed.want"; then
	lack=
	for c in plastron/buildroot/configs/*_defconfig; do
		case $c in */lib32_defconfig) continue ;; esac
		grep -qx 'BR2_PACKAGE_LIBCURL=y' "$c" && grep -qx 'BR2_PACKAGE_LIBCURL_OPENSSL=y' "$c" || lack="$lack $(basename "$c")"
	done
	n=$(ls plastron/buildroot/configs/*_defconfig 2> /dev/null | grep -vc lib32_defconfig)
	[ -z "$lack" ] && [ "$n" -gt 0 ] && ok "libcurl is promised, and each of the $n images builds it with TLS (HTTP and HTTPS)" ||
		bad "libcurl is promised and not built with TLS in:${lack:- no image config found}"
fi
if [ "$(uname -s)" = Darwin ]; then
	python3 -I tools/sdk-levels.py --library "$B/libzyper.1.dylib" ||
		bad "the Darwin library exports different names"
elif [ -n "${SDK_ABI_HISTORY:-}" ]; then
	python3 -I tools/sdk-levels.py --library "$B/libzyper.so.1" --history "$SDK_ABI_HISTORY" ||
		bad "the Linux SDK or its historical clients differ"
else
	python3 -I tools/sdk-levels.py --library "$B/libzyper.so.1" ||
		bad "the Linux SDK names, versions or linked clients differ"
fi

# 5.
# A PNG whose header says 1 x 1 and whose data is 200 MB of zeros, deflated:
# a few hundred kilobytes that ask a decoder for all of it
python3 - "$B/bomb.png" <<'PY'
import struct, sys, zlib
def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
deflate = zlib.compressobj(9)
data = b"".join(deflate.compress(bytes(1 << 20)) for _ in range(200)) + deflate.flush()
with open(sys.argv[1], "wb") as out:
    out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0)) +
              chunk(b"IDAT", data) + chunk(b"IEND", b""))
PY
echo "the library, with no window"
# With the system's own reader of an app's wishes for the motor
# (tools/pkrumble.c, portkeys's) and of what it asks changed on a card
# (src/cardask.c, the keeper's), which what the library writes is handed to
if ${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isdk/include -Isrc $SDL_CFLAGS -o "$B/sdk-check" \
	tools/sdk-check.c tools/pkrumble.c src/cardask.c src/linebreak.c src/zyrun.c "$B/libzyper.a" $SDL_LIBS -lm 2> "$B/check.log"; then
	rm -rf "$B/scratch" && mkdir -p "$B/scratch"
	cp "$B/bomb.png" "$B/scratch/bomb.png"
	./"$B/sdk-check" sdk/facts "$B/scratch" "$B/hello-buttons" design/fonts sdk/examples/hello-buttons/icon.png tools \
		design/sounds/wood design/systems/system-icons docs/guide.md 2> "$B/run.log" || {
		rc=$?
		# 1 is its own FAIL rows, said above. Any other end is none of its
		# rows: it stopped after the last one that is printed
		if [ $rc = 1 ]; then fails=$((fails + 1)); else bad "tools/sdk-check.c stopped before its end ($rc), after the row above"; fi
		echo "  what the library said:"
		sed 's/^/    /' "$B/run.log"
	}
else
	bad "tools/sdk-check.c does not build: $(cat "$B/check.log")"
fi
# The decoder alone, with no SDL in it, under the sanitizers: a read or a
# write past a buffer ends the run
echo "damaged pictures, under the sanitizers"
# Built as the library is, with -fwrapv: a damaged JPEG's numbers overflow
# the decoder's sums, in its vector code (where GCC's arm_neon.h writes a
# 16-bit add as a C `+`, which its sanitizer holds to C's rule for a signed
# sum) and in its plain C, and a sum that wraps by the build's own rule is
# no finding. Every
# other undefined behavior, and every read or write out of place, ends the
# run. Both codes are opened: the one this machine's compiler picks, and the
# plain C alone (ZY_DECODE_PLAIN)
grep -q '^CFLAGS := .* -fwrapv ' sdk/Makefile && grep -q -- '-Werror -std=gnu11 -fwrapv \\$' mk/cross.mk &&
	ok "libzyper is built with -fwrapv on a computer and on a handheld: its decoder's arithmetic wraps, never undefined" ||
	bad "sdk/Makefile and mk/cross.mk do not both build libzyper with -fwrapv, which sdk/src/decode.c counts on"
SAN="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fwrapv"
printf 'int main(void) { return 0; }\n' > "$B/san.c"
if ! ${CC:-cc} $SAN -o "$B/san" "$B/san.c" 2> /dev/null || ! "$B/san"; then
	echo "  skipped: this compiler has no address and undefined-behavior sanitizers"
else
	for code in vector plain; do
		[ $code = plain ] && def=-DZY_DECODE_PLAIN || def=
		if ${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g $SAN $def -Isdk/include -o "$B/sdk-check-fuzz-$code" \
			tools/sdk-check.fuzz.c sdk/src/decode.c 2> "$B/fuzz.log"; then
			echo "  the decoder's $code code"
			"$B/sdk-check-fuzz-$code" "$B/bomb.png" sdk/examples/hello-buttons/icon.png tools/sdk-check.baseline.jpg \
				tools/sdk-check.progressive.jpg tools/sdk-check.bmp 2> "$B/fuzz-run.log" || {
				fails=$((fails + 1))
				echo "  FAIL a damaged picture ended the decoder's $code code, or it kept or took memory it should not:"
				grep -v '^ *0x' "$B/fuzz-run.log" | head -30 | sed 's/^/    /'
			}
		else
			bad "tools/sdk-check.fuzz.c does not build with the decoder's $code code: $(cat "$B/fuzz.log")"
		fi
	done
fi

# 6.
echo "the example's pack"
E=sdk/examples/hello-buttons
# The reader built here, beside this check's own files: make check-zypack
# builds its copy at the same time on another core
if ${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g -Isrc -o "$B/zypack-check" \
	tools/zypack-check.c src/zypack.c 2> "$B/zypack.log"; then
	out=$("$B/zypack-check" "$E/zyper.manifest" 2>&1) &&
		ok "its zyper.manifest is one the handheld reads (zypack-check: $out)" ||
		bad "its zyper.manifest is refused: $out"
else
	bad "tools/zypack-check.c does not build: $(cat "$B/zypack.log")"
fi
grep -q '^api 1$' "$E/zyper.manifest" && grep -q '\.api = 1' "$E/main.c" &&
	ok "its manifest and its zy_config say the same level" ||
	bad "its manifest's api and main.c's zy_config do not say the same level"
grep -q "^license MIT$" "$E/zyper.manifest" && ok "its license is the SDK's" || bad "its manifest's license is not MIT"
out=$(python3 "$E/make-icon.py" --check 2>&1) && ok "icon.png is the picture make-icon.py draws and keeps the icon rule" ||
	bad "$out"
sh -n "$E/pack.sh" && ok "pack.sh reads as a shell script" || bad "pack.sh does not read as a shell script"
# Its words: English has every key the program asks for, and no other
# language has a key English lacks
keys=$(grep -o 'zy_tr(app, "[^"]*")' "$E/main.c" | sed 's/.*"\(.*\)")/\1/' | sort -u)
miss=
for k in $keys; do grep -q "^$k = " "$E/i18n/en.txt" || miss="$miss $k"; done
for f in "$E"/i18n/*.txt; do
	for k in $(sed -n 's/^\([a-z][a-z.]*\) = .*/\1/p' "$f"); do
		grep -q "^$k = " "$E/i18n/en.txt" || miss="$miss ${f##*/}:$k"
	done
done
[ -n "$keys" ] && [ -z "$miss" ] && ok "its i18n/en.txt has each of its $(echo $keys | wc -w | tr -d ' ') keys, and the other languages no key of their own" ||
	bad "its words: no English for$miss"
grep -q 'cp "$here"/i18n/\*.txt "$stage/i18n/"' "$E/pack.sh" && ok "and its pack carries them" || bad "pack.sh does not put i18n/ in the pack"
# Its pictures for the store: there, and in the pack. That they are pictures
# of the store's sizes is zyper check --strict's to say (make check-sdk-zyper)
[ -s "$E/shots/1.png" ] && [ -s "$E/shots/2.png" ] && [ "$(ls "$E/shots" | wc -l | tr -d ' ')" = 2 ] &&
	grep -q 'cp "$here"/shots/\*.png "$stage/shots/"' "$E/pack.sh" && python3 -c 'import ast,sys; ast.parse(open(sys.argv[1]).read())' "$E/make-shots.py" &&
	ok "its two pictures for the store are there (make-shots.py), and its pack carries them" ||
	bad "the example's shots/ is not 1.png and 2.png, or pack.sh does not put them in the pack"
[ ! -e "$E/font5x7.h" ] && ! grep -q 'SDL_RenderFillRect' "$E/main.c" && grep -q 'zy_text(' "$E/main.c" && grep -q 'zy_legend(' "$E/main.c" &&
	grep -q 'zy_ask(' "$E/main.c" && ok "it writes with zy_text and draws its keys with zy_glyph and zy_legend, and asks with zy_ask" ||
	bad "the example does not use the system's text, legend and question"
grep -q 'zy_statusbar(' "$E/main.c" && grep -q 'zy_image_open_file(app, "icon.png"' "$E/main.c" && grep -q 'zy_type(' "$E/main.c" &&
	grep -q 'zy_rumble(' "$E/main.c" && grep -q '^asks rumble ' "$E/zyper.manifest" && grep -q '"$here/icon.png"' "$E/pack.sh" &&
	ok "it shows the status bar and a picture of its pack, types with zy_type, and runs the motor it asks for in its manifest" ||
	bad "the example does not use the status bar, a picture, the keyboard and the motor"
if command -v mksquashfs > /dev/null 2>&1; then
	rm -rf "$B/pack1" "$B/pack2"
	if sh "$E/pack.sh" "$B/hello-buttons" "" "$B/pack1" > /dev/null 2> "$B/pack.log" &&
		sh "$E/pack.sh" "$B/hello-buttons" "" "$B/pack2" > /dev/null 2>> "$B/pack.log"; then
		cmp -s "$B/pack1/hello-buttons-1.zyper" "$B/pack2/hello-buttons-1.zyper" &&
			ok "pack.sh makes hello-buttons-1.zyper, twice the same bytes" ||
			bad "two runs of pack.sh made two different packs"
	else
		bad "pack.sh failed: $(cat "$B/pack.log")"
	fi
else
	echo "  skipped: no mksquashfs here, so no pack is made"
fi

# The rule every screen keeps, in the first example too: X is Details, with
# what resets and what types a name inside it, and no button of their own
grep -q '{ ZY_X, zy_details_word(app) }' "$E/main.c" && ! grep -q '^details = ' "$E/i18n/en.txt" && grep -q 'zy_details(app, &menu)' "$E/main.c" &&
	! grep -q 'ZY_Y, zy_tr' "$E/main.c" && ! grep -q 'ZY_X, zy_tr(app, "reset")' "$E/main.c" && grep -q 'zy_glyph_size(app, ZY_Y, KEY' "$E/main.c" &&
	ok "X is Details in it, its legend says so, Reset Count and Your Name are rows of zy_details, and its picture's room is asked of the glyphs beside it" ||
	bad "hello-buttons does not keep the rule for X (Details, with Reset and Name in it)"
[ -s "$E/shots.keys" ] && grep -q "^KEYS = 'shots.keys'$" "$E/make-shots.py" &&
	ok "its pictures are taken by a script for the buttons (shots.keys)" || bad "hello-buttons has no shots.keys for make-shots.py"

# The four examples beside it (the video one is driven by check-zyvideo)
echo "the examples"
X=$B/scratch/examples
mkdir -p "$X"
# One of them run by a script with no window, as its own folder is its pack
# and a folder of the check's its own: `fresh ID` gives it a new, empty one
# ($R: its saves in $R/data, its shots in $R/shots, what it said in
# $R/err), and `drive ID SCRIPT [VAR=VALUE ...]` runs it there.
run=0
fresh() {
	run=$((run + 1))
	R=$X/$1-$run
	mkdir -p "$R/data" "$R/shots"
}
drive() {
	d_id=$1
	printf '%b' "$2" > "$R/keys"
	shift 2
	env -i PATH="$PATH" HOME="${HOME:-/}" SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy \
		ZY_APP_DIR="sdk/examples/$d_id" ZY_DATA_DIR="$R/data" ZY_FONTS="$B/fonts" ZY_FACTS=sdk/facts/pixel2.txt \
		ZY_TIME=10:08 ZY_BATTERY=82 ZY_KEYS="$R/keys" ZY_SHOTS="$R/shots" "$@" "$B/examples/$d_id" 2> "$R/err"
}
# A script's shot: `shot NAME` says "W H COLORS" for it, COLORS up to 16;
# `shot NAME RRGGBB` how many of its pixels are that color; and `differ
# NAME NAME` whether two are not the same picture
cat > "$X/bmp.py" <<'PY'
import struct, sys
def rows(path):
    data = open(path, 'rb').read()
    start, = struct.unpack_from('<I', data, 10)
    w, h, _, bits = struct.unpack_from('<iiHH', data, 18)
    step, line = bits // 8, (w * (bits // 8) + 3) & ~3
    return w, abs(h), [data[start + y * line + x * step:start + y * line + x * step + 3] for y in range(abs(h)) for x in range(w)]
try:
    if sys.argv[1] == 'differ':
        sys.exit(0 if rows(sys.argv[2])[2] != rows(sys.argv[3])[2] else 1)
    w, h, px = rows(sys.argv[1])
    if len(sys.argv) > 2:
        want = bytes.fromhex(sys.argv[2])[::-1]
        print(sum(1 for p in px if p == want))
    else:
        print(w, h, min(len(set(px)), 16))
except (OSError, struct.error, ValueError):
    print('none')
    sys.exit(2)
PY
shot() { python3 "$X/bmp.py" "$R/shots/$1.bmp" ${2:-}; }
differ() { python3 "$X/bmp.py" differ "$R/shots/$1.bmp" "$R/shots/$2.bmp"; }
same() {
	python3 "$X/bmp.py" differ "$R/shots/$1.bmp" "$R/shots/$2.bmp"
	[ $? = 1 ]
}
is() { [ "$(cat "$1" 2> /dev/null)" = "$(printf '%b' "$2")" ]; }

for id in list-and-details saves network video; do
	D=sdk/examples/$id
	out=$("$B/zypack-check" "$D/zyper.manifest" 2>&1) && grep -q '^api 1$' "$D/zyper.manifest" && grep -q '\.api = 1' "$D/main.c" &&
		grep -q '^license MIT$' "$D/zyper.manifest" && cmp -s sdk/LICENSE "$D/LICENSE" && grep -q "^id $id\$" "$D/zyper.manifest" &&
		ok "$id: its zyper.manifest is one the handheld reads ($out), its level is the program's, and it carries the SDK's license" ||
		bad "$id: its manifest is refused, or its level or its LICENSE is not the SDK's: $out"
	out=$(python3 "$D/make-icon.py" --check 2>&1) && ok "$id: icon.png is the picture its make-icon.py draws and keeps the icon rule" || bad "$id: $out"
	keys=$(grep -o 'zy_tr(app, "[^"]*")' "$D/main.c" | sed 's/.*"\(.*\)")/\1/' | sort -u)
	miss=
	for k in $keys; do grep -q "^$k = " "$D/i18n/en.txt" || miss="$miss $k"; done
	for k in $(sed -n 's/^\([a-z][a-z.]*\) = .*/\1/p' "$D/i18n/en.txt"); do
		echo "$keys" | grep -qx "$k" || miss="$miss unused:$k"
	done
	[ -n "$keys" ] && [ -z "$miss" ] && ok "$id: its i18n/en.txt has each of its $(echo $keys | wc -w | tr -d ' ') keys, and no other" ||
		bad "$id: its words: no English for, or no use of,$miss"
	[ -s "$D/shots/1.png" ] && [ -s "$D/shots/2.png" ] && [ "$(ls "$D/shots" | wc -l | tr -d ' ')" = 2 ] && [ -s "$D/shots.keys" ] &&
		cmp -s "$E/make-shots.py" "$D/make-shots.py" &&
		ok "$id: its two pictures for the store are there, taken by its shots.keys with the examples' one make-shots.py" ||
		bad "$id: shots/ is not 1.png and 2.png, or it has no shots.keys, or its make-shots.py is not hello-buttons'"
	lines=$(wc -l < "$D/main.c" | tr -d ' ')
	[ "$(ls "$D"/*.c | wc -l | tr -d ' ')" = 1 ] && [ "$lines" -lt 400 ] && ! grep -q 'SDL_Delay' "$D/main.c" &&
		ok "$id: one main.c of $lines lines, to read in one sitting, and no wait of its own in it" ||
		bad "$id: more than one .c file, main.c has $lines lines, or it waits (SDL_Delay)"
	# A does the thing under the cursor, B goes back, X is Details: its legend
	# says Details beside X and nothing else, and what deletes, marks or
	# resets is a row of zy_details
	[ "$(grep -c 'ZY_X, zy_details_word(app)' "$D/main.c")" -ge 1 ] &&
		[ "$(grep -c 'ZY_X, ' "$D/main.c")" = "$(grep -c 'ZY_X, zy_details_word(app)' "$D/main.c")" ] &&
		! grep -q '^details = ' "$D/i18n/en.txt" && grep -q 'zy_details(app, &menu)' "$D/main.c" &&
		! grep -q 'ZY_Y\|ZY_START\|ZY_SELECT\|ZY_L1\|ZY_R1\|ZY_L2\|ZY_R2' "$D/main.c" && grep -q '^control x Details' "$D/zyper.manifest" &&
		ok "$id: X is Details and nothing else, its legend and its manifest say so, and it gives no job to Y, START, SELECT or a shoulder" ||
		bad "$id: it does not keep the rule for X (Details), or gives a button a job the rule does not name"
done

# With no renderer named, as `zyper run` starts an app on a computer: the SDK
# asks for OpenGL ES 2, and a computer that has none gets the one SDL picks.
# Homebrew's sdl2 is SDL 2 on top of SDL 3 (sdl2-compat), where a driver that
# is asked for and not there is no renderer at all.
id=list-and-details
fresh $id
printf '20 quit\n' > "$R/keys"
env -i PATH="$PATH" HOME="${HOME:-/}" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
	ZY_APP_DIR="sdk/examples/$id" ZY_DATA_DIR="$R/data" ZY_FONTS="$B/fonts" ZY_FACTS=sdk/facts/pixel2.txt \
	ZY_KEYS="$R/keys" "$B/examples/$id" 2> "$R/err" && ! grep -q 'no renderer' "$R/err" &&
	ok "$id: with no renderer named, a computer without OpenGL ES 2 gets the one SDL picks" ||
	bad "$id: no renderer where none was named: $(cat "$R/err")"

# list-and-details: the list's moves, a row with a value, the favorite's
# mark and its note, Delete's question, the empty list, and what it saves
id=list-and-details
FAV=c2557a
NONE=0000000000
fresh $id
drive $id '20 UP press\n+6 quit\n' && is "$R/data/list" "list 2\nat 9\nfavorite $NONE\ntried $NONE\ngone $NONE\n" &&
	ok "$id: a press of Up on the first row goes round to the last, and where the cursor was is saved at the quit" ||
	bad "$id: Up on the first row did not go round to the last: $(cat "$R/data/list" "$R/err" 2>&1)"
fresh $id
drive $id '20 DOWN down\n+400 DOWN up\n+2 quit\n' && is "$R/data/list" "list 2\nat 9\nfavorite $NONE\ntried $NONE\ngone $NONE\n" &&
	fresh $id && drive $id '20 DOWN down\n+400 DOWN up\n+2 DOWN press\n+6 quit\n' &&
	is "$R/data/list" "list 2\nat 0\nfavorite $NONE\ntried $NONE\ngone $NONE\n" &&
	ok "$id: Down held stops at the list's end, and the next press goes round to the first row" ||
	bad "$id: a held Down did not stop at the end, or the press after it did not go round: $(cat "$R/data/list" 2>&1)"
fresh $id
drive $id '20 shot short\n+200 shot short-later\n+2 DOWN press\n+10 shot long\n+200 shot long-later\n+2 quit\n' &&
	same short short-later && differ long long-later &&
	ok "$id: a name longer than its row slides under the cursor (two pictures 200 frames apart differ), and a short one stands still" ||
	bad "$id: the long name under the cursor does not slide, or a short one moves"
fresh $id
drive $id '20 X press\n+30 shot off\n+2 A press\n+20 X press\n+30 shot on\n+2 B press\n+20 A press\n+20 shot page\n+2 quit\n' &&
	is "$R/data/list" "list 2\nat 0\nfavorite $NONE\ntried 1000000000\ngone $NONE\n" && differ off on && [ "$(shot page)" = "640 480 16" ] &&
	ok "$id: a row of its own in Details with what it is set to at its end: A on Tried turns it, the menu says On the next time, and it is saved" ||
	bad "$id: its own row with a value: $(cat "$R/data/list" "$R/err" 2>&1)"
fresh $id
drive $id '20 DOWN press\n+4 X press\n+20 UP press\n+4 A press\n+30 shot ask\n+2 A press\n+30 quit\n' &&
	is "$R/data/list" "list 2\nat 1\nfavorite $NONE\ntried $NONE\ngone $NONE\n" && [ "$(shot ask)" = "640 480 16" ] &&
	ok "$id: Delete is the last row of Details and asks first; A at once takes the answer under the cursor, the safe one, and nothing is deleted" ||
	bad "$id: Delete did not ask, or its cursor did not start on the safe answer: $(cat "$R/data/list" 2>&1)"
fresh $id
drive $id '20 shot plain\n+2 X press\n+20 DOWN press\n+4 A press\n+20 DOWN press\n+4 X press\n+20 UP press\n+4 A press\n+30 RIGHT press\n+4 A press\n+30 shot deleted\n+2 DOWN press\n+4 A press\n+20 shot page\n+2 B press\n+10 quit\n' &&
	is "$R/data/list" "list 2\nat 3\nfavorite 1000000000\ntried $NONE\ngone 0100000000\n" && [ "$(shot plain $FAV)" = 0 ] &&
	[ "$(shot deleted $FAV)" -gt 20 ] && [ "$(shot page)" = "640 480 16" ] && differ deleted page &&
	ok "$id: Favorite in Details marks the item with a heart in the list ($(shot deleted $FAV) pixels of the favorite's color, none before), Delete with its answer takes one away, A opens a page and B goes back, and all of it is saved" ||
	bad "$id: a favorite, a delete or a page went wrong: $(cat "$R/data/list" "$R/err" 2>&1)"
drive $id '20 shot again\n+2 quit\n' && [ "$(shot again $FAV)" -gt 20 ] &&
	is "$R/data/list" "list 2\nat 3\nfavorite 1000000000\ntried $NONE\ngone 0100000000\n" &&
	ok "$id: the next start has the favorite, what was deleted and the cursor's place" ||
	bad "$id: the next start did not read its save"
# A favorite's Details: no Delete row, and the note that says why. Its last
# row is Favorite, so Up from the first row and A take the heart away, ask
# nothing and delete nothing; and then Delete is back.
drive $id '20 UP press\n+4 UP press\n+4 X press\n+30 shot kept\n+2 UP press\n+4 A press\n+30 shot unkept\n+2 X press\n+30 shot free\n+2 B press\n+20 quit\n' &&
	is "$R/data/list" "list 2\nat 0\nfavorite $NONE\ntried $NONE\ngone 0100000000\n" && [ "$(shot unkept $FAV)" = 0 ] &&
	[ "$(shot kept b23f28)" = 0 ] && [ "$(shot free b23f28)" -gt 0 ] && differ kept free &&
	ok "$id: a favorite's Details has no Delete row and a note under its rows that says why; with Favorite off again, Delete is back (its warning color in the menu)" ||
	bad "$id: a favorite's Details: $(cat "$R/data/list" "$R/err" 2>&1)"
fresh $id
printf 'list 2\nat 0\nfavorite 0000000000\ntried 0000000000\ngone 1111111111\n' > "$R/data/list"
drive $id '20 shot empty\n+2 A press\n+4 shot empty-a\n+2 X press\n+20 A press\n+120 shot back\n+2 quit\n' &&
	[ "$(shot empty bef23c)" = 0 ] && same empty empty-a && [ "$(shot back bef23c)" -gt 1000 ] &&
	is "$R/data/list" "list 2\nat 0\nfavorite $NONE\ntried $NONE\ngone $NONE\n" &&
	ok "$id: a list with nothing left says so with no cursor drawn, A does nothing there, and its Details puts everything back" ||
	bad "$id: the empty list: $(cat "$R/data/list" "$R/err" 2>&1)"
fresh $id
drive $id '20 shot list\n+2 X press\n+20 shot more\n+2 B press\n+14 quit\n' ZY_FACTS=sdk/facts/r36splus.txt ZY_THEME=dark &&
	[ "$(shot list)" = "720 720 16" ] && [ "$(shot more)" = "720 720 16" ] &&
	ok "$id: on a square screen in the dark theme, the list and its Details: 720 x 720, and no flat color" ||
	bad "$id: no picture on a square screen"

# saves: one write for what changed, none for nothing, and a save it cannot
# read kept and said once
id=saves
fresh $id
drive $id '20 A press\n+4 A press\n+4 A press\n+4 DOWN press\n+4 A press\n+4 UP press\n+4 A press\n+4 pause\n+4 resume\n+4 pause\n+4 resume\n+4 quit\n' &&
	is "$R/data/save" 'saves 2\ncount 13\nby-ten 1\ndown 0\nwrites 1\n' &&
	ok "$id: three counts, a setting and a count by ten, saved at the pause; a second pause and the quit, with nothing changed, write nothing more: one write" ||
	bad "$id: its save after a pause, a pause and a quit: $(cat "$R/data/save" "$R/err" 2>&1)"
drive $id '20 A press\n+4 quit\n' && is "$R/data/save" 'saves 2\ncount 23\nby-ten 1\ndown 0\nwrites 2\n' &&
	drive $id '20 DOWN press\n+4 UP press\n+4 quit\n' && is "$R/data/save" 'saves 2\ncount 23\nby-ten 1\ndown 0\nwrites 2\n' &&
	ok "$id: the next start has the count and the settings, a change is saved at the quit, and a run that changes nothing writes nothing" ||
	bad "$id: its save at the next start: $(cat "$R/data/save" 2>&1)"
for kind in damaged newer; do
	[ $kind = damaged ] && was='saves 2\ncount many\n' || was='saves 3\ncount 77\nstars 5\n'
	fresh $id
	printf '%b' "$was" > "$R/data/save"
	drive $id '6 quit\n' && is "$R/data/save" "$was" &&
		ok "$id: a $kind save, and a quit while its notice is open: the notice was not read, so nothing is written over the save" ||
		bad "$id: a $kind save was written over though its notice was cut short"
	drive $id '30 shot notice\n+2 A press\n+30 shot clean\n+2 quit\n' && is "$R/data/save" 'saves 2\ncount 0\nby-ten 0\ndown 0\nwrites 1\n' &&
		is "$R/data/save.unread" "$was" && [ "$(shot notice)" = "640 480 16" ] && differ notice clean &&
		ok "$id: a $kind save is not guessed at: the app starts clean, says so in a notice, keeps the file's bytes as save.unread and writes the clean save once the notice is read" ||
		bad "$id: a $kind save: $(cat "$R/data/save" "$R/err" 2>&1)"
	drive $id '20 A press\n+4 quit\n' && is "$R/data/save" 'saves 2\ncount 1\nby-ten 0\ndown 0\nwrites 2\n' &&
		ok "$id: and it said so once: at the next start no notice takes the press, which counts" ||
		bad "$id: the notice of a $kind save came a second time: $(cat "$R/data/save" 2>&1)"
done
fresh $id
printf 'saves 1\ncount 41\n' > "$R/data/save"
drive $id '20 quit\n' && is "$R/data/save" 'saves 2\ncount 41\nby-ten 0\ndown 0\nwrites 1\n' && [ ! -e "$R/data/save.unread" ] &&
	ok "$id: a save of the older format is read and written in this version's at the quit, with no notice" ||
	bad "$id: an older save: $(cat "$R/data/save" 2>&1)"

# network: each state, against a server of the check's own on this
# computer (the example's serve.py), and never the internet
id=network
fresh $id
: > "$R/server"
python3 "sdk/examples/$id/serve.py" --log "$R/served" > "$R/server" 2> /dev/null &
server=$!
n=0
while [ ! -s "$R/server" ] && [ $n -lt 100 ]; do
	sleep 0.1
	n=$((n + 1))
done
at=$(sed -n 1p "$R/server")
at=${at%/hello.txt}
if [ -z "$at" ]; then
	bad "$id: its serve.py did not start"
else
	to() {
		printf '%s' "$1" > "$R/data/address"
		: > "$R/served"
	}
	to "$at/hello.txt"
	drive $id '20 shot idle\n+2 A press\n+6 shot denied\n+2 quit\n' ZY_ALLOWED=rumble && [ ! -s "$R/served" ] && differ idle denied &&
		ok "$id: not allowed the internet, it says so and opens no socket: the server heard nothing" ||
		bad "$id: without the permission it asked the server all the same, or said nothing: $(cat "$R/served" "$R/err" 2>&1)"
	drive $id '20 A press\n+1 until fetched 1800\n+2 shot fetched\n+2 quit\n' ZY_ALLOWED=internet && is "$R/served" '/hello.txt\n' &&
		[ "$(shot fetched f5f4ee)" -gt 50000 ] &&
		ok "$id: allowed, A fetches the text on a thread of its own, marks it for the script (until fetched), and shows it on its panel" ||
		bad "$id: the fetch: $(cat "$R/served" "$R/err" 2>&1)"
	to "$at/silent"
	drive $id '20 A press\n+200 shot waiting\n+40 shot waiting-later\n+2 B press\n+6 shot stopped\n+2 A press\n+6 shot waiting-again\n+2 quit\n' ZY_ALLOWED=internet &&
		differ waiting waiting-later && differ waiting stopped && differ stopped waiting-again &&
		ok "$id: a server that does not answer: 240 frames shown while it waits, each another picture, B stops it, A starts another at once, and a quit does not wait for it" ||
		bad "$id: the wait for a silent server: $(cat "$R/served" "$R/err" 2>&1)"
	n=0
	for path in moved missing; do
		to "$at/$path"
		drive $id '20 A press\n+1 until fetched 1800\n+2 shot '$path'\n+2 quit\n' ZY_ALLOWED=internet && n=$((n + 1))
	done
	to "http://127.0.0.1:1/"
	drive $id '20 A press\n+1 until fetched 1800\n+2 shot nobody\n+2 quit\n' ZY_ALLOWED=internet && n=$((n + 1))
	to "https://127.0.0.1/"
	drive $id '20 A press\n+6 shot https\n+2 quit\n' ZY_ALLOWED=internet && n=$((n + 1))
	[ $n = 4 ] && differ moved missing && differ moved nobody && differ missing nobody && differ nobody idle && differ missing denied &&
		ok "$id: sent on to HTTPS, an answer that is no text, an address nothing answers at and an https:// address are each said, each in its own words" ||
		bad "$id: a state is not said, or two are said the same ($n of 4 runs ended well)"
	to "http://127.0.0.1:1/"
	drive $id '20 X press\n+20 A press\n+30 type '"$at"'/hello.txt\n+2 START press\n+30 A press\n+1 until fetched 1800\n+2 quit\n' ZY_ALLOWED=internet &&
		is "$R/data/address" "$at/hello.txt" && is "$R/served" '/hello.txt\n' &&
		ok "$id: Change Address in Details types the address on the system's keyboard, keeps it in the app's own folder, and A fetches from it" ||
		bad "$id: Change Address: $(cat "$R/data/address" "$R/err" 2>&1)"
	kill $server 2> /dev/null
fi
grep -q '^asks internet ' "sdk/examples/$id/zyper.manifest" && grep -q 'zy_allowed(app, "internet")' "sdk/examples/$id/main.c" &&
	grep -q 'HTTPS' "sdk/examples/$id/README.md" && grep -q 'What the library lacks' "sdk/examples/$id/README.md" &&
	ok "$id: its manifest asks for the internet with a reason, it asks zy_allowed first, and its README says what it cannot do and what the library lacks" ||
	bad "$id: no asks internet, no zy_allowed, or no README with its limits"
# The fetch's two threads alone, under the sanitizers (tools/sdk-check.leave.c):
# the example's own file with a stand-in SDL.h of this check's and no
# library, so nothing of SDL is in a sanitizer's build. A fetch changes
# hands with one exchange, and whoever gives it away reads nothing of it
# after: the thread's handle is the app's own, outside the fetch.
N=sdk/examples/$id/main.c
! sed -n '/^struct fetch {$/,/^};$/p' "$N" | grep -q 'pthread_t' && sed -n '/^struct state {$/,/^};$/p' "$N" | grep -q 'pthread_t thread;' &&
	sed -n '/^static void fetch_stop/,/^}$/p' "$N" | grep -q 'atomic_compare_exchange_strong(&f->owner, &(int){ RUNS }, LEFT)' &&
	[ -z "$(sed -n '/^static void fetch_stop/,/^}$/p' "$N" | sed -n '/RUNS }, LEFT)/,/return;/p' | sed 1d | grep 'f->\|(f)')" ] &&
	[ -z "$(sed -n '/^static void \*fetch_run/,/^}$/p' "$N" | sed -n '/RUNS }, DONE)/,$p' | sed 1d | grep 'f->')" ] &&
	ok "$id: a fetch holds no handle of its thread (the app keeps it), and neither side reads a fetch after the exchange that gave it away" ||
	bad "$id: a thread's handle in struct fetch, or a read of a fetch after the exchange that gave it away (fetch_stop, fetch_run)"
mkdir -p "$B/leave"
cat > "$B/leave/SDL.h" <<'H'
/* A stand-in for SDL.h: what sdk/examples/network/main.c names of SDL, for
 * a build with no SDL in it (tools/sdk-check.leave.c has the functions) */
#include <stdint.h>
typedef uint32_t Uint32;
typedef uint8_t Uint8;
typedef struct SDL_Renderer SDL_Renderer;
Uint32 SDL_GetTicks(void);
int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 red, Uint8 g, Uint8 b, Uint8 a);
int SDL_RenderClear(SDL_Renderer *r);
H
for san in thread address; do
	[ $san = thread ] && flags="-fsanitize=thread" || flags="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
	if ! ${CC:-cc} $flags -pthread -o "$B/san-$san" "$B/san.c" 2> /dev/null || ! "$B/san-$san"; then
		echo "  skipped: this compiler has no $san sanitizer that runs here, so the fetch's threads are not run under it"
		continue
	fi
	if ${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g $flags -pthread -I"$B/leave" -Isdk/include -o "$B/sdk-check-leave-$san" \
		tools/sdk-check.leave.c 2> "$B/leave.log"; then
		echo "  the network example's fetch alone, under the $san sanitizer"
		"$B/sdk-check-leave-$san" 2> "$B/leave-$san.log" || {
			fails=$((fails + 1))
			echo "  FAIL the $san sanitizer found a fault in the fetch's two threads, or a fetch went wrong:"
			grep -v '^ *0x' "$B/leave-$san.log" | head -30 | sed 's/^/    /'
		}
	else
		bad "tools/sdk-check.leave.c does not build under the $san sanitizer: $(cat "$B/leave.log")"
	fi
done

# 7.
echo "the image"
grep -q '^device-programs: .*$(BUILD)/libzyper.so.1' mk/cross.mk &&
	grep -q -- '-Wl,-soname,libzyper.so.1 -Wl,--version-script=sdk/src/zyper.map' mk/cross.mk &&
	grep -q -- '-o $@ $(SDK_SRC) -lSDL2_ttf -lSDL2 ' mk/cross.mk &&
	ok "every device builds libzyper.so.1 with its soname and its versions, on the system's SDL2 and SDL2_ttf (mk/cross.mk's device-programs)" ||
	bad "mk/cross.mk's device-programs does not build libzyper.so.1"
Z=plastron/buildroot/package/zyperos/zyperos.mk
grep -q '$(INSTALL) -D -m 0755 $(@D)/$(ZYPEROS_BUILD_DIR)/libzyper.so.1 $(TARGET_DIR)/usr/lib/libzyper.so.1' $Z &&
	grep -q '$(TARGET_DIR)/usr/share/zyperos/sdk/facts' $Z && grep -q '^	$(ZYPEROS_INSTALL_SDK)$' $Z &&
	ok "every image carries it in /usr/lib, and the facts in /usr/share/zyperos/sdk/facts (plastron's package/zyperos)" ||
	bad "plastron's package/zyperos does not install libzyper.so.1 and the facts"
# The facts without their videos, by the recipe itself on a copy: one for each
# file that names a video, that file less those lines, and no other
nov=$(mktemp -d "$B/novideo.XXXXXX") && mkdir -p "$nov/usr/share/zyperos/sdk/facts" && cp sdk/facts/*.txt "$nov/usr/share/zyperos/sdk/facts/"
sed -n '/sdk\/facts && for f in /,/ done$/p' $Z | sed -e "s|\$(TARGET_DIR)|$nov|" -e 's/\$\$/$/g' -e 's/\\$//' > "$nov/recipe"
if [ -s "$nov/recipe" ] && sh "$nov/recipe"; then
	want=0 wrong=
	for f in sdk/facts/*.txt; do
		n=$nov/usr/share/zyperos/sdk/facts/$(basename "$f" .txt)-novideo.txt
		if grep -q '^video ' "$f"; then
			want=$((want + 1))
			grep -v '^video ' "$f" | cmp -s - "$n" || wrong="$wrong $f"
		else
			[ ! -e "$n" ] || wrong="$wrong $f"
		fi
	done
	[ $want -gt 0 ] && [ -z "$wrong" ] &&
		ok "every image has the facts of $want that play video also without it, for a board that does not (src/appenv.h)" ||
		bad "the image's facts without video are wrong for:${wrong:- none that plays one}"
else
	bad "plastron's package/zyperos does not make the facts without video"
fi
rm -rf "$nov"

# The faces: libzyper looks, with no ZY_FONTS, in the image's copy of what it
# puts on the card; the payload has Lexend and the other faces by those names
fonts=$(sed -n 's/^#define FONTS_IMAGE "\(.*\)"$/\1/p' sdk/src/text.c)
[ "$fonts" = /usr/share/zyperos/card/ZyperOS ] && grep -q '^ZYPEROS_CARD = $(TARGET_DIR)/usr/share/zyperos/card$' $Z &&
	grep -q '^P=$OUT/ZyperOS$' mk/payload.sh &&
	ok "libzyper looks for its faces in $fonts, the image's copy of the card's ZyperOS folder" ||
	bad "sdk/src/text.c's FONTS_IMAGE ($fonts) is not where the image keeps the card's ZyperOS folder"
miss=
for f in $(sed -n '/^static const char \*const FILES/,/^};/p' sdk/src/text.c | grep -o '"[a-z-]*\.[ot]tf"' | tr -d '"'); do
	grep -q "^cp \"\$ROOT/design/fonts/$f\" \"\$P/\"" mk/payload.sh && [ -f "design/fonts/$f" ] || miss="$miss $f"
done
[ -z "$miss" ] && ok "and the payload puts each face it opens there, by its name" || bad "a face libzyper opens is not in the payload:$miss"

[ $fails = 0 ] || echo "sdk: $fails failed"
[ $fails = 0 ]
