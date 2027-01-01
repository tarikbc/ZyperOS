/* SPDX-License-Identifier: GPL-3.0-only */
/* One owner of the physical PCM. The launcher publishes the resolved
 * destination and its connection generation. No game or song owns it. */
#include "mixbus.h"
#ifdef __linux__
#include "audioout.h"
#include "pcm_out.h"
#include "pcmmix.h"

#include "eqdsp.h"
#include "eqtune_follow.h"
#include "spawn.h"
#include "xrunburst.h"
#include <sched.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>

/* With nothing to play the output is let go after this long, as the
 * interface sounds let theirs go (UIS_LINGER_MS): a menu's next press finds
 * it open, and a handheld left alone does not keep the codec awake. */
#ifndef MIX_LINGER_MS
#define MIX_LINGER_MS 10000
#endif
#define MIX_RATE 48000u

/* ---- the launcher's side -------------------------------------------------- */

static struct {
	int         fd;        /* the control connection, -1 none */
	long        pid;       /* the worker this launcher started, 0 none */
	mix_request sent;      /* what that worker was last told */
	mix_request asked;     /* the request it was last started or told with */
	int         early;     /* how many in a row ended right after their start */
	bool        held;      /* too many: the next waits until something happens */
	bool        tried;     /* a worker was started before: the next one is another */
	bool        again;     /* it was, and the sources were not told yet */
	bool        stopped;   /* released: the launcher is on its way out */
	bool        failed;    /* the worker said that its output does */
	unsigned    event, wake;
	unsigned    ready;     /* new worker, or permission for a trial write */
	uint64_t    born;
} L = { .fd = -1 };

void mix_event(void) { L.event++; }
void mix_wake(void) { L.wake++; }

bool mix_restarted(void)
{
	const bool again = L.again;

	L.again = false;
	return again;
}

/* What the worker said of its output since the last look, the newest standing.
 * The end of the connection is hung_up's to see. */
static void hear(void)
{
	char byte;

	while (L.fd >= 0 && recv(L.fd, &byte, 1, MSG_DONTWAIT) == 1) {
		if (byte == 'r') L.ready++;
		if (byte == 'e' || byte == 'o' || byte == 'r') L.failed = byte != 'o';
	}
}

unsigned mix_ready_generation(void) { return L.ready; }

bool mix_failed(void)
{
	hear();
	return L.failed;
}

/* Bind before spawning. The kernel queues registrations while the worker
 * starts. The launcher never waits for an ALSA open or a worker reply. */
static int start_worker(void)
{
	int listener = mix_socket(true);
	char *args[] = { "/proc/self/exe", "--audio-mix", NULL };

	if (listener < 0) {
		if (errno == EADDRINUSE) return mix_socket(false);  /* music survived the launcher */
		return -1;
	}
	long pid = spawn_server(args, listener);
	int err = errno;
	close(listener);
	if (pid < 0) { errno = err; return -1; }
	L.pid = pid;
	return mix_socket(false);
}

static bool hung_up(int fd)
{
	struct pollfd p = { .fd = fd };
	return poll(&p, 1, 0) > 0 && (p.revents & (POLLHUP | POLLERR));
}

/* The launcher is about to end and a port opens the output itself, a
 * Bluetooth headset for itself alone. Only this exclusive transfer needs an
 * answer; Diatom, MP4 and UI never wait for a handover. True when the output
 * is free: the worker let it go, or no worker lives that could hold it. */
#define MIX_RELEASE_MS 2000

bool mix_release(void)
{
	mix_request end = { .source = MIX_CONTROL };
	struct pollfd p = { .fd = L.fd, .events = POLLIN };
	bool stuck = false;
	int r;

	if (L.fd >= 0 && !mix_send(L.fd, &end, -1)) {
		char byte = 0;

		/* The answer or the end of the connection: both are a free output.
		 * A word on the output itself may still stand before it. */
		do r = poll(&p, 1, MIX_RELEASE_MS);
		while ((r < 0 && errno == EINTR) ||
		       (r > 0 && recv(L.fd, &byte, 1, MSG_DONTWAIT) == 1 && byte != 'd'));
		stuck = r <= 0;
	}
	if (stuck && L.pid > 0) {
		/* Held in a device that does not return. Its own child can be ended,
		 * which closes the device for certain. */
		fprintf(stderr, "mix: the worker does not let the output go; ended\n");
		kill((pid_t)L.pid, SIGKILL);
		while (!spawn_ended(L.pid, NULL)) usleep(1000);
		L.pid = 0;
		stuck = false;
	}
	if (stuck) return false;    /* the launcher stays, and its sound with it */
	if (L.fd >= 0) close(L.fd);
	L.fd = -1;
	L.stopped = true;
	return true;
}

bool mix_handoff(void)
{
	return L.fd >= 0 && send(L.fd, "h", 1, MSG_NOSIGNAL) == 1;
}

bool mix_route(const char *device, const char *link, btvol_target bt, unsigned game)
{
	mix_request req = { .source = MIX_CONTROL, .bt = bt, .game = game, .event = L.event, .wake = L.wake };

	snprintf(req.device, sizeof req.device, "%s", *device ? device : "default");
	snprintf(req.link, sizeof req.link, "%s", link);
	if (L.stopped) return false;
	hear();
	if (L.fd >= 0 && hung_up(L.fd)) {
		close(L.fd);
		L.fd = -1;
		L.failed = false;
		fprintf(stderr, "mix: the worker ended\n");
		/* One that ends as soon as it starts would be started for ever.
		 * After the second in a row the next waits for another request. */
		L.early = mix_clock() - L.born < MIX_RATE ? L.early + 1 : 0;
		L.held = L.early > 1;
	}
	if (L.fd < 0) {
		if (L.pid > 0 && spawn_ended(L.pid, NULL)) L.pid = 0;
		if (L.held && !memcmp(&req, &L.asked, sizeof req)) return false;
		L.fd = start_worker();
		L.again = L.tried;
		L.tried = true;
		L.born = mix_clock();
		memset(&L.sent, 0, sizeof L.sent);
		L.held = L.fd < 0;
		L.asked = req;
		if (L.held) {
			perror("mix: starting worker");
			L.again = false;
			return false;
		}
		L.ready++;
	}
	if (!memcmp(&req, &L.sent, sizeof req)) return true;
	if (mix_send(L.fd, &req, -1)) {
		/* It ended between the look and this: the next route finds that */
		if (errno != EPIPE && errno != ECONNRESET) perror("mix: sending route");
		return false;
	}
	L.sent = L.asked = req;
	return true;
}

/* ---- the worker ------------------------------------------------------------ */

typedef struct {
	mix_ring *q;
	unsigned source, generation, end, used;
	float local_gain;
	int gain;
	bool started;
	bool control;   /* a launcher, */
	char told;      /* and the last output status it received */
} input;

static bool receive(int fd, input *in, mix_request *route, bool *handoff)
{
	mix_request msg;
	struct iovec iov = { .iov_base = &msg, .iov_len = sizeof msg };
	union { struct cmsghdr align; char buf[CMSG_SPACE(sizeof(int))]; } control;
	struct msghdr m = { .msg_control = control.buf, .msg_controllen = sizeof control.buf,
	                     .msg_iov = &iov, .msg_iovlen = 1 };
	ssize_t n = recvmsg(fd, &m, MSG_CMSG_CLOEXEC);
	struct cmsghdr *c = CMSG_FIRSTHDR(&m);

	if (n < 0) { if (errno != ECONNRESET) perror("mix: receiving request"); return false; }
	if (!n) return false;
	if (!c) {
		if (n == 1 && in->q) return true;  /* wake */
		if (n == 1 && in->control && *(char *)&msg == 'h') { *handoff = true; return true; }
		if (n != sizeof msg || msg.source != MIX_CONTROL || in->q ||
		    msg.game > MIX_LEVELS || msg.bt.mode > BTV_NATIVE || msg.bt.mute > 1 || msg.bt.reported > 1 ||
		    !memchr(msg.device, 0, sizeof msg.device) || !memchr(msg.link, 0, sizeof msg.link))
			return false;
		*route = msg;
		if (!in->control) { in->told = 'o'; *handoff = false; }
		in->control = true;
		return true;
	}
	if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS ||
	    c->cmsg_len != CMSG_LEN(sizeof(int))) return false;
	int mem;
	struct stat st;
	memcpy(&mem, CMSG_DATA(c), sizeof mem);
	bool valid = n == sizeof msg && msg.source > MIX_CONTROL && msg.source < MIX_COUNT &&
	             msg.local_gain > 0 && msg.local_gain <= 1 &&
	             !in->q && !fstat(mem, &st) && st.st_size == sizeof(mix_ring);
	if (valid) {
		mix_ring *q = mmap(NULL, sizeof *q, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0);
		if (q == MAP_FAILED) valid = false;
		else { in->source = msg.source; in->local_gain = msg.local_gain; in->q = q; }
	}
	close(mem);
	return valid;
}

/* Single consumer. A seek discards at most the outstanding data of that
 * source. A previously consumed cursor can never move read backwards. */
static unsigned available(input *in, unsigned *read)
{
	mix_ring *q = in->q;
	unsigned r = MIX_LOAD(&q->read), gen = MIX_LOAD(&q->generation);
	if (gen != in->generation) {
		r = MIX_LOAD(&q->discard);
		in->generation = gen;
		in->started = false;
		MIX_STORE(&q->presented, 0);
	}
	unsigned w = MIX_LOAD(&q->written);
	*read = r;
	/* A seek across this snapshot invalidates its write cursor. The next
	 * render starts at discard. Never replay a post-seek prefix twice. */
	return MIX_LOAD(&q->generation) == gen ? w - r : 0;
}

#define INPUTS (2 * MIX_COUNT)   /* old connections may be closing on a new session */
#define RAMP_STEP ((int)((PCMMIX_UNITY + MIX_PERIOD - 1) / MIX_PERIOD))

/* A gain moves by RAMP_STEP a frame at most, so a level that changes is
 * heard as a turn and never as a step. */
static int toward(int now, int target)
{
	int d = target - now;
	return now + (d > RAMP_STEP ? RAMP_STEP : d < -RAMP_STEP ? -RAMP_STEP : d);
}

static void add_source(input *in, unsigned *r, unsigned n, int32_t *acc, int target)
{
	if (!in->started) { in->gain = target; in->started = true; }
	if (in->gain == PCMMIX_UNITY && target == PCMMIX_UNITY) {
		pcmmix_take(in->q->data, MIX_CAP, r, *r + n, acc, (int)n);
		return;
	}
	for (unsigned k = 0; k < n; k++) {
		const int16_t *pair = &in->q->data[2 * ((*r)++ % MIX_CAP)];
		in->gain = toward(in->gain, target);
		acc[2*k]     += pair[0] * in->gain / PCMMIX_UNITY;
		acc[2*k + 1] += pair[1] * in->gain / PCMMIX_UNITY;
	}
}

/* What the volume keys mean by the sound: the game and the music, one sum.
 * The boost (src/boost.h) goes on it here, once, with the limiter it has
 * always had (src/eqdsp.h), and never on the interface's sounds or the menu
 * music. A game or a song alone comes out as its own program made it before
 * there was a mix, sample for sample. */
typedef struct {
	eq_state eq;
	bool     live;    /* the game or song still has a tail at the device */
	bool     gap;     /* the worker ran out of program frames */
	long     after;   /* non-program frames written after the tail */
	int      post;    /* output gain after the limiter, 1/32768ths */
	int      wet;     /* how much of the limiter is heard without a boost:
	                   * all of it while two sound, none for one */
} program;


static void program_run(program *p, int32_t *acc, unsigned n, int db, bool two, int post)
{
	float f[2 * MIX_PERIOD];

	if (p->live) eq_gain(&p->eq, db);
	else {
		eq_init(&p->eq, (int)MIX_RATE);
		eq_gain_jump(&p->eq, db);
		p->post = post;
		p->wet = 0;
	}
	p->live = true;
	if (eq_gain_active(&p->eq)) {
		for (unsigned i = 0; i < 2 * n; i++) f[i] = (float)acc[i];
		eq_gain_run(&p->eq, f, (int)n);
		for (unsigned i = 0; i < 2 * n; i++) acc[i] = eq_s16(f[i]);
		p->wet = PCMMIX_UNITY;
	} else if (two || p->wet) {
		if (!p->wet) p->eq.lim = 0;
		for (unsigned i = 0; i < 2 * n; i++) f[i] = (float)acc[i];
		eq_gain_run(&p->eq, f, (int)n);
		for (unsigned i = 0; i < n; i++) {
			p->wet = toward(p->wet, two ? PCMMIX_UNITY : 0);
			for (unsigned c = 2 * i; c < 2 * i + 2; c++)
				acc[c] += (int)((int64_t)(eq_s16(f[c]) - acc[c]) * p->wet / PCMMIX_UNITY);
		}
	}
	if (p->post == PCMMIX_UNITY && post == PCMMIX_UNITY) return;
	for (unsigned i = 0; i < n; i++) {
		p->post = toward(p->post, post);
		acc[2*i]     = (int32_t)((int64_t)acc[2*i] * p->post / PCMMIX_UNITY);
		acc[2*i + 1] = (int32_t)((int64_t)acc[2*i + 1] * p->post / PCMMIX_UNITY);
	}
}

/* The speaker's tuning (src/spktune.h), on the sum of the game, the song and
 * the menu music, once, after the boost: what the speaker gets, whatever made
 * it. Off, held or not made for this handheld, the sum is not touched. The
 * interface's sounds and a video's preview are added after it, as they came. */
static void speaker_run(tune_follow *t, int32_t *acc, unsigned n)
{
	if (tune_follow_ready(t)) tune_follow_sum(t, acc, (int)n);
}

/* A negative delay means the device cannot tell, not that it drained. */
static bool drained(const program *prog, long delay)
{
	return delay >= 0 && delay <= prog->after;
}

enum rendered { WRITE_FAILED, NO_FRAMES, WROTE_FRAMES };

static enum rendered render_lines(struct pollfd *fds, input *inputs, int count, pcm_out *out,
                                  program *prog, tune_follow *tune, int *gain, const mix_request *route)
{
	const bool local = !strcmp(route->device, "default");
	int32_t acc[2 * MIX_PERIOD] = { 0 }, both[2 * MIX_PERIOD] = { 0 }, menu[2 * MIX_PERIOD] = { 0 };
	int16_t pcm[2 * MIX_PERIOD];
	unsigned frames = 0, sounding = 0, tuned = 0;   /* tuned: the menu music's frames too */
	bool music = false;
	unsigned games = 0;
	int db = 0, head = PCMMIX_UNITY;

	/* Snapshot every input before deciding what is audible. The player
	 * can be connected for hours while stopped. Only actual samples
	 * take the game out of the mix, never a pending PLAY or a failed file. */
	for (int i = 1; i < count; i++) {
		input *in = &inputs[i];
		if (!in->q) continue;
		unsigned n = available(in, &in->end);
		if (in->source == MIX_PCM && !MIX_LOAD(&in->q->playing)) n = 0;
		if (n > MIX_CAP) return WRITE_FAILED;
		in->used = n < MIX_PERIOD ? n : MIX_PERIOD;
		if (in->used > frames) frames = in->used;
		/* The song stays in front as long as its play goes on (mix_playing):
		 * through a late block, a seek, and from one track to the next. */
		if (in->source == MIX_PLAYER && (n || MIX_LOAD(&in->q->playing))) music = true;
		if ((in->source == MIX_PLAYER || in->source == MIX_GAME || in->source == MIX_PCM) && in->used) {
			int b = MIX_LOAD(&in->q->boost);
			if (b > db) db = b;
			if (in->used > sounding) sounding = in->used;
		}
		if (in->source == MIX_MENU && in->used > tuned) tuned = in->used;
	}
	for (int i = 1; i < count; i++) {
		input *in = &inputs[i];
		if (!in->used) continue;
		int own = local ? (int)lrintf(in->local_gain * PCMMIX_UNITY) : PCMMIX_UNITY;
		if (route->bt.mode != BTV_KEEP &&
		    (in->source == MIX_GAME || in->source == MIX_PCM || in->source == MIX_MENU))
			own = (int)lrintf(MIX_BT_HEADROOM * PCMMIX_UNITY);
		if (in->source == MIX_GAME || in->source == MIX_PCM) {
			/* Alone, a game is whole and its headroom comes after the
			 * limiter. With a song it takes its level, and the headroom
			 * is its own: the song has none. */
			int target = music ? (int)((int64_t)own * route->game / MIX_LEVELS) : PCMMIX_UNITY;
			if (!music) head = own;
			if (target || (in->started && in->gain)) games++;
			add_source(in, &in->end, in->used, both, target);
		} else {
			add_source(in, &in->end, in->used, in->source == MIX_PLAYER ? both : in->source == MIX_MENU ? menu : acc, own);
		}
	}
	if (sounding) {
		/* A producer can run one period at a time. Only a gap that
		 * reached the device starts a new gain and limiter envelope.
		 * Menu sounds in the device queue do not extend that tail. */
		if (prog->live && prog->gap && drained(prog, pcm_out_delay(out)))
			prog->live = false;
		/* The game and song share the reference level, including when
		 * both play. The menu's own volume is mixed in afterwards. */
		if (route->bt.mode != BTV_KEEP) head = (int)lrintf(head * MIX_BT_PROGRAM_GAIN);
		/* A Bluetooth red cell is already part of route->bt.level. A
		 * producer (including an older one) cannot add software gain too. */
		program_run(prog, both, sounding, aout_device_mixed(route->device) ? db : 0,
		            games + music > 1, head);
		prog->after = frames - sounding;
	} else if (prog->live) prog->after += frames;
	prog->gap = !sounding || frames > sounding;
	if (sounding > tuned) tuned = sounding;
	if (tuned) {
		for (unsigned i = 0; i < 2 * tuned; i++) both[i] += menu[i];
		speaker_run(tune, both, tuned);
		for (unsigned i = 0; i < 2 * tuned; i++) acc[i] += both[i];
	}
	/* A short final write must not insert zeros between batches. Keep
	 * unity for a quiet mix, including a game muted over a song. Limit
	 * both channels together where an interface sound comes on top of a
	 * full one, before narrowing. */
	int peak = 0;
	for (unsigned i = 0; i < frames * 2; i++)
		if (abs(acc[i]) > peak) peak = abs(acc[i]);
	int ceiling = peak > 32767 ? (int)(32767LL * PCMMIX_UNITY / peak) : PCMMIX_UNITY;
	if (*gain > ceiling) *gain = ceiling;
	/* Both the codec and BlueALSA mute after the recording tap. */
	pcmmix_out(acc, pcm, (int)frames, gain, ceiling, RAMP_STEP);
	if (frames && !pcm_out_write(out, pcm, (int)frames)) return WRITE_FAILED;
	long delay = pcm_out_delay(out);
	if (!sounding && drained(prog, delay)) prog->live = false;
	uint64_t now = mix_clock();
	for (int i = 1; i < count; i++) {
		mix_ring *q = inputs[i].q;
		if (!q) continue;
		MIX_STORE(&q->read, inputs[i].end);
		if (inputs[i].used) {
			long tail = delay - (long)(frames - inputs[i].used);
			MIX_STORE(&q->presented, tail > 0 ? now + (uint64_t)tail : 0);
		}
		MIX_STORE(&q->accepted, inputs[i].generation);
		if (__atomic_exchange_n(&q->waiting, 0, __ATOMIC_SEQ_CST) &&
		    send(fds[i].fd, "r", 1, MSG_NOSIGNAL) != 1 && errno != EPIPE && errno != ECONNRESET) {
			perror("mix: signalling room");
			return WRITE_FAILED;
		}
	}
	return frames ? WROTE_FRAMES : NO_FRAMES;
}

/* MP4's own writer runs at real-time priority 10 (src/mp4d/pcm.c) and
 * Diatom's SDL thread at the highest ordinary one. The one thread that now
 * writes for both must not have less than either. */
#define MIX_PRIORITY 10

static void worker_priority(void)
{
	struct sched_param sp = { .sched_priority = MIX_PRIORITY };

	if (!sched_setscheduler(0, SCHED_FIFO, &sp)) {
		fprintf(stderr, "mix: the worker at real-time priority %d\n", MIX_PRIORITY);
		return;
	}
	int err = errno;
	bool nice_ok = !setpriority(PRIO_PROCESS, 0, -20);
	fprintf(stderr, "mix: no real-time priority (%s); the worker at %s\n", strerror(err),
	        nice_ok ? "nice -20" : "the ordinary one");
}

/* Underruns in the middle of a sound, a line for a burst of them. One after
 * a quiet spell is ordinary and not counted. */
static void count_dry(pcm_out *out, unsigned long *seen, xrun_burst *b, bool running, const char *device)
{
	const long long ms = (long long)(mix_clock() / (MIX_RATE / 1000));
	char line[128], sink[32];

	snprintf(sink, sizeof sink, "%.31s", device);
	if (out->dry != *seen && running && xrun_hit(b, sink, ms, line, sizeof line))
		fprintf(stderr, "mix: %s\n", line);
	*seen = out->dry;
	if (xrun_due(b, ms, line, sizeof line)) fprintf(stderr, "mix: %s\n", line);
}

int mix_worker(int listener)
{
	/* Only a socket passed by the launcher can start this mode. */
	int accepting = 0;
	socklen_t len = sizeof accepting;
	if (getsockopt(listener, SOL_SOCKET, SO_ACCEPTCONN, &accepting, &len) || !accepting) {
		fprintf(stderr, "mix: no listener\n");
		return 1;
	}
	int slots = INPUTS;
	struct pollfd *fds = calloc((size_t)slots, sizeof *fds);
	input *inputs = calloc((size_t)slots, sizeof *inputs);
	if (!fds || !inputs) { free(fds); free(inputs); perror("mix: inputs"); return 1; }
	mix_request route = { 0 }, playing = { 0 };
	pcm_out out = { .who = "mix", .rate = 48000, .buffer_us = 40000, .start = 1 };
	program prog = { 0 };
	static tune_follow tune;
	xrun_burst dry = { 0 };
	unsigned long dry_seen = 0;
	uint64_t last = 0;          /* when the last block was written */
	int gain = 0, peers = 0;
	bool busy = false, failed = false, control_failed = false;
	bool recovering = false, handoff = false;

	worker_priority();

	for (int i = 0; i < slots; i++)
		fds[i] = (struct pollfd){ .fd = i ? -1 : listener, .events = POLLIN };
	for (;;) {
		int wait = -1;
		if (out.pcm && !busy) {
			uint64_t quiet = (mix_clock() - last) / (MIX_RATE / 1000);
			wait = quiet < MIX_LINGER_MS ? (int)(MIX_LINGER_MS - quiet) : 0;
		}
		/* A real event lets producers write again ('r'). Only a write
		 * proves recovery ('o'). An idle ring or an open proves nothing. */
		char report = failed ? 'e' : recovering ? 'r' : 'o';
		for (int i = 1; i < slots; i++) {
			if (!inputs[i].control || inputs[i].told == report) continue;
			if (send(fds[i].fd, &report, 1, MSG_NOSIGNAL) == 1) inputs[i].told = report;
			else if (errno != EPIPE && errno != ECONNRESET) perror("mix: telling the launcher");
		}
		int count = poll(fds, (nfds_t)slots, busy ? 0 : wait);
		if (count < 0 && errno == EINTR) continue;
		if (count < 0) { perror("mix: poll"); goto error; }
		for (int i = 1; i < slots; i++) {
			if (!fds[i].revents) continue;
			const bool known = inputs[i].q != NULL;
			if ((fds[i].revents & POLLIN) && receive(fds[i].fd, &inputs[i], &route, &handoff)) {
				/* A new source is a reason to try a failed output again */
				if (!known && inputs[i].q) failed = false;
				if (!inputs[i].q && !route.device[0]) {
					if (out.pcm) pcm_out_close(&out, false);
					if (send(fds[i].fd, "d", 1, MSG_NOSIGNAL) != 1) {
						perror("mix: releasing output");
						goto error;
					}
					goto done;
				}
				continue;
			}
			if (inputs[i].q) munmap(inputs[i].q, sizeof(mix_ring));
			inputs[i] = (input){ 0 };
			close(fds[i].fd);
			fds[i].fd = -1;
			peers--;
		}
		if (fds[0].revents & POLLIN) {
			int fd = accept(listener, NULL, NULL);
			if (fd < 0) { perror("mix: accept"); goto error; }
			struct ucred cred;
			socklen_t credlen = sizeof cred;
			if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &credlen) || cred.uid != geteuid()) {
				close(fd);
				continue;
			}
			int i = 1;
			while (i < slots && fds[i].fd >= 0) i++;
			if (i == slots) {
				/* Java Sound opens a PCM for each Clip or SourceDataLine.
				 * Grow only on registration, never on a sample write. */
				struct pollfd *more = calloc((size_t)slots * 2, sizeof *more);
				input *lines = calloc((size_t)slots * 2, sizeof *lines);
				if (!more || !lines) {
					perror("mix: adding lines");
					free(more); free(lines); close(fd);
					continue;
				}
				memcpy(more, fds, (size_t)slots * sizeof *more);
				memcpy(lines, inputs, (size_t)slots * sizeof *lines);
				free(fds); free(inputs);
				fds = more;
				inputs = lines;
				slots *= 2;
				for (int j = i; j < slots; j++)
					fds[j] = (struct pollfd){ .fd = -1, .events = POLLIN };
			}
			fds[i].fd = fd;
			peers++;
		}
		if (!peers && !handoff) break;
		bool changed = (route.wake && route.wake != playing.wake) ||
		               strcmp(route.device, playing.device) || strcmp(route.link, playing.link);
		/* A report updates the exact value for the next open. Echoing an
		 * intermediate position could interrupt a headset's own ramp. */
		bool controls = route.bt.mute != playing.bt.mute ||
		                (!route.bt.reported && route.bt.level != playing.bt.level) ||
		                route.bt.mode != playing.bt.mode || route.event != playing.event;
		if (changed) {
			/* Once a route is revoked, never take another source block
			 * for it. Start the replacement at silence and ramp in. */
			if (out.pcm) pcm_out_close(&out, false);
			failed = control_failed = false;
			gain = 0;
			prog = (program){ 0 };
		}
		/* A failure lasts until something happens, and only the route's own
		 * device is ever opened: a headset that went is never the speaker. */
		if (route.event != playing.event || (control_failed && controls)) failed = false;
		playing = route;
		busy = false;
		for (int i = 1; i < slots; i++) {
			mix_ring *q = inputs[i].q;
			if (!q) continue;
			if (changed) MIX_STORE(&q->presented, 0);
			const bool pcm = inputs[i].source == MIX_PCM;
			const bool resumed = pcm && MIX_LOAD(&q->failed) && !failed;
			MIX_STORE(&q->failed, failed);
			__atomic_exchange_n(&q->sleeping, 1, __ATOMIC_SEQ_CST);
			if (resumed && send(fds[i].fd, "r", 1, MSG_NOSIGNAL) != 1 &&
			    errno != EPIPE && errno != ECONNRESET) perror("mix: resuming PCM");
			if (pcm && !MIX_LOAD(&q->playing)) continue;
			if (MIX_LOAD(&q->written) != MIX_LOAD(&q->read)) busy = true;
		}
		/* One owner for the stream and its playback switch. Apply both
		 * controls before the first write, including a reconnect. If
		 * BlueALSA refuses the mute, never send audible samples anyway. */
		if (!failed && !aout_device_mixed(route.device) &&
		    (out.pcm ? controls : busy)) {
			control_failed = !btvol_apply(route.device, route.bt);
			if (control_failed) {
				fprintf(stderr, "mix: cannot set volume and mute on %s\n", route.device);
				failed = true;
			}
		}
		if (!failed && (!busy || !route.device[0])) {
			busy = false;
			prog.gap = true;
			if (out.pcm && mix_clock() - last >= MIX_LINGER_MS * (uint64_t)(MIX_RATE / 1000)) {
				pcm_out_close(&out, true);
				prog.live = false;
			}
			continue;
		}
		if (!failed && !out.pcm) {
			if (pcm_out_open(&out, route.device)) {
				dry_seen = out.dry;
				/* The file is looked for here, before the first block, and
				 * not in the middle of a sound */
				tune_follow_open(&tune, (int)MIX_RATE, !strcmp(route.device, "default"));
				/* Recheck the control socket before taking any samples.
				 * A replacement route may have arrived during open. */
				continue;
			}
			failed = true;
		}
		if (!failed) {
			const bool running = prog.live && !prog.gap;
			enum rendered result = render_lines(fds, inputs, slots, &out, &prog, &tune, &gain, &route);
			if (result == WROTE_FRAMES) {
				recovering = false;
				last = mix_clock();
				count_dry(&out, &dry_seen, &dry, running, route.device);
			} else if (result == WRITE_FAILED) {
				fprintf(stderr, "mix: write to %s failed\n", route.device);
				failed = true;
			}
		}
		if (failed) {
			recovering = true;
			if (out.pcm) pcm_out_close(&out, false);
			gain = 0;
			prog.live = false;
			/* One failure for the whole route. Wake all writers. Never
			 * open a private speaker for one failed headset input. */
			for (int i = 1; i < slots; i++) {
				mix_ring *q = inputs[i].q;
				if (!q) continue;
				MIX_STORE(&q->failed, 1);
				MIX_STORE(&q->read, MIX_LOAD(&q->written));
				MIX_STORE(&q->presented, 0);
				if (__atomic_exchange_n(&q->waiting, 0, __ATOMIC_SEQ_CST) &&
				    send(fds[i].fd, "e", 1, MSG_NOSIGNAL) != 1)
					perror("mix: reporting route failure");
			}
			busy = false;
		}
	}
done:
	if (out.pcm) pcm_out_close(&out, true);
	free(fds); free(inputs);
	return 0;
error:
	if (out.pcm) pcm_out_close(&out, false);
	free(fds); free(inputs);
	return 1;
}
#endif
