/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's parts that need no handheld (src/syncpair.h, src/syncrule.h,
 * src/synclists.h, src/syncgroups.h, src/syncfolders.h, src/syncconfl.h),
 * on this computer, on scratch databases and folders:
 *
 *   - the pairing code: the same six digits on both handhelds whichever
 *     asked (vectors made apart, with Python's hashlib), other digits for
 *     a third device, IDs with or without their dashes and in either case,
 *     and nothing for what is no ID or for one device twice;
 *   - when the engine runs: never in a game, never without a network, a
 *     phone's tethering a network, off the charger under 20% it waits, on
 *     the charger it runs, while Getting hot shows it waits, off is off;
 *   - what is said: the ring's percent while files move, a device lost
 *     mid-file a sync cut short (the arrows in warning, Not finished) until
 *     it finishes, the time it finished, nothing in a game, the row's words;
 *   - Favorites and Play Time between two handhelds' own databases: a
 *     favorite made on one is on the other, a removal travels as a removal,
 *     the newer word wins, a session played on one is added on the other
 *     and listed only by the one that played it, a second pass writes
 *     nothing, a file that is not one of ours says nothing;
 *   - the settings: a group on here takes the other's newer value, a group
 *     off takes nothing, a value as it ships never takes back a choice, a
 *     setting gone back to its default goes on the other too, what is one
 *     handheld's hardware (volume, the sticks, the panel) is in no group
 *     and never in a file, the accounts only with their group on;
 *   - Wi-Fi networks read from wpa_supplicant's file, and only the ones a
 *     handheld lacks offered to it;
 *   - the folders: one a system with saves, the PSP's one folder, each
 *     core's, the states' without the library or the undo slot, the groups
 *     off giving none, Staggered versioning for 30 days in every one;
 *   - two saves of one game: newer first, the copy's maker read from its
 *     name, the pick kept under the save's name and the other in the older
 *     copies (never deleted), and an older copy put back;
 *   - who the folders are shared with: only the devices the player
 *     confirmed and the handhelds a confirmed computer introduced, never a
 *     handheld still being paired or a computer not accepted;
 *   - the datagrams: a device ID that is none, a word that is not taken (a
 *     "yes" is never taken: a pairing is done when Syncthing says so), and
 *     a "no" from any address but the pairing's, all said nothing; a name
 *     with control characters shown without them;
 *   - a REST request's path: a game's or a device's name with & # ? % a
 *     space or a control byte encoded, and a path with a space, a control
 *     byte or a # refused.
 *
 *   build-native/sync-check */
#include "../src/syncconfl.h"
#include "../src/syncfolders.h"
#include "../src/syncgroups.h"
#include "../src/synclists.h"
#include "../src/syncpair.h"
#include "../src/syncpeers.h"
#include "../src/stapi.h"
#include "../src/syncrule.h"
#include "../src/i18n.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static int failures, checks;

#define CHECK(c, ...) do { \
	checks++; \
	if (!(c)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} \
} while (0)

static char scratch[256];

static const char *at(const char *rel, char *buf, size_t n)
{
	snprintf(buf, n, "%s/%s", scratch, rel);
	return buf;
}

static void write_file(const char *path, const char *text, time_t mtime)
{
	FILE *f = fopen(path, "w");
	struct timeval tv[2];

	if (!f) { perror(path); exit(2); }
	fputs(text, f);
	fclose(f);
	if (mtime) {
		tv[0].tv_sec = tv[1].tv_sec = mtime;
		tv[0].tv_usec = tv[1].tv_usec = 0;
		utimes(path, tv);
	}
}

static bool file_has(const char *path, const char *needle)
{
	FILE *f = fopen(path, "r");
	char line[4096];
	bool found = false;

	if (!f) return false;
	while (!found && fgets(line, sizeof line, f)) found = strstr(line, needle) != NULL;
	fclose(f);
	return found;
}

static bool exists(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0;
}

/* ---- the pairing code ------------------------------------------------- */

static void check_pair(void)
{
	const char *a = "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD";
	const char *b = "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2";
	const char *c = "I6KAH76-66SLLLB-5PFXSOA-UFJCDZC-YAOMLEK-CP2GB32-BV5RQST-3PSROAU";
	char x[SYNCPAIR_CODE_MAX], y[SYNCPAIR_CODE_MAX], s[SYNCPAIR_SHORT_MAX], low[80];
	size_t i;

	CHECK(syncpair_code(a, b, x, sizeof x) && !strcmp(x, "549 836"), "a+b is 549 836 (hashlib), got %s", x);
	CHECK(syncpair_code(b, a, y, sizeof y) && !strcmp(x, y), "the same whichever asked: %s, %s", x, y);
	CHECK(syncpair_code(a, c, y, sizeof y) && !strcmp(y, "422 325"), "a+c is 422 325 (hashlib), got %s", y);
	snprintf(low, sizeof low, "%s", b);
	for (i = 0; low[i]; i++) low[i] = (char)(low[i] >= 'A' && low[i] <= 'Z' ? low[i] + 32 : low[i]);
	{
		char nodash[80];
		size_t k = 0;

		for (i = 0; low[i]; i++) if (low[i] != '-') nodash[k++] = low[i];
		nodash[k] = '\0';
		CHECK(syncpair_code(a, nodash, y, sizeof y) && !strcmp(x, y), "dashes and case do not matter: %s", y);
	}
	CHECK(!syncpair_code(a, a, y, sizeof y), "one device twice gives no code");
	CHECK(!syncpair_code(a, "MFZWI3D-BONSGYC", y, sizeof y), "a short ID gives no code");
	CHECK(!syncpair_code(a, "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWA1", y, sizeof y),
	      "a 1 is no base32 letter");
	CHECK(syncpair_short(c, s, sizeof s) && !strcmp(s, "I6KAH76"), "the short ID is the first seven, got %s", s);
	CHECK(syncpair_same(b, low) && !syncpair_same(a, b), "the same device in either case");
}

/* ---- when it runs, and what it says ------------------------------------ */

static void check_rule(void)
{
	sync_facts f = { .on = true, .engine = true, .radio = true, .network = true, .battery = 80 };
	syncstat st;
	char v[96];
	int pct;

	CHECK(syncrule_run(&f) == SR_RUN && syncrule_runs(SR_RUN), "on the home with a network it runs");
	f.in_game = true;
	CHECK(syncrule_run(&f) == SR_GAME && !syncrule_runs(SR_GAME), "never in a game");
	f.in_game = false;
	f.network = false;
	CHECK(syncrule_run(&f) == SR_NO_NETWORK, "a radio and no network: waits");
	f.radio = false;
	CHECK(syncrule_run(&f) == SR_NEEDS_WIFI, "no radio, no network: needs Wi-Fi");
	f.network = true;
	CHECK(syncrule_run(&f) == SR_RUN, "no radio but a phone's tethering: runs");
	f.battery = 19;
	CHECK(syncrule_run(&f) == SR_WAIT_BATTERY, "off the charger under 20%%: waits");
	f.charging = true;
	CHECK(syncrule_run(&f) == SR_RUN, "on the charger under 20%%: runs");
	f.battery = 20;
	f.charging = false;
	CHECK(syncrule_run(&f) == SR_RUN, "20%% is not under the line");
	f.hot = true;
	CHECK(syncrule_run(&f) == SR_WAIT_HEAT, "Getting hot: waits");
	f.on = false;
	CHECK(syncrule_run(&f) == SR_OFF, "off is off");
	f.engine = false;
	CHECK(syncrule_run(&f) == SR_NO_ENGINE, "no Syncthing on the image: no row");

	i18n_set(LANG_EN);
	syncstat_init(&st, 0);
	syncstat_value(&st, SR_RUN, 1000, v, sizeof v);
	CHECK(!strcmp(v, "Not synced yet"), "nothing synced yet, got %s", v);
	CHECK(syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_NONE, "no mark at rest");
	syncstat_peer_set(&st, "BRICK", true, 1000);
	syncstat_remote(&st, "zyperos-states", "BRICK", 18602689, 18602689 + 115254, 1001);
	CHECK(syncstat_moving(&st) && syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_RING && pct == 0,
	      "a PSP state starting: the ring at 0, got %d", pct);
	syncstat_remote(&st, "zyperos-states", "BRICK", 9301344, 18602689 + 115254, 1003);
	syncstat_value(&st, SR_RUN, 1003, v, sizeof v);
	CHECK(syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_RING && pct == 50 && !strcmp(v, "Syncing 50%"),
	      "half way: %d, %s", pct, v);
	CHECK(syncstat_mark(&st, SR_GAME, &pct) == SYNCMARK_NONE, "nothing in a game's top bar");
	/* The Wi-Fi lost mid-file: the device gone */
	syncstat_peer_set(&st, "BRICK", false, 1004);
	syncstat_value(&st, SR_RUN, 1005, v, sizeof v);
	CHECK(!syncstat_moving(&st) && syncstat_mark(&st, SR_RUN, NULL) == SYNCMARK_WARN &&
	      !strcmp(v, "Not finished"), "cut short: warning and Not finished, got %s", v);
	syncstat_value(&st, SR_NO_NETWORK, 1005, v, sizeof v);
	CHECK(syncstat_mark(&st, SR_NO_NETWORK, NULL) == SYNCMARK_WARN && !strcmp(v, "Needs Wi-Fi"),
	      "with no network the arrows stay in warning, the row needs Wi-Fi: %s", v);
	/* Back: it goes on, then finishes */
	syncstat_peer_set(&st, "BRICK", true, 1100);
	CHECK(syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_RING, "going on: the ring again");
	syncstat_remote(&st, "zyperos-states", "BRICK", 0, 18602689 + 115254, 1110);
	syncstat_value(&st, SR_RUN, 1110 + 125, v, sizeof v);
	CHECK(!st.cut && st.last_done == 1110 && syncstat_mark(&st, SR_RUN, NULL) == SYNCMARK_NONE &&
	      !strcmp(v, "Synced 2 min ago"), "finished: no mark, %s", v);
	/* Stopped for a game while something moved: cut */
	syncstat_local(&st, "zyperos-saves-psp", 131072, 131072, 1200);
	syncstat_state(&st, "zyperos-saves-psp", true, 1200);
	CHECK(syncstat_moving(&st), "pulling a save");
	syncstat_halt(&st, 1201);
	CHECK(st.cut && !syncstat_moving(&st), "a game's start mid-file: cut");
	syncstat_value(&st, SR_WAIT_BATTERY, 1201, v, sizeof v);
	CHECK(!strcmp(v, "Battery low"), "the battery's wait, got %s", v);
	syncstat_value(&st, SR_OFF, 1201, v, sizeof v);
	CHECK(!strcmp(v, "Off"), "off, got %s", v);
}

/* ---- Favorites and Play Time ------------------------------------------- */

typedef struct { int n; } counter;

static bool count_row(const char *k, const char *v, void *ctx)
{
	(void)k; (void)v;
	((counter *)ctx)->n++;
	return true;
}

static int count(db *d, const char *prefix)
{
	counter c = { 0 };

	db_each_prefix(d, prefix, count_row, &c);
	return c.n;
}

static void check_lists(void)
{
	char pa[1100], pb[1100], dir[512], fa[1100], fb[1100];
	db *a, *b;
	synclists_result r;

	at("lists", dir, sizeof dir);
	mkdir(dir, 0755);
	a = db_open(at("a-library.db", pa, sizeof pa), DB_LIBRARY);
	b = db_open(at("b-library.db", pb, sizeof pb), DB_LIBRARY);
	CHECK(a && b, "two libraries opened");
	if (!a || !b) return;
	snprintf(fa, sizeof fa, "%s/AAAAAAA.txt", dir);
	snprintf(fb, sizeof fb, "%s/BBBBBBB.txt", dir);

	db_set_str(a, "fav.GBA\tMoss Knight.gba", "1");
	db_set_str(a, "sess.1797000000.5000.GBA\tMoss Knight.gba", "3900\tquit");
	db_set_str(a, "sess.1797009999.7000.GBA\tMoss Knight.gba", "40\topen");
	CHECK(synclists_merge(a, dir, "AAAAAAA", "Pixel 2 7F2A", 1797010000, &r) && r.wrote,
	      "the Pixel 2 writes its file");
	CHECK(file_has(fa, "fav\tGBA\tMoss Knight.gba\t1\t1797010000") &&
	      file_has(fa, "sess\t1797000000.5000.GBA\tMoss Knight.gba\t3900\tquit") &&
	      !file_has(fa, "1797009999"), "its favorite and its closed session, not the open one");
	CHECK(synclists_merge(b, dir, "BBBBBBB", "Brick 0C11", 1797010100, &r) && r.favs_on == 1 &&
	      r.sessions == 1, "the Brick takes the favorite and the session: %d, %d", r.favs_on, r.sessions);
	CHECK(db_has(b, "fav.GBA\tMoss Knight.gba") && db_has(b, "sess.1797000000.5000.GBA\tMoss Knight.gba"),
	      "the Brick's database has both");
	CHECK(!file_has(fb, "sess\t"), "the Brick does not list the Pixel 2's session as its own");
	CHECK(synclists_merge(b, dir, "BBBBBBB", "Brick 0C11", 1797010200, &r) && !r.wrote && !r.favs_on &&
	      !r.sessions, "a second pass changes nothing and writes nothing");
	/* Off on the Brick, later: it goes off on the Pixel 2 */
	db_del(b, "fav.GBA\tMoss Knight.gba");
	db_set_str(b, "sess.1797020000.100.NES\tOrbit.nes", "600\tquit");
	CHECK(synclists_merge(b, dir, "BBBBBBB", "Brick 0C11", 1797020100, &r) && r.wrote &&
	      file_has(fb, "fav\tGBA\tMoss Knight.gba\t0\t1797020100") && file_has(fb, "sess\t1797020000.100.NES\tOrbit.nes"),
	      "the removal is a 0 with its time; the Brick's session its own");
	CHECK(synclists_merge(a, dir, "AAAAAAA", "Pixel 2 7F2A", 1797020200, &r) && r.favs_off == 1 &&
	      r.sessions == 1 && !db_has(a, "fav.GBA\tMoss Knight.gba"), "off on the Pixel 2 too, its session added");
	CHECK(count(a, "sess.") == 3 && count(b, "sess.") == 2, "sessions: %d and %d", count(a, "sess."), count(b, "sess."));
	/* An older word does not win: the Pixel 2's favorite made before the
	 * Brick's removal is still off */
	CHECK(file_has(fa, "fav\tGBA\tMoss Knight.gba\t0\t1797020100"), "the Pixel 2 keeps the Brick's word and its time");
	/* Not ours: says nothing */
	write_file(at("lists/CCCCCCC.txt", pa, sizeof pa), "fav\tGBA\tSky.gba\t1\t9999999999\n", 0);
	CHECK(synclists_merge(a, dir, "AAAAAAA", "Pixel 2 7F2A", 1797020300, &r) && !r.favs_on,
	      "a file with no zyperos-lists line is read as nothing");
	db_close(a);
	db_close(b);
}

/* ---- the settings ------------------------------------------------------ */

static void check_groups(void)
{
	char p1[1100], p2[512], p3[512], p4[512], dir[512], v[256];
	db *da, *la, *dbb, *lb;
	syncgroups_result r;
	unsigned all = 0;
	int g;
	sync_net nets[4], add[SYNCGROUPS_NETS];
	int nadd;

	for (g = 0; g < SG_COUNT; g++)
		if (syncgroups_default((sync_group)g)) all |= 1u << g;
	CHECK(all == ((1u << SG_COUNT) - 1) - (1u << SG_PRIVATE), "every group on as it ships but the private one");
	CHECK(syncgroups_of(false, "look.accent") == SG_LOOK && syncgroups_of(false, "uisounds") == SG_SOUND &&
	      syncgroups_of(false, "language") == SG_LANG && syncgroups_of(true, "timezone") == SG_LANG &&
	      syncgroups_of(true, "coreopt.GB.mgba_gb_model") == SG_GAMEOPTS &&
	      syncgroups_of(false, "ra.token") == SG_PRIVATE, "each setting's group");
	CHECK(syncgroups_of(false, "volume") == SG_COUNT && syncgroups_of(false, "brightness") == SG_COUNT &&
	      syncgroups_of(false, "stick.x.neg") == SG_COUNT && syncgroups_of(false, "screen_gamma") == SG_COUNT &&
	      syncgroups_of(false, "shader") == SG_COUNT && syncgroups_of(false, "chargelimit") == SG_COUNT &&
	      syncgroups_of(true, "hotkeys") == SG_COUNT && syncgroups_of(false, "menukeys") == SG_COUNT &&
	      syncgroups_of(false, "usb_accessories") == SG_COUNT && syncgroups_of(false, "night.mode") == SG_COUNT &&
	      syncgroups_of(false, "sync.saves") == SG_COUNT && syncgroups_of(true, "look.accent") == SG_COUNT,
	      "what is one handheld's own is in no group");

	at("settings", dir, sizeof dir);
	mkdir(dir, 0755);
	da = db_open(at("a-dev.db", p1, sizeof p1), DB_DEVICE);
	la = db_open(at("a-lib.db", p2, sizeof p2), DB_LIBRARY);
	dbb = db_open(at("b-dev.db", p3, sizeof p3), DB_DEVICE);
	lb = db_open(at("b-lib.db", p4, sizeof p4), DB_LIBRARY);
	if (!da || !la || !dbb || !lb) { CHECK(0, "the databases opened"); return; }
	CHECK(syncgroups_mask(da) == all, "the switches as they ship");

	db_set_str(da, "look.accent", "pink");
	db_set_str(da, "volume", "3");
	db_set_str(da, "ra.user", "player");
	db_set_str(da, "ra.token", "secret");
	db_set_str(la, "coreopt.GB.mgba_gb_model", "Game Boy Color");
	db_set_str(la, "cheats.NDS.Moss Knight.nds", "0,2");
	CHECK(syncgroups_merge(da, la, all, dir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 1000, NULL, 0, NULL, NULL, &r) && r.wrote,
	      "the Pixel 2's settings file");
	snprintf(p1, sizeof p1, "%s/AAAAAAA.txt", dir);
	CHECK(file_has(p1, "set\tlook\tD\tlook.accent\t1000\t1\tpink") &&
	      file_has(p1, "set\tgameopts\tL\tcoreopt.GB.mgba_gb_model\t1000\t1\tGame Boy Color"),
	      "a choice made here, with its time");
	CHECK(!file_has(p1, "volume") && !file_has(p1, "ra.token"), "the volume never; the token not with its group off");
	CHECK(file_has(p1, "set\tlanguage\tD\tlanguage\t0\t1\ten"), "a value as it ships is older than any choice");
	/* The Brick joins later: its own shipped values never take the Pixel 2's choice back */
	CHECK(file_has(p1, "model\tpixel2"), "the file names its handheld's model");
	/* The Brick is another model: the look and the cheats that are on, never
	 * the cores' options (each model's profile tunes its own) */
	CHECK(syncgroups_merge(dbb, lb, all, dir, "BBBBBBB", "Brick 0C11", "brick", 2000, NULL, 0, NULL, NULL, &r) &&
	      r.changed[SG_LOOK] >= 1 && r.changed[SG_GAMEOPTS] == 1 && !db_has(lb, "coreopt.GB.mgba_gb_model") &&
	      db_has(lb, "cheats.NDS.Moss Knight.nds"),
	      "the Brick takes the look and the cheats, not a core option of another model");
	/* Another Pixel 2 takes the option; a file that names no model gives none */
	{
		db *dc = db_open(at("c-dev.db", p3, sizeof p3), DB_DEVICE), *lc = db_open(at("c-lib.db", p4, sizeof p4), DB_LIBRARY);
		char old_file[600];
		FILE *o;

		snprintf(old_file, sizeof old_file, "%s/DDDDDDD.txt", dir);
		if ((o = fopen(old_file, "w"))) {
			fputs("zyperos-settings\t1\nname\tOld Pixel\n"
			      "set\tgameopts\tL\tcoreopt.GBA.mgba_solar_sensor\t1500\t1\t5\n", o);
			fclose(o);
		}
		CHECK(dc && lc && syncgroups_merge(dc, lc, all, dir, "CCCCCCC", "Pixel 2 3B90", "pixel2", 2050, NULL, 0, NULL,
		                                   NULL, &r), "another Pixel 2 merges");
		db_get_str(lc, "coreopt.GB.mgba_gb_model", v, sizeof v, "");
		CHECK(!strcmp(v, "Game Boy Color"), "the same model takes the core option, got %s", v);
		CHECK(lc && !db_has(lc, "coreopt.GBA.mgba_solar_sensor"), "a file with no model line gives no core option");
		unlink(old_file);
		if (dc) db_close(dc);
		if (lc) db_close(lc);
		snprintf(old_file, sizeof old_file, "%s/CCCCCCC.txt", dir);
		unlink(old_file);
	}
	db_get_str(dbb, "look.accent", v, sizeof v, "");
	CHECK(!strcmp(v, "pink"), "the Brick is pink, got %s", v);
	db_get_str(dbb, "volume", v, sizeof v, "");
	CHECK(!db_has(dbb, "ra.token") && strcmp(v, "3"), "no token, and the Brick's own volume: %s", v);
	CHECK(syncgroups_merge(da, la, all, dir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 2100, NULL, 0, NULL, NULL, &r) &&
	      !r.changed[SG_LOOK], "the Pixel 2 keeps its pink");
	db_get_str(da, "look.accent", v, sizeof v, "");
	CHECK(!strcmp(v, "pink"), "the Pixel 2 is still pink, got %s", v);
	/* Theme and Look off on the Brick: a new accent stays on the Pixel 2 */
	db_set_str(da, "look.accent", "sky");
	syncgroups_merge(da, la, all, dir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 3000, NULL, 0, NULL, NULL, &r);
	syncgroups_merge(dbb, lb, all & ~(1u << SG_LOOK), dir, "BBBBBBB", "Brick 0C11", "brick", 3100, NULL, 0, NULL, NULL, &r);
	db_get_str(dbb, "look.accent", v, sizeof v, "");
	CHECK(!strcmp(v, "pink") && !r.changed[SG_LOOK], "a group off here takes nothing: %s", v);
	/* Back to its default on the Pixel 2: gone on the Brick too */
	db_del(la, "coreopt.GB.mgba_gb_model");
	syncgroups_merge(da, la, all, dir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 4000, NULL, 0, NULL, NULL, &r);
	CHECK(file_has(p1, "set\tgameopts\tL\tcoreopt.GB.mgba_gb_model\t4000\t0\t"), "the option back to default, a 0");
	syncgroups_merge(dbb, lb, all, dir, "BBBBBBB", "Brick 0C11", "brick", 4100, NULL, 0, NULL, NULL, &r);
	CHECK(!db_has(lb, "coreopt.GB.mgba_gb_model") && r.changed[SG_GAMEOPTS] == 0,
	      "the Brick, another model, never had it");

	/* Accounts and networks, their own folder, with their group on on both */
	{
		char pdir[512], text[1024];

		at("private", pdir, sizeof pdir);
		mkdir(pdir, 0755);
		snprintf(text, sizeof text,
		         "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n\nnetwork={\n\tssid=\"Casa 5G\"\n"
		         "\tpsk=\"hunter22\"\n\tkey_mgmt=WPA-PSK\n}\nnetwork={\n\tssid=\"Cafe\"\n\tkey_mgmt=NONE\n}\n");
		CHECK(syncgroups_wpa_parse(text, nets, 4) == 2 && !strcmp(nets[0].ssid, "Casa 5G") &&
		      !strcmp(nets[0].psk, "\"hunter22\"") && !strcmp(nets[1].key_mgmt, "NONE") && !nets[1].psk[0],
		      "two networks read from wpa_supplicant's file");
		syncgroups_merge(da, la, 1u << SG_PRIVATE, pdir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 5000, nets, 2, NULL, NULL, &r);
		syncgroups_merge(dbb, lb, 1u << SG_PRIVATE, pdir, "BBBBBBB", "Brick 0C11", "brick", 5100, nets + 1, 1, add, &nadd, &r);
		db_get_str(dbb, "ra.token", v, sizeof v, "");
		CHECK(!strcmp(v, "secret") && nadd == 1 && !strcmp(add[0].ssid, "Casa 5G") &&
		      !strcmp(add[0].psk, "\"hunter22\""), "the token, and only the network the Brick lacks: %d", nadd);
	}
	db_close(da);
	db_close(la);
	db_close(dbb);
	db_close(lb);
}

/* ---- the folders ------------------------------------------------------- */

static void check_folders(void)
{
	syncfolders_card c = { "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared" };
	const char *systems[] = { "Game Boy Advance", "PSP", "Nintendo 64" };
	const char *cores[] = { "fbneo" };
	sync_folder f[SYNCFOLDERS_MAX];
	char json[4096], slug[64];
	unsigned all = (1u << SG_COUNT) - 1;
	int n, i;
	bool states = false, psp = false;

	CHECK(syncfolders_slug("Game Boy Advance", slug, sizeof slug) && !strcmp(slug, "game-boy-advance"),
	      "a system's slug, got %s", slug);
	CHECK(syncfolders_slug("Game & Watch", slug, sizeof slug) && !strcmp(slug, "game-watch"), "got %s", slug);
	n = syncfolders_plan(&c, all, systems, 3, cores, 1, f);
	CHECK(n == 9, "3 systems, a core, states, lists, settings, cheats, private: %d", n);
	for (i = 0; i < n; i++) {
		if (!strcmp(f[i].id, "zyperos-states"))
			states = !strcmp(f[i].path, "/mnt/SDCARD/.userdata/shared/.zyperos") && !strcmp(f[i].label, "ZyperOS States");
		if (!strcmp(f[i].id, "zyperos-saves-psp"))
			psp = !strcmp(f[i].path, "/mnt/SDCARD/Saves/PSP") && !strcmp(f[i].label, "PSP");
		CHECK(syncfolders_group_of(f[i].id) != SG_COUNT, "%s is one of Sync's", f[i].id);
	}
	CHECK(states && psp, "the states' folder and the PSP's (its SAVEDATA in it)");
	CHECK(!strcmp(f[0].id, "zyperos-saves-game-boy-advance") && !strcmp(f[0].path, "/mnt/SDCARD/Saves/Game Boy Advance"),
	      "a system's saves: %s %s", f[0].id, f[0].path);
	n = syncfolders_plan(&c, (1u << SG_STATES) | (1u << SG_LOOK), systems, 3, cores, 1, f);
	CHECK(n == 2 && !strcmp(f[0].id, "zyperos-states") && !strcmp(f[1].id, "zyperos-settings"),
	      "Saves off: no save folder, and the settings' with one settings group on: %d", n);
	{
		const char *peers[] = { "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2" };

		CHECK(syncfolders_json(&f[0], "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD", peers, 1,
		                       json, sizeof json), "its JSON");
		CHECK(strstr(json, "\"type\":\"staggered\"") && strstr(json, "\"maxAge\":\"2592000\"") &&
		      strstr(json, "\"ignorePerms\":true") && strstr(json, "\"modTimeWindowS\":2") &&
		      strstr(json, "{\"deviceID\":\"P56IOI7"), "Staggered for 30 days, exFAT's rules, shared: %s", json);
		CHECK(syncfolders_ignores_json(&f[0], json, sizeof json) && strstr(json, "\"/library.db\"") &&
		      strstr(json, "\"*.undo.state\"") && strstr(json, SYNCFOLDERS_IGNORE_TMP),
		      "the states' ignores: %s", json);
	}
	{
		sync_folder q = { "zyperos-saves-x", "Saves \"A\"\\B", "/x", SG_SAVES };

		CHECK(syncfolders_json(&q, "S", NULL, 0, json, sizeof json) && strstr(json, "Saves \\\"A\\\"\\\\B"),
		      "a quote and a backslash escaped: %s", json);
	}
}

/* ---- two saves of one game -------------------------------------------- */

static void check_conflict(void)
{
	char dir[512], p[1024];
	syncconfl_file two[2], v[SYNCCONFL_MAX];
	DIR *d;
	int n;

	at("saves", dir, sizeof dir);
	mkdir(dir, 0755);
	snprintf(p, sizeof p, "%s/Moss Knight.srm", dir);
	write_file(p, "brick", 1797000000);
	snprintf(p, sizeof p, "%s/Moss Knight.sync-conflict-20261211-143012-PX27F2A.srm", dir);
	write_file(p, "pixel", 1797003000);
	snprintf(p, sizeof p, "%s/Sky Tide.srm", dir);
	write_file(p, "other", 1797000000);
	CHECK(syncconfl_find(dir, "Sky Tide.srm", v, SYNCCONFL_MAX) == 0, "another game has none");
	CHECK(syncconfl_pair(dir, "Moss Knight.srm", two) &&
	      !strcmp(two[0].name, "Moss Knight.sync-conflict-20261211-143012-PX27F2A.srm") &&
	      !strcmp(two[0].by, "PX27F2A") && !strcmp(two[1].name, "Moss Knight.srm"),
	      "both, newer first, the copy's maker from its name: %s (%s)", two[0].name, two[0].by);
	/* The player picks the newer, the conflict copy */
	CHECK(syncconfl_resolve(dir, "Moss Knight.srm", two[0].name), "the pick kept");
	snprintf(p, sizeof p, "%s/Sky Tide.srm", dir);
	CHECK(file_has(p, "other") && exists(p), "the other game untouched");
	snprintf(p, sizeof p, "%s/Moss Knight.srm", dir);
	CHECK(file_has(p, "pixel"), "the picked one has the save's name");
	n = syncconfl_versions(dir, "Moss Knight.srm", v, SYNCCONFL_MAX);
	CHECK(n == 1 && strstr(v[0].name, "Moss Knight~") && strstr(v[0].name, ".srm"),
	      "the other in the older copies: %d %s", n, n ? v[0].name : "");
	CHECK(syncconfl_find(dir, "Moss Knight.srm", v, SYNCCONFL_MAX) == 0, "no conflict copy left");
	/* Put back: the older one plays, and the one now is kept */
	n = syncconfl_versions(dir, "Moss Knight.srm", v, SYNCCONFL_MAX);
	CHECK(n == 1 && syncconfl_put_back(dir, "Moss Knight.srm", v[0].name), "put back");
	CHECK(file_has(p, "brick"), "the older save plays");
	n = syncconfl_versions(dir, "Moss Knight.srm", v, SYNCCONFL_MAX);
	CHECK(n == 1, "the one before is now the older copy: %d", n);
	/* Nothing else in the older copies */
	snprintf(p, sizeof p, "%s/.stversions", dir);
	if ((d = opendir(p))) {
		struct dirent *e;
		int k = 0;

		while ((e = readdir(d))) k += e->d_name[0] != '.';
		closedir(d);
		CHECK(k == 1, "one older copy, no half-written file: %d", k);
	}
}

/* ---- who is trusted, the datagrams, the REST paths ----------------------- */

static void check_security(void)
{
	const char *a = "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD";
	const char *b = "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2";
	const char *pc = "AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR";
	char trusted[SYNCPEERS_TRUST_MAX] = "", msg[256], id[80], name[64], enc[256];

	/* A handheld being paired (added to Syncthing, not confirmed) and a
	 * computer not yet accepted: no folder */
	CHECK(!syncpeers_trusted(trusted, b, NULL) && !syncpeers_trusted(trusted, pc, NULL),
	      "nothing trusted before the player confirms");
	CHECK(syncpeers_trust_add(trusted, sizeof trusted, b) && syncpeers_trusted(trusted, b, NULL),
	      "the code confirmed: trusted");
	CHECK(!syncpeers_trusted(trusted, a, pc), "a handheld introduced by a computer not accepted: no folder");
	CHECK(syncpeers_trust_add(trusted, sizeof trusted, pc) && syncpeers_trusted(trusted, a, pc),
	      "a handheld introduced by an accepted computer: trusted");
	CHECK(!syncpeers_trust_add(trusted, sizeof trusted, pc), "once");
	CHECK(syncpeers_trust_del(trusted, sizeof trusted, pc) && !syncpeers_trusted(trusted, a, pc) &&
	      syncpeers_trusted(trusted, b, NULL), "the computer taken out, its introduced ones too");
	CHECK(!syncpeers_trust_add(trusted, sizeof trusted, "not an id"), "no ID, no trust");

	snprintf(msg, sizeof msg, "ZSYNC1\tHERE\t%s\tBrick\x1b[2J 0C11\n", b);
	CHECK(syncbeacon_parse(msg, id, sizeof id, name, sizeof name) == SB_HERE && !strcmp(name, "Brick[2J 0C11"),
	      "a name without its control characters: %s", name);
	snprintf(msg, sizeof msg, "ZSYNC1\tYES\t%s\tBrick 0C11", b);
	CHECK(syncbeacon_parse(msg, id, sizeof id, name, sizeof name) == SB_BAD, "a yes is taken from no datagram");
	snprintf(msg, sizeof msg, "ZSYNC1\tPAIR\tMFZWI3D-BONSGYC\tX");
	CHECK(syncbeacon_parse(msg, id, sizeof id, name, sizeof name) == SB_BAD, "a short ID is none");
	snprintf(msg, sizeof msg, "ZSYNC1\tNO\t%s\tBrick 0C11", b);
	CHECK(syncbeacon_parse(msg, id, sizeof id, name, sizeof name) == SB_NO, "a no is read");
	CHECK(syncbeacon_from_peer("192.168.1.20", "192.168.1.20") && !syncbeacon_from_peer("192.168.1.66", "192.168.1.20") &&
	      !syncbeacon_from_peer("192.168.1.20", ""), "and counts only from the pairing's address");

	CHECK(stapi_enc("Zelda & Link #2 (v1.1?) 100%\x01.srm", enc, sizeof enc) &&
	      !strcmp(enc, "Zelda%20%26%20Link%20%232%20%28v1.1%3F%29%20100%25%01.srm"), "encoded: %s", enc);
	CHECK(stapi_enc("Pokémon.srm", enc, sizeof enc) && !strcmp(enc, "Pok%C3%A9mon.srm"), "UTF-8 encoded: %s", enc);
	CHECK(stapi_path_ok("/rest/db/file?folder=zyperos-saves-gba&file=Zelda%20%26.srm"), "an encoded path goes");
	CHECK(!stapi_path_ok("/rest/db/file?folder=x&file=a b.srm") && !stapi_path_ok("/rest/db/file?file=a\r\nX: y") &&
	      !stapi_path_ok("/rest/db/file?file=a#b") && !stapi_path_ok("/other") && !stapi_path_ok(NULL),
	      "a space, a line break, a #, or no /rest/: refused");
	{
		stapi s = { 1, "k" };
		int st;

		CHECK(!stapi_req(&s, "GET", "/rest/x y", NULL, &st) && st == -1, "stapi_req refuses it before any connection");
	}
}

int main(void)
{
	snprintf(scratch, sizeof scratch, "/tmp/zyperos-sync-check-XXXXXX");
	if (!mkdtemp(scratch)) { perror("mkdtemp"); return 2; }
	check_pair();
	check_rule();
	check_lists();
	check_groups();
	check_folders();
	check_conflict();
	check_security();
	{
		char cmd[300];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", scratch);
		if (system(cmd)) { }
	}
	if (failures) {
		fprintf(stderr, "sync-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("sync-check: %d checks passed\n", checks);
	return 0;
}
