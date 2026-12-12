/* The Microphone hotkey's blow, heard by a DS game in a built DSperate core
 * (mk/dsperate-mic-check.sh, which mk/build-dsperate.sh runs on each core it
 * builds).
 *
 * A DS game reads its microphone through the touchscreen controller's AUX
 * channel; DSperate answers it from the samples dsperate-lr reads from the
 * frontend's libretro microphone, and with its middle, 0x800, silence, while
 * it has none. Diatom's microphone (diatom/src/mic.c, compiled in here as
 * Diatom compiles it) gives a frame of noise while the hotkey is held and no
 * samples otherwise. This loads the core as Diatom does, answers
 * GET_MICROPHONE_INTERFACE with Diatom's own interface, and boots a ROM it
 * writes itself (no game needed) whose ARM7 reads the AUX channel over and
 * over, as a game's sampling loop does, into a ring in main RAM
 * (tools/dsperate-mic-check.s). Then:
 *
 *   - the core opens the microphone once the game has read it, and turns
 *     it on (diatom_mic_listening);
 *   - with the hotkey let go, every sample the game reads is 0x800: silence;
 *   - held, the game's samples swing far both ways from the middle and take
 *     many values, frame after frame: a blow, loud and moving;
 *   - let go again, silence again, from the next frame;
 *   - the core closes the microphone as the game unloads.
 *
 * And what a held frame costs Diatom: the noise of one frame, timed, and a
 * frame of the core held and let go. Exit 0 when the five hold. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "libretro.h"
#include "mic.h"

#define RING_AT  0x100000u      /* 0x02100000, from the start of main RAM: the count */
#define RING_N   4096u          /* halfwords after it */
#define FRAMES   30
#define SILENCE  0x800u

static char sysdir[512], savedir[512];
static int fails;
static struct retro_microphone_interface g_mi;

static void core_log(enum retro_log_level l, const char *fmt, ...)
{
	va_list a;

	(void)l;
	va_start(a, fmt);
	printf("    core: ");
	vprintf(fmt, a);
	va_end(a);
}

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = sysdir; return true;
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:   *(const char **)data = savedir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:     return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:        return true;
	case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:      return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;

		/* the interpreter, as mk/dsperate-rtc-check.sh runs it: a
		 * container may not map code */
		if (!strcmp(v->key, "dsperate_jit")) { v->value = "disabled"; return true; }
		return false;
	}
	/* Diatom's answer, word for word (diatom/src/env.c) */
	case RETRO_ENVIRONMENT_GET_MICROPHONE_INTERFACE:
		return diatom_mic_interface(data);
	default: return false;
	}
}

static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)d; (void)w; (void)h; (void)p; }
static void audio1(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_(void) {}
static int16_t input(unsigned a, unsigned b, unsigned c, unsigned d) { (void)a; (void)b; (void)c; (void)d; return 0; }

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/* The ARM7's whole program (tools/dsperate-mic-check.s) */
static const uint32_t ARM7[] = {
	0xE3A00621, 0xE3A01000, 0xE5801000, 0xE59F207C, 0xE3A03C8A, 0xE3A04C82, 0xE59F8074, 0xE1C230B0,
	0xE3A050E4, 0xE5C25002, 0xE1D250B0, 0xE3150080, 0x1AFFFFFC, 0xE3A05000, 0xE5C25002, 0xE1D250B0,
	0xE3150080, 0x1AFFFFFC, 0xE5D26002, 0xE1C240B0, 0xE3A05000, 0xE5C25002, 0xE1D250B0, 0xE3150080,
	0x1AFFFFFC, 0xE5D27002, 0xE1A06286, 0xE18661A7, 0xE5901000, 0xE0019008, 0xE280A004, 0xE08AA089,
	0xE1CA60B0, 0xE2811001, 0xE5801000, 0xEAFFFFE2, 0x040001C0, 0x00000FFF,
};

/* A card: a header, the ARM9's one branch to itself at 0x8000 to main RAM,
 * the ARM7's program at 0x9000 to its WRAM, as tools/dsperate-state-check.c
 * lays one out */
static int write_rom(const char *path)
{
	static uint8_t rom[0xA000];
	FILE *f;
	size_t i;

	memcpy(rom, "ZYPEROS MIC ZMIC01", 18);
	put32(rom + 0x20, 0x8000);      put32(rom + 0x24, 0x02000000);
	put32(rom + 0x28, 0x02000000);  put32(rom + 0x2C, 4);
	put32(rom + 0x30, 0x9000);      put32(rom + 0x34, 0x037F8000);
	put32(rom + 0x38, 0x037F8000);  put32(rom + 0x3C, sizeof ARM7);
	put32(rom + 0x80, sizeof rom);  put32(rom + 0x84, 0x4000);
	put32(rom + 0x8000, 0xEAFFFFFE);   /* the ARM9: b . */
	for (i = 0; i < sizeof ARM7 / 4; i++) put32(rom + 0x9000 + 4 * i, ARM7[i]);
	f = fopen(path, "wb");
	if (!f || fwrite(rom, 1, sizeof rom, f) != sizeof rom) return -1;
	return fclose(f);
}

static double now_us(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

/* What the game read in one frame: the samples the ARM7 wrote since `from`
 * (the count before the frame), less the first: the ARM7 takes a sample
 * with its control byte and writes it two transfers later, so the first
 * one a frame writes may have been taken in the frame before */
typedef struct { unsigned n, lo, hi, values; } heard;

static heard frame_heard(const uint8_t *ram, uint32_t from)
{
	heard h = { 0, 0xFFF, 0, 0 };
	static uint8_t seen[4096];
	uint32_t to, i;

	memcpy(&to, ram + RING_AT, 4);
	from++;
	if (to - from > RING_N) from = to - RING_N;
	memset(seen, 0, sizeof seen);
	for (i = from; i < to; i++) {
		uint16_t v;

		memcpy(&v, ram + RING_AT + 4 + 2 * (i % RING_N), 2);
		v &= 0xFFF;
		if (v < h.lo) h.lo = v;
		if (v > h.hi) h.hi = v;
		if (!seen[v]) { seen[v] = 1; h.values++; }
	}
	h.n = to - from;
	return h;
}

int main(int argc, char **argv)
{
	char rom[512];
	void *dl;
	struct retro_game_info game;
	const uint8_t *ram;
	int i, quiet_ok = 0, blow_ok = 0, after_ok = 0;
	double us_held = 0, us_free = 0;

	if (argc != 3) {
		fprintf(stderr, "usage: %s core.so workdir\n", argv[0]);
		return 2;
	}
	snprintf(sysdir, sizeof sysdir, "%s/system", argv[2]);
	snprintf(savedir, sizeof savedir, "%s/saves", argv[2]);
	snprintf(rom, sizeof rom, "%s/mic.nds", argv[2]);
	mkdir(sysdir, 0755);   /* empty: FreeBIOS and a generated firmware */
	mkdir(savedir, 0755);
	if (write_rom(rom)) { perror(rom); return 2; }

	dl = dlopen(argv[1], RTLD_NOW);
	if (!dl) { printf("  FAIL dlopen: %s\n", dlerror()); return 1; }
#define SYM(ret, name, args) ret (*name)args = (ret (*)args)dlsym(dl, #name); \
	if (!name) { printf("  FAIL no %s in the core\n", #name); return 1; }
	SYM(void, retro_set_environment, (retro_environment_t))
	SYM(void, retro_set_video_refresh, (retro_video_refresh_t))
	SYM(void, retro_set_audio_sample, (retro_audio_sample_t))
	SYM(void, retro_set_audio_sample_batch, (retro_audio_sample_batch_t))
	SYM(void, retro_set_input_poll, (retro_input_poll_t))
	SYM(void, retro_set_input_state, (retro_input_state_t))
	SYM(void, retro_get_system_info, (struct retro_system_info *))
	SYM(void, retro_init, (void))
	SYM(bool, retro_load_game, (const struct retro_game_info *))
	SYM(void, retro_run, (void))
	SYM(void, retro_unload_game, (void))
	SYM(void *, retro_get_memory_data, (unsigned))

	retro_set_environment(env);
	retro_set_video_refresh(video);
	retro_set_audio_sample(audio1);
	retro_set_audio_sample_batch(audio);
	retro_set_input_poll(poll_);
	retro_set_input_state(input);
	retro_init();
	{
		struct retro_system_info si;

		retro_get_system_info(&si);
		printf("the Microphone hotkey in %s %s\n", si.library_name, si.library_version);
	}
	memset(&game, 0, sizeof game);
	game.path = rom;
	if (!retro_load_game(&game)) { printf("  FAIL the core did not load the ROM\n"); return 1; }
	ram = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
	if (!ram) { printf("  FAIL no main RAM from the core\n"); return 1; }

	/* Let go: the game reads, the core opens the microphone, silence */
	diatom_mic_hold(false);
	for (i = 0; i < FRAMES; i++) {
		uint32_t from;
		heard h;

		memcpy(&from, ram + RING_AT, 4);
		retro_run();
		h = frame_heard(ram, from);
		if (i >= 2 && h.n >= 100 && h.lo == SILENCE && h.hi == SILENCE) quiet_ok++;
	}
	if (diatom_mic_listening())
		printf("  ok   the core opened the microphone once the game read it, and turned it on\n");
	else {
		printf("  FAIL the core never opened the microphone (no GET_MICROPHONE_INTERFACE, or no read)\n");
		fails++;
	}
	if (quiet_ok == FRAMES - 2)
		printf("  ok   let go: every sample the game read is 0x800, silence (%d frames)\n", quiet_ok);
	else {
		printf("  FAIL let go: %d of %d frames all 0x800\n", quiet_ok, FRAMES - 2);
		fails++;
	}

	/* Held: a blow, loud and moving, every frame */
	{
		heard worst = { 0xFFFFFFFFu, 0, 0xFFF, 0xFFFFFFFFu };

		for (i = 0; i < FRAMES; i++) {
			uint32_t from;
			heard h;

			memcpy(&from, ram + RING_AT, 4);
			diatom_mic_hold(true);
			retro_run();
			h = frame_heard(ram, from);
			if (h.n >= 100 && h.lo + 0x400 <= SILENCE && h.hi >= SILENCE + 0x400 && h.values >= 64)
				blow_ok++;
			if (h.n < worst.n) worst.n = h.n;
			if (h.lo > worst.lo) worst.lo = h.lo;
			if (h.hi < worst.hi) worst.hi = h.hi;
			if (h.values < worst.values) worst.values = h.values;
		}
		if (blow_ok == FRAMES)
			printf("  ok   held: every frame the game read a blow, 0x%03x to 0x%03x at least, %u values or "
			       "more in %u samples or more\n", worst.lo, worst.hi, worst.values, worst.n);
		else {
			printf("  FAIL held: %d of %d frames a blow (the worst: %u samples, 0x%03x to 0x%03x, %u values)\n",
			       blow_ok, FRAMES, worst.n, worst.lo, worst.hi, worst.values);
			fails++;
		}
	}

	/* Let go again: silence from the next frame */
	for (i = 0; i < FRAMES; i++) {
		uint32_t from;
		heard h;

		memcpy(&from, ram + RING_AT, 4);
		diatom_mic_hold(false);
		retro_run();
		h = frame_heard(ram, from);
		if (h.n >= 100 && h.lo == SILENCE && h.hi == SILENCE) after_ok++;
	}
	if (after_ok == FRAMES)
		printf("  ok   let go again: silence from the next frame, %d frames\n", after_ok);
	else {
		printf("  FAIL let go again: %d of %d frames all 0x800\n", after_ok, FRAMES);
		fails++;
	}
	/* The core's frames held and let go, in turns of 30, ten of each, so
	 * neither has the warmer cache or the quieter machine */
	for (i = 0; i < 20 * FRAMES; i++) {
		const bool held = (i / FRAMES) % 2 == 0;
		double t;

		diatom_mic_hold(held);
		t = now_us();
		retro_run();
		t = now_us() - t;
		if (held) us_held += t;
		else us_free += t;
	}
	diatom_mic_hold(false);
	retro_unload_game();
	if (!diatom_mic_listening())
		printf("  ok   the core closed the microphone as the game unloaded\n");
	else {
		printf("  FAIL the microphone is still open after the game unloaded\n");
		fails++;
	}

	/* What a held frame costs: the noise of one frame, as the core reads
	 * it, 10000 times (here, not the handheld), and the core's frames */
	{
		static int16_t buf[2048];
		retro_microphone_params_t prm = { 48000 };
		retro_microphone_t *m;
		double t;
		int k, n = 0;

		g_mi.interface_version = RETRO_MICROPHONE_INTERFACE_VERSION;
		if (diatom_mic_interface(&g_mi) && (m = g_mi.open_mic(&prm)) && g_mi.set_mic_state(m, true)) {
			diatom_mic_hold(true);
			t = now_us();
			for (k = 0; k < 10000; k++) n += g_mi.read_mic(m, buf, 2048);
			t = now_us() - t;
			diatom_mic_hold(false);
			printf("  cost a held frame's noise: %.2f us for %d samples; let go: none, %d samples\n",
			       t / 10000, n / 10000, g_mi.read_mic(m, buf, 2048));
			g_mi.close_mic(m);
		}
		printf("  cost the core's frame (its interpreter, this ARM7 reading the microphone all frame long): "
		       "%.0f us held, %.0f us let go\n", us_held / (10 * FRAMES), us_free / (10 * FRAMES));
	}

	printf(fails ? "%d FAILED\n" : "all ok\n", fails);
	return fails != 0;
}
