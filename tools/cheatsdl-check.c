/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-cheatsdl: the cheats download's own rules (src/cheatsdl.h),
 * with no network: a zip's end and index read, the card's collections kept
 * and nothing else, a name that would leave its game's folder refused, a
 * size past a cheat file's refused, a game's files matched (its name, its
 * name with a code type, its title and region in the loose rule, never
 * another game that starts the same), an entry inflated, checked and written
 * where the in-game list reads it, and a system counted from the card.
 *
 * cheatsdl.c is included whole, so its statics are under test; what it calls
 * of the rest of the launcher is stood in for here. */
#include "../src/cheatsdl.c"

#include <ftw.h>

const char *P_CARD, *P_ROMS, *P_USERDATA;
static int failures;

static void ck(bool ok, const char *what)
{
	if (!ok) failures++;
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

/* ---- stand-ins ------------------------------------------------------------------ */

const char *art_lr_collection(const char *folder, int n)
{
	if (!strcmp(folder, "SNES")) return n == 0 ? "Nintendo - Super Nintendo Entertainment System" : NULL;
	if (!strcmp(folder, "NES")) return n == 0 ? "Nintendo - Nintendo Entertainment System" : NULL;
	return NULL;
}

/* libretro's loose rule, as artscrape.c's art_norm: brackets out, letters
 * and digits lowered, the rest one space */
void art_norm(const char *in, char *out, size_t outn)
{
	size_t o = 0;
	int depth = 0;
	bool sp = false;

	for (; *in && o + 1 < outn; in++) {
		char c = *in;

		if (c == '(' || c == '[') { depth++; continue; }
		if ((c == ')' || c == ']') && depth) { depth--; continue; }
		if (depth) continue;
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { if (sp && o) out[o++] = ' '; out[o++] = c; sp = false; }
		else if (c >= 'A' && c <= 'Z') { if (sp && o) out[o++] = ' '; out[o++] = (char)(c - 'A' + 'a'); sp = false; }
		else sp = true;
	}
	out[o] = '\0';
}

/* The system card's listing of a folder, as a run lists it: `g_listing`'s
 * games for `g_listing_folder`, `g_listing_sib`'s for `g_sibling`, none for
 * any other; and the second card's, `g_listing2`'s for `g_listing2_folder`
 * under its root (g_card2_root) */
static const game_list *g_listing, *g_listing_sib, *g_listing2;
static const char *g_listing_folder, *g_listing2_folder, *g_card2_root = "/second-card/roms";
/* The other folder every shelf here shows (src/library.h), NULL for none */
static const char *g_sibling;

const char *lib_shelf_folder(const char *home, const char *folder, int k, int *sib)
{
	(void)home;
	if (sib) *sib = k;
	return k == 0 ? folder : k == 1 ? g_sibling : NULL;
}

const char *lib_folder_home(const char *folder, char *out, size_t n)
{
	snprintf(out, n, "%s", folder);
	return out;
}

bool lib_scan_listing(const char *roms_root, const char *folder, const char *exts, game_list *out)
{
	const game_list *from = g_listing;
	const char *want = g_listing_folder;

	(void)exts;
	memset(out, 0, sizeof *out);
	if (roms_root && !strcmp(roms_root, g_card2_root)) {
		from = g_listing2;
		want = g_listing2_folder;
	} else if (g_sibling && !strcmp(folder, g_sibling)) {
		from = g_listing_sib;
		want = g_sibling;
	}
	if (!from || !want || strcmp(folder, want)) return false;
	if (!(out->items = calloc((size_t)from->count + 1, sizeof *out->items))) return false;
	memcpy(out->items, from->items, (size_t)from->count * sizeof *out->items);
	out->count = from->count;
	return true;
}

/* The second card in its slot, as the run's `there` asks */
static bool g_card2_in = true;
static bool card2_there(void) { return g_card2_in; }
void lib_free(game_list *l) { free(l->items); l->items = NULL; l->count = 0; }

/* The games a folder before this one has too, by the order alone: the copy
 * with a save is tools/esmedia-check.c's */
void lib_folder_apart(game_list *l, const char *root, const char *const *folders, int n, int at, const char *exts)
{
	(void)n;
	for (int b = 0; b < at; b++) {
		game_list had;
		int keep = 0;

		if (!lib_scan_listing(root, folders[b], exts, &had)) continue;
		for (int i = 0; i < l->count; i++) {
			bool twice = false;

			for (int k = 0; k < had.count; k++)
				twice = twice || !strcasecmp(had.items[k].file, l->items[i].file);
			if (!twice) l->items[keep++] = l->items[i];
		}
		l->count = keep;
		lib_free(&had);
	}
}
bool net_get_async_hdr(const char *url, const char *path, int timeout_s, const char *header)
{
	(void)url; (void)path; (void)timeout_s; (void)header;
	return false;
}
int net_async_poll(void) { return -1; }
int net_async_http(void) { return 0; }
int net_async_exit(void) { return -1; }
void net_async_abort(void) { }
net_slot net_slot_use(net_slot s) { (void)s; return NET_SLOT_MAIN; }
bool net_online(void) { return true; }
unsigned plat_now_ms(void) { return 0; }
db *db_lib(void) { return NULL; }
void db_each_prefix(db *d, const char *prefix, db_each_fn fn, void *ctx) { (void)d; (void)prefix; (void)fn; (void)ctx; }
bool db_del(db *d, const char *key) { (void)d; (void)key; return true; }
static int rm_one(const char *p, const struct stat *s, int t, struct FTW *f) { (void)s; (void)t; (void)f; return remove(p); }
bool rm_tree(const char *path) { return nftw(path, rm_one, 16, FTW_DEPTH | FTW_PHYS) == 0; }

/* ---- a zip, made here --------------------------------------------------------------- */

static unsigned char zip[1 << 16];
static size_t zn;
static unsigned char cd[1 << 15];
static size_t cdn;

static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put32(unsigned char *p, unsigned v) { put16(p, v & 0xffff); put16(p + 2, v >> 16); }

/* An entry: its local header and data at the zip's end, its record in the
 * index; `fake_size` lies about its size in the index (0: the truth) */
static void add(const char *name, const char *text, bool packed, unsigned fake_size)
{
	unsigned char data[4096];
	unsigned len = (unsigned)strlen(text), clen = len, nlen = (unsigned)strlen(name), crc;
	unsigned off = (unsigned)zn;

	crc = (unsigned)crc32(0L, (const Bytef *)text, len);
	if (packed) {
		z_stream z;

		memset(&z, 0, sizeof z);
		deflateInit2(&z, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
		z.next_in = (Bytef *)text;
		z.avail_in = len;
		z.next_out = data;
		z.avail_out = sizeof data;
		deflate(&z, Z_FINISH);
		clen = (unsigned)z.total_out;
		deflateEnd(&z);
	} else {
		memcpy(data, text, len);
	}
	memset(zip + zn, 0, 30);
	put32(zip + zn, 0x04034b50);
	put16(zip + zn + 8, packed ? 8 : 0);
	put32(zip + zn + 14, crc);
	put32(zip + zn + 18, clen);
	put32(zip + zn + 22, len);
	put16(zip + zn + 26, nlen);
	memcpy(zip + zn + 30, name, nlen);
	memcpy(zip + zn + 30 + nlen, data, clen);
	zn += 30 + nlen + clen;
	memset(cd + cdn, 0, 46);
	put32(cd + cdn, 0x02014b50);
	put16(cd + cdn + 10, packed ? 8 : 0);
	put32(cd + cdn + 16, crc);
	put32(cd + cdn + 20, fake_size ? fake_size : clen);
	put32(cd + cdn + 24, fake_size ? fake_size : len);
	put16(cd + cdn + 28, nlen);
	put32(cd + cdn + 42, off);
	memcpy(cd + cdn + 46, name, nlen);
	cdn += 46 + nlen;
}

static void finish_zip(unsigned count)
{
	unsigned off = (unsigned)zn;

	memcpy(zip + zn, cd, cdn);
	zn += cdn;
	memset(zip + zn, 0, 22);
	put32(zip + zn, 0x06054b50);
	put16(zip + zn + 8, count);
	put16(zip + zn + 10, count);
	put32(zip + zn + 12, (unsigned)cdn);
	put32(zip + zn + 16, off);
	zn += 22;
}

static const entry *find(const char *base)
{
	int i;

	for (i = 0; i < g.ne; i++) if (!strcmp(g.e[i].base, base)) return &g.e[i];
	return NULL;
}

static bool matched(const char *base)
{
	int i;

	for (i = 0; i < g.nm; i++) if (!strcmp(g.e[g.match[i]].base, base)) return true;
	return false;
}

int main(void)
{
	static const char *SNES = "Nintendo - Super Nintendo Entertainment System/";
	static system_cfg snes = { .folder = "SNES" }, arcade = { .folder = "Arcade" };
	char card[] = "/tmp/cheatsdl-check-XXXXXX", name[512], path[1024];
	const char *body = "cheats = 2\n\ncheat0_desc = \"Lives\"\ncheat0_code = \"7E0DBE:09\"\n"
	                   "cheat1_desc = \"Moon Jump\"\ncheat1_code = \"7E0072:00\"\n";
	FILE *f;

	if (!mkdtemp(card)) return 1;
	P_CARD = card;
	P_ROMS = card;
	{
		static char ud[1100];

		snprintf(ud, sizeof ud, "%s/.userdata/pixel2", card);
		P_USERDATA = ud;
	}
#define ADD(n, t, d, s) do { snprintf(name, sizeof name, "%s%s", SNES, n); add(name, t, d, s); } while (0)
	ADD("Super Mario World (USA).cht", body, true, 0);
	ADD("Super Mario World (USA) (Game Genie).cht", body, false, 0);
	ADD("Super Mario World 2 - Yoshi's Island (USA).cht", body, true, 0);
	ADD("Kirby Super Star (Europe).cht", body, true, 0);
	ADD("Kirby Super Star (USA).cht", body, true, 0);
	ADD("../../escape.cht", body, false, 0);
	ADD("sub/folder.cht", body, false, 0);
	ADD(".hidden.cht", body, false, 0);
	ADD("Too Big (USA).cht", body, false, 0xfffffff0u);
	add("Sega - Mega Drive - Genesis/Sonic The Hedgehog (USA).cht", body, true, 0);
	finish_zip(10);

	/* the zip's end says where its index is */
	ck(tail_parse(zip + (zn > TAIL ? zn - TAIL : 0), zn > TAIL ? TAIL : zn) && g.cd_size == cdn && g.total == 10,
	   "the zip's end gives the index's place, size and count");
	ck(!tail_parse((const unsigned char *)"not a zip at all, not one bit", 30), "and something else is no zip's end");

	/* the card's collections, nothing else, and no name that leaves its folder */
	g.ncoll = 0;
	colls_add(art_lr_collection("SNES", 0));
	ck(index_parse(zip + g.cd_off, g.cd_size), "the index reads");
	ck(g.ne == 5, "five of the SNES's entries kept: the Genesis one and the four bad ones left out");
	ck(!find("escape.cht") && !find("../../escape.cht") && !find("folder.cht") && !find(".hidden.cht"),
	   "a name with a folder in it, or hidden, is refused: it would leave the game's folder");
	ck(!find("Too Big (USA).cht"), "a size past a cheat file's is refused");
	ck(!base_ok("..", 2) && !base_ok("a/b", 3) && base_ok("Wario... (USA).cht", 18), "dots inside one name are a name");

	/* matching */
	g.ca = coll_index(art_lr_collection("SNES", 0));
	g.cb = -1;
	match_game("Super Mario World (USA)");
	ck(g.nm == 2 && matched("Super Mario World (USA).cht") && matched("Super Mario World (USA) (Game Genie).cht"),
	   "a ROM's name, and its name with a code type after it");
	ck(!matched("Super Mario World 2 - Yoshi's Island (USA).cht"), "never another game that starts the same");
	match_game("Kirby Super Star (U) [!]");
	ck(g.nm == 1 && matched("Kirby Super Star (USA).cht"), "an old short region tag: (U) is the USA's");
	match_game("Kirby Super Star (Japan)");
	ck(g.nm == 0, "another region's: none (a code is a region's)");
	match_game("kirby super star (USA) [b1]");
	ck(g.nm == 1 && matched("Kirby Super Star (USA).cht"), "the loose rule, the same region");
	match_game("Kirby Super Star");
	ck(g.nm == 2, "with no region on the ROM, every region's");
	match_game("Chrono Trigger (USA)");
	ck(g.nm == 0, "a game libretro has nothing for: none");

	/* an entry: inflated, checked, written where the in-game list reads it */
	snprintf(g.folder, sizeof g.folder, "SNES");
	snprintf(g.rom, sizeof g.rom, "Super Mario World (USA)");
	match_game(g.rom);
	{
		const entry *e = find("Super Mario World (USA).cht"), *s = find("Super Mario World (USA) (Game Genie).cht");
		size_t n;
		unsigned char *b;

		g.got = 0;
		ck(e && entry_take(e, zip + e->off, zn - e->off) == 1, "a deflated entry inflates and its checksum holds");
		ck(s && entry_take(s, zip + s->off, zn - s->off) == 1, "a stored one too");
		ck(g.got == 4, "and their cheats are counted (cheats = N)");
		snprintf(path, sizeof path, "%s/Cheats/SNES/.libretro/Super Mario World (USA)/Super Mario World (USA).cht", card);
		b = read_file(path, &n);
		ck(b && n == strlen(body) && !memcmp(b, body, n), "on the card as Cheats/<folder>/.libretro/<ROM>/<entry>, byte for byte");
		free(b);
		snprintf(path, sizeof path, "%s.zyperos-new", path);
		ck(access(path, F_OK) != 0, "and no temporary left behind (Sync's suffix, which it never sends)");
		{
			unsigned char bad[4096];

			memcpy(bad, zip + e->off, zn - e->off < sizeof bad ? zn - e->off : sizeof bad);
			bad[30 + e->nlen + 2] ^= 0x55;
			ck(entry_take(e, bad, zn - e->off < sizeof bad ? zn - e->off : sizeof bad) == -1,
			   "a damaged entry fails its checksum and writes nothing new");
		}
		ck(!game_wants(), "a game whose files are on the card as the index has them wants nothing");
	}

	/* a game libretro has none for */
	snprintf(g.rom, sizeof g.rom, "Chrono Trigger (USA)");
	match_game(g.rom);
	g.had = false;
	game_none();
	ck(cheats_game_state("SNES", "Chrono Trigger (USA)") == -1, "checked and none: .none in its folder");
	ck(cheats_game_state("SNES", "Super Mario World (USA)") == 1, "files: on the card");
	ck(cheats_game_state("SNES", "F-Zero (USA)") == 0, "no folder: not checked yet");

	/* a system counted from the card */
	{
		game_entry items[3];
		game_list gl;
		cheats_count c;

		memset(&gl, 0, sizeof gl);
		gl.items = items;
		gl.count = 3;
		memset(items, 0, sizeof items);
		snprintf(items[0].name, sizeof items[0].name, "Super Mario World (USA)");
		snprintf(items[1].name, sizeof items[1].name, "Chrono Trigger (USA)");
		snprintf(items[2].name, sizeof items[2].name, "F-Zero (USA)");
		cheats_count_sys(&snes, &gl, false, &c);
		ck(c.mapped && c.games == 3 && c.have == 1 && c.none == 1 && c.todo == 1, "counted: one with files, one none, one to check");
		cheats_count_sys(&arcade, &gl, false, &c);
		ck(!c.mapped && !c.todo, "a system libretro has no list for: nothing to check");
	}

	/* A shelf with a second card's games (DESIGN.md 11.53 and 11.77): a run
	 * lists the system card's Roms/<folder>, and the second card's folder for
	 * the system only when it is given the card (src/dlcard2.h), so the count
	 * is of the second card's games only then. My R36S on 1.1.2-rc.2 counted
	 * a second card's thousands as "to check" with no run given the card,
	 * 61 MB to download, and Download got nothing. */
	{
		game_entry shelf[5], sys_card[2], second[3];
		game_list gl, listing, listing2;
		systems_cfg sys;
		cheats_count c;
		static dl_card2 c2;
		int i;

		memset(shelf, 0, sizeof shelf);
		snprintf(shelf[0].name, sizeof shelf[0].name, "Super Mario World (USA)");
		snprintf(shelf[1].name, sizeof shelf[1].name, "F-Zero (USA)");
		snprintf(shelf[2].name, sizeof shelf[2].name, "Pilotwings (USA)");
		snprintf(shelf[3].name, sizeof shelf[3].name, "ActRaiser (USA)");
		snprintf(shelf[4].name, sizeof shelf[4].name, "Uniracers (USA)");
		shelf[2].card = shelf[3].card = shelf[4].card = 1;
		memset(&gl, 0, sizeof gl);
		gl.items = shelf;
		gl.count = 5;
		cheats_count_sys(&snes, &gl, false, &c);
		ck(c.mapped && c.games == 2 && c.have == 1 && c.todo == 1,
		   "a second card's games on the shelf, its card out: counted only the system card's, one with files, one to check");

		/* the run's own games for the system: the system card's listing */
		memset(sys_card, 0, sizeof sys_card);
		for (i = 0; i < 2; i++) sys_card[i] = shelf[i];
		memset(&listing, 0, sizeof listing);
		listing.items = sys_card;
		listing.count = 2;
		g_listing = &listing;
		g_listing_folder = "SNES";
		memset(&sys, 0, sizeof sys);
		snprintf(sys.systems[0].folder, sizeof sys.systems[0].folder, "SNES");
		sys.count = 1;
		ck(cheats_begin(&sys, NULL, 0) && g.p.games == c.games,
		   "and that is what a run looks at: the system card's listing");
		g.active = false;

		/* The card in, and the run given it: its games are counted and
		 * listed after the system card's, their files where the in-game
		 * list reads them (the system card's Cheats/SNES) */
		cheats_count_sys(&snes, &gl, true, &c);
		ck(c.mapped && c.games == 5 && c.have == 1 && c.todo == 4,
		   "its card in: the second card's three counted too, each to check");
		for (i = 0; i < 3; i++) second[i] = shelf[2 + i];
		memset(&listing2, 0, sizeof listing2);
		listing2.items = second;
		listing2.count = 3;
		g_listing2 = &listing2;
		g_listing2_folder = "snes";
		memset(&c2, 0, sizeof c2);
		snprintf(c2.root, sizeof c2.root, "%s", g_card2_root);
		snprintf(c2.sys_roms, sizeof c2.sys_roms, "%s", P_ROMS);
		snprintf(c2.s[0].tag, sizeof c2.s[0].tag, "SFC");
		snprintf(c2.s[0].folder, sizeof c2.s[0].folder, "snes");
		c2.n = 1;
		c2.there = card2_there;
		snprintf(sys.systems[0].tag, sizeof sys.systems[0].tag, "SFC");
		cheats_card2(&c2);
		ck(cheats_begin(&sys, NULL, 0) && g.p.games == c.games,
		   "and a run given the card looks at all five");
		next_folder();
		ck(g.phase == P_GAME && g.games.count == 5 && !g.games.items[1].card && g.games.items[2].card &&
		   g.games.items[4].card && !strcmp(g.folder, "SNES"),
		   "its games after the system card's, their cheats under the system card's Cheats/SNES");
		/* pulled before its first game: none of its games is looked at,
		 * each counted as done so the run ends; the system card's are */
		g_card2_in = false;
		g.gi = 2;
		game_look();
		game_look();
		game_look();
		ck(g.c2_gone && g.gi == 5 && g.p.games_done == 3 && cheats_game_state("SNES", "Pilotwings (USA)") == 0,
		   "the card out mid-run: its games are left, nothing written for them, the run goes on");
		g.active = false;
		lib_free(&g.games);
		g_card2_in = true;
		/* the card asked for is that begin's alone: the next begin, given
		 * none, lists the system card's two and none of its */
		ck(cheats_begin(&sys, NULL, 0) && g.p.games == 2 && !g.c2.root[0],
		   "and the next run, given no card, lists none of its games");
		g.active = false;
		g_listing = g_listing2 = NULL;
	}

	/* A shelf of two folders (src/library.h): each folder's games are
	 * counted and looked at under that folder's name, and one in both is
	 * the first folder's alone */
	{
		game_entry shelf[3], own[2], sib[2];
		game_list gl, l1, l2;
		systems_cfg sys;
		cheats_count c;

		memset(shelf, 0, sizeof shelf);
		snprintf(shelf[0].name, sizeof shelf[0].name, "Super Mario World (USA)");
		snprintf(shelf[0].file, sizeof shelf[0].file, "Super Mario World (USA).sfc");
		snprintf(shelf[1].name, sizeof shelf[1].name, "F-Zero (USA)");
		snprintf(shelf[1].file, sizeof shelf[1].file, "F-Zero (USA).sfc");
		snprintf(shelf[2].name, sizeof shelf[2].name, "Pilotwings (USA)");
		snprintf(shelf[2].file, sizeof shelf[2].file, "Pilotwings (USA).sfc");
		shelf[2].sib = 1;
		gl = (game_list){ .items = shelf, .count = 3 };
		own[0] = shelf[0];
		own[1] = shelf[1];
		sib[0] = shelf[1];
		sib[1] = shelf[2];
		l1 = (game_list){ .items = own, .count = 2 };
		l2 = (game_list){ .items = sib, .count = 2 };
		g_listing = &l1;
		g_listing_folder = "SNES";
		g_listing_sib = &l2;
		g_sibling = "sfc";
		memset(&sys, 0, sizeof sys);
		sys.systems[0] = snes;
		sys.count = 1;
		cheats_count_sys(&snes, &gl, false, &c);
		ck(c.games == 3 && c.have == 1 && c.todo == 2, "a shelf of two folders: the games of both counted");
		ck(cheats_begin(&sys, NULL, 0) && g.p.games == 3, "and a run looks at as many, the one in both once");
		next_folder();
		ck(!strcmp(g.folder, "SNES") && g.games.count == 2, "its own folder's games first");
		next_folder();
		ck(g.phase == P_GAME && !strcmp(g.folder, "sfc") && g.games.count == 1 &&
		   !strcmp(g.games.items[0].name, "Pilotwings (USA)") && !strcmp(g.p.folder_now, "SNES"),
		   "then the other folder's, their cheats under its own name");
		next_folder();
		ck(g.phase != P_GAME, "and then the run is at its end");
		g.active = false;
		lib_free(&g.games);
		g_listing = g_listing_sib = NULL;
		g_sibling = NULL;
	}

	/* your own file is never touched by the delete */
	snprintf(path, sizeof path, "%s/Cheats/SNES/Super Mario World (USA).cht", card);
	if ((f = fopen(path, "w"))) { fputs("cheats = 0\n", f); fclose(f); }
	cheats_delete_sys(&snes);
	ck(access(path, F_OK) == 0 && cheats_game_state("SNES", "Super Mario World (USA)") == 0,
	   "deleting the downloaded ones leaves your own file");

	/* The index, its key and the temporary are this handheld's own: with its
	 * data, never in Cheats, which Sync shares; the ones an older build left
	 * there go at a run's start */
	{
		static const char *const OLD[] = { ".libretro-index", ".libretro-index.key", ".libretro-part" };
		char ip[1024], kp[1024], tp[1024];
		size_t i;
		bool gone = true;

		index_path(ip, sizeof ip);
		key_path(kp, sizeof kp);
		tmp_path(tp, sizeof tp);
		ck(!strncmp(ip, P_USERDATA, strlen(P_USERDATA)) && !strncmp(kp, P_USERDATA, strlen(P_USERDATA)) &&
		   !strncmp(tp, P_USERDATA, strlen(P_USERDATA)) && !strstr(ip, "/Cheats/") && !strstr(kp, "/Cheats/") &&
		   !strstr(tp, "/Cheats/"),
		   "the index, its key and the temporary are kept with this handheld's data, not in the shared Cheats");
		for (i = 0; i < sizeof OLD / sizeof OLD[0]; i++) {
			snprintf(path, sizeof path, "%s/Cheats/%s", card, OLD[i]);
			if ((f = fopen(path, "w"))) { fputs("old\n", f); fclose(f); }
		}
		g.sys.count = 0;
		begin_common();
		g.active = false;
		for (i = 0; i < sizeof OLD / sizeof OLD[0]; i++) {
			snprintf(path, sizeof path, "%s/Cheats/%s", card, OLD[i]);
			if (access(path, F_OK) == 0) gone = false;
		}
		ck(gone, "and the ones an older build kept in Cheats go when a run starts");
		index_keep();
		ck(access(kp, F_OK) == 0, "a run's key lands with this handheld's data");
	}

	index_free();
	rm_tree(card);
	if (failures) printf("check-cheatsdl: %d failed\n", failures);
	else printf("ok: the cheats download reads the list, matches, writes and counts as it should\n");
	return failures != 0;
}
