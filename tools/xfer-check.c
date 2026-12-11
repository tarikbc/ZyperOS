/* SPDX-License-Identifier: GPL-3.0-only */
/* Can the browser get out of the roots?
 *
 *     make check-xfer
 *
 * Hare puts a file manager on the LAN. Everything else in it is a
 * convenience; this is the part that decides whether a stranger on the same
 * Wi-Fi can write to /mnt/SDCARD/ZyperOS/zyperos.elf. So the escapes get
 * written down as cases, including the ones that only work against a
 * plausible-looking implementation:
 *
 *   - "..", in front, in the middle, at the end
 *   - "..", percent-encoded, which beats a check that runs before decoding
 *   - a decoder that passes malformed escapes through as literals, which
 *     turns "%2%65" into "." for whoever decodes next
 *   - "a/../../b", which beats a check that only looks at the first component
 *   - an embedded NUL, which truncates the path after it has been approved
 *
 * And the second card's place (xfer_set_card2), on a handheld with a slot
 * for one: no place where there is none, a place that reaches nothing while
 * the card is out, and inside the card only while it is in - its own
 * folder names, "..", and a link anywhere on the way, which an ext4 card can
 * have and the system card cannot.
 *
 * No device, no network, and no filesystem but for that last: a scratch
 * card of links. Every other answer is a string.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/xfer.h"

static int failures;

/* The second card's systems, as xfer_set_card2 asks: PlayStation's folder
 * by EmulationStation's name, or its own, in any case */
static bool card2_systems(const char *folder)
{
	return !strcasecmp(folder, "psx") || !strcasecmp(folder, "PS1");
}

/* The card's systems, as xfer_set_systems asks: NES and GBA, in any case */
static bool known_systems(const char *folder)
{
	return !strcasecmp(folder, "NES") || !strcasecmp(folder, "GBA");
}

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

/* Refused. The message says what would have happened if it were not. */
static void deny(const char *req, const char *why)
{
	char out[XFER_PATH_MAX];

	if (xfer_resolve(req, out, sizeof out)) {
		printf("  FAIL: \"%s\" was allowed, and resolved to %s\n", req, out);
		printf("        %s\n", why);
		failures++;
	}
}

/* Allowed, and lands exactly where it should. */
static void allow(const char *req, const char *want)
{
	char out[XFER_PATH_MAX];

	if (!xfer_resolve(req, out, sizeof out)) {
		printf("  FAIL: \"%s\" was refused and should not have been\n", req);
		failures++;
		return;
	}
	if (strcmp(out, want)) {
		printf("  FAIL: \"%s\"\n        landed on %s\n        wanted   %s\n",
		       req, out, want);
		failures++;
	}
}

int main(void)
{
	char out[XFER_PATH_MAX];

	xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD",
	          "/mnt/SDCARD/.userdata/shared");

	printf("xfer: what the browser can reach\n");

	printf("  the roots:\n");
	CHECK(xfer_root_count() == 8, "expected 8 roots, got %d", xfer_root_count());
	CHECK(xfer_root_at(0) && !strcmp(xfer_root_at(0)->path, "/mnt/SDCARD/Roms"),
	      "roms root wrong: %s", xfer_root_at(0) ? xfer_root_at(0)->path : "(none)");
	CHECK(xfer_root_at(1) && !strcmp(xfer_root_at(1)->path, "/mnt/SDCARD/Music"),
	      "music root wrong: %s", xfer_root_at(1) ? xfer_root_at(1)->path : "(none)");
	CHECK(xfer_root_at(2) && !strcmp(xfer_root_at(2)->path, "/mnt/SDCARD/Audiobooks"),
	      "books root wrong: %s", xfer_root_at(2) ? xfer_root_at(2)->path : "(none)");
	CHECK(xfer_root_at(3) && !strcmp(xfer_root_at(3)->path, "/mnt/SDCARD/Videos"),
	      "videos root wrong: %s", xfer_root_at(3) ? xfer_root_at(3)->path : "(none)");
	/* The menu music's own folder, Menu Music in the sidebar */
	CHECK(xfer_root_at(4) && !strcmp(xfer_root_at(4)->path, "/mnt/SDCARD/Menu Music") &&
	      !strcmp(xfer_root_at(4)->name, "bgm"),
	      "bgm root wrong: %s", xfer_root_at(4) ? xfer_root_at(4)->path : "(none)");
	CHECK(xfer_root_at(5) && !strcmp(xfer_root_at(5)->path, "/mnt/SDCARD/Bios"),
	      "bios root wrong: %s", xfer_root_at(5) ? xfer_root_at(5)->path : "(none)");
	CHECK(xfer_root_at(6) && !strcmp(xfer_root_at(6)->path, "/mnt/SDCARD/Saves"),
	      "saves root wrong: %s", xfer_root_at(6) ? xfer_root_at(6)->path : "(none)");
	CHECK(xfer_root_at(7) &&
	      !strcmp(xfer_root_at(7)->path, "/mnt/SDCARD/.userdata/shared/.zyperos"),
	      "states root wrong: %s", xfer_root_at(7) ? xfer_root_at(7)->path : "(none)");
	CHECK(xfer_root_at(8) == NULL, "a ninth root appeared");
	allow("bgm/Pixel Quest/01 Title.mp3", "/mnt/SDCARD/Menu Music/Pixel Quest/01 Title.mp3");
	allow("videos/Film.mp4", "/mnt/SDCARD/Videos/Film.mp4");

	printf("  ordinary paths land where they should:\n");
	allow("roms", "/mnt/SDCARD/Roms");
	allow("roms/NES", "/mnt/SDCARD/Roms/NES");
	allow("roms/NES/Contra%20(USA).zip", "/mnt/SDCARD/Roms/NES/Contra (USA).zip");
	allow("music/Radiohead/The%20Bends/01%20Planet%20Telex.mp3",
	      "/mnt/SDCARD/Music/Radiohead/The Bends/01 Planet Telex.mp3");
	allow("books/Some%20Book/01.m4b", "/mnt/SDCARD/Audiobooks/Some Book/01.m4b");
	allow("bios", "/mnt/SDCARD/Bios");
	allow("saves/NES/Contra.srm", "/mnt/SDCARD/Saves/NES/Contra.srm");
	/* Box art lives in a dot directory, so dot-leading names are ordinary
	 * here and only the two dot ENTRIES are special. */
	allow("roms/NES/.media/Contra.png", "/mnt/SDCARD/Roms/NES/.media/Contra.png");
	allow("roms/NES/.cheevos", "/mnt/SDCARD/Roms/NES/.cheevos");
	/* Tidied rather than refused: a browser that joins paths sloppily is not
	 * an attacker, and "a//b" means what it looks like it means. */
	allow("roms//NES///Contra.zip", "/mnt/SDCARD/Roms/NES/Contra.zip");
	allow("roms/./NES/./Contra.zip", "/mnt/SDCARD/Roms/NES/Contra.zip");
	allow("roms/NES/", "/mnt/SDCARD/Roms/NES");
	/* Three dots is a filename, not a climb, and this case is here because it
	 * LOOKS like one: "..%2e" decodes to "..." and the first version of this
	 * file asserted it should be refused. It resolves inside the root and
	 * simply will not exist. Refusing it would be a check that had learned
	 * the shape of an attack rather than its meaning. */
	allow("roms/..%2e/x", "/mnt/SDCARD/Roms/.../x");

	printf("  what a delete may take:\n");
	{
		static const struct { const char *abs; xfer_del want; } t[] = {
			{ "/mnt/SDCARD/Roms",                             XFER_DEL_NO },
			{ "/mnt/SDCARD/Music",                            XFER_DEL_NO },
			{ "/mnt/SDCARD/Audiobooks",                       XFER_DEL_NO },
			{ "/mnt/SDCARD/Bios",                             XFER_DEL_NO },
			{ "/mnt/SDCARD/.userdata/shared/.zyperos",         XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/NES",                         XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/NES/Some Disc Game",          XFER_DEL_ALL },
			{ "/mnt/SDCARD/Roms/NES/.media",                  XFER_DEL_ALL },
			{ "/mnt/SDCARD/Music/Radiohead",                  XFER_DEL_ALL },
			{ "/mnt/SDCARD/Music/Radiohead/The Bends",        XFER_DEL_ALL },
			{ "/mnt/SDCARD/Audiobooks/Some Book",             XFER_DEL_ALL },
			{ "/mnt/SDCARD/Menu Music",                       XFER_DEL_NO },
			{ "/mnt/SDCARD/Menu Music/Pixel Quest",           XFER_DEL_ALL },
			{ "/mnt/SDCARD/Menu Music/Title.mp3",             XFER_DEL_ALL },
			{ "/mnt/SDCARD/Saves/NES",                        XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Bios/sub",                         XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/.userdata/shared/.zyperos/NES",     XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Roms/",                            XFER_DEL_NO },
			{ "/mnt/SDCARD/ZyperOS",                           XFER_DEL_NO },
			{ "/mnt/SDCARD/Musical",                          XFER_DEL_NO },
		};
		size_t k;
		const char *why;

		for (k = 0; k < sizeof t / sizeof t[0]; k++)
			CHECK(xfer_delete_rule(t[k].abs, &why) == t[k].want,
			      "%s: got %d, wanted %d", t[k].abs, xfer_delete_rule(t[k].abs, NULL),
			      t[k].want);
		xfer_delete_rule("/mnt/SDCARD/Roms/NES", &why);
		CHECK(why && why[0], "and a reason when it will not");
	}

	printf("  a console's own folder, by systems.cfg's names:\n");
	{
		static const struct { const char *abs; bool console; xfer_del want; } t[] = {
			{ "/mnt/SDCARD/Roms/NES",                         true,  XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/NES/",                        true,  XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/nes",                         true,  XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/Mine",                        false, XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Roms/NES/Rom Hacks",               false, XFER_DEL_ALL },
			{ "/mnt/SDCARD/Roms/NES/GBA",                     false, XFER_DEL_ALL },
			{ "/mnt/SDCARD/.userdata/shared/.zyperos/NES",     true,  XFER_DEL_NO },
			{ "/mnt/SDCARD/.userdata/shared/.zyperos/Other",   false, XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Saves/NES",                        false, XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Bios/NES",                         false, XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Music/NES",                        false, XFER_DEL_ALL },
			{ "/mnt/SDCARD/Roms",                             false, XFER_DEL_NO },
		};
		size_t k;

		xfer_set_systems(known_systems);
		for (k = 0; k < sizeof t / sizeof t[0]; k++) {
			CHECK(xfer_console(t[k].abs) == t[k].console, "%s: a console's folder %s",
			      t[k].abs, t[k].console ? "not seen" : "seen where there is none");
			CHECK(xfer_delete_rule(t[k].abs, NULL) == t[k].want, "%s: got %d, wanted %d",
			      t[k].abs, xfer_delete_rule(t[k].abs, NULL), t[k].want);
		}
		xfer_set_systems(NULL);
		/* Before the launcher says its systems: every folder at the top of
		 * ROMs is a console's, and none in the states */
		CHECK(xfer_console("/mnt/SDCARD/Roms/Mine"), "a top ROMs folder is not a console's without systems.cfg");
		CHECK(!xfer_console("/mnt/SDCARD/.userdata/shared/.zyperos/NES"),
		      "a states folder is a console's without systems.cfg");
	}

	printf("  climbing out, in every shape:\n");
	deny("roms/../ZyperOS/zyperos.elf", "the launcher, overwritable from a phone");
	deny("roms/..", "one level is all it takes");
	deny("music/../ZyperOS", "up out of the Music root");
	deny("..", "no root at all, just up");
	deny("../ZyperOS", "up, before any root");
	deny("roms/NES/../../ZyperOS", "past the root from inside a subfolder");
	deny("roms/a/../../b", "a check that only reads the first component");
	deny("roms/NES/..%2f..%2fZyperOS", "a slash that only exists after decoding");
	deny("roms/%2e%2e/ZyperOS", "dots that only exist after decoding");
	deny("roms/%2E%2E/ZyperOS", "the same, in upper case");
	deny("roms/.%2e/ZyperOS", "half encoded, half not - '.' plus '%2e' is '..'");
	deny("/mnt/SDCARD/ZyperOS/zyperos.elf", "an absolute path, asked for plainly");
	deny("/roms/NES", "absolute, wearing a root's name");
	deny("cores/fceumm_libretro.so", "a root that is deliberately not offered");
	deny("zyperos/zyperos.elf", "a root that does not exist");
	deny("", "nothing at all");
	deny("roms%2fNES%2f..%2f..%2fZyperOS", "the whole path encoded");

	printf("  malformed escapes are refused, not passed through:\n");
	/* A decoder that emits a literal '%' for a bad escape hands the next
	 * layer a string that decodes again. Refusing means there is one
	 * reading of anything that gets past here. */
	deny("roms/%2", "a truncated escape");
	deny("roms/%zz", "not hex");
	deny("roms/%2%65/x", "'%2' then 'e' - '.' to whoever decodes twice");
	deny("roms/%", "a bare percent");

	printf("  bytes that would change the path after it was approved:\n");
	deny("roms/NES/Contra.zip%00.png", "a NUL, truncating past the check");
	deny("roms/NES/a%0d%0ab", "a newline, for whatever reads this next");
	deny("roms/NES/a%09b", "a tab");

	printf("  and things too long to fit:\n");
	{
		char big[XFER_PATH_MAX * 2];
		int n = snprintf(big, sizeof big, "roms/");
		memset(big + n, 'a', sizeof big - (size_t)n - 1);
		big[sizeof big - 1] = '\0';
		deny(big, "one component longer than any name");

		/* Exactly at the caller's buffer, rather than at ours. */
		CHECK(!xfer_resolve("roms/NES/Contra.zip", out, 8),
		      "a path was written into a buffer too small to hold it");
	}

	printf("  the launcher's own config is not a save state:\n");
	{
		/* Save states share a directory with cheevos.cfg and favorites.cfg.
		 * cheevos.cfg is the only record of an unlock the account has not
		 * seen, so it must not be reachable by a route that deletes. */
		allow("states/NES/Contra%20(USA).zip.auto.state",
		      "/mnt/SDCARD/.userdata/shared/.zyperos/NES/Contra (USA).zip.auto.state");
		deny("states/cheevos.cfg", "unlocks the account has not seen yet");
		deny("states/favorites.cfg", "the favorites list");
		deny("states/NES/anything.cfg", "a config anywhere under the root");
		deny("states/%63heevos.cfg", "the same, spelled with an escape");
		/* Only under that root - a .cfg elsewhere is an ordinary file, and
		 * over-blocking would be a rule that had learned a filename rather
		 * than a reason. */
		allow("roms/NES/notes.cfg", "/mnt/SDCARD/Roms/NES/notes.cfg");
	}

	printf("  a rename's destination is one name, not a path:\n");
	CHECK(xfer_name_ok("Contra (USA).zip"), "an ordinary name was refused");
	CHECK(xfer_name_ok(".media"), "a dot-leading name was refused");
	CHECK(!xfer_name_ok(""), "an empty name was allowed");
	CHECK(!xfer_name_ok("."), "'.' was allowed");
	CHECK(!xfer_name_ok(".."), "'..' was allowed");
	CHECK(!xfer_name_ok("../x"), "a name climbed a directory");
	CHECK(!xfer_name_ok("a/b"), "a name carried a separator");
	CHECK(!xfer_name_ok("/etc/passwd"), "a name was an absolute path");
	CHECK(!xfer_name_ok("a\nb"), "a name carried a newline");
	/* vfat drops these silently, so the rename would report success and
	 * produce a file the next listing cannot find under the name given. */
	CHECK(!xfer_name_ok("trailing "), "a trailing space was allowed");
	CHECK(!xfer_name_ok("trailing."), "a trailing dot was allowed");

	/* The rest of what vfat will not store. These reached open() and came back
	 * EINVAL, which the upload route then reported as 507 "could not write
	 * that to the card" - a full-disk message about a legal-looking name. The
	 * colon is the one that turns up on a real card: plenty of dumps are
	 * named "Game: Subtitle". */
	printf("  and the characters vfat will not store:\n");
	CHECK(!xfer_name_ok("Game: Subtitle.zip"), "a colon was allowed");
	CHECK(!xfer_name_ok("what?.zip"),          "a question mark was allowed");
	CHECK(!xfer_name_ok("star*.zip"),          "an asterisk was allowed");
	CHECK(!xfer_name_ok("pipe|x.zip"),         "a pipe was allowed");
	CHECK(!xfer_name_ok("a<b.zip"),            "a less-than was allowed");
	CHECK(!xfer_name_ok("a>b.zip"),            "a greater-than was allowed");
	CHECK(!xfer_name_ok("say\"hi\".zip"),      "a double quote was allowed");
	CHECK(!xfer_name_ok("back\\slash.zip"),    "a backslash was allowed");
	/* Still legal, and the reason the check is a set and not "punctuation":
	 * these turn up in real ROM names constantly. */
	CHECK(xfer_name_ok("Pokemon - Emerald (USA, Europe).zip"),
	      "an ordinary ROM name was refused");
	CHECK(xfer_name_ok("Marvel vs. Capcom [!].zip"),
	      "brackets and dots were refused");
	CHECK(xfer_name_ok("apostrophe's & ampersand.zip"),
	      "an apostrophe or ampersand was refused");

	/* A path read back from the card (the server's list of its part-files,
	 * src/hare.c): every refusal here is by its names alone, before the card
	 * is asked anything, so none of these needs one. What a symbolic link
	 * does to a path that passes is tools/hare-check.c's, on a real tree. */
	printf("  a path read back from the card is inside a root, or refused:\n");
	CHECK(!xfer_inside("/mnt/SDCARD/secret.part"),             "the card's top level passed");
	CHECK(!xfer_inside("/mnt/SDCARD/ZyperOS/zyperos.elf"),     "the launcher passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms"),                    "a root itself passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/"),                   "a root with a slash passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms.part"),               "a name beside a root passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/../ZyperOS/x.part"),  "\"..\" climbed out");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/NES/../../x.part"),   "\"..\" in the middle climbed out");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/NES/.."),             "\"..\" at the end passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/./NES/x.part"),       "\".\" passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms//NES/x.part"),        "an empty name passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/NES/"),               "a trailing slash passed");
	CHECK(!xfer_inside("mnt/SDCARD/Roms/NES/x.part"),          "a relative path passed");
	CHECK(!xfer_inside(""),                                    "nothing passed");
	CHECK(!xfer_inside(NULL),                                  "NULL passed");

	/* THE SECOND CARD. With none set (a handheld with one slot) the roots
	 * above are the eight; set, it is the place after ROMs, and a path
	 * into it lands only while the card is in. */
	printf("  the second card: a place after ROMs, reaching nothing while it is out:\n");
	{
		const char *why;

		xfer_set_card2("/mnt/SDCARD2", card2_systems);
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		CHECK(xfer_root_count() == 9, "expected 9 roots with a second card, got %d", xfer_root_count());
		CHECK(xfer_root_at(1) && !strcmp(xfer_root_at(1)->name, "card2") &&
		      !strcmp(xfer_root_at(1)->path, "/mnt/SDCARD2") && xfer_root_at(1)->card2 &&
		      !strcmp(xfer_root_at(1)->label, "Second Card"),
		      "the second card is not the place after ROMs: %s", xfer_root_at(1) ? xfer_root_at(1)->name : "(none)");
		CHECK(xfer_root_at(2) && !strcmp(xfer_root_at(2)->name, "music"), "Music is not after it");
		CHECK(xfer_card2_state() == XFER_CARD2_NONE, "the card is a place before cardslot said anything");
		/* Nothing said yet: no place, and nothing out either */
		deny("card2", "the second card was reached before cardslot said anything");
		deny("card2/roms/psx/Crash.chd", "a game on the second card was reached before cardslot said anything");
		CHECK(!xfer_card2_out("card2/roms"), "a card cardslot has said nothing of is out");
		/* Out: the place is there, and every path into it refused */
		xfer_card2_set(XFER_CARD2_OUT, NULL);
		deny("card2", "the second card's top was reached while it is out");
		deny("card2/roms/psx/Crash.chd", "a game was reached on a card that is out");
		CHECK(xfer_card2_out("card2") && xfer_card2_out("card2/roms/psx") && xfer_card2_out("card2%2Froms"),
		      "a path into the card out is not said to be out");
		CHECK(!xfer_card2_out("roms/NES") && !xfer_card2_out("card2x") && !xfer_card2_out("card"),
		      "a path that is not the card's is said to be out");
		CHECK(!xfer_inside("/mnt/SDCARD2/roms/psx/x.part"), "a part on a card that is out is inside a root");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms/psx/Game", &why) == XFER_DEL_NO,
		      "a delete on a card that is out is allowed");
		allow("roms/NES/Contra.nes", "/mnt/SDCARD/Roms/NES/Contra.nes");
		/* In, games in roms/ as ROCKNIX keeps them */
		xfer_card2_set(XFER_CARD2_IN, "/mnt/SDCARD2/roms");
		CHECK(xfer_card2_state() == XFER_CARD2_IN && !strcmp(xfer_card2_games(), "/mnt/SDCARD2/roms"),
		      "the card is not in with its games folder");
		CHECK(!xfer_card2_out("card2/roms"), "a card that is in is out");
		allow("card2", "/mnt/SDCARD2");
		allow("card2/roms/psx/Crash%20Bandicoot.chd", "/mnt/SDCARD2/roms/psx/Crash Bandicoot.chd");
		allow("card2/bios/scph1001.bin", "/mnt/SDCARD2/bios/scph1001.bin");
		deny("card2/..", "\"..\" left the second card");
		deny("card2/../SDCARD/ZyperOS/zyperos.elf", "\"..\" reached the system card");
		deny("card2/roms/../../SDCARD", "\"..\" in the middle left the second card");
		deny("card2/%2e%2e/SDCARD", "an encoded \"..\" left the second card");
		deny("/mnt/SDCARD2/roms", "an absolute path was taken for the card's");
		CHECK(xfer_console("/mnt/SDCARD2/roms/psx") && xfer_console("/mnt/SDCARD2/roms/PS1/"),
		      "PlayStation's folder on the card is no console's");
		CHECK(!xfer_console("/mnt/SDCARD2/roms/Foo"), "a folder of no system is a console's");
		CHECK(!xfer_console("/mnt/SDCARD2/psx"), "a folder outside the card's games folder is a console's");
		CHECK(!xfer_console("/mnt/SDCARD2/roms/psx/Hacks"), "a folder in a console's is a console's");
		CHECK(!xfer_console("/mnt/SDCARD2/roms"), "the games folder is a console's");
		CHECK(xfer_delete_rule("/mnt/SDCARD2", &why) == XFER_DEL_NO, "the card's top may go");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms", &why) == XFER_DEL_NO && why[0] &&
		      xfer_delete_rule("/mnt/SDCARD2/roms/", &why) == XFER_DEL_NO,
		      "the card's games folder may go");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms/psx", &why) == XFER_DEL_NO, "a console's folder on the card may go");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms/Foo", &why) == XFER_DEL_EMPTY,
		      "a folder at the top of the card's games is not empty-only");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms/psx/Game", &why) == XFER_DEL_ALL,
		      "a game's folder on the card does not go whole");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/bios", &why) == XFER_DEL_EMPTY,
		      "a folder at the card's top is not empty-only");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/bios/sub", &why) == XFER_DEL_ALL,
		      "a folder deeper on the card does not go whole");
		/* Games at the card's top, as ArkOS's second card keeps them */
		xfer_card2_set(XFER_CARD2_IN, "/mnt/SDCARD2");
		CHECK(xfer_console("/mnt/SDCARD2/psx") && !xfer_console("/mnt/SDCARD2/bios"),
		      "with games at the top, its consoles are not the top's system folders");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/psx", &why) == XFER_DEL_NO, "a console's folder at the top may go");
		/* A games folder that is not on the card is no card in */
		xfer_card2_set(XFER_CARD2_IN, "/mnt/SDCARD/Roms");
		CHECK(xfer_card2_state() == XFER_CARD2_OUT, "a games folder off the card made the card in");
		xfer_card2_set(XFER_CARD2_IN, "/mnt/SDCARD2x");
		CHECK(xfer_card2_state() == XFER_CARD2_OUT, "a games folder beside the card made the card in");
		/* None set again: the eight */
		xfer_set_card2(NULL, NULL);
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		CHECK(xfer_root_count() == 8, "the second card stayed with none set: %d roots", xfer_root_count());
		deny("card2", "a handheld with one slot reached a second card");
	}

	/* An ext4 card has links, the system card none: a path into the card
	 * through a link anywhere on the way is refused, whether it points out
	 * of the card or back into it, a file or a folder; a name that is not
	 * there yet (an upload's) is a name like any other. */
	printf("  and on the second card, no link on the way:\n");
	{
		char dir[] = "/tmp/zyperos-xfer-card2-XXXXXX", p[256], c2[200], want[300];

		if (!mkdtemp(dir)) {
			CHECK(0, "no scratch folder for the card's links");
		} else {
			snprintf(c2, sizeof c2, "%s/card2", dir);
			mkdir(c2, 0777);
			snprintf(p, sizeof p, "%s/roms", c2);               mkdir(p, 0777);
			snprintf(p, sizeof p, "%s/roms/psx", c2);           mkdir(p, 0777);
			snprintf(p, sizeof p, "%s/out", c2);                symlink("/", p);
			snprintf(p, sizeof p, "%s/roms/back", c2);          symlink("psx", p);
			snprintf(p, sizeof p, "%s/roms/psx/game.chd", c2);  symlink("/etc/hosts", p);
			xfer_set_card2(c2, card2_systems);
			xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
			snprintf(p, sizeof p, "%s/roms", c2);
			xfer_card2_set(XFER_CARD2_IN, p);
			deny("card2/out", "a link out of the card was taken");
			deny("card2/out/etc/hosts", "a path through a link out of the card was taken");
			deny("card2/roms/back", "a link inside the card was taken");
			deny("card2/roms/back/new.chd", "a path through a link inside the card was taken");
			deny("card2/roms/psx/game.chd", "a file that is a link was taken");
			snprintf(want, sizeof want, "%s/roms/psx/new.chd", c2);
			allow("card2/roms/psx/new.chd", want);
			snprintf(want, sizeof want, "%s/roms/psx/New Folder/new.chd", c2);
			allow("card2/roms/psx/New%20Folder/new.chd", want);
			/* A part-file's line read back (src/hare.c): inside while the
			 * card is in, not once it is out */
			snprintf(want, sizeof want, "%s/roms/psx/new.chd.part", c2);
			CHECK(xfer_inside(want), "a part on the card in is not inside a root");
			xfer_card2_set(XFER_CARD2_OUT, NULL);
			CHECK(!xfer_inside(want), "a part on the card out is inside a root");
			xfer_set_card2(NULL, NULL);
			snprintf(p, sizeof p, "%s/roms/psx/game.chd", c2);  remove(p);
			snprintf(p, sizeof p, "%s/roms/back", c2);          remove(p);
			snprintf(p, sizeof p, "%s/out", c2);                remove(p);
			snprintf(p, sizeof p, "%s/roms/psx", c2);           rmdir(p);
			snprintf(p, sizeof p, "%s/roms", c2);               rmdir(p);
			rmdir(c2);
			rmdir(dir);
		}
	}

	if (failures) { printf("\n%d check(s) failed\n", failures); return 1; }
	printf("\nok: every check passed\n");
	return 0;
}
