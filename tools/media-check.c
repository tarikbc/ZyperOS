/* A game's Cover and Video page, the parts a device cannot show you
 * (DESIGN.md 11.34):
 *
 *   make check-media
 *
 *   - where a cover came from (src/artsrc.h): the record's line, read back
 *     as written, a line that is not one refused, and two records the same
 *     picture only when source, kind, region and artist all are;
 *   - Use as Cover and Put Back on a card of small files (src/mediafile.c):
 *     the picture in as the cover, the cover there was to .media/.before,
 *     the records with them, and Put Back swapping both back, twice over;
 *     a game with no cover keeps no Before; a copy that fails changes
 *     nothing;
 *   - an MP4's length from its mvhd, both versions, and none from what is
 *     not one: crafted files (a box of size 0, a 64-bit size past the file
 *     or under its header, a box past its parent or the file, an empty or
 *     short mvhd, 5000 boxes before the moov) all say -1, read in bounds
 *     (the check is built with AddressSanitizer and UBSan where the
 *     compiler has them).
 *
 * And whether there is a network to ask (mf_unreachable): begun offline,
 * or every source asked gave no answer, as on a Pixel 2 with no Wi-Fi
 * adapter whose USB cable's network is up.
 *
 * And a cover of the player's own, which no source has: Before still after a
 * second and a third pick; with the power gone at each step of a change; and
 * where a version before this one left it, with the name Put Back gives a
 * cover between the two. On a card that takes no more at any of those steps
 * the change is said not to have worked, and none is lost. What a run fetched
 * lands only where there is no cover (mf_file_landed), a video where there is
 * none, and a page a server answered with nowhere. A link or a FIFO at a name a
 * fetch writes to goes first, in RAM too, and nothing is written through it. A
 * change beside another thread's transaction on the library works, and leaves
 * that one open.
 *
 * Links src/mediafile.c (by tools/media-cut.c), src/artsrc.c and src/db.c, and not SDL or the
 * network.
 */
#include "../src/artsrc.h"
#include "../src/card2io.h"
#include "../src/db.h"
#include "../src/mediafetch.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern int media_cut, media_full, media_refused;      /* tools/media-cut.c */
extern bool media_full_once;
extern const char *media_meanwhile;
extern bool media_list_full, media_unsynced;
static char root[] = "/tmp/zyperos-media-check-XXXXXX";
static int failures;

#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); putchar('\n'); failures++; } } while (0)

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "wb");

	if (f) { fputs(text, f); fclose(f); }
}

/* `a` and `b` with one time, as two names of one data have */
static void same_time(const char *a, const char *b)
{
	struct timespec t[2] = { { 1000, 0 }, { 1000, 0 } };

	CHECK(!utimensat(AT_FDCWD, a, t, 0) && !utimensat(AT_FDCWD, b, t, 0), "no old time to give");
}

static bool holds(const char *path, const char *text);

/* How many hidden kept files in `dir` hold `text`; they are gone then */
static int kept_in(const char *dir, const char *text)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char p[1900];
	int n = 0;

	while (d && (e = readdir(d))) {
		if (e->d_name[0] != '.' || !strstr(e->d_name, ".zyperos-kept")) continue;
		snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
		if (!holds(p, text)) continue;
		n++;
		unlink(p);
		rewinddir(d);
	}
	if (d) closedir(d);
	return n;
}

static int kept_away(const char *text) { return kept_in(root, text); }

static bool holds(const char *path, const char *text)
{
	char buf[256] = "";
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = '\0';
	return !strcmp(buf, text);
}

static void records(void)
{
	art_source a = { .src = AS_SS, .kind = AK_BOX, .region = "us", .by = "" }, b, c;
	char line[256];

	printf("where a cover came from, as a line:\n");
	CHECK(artsrc_format(&a, line, sizeof line) && !strcmp(line, "ss|box|us|"), "wrote \"%s\"", line);
	CHECK(artsrc_parse(line, &b) && artsrc_same(&a, &b), "read back as written");
	a = (art_source){ .src = AS_SG, .kind = AK_FAN, .region = "", .by = "Midgarsormr" };
	CHECK(artsrc_format(&a, line, sizeof line) && artsrc_parse(line, &b) && artsrc_same(&a, &b) &&
	      !strcmp(b.by, "Midgarsormr"), "an artist kept: \"%s\"", line);
	a = (art_source){ .src = AS_LR, .kind = AK_BOX, .region = "", .by = "Pipe|Name" };
	CHECK(!artsrc_format(&a, line, sizeof line), "a name with | in it is not written");
	CHECK(!artsrc_parse("xx|box||", &b) && b.src == AS_NONE, "a source it does not know is none");
	CHECK(!artsrc_parse("ss|poster||", &b), "nor a kind");
	CHECK(!artsrc_parse("ss|box", &b), "nor half a line");
	a = (art_source){ .src = AS_SS, .kind = AK_BOX, .region = "us", .size = 9000, .small = 4000 };
	CHECK(artsrc_format(&a, line, sizeof line) && !strcmp(line, "ss|box|us||9000 4000") && artsrc_parse(line, &b) && artsrc_same(&a, &b) &&
	      artsrc_of(&b, 9000) && artsrc_of(&b, 4000) && !artsrc_of(&b, 5000), "and the file it is of, in both its sizes");
	CHECK(artsrc_parse("ss|box|us|", &b) && !artsrc_of(&b, 0), "a line with no size is of no file it knows");
	a = (art_source){ .src = AS_SS, .kind = AK_BOX, .region = "us", .by = "" };
	c = (art_source){ .src = AS_SS, .kind = AK_BOX, .region = "jp", .by = "" };
	CHECK(!artsrc_same(&a, &c), "another region is another picture");
	c = (art_source){ .src = AS_LR, .kind = AK_BOX, .region = "us", .by = "" };
	CHECK(!artsrc_same(&a, &c), "another source too");
	b.src = AS_NONE;
	CHECK(!artsrc_same(&b, &b), "and no record is the same as nothing");
	CHECK(!strcmp(artsrc_name(AS_SS), "ScreenScraper") && !strcmp(artsrc_name(AS_LR), "libretro") &&
	      !strcmp(artsrc_name(AS_SG), "SteamGridDB"), "the sources by their own names");
}

static void use_and_put_back(void)
{
	char roms[600], dest[1600], before[1600], from[700], p[1600];
	art_source us = { .src = AS_SS, .kind = AK_BOX, .region = "us", .by = "" }, jp = { .src = AS_LR, .kind = AK_BOX, .region = "", .by = "Game (Japan)" }, got;
	struct stat st;

	printf("Use as Cover and Put Back on a card:\n");
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(p, sizeof p, "%s/SNES", roms);
	mkdir(roms, 0777);
	mkdir(p, 0777);
	snprintf(from, sizeof from, "%s/offer.img", root);

	/* A game with no cover: the picture comes in, nothing goes to Before */
	put(from, "us-box");
	CHECK(mf_file_use(roms, "SNES", "Game", from, &us, dest, sizeof dest), "the first cover came in");
	CHECK(holds(dest, "us-box"), "as the cover");
	CHECK(mf_before_path(roms, "SNES", "Game", before, sizeof before) && stat(before, &st) != 0,
	      "and nothing is Before, as nothing was there");
	CHECK(artsrc_get("SNES", "Game", &got) && artsrc_same(&got, &us), "recorded as ScreenScraper's");
	CHECK(!artsrc_get_before("SNES", "Game", &got), "and no record of a Before");
	CHECK(!mf_file_put_back(roms, "SNES", "Game"), "Put Back has nothing to put back");

	/* Another: the one there was goes to Before, its record with it */
	put(from, "jp-box");
	CHECK(mf_file_use(roms, "SNES", "Game", from, &jp, dest, sizeof dest), "a second cover came in");
	CHECK(holds(dest, "jp-box") && holds(before, "us-box"), "the first is Before now");
	CHECK(artsrc_get("SNES", "Game", &got) && artsrc_same(&got, &jp), "the shelf's record is the second's");
	CHECK(artsrc_get_before("SNES", "Game", &got) && artsrc_same(&got, &us), "Before's the first's");
	snprintf(p, sizeof p, "%s/SNES/.media/Game.png.pick", roms);
	CHECK(stat(p, &st) != 0, "and the copy it came in as is gone");

	/* Put Back, and back again */
	CHECK(mf_file_put_back(roms, "SNES", "Game"), "Put Back");
	CHECK(holds(dest, "us-box") && holds(before, "jp-box"), "the two changed places");
	CHECK(artsrc_get("SNES", "Game", &got) && artsrc_same(&got, &us) &&
	      artsrc_get_before("SNES", "Game", &got) && artsrc_same(&got, &jp), "and their records");
	CHECK(mf_file_put_back(roms, "SNES", "Game") && holds(dest, "jp-box") && holds(before, "us-box"),
	      "and back again: one level, either way");

	/* A copy that cannot be made changes nothing */
	snprintf(from, sizeof from, "%s/not-there.img", root);
	CHECK(!mf_file_use(roms, "SNES", "Game", from, &us, dest, sizeof dest), "a picture that is not there");
	CHECK(holds(dest, "jp-box") && holds(before, "us-box"), "leaves the cover and Before as they were");
	CHECK(artsrc_get("SNES", "Game", &got) && artsrc_same(&got, &jp), "and the record");

	/* A part that may be its file's own data is kept aside (src/leftover.h) */
	put(dest, "jp-box");
	put(before, "jp-box");
	same_time(dest, before);
	snprintf(from, sizeof from, "%s/offer.img", root);
	put(from, "eu-box-art");
	CHECK(mf_file_use(roms, "SNES", "Game", from, &us, dest, sizeof dest), "a cover over a Before that is its twin");
	/* The kept name follows the picture it shares data with, into .before */
	snprintf(p, sizeof p, "%s/SNES/.media/.before/.Game.png.zyperos-kept", roms);
	CHECK(holds(p, "jp-box"), "the twin was renamed onto");
	CHECK(holds(dest, "eu-box-art") && holds(before, "jp-box"), "the cover and Before");
	/* The same for the name Put Back goes through, a twin of Before */
	snprintf(p, sizeof p, "%s/SNES/.media/Game.png.swap", roms);
	put(p, "jp-box");
	same_time(before, p);
	CHECK(mf_file_put_back(roms, "SNES", "Game"), "Put Back with a twin in its way");
	/* ...and back with it as the cover */
	snprintf(p, sizeof p, "%s/SNES/.media/.Game.png.zyperos-kept", roms);
	CHECK(holds(p, "jp-box"), "the twin in the way was renamed onto");
	CHECK(holds(dest, "jp-box") && holds(before, "eu-box-art"), "the two changed places");

	artsrc_forget("SNES", "Game");
	CHECK(!artsrc_get("SNES", "Game", &got) && !artsrc_get_before("SNES", "Game", &got),
	      "a deleted game's records go");
}

#define REAL "the real cover, nowhere else"

/* The covers of one game, as files: NULL for one that is not there */
typedef struct { char roms[600], dest[1600], before[1600], swap[1600], swap2[1600], kept[1600], kept2[1600]; } covers;

static void lay(covers *c, const char *stem, const char *dest, const char *before, const char *swap)
{
	char p[1600];

	snprintf(c->roms, sizeof c->roms, "%s/Roms", root);
	snprintf(p, sizeof p, "%s/SNES/.media/.before", c->roms);
	mkdir(p, 0777);
	mf_media_path(c->roms, "SNES", stem, ".png", c->dest, sizeof c->dest);
	mf_before_path(c->roms, "SNES", stem, c->before, sizeof c->before);
	mf_media_path(c->roms, "SNES", stem, ".png.swap", c->swap, sizeof c->swap);
	mf_media_path(c->roms, "SNES", stem, ".png.swap2", c->swap2, sizeof c->swap2);
	if (dest) put(c->dest, dest); else unlink(c->dest);
	if (before) put(c->before, before); else unlink(c->before);
	if (swap) put(c->swap, swap); else unlink(c->swap);
	mf_media_path(c->roms, "SNES", stem, ".png.kept", c->kept, sizeof c->kept);
	mf_media_path(c->roms, "SNES", stem, ".png.kept2", c->kept2, sizeof c->kept2);
	unlink(c->swap2);
	unlink(c->kept);
	unlink(c->kept2);
	artsrc_forget("SNES", stem);
}

static bool pick(covers *c, const char *stem, const char *text, const art_source *as)
{
	char from[700], dest[1600];

	snprintf(from, sizeof from, "%s/offer.img", root);
	put(from, text);
	return mf_file_use(c->roms, "SNES", stem, from, as, dest, sizeof dest) && holds(c->dest, text);
}

/* The player's own cover, and covers of the sources' tried over it */
static void players_own(void)
{
	art_source us = { .src = AS_SS, .kind = AK_BOX, .region = "us" }, jp = { .src = AS_LR, .kind = AK_BOX, .by = "Game (Japan)" },
	           fan = { .src = AS_SG, .kind = AK_FAN, .by = "Midgarsormr" }, got;
	struct stat was;
	covers c;
	char small[700], twin[1700], media[1300], other[1300];

	printf("the player's own cover, and others tried:\n");
	lay(&c, "Own", REAL, NULL, NULL);
	CHECK(pick(&c, "Own", "us-box", &us) && holds(c.before, REAL), "it is Before");
	CHECK(pick(&c, "Own", "the jp-box", &jp) && holds(c.before, REAL), "after a second too, not the first one tried");
	CHECK(pick(&c, "Own", "a fan's cover", &fan) && holds(c.before, REAL), "and after a third");
	CHECK(artsrc_get("SNES", "Own", &got) && artsrc_same(&got, &fan) && !artsrc_get_before("SNES", "Own", &got),
	      "the shelf's record is the third's, and Before's is none");
	CHECK(mf_file_put_back(c.roms, "SNES", "Own") && holds(c.dest, REAL) && holds(c.before, "a fan's cover"), "Put Back gives it");
	CHECK(pick(&c, "Own", "us-box", &us) && holds(c.before, REAL), "and another after that has it Before again");

	/* art_shrink, later and on its own thread, makes the picked one smaller */
	snprintf(small, sizeof small, "%s/small.png", root);
	put(small, "s1");
	CHECK(stat(c.dest, &was) == 0 && mf_file_shrunk(c.dest, small, &was) && holds(c.dest, "s1"), "made smaller");
	CHECK(pick(&c, "Own", "the jp-box", &jp) && holds(c.before, REAL), "it is Before after the next one too");
	put(small, "s1");
	CHECK(!mf_file_shrunk(c.dest, small, &was) && holds(c.dest, "the jp-box"), "the first made smaller too late is not put over the second");
	CHECK(stat(c.dest, &was) == 0 && mf_file_put_back(c.roms, "SNES", "Own") && !mf_file_shrunk(c.dest, small, &was) &&
	      holds(c.dest, REAL), "nor over the one put back");

	lay(&c, "Own", "the first", NULL, NULL);
	CHECK(pick(&c, "Own", "us-box", &us), "a source's again");
	put(small, "s1");
	media_meanwhile = c.dest;
	CHECK(stat(c.dest, &was) == 0 && !mf_file_shrunk(c.dest, small, &was) && !media_meanwhile &&
	      holds(c.dest, "the player's own, meanwhile"), "nor over one that came while its record was written");
	put(small, "s1");
	snprintf(media, sizeof media, "%s/SNES/.media", c.roms);
	snprintf(twin, sizeof twin, "%s/.Own.png.zyperos-kept", media);
	put(twin, "the player's own, meanwhile");
	same_time(c.dest, twin);
	CHECK(stat(c.dest, &was) == 0 && mf_file_shrunk(c.dest, small, &was) && holds(c.dest, "s1"), "one with its data kept is made smaller");
	CHECK(kept_in(media, "the player's own, meanwhile") == 2, "and both names of that data are kept");

	/* A cover that goes for good, where two names may share one data after a
	 * rename cut off: neither is written over (src/leftover.h) */
	snprintf(other, sizeof other, "%s/.before", media);
	lay(&c, "Own", REAL, NULL, NULL);
	CHECK(pick(&c, "Own", "us-box", &us) && holds(c.before, REAL), "a source's, over the player's own");
	snprintf(twin, sizeof twin, "%s/.Own.png.zyperos-kept", media);
	put(twin, "us-box");
	same_time(c.dest, twin);
	CHECK(pick(&c, "Own", "the jp-box", &jp) && holds(c.before, REAL), "another over it");
	CHECK(kept_in(media, "us-box") == 2, "the one replaced shares its data with a kept one: both are kept");
	snprintf(twin, sizeof twin, "%s.pick", c.dest);
	put(twin, "the jp-box");
	same_time(c.dest, twin);
	CHECK(pick(&c, "Own", "us-box", &us) && holds(c.before, REAL), "and one more, with a pick left of the last");
	CHECK(kept_in(media, "the jp-box") == 2, "a pick left is the cover's own data: both are kept");
	put(c.before, "us-box");
	same_time(c.dest, c.before);
	artsrc_records("SNES", "Own", &(art_source){ .src = AS_SS, .size = 6 }, &(art_source){ .src = AS_SS, .size = 6 });
	CHECK(pick(&c, "Own", "the jp-box", &jp) && holds(c.before, "us-box"), "over a cover and a Before of one data");
	CHECK(kept_in(media, "us-box") + kept_in(other, "us-box") == 1, "the Before that goes is the cover's own data: it is kept");

	/* One put there by hand over a source's: the record is not its */
	lay(&c, "Own", "the first", NULL, NULL);
	CHECK(pick(&c, "Own", "us-box", &us) && pick(&c, "Own", "the jp-box", &jp) && mf_file_put_back(c.roms, "SNES", "Own") &&
	      holds(c.before, "the jp-box"), "a source's Before");
	put(c.dest, REAL);
	CHECK(pick(&c, "Own", "us-box", &us) && holds(c.before, REAL), "one put there by hand goes to Before, over the source's");
	CHECK(pick(&c, "Own", "a fan's cover", &fan) && holds(c.before, REAL), "and stays there");

	CHECK(stat(c.kept, &was) != 0, "and what a source has is not kept twice");
	fan.by[4] = '|';
	CHECK(pick(&c, "Own", "by an artist with a bar", &fan) && holds(c.before, REAL) && artsrc_get("SNES", "Own", &got) && !strcmp(got.by, "Midg rsormr"),
	      "an artist's name with a bar in it is no reason to refuse one");

	/* Records of a version before this one say no size: the source's, or the
	 * player's own put there by hand over it. None of the three is lost. */
	lay(&c, "Own", "us-box", REAL, NULL);
	artsrc_set("SNES", "Own", &us);
	CHECK(pick(&c, "Own", "the jp-box", &jp) && holds(c.before, REAL) && holds(c.kept, "us-box"),
	      "tried in the version before: Before still, the one on the shelf kept");
	CHECK(pick(&c, "Own", "a fan's cover", &fan) && holds(c.before, REAL) && stat(c.kept2, &was) != 0, "and the next as ever");
	lay(&c, "Own", "put by hand over the us-box", REAL, NULL);
	artsrc_set("SNES", "Own", &us);
	CHECK(pick(&c, "Own", "the jp-box", &jp) && holds(c.before, REAL) && holds(c.kept, "put by hand over the us-box"),
	      "one put there by hand in the version before: both kept");
	lay(&c, "Own", "us-box", "the jp-box", NULL);
	artsrc_records("SNES", "Own", &us, &jp);
	CHECK(pick(&c, "Own", "a fan's cover", &fan) && holds(c.before, "us-box") && holds(c.kept, "the jp-box"),
	      "two of the sources': the one it takes the place of is Before");

	/* Two of the player's own have one Before to share, and four have no place */
	lay(&c, "Own", "a second of the player's own", REAL, NULL);
	CHECK(pick(&c, "Own", "us-box", &us) && holds(c.before, "a second of the player's own") && holds(c.kept, REAL), "two of the player's own: both kept");
	put(c.dest, "a third of them");
	CHECK(pick(&c, "Own", "us-box", &us) && holds(c.before, "a third of them") && holds(c.kept2, "a second of the player's own") && holds(c.kept, REAL),
	      "and three");
	put(c.dest, "a fourth");
	CHECK(!pick(&c, "Own", "us-box", &us) && holds(c.dest, "a fourth") && holds(c.before, "a third of them") && holds(c.kept, REAL),
	      "with no name left nothing changes");
}

/* What a version before this one left when the power went as Put Back turned
 * the two round: the player's own cover may have no name but the one between */
static void left_between(void)
{
	art_source us = { .src = AS_SS, .kind = AK_BOX, .region = "us" }, jp = { .src = AS_LR, .kind = AK_BOX, .by = "Game (Japan)" }, got;
	covers c;
	struct stat st;

	printf("a cover left between the two:\n");
	/* The player's own was on the shelf, the source's Before is there now */
	lay(&c, "Left", "us-box", NULL, REAL);
	artsrc_records("SNES", "Left", &(art_source){ .src = AS_NONE }, &us);
	mf_file_settle(c.roms, "SNES", "Left");
	CHECK(holds(c.before, REAL) && holds(c.dest, "us-box") && stat(c.swap, &st) != 0, "it is Before as the page opens");
	CHECK(artsrc_get("SNES", "Left", &got) && artsrc_same(&got, &us) && !artsrc_get_before("SNES", "Left", &got), "the records with them");
	CHECK(pick(&c, "Left", "the jp-box", &jp) && holds(c.before, REAL), "and still after a pick");
	CHECK(mf_file_put_back(c.roms, "SNES", "Left") && holds(c.dest, REAL), "and Put Back gives it");

	/* The same, a pick or Put Back straight on */
	lay(&c, "Left", "us-box", NULL, REAL);
	artsrc_records("SNES", "Left", &(art_source){ .src = AS_NONE }, &us);
	CHECK(pick(&c, "Left", "the jp-box", &jp) && holds(c.before, REAL), "a pick first: it is Before");
	lay(&c, "Left", "us-box", NULL, REAL);
	CHECK(mf_file_put_back(c.roms, "SNES", "Left") && holds(c.dest, REAL) && holds(c.before, "us-box"), "Put Back first: it is the cover");

	/* None on the shelf yet */
	lay(&c, "Left", NULL, "us-box", REAL);
	artsrc_records("SNES", "Left", &(art_source){ .src = AS_NONE }, &us);
	mf_file_settle(c.roms, "SNES", "Left");
	CHECK(holds(c.dest, REAL) && holds(c.before, "us-box") && stat(c.swap, &st) != 0, "with no cover on the shelf it is that");
	CHECK(!artsrc_get("SNES", "Left", &got) && artsrc_get_before("SNES", "Left", &got) && artsrc_same(&got, &us), "and the records stay");

	/* Both places taken since: none of the three is lost, whatever is done */
	lay(&c, "Left", "us-box", "another of the player's own", REAL);
	artsrc_set("SNES", "Left", &us);
	mf_file_settle(c.roms, "SNES", "Left");
	CHECK(holds(c.dest, "us-box") && holds(c.before, "another of the player's own") && holds(c.swap, REAL), "both taken: all three stay");
	CHECK(pick(&c, "Left", "the jp-box", &jp) && holds(c.before, "another of the player's own") && holds(c.swap, REAL), "after a pick");
	CHECK(mf_file_put_back(c.roms, "SNES", "Left") && holds(c.dest, "another of the player's own") && holds(c.before, "the jp-box") &&
	      holds(c.swap, REAL) && stat(c.swap2, &st) != 0, "and after Put Back, which still works");
	/* A second one left there by the power: the newer goes first */
	lay(&c, "Left", "us-box", NULL, "an older one");
	put(c.swap2, REAL);
	mf_file_settle(c.roms, "SNES", "Left");
	CHECK(holds(c.before, REAL) && holds(c.swap, "an older one"), "of two left, the newer has its place back");
	CHECK(!mf_file_put_back(c.roms, "SNES", "None"), "a game with nothing Before has nothing to put back");
	put(c.swap2, "a third");
	CHECK(!mf_file_put_back(c.roms, "SNES", "Left") && holds(c.dest, "us-box") && holds(c.before, REAL) &&
	      holds(c.swap, "an older one") && holds(c.swap2, "a third"), "no name left to turn them round by: nothing changes");
}

/* ---- the power ----------------------------------------------------------- */

static const char *g_me;
static const art_source ONE = { .src = AS_SS, .kind = AK_BOX, .region = "us" }, TWO = { .src = AS_LR, .kind = AK_BOX, .by = "Game (Japan)" };

/* One change of the game Cut's cover, by a program that the power takes */
static int change(const char *what, int at)
{
	char roms[600], from[700], dest[1600];
	struct stat was;

	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(from, sizeof from, "%s/%s", root, !strcmp(what, "one") ? "one.png" : !strcmp(what, "two") ? "two.png" : "less.png");
	/* A source's tried and put back: the real cover is on the shelf */
	if (!strcmp(what, "tried")) return change("one", 0) || change("back", 0);
	if (!mf_media_path(roms, "SNES", "Cut", ".png", dest, sizeof dest)) return 1;
	media_cut = at;
	if (!strcmp(what, "back")) return !mf_file_put_back(roms, "SNES", "Cut");
	if (!strcmp(what, "less")) return stat(dest, &was) != 0 || !mf_file_shrunk(dest, from, &was);
	return !mf_file_use(roms, "SNES", "Cut", from, !strcmp(what, "one") ? &ONE : &TWO, dest, sizeof dest);
}

/* What was done before, what the power goes in, and what after: the real cover
 * is there each time, no source's, and Put Back's in the end */
static void power(const char *before_it, const char *what, bool again)
{
	char roms[600], dest[1600], before[1600], p[1600], cmd[1500];
	int st, at = 0;
	art_source as;

	snprintf(roms, sizeof roms, "%s/Roms", root);
	mf_media_path(roms, "SNES", "Cut", ".png", dest, sizeof dest);
	mf_before_path(roms, "SNES", "Cut", before, sizeof before);
	do {
		at++;
		unlink(before);
		mf_media_path(roms, "SNES", "Cut", ".png.swap", p, sizeof p);
		unlink(p);
		artsrc_forget("SNES", "Cut");
		put(dest, REAL);
		snprintf(p, sizeof p, "%s/one.png", root); put(p, "the first one");
		snprintf(p, sizeof p, "%s/two.png", root); put(p, "the second one, larger");
		snprintf(p, sizeof p, "%s/less.png", root); put(p, "less");
		if (*before_it && change(before_it, 0)) { CHECK(false, "%s before it", before_it); return; }
		snprintf(cmd, sizeof cmd, "'%s' --cut %d %s '%s'", g_me, at, what, root);
		st = system(cmd);
		st = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
		CHECK(st == 9 || st == 0, "%s, %d: %d", what, at, st);
		/* Between Put Back's renames it has neither name: the page, as it opens */
		if (st == 9 && !holds(dest, REAL) && !holds(before, REAL)) mf_file_settle(roms, "SNES", "Cut");
		CHECK(holds(dest, REAL) || holds(before, REAL), "%s after %s, the power gone at %d: the real cover is there", what, before_it, at);
		if (holds(dest, REAL)) {
			mf_file_settle(roms, "SNES", "Cut");
			CHECK(!artsrc_get("SNES", "Cut", &as), "%s, %d: and is said to be no source's", what, at);
		}
		/* Straight on, by another pick, or by Put Back first */
		if (again && holds(before, REAL)) CHECK(change("back", 0) == 0 && holds(dest, REAL), "%s, %d: Put Back is the real one", what, at);
		if (again && st == 9 && stat(before, &(struct stat){ 0 }) == 0) change("back", 0);
		change("two", 0);
		CHECK(holds(before, REAL), "%s after %s, %d%s: the next one leaves it Before", what, before_it, at, again ? ", put back and forth" : "");
		CHECK(change("back", 0) == 0 && holds(dest, REAL), "%s after %s, %d: and Put Back gives it", what, before_it, at);
	} while (st == 9);
	CHECK(at > 1, "%s: the power went in it", what);
}

static void power_cuts(void)
{
	printf("the power gone at each step:\n");
	for (int again = 0; again < 2; again++) {
		power("", "one", again);
		power("one", "two", again);
		power("one", "less", again);
		power("one", "back", again);
		power("tried", "back", again);
	}
}

/* A new game Cut: the real cover on its shelf and nothing else */
static void fresh(char *roms, char *dest, char *before)
{
	char p[1600];

	snprintf(roms, 600, "%s/Roms", root);
	mf_media_path(roms, "SNES", "Cut", ".png", dest, 1600);
	mf_before_path(roms, "SNES", "Cut", before, 1600);
	unlink(before);
	artsrc_forget("SNES", "Cut");
	put(dest, REAL);
	snprintf(p, sizeof p, "%s/one.png", root); put(p, "the first one");
	snprintf(p, sizeof p, "%s/two.png", root); put(p, "the second one, larger");
}

/* The card may have a change's records and not its files, moved after them:
 * Put Back's, with the source's still on the shelf */
static void records_first(void)
{
	char roms[600], dest[1600], before[1600];
	art_source now, was;

	fresh(roms, dest, before);
	CHECK(change("one", 0) == 0 && holds(before, REAL), "a source's in its place");
	artsrc_get("SNES", "Cut", &now);
	artsrc_get_before("SNES", "Cut", &was);
	artsrc_records("SNES", "Cut", &was, &now);
	CHECK(change("two", 0) == 0 && holds(before, REAL), "Put Back's records with no file moved: the real cover stays Before");
	CHECK(change("back", 0) == 0 && holds(dest, REAL), "and Put Back gives it");
}

/* A card that takes no more, from each step of each change on or for that step
 * alone: said, nothing lost, and all as it should be when it takes more */
static void full_card(void)
{
	static const char *const WHAT[] = { "a first pick", "a second", "Put Back", "a pick over one kept", "Put Back with none on the shelf" };
	const art_source us = { .src = AS_SS, .kind = AK_BOX, .region = "us" }, bad = { .src = AS_LR, .kind = AK_BOX, .by = "a|b" };
	art_source got;
	covers c;
	char from[700], dest[1600];

	printf("a card that takes no more:\n");
	snprintf(from, sizeof from, "%s/offer.img", root);
	for (int w = 0; w < 5; w++) {
		for (int once = 0; once < 2; once++) {
			for (int at = 1; ; at++) {
				bool ok;

				lay(&c, "Full", w == 3 ? "from the version before" : w == 4 ? NULL : REAL, w == 3 || w == 4 ? REAL : NULL, NULL);
				if (w == 1 || w == 2) CHECK(pick(&c, "Full", "tried first", &ONE), "%s: one tried before it", WHAT[w]);
				if (w == 3) artsrc_set("SNES", "Full", &ONE);
				put(from, "the new one");
				media_refused = 0;
				media_full_once = once;
				media_full = at;
				ok = w == 2 || w == 4 ? mf_file_put_back(c.roms, "SNES", "Full") : mf_file_use(c.roms, "SNES", "Full", from, &TWO, dest, sizeof dest);
				media_full = 0;
				CHECK(ok == !media_refused, "%s, full at %d%s: %s", WHAT[w], at, once ? " alone" : "", ok ? "it says it worked" : "it says it did not");
				mf_file_settle(c.roms, "SNES", "Full");
				CHECK(holds(c.dest, REAL) || holds(c.before, REAL), "%s, full at %d%s: the real cover is there", WHAT[w], at, once ? " alone" : "");
				CHECK(w != 3 || holds(c.dest, "from the version before") || holds(c.kept, "from the version before"), "%s, full at %d: the other too", WHAT[w], at);
				CHECK(pick(&c, "Full", "and one more", &us) && (holds(c.before, REAL) || holds(c.kept, REAL)), "%s, full at %d: then one is picked", WHAT[w], at);
				if (!media_refused) {
					CHECK(at > 2, "%s: it was full in it", WHAT[w]);
					break;
				}
			}
		}
	}

	/* Of two records, both or none */
	lay(&c, "Full", REAL, NULL, NULL);
	artsrc_records("SNES", "Full", &ONE, &TWO);
	CHECK(!artsrc_records("SNES", "Full", &us, &bad) && !artsrc_records("SNES", "Full", &TWO, &bad), "a record that cannot be written");
	CHECK(artsrc_get("SNES", "Full", &got) && artsrc_same(&got, &ONE) && artsrc_get_before("SNES", "Full", &got) && artsrc_same(&got, &TWO),
	      "leaves both as they were");
}

/* A refusal and a change not written out are each told apart from "nothing
 * changed" */
static void said_why(void)
{
	covers c;
	char got[700];

	printf("why a cover did not say done:\n");
	lay(&c, "Said", REAL, "from the version before", NULL);
	media_list_full = true;
	CHECK(!pick(&c, "Said", "the new one", &ONE) && mf_card_full() && !mf_in_place() && holds(c.dest, REAL),
	      "a full system card refuses a pick, and says it is full");
	snprintf(got, sizeof got, "%s/offer.img", root);
	put(got, "\x89PNG fetched");
	lay(&c, "Said", NULL, NULL, NULL);
	CHECK(mf_file_landed(got, c.dest) == -1 && mf_card_full(), "and so for a cover that was fetched");
	media_list_full = false;
	lay(&c, "Said", REAL, "from the version before", NULL);
	mf_notes_clear();
	CHECK(!mf_card_full(), "the next one starts clean");
	media_unsynced = true;
	CHECK(!mf_file_put_back(c.roms, "SNES", "Said") && mf_in_place() && holds(c.dest, "from the version before"),
	      "Put Back not written out: changed, and known to be");
	CHECK(!pick(&c, "Said", "the new one", &ONE) && mf_in_place() && holds(c.dest, "the new one"),
	      "a pick not written out: the same");
	media_unsynced = false;
	CHECK(pick(&c, "Said", "one more", &ONE) && !mf_in_place(), "written out again");
}

/* Another thread's transaction on the library, as a gamelist's import has */
static void beside_another(void)
{
	char roms[600], dest[1600], before[1600], v[8];
	art_source as;

	printf("while another has a transaction:\n");
	fresh(roms, dest, before);
	CHECK(db_begin(db_lib()), "a transaction open");
	db_set_str(db_lib(), "media-check", "1");
	CHECK(change("one", 0) == 0 && holds(dest, "the first one") && holds(before, REAL), "a pick works");
	db_set_str(db_lib(), "media-check", "2");
	CHECK(db_commit(db_lib()), "and the other's is still its own to end");
	CHECK(db_get_str(db_lib(), "media-check", v, sizeof v, "") && !strcmp(v, "2"), "with all it wrote");
	CHECK(artsrc_get("SNES", "Cut", &as) && artsrc_same(&as, &ONE), "and the pick's record");
	CHECK(db_begin(db_lib()), "one more open");
	CHECK(change("back", 0) == 0 && holds(dest, REAL), "Put Back works");
	CHECK(db_commit(db_lib()), "and it ends too");
}

/* What a run fetched, put in its place only where there is no cover */
static void fetched(void)
{
	char dest[700], got[720], part[760], aside[760], video[700], ram[700], name[64] = "";
	struct stat st;

	printf("a cover a run fetched:\n");
	snprintf(dest, sizeof dest, "%s/Fetched.png", root);
	snprintf(part, sizeof part, "%s.part", dest);
	snprintf(aside, sizeof aside, "%s/.Fetched.png.zyperos-kept", root);
	CHECK(mf_file_landing(dest, ".new", "/ram.png", got, sizeof got) && strcmp(got, dest) && !strncmp(got, dest, strlen(dest)),
	      "it is fetched to %s, beside its place", got);
	CHECK(!mf_file_there(dest), "no file is no cover");
	put(got, "\x89PNGnew");
	CHECK(mf_file_landed(got, dest) == 1 && holds(dest, "\x89PNGnew") && stat(got, &st) != 0, "and lands with none there");

	put(dest, "RIFF0000WEBP, as somebody put it there");
	put(got, "\x89PNGnew");
	CHECK(mf_file_there(dest), "a file this version cannot draw is one");
	CHECK(!mf_file_landed(got, dest) && holds(dest, "RIFF0000WEBP, as somebody put it there") && stat(got, &st) != 0,
	      "and stays, the one fetched gone");

	put(dest, "");
	CHECK(!mf_file_there(dest), "an empty file is none");
	put(got, "\x89PNGnew");
	CHECK(mf_file_landed(got, dest) == 1 && holds(dest, "\x89PNGnew"), "and gives its name up");
	CHECK(stat(aside, &st) != 0, "with nothing left of it");

	put(dest, "Fetched (USA).png\n");
	CHECK(mf_link_target(dest, name, sizeof name) && !strcmp(name, "Fetched (USA)"), "a link's text names \"%s\"", name);
	CHECK(!mf_file_there(dest), "and is no cover");
	put(got, "\x89PNGnew");
	CHECK(mf_file_landed(got, dest) == 1 && holds(dest, "\x89PNGnew") && stat(aside, &st) != 0, "and gives its name up too");
	put(dest, "Fetched (USA).png\n");
	put(aside, "Fetched (USA).png\n");
	same_time(dest, aside);
	put(got, "\x89PNGnew");
	CHECK(mf_file_landed(got, dest) == 1 && holds(dest, "\x89PNGnew") && kept_away("Fetched (USA).png\n") == 2,
	      "one that may share its data with a kept file stays kept beside it");
	put(dest, "../Fetched.png");
	CHECK(!mf_link_target(dest, name, sizeof name) && mf_file_there(dest), "a path is no name");
	unlink(dest);

	CHECK(mkdir(dest, 0700) == 0, "a folder in its place");
	put(got, "\x89PNGnew");
	CHECK(mf_file_landed(got, dest) == -1 && stat(got, &st) != 0 && stat(part, &st) != 0, "is said, with nothing left");
	CHECK(stat(dest, &st) == 0 && S_ISDIR(st.st_mode), "and the folder where it was");
	rmdir(dest);

	put(got, "<html>Sign in to this network</html>");
	CHECK(mf_file_landed(got, dest) == -1 && stat(got, &st) != 0 && stat(dest, &st) != 0, "a page is no cover, and nothing lands");
	put(dest, "");
	put(got, "<html>Sign in to this network</html>");
	CHECK(mf_file_landed(got, dest) == -1 && stat(dest, &st) == 0 && !st.st_size, "nor over an empty file");
	unlink(dest);

	/* What a cut-off run left under the names a fetch writes to */
	snprintf(part, sizeof part, "%s.part", got);
	put(part, "half");
	put(got, "\x89PNGwhole");
	CHECK(mf_file_landing(dest, ".new", "/ram.png", got, sizeof got) && stat(part, &st) != 0 && stat(got, &st) != 0,
	      "a part and a picture that are two files are gone before the next");
	put(part, "\x89PNGtwin");
	put(got, "\x89PNGtwin");
	same_time(part, got);
	CHECK(mf_file_landing(dest, ".new", "/ram.png", got, sizeof got) && stat(part, &st) != 0 && stat(got, &st) != 0,
	      "two that may be one data leave their names");
	CHECK(kept_away("\x89PNGtwin") == 2, "and both are kept, hidden");

	/* What is no file at those names: gone, and nothing written through it */
	snprintf(aside, sizeof aside, "%s/target", root);
	put(aside, "not a cover's");
	CHECK(!symlink(aside, part) && !mkfifo(got, 0600), "a link and a FIFO at those names");
	CHECK(mf_file_landing(dest, ".new", "/ram.png", got, sizeof got) && lstat(part, &st) != 0 && lstat(got, &st) != 0,
	      "both are gone before the next");
	CHECK(!symlink(aside, got) && !card2io_fopen_new(got) && !unlink(got), "a new file is not made through a link");
	CHECK(!mkfifo(got, 0600) && !card2io_fopen_new(got) && !unlink(got), "nor in a FIFO");
	snprintf(video, sizeof video, "%s/card2", root);
	card2io_mount(video);
	snprintf(video, sizeof video, "%s/card2/Far.png", root);
	snprintf(ram, sizeof ram, "%s/ram.png", root);
	snprintf(part, sizeof part, "%s.part", ram);
	CHECK(!symlink(aside, part) && !symlink(aside, ram), "links at the names in RAM");
	CHECK(mf_file_landing(video, ".new", ram, got, sizeof got) && !strcmp(got, ram) && lstat(part, &st) != 0 &&
	      lstat(ram, &st) != 0, "for a second card's cover they are gone before the next");
	card2io_mount(NULL);
	CHECK(holds(aside, "not a cover's"), "and what they name is as it was");
	unlink(aside);

	printf("a video a run fetched:\n");
	snprintf(video, sizeof video, "%s/Fetched.mp4", root);
	CHECK(mf_file_landing(video, ".snap", "/ram.mp4", got, sizeof got), "it has a place to come to");
	put(got, "0000ftypnew");
	CHECK(mf_video_landed(got, video) == 1 && holds(video, "0000ftypnew") && stat(got, &st) != 0, "and lands with none there");
	put(video, "the player's own, of any kind");
	put(got, "0000ftypnew");
	CHECK(!mf_video_landed(got, video) && holds(video, "the player's own, of any kind") && stat(got, &st) != 0,
	      "the player's own stays, the one fetched gone");
	unlink(video);
	put(got, "<html>Sign in to this network</html>");
	CHECK(mf_video_landed(got, video) == -1 && stat(got, &st) != 0 && stat(video, &st) != 0, "a page is no video");
}

static void be32(unsigned char *p, uint32_t v)
{
	p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
	p[2] = (unsigned char)(v >> 8);  p[3] = (unsigned char)v;
}

/* ftyp, then free, then moov holding a trak stand-in before its mvhd */
static void write_mp4(const char *path, int version, uint32_t scale, uint64_t dur)
{
	unsigned char b[256];
	int n = 0, moov, mvhd_len = version ? 8 + 4 + 16 + 4 + 8 : 8 + 4 + 8 + 4 + 4;
	FILE *f = fopen(path, "wb");

	memset(b, 0, sizeof b);
	be32(b + n, 16); memcpy(b + n + 4, "ftypisom", 8); n += 16;
	be32(b + n, 12); memcpy(b + n + 4, "free", 4); n += 12;
	moov = n;
	memcpy(b + n + 4, "moov", 4); n += 8;
	be32(b + n, 16); memcpy(b + n + 4, "trak", 4); n += 16;
	be32(b + n, (uint32_t)mvhd_len); memcpy(b + n + 4, "mvhd", 4);
	b[n + 8] = (unsigned char)version;
	if (version) {
		be32(b + n + 8 + 4 + 16, scale);
		be32(b + n + 8 + 4 + 16 + 4, (uint32_t)(dur >> 32));
		be32(b + n + 8 + 4 + 16 + 8, (uint32_t)dur);
	} else {
		be32(b + n + 8 + 4 + 8, scale);
		be32(b + n + 8 + 4 + 8 + 4, (uint32_t)dur);
	}
	n += mvhd_len;
	be32(b + moov, (uint32_t)(n - moov));
	if (f) { fwrite(b, 1, (size_t)n, f); fclose(f); }
}

static void lengths(void)
{
	char p[700];

	printf("an MP4's length:\n");
	snprintf(p, sizeof p, "%s/v0.mp4", root);
	write_mp4(p, 0, 600, 7300);
	CHECK(mf_mp4_seconds(p) == 12, "version 0: %d s, not 12", mf_mp4_seconds(p));
	snprintf(p, sizeof p, "%s/v1.mp4", root);
	write_mp4(p, 1, 1000, 30500);
	CHECK(mf_mp4_seconds(p) == 31, "version 1: %d s, not 31 (rounded)", mf_mp4_seconds(p));
	snprintf(p, sizeof p, "%s/not.mp4", root);
	put(p, "<html>a refusal's page</html>");
	CHECK(mf_mp4_seconds(p) == -1, "a page is no video");
	CHECK(mf_mp4_seconds("/nonexistent/x.mp4") == -1, "nor nothing");
}

/* ---- crafted files: a snap is whatever a server sent ----------------------- */

static unsigned char buf[64 * 1024];
static size_t blen;

static void b_box(uint32_t size, const char *type)
{
	be32(buf + blen, size);
	memcpy(buf + blen + 4, type, 4);
	blen += 8;
}

static void b_bytes(const void *p, size_t n)
{
	memcpy(buf + blen, p, n);
	blen += n;
}

static void b_zero(size_t n)
{
	memset(buf + blen, 0, n);
	blen += n;
}

static int crafted(const char *name)
{
	char p[700];
	FILE *f;

	snprintf(p, sizeof p, "%s/%s.mp4", root, name);
	if ((f = fopen(p, "wb"))) { fwrite(buf, 1, blen, f); fclose(f); }
	return mf_mp4_seconds(p);
}

static void crafted_files(void)
{
	static const unsigned char huge[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xf0 };
	static const unsigned char tiny[8] = { 0, 0, 0, 0, 0, 0, 0, 15 };
	int i, s;

	printf("crafted files, each no length and nothing read past the file:\n");

	/* A first box of size 0 runs to the file's end: no moov after it */
	blen = 0;
	b_box(0, "ftyp");
	b_zero(16);
	CHECK((s = crafted("size0")) == -1, "a box of size 0 at the top: %d", s);

	/* Size 1 and a 64-bit size far past the file */
	blen = 0;
	b_box(1, "moov");
	b_bytes(huge, 8);
	b_zero(32);
	CHECK((s = crafted("huge")) == -1, "a 64-bit size past LONG_MAX: %d", s);

	/* Size 1 and a 64-bit size shorter than its own header */
	blen = 0;
	b_box(1, "moov");
	b_bytes(tiny, 8);
	b_zero(32);
	CHECK((s = crafted("under")) == -1, "a 64-bit size under its header: %d", s);

	/* An mvhd whose 64-bit size is negative as a long: its length must not
	 * become a read of the whole address space */
	{
		static const unsigned char neg[8] = { 0x80, 0, 0, 0, 0, 0, 0, 0x30 };

		blen = 0;
		b_box(72, "moov");
		b_box(1, "mvhd");
		b_bytes(neg, 8);
		b_zero(48);
		CHECK((s = crafted("mvhd-negative")) == -1, "an mvhd of a negative size: %d", s);
	}

	/* A box that says it is longer than the file */
	blen = 0;
	b_box(16, "ftyp");
	b_zero(8);
	b_box(1000, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	CHECK((s = crafted("past")) == -1, "a moov past the file's end: %d", s);

	/* An mvhd past its moov */
	blen = 0;
	b_box(16, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	CHECK((s = crafted("past-parent")) == -1, "an mvhd past its moov: %d", s);

	/* An mvhd with no body, a few bytes of one, and version 1 cut short */
	blen = 0;
	b_box(16, "moov");
	b_box(8, "mvhd");
	CHECK((s = crafted("mvhd-empty")) == -1, "an empty mvhd: %d", s);
	blen = 0;
	b_box(20, "moov");
	b_box(12, "mvhd");
	b_zero(4);
	CHECK((s = crafted("mvhd-tiny")) == -1, "an mvhd of 4 bytes: %d", s);
	blen = 0;
	b_box(36, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	buf[16] = 1;                       /* version 1 wants 32 */
	CHECK((s = crafted("mvhd-v1-short")) == -1, "version 1 in 20 bytes: %d", s);

	/* A box shorter than a header */
	blen = 0;
	b_box(4, "free");
	b_zero(4);
	b_box(36, "moov");
	CHECK((s = crafted("short-box")) == -1, "a box of 4 bytes: %d", s);

	/* More boxes than any file has, before the moov: the walk stops */
	blen = 0;
	for (i = 0; i < 5000; i++) b_box(8, "free");
	b_box(36, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	be32(buf + blen - 8, 600);
	be32(buf + blen - 4, 6000);
	CHECK((s = crafted("many")) == -1, "5000 boxes before the moov: %d", s);

	/* A scale of 0, and a 64-bit duration that is no int of seconds */
	blen = 0;
	b_box(36, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	CHECK((s = crafted("scale0")) == -1, "a timescale of 0: %d", s);
	blen = 0;
	b_box(48, "moov");
	b_box(40, "mvhd");
	b_zero(32);
	buf[16] = 1;
	be32(buf + 16 + 20, 1);
	be32(buf + 16 + 24, 0xffffffffu);
	be32(buf + 16 + 28, 0xffffffffu);
	CHECK((s = crafted("forever")) == -1, "a duration past an int: %d", s);
}

/* No network, whatever an interface says: the page's offline state */
static void unreachable(void)
{
	mf_state st;
	int i;

	printf("no network to ask:\n");
	memset(&st, 0, sizeof st);
	st.offline = true;
	CHECK(mf_unreachable(&st), "begun offline");

	memset(&st, 0, sizeof st);
	for (i = 0; i < AS_SOURCES; i++) st.q[i] = MFQ_WAIT;
	CHECK(!mf_unreachable(&st), "not while the sources wait to be asked");

	/* A Pixel 2 with no adapter: the cable's network is up, and every
	 * request ends with curl unable to resolve the host */
	st.q[AS_LR] = MFQ_NO_ANSWER;
	st.q[AS_SS] = MFQ_ASKING;
	st.q[AS_SG] = MFQ_WAIT;
	CHECK(!mf_unreachable(&st), "not while one is still asked");
	st.q[AS_SS] = MFQ_NO_ANSWER;
	st.q[AS_SG] = MFQ_OFF;
	CHECK(mf_unreachable(&st), "every source asked gave no answer, the one with no key not asked");
	st.q[AS_SG] = MFQ_NO_ANSWER;
	CHECK(mf_unreachable(&st), "all three gave no answer");

	/* A port, which libretro and ScreenScraper have nothing for whatever
	 * the network: SteamGridDB alone was asked, and with no key nobody was */
	st.q[AS_LR] = st.q[AS_SS] = MFQ_NOT_HERE;
	CHECK(mf_unreachable(&st), "a port: the one source that has its system gave no answer");
	st.q[AS_SG] = MFQ_OFF;
	CHECK(!mf_unreachable(&st), "a port with no SteamGridDB key: nobody was asked, so not offline");
	st.q[AS_LR] = st.q[AS_SG] = MFQ_NO_ANSWER;

	/* An answer of any kind is a network */
	st.q[AS_SS] = MFQ_UNKNOWN;
	CHECK(!mf_unreachable(&st), "ScreenScraper answered: a network, and nothing found");
	st.q[AS_SS] = MFQ_NONE;
	CHECK(!mf_unreachable(&st), "an answer with no match is a network");
	st.q[AS_SS] = MFQ_NO_ANSWER;
	st.n = 1;
	CHECK(!mf_unreachable(&st), "a picture came: a network");
	st.n = 0;
	st.video_offer = true;
	CHECK(!mf_unreachable(&st), "a video on offer: a network");
	st.video_offer = false;
	for (i = 0; i < AS_SOURCES; i++) st.q[i] = MFQ_OFF;
	CHECK(!mf_unreachable(&st), "nothing asked at all (no collection, account or key) is not offline");
}

int main(int argc, char **argv)
{
	char dev[700], lib[700];

	g_me = argv[0];
	if (argc == 5 && !strcmp(argv[1], "--cut")) snprintf(root, sizeof root, "%s", argv[4]);
	else if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
	snprintf(dev, sizeof dev, "%s/device.db", root);
	snprintf(lib, sizeof lib, "%s/library.db", root);
	if (!db_init(dev, lib, NULL)) { printf("FAIL: no database\n"); return 1; }
	if (argc == 5) return change(argv[3], atoi(argv[2]));
	records();
	use_and_put_back();
	players_own();
	left_between();
	power_cuts();
	records_first();
	full_card();
	said_why();
	beside_another();
	fetched();
	lengths();
	crafted_files();
	unreachable();
	db_shutdown();
	{
		char cmd[800];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd) != 0) printf("  (could not remove %s)\n", root);
	}
	if (failures) { printf("media: %d FAILED\n", failures); return 1; }
	printf("ok: cover records, Use as Cover and Put Back, and a video's length\n");
	return 0;
}
