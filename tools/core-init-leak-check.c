/* What a libretro core leaves on the heap when it is opened, initialized, put
 * down and closed, as Diatom does with a core that runs one game per load
 * (one_game_per_load in diatom/src/core.c), with no game in between
 * (mk/core-init-leak-check.sh).
 *
 *   core-init-leak-check core.so
 *
 * The first rounds may leave what the C library and the core's libraries keep
 * once; every round after them must leave less than LEFT. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "libretro.h"

#define WARM 2
#define ROUNDS 8
#define LEFT (64 * 1024)   /* bytes a round */

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = "/tmp"; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:   return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:      return true;
	default: return false;
	}
}

/* Bytes in use: the heap's, and the big blocks malloc maps on their own */
static long in_use(void)
{
	struct mallinfo m = mallinfo();

	return (long)(unsigned)m.uordblks + (long)(unsigned)m.hblkhd;
}

int main(int argc, char **argv)
{
	long at[ROUNDS];
	long each;
	int i;

	if (argc != 2) { fprintf(stderr, "usage: %s core.so\n", argv[0]); return 2; }
	for (i = 0; i < ROUNDS; i++) {
		void (*set_env)(retro_environment_t), (*init)(void), (*deinit)(void);
		void *h = dlopen(argv[1], RTLD_NOW);

		if (!h) { printf("  FAIL dlopen: %s\n", dlerror()); return 1; }
		*(void **)&set_env = dlsym(h, "retro_set_environment");
		*(void **)&init = dlsym(h, "retro_init");
		*(void **)&deinit = dlsym(h, "retro_deinit");
		if (!set_env || !init || !deinit) { printf("  FAIL not a libretro core\n"); return 1; }
		set_env(env);
		init();
		deinit();
		dlclose(h);
		at[i] = in_use();
		printf("  round %d: %ld bytes in use\n", i + 1, at[i]);
	}
	each = (at[ROUNDS - 1] - at[WARM - 1]) / (ROUNDS - WARM);
	printf("  %s %ld bytes left a round (less than %d allowed)\n", each < LEFT ? "ok  " : "FAIL", each, LEFT);
	return each >= LEFT;
}
