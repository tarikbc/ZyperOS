/* SPDX-License-Identifier: GPL-3.0-only */
/* The PlayStation's frameskip on "auto", in a built PCSX ReARMed core
 * (mk/pcsx-frameskip-check.sh, which mk/build-pcsx-rearmed.sh runs on the
 * core it builds).
 *
 * ZyperOS sets it (src/coreopts.c) so fast forward can leave out the drawing
 * of the frames it will not show: Diatom marks those through the audio
 * buffer status callback, and at 1x marks none (diatom/src/env.c). In the
 * core as upstream has it, "auto" lost pictures with none marked: one to each
 * write of the display address, so 30 or 20 a second from a game that writes
 * it every second or third vblank and draws every one.
 *
 * mk/patches/pcsx_rearmed-frameskip-auto.patch ends that.
 *
 * This boots a program it writes itself (tools/pcsx-frameskip-check-prog.c,
 * no game or BIOS needed), which draws at every vblank, and counts the
 * frames that brought a picture, not on a clock:
 *
 *   - none marked: "auto" brings as many as "disabled", whichever way the
 *     program shows them.
 *   - three in four marked, as fast forward does: a quarter as many, so the
 *     skipping still works.
 *
 * Each in a process of its own, as a game is. Exit 0 when all hold. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libretro.h"

#define WARM 60         /* the core's start and the program's */
#define RUNS 240

/* tools/pcsx-frameskip-check-prog.c, compiled */
static const uint32_t PROGRAM[] = {
	0x27BDFFD8, 0xAFBF0024, 0xAFBE0020, 0xAFB7001C, 0xAFB60018, 0xAFB50014, 0xAFB40010, 0xAFB3000C,
	0xAFB20008, 0xAFB10004, 0xAFB00000, 0x3C018001, 0x34220780, 0x8C420000, 0x34230784, 0x8C670000,
	0x34210788, 0x8C260000, 0x00000000, 0x40806000, 0x00000000, 0x3C011F80, 0x34231074, 0x3C0406C6,
	0x3C050704, 0x3C080800, 0xAC600000, 0x35030001, 0x34A80010, 0x34840260, 0x34251814, 0x3C090300,
	0x3C0A0500, 0xACA00000, 0xACA40000, 0xACA80000, 0xACA30000, 0xACAA0000, 0xACA90000, 0x3C030003,
	0x3C08E300, 0x3469BC00, 0x3C03E400, 0x346A013F, 0x342B1810, 0x3C03E100, 0x346C0400, 0x3C0DE600,
	0x342E1070, 0x240FFFFE, 0x3C013A10, 0x34382030, 0x3C010020, 0x34393040, 0x2410013F, 0x3C010040,
	0x34313020, 0x3C1200EF, 0x3653013F, 0x3C010010, 0x34342030, 0x0040A825, 0x00150B80, 0x00151C80,
	0x0061B023, 0x00150BC0, 0x00151CC0, 0x00610823, 0x3C03E500, 0x0023B825, 0x02C8F025, 0x02C90821,
	0x002AF825, 0x00C02025, 0xAD6C0000, 0xAD7E0000, 0xAD7F0000, 0xAD770000, 0x10E0000C, 0xAD6D0000,
	0x00E01825, 0xAD780000, 0xAD600000, 0xAD790000, 0xAD700000, 0xAD710000, 0xAD720000, 0x2463FFFF,
	0xAD740000, 0x1460FFF7, 0xAD730000, 0x8DC10000, 0x00000000, 0x30210001, 0x1020FFFC, 0x00000000,
	0x2484FFFF, 0x1480FFE8, 0xADCF0000, 0x3C010500, 0x02C10825, 0xACA10000, 0x0800003E, 0x02A2A826,
};

static const char *core, *dir, *skip;
static char exe[600];
static retro_audio_buffer_status_callback_t status;
static int pictures;

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = dir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:   return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:       *(bool *)data = true; return true;
	case RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK:
		status = data ? ((struct retro_audio_buffer_status_callback *)data)->callback : NULL;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;

		if (!strcmp(v->key, "pcsx_rearmed_frameskip_type"))       { v->value = skip; return true; }
		/* The core's own default, said here as Diatom says it */
		if (!strcmp(v->key, "pcsx_rearmed_frameskip_interval"))   { v->value = "3"; return true; }
		/* Off, so nothing here goes by time: with it, a picture not drawn
		 * yet at the vblank may be put off, more on a busy machine */
		if (!strcmp(v->key, "pcsx_rearmed_gpu_thread_rendering")) { v->value = "disabled"; return true; }
		if (!strcmp(v->key, "pcsx_rearmed_bios"))                 { v->value = "HLE"; return true; }
		/* The interpreter: a container may not map code */
		if (!strcmp(v->key, "pcsx_rearmed_drc"))                  { v->value = "disabled"; return true; }
		return false;
	}
	default: return false;
	}
}

static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)w; (void)h; (void)p; if (d) pictures++; }
static void audio1(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_(void) {}
static int16_t input(unsigned a, unsigned b, unsigned c, unsigned d) { (void)a; (void)b; (void)c; (void)d; return 0; }

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/* A PS-EXE: the header, then the program, loaded and started at 0x80010000,
 * with its three numbers at 0x80010780 */
static int write_exe(uint32_t two, uint32_t quads, uint32_t every)
{
	static uint8_t f[0x1000];
	FILE *o;
	size_t i;

	memcpy(f, "PS-X EXE", 8);
	put32(f + 0x10, 0x80010000);            /* pc0 */
	put32(f + 0x18, 0x80010000);            /* t_addr */
	put32(f + 0x1C, 0x800);                 /* t_size */
	put32(f + 0x30, 0x801FFF00);            /* s_addr */
	memcpy(f + 0x4C, "Sony Computer Entertainment Inc. for North America area", 55);
	for (i = 0; i < sizeof PROGRAM / 4; i++) {
		uint32_t w = PROGRAM[i];

		/* j and jal: a word address, from the program's start */
		put32(f + 0x800 + 4 * i, w >> 26 == 2 || w >> 26 == 3 ? w + (0x10000 >> 2) : w);
	}
	put32(f + 0x800 + 0x780, two);
	put32(f + 0x800 + 0x784, quads);
	put32(f + 0x800 + 0x788, every);
	o = fopen(exe, "wb");
	if (!o || fwrite(f, 1, sizeof f, o) != sizeof f) return -1;
	return fclose(o);
}

#define SYM(ret, name, args) ret (*name)args = (ret (*)args)dlsym(h, #name); \
	if (!name) { printf("  FAIL no %s in the core\n", #name); return -1; }

/* The frames of RUNS that brought a picture, one in `shown` not marked */
static int play(int shown)
{
	struct retro_game_info game;
	void *h = dlopen(core, RTLD_NOW);
	int i;

	if (!h) { printf("  FAIL dlopen: %s\n", dlerror()); return -1; }
	SYM(void, retro_set_environment, (retro_environment_t))
	SYM(void, retro_set_video_refresh, (retro_video_refresh_t))
	SYM(void, retro_set_audio_sample, (retro_audio_sample_t))
	SYM(void, retro_set_audio_sample_batch, (retro_audio_sample_batch_t))
	SYM(void, retro_set_input_poll, (retro_input_poll_t))
	SYM(void, retro_set_input_state, (retro_input_state_t))
	SYM(void, retro_init, (void))
	SYM(bool, retro_load_game, (const struct retro_game_info *))
	SYM(void, retro_run, (void))

	retro_set_environment(env);
	retro_set_video_refresh(video);
	retro_set_audio_sample(audio1);
	retro_set_audio_sample_batch(audio);
	retro_set_input_poll(poll_);
	retro_set_input_state(input);
	retro_init();
	memset(&game, 0, sizeof game);
	game.path = exe;
	if (!retro_load_game(&game)) { printf("  FAIL the core did not load the program\n"); return -1; }
	if (!strcmp(skip, "auto") && !status) { printf("  FAIL the core did not ask for the callback\n"); return -1; }
	for (i = 0; i < WARM + RUNS; i++) {
		const bool on = i % shown == shown - 1;

		if (i == WARM) pictures = 0;
		if (status) status(true, on ? 100 : 0, !on);
		retro_run();
	}
	return pictures;
}

/* play() in a process of its own */
static int in_child(const char *type, int shown)
{
	int p[2], n = -1;
	pid_t pid;

	fflush(stdout);
	if (pipe(p)) return -1;
	if (!(pid = fork())) {
		skip = type;
		n = play(shown);
		fflush(stdout);
		_exit(write(p[1], &n, sizeof n) != sizeof n);
	}
	close(p[1]);
	if (pid < 0 || read(p[0], &n, sizeof n) != sizeof n) n = -1;
	close(p[0]);
	if (pid > 0) waitpid(pid, NULL, 0);
	return n;
}

int main(int argc, char **argv)
{
	static const struct { uint32_t two, quads, every; const char *what; } P[] = {
		{ 0, 1, 2, "one buffer, the address every 2nd vblank" },
		{ 0, 1, 3, "one buffer, the address every 3rd vblank" },
		{ 0, 40, 1, "one buffer, the address every vblank" },
		{ 1, 40, 1, "two buffers" },
	};
	int bad = 0;
	size_t i;

	if (argc != 3) {
		fprintf(stderr, "usage: %s core.so workdir\n", argv[0]);
		return 2;
	}
	core = argv[1];
	dir = argv[2];
	snprintf(exe, sizeof exe, "%s/fsktest.exe", dir);
	printf("frameskip on auto, in %s: frames with a picture, of %d\n", core, RUNS);
	for (i = 0; i < sizeof P / sizeof P[0]; i++) {
		int off, on, ok;

		if (write_exe(P[i].two, P[i].quads, P[i].every)) { perror(exe); return 2; }
		off = in_child("disabled", 1);
		on = in_child("auto", 1);
		/* The program draws at each vblank: one lost at the edges at most */
		ok = off >= RUNS - 1 && on >= RUNS - 1;
		printf("  %s %s: disabled %d, auto %d\n", ok ? "ok  " : "FAIL", P[i].what, off, on);
		bad |= !ok;
	}
	{
		/* The last program, two buffers */
		int n = in_child("auto", 4), ok = n >= RUNS / 4 - 2 && n <= RUNS / 4 + 2;

		printf("  %s three frames in four marked, as fast forward does: auto %d\n", ok ? "ok  " : "FAIL", n);
		bad |= !ok;
	}
	printf(bad ? "FAILED\n" : "all ok\n");
	return bad;
}
