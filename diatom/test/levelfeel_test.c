/* SPDX-License-Identifier: MPL-2.0 */
/* What a volume or brightness step in a game is felt and heard as
 * (ZyperOS's DESIGN.md 11.6, port/boost.h's boost_tap and boost_pops): the
 * level keys through src/levels.c and the game's sound through src/audio.c,
 * the port stubbed - its level positions, its keys by script, its motor
 * writing down each buzz, its sound writing down each frame pushed.
 *
 *   - The motor taps the moment a step lands on the top, and as the boost
 *     opens; never for a press while already at the top, nor while it
 *     charges, nor for a cell. The brightness the same.
 *   - Each volume step pops once, mixed into the game's own sound from the
 *     next push: the pop's samples added to the game's, on the sides Audio
 *     Channels gives, at the level reached, each boost cell 3 dB louder;
 *     none at 0, none for the brightness, none with no file (UI Sounds Off),
 *     and the game's sound untouched with none.
 *   - SETPOP's file: the launcher's sounds' WAV read whole, anything else
 *     refused, none for an empty path.
 *
 *   make check-levelfeel */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "diatom.h"
#include "eqdsp.h"
#include "levels.h"
#include "../port/boost.h"

static int fails;

static void ck(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

/* ---- the port, stubbed --------------------------------------------------- */

static uint64_t now_us = 1000000;
static int pos[DIATOM_LEVEL_COUNT] = { 10, 5 };
static const int POSITIONS[DIATOM_LEVEL_COUNT] = { 21, 12 };
static uint32_t keys;
static int buzzes;
static bool buzzing;

uint64_t diatom_port_now_us(void) { return now_us; }
void     diatom_port_sleep_us(double us) { (void)us; }
int      diatom_port_level_positions(diatom_level_kind kind) { return POSITIONS[kind]; }
int      diatom_port_level_read(diatom_level_kind kind) { return pos[kind]; }
void     diatom_port_level_write(diatom_level_kind kind, int p) { pos[kind] = p; }
uint32_t diatom_port_level_keys(void) { return keys; }
void     diatom_port_level_shown(diatom_level_kind kind, int p, int n) { (void)kind; (void)p; (void)n; }
static osdbar_look last_look;
void     diatom_port_level_look(const osdbar_look *look) { last_look = *look; }
void     diatom_port_level_lift(int lift) { (void)lift; }
int      diatom_port_level_boost_cells(void) { return 0; }
bool     diatom_port_level_plugged(void) { return false; }
void     diatom_port_level_invalidate(void) {}

void diatom_rumble_buzz(bool on)
{
	if (on && !buzzing) buzzes++;
	buzzing = on;
}

/* The sound the port was handed, stereo */
static int16_t out[48000 * 2];
static size_t out_n;

size_t diatom_port_audio_write(const int16_t *f, size_t n)
{
	if (out_n + n > sizeof out / sizeof out[0] / 2) n = sizeof out / sizeof out[0] / 2 - out_n;
	memcpy(out + out_n * 2, f, n * 2 * sizeof *f);
	out_n += n;
	return n;
}
size_t diatom_port_audio_queued(void) { return 0; }
bool diatom_port_audio_boost(int db) { (void)db; return false; }
bool diatom_port_audio_aside(const int16_t *m, size_t n, float l, float r) { (void)m; (void)n; (void)l; (void)r; return false; }

/* ---- the game ---------------------------------------------------------- */

#define FRAME_US 16667
#define CHUNK 800                    /* a frame's sound at 48 kHz */

/* The game's sound: a level held on both sides, silence for most checks so
 * whatever the port is handed past it is the pop; a level of its own to show
 * the pop is added to it. The resampler passes a held level as it is once
 * its window has filled (its every phase sums to one). */
static int16_t game[CHUNK * 2];
static int game_level;

static void game_at(int level)
{
	int i;

	game_level = level;
	for (i = 0; i < CHUNK * 2; i++) game[i] = (int16_t)level;
}

/* One frame: the level keys as held now, then the game's frame of sound
 * pushed (a 48 kHz core, so the resampler passes it on) */
static void frame(void)
{
	diatom_levels_frame();
	diatom_audio_push(game, CHUNK);
	now_us += FRAME_US;
}

/* A key pressed for 3 frames and let go, then `rest` frames */
static void press(uint32_t key, int rest)
{
	int i;

	keys = key;
	for (i = 0; i < 3; i++) frame();
	keys = 0;
	for (i = 0; i < rest; i++) frame();
}

/* What was handed to the port from here on */
static void listen(void) { out_n = 0; }

/* The pops in what the port was handed since listen(), on one side, over
 * `base` (the game's own there): a run of samples off it starts one, which
 * ends after 10 ms back on it; `peak` each one's loudest, `at` its start */
static int pops_in(size_t *at, int *peak, int max, bool right, int base)
{
	int n = 0, back = 0;
	size_t i;
	bool in = false;

	for (i = 0; i < out_n; i++) {
		const int d = out[i * 2 + right] - base, a = d < 0 ? -d : d;

		if (a > 0) {
			if (!in) {
				in = true;
				if (n < max) { at[n] = i; peak[n] = 0; }
				n++;
			}
			if (n <= max && a > peak[n - 1]) peak[n - 1] = a;
			back = 0;
		} else if (in && ++back >= 480) {
			in = false;
		}
	}
	return n;
}

static int wav_peak;

/* A WAV of the launcher's kind (mono, 16-bit, 48 kHz): a 30 ms ramp */
static void write_wav(const char *path, int frames)
{
	FILE *f = fopen(path, "wb");
	uint32_t v;
	int i;

	if (!f) return;
	fwrite("RIFF", 1, 4, f); v = 36 + frames * 2; fwrite(&v, 4, 1, f);
	fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
	{
		uint16_t fmt[2] = { 1, 1 };
		uint32_t rate[2] = { 48000, 96000 };
		uint16_t al[2] = { 2, 16 };

		fwrite(fmt, 2, 2, f); fwrite(rate, 4, 2, f); fwrite(al, 2, 2, f);
	}
	fwrite("data", 1, 4, f); v = frames * 2; fwrite(&v, 4, 1, f);
	wav_peak = 0;
	for (i = 0; i < frames; i++) {
		int16_t s = (int16_t)((i % 2 ? 1 : -1) * (100 + i));

		if (abs(s) > wav_peak) wav_peak = abs(s);
		fwrite(&s, 2, 1, f);
	}
	fclose(f);
}

int main(void)
{
	char wav[64], bad[64];
	size_t at[64];
	int peak[64], n, i;

	game_at(0);
	snprintf(wav, sizeof wav, "/tmp/levelfeel-%d.wav", (int)getpid());
	snprintf(bad, sizeof bad, "/tmp/levelfeel-%d.txt", (int)getpid());
	write_wav(wav, 1440);
	{
		FILE *f = fopen(bad, "w");

		if (f) { fputs("not a sound\n", f); fclose(f); }
	}

	printf("levelfeel: a step in a game, felt and heard\n");
	ck(diatom_audio_pop_file(wav) && diatom_audio_pop_frames() == 1440, "SETPOP's file read whole: 1440 frames");
	ck(!diatom_audio_pop_file(bad) && diatom_audio_pop_frames() == 0, "a file that is no WAV is refused, and none kept");
	ck(diatom_audio_pop_file("") && diatom_audio_pop_frames() == 0, "an empty path is none (UI Sounds Off), not a failure");
	diatom_audio_pop_file(wav);
	diatom_audio_configure(48000.0, 48000, 4096);

	/* the game's own sound, a level held: a step's pop is added to it */
	game_at(300);
	pos[DIATOM_LEVEL_VOLUME] = 5;
	diatom_levels_invalidate();
	for (i = 0; i < 4; i++) frame();
	listen();
	for (i = 0; i < 4; i++) frame();
	ck(pops_in(at, peak, 64, false, 300) == 0, "the game's sound handed on as it came, with no step");
	listen();
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	n = pops_in(at, peak, 64, false, 300);
	ck(n == 1 && peak[0] == wav_peak && at[0] % CHUNK == 0 && at[0] < 3 * CHUNK,
	   "a step: one pop, its samples added to the game's, from the start of a push");
	ck(pops_in(at, peak, 64, true, 300) == 1, "  ...on both sides in stereo");
	game_at(0);
	for (i = 0; i < 4; i++) frame();

	/* the volume step by step to the top */
	pos[DIATOM_LEVEL_VOLUME] = 17;
	diatom_levels_invalidate();
	frame();
	listen();
	buzzes = 0;
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	ck(pos[DIATOM_LEVEL_VOLUME] == 19 && buzzes == 0, "two steps under the top: no tap");
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	ck(pos[DIATOM_LEVEL_VOLUME] == 20 && buzzes == 1, "the step that lands on the top: one tap");
	n = pops_in(at, peak, 64, false, 0);
	ck(n == 3 && peak[0] == wav_peak && peak[2] == wav_peak, "three steps, three pops, each at its own level under the boost");

	/* at the top: presses charge with no tap and no pop; the third opens */
	listen();
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 5);
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 5);
	ck(buzzes == 1 && pops_in(at, peak, 64, false, 0) == 0, "two presses on the top: no tap, no pop");
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	ck(diatom_levels_boost(DIATOM_LEVEL_VOLUME) == 1 && buzzes == 2, "the third opens the boost: a tap");
	n = pops_in(at, peak, 64, false, 0);
	ck(n == 1 && abs(peak[0] - (int)lrintf(wav_peak * powf(10.0f, 3.0f / 20.0f))) <= 1,
	   "  ...and a pop 3 dB louder");
	listen();
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	n = pops_in(at, peak, 64, false, 0);
	ck(diatom_levels_boost(DIATOM_LEVEL_VOLUME) == 3 && buzzes == 2 && n == 2 &&
	   abs(peak[1] - (int)lrintf(wav_peak * powf(10.0f, 9.0f / 20.0f))) <= 1,
	   "two more cells: no tap, a pop each, the third cell's at +9 dB");

	/* all the way down: a pop each step, none at 0 */
	n = 0;
	for (i = 0; i < 3 + 20; i++) {
		listen();
		press(DIATOM_LEVEL_KEY_VOLUME_DOWN, 10);
		n += pops_in(at, peak, 64, false, 0);
	}
	ck(pos[DIATOM_LEVEL_VOLUME] == 0 && n == 3 + 19, "down through the cells and the steps: a pop each, none at 0");
	listen();
	press(DIATOM_LEVEL_KEY_VOLUME_DOWN, 10);
	ck(pops_in(at, peak, 64, false, 0) == 0, "a press at 0: none");

	diatom_levels_bluetooth(true);
	diatom_levels_set(DIATOM_LEVEL_VOLUME, 20, 21, 1);
	listen();
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	ck(diatom_levels_boost(DIATOM_LEVEL_VOLUME) == 2 &&
	   pops_in(at, peak, 64, false, 0) == 1 && peak[0] == wav_peak,
	   "Bluetooth: the red bar advances with no software boost on the pop");
	diatom_levels_set(DIATOM_LEVEL_VOLUME, 20, 21, 9);
	listen();
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 20);
	ck(diatom_levels_boost(DIATOM_LEVEL_VOLUME) == 10 && last_look.ncells == 6 &&
	   last_look.fill[2] == 1 && last_look.fill[3] == 0,
	   "Bluetooth: ten steps fill exactly three of six cells");
	diatom_levels_set(DIATOM_LEVEL_VOLUME, 20, 21, 20);
	listen();
	press(DIATOM_LEVEL_KEY_VOLUME_DOWN, 20);
	ck(diatom_levels_boost(DIATOM_LEVEL_VOLUME) == 19 && fabsf(last_look.fill[5] - 0.7f) < 0.001f &&
	   pops_in(at, peak, 64, false, 0) == 1 && peak[0] == wav_peak,
	   "Bluetooth: one step below full partially empties the sixth cell without gain");
	diatom_levels_bluetooth(false);
	ck(!diatom_levels_boost(DIATOM_LEVEL_VOLUME), "leaving the headset clears the game's twenty-step scale");
	diatom_levels_set(DIATOM_LEVEL_VOLUME, 0, 21, 0);

	/* the brightness: its top taps, it never pops */
	listen();
	buzzes = 0;
	pos[DIATOM_LEVEL_BRIGHTNESS] = 10;
	diatom_levels_invalidate();
	press(DIATOM_LEVEL_KEY_BRIGHTNESS_UP, 10);
	ck(pos[DIATOM_LEVEL_BRIGHTNESS] == 11 && buzzes == 1, "the brightness's step to its top: a tap");
	press(DIATOM_LEVEL_KEY_BRIGHTNESS_UP, 10);
	ck(buzzes == 1, "  ...a press while there: none");
	ck(pops_in(at, peak, 64, false, 0) == 0, "  ...and no pop for any of it");

	/* Audio Channels: Mono Left, the pop on the left alone */
	diatom_audio_channels(DIATOM_CHANNELS_LEFT);
	for (i = 0; i < 4; i++) frame();
	pos[DIATOM_LEVEL_VOLUME] = 10;
	diatom_levels_invalidate();
	frame();
	listen();
	press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	ck(pops_in(at, peak, 64, false, 0) == 1 && pops_in(at, peak, 64, true, 0) == 0,
	   "Mono Left: the pop on the left, the right silent");
	diatom_audio_channels(DIATOM_CHANNELS_STEREO);
	for (i = 0; i < 4; i++) frame();

	/* UI Sounds Off: no pop */
	diatom_audio_pop_file("");
	listen();
	for (i = 0; i < 3; i++) press(DIATOM_LEVEL_KEY_VOLUME_UP, 10);
	ck(pos[DIATOM_LEVEL_VOLUME] == 14 && pops_in(at, peak, 64, false, 0) == 0 && pops_in(at, peak, 64, true, 0) == 0,
	   "UI Sounds Off (no file): steps add nothing");

	unlink(wav);
	unlink(bad);
	if (fails) { printf("levelfeel: %d FAILED\n", fails); return 1; }
	printf("levelfeel: ok\n");
	return 0;
}
