/* SPDX-License-Identifier: GPL-3.0-only */
/* Developer Tools' Logs page (DESIGN.md 11.77): four sources, Left/Right
 * going round them: zyperos.log as it grows (the logs folder's, which
 * launch.sh writes), the kernel's log (dmesg), the crash reports in the
 * logs folder (A opens one), and the last restart ZyperOS made
 * (src/lastboot.h). Up/Down scroll a log, holding it where it is while new
 * lines come; at the end it follows them again. START saves the log pack,
 * the one File Transfer's Download logs makes, in the card's Developer
 * folder, beside Y's snapshots. */
#include "devtools_page.h"

#include "devmode.h"        /* DEVMODE_KEYS_DIR */
#include "devtools.h"       /* devtools_tail */
#include "hwreport.h"       /* hw_klog_text */
#include "lastboot.h"
#include "panel.h"
#include "uisound.h"
#include "xfer_screen.h"    /* xfer_logs_pack */

#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define LG_TEXT   (1 << 18)
#define LG_LINES  256
#define LG_CRASH  16

static const char *const SOURCE[] = { "zyperos.log", "dmesg", "Crashes", "Restart" };
#define LG_SOURCES ((int)(sizeof SOURCE / sizeof SOURCE[0]))

static struct {
	int      src;
	char     text[LG_TEXT];
	const char *line[LG_LINES];
	int      nline;
	int      back;                 /* lines scrolled back from the end */
	char     crash[LG_CRASH][96];
	int      ncrash, csel;
	bool     open;                 /* a crash report open */
	unsigned read_at;
	char     saved[160];           /* the pack's line */
} g_lg;

/* Whether the text shown reads from its top: the last restart's summary
 * and an open crash report, which do not grow */
static bool top_down(void) { return g_lg.src == 3 || g_lg.open; }

static void logs_dir(char *out, size_t n) { snprintf(out, n, "%s/logs", P_USERDATA); }

/* The text's last LG_LINES lines, cut where it ends */
static void lines_of(void)
{
	char *p = g_lg.text, *e = g_lg.text + strlen(g_lg.text);
	int total = 0;

	g_lg.nline = 0;
	while (p < e) {
		char *nl = strchr(p, '\n');

		if (nl) *nl = '\0';
		if (*p) {
			if (g_lg.nline == LG_LINES) memmove(g_lg.line, g_lg.line + 1, (LG_LINES - 1) * sizeof g_lg.line[0]);
			else g_lg.nline++;
			g_lg.line[g_lg.nline - 1] = p;
			total++;
		}
		if (!nl) break;
		p = nl + 1;
	}
	(void)total;
}

/* The file's last bytes, as many as the text holds, from a line's start
 * (devtools_tail: bounded by the buffer, always ended) */
static void tail(const char *path)
{
	devtools_tail(path, g_lg.text, sizeof g_lg.text);
}

static void crashes_read(void)
{
	char dir[512];
	DIR *d;
	struct dirent *e;

	logs_dir(dir, sizeof dir);
	g_lg.ncrash = 0;
	if (!(d = opendir(dir))) return;
	while ((e = readdir(d)) && g_lg.ncrash < LG_CRASH)
		if (!strncmp(e->d_name, "crash-", 6)) snprintf(g_lg.crash[g_lg.ncrash++], sizeof g_lg.crash[0], "%.95s", e->d_name);
	closedir(d);
	/* newest first: their names are their dates */
	{
		int i, j;
		char t[96];

		for (i = 0; i < g_lg.ncrash; i++)
			for (j = i + 1; j < g_lg.ncrash; j++)
				if (strcmp(g_lg.crash[i], g_lg.crash[j]) < 0) {
					memcpy(t, g_lg.crash[i], sizeof t);
					memcpy(g_lg.crash[i], g_lg.crash[j], sizeof t);
					memcpy(g_lg.crash[j], t, sizeof t);
				}
	}
}

static void read_src(void)
{
	char path[600];

	if (g_lg.src == 0) {
		logs_dir(path, sizeof path);
		strncat(path, "/zyperos.log", sizeof path - strlen(path) - 1);
		tail(path);
	} else if (g_lg.src == 1) {
		/* the kernel's ring as it is now; on a computer's shots, the
		 * stand-in tree's copy (dt_path) */
		if (!getenv("ZYPEROS_DEVTOOLS_ROOT") || dt_read_all("/kmsg.txt", g_lg.text, sizeof g_lg.text) < 0)
			hw_klog_text(g_lg.text, sizeof g_lg.text);
	} else if (g_lg.src == 2) {
		crashes_read();
		g_lg.text[0] = '\0';
		if (g_lg.open && g_lg.csel < g_lg.ncrash) {
			logs_dir(path, sizeof path);
			strncat(path, "/", sizeof path - strlen(path) - 1);
			strncat(path, g_lg.crash[g_lg.csel], sizeof path - strlen(path) - 1);
			tail(path);
		}
	} else {
		lastboot lb;
		char code[64];

		snprintf(path, sizeof path, "%s/%s", P_USERDATA, LASTBOOT_FILE);
		g_lg.text[0] = '\0';
		if (lastboot_read(path, &lb)) {
			/* the code first, then the summary in the room left
			 * (devtools_restart_text: nothing moved, nothing past the end) */
			lastboot_code(&lb, code, sizeof code);
			devtools_restart_text(code, path, g_lg.text, sizeof g_lg.text);
		} else {
			snprintf(g_lg.text, sizeof g_lg.text, "No restart ZyperOS made is kept (%s)\n", LASTBOOT_FILE);
		}
	}
	lines_of();
}

static void body(app *a, const SDL_Rect *r)
{
	const ds_theme *t = theme();
	TTF_Font *f = ui_font(UI_F_META);
	const int bottom = dt_content_bottom(r) - (g_lg.saved[0] ? DT_ROW_H : 0);
	SDL_Rect box = { r->x, r->y + DT_ROW_H + DS_GRID, r->w, 0 };
	int i, y;

	dt_tabs(a, r->x + DT_ROW_IN, r->y, SOURCE, LG_SOURCES, g_lg.src);
	box.h = bottom - box.y;
	if (g_lg.src == 2 && !g_lg.open) {
		dt_row rows[LG_CRASH];

		for (i = 0; i < g_lg.ncrash; i++) rows[i] = (dt_row){ g_lg.crash[i], "", false };
		if (!g_lg.ncrash) dt_line_draw(a, box.x + DT_ROW_IN, box.y, "No crash reports in the logs folder", t->text_soft, -1);
		else dt_list(a, &box, rows, g_lg.ncrash, g_lg.csel, 0);
	} else {
		/* the lines that fit, the last at the bottom; each cut to the
		 * width as a log's line is (the snapshot has it whole) */
		const int lh = ui_font_line(UI_F_META) + DS_GRID / 2, vis = box.h / lh;
		int end, start;

		/* a growing log from its end, held back `back` lines; a report
		 * (the restart, a crash) from its top, `back` lines down */
		if (top_down()) {
			start = g_lg.back;
			end = start + vis < g_lg.nline ? start + vis : g_lg.nline;
		} else {
			end = g_lg.nline - g_lg.back;
			start = end - vis;
		}
		if (start < 0) start = 0;
		/* a log's lines are cut to the row on purpose (the snapshot has
		 * them whole), so they are no screen's words cut (ui_fit_away) */
		ui_fit_away(true);
		for (i = start, y = box.y + (top_down() ? 0 : (vis - (end - start)) * lh); i < end; i++, y += lh) {
			char fit[200];

			ui_fit_text(f, g_lg.line[i], fit, sizeof fit, box.w - 2 * DT_ROW_IN);
			ui_text(a->r, f, fit, box.x + DT_ROW_IN, ui_line_y(UI_F_META, y), -1,
			        dt_col(strstr(g_lg.line[i], "rror") || strstr(g_lg.line[i], "FAIL") ? t->warning : t->text_soft));
		}
		ui_fit_away(false);
		if (g_lg.back && !top_down()) {
			char held[48];

			snprintf(held, sizeof held, "Held \xc2\xb7 %d below", g_lg.back);
			dt_line_draw(a, r->x + r->w - DT_ROW_IN, r->y, held, t->text_dim, 1);
		}
	}
	if (g_lg.saved[0]) dt_line_draw(a, r->x + DT_ROW_IN, bottom, g_lg.saved, t->accent_ink, -1);
	if (g_lg.src == 2 && !g_lg.open)
		dt_foot(a, r, (key_hint[]){ { "A", "Open" }, { "START", "Log Pack" }, { "Y", "Snapshot" },
		                            { "B", "Back" } }, 4);
	else
		dt_foot(a, r, (key_hint[]){ { "START", "Log Pack" }, { "Y", "Snapshot" }, { "L1/R1", "Page" },
		                            { "B", g_lg.open ? "Close" : "Back" } }, 4);
}

static void enter(void)
{
	g_lg.back = 0;
	g_lg.open = false;
	g_lg.csel = 0;
	g_lg.saved[0] = '\0';
	read_src();
	g_lg.read_at = plat_now_ms();
}

static void leave(void) { g_lg.open = false; }

/* START: the log pack, copied from /tmp into the card's Developer folder */
static void pack_save(void)
{
	char tmp[512], name[128], dir[512], out[700], buf[1 << 15];
	FILE *in, *o;
	size_t n;
	bool ok = false;

	snprintf(dir, sizeof dir, "%s/%s", P_CARD, DEVMODE_KEYS_DIR);
	if (!xfer_logs_pack(tmp, sizeof tmp, name, sizeof name) || (mkdir(dir, 0755) != 0 && errno != EEXIST)) {
		uisound_play(DS_SOUND_DENY);
		snprintf(g_lg.saved, sizeof g_lg.saved, "The log pack could not be made");
		return;
	}
	snprintf(out, sizeof out, "%s/%s", dir, name);
	if ((in = fopen(tmp, "rb"))) {
		if ((o = fopen(out, "wb"))) {
			ok = true;
			while ((n = fread(buf, 1, sizeof buf, in)) > 0)
				if (fwrite(buf, 1, n, o) != n) ok = false;
			if (fclose(o) != 0) ok = false;
		}
		fclose(in);
	}
	unlink(tmp);
	fprintf(stderr, "devtools: log pack %s%s\n", out, ok ? "" : ": not written");
	snprintf(g_lg.saved, sizeof g_lg.saved, ok ? "Saved %s/%s" : "Not saved: %s/%s", DEVMODE_KEYS_DIR, name);
	uisound_play(ok ? DS_SOUND_REWARD : DS_SOUND_DENY);
}

static void keys(app *a)
{
	const int dir = in_repeat(&a->in, IN_LEFT) ? -1 : in_repeat(&a->in, IN_RIGHT) ? 1 : 0;

	if (a->in.pressed[IN_START]) pack_save();
	if (dir && !g_lg.open) {
		g_lg.src = (g_lg.src + dir + LG_SOURCES) % LG_SOURCES;
		g_lg.back = 0;
		read_src();
		moved_sound(a, dir < 0 ? IN_LEFT : IN_RIGHT);
		return;
	}
	if (g_lg.src == 2 && !g_lg.open) {
		if (g_lg.ncrash && in_repeat(&a->in, IN_UP)) g_lg.csel = list_step_heard(a, IN_UP, g_lg.ncrash, g_lg.csel);
		if (g_lg.ncrash && in_repeat(&a->in, IN_DOWN)) g_lg.csel = list_step_heard(a, IN_DOWN, g_lg.ncrash, g_lg.csel);
		if (a->in.pressed[IN_ACCEPT]) {
			if (g_lg.ncrash) {
				g_lg.open = true;
				g_lg.back = 0;
				read_src();
				uisound_play(DS_SOUND_ACCEPT);
			} else {
				uisound_play(DS_SOUND_DENY);
			}
		}
		return;
	}
	/* A growing log: Up holds it back a line, Down brings it on, and at
	 * the end it follows again. A report: Down reads on, Up goes back */
	{
		const int up = in_repeat(&a->in, IN_UP), down = in_repeat(&a->in, IN_DOWN);
		const int more = top_down() ? down : up, less = top_down() ? up : down;

		if (more) {
			if (g_lg.back + 1 < g_lg.nline) { g_lg.back++; uisound_play(DS_SOUND_MOVE); }
			else uisound_play(DS_SOUND_EDGE);
		}
		if (less) {
			if (g_lg.back > 0) { g_lg.back--; uisound_play(DS_SOUND_MOVE); }
			else uisound_play(DS_SOUND_EDGE);
		}
	}
	if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
}

static bool back(app *a)
{
	(void)a;
	if (!g_lg.open) return false;
	g_lg.open = false;
	read_src();
	uisound_play(DS_SOUND_BACK);
	return true;
}

static void snap(FILE *f)
{
	int i;

	fprintf(f, "Source: %s\n\n", SOURCE[g_lg.src]);
	for (i = 0; i < g_lg.nline; i++) fprintf(f, "%s\n", g_lg.line[i]);
}

static void line(char *out, size_t n)
{
	crashes_read();
	snprintf(out, n, "%d Crash Report%s", g_lg.ncrash, g_lg.ncrash == 1 ? "" : "s");
}

/* A growing log followed, twice a second, held where Up put it */
static unsigned tick(unsigned now)
{
	if (now - g_lg.read_at >= DS_MS_DEV_READ && g_lg.src <= 1) {
		const int was = g_lg.nline;
		const char *last = was ? g_lg.line[was - 1] : NULL;
		char kept[200] = "";

		if (last) snprintf(kept, sizeof kept, "%s", last);
		read_src();
		/* held back: what came is counted under it, not scrolled past it */
		if (g_lg.back && kept[0]) {
			int i;

			for (i = g_lg.nline - 1; i >= 0 && strcmp(g_lg.line[i], kept); i--) ;
			if (i >= 0) g_lg.back += g_lg.nline - 1 - i - 0;
			if (g_lg.back >= g_lg.nline) g_lg.back = g_lg.nline - 1;
		}
		g_lg.read_at = now;
	}
	if (g_lg.src <= 1) redraw_at(g_lg.read_at + DS_MS_DEV_READ);
	return (unsigned)(g_lg.src * 4096 + g_lg.back * 16 + g_lg.csel * 2 + g_lg.open) * 131u + (unsigned)g_lg.nline +
	       (unsigned)strlen(g_lg.nline ? g_lg.line[g_lg.nline - 1] : "") + (unsigned)strlen(g_lg.saved);
}

static bool no_run(void) { return false; }

static bool shot(app *a, const char *what)
{
	if (strcmp(what, "logs") && strcmp(what, "logs-dmesg") && strcmp(what, "logs-restart")) return false;
	g_lg.src = !strcmp(what, "logs-dmesg") ? 1 : !strcmp(what, "logs-restart") ? 3 : 0;
	enter();
	dt_page_draw(a);
	return true;
}

const dt_page_ops devtools_logs_ops = {
	.enter = enter, .leave = leave, .keys = keys, .back = back, .body = body, .snap = snap,
	.line = line, .tick = tick, .wants_run = no_run, .run = NULL, .shot = shot,
};
