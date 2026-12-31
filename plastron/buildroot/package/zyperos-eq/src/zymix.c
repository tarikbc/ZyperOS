/* SPDX-License-Identifier: GPL-3.0-only */
/* ALSA playback for ports and Java Sound. Each open line has its own
 * queue. The plug above it converts the program's rate and channels.
 * For a save, zyrelay closes this whole PCM, including its mappings.
 * SoundRelay does the same for every Java Clip and SourceDataLine. */
#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <alsa/pcm_external.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <stddef.h>
#include "mixbus.h"
#include "eqdsp.h"

/* A 32-bit port shares these exact offsets with a 64-bit worker. */
_Static_assert(sizeof(mix_request) == 224 && offsetof(mix_request, device) == 32, "mix request ABI");
_Static_assert(sizeof(mix_ring) == 16432 && offsetof(mix_ring, data) == 48, "mix ring ABI");
#define SETTINGS_BYTES (local_levels() ? sizeof(eq_share) : offsetof(eq_share, pop_seq))

typedef struct {
	snd_pcm_ioplug_t io;
	mix_client bus;
	char *session;
	int ep, kick;
	unsigned min;
	snd_pcm_uframes_t boundary;
	uint64_t submitted;
	eq_state eq;
	const volatile eq_share *settings;
} line;

static void disconnect(line *l)
{
	if (l->bus.q) {
		epoll_ctl(l->ep, EPOLL_CTL_DEL, l->bus.fd, NULL);
		mix_leave(&l->bus, false);
	}
	l->submitted = 0;
}

/* One persistent poll descriptor, also through a prepare. A socket
 * reply wakes a full line. The eventfd makes room level-triggered for
 * clients that poll before their first write or cache the descriptor. */
static bool arm(line *l)
{
	eventfd_t value;
	char msg;
	mix_ring *q = l->bus.q;

	if (!q) return false;
	while (recv(l->bus.fd, &msg, 1, MSG_DONTWAIT) == 1) {}
	if (eventfd_read(l->kick, &value) && errno != EAGAIN) return false;
	__atomic_exchange_n(&q->waiting, 1, __ATOMIC_SEQ_CST);
	unsigned pending = mix_queued(&l->bus);
	if (MIX_LOAD(&q->failed) || pending + l->min > l->io.buffer_size) return false;
	return eventfd_write(l->kick, 1) == 0;
}

static int prepare(snd_pcm_ioplug_t *io)
{
	line *l = io->private_data;
	struct epoll_event ev = { .events = EPOLLIN };

	if (l->bus.q && (l->submitted || mix_lost(&l->bus))) disconnect(l);
	if (!l->bus.q) {
		l->bus.playing = 0;
		if (!mix_join_at(&l->bus, MIX_PCM, 1.0f, l->session)) return -ENODEV;
		if (epoll_ctl(l->ep, EPOLL_CTL_ADD, l->bus.fd, &ev)) {
			int err = errno;
			disconnect(l);
			return -err;
		}
	}
	eq_init(&l->eq, 48000);
	arm(l);
	return 0;
}

static int start(snd_pcm_ioplug_t *io)
{
	line *l = io->private_data;
	if (!l->bus.q) return -EBADFD;
	mix_playing(&l->bus, true);
	/* Writes before start filled the ring while the worker skipped it. */
	return send(l->bus.fd, "w", 1, MSG_NOSIGNAL) == 1 ? 0 : -errno;
}

static int stop(snd_pcm_ioplug_t *io)
{
	line *l = io->private_data;
	mix_playing(&l->bus, false);
	if (l->bus.q && l->submitted) {
		mix_discard(&l->bus);
		disconnect(l);
	}
	return 0;
}

static snd_pcm_sframes_t pointer(snd_pcm_ioplug_t *io)
{
	line *l = io->private_data;
	if (!l->bus.q) return 0;
	if (mix_lost(&l->bus)) return -EPIPE;
	/* A whole buffer can play between two calls. Use ALSA's boundary,
	 * so a complete turn of the ring still advances the hardware cursor. */
	return (snd_pcm_sframes_t)((l->submitted - mix_queued(&l->bus)) % l->boundary);
}

static int delay(snd_pcm_ioplug_t *io, snd_pcm_sframes_t *frames)
{
	line *l = io->private_data;
	*frames = l->bus.q ? (snd_pcm_sframes_t)mix_pending(&l->bus) : 0;
	return 0;
}

static int sw_params(snd_pcm_ioplug_t *io, snd_pcm_sw_params_t *params)
{
	line *l = io->private_data;
	snd_pcm_uframes_t min;
	int r = snd_pcm_sw_params_get_avail_min(params, &min);
	if (r < 0) return r;
	if ((r = snd_pcm_sw_params_get_boundary(params, &l->boundary)) < 0) return r;
	l->min = min > io->buffer_size ? io->buffer_size : min;
	if (l->bus.q) arm(l);
	return 0;
}

static snd_pcm_sframes_t transfer(snd_pcm_ioplug_t *io, const snd_pcm_channel_area_t *areas,
                                snd_pcm_uframes_t offset, snd_pcm_uframes_t size)
{
	line *l = io->private_data;
	int16_t buf[2 * MIX_CAP];
	int8_t bands[EQ_BANDS], gain;
	const uint8_t *p = (const uint8_t *)areas[0].addr + (areas[0].first + offset * areas[0].step) / 8;

	if (!l->bus.q || mix_lost(&l->bus)) return -EPIPE;
	if (areas[0].step != 32 || size > MIX_CAP) return -EINVAL;
	if (MIX_LOAD(&l->bus.q->failed)) { arm(l); return -EAGAIN; }
	if (size > MIX_CAP - mix_queued(&l->bus)) size = MIX_CAP - mix_queued(&l->bus);
	if (!size) { arm(l); return -EAGAIN; }
	memcpy(buf, p, size * 4);
	if (eq_share_read(l->settings, bands, &gain)) {
		if (!l->submitted) eq_jump(&l->eq, bands);
		else eq_set(&l->eq, bands);
		/* The mix applies gain and limiting to the sum exactly once. */
		mix_boost(&l->bus, local_levels() && !__atomic_load_n(&l->settings->external, __ATOMIC_ACQUIRE) ?
		          local_value(__atomic_load_n(&l->settings->local_red, __ATOMIC_ACQUIRE)) : gain);
	}
	eq_run(&l->eq, buf, (int)size);
	size_t n = mix_write(&l->bus, buf, size);
	l->submitted += n;
	arm(l);
	return n ? (snd_pcm_sframes_t)n : -EAGAIN;
}

static int revents(snd_pcm_ioplug_t *io, struct pollfd *p, unsigned n, unsigned short *events)
{
	line *l = io->private_data;
	(void)p; (void)n;
	*events = !l->bus.q || mix_lost(&l->bus) ? POLLERR : arm(l) ? POLLOUT : 0;
	return 0;
}

static int drain(snd_pcm_ioplug_t *io)
{
	line *l = io->private_data;
	if (!l->bus.q || !l->submitted) return 0;
	if (!l->bus.playing && start(io) < 0) return -EPIPE;
	while (mix_queued(&l->bus)) {
		if (MIX_LOAD(&l->bus.q->failed) || mix_lost(&l->bus)) return -EPIPE;
		if (io->nonblock) { arm(l); return -EAGAIN; }
		if (!mix_wait(&l->bus, 1)) return -EPIPE;
	}
	return 0;
}

static int release(snd_pcm_ioplug_t *io)
{
	line *l = io->private_data;
	disconnect(l);
	if (l->settings) munmap((void *)l->settings, SETTINGS_BYTES);
	if (l->kick >= 0) close(l->kick);
	if (l->ep >= 0) close(l->ep);
	free(l->session);
	free(l);
	return 0;
}

static const snd_pcm_ioplug_callback_t callbacks = {
	.start = start, .stop = stop, .pointer = pointer, .transfer = transfer,
	.prepare = prepare, .sw_params = sw_params, .poll_revents = revents,
	.drain = drain, .delay = delay, .close = release
};

SND_PCM_PLUGIN_DEFINE_FUNC(zymix)
{
	static const unsigned access[] = { SND_PCM_ACCESS_MMAP_INTERLEAVED, SND_PCM_ACCESS_RW_INTERLEAVED };
	static const unsigned format = SND_PCM_FORMAT_S16_LE;
	const char *session, *path = getenv("ZYPEROS_EQ_FILE");
	snd_config_t *id;
	(void)root;
	if (stream != SND_PCM_STREAM_PLAYBACK || snd_config_search(conf, "session", &id) < 0 ||
	    snd_config_get_string(id, &session) < 0 || !*session) return -EINVAL;
	line *l = calloc(1, sizeof *l);
	if (!l) return -ENOMEM;
	l->session = strdup(session);
	l->ep = epoll_create1(EPOLL_CLOEXEC);
	l->kick = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
	l->min = 1;
	snd_pcm_ioplug_t *io = &l->io;
	io->private_data = l;
	if (!l->session || l->ep < 0 || l->kick < 0 ||
	    epoll_ctl(l->ep, EPOLL_CTL_ADD, l->kick, &(struct epoll_event){ .events = EPOLLIN })) {
		int e = errno;
		release(io);
		return -e;
	}
	int fd = open(path && *path ? path : EQ_SHARE_PATH, O_RDONLY | O_CLOEXEC);
	if (fd >= 0) {
		struct stat st;
		if (!fstat(fd, &st) && st.st_size >= (off_t)SETTINGS_BYTES) {
			void *map = mmap(NULL, SETTINGS_BYTES, PROT_READ, MAP_SHARED, fd, 0);
			if (map != MAP_FAILED) l->settings = map;
		}
		close(fd);
	}
	io->version = SND_PCM_IOPLUG_VERSION;
	io->flags = SND_PCM_IOPLUG_FLAG_BOUNDARY_WA;
	io->name = "ZyperOS game audio";
	io->callback = &callbacks;
	io->poll_fd = l->ep;
	io->poll_events = POLLIN;
	int e = snd_pcm_ioplug_create(io, name, stream, mode);
	if (e < 0) { release(io); return e; }
	if ((e = snd_pcm_ioplug_set_param_list(io, SND_PCM_IOPLUG_HW_ACCESS, 2, access)) < 0 ||
	    (e = snd_pcm_ioplug_set_param_list(io, SND_PCM_IOPLUG_HW_FORMAT, 1, &format)) < 0 ||
	    (e = snd_pcm_ioplug_set_param_minmax(io, SND_PCM_IOPLUG_HW_CHANNELS, 2, 2)) < 0 ||
	    (e = snd_pcm_ioplug_set_param_minmax(io, SND_PCM_IOPLUG_HW_RATE, 48000, 48000)) < 0 ||
	    (e = snd_pcm_ioplug_set_param_minmax(io, SND_PCM_IOPLUG_HW_PERIOD_BYTES, 4, MIX_CAP * 2)) < 0 ||
	    (e = snd_pcm_ioplug_set_param_minmax(io, SND_PCM_IOPLUG_HW_BUFFER_BYTES, 8, MIX_CAP * 4)) < 0 ||
	    (e = snd_pcm_ioplug_set_param_minmax(io, SND_PCM_IOPLUG_HW_PERIODS, 2, MIX_CAP)) < 0) {
		snd_pcm_ioplug_delete(io);
		return e;
	}
	*pcmp = io->pcm;
	return 0;
}
SND_PCM_PLUGIN_SYMBOL(zymix);
