/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-core-gpu-end: the order in which a game that drew with the GPU is
 * put down (diatom/src/core.c, diatom/src/hw.c). The core is told to unload
 * its game, then that the context is going, then to end, and all of it with
 * its context up; the port takes the context down last.
 *
 * ParallelN64 and Mupen64Plus-Next delete their GL programs, shaders and
 * textures in retro_deinit, where their emulation ends. With the context gone
 * before it, those deletes did nothing, and because the port's own context
 * shares its objects, each N64 game left them in the driver: 4 and 9 MB of an
 * R36S's 1 GB a start.
 *
 * Diatom's own two files, with a core made here and a port that only notes
 * what it is asked. Plain C, no device. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "../diatom/src/core.c"

static int failures;
#define CHECK(c, what) do { if (c) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); failures++; } } while (0)

/* What happened, a letter each: u the game unloaded, d the core told that its
 * context goes, e the core ended, x the context down. Small when the context
 * was up at that moment, capital when it was not. */
static char seq[16];
static bool context_up;

static void note(char what)
{
	size_t n = strlen(seq);

	if (n + 1 < sizeof seq) seq[n] = context_up ? what : (char)(what - 'a' + 'A');
}

/* The port */
static bool refuse;
bool diatom_port_gpu_begin(const diatom_gpu_spec *spec) { (void)spec; return context_up = !refuse; }
void diatom_port_gpu_end(void) { note('x'); context_up = false; }
uintptr_t diatom_port_gpu_target(void) { return 1; }
void *diatom_port_gpu_proc(const char *sym) { (void)sym; return NULL; }

/* The rest of Diatom, which this order does not need */
void diatom_cheevos_reset(void) {}
size_t diatom_cheevos_resolve(diatom_core *c) { (void)c; return 0; }
void diatom_env_pixfmt_begin(void) {}
void diatom_env_pixfmt_settle(diatom_core *c) { (void)c; }
void diatom_env_rotation_begin(void) {}
void diatom_env_set_game_info_ext(const struct retro_game_info_ext *ext) { (void)ext; }
void diatom_gbclock_note(const unsigned char *rom, size_t size) { (void)rom; (void)size; }
void diatom_loading_progress(double frac) { (void)frac; }
void diatom_loading_stage(loadpic_stage stage) { (void)stage; }
void diatom_mic_reset(void) {}
void diatom_options_forget(const void *owner) { (void)owner; }
void diatom_rumble_reset(void) {}
void diatom_sgb_apply(const unsigned char *rom, size_t size) { (void)rom; (void)size; }
bool diatom_zip_damaged(void) { return false; }
bool diatom_zip_is(const char *path) { (void)path; return false; }
bool diatom_zip_load(const char *path, void **out, size_t *out_len, char *name, size_t name_len)
{ (void)path; (void)out; (void)out_len; (void)name; (void)name_len; return false; }
void diatom_zip_on_progress(void (*fn)(double frac)) { (void)fn; }

/* The core */
static const char *library;
static void core_info(struct retro_system_info *si) { si->library_name = library; }
static void core_av(struct retro_system_av_info *av) { av->geometry.max_width = av->geometry.max_height = 64; }
static void core_unload(void) { note('u'); }
static void core_context_gone(void) { note('d'); }
static void core_end(void) { note('e'); }
static void core_run(void) {}

/* One game of the core called name, from its start on the GPU to its stop */
static void game(const char *name, bool gpu, const char *want, const char *what)
{
	struct retro_hw_render_callback cb = { .context_type = RETRO_HW_CONTEXT_OPENGLES3,
	                                       .version_major = 3, .context_destroy = core_context_gone };
	diatom_port_caps caps = { .gpu = true };
	diatom_core c = { .shipped = true, .initialized = true, .game_loaded = true,
	                  .get_system_info = core_info, .get_system_av_info = core_av,
	                  .unload_game = core_unload, .deinit = core_end, .run = core_run };
	char line[200];

	library = name;
	c.handle = dlopen(NULL, RTLD_NOW);
	memset(seq, 0, sizeof seq);
	context_up = false;
	diatom_hw_load_begin();
	if (gpu && (!diatom_hw_request(&cb, &caps) || !diatom_hw_start(&c))) {
		CHECK(false, "the made-up core gets its context");
		return;
	}
	/* Stopped twice, as a game that ended by itself can be: once is all it does */
	diatom_core_stop(&c);
	diatom_core_stop(&c);
	snprintf(line, sizeof line, "%s: %s (%s, wanted %s)", name, what, seq, want);
	CHECK(!strcmp(seq, want), line);
	CHECK(!diatom_hw_active() && c.run == core_run, "  and nothing of the GPU's is left on it");
}

/* A core whose context the port does not give: its game goes once, and there
 * is no context to take down */
static void refused(void)
{
	struct retro_hw_render_callback cb = { .context_type = RETRO_HW_CONTEXT_OPENGLES3,
	                                       .context_destroy = core_context_gone };
	diatom_port_caps caps = { .gpu = true };
	diatom_core c = { .shipped = true, .initialized = true, .game_loaded = true,
	                  .get_system_info = core_info, .get_system_av_info = core_av,
	                  .unload_game = core_unload, .deinit = core_end, .run = core_run };

	library = "Flycast";
	c.handle = dlopen(NULL, RTLD_NOW);
	memset(seq, 0, sizeof seq);
	refuse = true;
	diatom_hw_load_begin();
	CHECK(diatom_hw_request(&cb, &caps) && !start_gpu(&c), "Flycast: a start without a context is refused");
	diatom_core_stop(&c);
	CHECK(!strcmp(seq, "U"), "  its game unloads once, and no context is taken down");
	CHECK(!diatom_hw_active() && c.run == core_run, "  and nothing of the GPU's is left on it");
	refuse = false;
}

int main(void)
{
	printf("a game that drew with the GPU, put down\n");
	game("Mupen64Plus-Next", true, "udex", "ends with its context up, then is closed");
	game("ParaLLEl N64", true, "udex", "ends with its context up, then is closed");
	game("Flycast", true, "udex", "ends with its context up, then is closed");
	game("PPSSPP", true, "udex", "ends with its context up, and stays open");
	game("mGBA", false, "U", "a core that drew in software only unloads its game");
	refused();
	if (failures) { printf("%d failed\n", failures); return 1; }
	return 0;
}
