/* A long playlist in a built PCSX ReARMed core (mk/pcsx-discs-check.sh, which
 * mk/build-pcsx-rearmed.sh runs on the core it builds).
 *
 * Upstream keeps eight places for the discs of an .m3u and leaves out the
 * rest without a word; mk/patches/pcsx_rearmed-discs.patch makes them 128,
 * as many names as the launcher reads of a playlist (SHEET_NAMES,
 * src/sheet.h). This writes a disc of its own (an ISO with a PSX.EXE that
 * loops, no game or BIOS needed), names it under many names in playlists,
 * and asks the core as Diatom does (diatom/src/main.c, disc_set):
 *
 *   - twelve discs in the list: twelve in the core, and the twelfth goes in.
 *   - a state made with the twelfth in: the next start has it in again.
 *   - 130 in the list: 128 in the core.
 *   - a state another build made with the third disc in resumes with that one
 *     (other.so, the build without the patches): the state keeps the disc's
 *     number, not the list.
 *
 * Each in a process of its own. Exit 0 when all hold. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libretro.h"

#define SECTORS 32              /* over 2352 * 16 bytes: a smaller file is taken for a sheet */
#define ROOT_AT 20              /* the root directory's sector; it is read as two */
#define EXE_AT  24
#define NAMES   130

static char dir[512];
static struct retro_disk_control_ext_callback disc;
static int fails;

static void core_log(enum retro_log_level l, const char *fmt, ...) { (void)l; (void)fmt; }

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = dir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:   return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:       *(bool *)data = true; return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION: *(unsigned *)data = 1; return true;
	case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:
		disc = *(const struct retro_disk_control_ext_callback *)data;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;

		if (!strcmp(v->key, "pcsx_rearmed_bios")) { v->value = "HLE"; return true; }
		/* The interpreter: a container may not map code */
		if (!strcmp(v->key, "pcsx_rearmed_drc"))  { v->value = "disabled"; return true; }
		return false;
	}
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

/* A directory record (ISO 9660, 9.1), as far as the core reads it */
static uint8_t *record(uint8_t *p, const char *name, size_t len, uint32_t at, uint32_t size, int is_dir)
{
	p[0] = (uint8_t)((33 + len + 1) & ~1u);
	put32(p + 2, at);
	put32(p + 10, size);
	p[25] = is_dir ? 2 : 0;
	p[32] = (uint8_t)len;
	memcpy(p + 33, name, len);
	return p + p[0];
}

static int write_disc(const char *path)
{
	static uint8_t f[SECTORS][2048];
	uint8_t *exe = f[EXE_AT], *p;
	FILE *o;

	f[16][0] = 1;                           /* the primary volume descriptor */
	memcpy(f[16] + 1, "CD001", 5);
	memcpy(f[16] + 40, "DISCSCHECK", 10);
	record(f[16] + 156, "\0", 1, ROOT_AT, 2048, 1);
	p = record(f[ROOT_AT], "\0", 1, ROOT_AT, 2048, 1);
	p = record(p, "\1", 1, ROOT_AT, 2048, 1);
	record(p, "PSX.EXE;1", 9, EXE_AT, 2 * 2048, 0);

	memcpy(exe, "PS-X EXE", 8);
	put32(exe + 0x10, 0x80010000);          /* pc0 */
	put32(exe + 0x18, 0x80010000);          /* t_addr */
	put32(exe + 0x1C, 0x800);               /* t_size */
	put32(exe + 0x30, 0x801FFF00);          /* s_addr */
	put32(exe + 2048, 0x08004000);          /* j 0x80010000, and a nop after it */
	o = fopen(path, "wb");
	if (!o || fwrite(f, 1, sizeof f, o) != sizeof f) return -1;
	return fclose(o);
}

/* A playlist of the first `n` names (main puts the one disc under all) */
static int write_list(const char *name, int n)
{
	char path[600];
	FILE *o;
	int i;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if (!(o = fopen(path, "w"))) return -1;
	for (i = 1; i <= n; i++) fprintf(o, "disc%03d.iso\n", i);
	return fclose(o);
}

static void check(int ok, const char *fmt, ...)
{
	va_list a;

	printf(ok ? "  ok   " : "  FAIL ");
	va_start(a, fmt);
	vprintf(fmt, a);
	va_end(a);
	printf("\n");
	if (!ok) fails++;
}

static void *h;

#define SYM(ret, name, args) ret (*name)args = (ret (*)args)dlsym(h, #name); \
	if (!name) { printf("  FAIL no %s in the core\n", #name); return 1; }

static int boot(const char *core, const char *list)
{
	struct retro_game_info game;
	char path[600];

	h = dlopen(core, RTLD_NOW);
	if (!h) { printf("  FAIL dlopen: %s\n", dlerror()); return 1; }
	SYM(void, retro_set_environment, (retro_environment_t))
	SYM(void, retro_set_video_refresh, (retro_video_refresh_t))
	SYM(void, retro_set_audio_sample, (retro_audio_sample_t))
	SYM(void, retro_set_audio_sample_batch, (retro_audio_sample_batch_t))
	SYM(void, retro_set_input_poll, (retro_input_poll_t))
	SYM(void, retro_set_input_state, (retro_input_state_t))
	SYM(void, retro_init, (void))
	SYM(bool, retro_load_game, (const struct retro_game_info *))

	retro_set_environment(env);
	retro_set_video_refresh(video);
	retro_set_audio_sample(audio1);
	retro_set_audio_sample_batch(audio);
	retro_set_input_poll(poll_);
	retro_set_input_state(input);
	retro_init();
	snprintf(path, sizeof path, "%s/%s", dir, list);
	memset(&game, 0, sizeof game);
	game.path = path;
	if (!retro_load_game(&game)) { printf("  FAIL the core did not load %s\n", list); return 1; }
	if (!disc.get_num_images || !disc.set_image_index || !disc.get_image_index ||
	    !disc.set_eject_state || !disc.get_image_label) {
		printf("  FAIL no disc control from the core\n");
		return 1;
	}
	return 0;
}

static int frames(int n)
{
	SYM(void, retro_run, (void))

	while (n-- > 0) retro_run();
	return 0;
}

/* Disc `n` of the list in, as Diatom changes one, and the state kept */
static int put_in(const char *who, unsigned n, const char *state)
{
	SYM(size_t, retro_serialize_size, (void))
	SYM(bool, retro_serialize, (void *, size_t))
	char label[256] = "", want[16], path[600];
	size_t size;
	uint8_t *s;
	FILE *o;
	bool ok;

	if (frames(10)) return 1;
	disc.set_eject_state(true);
	ok = disc.set_image_index(n - 1);
	disc.set_eject_state(false);
	if (frames(10)) return 1;
	snprintf(want, sizeof want, "disc%03u", n);
	disc.get_image_label(n - 1, label, sizeof label);
	check(ok && disc.get_image_index() == n - 1 && !strcmp(label, want),
	      "%s: disc %u goes in (index %u, \"%s\")", who, n, disc.get_image_index(), label);
	size = retro_serialize_size();
	s = calloc(1, size);
	snprintf(path, sizeof path, "%s/%s", dir, state);
	if (!s || !retro_serialize(s, size) || !(o = fopen(path, "wb")) ||
	    fwrite(s, 1, size, o) != size || fclose(o)) {
		printf("  FAIL no state\n");
		return 1;
	}
	free(s);
	return fails;
}

static int resumes(const char *who, unsigned n, const char *state)
{
	SYM(size_t, retro_serialize_size, (void))
	SYM(bool, retro_unserialize, (const void *, size_t))
	char path[600];
	size_t size = retro_serialize_size();
	uint8_t *s = calloc(1, size);
	bool ok;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, state);
	if (!s || !(f = fopen(path, "rb")) || fread(s, 1, size, f) != size) {
		printf("  FAIL no state to resume\n");
		return 1;
	}
	fclose(f);
	check(disc.get_image_index() == 0, "%s: the start has the first disc in", who);
	ok = retro_unserialize(s, size);
	free(s);
	if (frames(10)) return 1;
	check(ok && disc.get_image_index() == n - 1, "%s: resumed with disc %u in (index %u)",
	      who, n, disc.get_image_index());
	return fails;
}

static int count(const char *who, unsigned n)
{
	check(disc.get_num_images() == n, "%s: %u discs in the core, of %u", who, disc.get_num_images(), n);
	return fails;
}

enum { TWELVE, AGAIN, MANY, OTHER, OTHERS };

static int in_child(const char *core, int what)
{
	pid_t p;
	int st;

	fflush(stdout);
	if ((p = fork()) == 0) {
		int r = boot(core, what == MANY ? "many.m3u" : "twelve.m3u");

		if (!r) switch (what) {
		case TWELVE: r = count("a list of 12", 12); r |= put_in("a list of 12", 12, "core.state"); break;
		case AGAIN:  r = resumes("the next start", 12, "core.state"); break;
		case MANY:   r = count("a list of 130", 128); break;
		case OTHER:  r = put_in("the other build", 3, "other.state"); break;
		case OTHERS: r = resumes("the other build's state", 3, "other.state"); break;
		}
		fflush(stdout);
		_exit(r != 0);
	}
	if (p < 0 || waitpid(p, &st, 0) != p) return 1;
	if (WIFSIGNALED(st)) printf("  FAIL the core ended with signal %d\n", WTERMSIG(st));
	return !WIFEXITED(st) || WEXITSTATUS(st);
}

int main(int argc, char **argv)
{
	char one[600], link[600];
	int bad = 0, i;

	if (argc != 3 && argc != 4) {
		fprintf(stderr, "usage: %s core.so workdir [other.so]\n", argv[0]);
		return 2;
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	snprintf(dir, sizeof dir, "%s", argv[2]);
	snprintf(one, sizeof one, "%s/disc001.iso", dir);
	if (write_disc(one) || write_list("twelve.m3u", 12) || write_list("many.m3u", NAMES)) {
		perror(dir);
		return 2;
	}
	for (i = 2; i <= NAMES; i++) {
		snprintf(link, sizeof link, "%s/disc%03d.iso", dir, i);
		if (symlink("disc001.iso", link)) { perror(link); return 2; }
	}
	printf("the discs of a playlist, in %s\n", argv[1]);
	bad |= in_child(argv[1], TWELVE);
	bad |= in_child(argv[1], AGAIN);
	bad |= in_child(argv[1], MANY);
	if (argc == 4) {
		bad |= in_child(argv[3], OTHER);
		bad |= in_child(argv[1], OTHERS);
	}
	printf(bad ? "FAILED\n" : "all ok\n");
	return bad;
}
