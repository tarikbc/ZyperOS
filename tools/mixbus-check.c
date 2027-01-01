/* SPDX-License-Identifier: GPL-3.0-only */
/* A deterministic output for the actual worker. No audio device or window.
 * Including the implementation also lets us exercise four queues at the
 * same instant, independently of how the OS schedules the producers. */
#define MIX_LINGER_MS 300        /* ten seconds on a handheld */
#include "../src/mixbus.c"
#include "../src/boost.h"
#include "../diatom/port/mixgame.h"
#ifdef MIX_TEST_MENU
#include "../src/bgm.h"
#include "../src/bgm_dec.h"
#endif
#include <assert.h>
#include <limits.h>
#include <sys/wait.h>

static mix_request on(const char *device, unsigned game, bool mute)
{
	mix_request r = { .game = game, .bt = { .level = 64, .mute = mute } };

	snprintf(r.device, sizeof r.device, "%s", device);
	return r;
}

/* The fake device as the test sees it from outside the worker: a page both
 * have, by a file, as the worker is another program (/proc/self/exe). */
typedef struct {
	int  refuse, fail;             /* opens refused; writes failing, until 0 */
	int  opens, tries, closes, drained, writes, starts, pid, policy;
	int  last, blocks, other;      /* the last sample; blocks with sound; opens of another device */
	int  queued;                   /* frames still at the device */
	int  muted, switches, reject_switch, heard, level;
	char device[32];
} fake;
static fake *F;
enum { ALWAYS = 1, ONCE };

static bool route_test(const char *device, const char *link, bool mute, unsigned game)
{
	return mix_route(device, link, (btvol_target){ .level = 64, .mute = mute }, game);
}

bool btvol_apply(const char *device, btvol_target target)
{
	assert(!aout_device_mixed(device));
	if (!F) return true;
	assert(!strcmp(device, F->device));
	F->switches++;
	if (F->reject_switch) return false;
	F->level = target.level;
	F->muted = target.mute;
	return true;
}

static fake *fake_page(bool make)
{
	const char *path = getenv("MIX_FAKE");
	int fd = path ? open(path, O_RDWR | (make ? O_CREAT : 0), 0600) : -1;
	void *m;

	if (fd < 0) return NULL;
	if (make) assert(!ftruncate(fd, sizeof(fake)));
	m = mmap(NULL, sizeof(fake), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	return m == MAP_FAILED ? NULL : m;
}
static int trace = -1, opens, closes;
static int16_t samples[2 * MIX_PERIOD];
static int count;
static long latency;

bool pcm_out_open(pcm_out *o, const char *device)
{
	assert(!o->pcm);
	if (F) {
		F->tries++;
		if (strcmp(device, F->device)) F->other++;
		F->policy = sched_getscheduler(0);
		if (F->refuse) return false;
		F->opens++;
		o->pcm = o;
		return true;
	}
	if (!strcmp(device, "bt_refused")) {
		assert(trace >= 0 && write(trace, "F", 1) == 1);
		return false;
	}
	assert(!strcmp(device, (opens == 1 || opens == 2) ? "bt_test" : "default"));
	o->pcm = o;
	opens++;
	return true;
}

void pcm_out_close(pcm_out *o, bool drain)
{
	assert(o->pcm);
	if (F) { F->closes++; F->drained += drain; o->pcm = NULL; return; }
	if (trace >= 0 && !drain) assert(write(trace, "C", 1) == 1);
	o->pcm = NULL;
	closes++;
}

bool pcm_out_write(pcm_out *o, const int16_t *buf, int frames)
{
	assert(o->pcm && frames > 0 && frames <= (int)MIX_PERIOD);
	if (F) {
		if (F->fail) { if (F->fail == ONCE) F->fail = 0; return false; }
		usleep((useconds_t)frames * 1000 / 48);    /* a device's own pace */
		F->last = buf[2 * frames - 2];
		F->heard += !F->muted && F->last != 0;
		F->blocks += F->last != 0;
		F->writes++;
		return true;
	}
	assert(opens == closes + 1);
	count = frames;
	memcpy(samples, buf, 2 * frames * sizeof *buf);
	if (trace >= 0)
		assert(write(trace, samples, 2 * frames * sizeof *buf) == (ssize_t)(2 * frames * sizeof *buf));
	return true;
}

long pcm_out_delay(pcm_out *o) { assert(o->pcm); return F ? F->queued : latency; }

static void block(int16_t *buf, int n, int v)
{
	for (int i = 0; i < n; i++) {
		buf[2 * i] = (int16_t)v;
		buf[2 * i + 1] = (int16_t)-v;
	}
}

static enum rendered render(struct pollfd *fds, input *in, pcm_out *out, program *prog, int *gain,
                            const mix_request *route)
{
	static tune_follow none;      /* no tuning: case_speaker has one */

	return render_lines(fds, in, INPUTS, out, prog, &none, gain, route);
}

static void simultaneous(void)
{
	static mix_ring rings[MIX_COUNT];
	static int16_t buf[2 * (MIX_CAP + 1)];
	input sources[INPUTS] = { 0 };
	mix_client client[MIX_COUNT] = { 0 };
	struct pollfd fds[INPUTS] = { 0 };
	pcm_out out = { 0 };
	program prog = { 0 };
	const mix_request far = on("bt_test", MIX_LEVELS, false), near = on("default", MIX_LEVELS, false);
	const mix_request only = on("bt_test", 0, false), half = on("bt_test", MIX_LEVELS / 2, false);
	const mix_request quiet = on("bt_test", MIX_LEVELS, true);
	int gain = PCMMIX_UNITY;

	assert(pcm_out_open(&out, "default"));
	for (unsigned i = MIX_GAME; i <= MIX_UI; i++) {
		/* These rings have no worker socket. A closed stdin would
		 * otherwise look like a disconnected worker to mix_lost. */
		client[i].fd = -1;
		sources[i].q = client[i].q = &rings[i];
		sources[i].source = i;
		sources[i].local_gain = 1;
		/* Deliberately wrap the unsigned cursor AND the ring. */
		rings[i].read = rings[i].written = UINT_MAX - 100;
		block(buf, MIX_CAP + 1, i * 100);
		assert(mix_write(&client[i], buf, MIX_CAP + 1) == MIX_CAP);
		assert(mix_write(&client[i], buf, 1) == 0);
	}
	assert(render(fds, sources, &out, &prog, &gain, &near));
	assert(count == MIX_PERIOD);
	for (int i = 0; i < count; i++) assert(samples[2*i] == 1000 && samples[2*i+1] == -1000);
	/* 512 frames in the decoder, including a partially handed-off
	 * block. Crossing a seek must immediately forget the old cursor. */
	unsigned submitted = rings[MIX_PLAYER].written + 512;
	assert(mix_outstanding(&client[MIX_PLAYER], submitted, false) == MIX_CAP - MIX_PERIOD + 512);
	mix_discard(&client[MIX_PLAYER]);
	assert(mix_outstanding(&client[MIX_PLAYER], submitted, false) == 512);
	assert(render(fds, sources, &out, &prog, &gain, &near));
	assert(samples[0] == 800 && mix_queued(&client[MIX_PLAYER]) == 0);
	assert(mix_queued(&client[MIX_GAME]) == MIX_CAP - 2 * MIX_PERIOD);
	assert(render(fds, sources, &out, &prog, &gain, &quiet));
	assert(gain == PCMMIX_UNITY && samples[2 * count - 1] == -800);
	for (unsigned i = MIX_GAME; i <= MIX_UI; i++) mix_discard(&client[i]);
	assert(render(fds, sources, &out, &prog, &gain, &near));
	block(buf, 300, 30000);
	assert(mix_write(&client[MIX_PLAYER], buf, 300) == 300);
	assert(mix_write(&client[MIX_GAME], buf, 300) == 300);
	gain = PCMMIX_UNITY;
	assert(render(fds, sources, &out, &prog, &gain, &far));
	/* two full sounds: under full scale, and no sample flattened there */
	assert(count == 300 && samples[0] > 29000 && samples[0] < 32767 && samples[1] > -32768);
	/* Controller messages alone never mute the game. No samples from
	 * the player means no music, even when its connection stays open. */
	mix_discard(&client[MIX_PLAYER]);
	block(buf, MIX_PERIOD, 1000);
	assert(mix_write(&client[MIX_GAME], buf, MIX_PERIOD) == MIX_PERIOD);
	assert(render(fds, sources, &out, &prog, &gain, &only));
	assert(samples[2*MIX_PERIOD-2] == 1000);
	for (int turn = 0; turn < 4; turn++) {
		block(buf, MIX_PERIOD, 1000);
		assert(mix_write(&client[MIX_GAME], buf, MIX_PERIOD) == MIX_PERIOD);
		block(buf, MIX_PERIOD, 500);
		assert(mix_write(&client[MIX_PLAYER], buf, MIX_PERIOD) == MIX_PERIOD);
		assert(render(fds, sources, &out, &prog, &gain, turn < 2 ? &only : &half));
		int want = turn < 2 ? 500 : 1000;
		assert(samples[2*MIX_PERIOD-2] == want && samples[2*MIX_PERIOD-1] == -want);
		if (turn == 1 || turn == 3)
			for (int k = 0; k < count; k++) assert(samples[2*k] == want);
	}
	/* A late music period must not briefly unmute a running game. */
	mix_playing(&client[MIX_PLAYER], true);
	block(buf, MIX_PERIOD, 500);
	for (int i = 0; i < 2; ++i) {
		assert(mix_write(&client[MIX_GAME], buf, MIX_PERIOD) == MIX_PERIOD);
		assert(render(fds, sources, &out, &prog, &gain, &only));
		assert(samples[2*MIX_PERIOD-2] == 0);
	}
	mix_playing(&client[MIX_PLAYER], false);
	mix_discard(&client[MIX_PLAYER]);
	assert(mix_write(&client[MIX_GAME], buf, MIX_PERIOD) == MIX_PERIOD);
	assert(render(fds, sources, &out, &prog, &gain, &only));
	assert(samples[2*MIX_PERIOD-2] == 500);
	/* A hardware queue full of music must never count against an
	 * idle game's queue or get billed to it on the next launch. */
	latency = MIX_CAP;
	assert(mix_write(&client[MIX_PLAYER], buf, MIX_PERIOD) == MIX_PERIOD);
	assert(render(fds, sources, &out, &prog, &gain, &far));
	assert(!mix_pending(&client[MIX_GAME]) && mix_pending(&client[MIX_PLAYER]) > 0);
	latency = 0;
	sources[MIX_GAME].local_gain = 0.5f;
	assert(mix_write(&client[MIX_GAME], buf, MIX_PERIOD) == MIX_PERIOD);
	assert(render(fds, sources, &out, &prog, &gain, &near));
	assert(samples[2*MIX_PERIOD-2] == 250);
	assert(mix_write(&client[MIX_GAME], buf, MIX_PERIOD) == MIX_PERIOD);
	assert(render(fds, sources, &out, &prog, &gain, &far));
	assert(samples[2*MIX_PERIOD-2] == 500);
	pcm_out_close(&out, false);
}

/* ---- a worker that ends, an output that fails, a quiet spell --------------
 *
 * Each case is a launcher of its own, with a worker of its own. */
#define CK(ok, ...) do { if (!(ok)) { printf("  FAIL " __VA_ARGS__); putchar('\n'); failed_cases++; } } while (0)
static int failed_cases;

static bool until(volatile int *v, int at_least, int ms)
{
	while (*v < at_least && ms-- > 0) usleep(1000);
	return *v >= at_least;
}

/* A launcher's look at the route, as each of its passes has one; true when
 * the sources have to connect again */
static bool tick(void)
{
	route_test(F->device, "", false, 0);
	return mix_restarted();
}

/* A game's frame: 16.7 ms, and what its port does when it is told that the
 * sound is another worker's now */
static void frame(mix_client *game, bool told)
{
	int16_t buf[2 * 800];

	if (told && mix_lost(game)) { mix_leave(game, false); mix_join(game, MIX_GAME); }
	block(buf, 800, 1000);
	if (game->q) mix_write(game, buf, 800);
	usleep(16700);
}

/* A worker that is not up yet has no pid here, and kill(0) would end this
 * program and its make without a word */
static void kill_worker(void)
{
	assert(until(&F->pid, 1, 5000));
	kill(F->pid, SIGKILL);
	F->pid = 0;
	usleep(20000);
}

static void case_game(void)
{
	mix_client game = { 0 };
	int k, was;

	tick();
	assert(mix_join(&game, MIX_GAME));
	/* a busy computer starts a worker late: as many frames as that takes */
	for (k = 0; k < 10 || (k < 300 && !F->blocks); k++) frame(&game, tick());
	CK(F->blocks > 0, "a game is not heard at all");
	kill_worker();
	was = F->blocks;
	for (k = 0; k < 30 || (k < 300 && F->blocks <= was + 5); k++) frame(&game, tick());
	CK(F->starts == 2, "a worker that ended in a game: %d started, 2 wanted", F->starts);
	CK(F->blocks > was + 5, "the game stays silent after its worker ended");
}

static void case_song(void)
{
	mix_client song = { 0 };
	int16_t buf[2 * 1024];
	int k, was;
	bool ok = true;

	tick();
	assert(mix_join(&song, MIX_PLAYER));
	block(buf, 1024, 1000);
	for (k = 0; k < 6; k++) ok &= mix_write_all(&song, buf, 1024);
	CK(ok && F->blocks > 0, "a song is not heard at all");
	kill_worker();
	alarm(3);          /* a writer that waits for a dead worker waits for ever */
	for (k = 0; ok && k < 8; k++) ok = mix_write_all(&song, buf, 1024);
	CK(!ok, "a song's writer was not told that its worker ended");
	was = F->blocks;
	CK(tick(), "the launcher does not say that another worker is there");
	mix_leave(&song, false);
	CK(mix_join(&song, MIX_PLAYER), "the song cannot connect to the new worker");
	for (k = 0; song.q && k < 6; k++) mix_write_all(&song, buf, 1024);
	CK(F->blocks > was, "the song stays silent after its worker ended");
}

static void case_port(void)
{
	tick();
	assert(until(&F->starts, 1, 2000));
	kill_worker();
	CK(mix_release(), "a port does not start: no worker lives, and its answer is waited for");
	CK(mix_release(), "a second release is refused");
}

/* With no MP4 queue and no game yet, there is a time when neither
 * launcher is connected. The port can open before its follower runs. */
static void case_handoff(void)
{
	mix_client port = { 0 }, cue = { 0 };
	tick();
	assert(mix_join(&cue, MIX_UI));
	frame(&cue, false);
	assert(until(&F->writes, 1, 2000));
	assert(mix_handoff());
	mix_leave(&cue, false);
	close(L.fd);
	L.fd = -1;
	assert(until(&F->closes, 1, 2000));  /* the last click has drained */
	CK(mix_join(&port, MIX_GAME), "no worker between the launcher and the port");
	tick();
	for (int i = 0; i < 6; i++) frame(&port, false);
	CK(F->starts == 1 && F->blocks > 0, "follower replaced the port's worker");
	mix_leave(&port, false);
	assert(mix_release());
}

/* One that ends as it starts is not started at each pass, and is tried
 * again when something happens */
static void case_young(void)
{
	int k;

	setenv("MIX_YOUNG", "1", 1);
	for (k = 0; k < 40; k++) { tick(); usleep(5000); }
	CK(F->starts <= 2, "a worker that cannot run was started %d times", F->starts);
	unsetenv("MIX_YOUNG");
	k = F->starts;
	mix_event();
	for (int i = 0; i < 40; i++) { tick(); usleep(5000); }
	CK(F->starts == k + 1, "a worker is not tried again after an event");
}

static void case_open(void)
{
	mix_client game = { 0 };
	int k, was;

	snprintf(F->device, sizeof F->device, "bt_away");
	F->refuse = 1;
	tick();
	assert(mix_join(&game, MIX_GAME));
	for (k = 0; k < 20; k++) frame(&game, tick());
	CK(F->tries == 1, "an output that refuses is asked %d times without a reason", F->tries);
	/* a new source is a reason */
	mix_client ui = { 0 };
	F->refuse = 0;
	assert(mix_join(&ui, MIX_UI));
	for (k = 0; k < 10; k++) frame(&game, tick());
	CK(F->blocks > 0, "a new source does not bring the output back");
	/* and an event is */
	F->fail = F->refuse = ALWAYS;
	for (k = 0; k < 10; k++) frame(&game, tick());
	was = F->tries;
	for (k = 0; k < 10; k++) frame(&game, tick());
	CK(F->tries == was, "a write that failed is tried again without a reason");
	F->fail = F->refuse = 0;
	was = F->blocks;
	mix_event();
	for (k = 0; k < 10; k++) frame(&game, tick());
	CK(F->blocks > was, "a wake does not bring the output back");
	CK(!F->other, "another device than the route's was opened");
}

#ifdef MIX_TEST_MENU
/* Count actual decoder calls. A closed device alone cannot tell us
 * whether the music is silently advancing in the player thread. */
static unsigned menu_reads;
int __real_bgm_dec_read(bgm_dec *d, int16_t *pcm, int frames);
int __wrap_bgm_dec_read(bgm_dec *d, int16_t *pcm, int frames)
{
	__atomic_add_fetch(&menu_reads, 1, __ATOMIC_RELAXED);
	return __real_bgm_dec_read(d, pcm, frames);
}

/* A failed write used to make the menu player disconnect and start itself
 * again after three seconds. That masqueraded as a new source. */
static void case_menu(void)
{
	snprintf(F->device, sizeof F->device, "bt_test");
	F->refuse = 1;
	tick();
	bgm_init("res/bgm", NULL);
	bgm_route("default", true, true, false);
	bgm_hold(BGM_HOLD_START, false);
	assert(until(&F->tries, 1, 2000));
	for (int k = 0; k < 350; k++) {
		tick();
		bgm_route("default", true, true, false);
		usleep(10000);
	}
	CK(F->tries == 1 && mix_failed(), "Menu Music tried the failed output %d times", F->tries);
	const unsigned held = MIX_LOAD(&menu_reads);
	assert(held > 0);
	F->refuse = 0;
	/* The device opens but refuses every write. A new source permits
	 * one attempt, never a succession of Menu Music registrations. */
	mix_client ui = { 0 };
	F->fail = ALWAYS;
	assert(mix_join(&ui, MIX_UI));
	int16_t samples[2 * MIX_PERIOD];
	block(samples, MIX_PERIOD, 500);
	assert(mix_write_all(&ui, samples, MIX_PERIOD));
	assert(!mix_wait(&ui, 1) && MIX_LOAD(&ui.q->failed));
	assert(until(&F->closes, 1, 1000));
	for (int k = 0; k < 100 && F->tries < 5; k++) {
		tick();
		bgm_route("default", true, true, false);
		usleep(10000);
	}
	CK(F->tries == 2 && F->closes == 1 && mix_failed() && !F->writes,
	   "a failing first write spun Menu Music: %d opens, %d closes", F->tries, F->closes);
	CK(MIX_LOAD(&menu_reads) == held, "Menu Music decoded %u slices after the trial already failed",
	   MIX_LOAD(&menu_reads) - held);
	mix_leave(&ui, false);
	F->fail = 0;
	mix_event();
	/* The fake device counts the write before it returns. The worker
	 * then acknowledges recovery on the control socket. Wait for both. */
	for (int k = 0; k < 100 && (!F->writes || mix_failed()); k++) {
		tick();
		bgm_route("default", true, true, false);
		usleep(10000);
	}
	CK(F->tries == 3 && F->writes && !mix_failed(), "Menu Music recovery: %d opens, %d writes, failed=%d",
	   F->tries, F->writes, mix_failed());
	CK(MIX_LOAD(&menu_reads) > held, "the decoder did not resume on a new event");
	kill_worker();
	int was = F->writes;
	for (int k = 0; k < 100 && F->writes == was; k++) {
		tick();
		bgm_route("default", true, true, false);
		usleep(10000);
	}
	CK(F->starts == 2 && F->writes > was, "Menu Music stayed on a dead worker");
	bgm_quit();
	assert(mix_release());
}
#endif

/* A long-running output can fail like a newly opened one. Only a real
 * event, such as a wake, can say that the device is ready again. */
static void case_wake(void)
{
	mix_client game = { 0 };
	int k, was;

	snprintf(F->device, sizeof F->device, "%s", AOUT_USB_DEVICE);
	tick();
	assert(mix_join(&game, MIX_GAME));
	for (k = 0; k < 75; k++) frame(&game, tick());
	F->fail = ONCE;
	frame(&game, tick());
	assert(until(&F->closes, 1, 1000));
	was = F->blocks;
	for (k = 0; k < 6; k++) frame(&game, tick());
	CK(F->tries == 1 && F->blocks == was && mix_failed(),
	   "the worker tried a failed write again without an event (%d opens)", F->tries);
	mix_wake();
	for (k = 0; k < 10; k++) frame(&game, tick());
	CK(F->blocks > was, "the sound stays away after a sleep");
	/* A wake may reach the worker before the first write fails. */
	mix_wake();
	for (k = 0; k < 10; k++) frame(&game, tick());
	CK(F->opens == 3, "the worker kept a pre-suspend stream (%d opens)", F->opens);
	CK(!F->other, "a failed DAC went to the speaker");
}

/* The game's next block arrives after the worker empties its input, while
 * the previous loud one still plays. Keep the limiter until a real drain. */
static void case_tail(void)
{
	mix_client game = { 0 };
	int16_t buf[2 * MIX_PERIOD];

	F->queued = MIX_PERIOD;
	tick();
	assert(mix_join(&game, MIX_GAME));
	mix_boost(&game, 9);
	for (int i = 0; i < 4; i++) {
		if (i == 2) F->queued = -1;
		if (i == 3) F->queued = 0;
		block(buf, MIX_PERIOD, i ? 1000 : 30000);
		assert(mix_write_all(&game, buf, MIX_PERIOD));
		assert(until(&F->writes, i + 1, 1000));
		if (i == 1) CK(F->last > 1000 && F->last < 1500, "limiter lost with PCM pending: %d", F->last);
		if (i == 2) CK(F->last > 1000 && F->last < 1500, "unknown delay reset the limiter: %d", F->last);
		if (i == 3) CK(F->last == 2818, "limiter held after a drain: %d", F->last);
	}
}

static void case_quiet(void)
{
	mix_client game = { 0 }, ui = { 0 };
	int k;

	tick();
	assert(mix_join(&game, MIX_GAME) && mix_join(&ui, MIX_UI));
	for (k = 0; k < 5; k++) frame(&game, tick());
	usleep(150000);
	CK(!F->closes, "the output closed between two sounds");
	usleep(350000);
	CK(F->closes == 1 && F->drained == 1, "nothing plays and the output is still open");
	for (k = 0; k < 5; k++) frame(&ui, tick());
	CK(F->opens == 2, "the next sound does not open it");
}

static void case_priority(void)
{
	struct sched_param sp = { .sched_priority = 10 };
	mix_client game = { 0 };
	const bool may = !sched_setscheduler(0, SCHED_FIFO, &sp);

	sp.sched_priority = 0;
	sched_setscheduler(0, SCHED_OTHER, &sp);
	tick();
	assert(mix_join(&game, MIX_GAME));
	frame(&game, tick());
	until(&F->opens, 1, 1000);
	if (may) CK(F->policy == SCHED_FIFO, "the worker has the ordinary priority");
	else puts("mixbus: the priority not checked, no right to it here");
}

/* One block of a game with a song's connection beside it, at Game Volume Off:
 * the largest sample that is heard */
static int over(input *in, mix_client *c, bool song, const mix_request *route)
{
	static program prog;
	static int gain = PCMMIX_UNITY;
	struct pollfd fds[INPUTS] = { 0 };
	int16_t buf[2 * MIX_PERIOD];
	pcm_out o = { 0 };
	int peak = 0;

	o.pcm = &o;
	opens = closes + 1;
	block(buf, MIX_PERIOD, 1000);
	assert(mix_write(&c[MIX_GAME], buf, MIX_PERIOD) == MIX_PERIOD);
	memset(buf, 0, sizeof buf);
	if (song) {
		assert(mix_write(&c[MIX_PLAYER], buf, MIX_PERIOD) == MIX_PERIOD);
		mix_playing(&c[MIX_PLAYER], true);
	}
	assert(render(fds, in, &o, &prog, &gain, route));
	for (int i = 0; i < 2 * count; i++) if (abs(samples[i]) > peak) peak = abs(samples[i]);
	return peak;
}

static void case_between(void)
{
	static mix_ring rings[MIX_COUNT];
	input in[INPUTS] = { 0 };
	mix_client c[MIX_COUNT] = { 0 };
	const mix_request only = on("default", 0, false);
	int k, most = 0;

	F = NULL;
	for (k = MIX_GAME; k <= MIX_PLAYER; k++) {
		c[k].q = in[k].q = &rings[k];
		c[k].fd = -1;
		in[k].source = (unsigned)k;
		in[k].local_gain = 1;
	}
	CK(over(in, c, false, &only) == 1000, "a game with no song is not whole");
	for (k = 0; k < 4; k++) most = over(in, c, true, &only);
	CK(!most, "a game is heard under a song with Game Volume Off");
	/* The song ran out, and its tail was taken; the next is being opened */
	for (k = most = 0; k < 10; k++) { int p = over(in, c, false, &only); if (p > most) most = p; }
	CK(!most, "a game is heard at %d between two songs", most);
	/* The next one's PLAY, or a seek, throws the queue away */
	mix_discard(&c[MIX_PLAYER]);
	for (k = most = 0; k < 10; k++) { int p = over(in, c, false, &only); if (p > most) most = p; }
	CK(!most, "a game is heard at %d in a seek", most);
	for (k = most = 0; k < 4; k++) { int p = over(in, c, true, &only); if (p > most) most = p; }
	CK(!most, "a game is heard at %d as the next song begins", most);
	/* The music is over */
	mix_playing(&c[MIX_PLAYER], false);
	for (k = 0; k < 4; k++) most = over(in, c, false, &only);
	CK(most == 1000, "a game stays at %d after the music", most);
}

/* The mute: what a recording and a TV take from the ring goes on */
static void case_mute(void)
{
	static mix_ring rings[MIX_COUNT];
	static const char *const mixed_at[] = { "default", AOUT_USB_DEVICE };
	input in[INPUTS] = { 0 };
	mix_client c[MIX_COUNT] = { 0 };
	const mix_request bt = on("bt_test", MIX_LEVELS, true);
	int k, p = 0;

	F = NULL;
	c[MIX_GAME].q = in[MIX_GAME].q = &rings[MIX_GAME];
	c[MIX_GAME].fd = -1;
	in[MIX_GAME].source = MIX_GAME;
	in[MIX_GAME].local_gain = 1;
	for (size_t d = 0; d < 2; d++) {
		const mix_request m = on(mixed_at[d], MIX_LEVELS, true);

		for (k = 0; k < 4; k++) p = over(in, c, false, &m);
		CK(p == 1000, "muted on %s, the ring has %d of 1000", mixed_at[d], p);
	}
	for (k = 0; k < 4; k++) p = over(in, c, false, &bt);
	CK(p == 1000, "muted on a headset, the recording has %d of 1000", p);
}

/* The BlueALSA recording tap comes before its playback switch. A mute must
 * reach the switch before the first write, including after a reconnect. */
static void case_headset(void)
{
	mix_client game = { 0 };
	snprintf(F->device, sizeof F->device, "bt_test");
	assert(route_test(F->device, "1", true, 0));
	assert(mix_join(&game, MIX_GAME));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(F->switches == 1 && F->muted && F->level == 64 && !F->heard && F->last == 1000,
	   "FN mute: %d switch writes, %d audible blocks, recorded %d", F->switches, F->heard, F->last);
	assert(route_test(F->device, "2", true, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(F->switches == 2 && !F->heard && F->last == 1000, "the replacement headset lost the mute or recording");
	assert(route_test(F->device, "2", false, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(F->switches == 3 && !F->muted && F->heard && F->opens == 2, "unmute failed or reopened the PCM");
	F->reject_switch = 1;
	assert(route_test(F->device, "2", true, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(mix_failed() && F->switches == 4 && F->closes == 2, "a refused mute did not stop output once");
	int writes = F->writes, heard_before = F->heard;
	F->reject_switch = 0;
	mix_event();
	assert(route_test(F->device, "2", true, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(!mix_failed() && F->switches == 5 && F->muted && F->last == 1000 &&
	   F->writes > writes && F->heard == heard_before, "a new play lost the mute or sound at the tap");
	assert(mix_route(F->device, "2", (btvol_target){ .level = 96, .mute = true }, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(F->level == 96 && F->muted && F->heard == heard_before && F->last == 1000,
	   "a volume step leaked sound or changed the recording while muted");
	btvol_target cap = { .level = BTV_NORMAL, .mode = BTV_NATIVE };
	assert(mix_route(F->device, "2", cap, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	int switches = F->switches, opened = F->opens;
	F->level = 127; /* remote press, launcher already at the normal top */
	mix_event();
	assert(mix_route(F->device, "2", cap, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(F->level == BTV_NORMAL && F->switches == switches + 1 && F->opens == opened,
	   "the mixer must reassert an unchanged cap once without reopening the device");
	switches = F->switches;
	F->level = 33;
	cap.level = 33;
	cap.reported = 1;
	assert(mix_route(F->device, "2", cap, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(F->switches == switches && F->level == 33, "a headset report must not be echoed into its own ramp");
	cap.level = 35;
	cap.reported = 0;
	assert(mix_route(F->device, "2", cap, 0));
	for (int k = 0; k < 6; k++) frame(&game, false);
	CK(F->switches == switches + 1 && F->level == 35, "the next real press must reach the headset");
}

/* A device that refuses for a moment: the launcher is told, and its next try
 * brings the sound back with nothing of the game's in between */
static void case_told(void)
{
	mix_client game = { 0 };
	int k, was;

	snprintf(F->device, sizeof F->device, "bt_away");
	F->refuse = ALWAYS;
	tick();
	CK(!mix_failed(), "a failure said before there was one");
	assert(mix_join(&game, MIX_GAME));
	for (k = 0; k < 10; k++) frame(&game, tick());
	CK(mix_failed(), "the launcher is not told that the output did not open");
	/* A new source with no samples has not proven that the output works. */
	mix_client ui = { 0 };
	assert(mix_join(&ui, MIX_UI));
	for (k = 0; k < 100 && MIX_LOAD(&game.q->failed); k++) usleep(1000);
	CK(!MIX_LOAD(&game.q->failed) && mix_failed(), "reported recovery before any write");
	mix_leave(&ui, false);
	for (k = 0; k < 10; k++) frame(&game, tick());
	CK(F->tries == 2 && mix_failed(), "a second refusal: %d tries, %s", F->tries, mix_failed() ? "told" : "not told");
	F->refuse = 0;
	was = F->blocks;
	mix_event();
	for (k = 0; k < 10; k++) frame(&game, tick());
	CK(F->blocks > was && !mix_failed(), "the output is back, and the launcher %s", mix_failed() ? "not told" : "told");
	/* and with a word still standing, a port gets its answer */
	F->fail = F->refuse = ALWAYS;
	for (k = 0; k < 10; k++) { frame(&game, false); }
	alarm(3);
	CK(mix_release() && F->closes >= 1, "a release after a failure has no answer");
}

/* A core's own thread pushes its sound while the main one connects to
 * another worker */
static mix_game shared = MIX_GAME_NONE;
static volatile bool pushing = true;

static void *pushes(void *arg)
{
	int16_t buf[2 * 512];

	(void)arg;
	block(buf, 512, 1000);
	while (pushing) {
		mixgame_write(&shared, buf, 512);
		mixgame_queued(&shared);
	}
	return NULL;
}

static void case_thread(void)
{
	pthread_t t;

	tick();
	assert(mixgame_join(&shared, 1));
	assert(!pthread_create(&t, NULL, pushes, NULL));
	for (int k = 0; k < 40; k++) {
		mixgame_leave(&shared);
		/* The worker takes the connections one after another */
		while (!mixgame_join(&shared, 1)) usleep(1000);
		usleep(5000);
	}
	pushing = false;
	pthread_join(t, NULL);
	CK(mixgame_there(&shared), "no connection at the end");
}

/* ---- the boost ------------------------------------------------------------ */

#define SIN_N (48000 / 2)

/* A program's sound: three tones, `peak` at most, on one phase for each */
static void tones(int16_t *out, int n, float peak, float hz)
{
	for (int i = 0; i < n; i++) {
		const float t = (float)i / 48000;
		const float v = peak / 3 * (sinf(6.2831853f * hz * t) + sinf(6.2831853f * hz * 1.5f * t) +
		                            sinf(6.2831853f * hz * 2.02f * t));
		out[2 * i] = (int16_t)v;
		out[2 * i + 1] = (int16_t)(v * 0.8f);
	}
}

typedef struct { int peak, clipped, step; float rms; } heard;

static heard measure(const int16_t *s, int n)
{
	heard h = { 0 };
	double sum = 0;

	for (int i = 0; i < 2 * n; i++) if (abs(s[i]) >= 32767) h.clipped++;
	for (int i = 4800; i < n; i++) {
		int a = abs(s[2 * i]), d = abs(s[2 * i] - s[2 * i - 2]);
		if (a > h.peak) h.peak = a;
		if (d > h.step) h.step = d;
		sum += (double)a * a;
	}
	h.rms = (float)sqrt(sum / (n - 4800));
	return h;
}

/* What the worker makes of a game, a song or both at `db` of boost */
static void mixed(const int16_t *g, const int16_t *p, int db, const mix_request *route, int16_t *out)
{
	static mix_ring rings[MIX_COUNT];
	input in[INPUTS] = { 0 };
	mix_client c[MIX_COUNT] = { 0 };
	struct pollfd fds[INPUTS] = { 0 };
	pcm_out o = { 0 };
	program prog = { 0 };
	int gain = PCMMIX_UNITY, opened = opens;

	memset(rings, 0, sizeof rings);
	opens = closes = 0;
	assert(pcm_out_open(&o, "default"));
	for (unsigned k = MIX_GAME; k <= MIX_PLAYER; k++) {
		in[k] = (input){ .q = &rings[k], .source = k, .local_gain = k == MIX_GAME ? 0.7943f : 1 };
		c[k].q = &rings[k];
		c[k].fd = -1;
		mix_boost(&c[k], db);
	}
	for (int at = 0; at < SIN_N; at += MIX_PERIOD) {
		/* A producer gives one period at a time. An empty pass in
		 * between must be inaudible while that period is still queued. */
		if (at % (2 * MIX_PERIOD)) {
			latency = at % (4 * MIX_PERIOD) == MIX_PERIOD ? -1 : (long)MIX_PERIOD;
			assert(render(fds, in, &o, &prog, &gain, route));
		}
		if (g) assert(mix_write(&c[MIX_GAME], g + 2 * at, MIX_PERIOD) == MIX_PERIOD);
		if (p) assert(mix_write(&c[MIX_PLAYER], p + 2 * at, MIX_PERIOD) == MIX_PERIOD);
		assert(render(fds, in, &o, &prog, &gain, route));
		memcpy(out + 2 * at, samples, sizeof samples);
	}
	pcm_out_close(&o, false);
	latency = 0;
	opens = closes = opened;
}

/* As one program alone has made it: its own gain and limiter, then the
 * headroom its port takes off for the codec */
static void alone(const int16_t *s, int db, float headroom, int16_t *out)
{
	eq_state e;

	eq_init(&e, 48000);
	eq_gain_jump(&e, db);
	memcpy(out, s, SIN_N * 4);
	eq_run(&e, out, SIN_N);
	for (int i = 0; headroom < 1 && i < 2 * SIN_N; i++) out[i] = (int16_t)(out[i] * headroom);
}

static int apart(const int16_t *a, const int16_t *b)
{
	int most = 0;

	for (int i = 0; i < 2 * SIN_N; i++)
		if (abs(a[i] - b[i]) > most) most = abs(a[i] - b[i]);
	return most;
}

static void case_boost(void)
{
	static int16_t g[2 * SIN_N], p[2 * SIN_N], got[2 * SIN_N], was[2 * SIN_N];
	const mix_request spk = on("default", MIX_LEVELS, false), bt = on("bt_test", MIX_LEVELS, false);
	const mix_request only = on("default", 0, false);
	bool say = getenv("MIX_SAY") != NULL;

	F = NULL;
	for (int loud = 0; loud < 2; loud++) {
		tones(g, SIN_N, loud ? 32000 : 6000, 220);
		tones(p, SIN_N, loud ? 32000 : 6000, 311);
		for (int cell = 0; cell <= BOOST_VOL_CELLS; cell++) {
			const int db = cell * BOOST_DB_CELL;
			heard h, a, b;

			alone(p, db, 1, was);
			mixed(NULL, p, db, &spk, got);
			CK(apart(got, was) == 0, "a song alone at %d dB is %d off what MP4 makes", db, apart(got, was));
			b = measure(was, SIN_N);
			CK(!b.clipped, "%d samples clipped, song at %d dB", b.clipped, db);
			mixed(g, p, db, &only, got);
			CK(apart(got, was) == 0, "a song over a silent game at %d dB is %d off", db, apart(got, was));
			alone(g, db, 0.7943f, was);
			mixed(g, NULL, db, &spk, got);
			CK(apart(got, was) <= 1, "a game alone at %d dB is %d off what its port makes", db, apart(got, was));
			a = measure(was, SIN_N);
			CK(!a.clipped, "%d samples clipped, game at %d dB", a.clipped, db);
			alone(g, 0, 1, was);
			mixed(g, NULL, db, &bt, got);
			CK(apart(got, was) == 0, "a headset also boosted a game by %d dB", db);
			alone(p, 0, 1, was);
			mixed(NULL, p, db, &bt, got);
			CK(apart(got, was) == 0, "a headset also boosted a song by %d dB", db);
			mixed(g, p, db, &spk, got);
			h = measure(got, SIN_N);
			CK(!h.clipped, "%d samples clipped, game and song at %d dB", h.clipped, db);
			/* no edge between two blocks: no step larger than the two
			 * programs' own steepest ones together */
			CK(h.step <= a.step + b.step, "a step of %d, game and song at %d dB (%d and %d alone)", h.step, db, a.step, b.step);
			/* the limiter holds two full sounds under the ceiling one has: a
			 * decibel at the most */
			CK(h.rms > 0.89f * b.rms, "game and song at %d dB are quieter than the song", db);
			if (say)
				printf("  %s %2d dB: game peak %5d rms %5.0f, song %5d %5.0f, both %5d %5.0f, clipped %d, step %d (%d + %d)\n",
				       loud ? "loud " : "quiet", db, a.peak, a.rms, b.peak, b.rms, h.peak, h.rms, h.clipped,
				       h.step, a.step, b.step);
		}
	}
}

/* Menu Music at 50% already scales by 1/4, and MP4's decoder takes
 * 2 dB off. Feed a common reference through those stages and the worker. */
static void case_usb_headroom(void)
{
	static mix_ring q[MIX_COUNT];
	int16_t buf[2 * MIX_PERIOD];
	struct pollfd fds[INPUTS] = { 0 };
	pcm_out o = { 0 };

	int16_t song[] = { 7943, -7943, 32767, -32768 }, out[4];
	unsetenv("ZYPEROS_USB_BT");
	assert(!mix_usb_headset("bt_test"));
	assert(mix_direct_player("bt_test", song, out, 2) == song);
	assert(mix_direct_game_gain("bt_test", 0.7943f) == 1);
	setenv("ZYPEROS_USB_BT", "1", 1);
	assert(mix_usb_headset("bt_test"));
	assert(!mix_usb_headset("") && !mix_usb_headset("default") && !mix_usb_headset("usb"));
	assert(mix_direct_game_gain("", 0.7943f) == 0.7943f);
	assert(mix_direct_game_gain("usb", 0.7943f) == 1);
	assert(mix_direct_player("default", song, out, 2) == song);
	assert(mix_direct_player("usb", song, out, 2) == song);
	assert(mix_direct_player("bt_test", song, out, 2) == out);
	assert(out[0] == 1985 && out[1] == -1985 && out[2] == 8191 && out[3] == -8192);
	assert(song[0] == 7943 && song[3] == -32768);
	assert((int)(10000 * mix_direct_game_gain("bt_test", 0.7943f)) == out[0]);
	assert((int)(10000 * MIX_BT_HEADROOM) == 7943);
	F = NULL;
	o.pcm = &o;
	opens = closes + 1;
	for (int mode = BTV_SOFTWARE; mode <= BTV_NATIVE; mode++) {
		mix_request r = on("bt_test", MIX_LEVELS, false);
		r.bt.mode = mode;
		for (unsigned k = MIX_GAME; k < MIX_COUNT; k++) {
			input in[INPUTS] = { 0 };
			program prog = { 0 };
			int gain = PCMMIX_UNITY;
			const int wanted = k == MIX_UI || k == MIX_PREVIEW ? 10000 : 1986;
			mix_client c = { .q = &q[k], .fd = -1 };

			in[k] = (input){ .source = k, .q = &q[k], .local_gain = 0.7943f };
			block(buf, MIX_PERIOD, k == MIX_PLAYER ? 7943 : 10000);
			if (k == MIX_MENU) {
#ifdef MIX_TEST_MENU
				int half = bgm_gain(5, 1, 1);
				bgm_apply(buf, MIX_PERIOD, half, half);
#else
				block(buf, MIX_PERIOD, 2500);
#endif
			}
			mix_boost(&c, BOOST_VOL_CELLS * BOOST_DB_CELL);
			assert(mix_write(&c, buf, MIX_PERIOD) == MIX_PERIOD);
			mix_playing(&c, true);
			assert(render(fds, in, &o, &prog, &gain, &r) == WROTE_FRAMES);
			CK(abs(samples[0] - wanted) <= 1 && abs(samples[1] + wanted) <= 1,
			   "USB mode %d input %u got %d, %d wanted +/-%d", mode, k, samples[0], samples[1], wanted);
		}
		/* With MP4 playing, only the game follows Game Volume. Check
		 * that neither source gets the quarter gain a second time. */
		for (int level = 0; level <= MIX_LEVELS; level += MIX_LEVELS / 2) {
			input in[INPUTS] = { 0 };
			program prog = { 0 };
			int gain = PCMMIX_UNITY;
			const int wanted = 1986 + 1986 * level / MIX_LEVELS;
			r.game = level;
			for (unsigned k = MIX_GAME; k <= MIX_PLAYER; k++) {
				mix_client c = { .q = &q[k], .fd = -1 };
				in[k] = (input){ .source = k, .q = &q[k], .local_gain = 1 };
				block(buf, MIX_PERIOD, k == MIX_PLAYER ? 7943 : 10000);
				assert(mix_write(&c, buf, MIX_PERIOD) == MIX_PERIOD);
				mix_playing(&c, true);
			}
			assert(render(fds, in, &o, &prog, &gain, &r) == WROTE_FRAMES);
			CK(abs(samples[0] - wanted) <= 1 && abs(samples[1] + wanted) <= 1,
			   "USB mode %d game %d over MP4 got %d, %d wanted +/-%d", mode, level, samples[0], samples[1], wanted);
		}
	}
}

/* ---- the speaker's tuning --------------------------------------------------- */

/* A second of blocks with `v[source]` in each source's: the last block */
static int tuned_at(input *in, mix_client *c, tune_follow *t, const int *v, int *step)
{
	const mix_request spk = on("default", MIX_LEVELS, false);
	struct pollfd fds[INPUTS] = { 0 };
	int16_t buf[2 * MIX_PERIOD];
	program prog = { 0 };
	int gain = PCMMIX_UNITY, was = 0, first = 1;
	pcm_out o = { 0 };

	o.pcm = &o;
	opens = closes + 1;
	*step = 0;
	for (int turn = 0; turn < 100; turn++) {
		for (unsigned k = MIX_GAME; k < MIX_COUNT; k++) {
			if (!v[k]) continue;
			block(buf, MIX_PERIOD, v[k]);
			assert(mix_write(&c[k], buf, MIX_PERIOD) == MIX_PERIOD);
			mix_playing(&c[k], true);
		}
		assert(render_lines(fds, in, INPUTS, &o, &prog, t, &gain, &spk));
		for (int i = 0; i < count; i++) {
			const int d = abs(samples[2 * i] - was);

			if (!first && d > *step) *step = d;
			first = 0;
			was = samples[2 * i];
		}
	}
	for (unsigned k = MIX_GAME; k < MIX_COUNT; k++) mix_playing(&c[k], false);
	return was;
}

/* The tuning is on the sum of the game, the song and the menu music, once and
 * after the boost, and on nothing else; and a sum that is not the speaker's
 * is left to the sample */
static void case_speaker(void)
{
	static mix_ring rings[MIX_COUNT];
	static tune_follow t;
	input in[INPUTS] = { 0 };
	mix_client c[MIX_COUNT] = { 0 };
	volatile tune_share *s;
	tune_params p;
	char path[64];
	int got, step;

	F = NULL;
	snprintf(path, sizeof path, "/tmp/mix-tune-%ld", (long)getpid());
	setenv("ZYPEROS_EQTUNE_FILE", path, 1);
	assert((s = tune_share_map(1, NULL)));
	for (unsigned k = MIX_GAME; k < MIX_COUNT; k++) {
		c[k] = (mix_client){ .q = &rings[k], .fd = -1 };
		in[k] = (input){ .q = &rings[k], .source = k, .local_gain = 1 };
	}
	/* Half the level and nothing more, so what went through it can be told */
	tune_defaults(&p);
	p.on = 1;
	p.eq_on = p.comp_on = p.lim_on = 0;
	p.pre_db = -6.0206f;
	tune_share_put(s, &p);
	tune_follow_open(&t, 48000, true);

#define AT(want, what, ...) do { \
	const int v[MIX_COUNT] = { __VA_ARGS__ }; \
	got = tuned_at(in, c, &t, v, &step); \
	CK(abs(got - (want)) <= 1, what ": %d of %d", got, want); \
} while (0)
	AT(2000, "a game", [MIX_GAME] = 4000);
	AT(2000, "a song", [MIX_PLAYER] = 4000);
	AT(2000, "the menu music", [MIX_MENU] = 4000);
	AT(2000, "a port", [MIX_PCM] = 4000);
	AT(3500, "a game and a song together, once", [MIX_GAME] = 4000, [MIX_PLAYER] = 3000);
	AT(4000, "the interface's own sound, as it came", [MIX_UI] = 4000);
	AT(4000, "a preview, as it came", [MIX_PREVIEW] = 4000);
	AT(3000, "a game with the interface's sound over it", [MIX_GAME] = 4000, [MIX_UI] = 1000);
	/* The boost first: 6 dB up and 6 down are what it was */
	mix_boost(&c[MIX_GAME], 6);
	AT(3990, "a game at 6 dB of boost", [MIX_GAME] = 4000);
	mix_boost(&c[MIX_GAME], 0);

	/* Headphones in the jack, then out: no jump on the way */
	TUNE_STORE(&s->hold, TUNE_HOLD);
	AT(4000, "headphones in the jack, as it came", [MIX_GAME] = 4000);
	CK(step <= 4, "a step of %d as headphones go in", step);
	TUNE_STORE(&s->hold, 0u);
	AT(2000, "headphones out again", [MIX_GAME] = 4000);
	CK(step <= 4, "a step of %d as headphones come out", step);

	/* A recording listens */
	{
		const int fd = speakerhold_take();

		assert(fd >= 0);
		AT(4000, "while a recording listens, as it came", [MIX_GAME] = 4000);
		CK(step <= 4, "a step of %d as a recording starts", step);
		close(fd);
		AT(2000, "after the recording", [MIX_GAME] = 4000);
	}
	tune_follow_open(&t, 48000, false);
	AT(4000, "a headset or a DAC, as it came", [MIX_GAME] = 4000);
#undef AT
	tune_follow_close(&t);
	munmap((void *)s, sizeof(tune_share));
	unlink(path);
}

static int cases(const char *which)
{
	static const struct { const char *name; void (*run)(void); } C[] = {
		{ "game", case_game }, { "song", case_song }, { "port", case_port }, { "young", case_young },
		{ "open", case_open }, { "wake", case_wake }, { "quiet", case_quiet }, { "priority", case_priority },
		{ "boost", case_boost }, { "between", case_between }, { "mute", case_mute },
		{ "tail", case_tail }, { "speaker", case_speaker },
		{ "headset", case_headset },
		{ "usb-headroom", case_usb_headroom },
		{ "handoff", case_handoff },
#ifdef MIX_TEST_MENU
		{ "menu", case_menu },
#endif
		{ "told", case_told }, { "thread", case_thread },
	};
	char name[64], path[64];
	int bad = 0;

	for (size_t k = 0; k < sizeof C / sizeof C[0]; k++) {
		int st = 0;
		pid_t pid;

		if (which && strcmp(which, C[k].name)) continue;
		fflush(stdout);
		if (!(pid = fork())) {
			alarm(20);
			snprintf(name, sizeof name, "mix-case-%ld", (long)getpid());
			snprintf(path, sizeof path, "/tmp/mix-case-%ld", (long)getpid());
			setenv("ZYPEROS_MIX_V1", name, 1);
			setenv("MIX_FAKE", path, 1);
			F = fake_page(true);
			assert(F);
			snprintf(F->device, sizeof F->device, "default");
			C[k].run();
			unlink(path);
			fflush(stdout);
			_exit(failed_cases ? 1 : 0);
		}
		assert(pid > 0 && waitpid(pid, &st, 0) == pid);
		if (st) {
			bad = 1;
			if (WIFSIGNALED(st)) printf("  FAIL %s: ended by signal %d\n", C[k].name, WTERMSIG(st));
			printf("mixbus: %s FAILED\n", C[k].name);
		} else {
			printf("mixbus: %s ok\n", C[k].name);
		}
	}
	return bad;
}

/* A producer in a different process. The silent game must neither block
 * music nor reopen the device. Verify every sample over several wraps. */
int main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "--audio-mix")) {
		if ((F = fake_page(false))) {
			F->starts++;
			F->pid = getpid();
			if (getenv("MIX_YOUNG")) return 1;
			return mix_worker(3);
		}
		trace = STDOUT_FILENO;
		return mix_worker(3);
	}
	int bad = cases(argc > 1 ? argv[1] : NULL);
	if (bad || argc > 1) return bad;
	alarm(15);
	simultaneous();
	int pipefd[2];
	char name[64];
	mix_client game = { 0 }, player = { 0 };
	int16_t buf[2 * MIX_PERIOD], got[2 * MIX_PERIOD];

	assert(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pipefd) == 0);
	int saved = dup(STDOUT_FILENO);
	assert(saved >= 0 && dup2(pipefd[1], STDOUT_FILENO) >= 0);
	snprintf(name, sizeof name, "mix-test-%ld", (long)getpid());
	assert(!setenv("ZYPEROS_MIX_V1", name, 1));
	assert(route_test("", "", false, MIX_LEVELS));
	assert(dup2(saved, STDOUT_FILENO) >= 0);
	close(saved);
	assert(mix_join(&game, MIX_GAME));
	assert(mix_join(&player, MIX_PLAYER));
	close(pipefd[1]);
	for (int k = 0; k < 60; k++) {
		int n = k % 2 == 0 ? MIX_PERIOD : 173;
		mix_client *s = k < 10 || k >= 48 ? &game : &player;
		block(buf, n, 100 + k);
		assert(mix_write_all(s, buf, n));
		size_t need = 2 * n * sizeof *got;
		assert(read(pipefd[0], got, sizeof got) == (ssize_t)need);
		if (k) assert(!memcmp(buf, got, need));
	}
	/* The fake device announces a physical close. A same-peer reconnect
	 * with a new generation must get a fresh PCM too. The producers and
	 * their cursors survive all three changes. */
	for (int k = 0; k < 3; k++) {
		char event;
		assert(route_test(k == 2 ? "" : "bt_test", k == 0 ? "1" : k == 1 ? "2" : "", false, MIX_LEVELS));
		assert(read(pipefd[0], &event, 1) == 1 && event == 'C');
		block(buf, MIX_PERIOD, 1000);
		assert(mix_write_all(&game, buf, MIX_PERIOD));
		assert(read(pipefd[0], got, sizeof got) == sizeof got);
		assert(got[0] < 1000 && got[2 * MIX_PERIOD - 2] == 1000);
	}
	/* Fail the next headset open. Both waiting producers must receive
	 * the same failure. Neither may send a private block to the codec. */
	char event;
	assert(route_test("bt_refused", "3", false, MIX_LEVELS));
	assert(read(pipefd[0], &event, 1) == 1 && event == 'C');
	MIX_STORE(&game.q->waiting, 1);
	MIX_STORE(&player.q->waiting, 1);
	assert(mix_write(&game, buf, MIX_PERIOD) == MIX_PERIOD);
	assert(read(pipefd[0], &event, 1) == 1 && event == 'F');
	mix_client *clients[] = { &game, &player };
	for (int i = 0; i < 2; i++) {
		mix_client *s = clients[i];
		struct pollfd f = { .fd = s->fd, .events = POLLIN };
		assert(poll(&f, 1, -1) == 1);
		assert(recv(s->fd, &event, 1, 0) == 1 && event == 'e');
		assert(MIX_LOAD(&s->q->failed) && !mix_queued(s));
		assert(mix_write(s, buf, MIX_PERIOD) == 0);
	}
	assert(mix_release());
	mix_leave(&game, true);
	mix_leave(&player, true);
	close(pipefd[0]);
	puts("ok: stereo mix, levels, ducking, wrap, backpressure, seek, mute, peaks, delay, reconnect and output failure");
	return 0;
}
