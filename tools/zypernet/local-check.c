/* SPDX-License-Identifier: GPL-3.0-only */
/* The real match launcher, on one handheld and with another one, with a fake
 * resident, a stand-in of the in-game menu and no display.
 * Use real private save directories, including a battery file at exit. */
#include "multiplayer_local.h"
#include "multiplayer_screen.h"
#include "aout_route.h"
#include "bgm.h"
#include "card2_shelf.h"
#include "ctl_channel.h"
#include "dlq.h"
#include "dsv.h"
#include "ingame_screen.h"
#include "launch_screen.h"
#include "levels.h"
#include "lidrun.h"
#include "linked_screen.h"
#include "menukeys_screen.h"
#include "mp4c.h"
#include "panel.h"
#include "platform.h"
#include "shelfbuild.h"
#include "stats.h"
#include "sync_screen.h"
#include "syncd.h"
#include "zypernet/launcher/device.h"
#include "uisound.h"
#include "zyperdraw.h"

#include <stdio.h>
#include <stdarg.h>
#include "game_menu.h"
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "local:%d: %s\n", __LINE__, #c); exit(1); } } while (0)

const char *P_ROOT = "/fake", *P_CARD = "/fake/card";
static const uint32_t offsets[S_COUNT] = {
	[S_MULTIPLAYER_PROGRESS] = 5, [S_MULTIPLAYER_RADIO_TIP] = 11, [S_MULTIPLAYER_TEMPORARY] = 15,
	[S_LINK_SAID_LOST] = 25, [S_MULTIPLAYER_SYNC] = 30, [S_MULTIPLAYER_SAID_CORE] = 35, [S_MULTIPLAYER_SAID_CONTENT] = 40,
	[S_LAUNCH_COULDNT_START] = 48
};
const uint32_t *i18n_off = offsets;
const char *i18n_blob = "text\0radio\0tip\0temporary\0lost\0sync\0core\0content\0start";
noticeq g_nq;
volatile sig_atomic_t want_quit;
ctl_game_state g_ctl_game;
bool g_ctl_close_menu, g_menu_closing, g_game_dual;

enum scenario { OK, NO_PAD, NO_SUPPORT, SEND_FAIL, CANCEL, POWER, CONTINUE, QUIT, CORE_LOST, CRASH_EXIT, DS_MENU, DS_EARLY_EXIT };
/* A match with another handheld: what each wait of the launcher's comes back
 * with, the keys of each look at them (one letter: . none, M MENU, B, A, X,
 * P POWER, v DOWN; b and o are no key: after the look before it the other one
 * goes on, or the match is over; at l and r the link breaks and is back, by the
 * lines of ZyperNet, at m and n the other one's menu is open and is not, by
 * Diatom's, and at s a second is over), and what has to come of it: the lines sent, what is said, how
 * often the menu, the panel that waits and the one of a link that is lost were
 * drawn, and what else a pause opened.
 * `alone`: no cable comes into a copy of a Game Boy's game. `left`: the other
 * one's ZyperNet said that its player left, before this one's game ended. */
typedef struct {
	const char *name;
	struct { int result; const char *why; } wait[6];
	const char *keys, *error;
	bool crashed, lost, differs, alone, left;
	const char *sent;
	int said, menus, held, away;
	const char *opened;
} pair_case;

static struct {
	const pair_case *pair;
	const mp_profile *system;
	char sent[64];
	const char *body;
	toast_tone tone;
	int helds, aways, wire;
	unsigned now, lost_at;
	bool other_menu;
	enum scenario test;
	mp_local_mode mode;
	int run, pause, resume, stop, waits, end, released, errors, setup;
	bool cleared, idle, power, off, busy, held, paused, looked;
	bool host, picture, away, lent;   /* away: the system has no game here, so no shelf */
	int input, tips, menus, levels, unlinked;
	char keys[256], dir[128], opened[64];
	bool quiet;              /* said as what answers a press is: the wait for the guest's
	                          * own Wi-Fi after a match would take its place */
	const game_entry *game;
	/* A DS's own game: what is done for its save around the match, in order,
	 * and what goes wrong with it */
	enum { NO_SAVE, OWN_SAVE, OLD_RESIDENT, NO_ANSWER, SYNC_RUNS, SAVE_LOST } save;
	char steps[160];
	bool about;              /* said under the game's name */
} t;

#define SAVES "/fake/card/Saves/NDS"
static void step(const char *what)
{
	CHECK(t.save && strlen(t.steps) + strlen(what) + 2 < sizeof t.steps);
	strcat(strcat(t.steps, *t.steps ? " " : ""), what);
}
static bool its(const game_entry *g) { return !strcmp(g->file, t.game->file); }
bool plat_resident_battery(void) { return t.save != OLD_RESIDENT; }
bool dsv_import(const char *dir, const char *file) { CHECK(!strcmp(dir, "/fake/card/Saves") && !strcmp(file, t.game->file)); step("import"); return false; }
bool sync_before_entry(app *a, int owner, const game_entry *g) { CHECK(!owner && its(g)); step("ask"); return t.save != NO_ANSWER; }
void sync_entry_dir(app *a, int owner, const game_entry *g, char *out, size_t n) { CHECK(!owner && its(g)); snprintf(out, n, "%s", SAVES); }
void sync_entry_note(app *a, int owner, const game_entry *g) { CHECK(!owner && its(g)); step("note"); }
void sync_game_begin(app *a) { step("hold"); }
bool sync_stands(bool state) { CHECK(!state && !t.run); step("still"); return t.save != SYNC_RUNS; }
/* Sync goes on once the game has written its last, never before */
void syncd_game_end(const char *folder) { CHECK(!strcmp(folder, "NDS") && !t.busy); step("sync"); }
void stats_begin(const char *tag, const char *file, unsigned ms) { CHECK(!strcmp(tag, "NDS") && !strcmp(file, t.game->file)); step("play"); }
void stats_end(const char *reason, unsigned ms) { CHECK(!reason); step("played"); }
bool srm_lost_take(void) { CHECK(t.save); return t.save == SAVE_LOST && t.run; }
void srm_lost_say(void) { CHECK(!t.busy); step("lost"); }
void refresh_recents_shelf(app *a) { CHECK(!t.busy && !t.held); step("recents"); }

/* The session, whose way is moved along for as long as the match has the
 * screen, and nobody has it after */
static mp_room room;
static zn_path *moved;
void zn_match_way(zn_path *p) { moved = p; }
void zn_match_room(mp_room *r) { CHECK(r == &room); moved = &r->path; }
zn_way zn_player_way(void) { return moved->way; }

bool plat_resident_await(unsigned ms, unsigned *waited) { *waited = 0; return true; }
bool plat_resident_start(void) { return false; }
bool plat_resident_linklost(void) { return t.pair ? t.pair->lost : t.test == CORE_LOST; }
bool plat_resident_differs(void) { return t.pair && t.pair->differs; }
const char *plat_resident_error(void) { return t.pair && t.pair->error ? t.pair->error : ""; }
bool plat_resident_match(void) { return t.test != NO_SUPPORT; }
match_word plat_resident_match_word(void)
{
	const char key = t.pair ? t.pair->keys[t.input] : 0;
	return key == 'o' ? MATCH_OVER : key == 'b' ? MATCH_BACK : MATCH_STANDS;
}
bool plat_resident_other_menu(void) { return t.other_menu; }
bool plat_resident_match_over(void) { return plat_resident_match_word() == MATCH_OVER; }

/* The system's place, and one that is lent a place for the match alone */
int sys_at_tag(const app *a, const char *tag) { return t.away ? -1 : 0; }
int sys_lend(app *a, const char *tag)
{
	CHECK(t.away && !t.lent);
	snprintf(a->sys.systems[1].tag, sizeof a->sys.systems[1].tag, "%s", tag);
	t.lent = true;
	return 1;
}
void sys_lent_back(app *a, int at)
{
	CHECK(t.lent ? at == 1 : at < 0);
	t.lent = false;
}
/* What the menus are about: this match, from before its first line to its end */
static void match_is(app *a)
{
	const match_play *m = match_playing();
	CHECK(m && m->sys == (t.away ? 1 : 0) && !m->own_saves && m->own_battery == (t.save != NO_SAVE));
	/* (own_save keeps a copy of the DS's) */
	CHECK(m->own_battery ? its(m->game) : m->game == t.game);
	CHECK(m->match == (t.mode != MP_WIRELESS ? GM_MATCH_HERE : t.pair && t.system != mp_system("NDS") ? GM_MATCH_LINKED : GM_MATCH_RADIO));
	CHECK(g_game_dual == (m->match == GM_MATCH_RADIO));
}
void gm_mem_reset(void) {}
/* The player's buttons: a game's own, and for the other handheld's game the
 * system's. Here the N64's have the stand-in's map and its stick. */
#define MAP "select:r2"
void game_match_keys(const system_cfg *s, const char *file, char *keys, size_t n, char *map, size_t mapn)
{
	CHECK(!strcmp(file, t.game ? t.game->file : ""));
	const bool n64 = !strcmp(s->tag, "N64");
	snprintf(keys + strlen(keys), n - strlen(keys), "%s\tmenuquick=1", n64 ? "\tstick=dpad" : "");
	snprintf(map, mapn, "%s", n64 ? MAP : "");
}
void game_look_send(app *a, int o) { match_is(a); CHECK(t.run == 1 && !t.waits); t.looked = true; }
void multiplayer_panel_held(app *a, const char *status, const char *line, bool cable, bool there)
{
	(void)status; (void)line; (void)cable;
	CHECK(t.pair && t.paused && there);
	t.helds++;
}
/* Two minutes from the break, as ZyperNet said, and never in its first moment */
void multiplayer_panel_away(app *a, bool cable, unsigned left)
{
	CHECK(t.pair && t.paused && cable == (room.path.way == ZN_WAY_CABLE));
	CHECK(t.now - t.lost_at >= 2000 && left == 120 - (t.now - t.lost_at) / 1000);
	t.aways++;
}
void multiplayer_panel_fresh(void) { CHECK(t.pair && t.paused); }
bool plat_resident_radio(void) { return t.test != NO_SUPPORT; }
bool plat_resident_temporary(void) { return t.test != NO_SUPPORT; }
void plat_resident_run_keys(const char *keys) { snprintf(t.keys, sizeof t.keys, "%s", keys); }
static bool mapped;
void plat_resident_map(const char *map)
{
	mapped = !strcmp(map, MAP);
	CHECK(mapped || !*map);
}
void plat_resident_quiet(bool on) {}
bool plat_resident_send(const plat_game_run *r)
{
	struct stat st;
	const char *prefix = "paused=1\ttemporary=1\tsaves=";
	CHECK(mapped == !strcmp(r->tag, "N64"));
	const mp_profile *p = mp_system(r->tag);
	char name[128];
	t.run++;
	CHECK(p && t.cleared && t.held && !r->resume && !r->exit_state && !r->card);
	CHECK(!r->console && !r->cheevos && !r->option_key && !r->option_value);
	snprintf(name, sizeof name, "/fake/cores/%s_libretro.so", t.pair ? zn_match_core(p) : p->core);
	CHECK(!strcmp(name, r->core));
	if (t.pair && strcmp(r->tag, "NDS")) {
		char base[200];
		/* No lockstep: the cable comes to its first frame, and the page of a game that waits after this long */
		if (p->cable) snprintf(base, sizeof base, "paused=1\ttemporary=1\tloadhold=%d\tsaves=", DS_MS_HOLD_LOAD);
		else snprintf(base, sizeof base, "paused=1\ttemporary=1\tmatch=/tmp/zn-test/play.sock\tsystem=%s\tseat=%d\tsaves=",
		              p->system, t.host ? 0 : 1);
		CHECK(p == t.system && !strncmp(t.keys, base, strlen(base)));
		snprintf(name, sizeof name, "/tmp/zn-test/%s", p->game);
		CHECK(!strcmp(r->rom, name));
		strcpy(t.dir, t.keys + strlen(base));
	} else if (t.mode == MP_WIRELESS) {
		char base[128];
		snprintf(base, sizeof base, "paused=1\ttemporary=1\tscreens=2\tradio=/tmp/zn-test/play.sock\tseat=%d\tsaves=",
		         t.host ? 0 : 1);
		CHECK(!strncmp(t.keys, base, strlen(base)));
		strcpy(t.dir, t.keys + strlen(base));
	} else {
		CHECK(!strncmp(t.keys, prefix, strlen(prefix)));
		strcpy(t.dir, t.keys + strlen(prefix));
	}
	/* The player's buttons come after it, and before them the folder of the
	 * save of a DS's own game. A copy has none: nothing of it is kept. */
	char *own = strchr(t.dir, '\t');
	CHECK(own);
	*own++ = '\0';
	if (t.save) {
		const char *battery = "battery=" SAVES "\t";
		CHECK(!strncmp(own, battery, strlen(battery)));
		own += strlen(battery);
		step("run");
	}
	CHECK(!strcmp(own, mapped ? "stick=dpad\tmenuquick=1" : "menuquick=1"));
	CHECK(!strncmp(t.dir, "/tmp/zypernet-local.", strlen("/tmp/zypernet-local.")));
	/* The frame that a pause stops at is kept in the match's folder alone */
	CHECK(r->preview && !strncmp(r->preview, t.dir, strlen(t.dir)) && !strcmp(r->preview + strlen(t.dir), "/pause.bmp"));
	CHECK(!stat(t.dir, &st) && S_ISDIR(st.st_mode) && (st.st_mode & 0777) == 0700);
	if (t.save) {
		/* The file of the match by the name that the player's own game has,
		 * as its save is named after it (diatom_save_init) */
		char link[32] = "";
		snprintf(name, sizeof name, "%s/Kart v1.1.nds", t.dir);
		CHECK(!strcmp(r->rom, name) && readlink(r->rom, link, sizeof link - 1) > 0 && !strcmp(link, "/tmp/zn-test/game.nds"));
	} else if (!strcmp(r->tag, "NDS")) CHECK(!strcmp(r->rom, "/tmp/zn-test/game.nds"));
	if (t.test == SEND_FAIL) return false;
	char file[160];
	snprintf(file, sizeof file, "%s/game.srm", t.dir);
	FILE *f = fopen(file, "wb");
	CHECK(f && fputs("test", f) >= 0 && !fclose(f));
	return true;
}

void uisound_play(ds_sound s) { CHECK(t.pair && s == DS_SOUND_ACCEPT); }
bool plat_resident_line(const char *fmt, ...)
{
	if (t.pair && (!strcmp(fmt, "PAUSE") || !strcmp(fmt, "STOP") || !strcmp(fmt, "RESUME"))) {
		CHECK(t.run && strlen(t.sent) + strlen(fmt) + 2 < sizeof t.sent);
		strcat(strcat(t.sent, *t.sent ? " " : ""), fmt);
		t.stop += !strcmp(fmt, "STOP");
	}
	else if (!strcmp(fmt, "PAUSE")) { CHECK(t.idle && !t.waits); t.pause++; }
	else if (!strcmp(fmt, "STOP")) t.stop++;
	else if (!strcmp(fmt, "RESUME")) { CHECK((t.setup || t.mode == MP_WIRELESS) && t.pause && !t.stop); t.resume++; }
	else CHECK(!strncmp(fmt, "SETMUTE", 7) || !strncmp(fmt, "SETSPEAKERQUIET", 15) || !strncmp(fmt, "SETLEVEL", 8));
	return true;
}
unsigned plat_now_ms(void) { return 100; }
bool plat_resident_has_picture(void) { return t.picture; }
void notice_queue_art(nq_kind kind, int ms, toastart_id art, toast_tone tone, const char *head, const char *body)
{
	CHECK(t.mode == MP_WIRELESS && t.resume == 1 && !t.tips && t.picture && !g_ctl_game.paused);
	CHECK(!g_nq.n && !g_nq.busy_until && kind == NQ_SET && ms == 4000);
	CHECK(art == TOASTART_WIFI_3 && tone == TOAST_PLAIN && head == T(S_MULTIPLAYER_ROW));
	CHECK(body == T(S_MULTIPLAYER_RADIO_TIP));
	t.tips++;
}

int plat_resident_wait(void)
{
	CHECK(moved == (t.mode == MP_WIRELESS ? &room.path : NULL));
	if (t.pair) {
		CHECK(t.busy && t.run == 1 && !t.paused && g_ctl_game.on && !g_ctl_game.paused && t.waits < 6);
		return t.pair->wait[t.waits++].result;
	}
	CHECK(t.busy && t.run == 1 && t.pause == 1 && !t.paused && g_ctl_game.on);
	CHECK(t.waits < 3);
	t.waits++;
	/* No toast on a blank screen, in a pause, or over an alert. */
	t.picture = false;
	multiplayer_local_tick();
	t.picture = true;
	g_ctl_game.paused = true;
	multiplayer_local_tick();
	g_ctl_game.paused = false;
	g_nq.n = 1;
	multiplayer_local_tick();
	g_nq.n = 0;
	g_nq.busy_until = 200;
	multiplayer_local_tick();
	g_nq.busy_until = 0;
	if (t.resume && t.test == DS_EARLY_EXIT) return RES_EXIT;
	multiplayer_local_tick();
	multiplayer_local_tick();
	if (t.test == CORE_LOST) return RES_DEAD;
	if (t.waits == 1 || (t.waits == 2 && (t.test == POWER || t.test == CONTINUE || t.test == QUIT || t.test == DS_MENU)))
		return RES_PAUSED;
	return RES_EXIT;
}
const char *plat_resident_paused_for(void) { return t.pair ? t.pair->wait[t.waits - 1].why : ""; }
bool plat_resident_crashed(void) { return t.pair ? t.pair->crashed : t.test == CRASH_EXIT; }
bool plat_resident_stop_asked(void) { return t.stop != 0; }
void multiplayer_quick_clear(void) { t.cleared = true; }
void game_idle_say(const app *a) { t.idle = true; }
bool multiplayer_stream(app *a, const system_cfg *s, const game_entry *g, const char *core, zn_path *ready)
{
	CHECK(t.mode == MP_PHONE && t.paused && !strcmp(core, mp_system(s->tag)->core));
	t.setup++;
	return t.test != CANCEL;
}
bool zn_same_set(bool on) { CHECK(t.mode == MP_TURNS && on && t.paused); t.setup++; return true; }
bool zn_usb_set(bool on) { CHECK(t.mode == MP_USB && on && t.paused); t.setup++; return true; }
void zn_game_over(void) { t.end++; }
void zn_browser_stop(void) { CHECK(t.end); t.released++; }
bool plat_guests(void) { return true; }
int plat_usb_pad(void) { return t.test == NO_PAD ? 0 : 1; }
const char *game_folder(const system_cfg *s, const game_entry *g) { return s->tag; }
const char *game_roms_root(const system_cfg *s, const game_entry *g) { return "/fake/Roms"; }

void dlq_game(bool on) { t.busy = on; }
void bgm_hold(unsigned why, bool on) { t.held = on; }
void aout_before_launch(void) {}
void aout_on_shelf(void) {}
bool aout_game_quiet(bool playing) { return false; }
void mp4_poll(void) {}
bool mp4c_playing(void) { return false; }
void screen_shader_apply(void) {}
void present_ground(app *a) {}
void plat_input_flush(void) {}
void plat_input_poll(in_state *in)
{
	if (t.pair) {
		const char key = t.pair->keys[t.input++];
		CHECK(key && t.paused);
		if (key == 's') t.now += 1000;
		if (key == 'l') {
			CHECK(write(t.wire, "AWAY 120\n", 9) == 9);
			t.lost_at = t.now;
		}
		if (key == 'r') CHECK(write(t.wire, "BACK\n", 5) == 5);
		if (key == 'm' || key == 'n') t.other_menu = key == 'm';
		memset(in, 0, sizeof *in);
		in->pressed[IN_MENU] = key == 'M';
		in->pressed[IN_BACK] = key == 'B';
		in->pressed[IN_ACCEPT] = key == 'A';
		in->pressed[IN_X] = key == 'X';
		in->pressed[IN_POWER] = key == 'P';
		in->pressed[IN_DOWN] = key == 'v';
	} else if (t.test == POWER) in->pressed[IN_POWER] = true;
	else if (t.test == CONTINUE || t.test == DS_MENU) in->pressed[IN_BACK] = t.input++ != 0;
	else if (t.test == QUIT) in->pressed[IN_X] = true;
	else CHECK(false);
}
void plat_note_power_pressed(void) { t.power = true; }
bool plat_run_power_pressed(void) { return t.power; }
void power_off(app *a) { CHECK(!t.busy && t.end && access(t.dir, F_OK) != 0); t.off = true; }
void hometoast_sentences(toastart_id art, toast_tone tone, const char *body, bool quiet) { t.body = body; t.tone = tone; t.quiet = quiet; t.errors++; }
void hometoast_about(toastart_id art, toast_tone tone, const char *about, const char *body, bool quiet) { CHECK(!strcmp(about, "Kart")); t.about = true; t.body = body; t.tone = tone; t.quiet = quiet; t.errors++; }
bool idle_due(app *a) { return false; }
bool g_tiles_hints = true;
void ask_guard_start(app *a, usbpower_guard *g) { CHECK(t.pair && t.paused); }
void ask_settle(app *a, usbpower_guard *g) { g_tiles_hints = false; }
void levels_game_paused(bool on) { t.paused = on; }
int levels_boost(int kind) { return 0; }
bool levels_keys(in_state *in, int where) { CHECK(moved == (t.mode == MP_WIRELESS ? &room.path : NULL)); t.levels++; return false; }
void lid_game_held(bool on) {}
bool plat_lid_shut(void) { return false; }
bool plat_muted(void) { return false; }
bool plat_speaker_quiet_on(void) { return false; }
int plat_volume_get(void) { return 2; }
int plat_brightness_get(void) { return 3; }
void uisound_release(void) {}
void ui_sounds_follow(void) {}
int panel_open(void) { return 1; }
void panel_close(app *a, int lv, bool cut) {}
int snap_shown(void) { return 1; }
static menu_snap snap;
menu_snap *g_snap = &snap;
bool panel_frame(app *a, int lv, float *scrim) { *scrim = 1; return true; }
bool tick_theme(app *a) { multiplayer_match_tick(); return true; }
void paused_backdrop(app *a, SDL_Texture *bg, float k) {}
SDL_Texture *load_paused(SDL_Renderer *r) { return NULL; }
void SDL_DestroyTexture(SDL_Texture *t) { CHECK(false); }
void plat_draw_osd(SDL_Renderer *r) {}
void plat_present(void) {}
void ui_frame_rest(Uint32 ms) {}

/* The in-game menu, as far as a match sees it: a pass a look at the keys, B,
 * MENU and A on Continue go on, A on the row under it and X quit, POWER ends
 * the game, and it closes by itself as soon as the match is over. Its own
 * rows are tools/menu-check.c's and tools/zypernet/match-desk.py's. */
void gm_quit(void) { plat_resident_line("STOP"); }
void game_go_on(app *a, SDL_Texture *bg) { plat_resident_line("RESUME"); }
void game_menu(app *a)
{
	int row = 0;

	match_is(a);
	CHECK(t.paused && g_ctl_game.paused && !t.stop && !g_ctl_close_menu);
	memset(&a->in, 0, sizeof a->in);
	for (;;) {
		t.menus++;
		tick_theme(a);
		if (g_ctl_close_menu) { CHECK(g_menu_closing); return; }
		plat_input_poll(&a->in);
		t.levels++;
		if (a->in.pressed[IN_POWER]) { plat_note_power_pressed(); gm_quit(); return; }
		if (a->in.pressed[IN_DOWN]) row++;
		if (a->in.pressed[IN_X] || (a->in.pressed[IN_ACCEPT] && row)) { gm_quit(); return; }
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_MENU] || a->in.pressed[IN_ACCEPT]) { game_go_on(a, NULL); return; }
	}
}
/* Each of these goes back to the game by itself */
static void opened(app *a, const char *what)
{
	match_is(a);
	CHECK(t.paused && g_ctl_game.paused && strlen(t.opened) + strlen(what) + 2 < sizeof t.opened);
	strcat(strcat(t.opened, *t.opened ? " " : ""), what);
	game_go_on(a, NULL);
}
/* The cable of a Game Boy's copy: its own rows are tools/zypernet/link-desk.py's */
bool linked_copy(app *a, SDL_Texture *bg, mp_room *r, const char *dir)
{
	match_is(a);
	CHECK(r == &room && !strcmp(dir, t.dir) && t.paused && t.waits == 1 && !t.unlinked);
	strcpy(t.opened, "cable");
	return !t.pair->alone;
}
bool linked_holds(const char *why) { return !strncmp(why, "link", 4); }
void linked_hold(app *a, const char *why) { opened(a, !why[4] ? "held" : why[4] == 'w' ? "waits" : "lost"); }
void linked_tick(void) {}
bool linked_left(void) { return t.pair && t.pair->left && strstr(t.opened, "lost"); }
void linked_end(app *a) { CHECK(t.pair && t.system->cable && !t.paused); t.unlinked++; }
static bool by_power;
void mk_lock_by_power(void) { by_power = true; }
void game_sheet(app *a) { opened(a, "quick"); }
void game_lid(app *a) { opened(a, "lid"); }
void game_lock(app *a) { opened(a, by_power ? "power" : "lock"); by_power = false; }

static void exercise(const char *tag, mp_local_mode mode, enum scenario test)
{
	static app a;
	system_cfg s = {0};
	game_entry g = {0};
	a.running = true;
	memset(&t, 0, sizeof t);
	t.test = test;
	t.mode = mode;
	snprintf(s.tag, sizeof s.tag, "%s", tag);
	snprintf(g.file, sizeof g.file, "test.%s", mp_system(tag)->ext);
	a.sys.systems[0] = s;
	t.game = &g;
	bool supported = mode != MP_TURNS || !strcmp(tag, "NES") || !strcmp(tag, "SFC");
	bool sent = supported && test != NO_PAD && test != NO_SUPPORT;
	bool running = sent && test != SEND_FAIL;
	bool played = running && test != CANCEL && test != CORE_LOST;
	CHECK(multiplayer_local(&a, &s, &g, mode, NULL) == played);
	CHECK(t.run == sent && t.pause == running && t.end == running && t.released == running);
	CHECK(!t.busy && !t.held && !t.paused && !g_ctl_game.on && !match_playing() && !g_game_dual && t.looked == running);
	CHECK(t.resume == (test == CONTINUE ? 2 : played));
	CHECK(t.stop == (test == CANCEL || test == POWER || test == QUIT));
	CHECK(t.off == (test == POWER));
	CHECK(!t.dir[0] || access(t.dir, F_OK) != 0);
	CHECK(t.errors == ((!played && test != CANCEL) || test == CRASH_EXIT));
	CHECK(t.quiet == (t.errors != 0));
	if (test == SEND_FAIL) CHECK(!t.keys[0]);
	if (test == CONTINUE) CHECK(t.menus == 2);
	CHECK(!t.tips);
}

#define START { RES_PAUSED, "" }
#define END   { RES_EXIT, "" }
static const pair_case pairs[] = {
	{ "played", { START, END }, "", NULL, .sent = "PAUSE RESUME" },
	{ "MENU, B", { START, { RES_PAUSED, "" }, END }, ".B", NULL, .sent = "PAUSE RESUME RESUME", .menus = 2 },
	{ "MENU, Continue", { START, { RES_PAUSED, "" }, END }, ".A", NULL, .sent = "PAUSE RESUME RESUME", .menus = 2 },
	{ "MENU, MENU", { START, { RES_PAUSED, "" }, END }, ".M", NULL, .sent = "PAUSE RESUME RESUME", .menus = 2 },
	{ "MENU, Quit's row", { START, { RES_PAUSED, "" }, END }, "..vA", NULL, .sent = "PAUSE RESUME STOP", .menus = 4 },
	{ "MENU, X", { START, { RES_PAUSED, "" }, END }, ".X", NULL, .sent = "PAUSE RESUME STOP", .menus = 2 },
	{ "MENU, POWER", { START, { RES_PAUSED, "" }, END }, ".P", NULL, .sent = "PAUSE RESUME STOP", .menus = 2 },
	/* MENU with START held, and what else pauses a game */
	{ "MENU+START", { START, { RES_PAUSED, "quit" }, END }, "", NULL, .sent = "PAUSE RESUME STOP" },
	{ "MENU+SELECT, the locks and the lid",
	  { START, { RES_PAUSED, "quick" }, { RES_PAUSED, "lock" }, { RES_PAUSED, "power" }, { RES_PAUSED, "lid" }, END }, "", NULL,
	  .sent = "PAUSE RESUME RESUME RESUME RESUME RESUME", .opened = "quick lock power lid" },
	/* The other one's menu: held, its levels answering, until it goes on */
	{ "held", { START, { RES_PAUSED, "link" }, END }, "....b", NULL, .sent = "PAUSE RESUME RESUME", .held = 3 },
	{ "held, MENU, Resume", { START, { RES_PAUSED, "link" }, { RES_PAUSED, "link" }, END }, "..M.B.b", NULL,
	  .sent = "PAUSE RESUME PAUSE RESUME RESUME", .menus = 2, .held = 2 },
	{ "held, MENU, Quit", { START, { RES_PAUSED, "link" }, END }, ".M.X", NULL,
	  .sent = "PAUSE RESUME PAUSE STOP", .menus = 2, .held = 1 },
	{ "held, X", { START, { RES_PAUSED, "link" }, END }, "..X", NULL, .sent = "PAUSE RESUME STOP", .held = 2 },
	{ "held, POWER", { START, { RES_PAUSED, "link" }, END }, ".P", NULL, .sent = "PAUSE RESUME STOP", .held = 1 },
	/* The link breaks: that page goes with the game, and never through the other
	 * one's, unless that player's menu is open */
	{ "lost, back", { START, { RES_PAUSED, "link" }, END }, "lss.r..b", NULL, .sent = "PAUSE RESUME RESUME", .away = 4 },
	{ "lost, back with the menu open there", { START, { RES_PAUSED, "link" }, END }, "lss.r.m.n.b", NULL,
	  .sent = "PAUSE RESUME RESUME", .away = 4, .held = 3 },
	{ "lost under the other one's menu", { START, { RES_PAUSED, "link" }, END }, "m.lss.r.b", NULL,
	  .sent = "PAUSE RESUME RESUME", .away = 2, .held = 5 },
	{ "lost, X", { START, { RES_PAUSED, "link" }, END }, "lss.X", NULL, .sent = "PAUSE RESUME STOP", .away = 2 },
	{ "lost, MENU, Resume, back", { START, { RES_PAUSED, "link" }, { RES_PAUSED, "link" }, END }, "lss.M.B.r.b", NULL,
	  .sent = "PAUSE RESUME PAUSE RESUME RESUME", .menus = 2, .away = 4 },
	{ "lost, and nobody came", { START, { RES_PAUSED, "link" }, END }, "lss..o", NULL, .lost = true,
	  .sent = "PAUSE RESUME", .said = S_LINK_SAID_LOST, .away = 2 },
	/* Under two seconds: nothing of it shows, and no button is for a page that is not there */
	{ "lost for a moment", { START, { RES_PAUSED, "link" }, END }, "lXsr.b", NULL, .sent = "PAUSE RESUME RESUME" },
	/* The other one leaves, under each panel: no press is waited for, and
	 * nothing is said to a Diatom whose game is over */
	{ "gone in play", { START, END }, "", NULL, .lost = true, .sent = "PAUSE RESUME", .said = S_LINK_SAID_LOST },
	{ "left in play", { START, END }, "", NULL, .lost = true, .left = true, .sent = "PAUSE RESUME", .said = S_MULTIPLAYER_CLOSED },
	{ "left while held", { START, { RES_PAUSED, "link" }, END }, "..o", NULL, .lost = true, .left = true,
	  .sent = "PAUSE RESUME", .said = S_MULTIPLAYER_CLOSED, .held = 1 },
	{ "both left", { START, END }, "", NULL, .left = true, .sent = "PAUSE RESUME" },
	{ "gone under the menu", { START, { RES_PAUSED, "" }, END }, "..o", NULL, .lost = true,
	  .sent = "PAUSE RESUME", .said = S_LINK_SAID_LOST, .menus = 3 },
	{ "gone while held", { START, { RES_PAUSED, "link" }, END }, "..o", NULL, .lost = true,
	  .sent = "PAUSE RESUME", .said = S_LINK_SAID_LOST, .held = 1 },
	{ "apart", { START, END }, "", NULL, .differs = true, .sent = "PAUSE RESUME", .said = S_MULTIPLAYER_SYNC },
	{ "a crash", { START, END }, "", NULL, .crashed = true, .sent = "PAUSE RESUME", .said = S_MULTIPLAYER_SAID_CONTENT },
	/* No match came of it */
	{ "another core", { { RES_DEAD, "" } }, "", "differs", .sent = "PAUSE", .said = S_MULTIPLAYER_SAID_CORE },
	{ "gone before it", { { RES_DEAD, "" } }, "", "linklost", .sent = "PAUSE", .said = S_LINK_SAID_LOST },
	{ "the other one left before it", { { RES_DEAD, "" } }, "", "linklost", .left = true, .sent = "PAUSE", .said = S_MULTIPLAYER_CLOSED },
	{ "left before it", { { RES_DEAD, "" } }, "", "left", .sent = "PAUSE" },
	{ "a core that does not load", { { RES_DEAD, "" } }, "", "core_load", .sent = "PAUSE", .said = S_MULTIPLAYER_SAID_CONTENT },
};

/* A DS's radio says no menu: a good link where the other game stands for a second */
static const pair_case radios[] = {
	{ "lost, back with the menu open there", { START, { RES_PAUSED, "link" }, END }, "lss.r.s.b", NULL,
	  .sent = "PAUSE RESUME RESUME", .away = 4, .held = 1 },
	{ "lost for a moment, the menu open there", { START, { RES_PAUSED, "link" }, END }, "ls.r.s.b", NULL,
	  .sent = "PAUSE RESUME RESUME", .held = 1 },
};

/* A guest's copy of the host's Game Boy game: what the cable does is in it, and
 * the rest is as in every match */
static const pair_case copies[] = {
	{ "played", { START, END }, "", NULL, .sent = "PAUSE RESUME", .opened = "cable" },
	{ "no cable", { START, END }, "", NULL, .alone = true, .sent = "PAUSE STOP", .opened = "cable" },
	{ "waits, then held", { START, { RES_PAUSED, "linkwait" }, { RES_PAUSED, "link" }, END }, "", NULL,
	  .sent = "PAUSE RESUME RESUME RESUME", .opened = "cable waits held" },
	{ "held, then the other one gone", { START, { RES_PAUSED, "link" }, { RES_PAUSED, "linklost" }, END }, "", NULL,
	  .sent = "PAUSE RESUME RESUME RESUME", .opened = "cable held lost" },
	{ "the other one left", { START, { RES_PAUSED, "linklost" }, END }, "", NULL, .left = true,
	  .sent = "PAUSE RESUME RESUME", .said = S_MULTIPLAYER_CLOSED, .opened = "cable lost" },
	{ "MENU, B", { START, { RES_PAUSED, "" }, END }, ".B", NULL, .sent = "PAUSE RESUME RESUME", .menus = 2, .opened = "cable" },
	{ "MENU, X", { START, { RES_PAUSED, "" }, END }, ".X", NULL, .sent = "PAUSE RESUME STOP", .menus = 2, .opened = "cable" },
	{ "MENU, POWER", { START, { RES_PAUSED, "" }, END }, ".P", NULL, .sent = "PAUSE RESUME STOP", .menus = 2, .opened = "cable" },
	{ "MENU+START", { START, { RES_PAUSED, "quit" }, END }, "", NULL, .sent = "PAUSE RESUME STOP", .opened = "cable" },
	{ "a crash", { START, END }, "", NULL, .crashed = true, .sent = "PAUSE RESUME", .said = S_MULTIPLAYER_SAID_CONTENT, .opened = "cable" },
	{ "a core that does not load", { { RES_DEAD, "" } }, "", "core_load", .sent = "PAUSE", .said = S_MULTIPLAYER_SAID_CONTENT },
};

static bool by_phone;
/* `whose`: whose game a guest plays, as the session has it */
static void with_another_of(const pair_case *c, const char *tag, bool host, bool away, int whose)
{
	static app a;
	static const game_entry own = { .file = "Kart v1.1.zip" };
	const bool saves = !strcmp(tag, "NDS") && whose != MP_COPY;

	room = (mp_room){ .session = { .stage = MP_READY, .host = host, .phone = by_phone, .own = whose,
	                               .profile = mp_system(tag), .dir = "/tmp/zn-test", .fd = -1, .link = -1 } };
	int says[2];
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, says) && !fcntl(says[0], F_SETFL, O_NONBLOCK));
	CHECK(write(says[1], "BACK\n", 5) == 5);
	if (c->left) CHECK(write(says[1], "LEFT\n", 5) == 5);
	room.session.fd = says[0];
	room.session.known = true;
	a.running = true;
	memset(&t, 0, sizeof t);
	t.pair = c;
	t.wire = says[1];
	/* A page's is not said to go on: it has no wait yet (carry.h) */
	while (!by_phone && !room.session.carried) mp_poll(&room.session);
	t.now = 5000;                                   /* the two began that long ago */
	t.system = room.session.profile;
	t.mode = MP_WIRELESS;
	t.host = host;
	t.away = away;
	/* A guest's own game under the page that joined is no game of the match,
	 * but for a DS's, which each player has */
	t.game = host || saves ? &own : NULL;
	t.save = saves ? OWN_SAVE : NO_SAVE;
	snprintf(a.sys.systems[0].tag, sizeof a.sys.systems[0].tag, "%s", tag);
	const bool played = multiplayer_wireless(&a, &room, &own);
	const bool ok = played == !(c->error || c->alone) && !strcmp(t.sent, c->sent) && !strcmp(t.opened, c->opened ? c->opened : "") && !c->keys[t.input + (c->keys[t.input] == 'b' || c->keys[t.input] == 'o')] &&
	                t.menus == c->menus && t.helds == c->held && t.aways == c->away && g_tiles_hints && t.errors == (c->said != 0) && !t.quiet &&
	                (!c->said || (t.body == T(c->said) &&
	                              t.tone == (c->said == S_MULTIPLAYER_CLOSED ? TOAST_PLAIN : TOAST_FAILED)));
	if (!ok)
		fprintf(stderr, "%s, %s, seat %d: played %d, sent \"%s\", menus %d, held %d, away %d, said \"%s\"\n",
		        c->name, tag, host ? 0 : 1, played, t.sent, t.menus, t.helds, t.aways, t.body ? t.body : "");
	CHECK(ok);
	/* Each look at the keys is a look at the levels, and everything that the
	 * game took is given back */
	CHECK(t.levels == t.input && !t.setup && !t.end && !t.released && !t.off && !t.tips);
	CHECK(t.looked && !t.lent && !match_playing() && !g_game_dual && !g_ctl_close_menu && !g_menu_closing);
	CHECK(t.unlinked == (t.system->cable != NULL));
	CHECK(!moved && !t.busy && !t.held && !t.paused && !g_ctl_game.on && !g_ctl_game.paused);
	CHECK(*t.dir && access(t.dir, F_OK) != 0);
	/* What is done for the save: Sync is still before the game has it, and
	 * goes on only after it */
	CHECK(!strcmp(t.steps, !saves ? "" : played ? "import ask note hold still run play played sync recents"
	                                            : "import ask note hold still run played sync"));
	close(says[0]);
	close(says[1]);
}
static void with_another(const pair_case *c, const char *tag, bool host, bool away)
{
	with_another_of(c, tag, host, away, host ? MP_OWN : MP_COPY);
}

/* A DS's own save that cannot be played from: no match, and never one without
 * it. A card that did not take it is said after the match. */
static void own_save_cases(void)
{
	static const struct { int save; bool played; const str_id said; const char *steps; } cases[] = {
		{ OLD_RESIDENT, false, S_MULTIPLAYER_SAID_CORE, "" },
		{ NO_ANSWER, false, 0, "import ask" },
		{ SYNC_RUNS, false, S_LAUNCH_COULDNT_START, "import ask note hold still played sync" },
		{ SAVE_LOST, true, 0, "import ask note hold still run play played sync recents lost" },
	};
	static app a;
	static const game_entry own = { .file = "Kart v1.1.zip", .title = "Kart" };

	a.running = true;
	for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++)
		for (int host = 0; host < 2; host++) {
			room = (mp_room){ .session = { .stage = MP_READY, .host = host, .own = MP_OWN,
			                               .profile = mp_system("NDS"), .dir = "/tmp/zn-test", .fd = -1, .link = -1 } };
			memset(&t, 0, sizeof t);
			t.pair = &pairs[0];
			t.system = room.session.profile;
			t.mode = MP_WIRELESS;
			t.host = host;
			t.game = &own;
			t.save = cases[i].save;
			snprintf(a.sys.systems[0].tag, sizeof a.sys.systems[0].tag, "NDS");
			CHECK(multiplayer_wireless(&a, &room, &own) == cases[i].played && t.run == cases[i].played);
			CHECK(t.errors == (cases[i].said != 0) && (!cases[i].said || t.body == T(cases[i].said)) && !t.quiet);
			/* One sentence says no more than that, so the game's name is over it */
			CHECK(t.about == (cases[i].said == S_LAUNCH_COULDNT_START));
			CHECK(!strcmp(t.steps, cases[i].steps) && !match_playing() && !t.busy);
		}
}

static unsigned now(void) { return t.now; }

int main(void)
{
	mp_sys.now = now;
	static const char *const two[] = { "GBA", "NES", "SFC", "N64" }, *const linked[] = { "GB", "GBC" };
	for (unsigned i = 0; i < sizeof two / sizeof two[0]; i++)
		for (unsigned k = 0; k < sizeof pairs / sizeof pairs[0]; k++) {
			with_another(&pairs[k], two[i], true, false);
			with_another(&pairs[k], two[i], false, false);
			with_another(&pairs[k], two[i], false, true);
		}
	for (unsigned i = 0; i < sizeof linked / sizeof linked[0]; i++)
		for (unsigned k = 0; k < sizeof copies / sizeof copies[0]; k++)
			for (int away = 0; away < 2; away++)
				with_another(&copies[k], linked[i], false, away);
	/* A DS stands still for the other one's radio: the same panels */
	for (unsigned k = 0; k < sizeof pairs / sizeof pairs[0]; k++)
		if (!strchr(pairs[k].keys, 'm')) {
			with_another(&pairs[k], "NDS", true, false);
			with_another(&pairs[k], "NDS", false, false);
			with_another(&pairs[k], "NDS", false, true);
		}
	for (unsigned k = 0; k < sizeof radios / sizeof radios[0]; k++)
		with_another(&radios[k], "NDS", k, false);
	/* ...and each of them plays from their own save: the game under the page,
	 * or the one of the card that is the host's. However the match ends, Sync
	 * has the save back only after it. */
	for (unsigned k = 0; k < sizeof pairs / sizeof pairs[0]; k++) {
		with_another_of(&pairs[k], "NDS", true, false, MP_OWN);
		with_another_of(&pairs[k], "NDS", false, false, MP_OWN);
		with_another_of(&pairs[k], "NDS", false, false, 3);
	}
	own_save_cases();
	/* A phone's page is the second DS, and has no save. This player's is the
	 * same as against a handheld. */
	by_phone = true;
	with_another_of(&pairs[0], "NDS", true, false, MP_OWN);
	by_phone = false;
	static const char *const tags[] = { "GB", "GBC", "GBA", "NES", "SFC", "N64" };
	for (unsigned i = 0; i < sizeof tags / sizeof tags[0]; i++) {
		exercise(tags[i], MP_PHONE, OK);
		exercise(tags[i], MP_USB, OK);
		exercise(tags[i], MP_TURNS, OK);
	}
	exercise("GBA", MP_USB, NO_PAD);
	exercise("GBC", MP_PHONE, NO_SUPPORT);
	exercise("GB", MP_USB, SEND_FAIL);
	exercise("NES", MP_PHONE, CANCEL);
	exercise("SFC", MP_PHONE, CORE_LOST);
	exercise("GBC", MP_USB, CRASH_EXIT);
	exercise("GBA", MP_USB, POWER);
	exercise("NES", MP_TURNS, CONTINUE);
	exercise("SFC", MP_USB, QUIT);
	static app a;
	a.running = true;
	room = (mp_room){ .session = { .stage = MP_READY, .profile = mp_system("NDS"), .dir = "/tmp/zn-test" } };
	memset(&t, 0, sizeof t);
	t.mode = MP_WIRELESS;
	CHECK(multiplayer_wireless(&a, &room, NULL));
	CHECK(!t.setup && !t.errors && t.resume == 1 && t.waits == 2 && t.tips == 1);
	CHECK(!t.busy && !t.held && !g_ctl_game.on && access(t.dir, F_OK));
	memset(&t, 0, sizeof t);
	t.mode = MP_WIRELESS;
	room.session.host = t.host = true;
	t.test = DS_MENU;
	CHECK(multiplayer_wireless(&a, &room, NULL));
	CHECK(t.resume == 2 && !t.errors && !g_game_dual);
	CHECK(t.tips == 1 && t.menus == 2);
	memset(&t, 0, sizeof t);
	room.session.phone = room.session.host = t.host = true;
	t.mode = MP_WIRELESS;
	t.test = DS_EARLY_EXIT;
	CHECK(multiplayer_wireless(&a, &room, NULL) && !t.tips);
	/* A Diatom from before the match is no start at all */
	memset(&t, 0, sizeof t);
	t.mode = MP_WIRELESS;
	t.test = NO_SUPPORT;
	room.session.phone = false;
	room.session.profile = mp_system("NES");
	CHECK(!multiplayer_wireless(&a, &room, NULL) && !t.run && t.errors == 1 && t.body == T(S_MULTIPLAYER_SAID_CORE));
	exercise("NES", MP_PHONE, OK); /* no leftover tip from the DS */
	puts("zypernet local: ok");
	return 0;
}
