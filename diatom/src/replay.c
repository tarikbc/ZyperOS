/* SPDX-License-Identifier: GPL-3.0-only */
/* The pad of a test start written down, and given again.
 *
 * A test of speed compares two builds of a core, or two settings, in the
 * same place of a game. A game's own demo is one place; a person playing
 * twice is two. So the pad of one play is written down, frame by frame, and
 * every later start is given that pad: the game goes the same way each time,
 * however slowly a start runs, because a row belongs to a retro_run and not
 * to a time.
 *
 * Only a build made with REPLAY=1 has this file. It is for test starts that
 * a script makes; the launcher knows nothing of it, and nothing is kept
 * beside a game. Three names in the environment, each a file:
 *
 *   DIATOM_REPLAY_RECORD   the pad of this start is written there
 *   DIATOM_REPLAY_PLAY     this start's pad is read from there; the
 *                          handheld's own pad is not read by the game until
 *                          the rows end
 *   DIATOM_REPLAY_SUM      every 60 frames a line with running sums of what
 *                          the core gave: each picture the CPU drew, every
 *                          sound sample; two starts with the same pad are the
 *                          same game when their lines are equal
 *   DIATOM_REPLAY_SUM_RAM  with a value: the core's own memory is in the sum
 *                          line too. A picture the GPU drew is not read back,
 *                          so for such a core this is the sum that sees the
 *                          game. It costs time in the frame that sums.
 *
 * What is written is what the port said at a poll, before anything of
 * Diatom's (the map, turbo, the chords, the stick as a d-pad): so those act
 * on a replay as they did on the play. A row is written when the pad is not
 * what the row before says:
 *
 *   FRAME BUTTONS PRESSED STICKS LX LY RX RY DPADSTICK DX DY
 *
 * FRAME counts retro_run from the game's start, from 1. BUTTONS and PRESSED
 * are the port's bits in hex; PRESSED holds for its frame alone. STICKS and
 * DPADSTICK are 1 where the port has that answer.
 *
 * A start is the same start only if it begins the same way: the same core
 * and options, a fresh start both times or the same state loaded by the
 * same step. A core that reads a clock of the world is not repeated by
 * this. */
#include "replay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diatom_port.h"

struct row {
	long frame;
	uint32_t buttons, pressed;
	int sticks, lstick;
	int16_t axes[4], lx, ly;
};

static struct row *g_rows;         /* DIATOM_REPLAY_PLAY's, by frame */
static size_t g_rows_n, g_row_at;
static FILE *g_rec, *g_sum;
static struct row g_now, g_last;   /* this poll's, and the last row written */
static long g_frame;
static bool g_play, g_play_over, g_sum_ram;
static uint64_t g_video, g_audio;
static long g_pictures, g_gpu_pictures, g_samples;
static void *(*g_mem_data)(unsigned);
static size_t (*g_mem_size)(unsigned);

#define FNV_START 1469598103934665603ULL
static uint64_t fnv(uint64_t h, const void *data, size_t n)
{
	const uint8_t *p = data;

	while (n--) h = (h ^ *p++) * 1099511628211ULL;
	return h;
}

static void rows_read(const char *path)
{
	FILE *f = fopen(path, "r");
	char line[160];
	size_t cap = 0;

	g_rows_n = g_row_at = 0;
	if (!f) {
		fprintf(stderr, "replay: no %s; the handheld's own pad\n", path);
		return;
	}
	while (fgets(line, sizeof line, f)) {
		struct row r;
		int a[4], lx, ly;

		if (sscanf(line, "%ld %x %x %d %d %d %d %d %d %d %d", &r.frame, &r.buttons, &r.pressed,
		           &r.sticks, &a[0], &a[1], &a[2], &a[3], &r.lstick, &lx, &ly) != 11)
			continue;
		if (g_rows_n == cap) {
			struct row *more = realloc(g_rows, (cap = cap ? cap * 2 : 1024) * sizeof *more);

			if (!more) break;
			g_rows = more;
		}
		r.axes[0] = (int16_t)a[0]; r.axes[1] = (int16_t)a[1];
		r.axes[2] = (int16_t)a[2]; r.axes[3] = (int16_t)a[3];
		r.lx = (int16_t)lx; r.ly = (int16_t)ly;
		g_rows[g_rows_n++] = r;
	}
	fclose(f);
	fprintf(stderr, "replay: %zu rows of %s, to frame %ld\n", g_rows_n, path,
	        g_rows_n ? g_rows[g_rows_n - 1].frame : 0);
}

/* A game starts: its frames count from 1 again */
void diatom_replay_start(void *(*mem_data)(unsigned), size_t (*mem_size)(unsigned))
{
	const char *e;

	if (g_rec) fclose(g_rec);
	if (g_sum) fclose(g_sum);
	g_rec = g_sum = NULL;
	g_frame = 0;
	g_play = g_play_over = false;
	g_video = g_audio = FNV_START;
	g_pictures = g_gpu_pictures = g_samples = 0;
	memset(&g_now, 0, sizeof g_now);
	memset(&g_last, 0, sizeof g_last);
	g_mem_data = mem_data;
	g_mem_size = mem_size;

	if ((e = getenv("DIATOM_REPLAY_PLAY")) && *e) {
		rows_read(e);
		g_play = g_rows_n > 0;
	} else if ((e = getenv("DIATOM_REPLAY_RECORD")) && *e) {
		if (!(g_rec = fopen(e, "w"))) fprintf(stderr, "replay: cannot write %s\n", e);
	}
	if ((e = getenv("DIATOM_REPLAY_SUM")) && *e && !(g_sum = fopen(e, "w")))
		fprintf(stderr, "replay: cannot write %s\n", e);
	e = getenv("DIATOM_REPLAY_SUM_RAM");
	g_sum_ram = e && *e;
}

/* A retro_run begins. The sums of the frames before it, every 60 */
void diatom_replay_frame(void)
{
	if (g_sum && g_frame && g_frame % 60 == 0) {
		fprintf(g_sum, "frame %ld pictures %ld %016llx gpu %ld samples %ld %016llx", g_frame,
		        g_pictures, (unsigned long long)g_video, g_gpu_pictures,
		        g_samples, (unsigned long long)g_audio);
		if (g_sum_ram && g_mem_data && g_mem_size) {
			/* RETRO_MEMORY_SYSTEM_RAM */
			const void *ram = g_mem_data(2);
			const size_t n = g_mem_size(2);

			if (ram && n) fprintf(g_sum, " ram %zu %016llx", n, (unsigned long long)fnv(FNV_START, ram, n));
		}
		fputc('\n', g_sum);
		fflush(g_sum);
	}
	if (g_rec && g_frame % 60 == 0) fflush(g_rec);
	g_frame++;
}

void diatom_replay_poll(void)
{
	/* The port's own poll in a replay too: its events are taken, and what
	 * Diatom reads past this file (the level keys, the sleep key) is live */
	diatom_port_input_poll();

	if (g_play) {
		while (g_row_at + 1 < g_rows_n && g_rows[g_row_at + 1].frame <= g_frame) g_row_at++;
		if (g_rows[g_row_at].frame <= g_frame) {
			g_now = g_rows[g_row_at];
			if (g_now.frame != g_frame) g_now.pressed = 0;
		}
		/* The rows end 120 frames after the last one: the pad is the handheld's again */
		if (g_row_at + 1 == g_rows_n && g_frame > g_rows[g_row_at].frame + 120) {
			g_play = false;
			g_play_over = true;
			fprintf(stderr, "replay: over at frame %ld\n", g_frame);
		}
		if (g_play) return;
	}

	g_now.frame   = g_frame;
	g_now.buttons = diatom_port_input_state();
	g_now.pressed = diatom_port_input_pressed();
	g_now.sticks  = diatom_port_input_axes(g_now.axes);
	g_now.lstick  = diatom_port_input_lstick(&g_now.lx, &g_now.ly);
	if (!g_now.sticks) memset(g_now.axes, 0, sizeof g_now.axes);
	if (!g_now.lstick) g_now.lx = g_now.ly = 0;

	if (g_rec && g_frame > 0 &&
	    (g_now.pressed || g_now.buttons != g_last.buttons || g_now.sticks != g_last.sticks ||
	     g_now.lstick != g_last.lstick || memcmp(g_now.axes, g_last.axes, sizeof g_now.axes) ||
	     g_now.lx != g_last.lx || g_now.ly != g_last.ly || g_last.pressed)) {
		fprintf(g_rec, "%ld %x %x %d %d %d %d %d %d %d %d\n", g_now.frame, g_now.buttons, g_now.pressed,
		        g_now.sticks, g_now.axes[0], g_now.axes[1], g_now.axes[2], g_now.axes[3],
		        g_now.lstick, g_now.lx, g_now.ly);
		g_last = g_now;
	}
}

uint32_t diatom_replay_state(void)   { return g_now.buttons; }
uint32_t diatom_replay_pressed(void) { return g_now.pressed; }

bool diatom_replay_axes(int16_t axes[4])
{
	if (!g_now.sticks) return false;
	memcpy(axes, g_now.axes, sizeof g_now.axes);
	return true;
}

bool diatom_replay_lstick(int16_t *x, int16_t *y)
{
	if (!g_now.lstick) return false;
	*x = g_now.lx;
	*y = g_now.ly;
	return true;
}

/* A picture from the core: the CPU's is summed row by row (the pitch can be
 * wider than the picture), the GPU's (RETRO_HW_FRAME_BUFFER_VALID) counted */
void diatom_replay_video(const void *data, unsigned w, unsigned h, size_t pitch, unsigned bytes)
{
	unsigned y;

	if (!g_sum || !data) return;
	if (data == (const void *)-1) {
		g_gpu_pictures++;
		return;
	}
	g_pictures++;
	for (y = 0; y < h; y++)
		g_video = fnv(g_video, (const uint8_t *)data + (size_t)y * pitch, (size_t)w * bytes);
}

void diatom_replay_audio(const int16_t *data, size_t frames)
{
	if (!g_sum || !data) return;
	g_samples += (long)frames;
	g_audio = fnv(g_audio, data, frames * 2 * sizeof *data);
}
