/* SPDX-License-Identifier: GPL-3.0-only */
/* The real shared worker with the same stand-in physical device as
 * check-pcmmix. The programs above it open the real ALSA default. */
#define main mixbus_check_main
#include "mixbus-check.c"
#undef main
#include <alsa/asoundlib.h>
#include "pkshutter.h"

static void run_client(char **args)
{
	int st;
	pid_t pid = fork();

	assert(pid >= 0);
	if (!pid) {
		/* A restored process still has yesterday's environment. The PCM
		 * must use the session in the current ALSA configuration. */
		setenv("ZYPEROS_MIX_V1", "old-saved-session", 1);
		execv(args[0], args);
		perror(args[0]); _exit(1);
	}
	assert(waitpid(pid, &st, 0) == pid);
	assert(WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

static snd_pcm_t *line(unsigned rate, unsigned channels)
{
	snd_pcm_t *p;
	int r = snd_pcm_open(&p, "default", SND_PCM_STREAM_PLAYBACK, 0);

	if (r >= 0) r = snd_pcm_set_params(p, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
	                                  channels, rate, 1, 60000);
	if (r < 0) fprintf(stderr, "default at %u Hz: %s\n", rate, snd_strerror(r));
	assert(r >= 0);
	return p;
}

static void play(snd_pcm_t *p, int value)
{
	int16_t data[2 * MIX_PERIOD];
	block(data, MIX_PERIOD, value);
	for (int k = 0; k < 12; k++) assert(snd_pcm_writei(p, data, MIX_PERIOD) == MIX_PERIOD);
	assert(!snd_pcm_drain(p));
	assert(!snd_pcm_prepare(p));
}

int main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "--audio-mix")) return mixbus_check_main(argc, argv);
	assert(argc >= 2);
	alarm(100);
	F = fake_page(true);
	assert(F);
	const bool codec = !strcmp(argv[1], "codec") || !strcmp(argv[1], "restore");
	snprintf(F->device, sizeof F->device, "%s", codec ? "default" : "bt_test");
	assert(route_test(F->device, "before", false, MIX_LEVELS));
	if (!strcmp(argv[1], "restore")) {
		/* The PCM must map the red position beyond the legacy header. */
		int fd = open(getenv("ZYPEROS_EQ_FILE"), O_RDWR);
		assert(fd >= 0 && !ftruncate(fd, sizeof(eq_share)));
		eq_share *s = mmap(NULL, sizeof *s, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		assert(s != MAP_FAILED);
		close(fd);
		snd_pcm_t *a = line(48000, 2);
		eq_share_put(s, NULL, 6);
		for (int i = 0; i <= 20; i++) {
			__atomic_store_n(&s->local_red, i, __ATOMIC_RELEASE);
			play(a, 10000);
			assert(fabs(F->last - 10000 * pow(10., -0.1) * pow(0.4, 1. - i / 20.)) < 2);
		}
		eq_share_put(s, NULL, 0);
		assert(!snd_pcm_close(a));
		munmap(s, sizeof *s);
		puts("ok: local ALSA sessions restore amplitude in twenty steps");
	} else if (!strcmp(argv[1], "lines") || codec) {
		/* One game may hold multiple independent clips and streams. */
		snd_pcm_t *a = line(48000, 2), *b = line(22050, 1), *c = line(44100, 2);
		mix_client music = { 0 };
		assert(mix_join(&music, MIX_PLAYER));
		mix_playing(&music, true);
		assert(route_test(F->device, "before", false, 0));
		play(a, 1000);
		assert(F->writes && !F->last);
		assert(pkshutter_load("design/sounds"));
		int before = F->blocks;
		assert(pkshutter_play(0, "default", true, true) && pkshutter_wait(2000));
		assert(F->opens == 1 && F->blocks > before && !F->other);
		int16_t pop[MIX_PERIOD];
		for (int i = 0; i < (int)MIX_PERIOD; i++) pop[i] = 800;
		before = F->writes;
		assert(pkshutter_pop(pop, MIX_PERIOD, 0.5f));
		assert(until(&F->writes, before + 1, 1000) && F->last == 400);
		assert(route_test(F->device, "before", false, MIX_LEVELS / 2));
		play(a, 1000);
		assert(F->last == 500);
		mix_playing(&music, false);
		play(a, 1000);
		assert(F->last == 1000);
		/* A boost from portkeys or Diatom reaches the mix once. */
		int fd = open(getenv("ZYPEROS_EQ_FILE"), O_RDWR);
		assert(fd >= 0);
		eq_share *s = mmap(NULL, sizeof *s, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		assert(s != MAP_FAILED);
		close(fd);
		eq_share_put(s, NULL, 6);
		play(a, 1000);
		assert(abs(F->last - 1995) <= 1);
		eq_share_put(s, NULL, 0);
		munmap(s, sizeof *s);
		assert(!snd_pcm_close(a));
		int was = F->writes;
		play(b, 700);
		assert(F->writes > was);
		assert(!snd_pcm_close(b));
		mix_wake();
		assert(route_test(F->device, "after", false, MIX_LEVELS));
		play(c, 300);
		assert(F->opens == 2 && !F->other);
		assert(!snd_pcm_close(c));
		mix_leave(&music, false);
		/* A whole ALSA buffer drained between looks is not a full
		 * buffer. Java can leave a line untouched for that long. */
		snd_pcm_t *full = line(48000, 2);
		snd_pcm_uframes_t capacity, period;
		assert(!snd_pcm_get_params(full, &capacity, &period) && capacity <= MIX_CAP);
		int16_t data[2 * MIX_CAP];
		block(data, capacity, 200);
		assert(snd_pcm_writei(full, data, capacity) == (long)capacity);
		snd_pcm_sframes_t pending;
		do { assert(!snd_pcm_delay(full, &pending)); } while (pending > 0);
		assert(snd_pcm_avail_update(full) == (long)capacity);
		assert(!snd_pcm_close(full));
		/* More simultaneous Java lines than the original fixed table.
		 * The last one must have a reader too. */
		snd_pcm_t *clips[24];
		for (int i = 0; i < 24; i++) clips[i] = line(48000, 2);
		play(clips[23], 345);
		assert(F->last == 345);
		/* Feed two lines on the same device turn. Without the stop,
		 * scheduling could legitimately give one line a head start. */
		int st;
		assert(kill(F->pid, SIGSTOP) == 0);
		assert(waitpid(F->pid, &st, WUNTRACED) == F->pid && WIFSTOPPED(st));
		before = F->writes;
		for (int i = 0; i < 2; i++) {
			block(data, MIX_PERIOD, i ? 500 : 1000);
			assert(snd_pcm_writei(clips[i], data, MIX_PERIOD) == MIX_PERIOD);
			if (snd_pcm_state(clips[i]) == SND_PCM_STATE_PREPARED) assert(!snd_pcm_start(clips[i]));
		}
		assert(!kill(F->pid, SIGCONT));
		assert(until(&F->writes, before + 1, 1000) && F->last == 1500);
		for (int i = 0; i < 24; i++) assert(!snd_pcm_close(clips[i]));
		puts("ok: 24 lines, two simultaneous, Game Volume Off/half/full, one 6 dB boost, wake, reconnect");
	} else {
		run_client(argv + 1);
	}
	assert(mix_release());
	return 0;
}
