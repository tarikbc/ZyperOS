/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MIXBUS_H
#define ZYPEROS_MIXBUS_H

/* The launcher, Diatom and mp4d are separate builds. One SPSC queue per
 * input, stereo S16 at 48 kHz. The socket carries only control and wakeups.
 * Each side owns one cursor. Their unsigned difference survives wrap. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum mix_source { MIX_CONTROL, MIX_GAME, MIX_PLAYER, MIX_MENU, MIX_UI, MIX_PREVIEW, MIX_PCM, MIX_COUNT };
#define MIX_CAP 4096u
#define MIX_PERIOD 480u
typedef struct {
	unsigned read, written, discard, generation, accepted, sleeping, waiting, failed;
	/* End of this source in the hardware queue, in monotonic 48 kHz
	 * frames. No other producer can add to this time. */
	uint64_t presented;
	/* The volume's boost as this source was told it, dB (src/boost.h). A
	 * source never applies it: the worker does, once, to the game and the
	 * music together. */
	int boost;
	unsigned playing;    /* music continues, or an ALSA line has started */
	int16_t data[MIX_CAP * 2];
} mix_ring;

typedef struct {
	mix_ring *q;
	int fd;
	int boost;   /* kept here too, for the ring of the next connection */
	unsigned playing;   /* and this */
} mix_client;

#include "mixlevels.h"
#include "mixsession.h"
#include "btvol.h"

/* Match MP4's 2 dB of headroom (mp4d/dec.c) on a USB Bluetooth headset.
 * The player already takes it in the decoder. Games and Menu Music take
 * it at their output, either here on a direct route or in the worker. */
#define MIX_BT_HEADROOM 0.79432823f

/* On USB Bluetooth, match Menu Music's 50% reference (bgm_gain squares
 * the setting). Fixed independently of the user's menu slider. Apply once
 * to the game and MP4, never to menu music, previews or interface sounds. */
#define MIX_BT_PROGRAM_GAIN 0.25f

static inline bool mix_usb_headset(const char *pcm)
{
	return !strncmp(pcm, "bt_", 3) && getenv("ZYPEROS_USB_BT") != NULL;
}

/* Direct outputs only. MP4 already has its headroom from the decoder. */
static inline float mix_direct_game_gain(const char *pcm, float local)
{
	if (!pcm[0]) return local;
	return mix_usb_headset(pcm) ? MIX_BT_HEADROOM * MIX_BT_PROGRAM_GAIN : 1.0f;
}

static inline const int16_t *mix_direct_player(const char *pcm, const int16_t *in,
                                               int16_t *out, int frames)
{
	if (!mix_usb_headset(pcm)) return in;
	for (int i = 0; i < 2 * frames; i++) out[i] = (int16_t)(in[i] * MIX_BT_PROGRAM_GAIN);
	return out;
}

typedef struct {
	unsigned source;
	btvol_target bt;
	unsigned game;    /* Game Volume, 0 to MIX_LEVELS (src/mixlevels.h) */
	unsigned event;   /* counts what can bring an output back (mix_event) */
	unsigned wake;    /* a sleep invalidates the open PCM even on the same route */
	float local_gain;
	char device[128], link[64];
} mix_request;

#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <unistd.h>
#include <time.h>

static inline bool mix_enabled(void)
{
	const char *name = mix_name();
	return name && name[0];
}

static inline int mix_socket_at(bool server, const char *name)
{
	struct sockaddr_un addr = { .sun_family = AF_UNIX };
	int fd;

	if (!name || !*name || strlen(name) >= sizeof addr.sun_path - 1) {
		errno = EINVAL;
		return -1;
	}
	/* Abstract socket, scoped to one launch.sh session. No stale file. */
	strcpy(addr.sun_path + 1, name);
	fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0) return -1;
	if (server ? (!bind(fd, (struct sockaddr *)&addr, sizeof addr) && !listen(fd, SOMAXCONN))
	           : !connect(fd, (struct sockaddr *)&addr, sizeof addr)) return fd;
	int err = errno;
	close(fd);
	errno = err;
	return -1;
}

static inline int mix_socket(bool server)
{
	return mix_socket_at(server, mix_name());
}

static inline int mix_send(int fd, const mix_request *req, int share)
{
	struct iovec iov = { .iov_base = (void *)req, .iov_len = sizeof *req };
	struct msghdr msg = { .msg_iov = &iov, .msg_iovlen = 1 };
	union { struct cmsghdr align; char buf[CMSG_SPACE(sizeof(int))]; } control;

	if (share >= 0) {
		msg.msg_control = control.buf;
		msg.msg_controllen = sizeof control.buf;
		struct cmsghdr *c = CMSG_FIRSTHDR(&msg);
		c->cmsg_level = SOL_SOCKET;
		c->cmsg_type = SCM_RIGHTS;
		c->cmsg_len = CMSG_LEN(sizeof(int));
		memcpy(CMSG_DATA(c), &share, sizeof share);
	}
	return sendmsg(fd, &msg, MSG_NOSIGNAL) == (ssize_t)sizeof *req ? 0 : -1;
}

#define MIX_LOAD(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define MIX_STORE(p, x) __atomic_store_n((p), (x), __ATOMIC_RELEASE)

static inline bool mix_join_at(mix_client *s, enum mix_source source, float local_gain, const char *name)
{
	mix_request req = { .source = source, .local_gain = local_gain };
	int mem;

	if (s->q) return !__atomic_load_n(&s->q->failed, __ATOMIC_ACQUIRE);
	s->fd = mix_socket_at(false, name);
	if (s->fd < 0) goto fail;
	mem = (int)syscall(SYS_memfd_create, "zyperos-pcm", 1u /* MFD_CLOEXEC */);
	if (mem < 0) goto fail;
	if (!ftruncate(mem, sizeof(mix_ring))) {
		mix_ring *q = mmap(NULL, sizeof *q, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0);
		if (q != MAP_FAILED) {
			q->boost = s->boost;
			q->playing = s->playing;
			if (!mix_send(s->fd, &req, mem)) {
				close(mem);
				s->q = q;
				return true;
			}
			munmap(q, sizeof *q);
		}
	}
	close(mem);
fail:
	perror("mix: joining the output");
	if (s->fd >= 0) close(s->fd);
	return false;
}

static inline bool mix_join_gain(mix_client *s, enum mix_source source, float local_gain)
{
	return mix_join_at(s, source, local_gain, mix_name());
}

static inline bool mix_join(mix_client *s, enum mix_source source)
{
	return mix_join_gain(s, source, 1.0f);
}

/* The boost, told to the worker. It is heard from the next block on. */
static inline void mix_boost(mix_client *s, int db)
{
	s->boost = db;
	if (s->q) MIX_STORE(&s->q->boost, db);
}

/* The music plays: said with the first samples of a play, and taken back when
 * it pauses, stops or has no next track. It is the play that goes on and not
 * one track, so the end of a song and a seek leave it: the game stays at its
 * level until the next samples are there. */
static inline void mix_playing(mix_client *s, bool on)
{
	if (s->playing == on) return;
	s->playing = on;
	if (s->q) MIX_STORE(&s->q->playing, on);
}

/* The worker of this connection is gone. Nothing takes samples from the ring
 * any more, and a new connection needs a new worker, which the launcher
 * starts (mix_route) and then says to every source. */
static inline bool mix_lost(const mix_client *s)
{
	struct pollfd fd = { .fd = s->fd };
	return s->q && poll(&fd, 1, 0) > 0 && (fd.revents & (POLLHUP | POLLERR));
}

static inline unsigned mix_queued(const mix_client *s)
{
	unsigned r = MIX_LOAD(&s->q->read);
	return MIX_LOAD(&s->q->written) - r;
}

static inline uint64_t mix_clock(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 48000 + (uint64_t)ts.tv_nsec * 48 / 1000000;
}

/* A single distance from the decoder's submitted cursor to the
 * consumer. This includes a write in flight exactly once. A new track
 * starts at the discard cursor, even before the worker observes it. */
static inline unsigned mix_outstanding(const mix_client *s, unsigned submitted, bool hardware)
{
	mix_ring *q = s->q;
	if (MIX_LOAD(&q->generation) != MIX_LOAD(&q->accepted))
		return submitted - MIX_LOAD(&q->discard);
	unsigned pending = submitted - MIX_LOAD(&q->read);
	uint64_t end = MIX_LOAD(&q->presented);
	if (!hardware || !end) return pending;
	uint64_t now = mix_clock();
	return pending + (end > now ? (unsigned)(end - now) : 0);
}

static inline unsigned mix_pending(const mix_client *s)
{
	return mix_outstanding(s, MIX_LOAD(&s->q->written), true);
}

/* Return immediately, including when the worker is busy opening a device.
 * Only the player threads below wait for room. */
static inline size_t mix_write(mix_client *s, const int16_t *in, size_t n)
{
	mix_ring *q = s->q;
	unsigned w = MIX_LOAD(&q->written), room = MIX_CAP - (w - MIX_LOAD(&q->read));
	unsigned at = w % MIX_CAP, first = MIX_CAP - at;

	if (n > room) n = room;
	/* Asked at each write: a worker that ended in the middle of a block has
	 * left "sleeping" clear, and no write would ever wake it and find out. */
	if (mix_lost(s)) MIX_STORE(&q->failed, 1);
	if (!n || MIX_LOAD(&q->failed)) return 0;
	if (first > n) first = (unsigned)n;
	memcpy(q->data + 2 * at, in, first * 2 * sizeof *in);
	memcpy(q->data, in + 2 * first, (n - first) * 2 * sizeof *in);
	MIX_STORE(&q->written, w + (unsigned)n);
	/* The reader arms sleeping before checking for data. Either it sees
	 * this write or we see its arm and wake it. */
	if (__atomic_exchange_n(&q->sleeping, 0, __ATOMIC_SEQ_CST) &&
	    send(s->fd, "w", 1, MSG_NOSIGNAL) != 1) {
		perror("mix: notifying output");
		MIX_STORE(&q->failed, 1);
		return 0;
	}
	return n;
}

static inline bool mix_wait(mix_client *s, unsigned below)
{
	struct pollfd fd = { .fd = s->fd, .events = POLLIN };
	char byte;

	__atomic_exchange_n(&s->q->waiting, 1, __ATOMIC_SEQ_CST);
	/* If we disarm our own request there will be no packet. Once the
	 * worker has taken it, consume its reply even if room appeared in
	 * between. Otherwise stale wake packets pile up in the socket. */
	if (MIX_LOAD(&s->q->failed) || mix_queued(s) < below) {
		if (__atomic_exchange_n(&s->q->waiting, 0, __ATOMIC_SEQ_CST))
			return !MIX_LOAD(&s->q->failed);
	}
	int r;
	do r = poll(&fd, 1, -1); while (r < 0 && errno == EINTR);
	if (r <= 0 || !(fd.revents & POLLIN)) return false;
	return recv(s->fd, &byte, 1, 0) == 1 && byte == 'r';
}

static inline bool mix_write_all(mix_client *s, const int16_t *in, int n)
{
	while (n > 0) {
		int k = (int)mix_write(s, in, (unsigned)n);
		if (!k && (MIX_LOAD(&s->q->failed) || !mix_wait(s, MIX_CAP))) return false;
		in += 2 * k;
		n -= k;
	}
	return true;
}

static inline void mix_discard(mix_client *s)
{
	/* Only the consumer advances read, even at a seek. */
	MIX_STORE(&s->q->discard, MIX_LOAD(&s->q->written));
	__atomic_add_fetch(&s->q->generation, 1, __ATOMIC_RELEASE);
}

static inline void mix_leave(mix_client *s, bool drain)
{
	if (!s->q) return;
	while (drain && !MIX_LOAD(&s->q->failed) && mix_queued(s))
		if (!mix_wait(s, 1)) { fprintf(stderr, "mix: lost output draining source\n"); break; }
	munmap(s->q, sizeof *s->q);
	s->q = NULL;
	close(s->fd);
}

/* The launcher's side. mix_route says where the sound goes and starts the
 * worker when none lives; mix_event says that something happened which can
 * bring back an output that failed (a game's start, a PLAY). A wake also
 * retires the pre-suspend stream. The next route carries either event.
 * mix_restarted is true once after a worker took the
 * place of one that ended: the sources have to be told to connect again.
 * mix_failed: the output did not open or stopped taking sound, and nothing is
 * heard until something is tried again (mix_event). */
bool mix_route(const char *device, const char *link, btvol_target bt, unsigned game);
void mix_event(void);
void mix_wake(void);
bool mix_restarted(void);
bool mix_failed(void);
/* Read by the launcher when routing Menu Music. A writer that lost its
 * connection waits for a new worker or permission for a trial write. */
unsigned mix_ready_generation(void);
int mix_worker(int listener);
bool mix_release(void);
/* Keep the listener between the last launcher and the port follower,
 * including when no track or other source currently holds the worker. */
bool mix_handoff(void);

#else
static inline bool mix_enabled(void) { return false; }
static inline bool mix_release(void) { return true; }
static inline bool mix_handoff(void) { return true; }
static inline void mix_event(void) { }
static inline void mix_wake(void) { }
static inline bool mix_restarted(void) { return false; }
static inline bool mix_failed(void) { return false; }
static inline unsigned mix_ready_generation(void) { return 0; }
static inline bool mix_route(const char *device, const char *link, btvol_target bt, unsigned game)
{
	(void)device; (void)link; (void)bt; (void)game;
	return false;
}
#endif
#endif
