/* SPDX-License-Identifier: GPL-3.0-only */
/* One match on two machines. The launcher owns pairing and transfer.
 * Only its local, private broker speaks to the remote device. */
#include "netplay.h"
#include "warmup.h"
#include "../../src/zypernet/zypernet.h"
#include "../../src/zypernet/n64.h"
#include "../../src/zypernet/compare.h"
#include "../../src/cableid.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* How long the other handheld may take to get to the same place, and the
 * broker to take a message once the match runs. The other one sends a pad every
 * frame, and a sign of life each BEAT_MS while it runs none: with two of those
 * not heard it is away (AWAY_MS), which ends nothing. The broker keeps what the
 * two say until each has it (src/zypernet/carry.h), and the match goes on from
 * the same frame. LOOK_MS is a picture's time, after which the frame loop looks
 * at its own keys again. */
enum { SETUP_MS = 120000, PLAY_MS = 5000, BEAT_MS = 1000, AWAY_MS = 2 * BEAT_MS, LOOK_MS = 16 };

static struct {
	zn_config cfg;
	zn_session *session;
	zn_rom agreed;
	diatom_core *core;
	bool (*leave)(void);
	int fd, file;
	void *bytes;
	size_t size;
	char game[PATH_MAX];
	zn_pad pads[ZN_PORTS];
	bool offered, paused, playing;
	int64_t heard, said;
	unsigned ticks;
	diatom_match_end over;
	bool gpu;                   /* both draw with one, in this system's match */
	zn_sum sum;                 /* what was seen of the memory so far, a part a frame */
	bool unseen;                /* the core gave no memory to look at */
	/* For the line at the end, in microseconds: when this frame began to wait
	 * for the other handheld, and what was spent on it, here and on the look
	 * at the memory */
	int64_t waits_since;
	struct { unsigned waited; int64_t wait, wait_most, core, core_most, look, look_most; } cost;
} m = { .fd = -1, .file = -1, .bytes = MAP_FAILED };

static int64_t now_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static int64_t now_ms(void) { return now_us() / 1000; }

/* `us` more in `sum`, and in `most` if it is the longest */
static void spent(int64_t us, int64_t *sum, int64_t *most)
{
	*sum += us;
	if (us > *most) *most = us;
}

static bool over(diatom_match_end why)
{
	if (!m.over) m.over = why;
	return false;
}

/* What a failure of the session means to the player. The peer's words are
 * wrong only when its game is another one. */
static bool failed(enum zn_result r)
{
	if (!m.over) fprintf(stderr, "diatom: ZyperNet %s at tick %u\n", zn_message(r), m.ticks);
	return over(r == ZN_IO ? MATCH_LOST : MATCH_DIFFERS);
}

/* Everything is waited for here while the match is set up, and `leave` is
 * asked meanwhile. In a match only a whole message that is here is read, and
 * one is sent into a socket that holds a few of them at most, so nothing
 * waits. */
static bool transfer(const uint8_t *src, uint8_t *dst, size_t n)
{
	int64_t end = now_ms() + (m.playing ? PLAY_MS : SETUP_MS);
	while (n) {
		ssize_t got = src ? send(m.fd, src, n, MSG_NOSIGNAL | MSG_DONTWAIT)
		                  : recv(m.fd, dst, n, MSG_DONTWAIT);
		if (got > 0) {
			n -= (size_t)got;
			if (src) src += got;
			else dst += got;
			continue;
		}
		if (!got) return false;
		if (errno == EINTR) continue;
		if (errno != EAGAIN && errno != EWOULDBLOCK) return false;
		if (now_ms() >= end || (m.leave && m.leave() && !over(MATCH_LEFT))) return false;
		struct pollfd p = { m.fd, src ? POLLOUT : POLLIN, 0 };
		if (poll(&p, 1, LOOK_MS) < 0 && errno != EINTR) return false;
	}
	return true;
}

static bool send_bytes(const void *p, size_t n)
{
	if (!transfer(p, NULL, n)) return false;
	m.said = now_ms();
	return true;
}

static bool recv_bytes(void *p, size_t n)
{
	if (!transfer(NULL, p, n)) return false;
	m.heard = now_ms();
	return true;
}

static bool readable(size_t n)
{
	int bytes;
	return !ioctl(m.fd, FIONREAD, &bytes) && bytes >= 0 && (size_t)bytes >= n;
}

/* The launcher's broker and no other: its socket, in a folder that only this
 * user can enter */
static bool broker_address(const char *path, struct sockaddr_un *addr)
{
	struct stat st;
	*addr = (struct sockaddr_un){ .sun_family = AF_UNIX };
	if (!path || *path != '/' || strlen(path) >= sizeof addr->sun_path) return false;
	strcpy(addr->sun_path, path);
	char *slash = strrchr(addr->sun_path, '/');
	*slash = 0;
	if (lstat(addr->sun_path, &st) || !S_ISDIR(st.st_mode) ||
	    st.st_uid != geteuid() || (st.st_mode & 077)) return false;
	*slash = '/';
	return !lstat(path, &st) && S_ISSOCK(st.st_mode) &&
	       st.st_uid == geteuid() && !(st.st_mode & 077);
}

static bool connect_broker(const char *path)
{
	struct sockaddr_un addr;
	if (!broker_address(path, &addr)) return false;
	m.fd = socket(AF_UNIX, SOCK_STREAM, 0);
	return m.fd >= 0 && !fcntl(m.fd, F_SETFD, FD_CLOEXEC) &&
	       !connect(m.fd, (struct sockaddr *)&addr, sizeof addr);
}

/* The DS transport preserves individual packets. This is a separate
 * client of the broker and does not enter the frame lockstep protocol. */
bool diatom_radio_attach(diatom_core *c, const char *path, unsigned seat)
{
	struct sockaddr_un addr;
	if (!c || !c->zn_radio || !c->zn_radio_alive || seat > 1 || !broker_address(path, &addr)) return false;
	int radio = socket(AF_UNIX, SOCK_SEQPACKET, 0);
	if (radio < 0) return false;
	if (fcntl(radio, F_SETFD, FD_CLOEXEC) || fcntl(radio, F_SETFL, O_NONBLOCK) ||
	    connect(radio, (struct sockaddr *)&addr, sizeof addr) || !c->zn_radio(radio, seat)) {
		close(radio);
		return false;
	}
	return c->zn_radio_alive();
}

/* The core sees only the pad samples chosen by the frame synchronizer. This
 * includes repeated polls and individual bits. */
static void no_poll(void) { }
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id)
{
	if (port >= ZN_PORTS) return 0;
	const zn_pad *p = &m.pads[port];
	if (device == RETRO_DEVICE_ANALOG && index <= RETRO_DEVICE_INDEX_ANALOG_RIGHT) {
		if (id == RETRO_DEVICE_ID_ANALOG_X) return index ? p->rx : p->x;
		if (id == RETRO_DEVICE_ID_ANALOG_Y) return index ? p->ry : p->y;
		return 0;
	}
	if (device != RETRO_DEVICE_JOYPAD || index) return 0;
	if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t)p->buttons;
	return id < 16 && (p->buttons & (1u << id));
}

/* Part `part` of `parts` of the console's memory and of its save, into the
 * sum. A serialized state is not for this: it may contain addresses. */
static void look_at(unsigned part, unsigned parts)
{
	for (int i = 0; i < 2; i++) {
		const unsigned id = i ? RETRO_MEMORY_SAVE_RAM : RETRO_MEMORY_SYSTEM_RAM;
		const size_t n = m.core->get_memory_size(id);
		const void *p = m.core->get_memory_data(id);
		if (i && !n) continue;
		if (!n || !p) m.unseen = true;
		else zn_sum_part(&m.sum, p, n, part, parts);
	}
}

static bool run(const zn_pad inputs[ZN_PORTS], bool replay)
{
	(void)replay; /* ZN_DELAY has none */
	memcpy(m.pads, inputs, sizeof m.pads);
	const int64_t t0 = now_us();
	m.core->run();
	const int64_t t1 = now_us();
	look_at(m.ticks % ZN_INTERVAL, ZN_INTERVAL);
	spent(t1 - t0, &m.cost.core, &m.cost.core_most);
	spent(now_us() - t1, &m.cost.look, &m.cost.look_most);
	m.ticks++;
	return true;
}

/* All of the memory before the first frame. From then on run() has looked at
 * each part once by the time the session asks, once an interval. */
static bool digest(uint8_t out[32])
{
	_Static_assert(sizeof m.sum.lane == 32, "the sum is the digest");
	if (!m.playing) look_at(0, 1);
	memcpy(out, m.sum.lane, 32);
	return !m.unseen;
}

/* Keep one read-only mapping of the agreed cartridge until unload. For
 * FCEUmm on Linux use that same open file, including if the broker exits. */
static void *map_file(int file, size_t max, size_t *n)
{
	struct stat st;
	if (file < 0 || fstat(file, &st) || !S_ISREG(st.st_mode) ||
	    st.st_size <= 0 || (uint64_t)st.st_size > max) return MAP_FAILED;
	*n = (size_t)st.st_size;
	return mmap(NULL, *n, PROT_READ, MAP_PRIVATE, file, 0);
}

static enum zn_system system_of(const char *name)
{
	static const struct { const char *name; enum zn_system system; } all[] = {
		{ "nes", ZN_NES }, { "snes", ZN_SNES }, { "gba", ZN_GBA },
		{ "gb", ZN_GB }, { "gbc", ZN_GBC }, { "n64", ZN_N64 },
	};
	for (size_t i = 0; i < sizeof all / sizeof *all; i++)
		if (name && !strcmp(name, all[i].name)) return all[i].system;
	return 0;
}

bool diatom_match_system(const char *system) { return system_of(system) != 0; }

static bool digest_file(const char *path, uint8_t out[32])
{
	size_t n = 0;
	int file = open(path, O_RDONLY | O_CLOEXEC);
	void *image = map_file(file, 64 * 1024 * 1024, &n);
	if (file >= 0) close(file);
	if (image == MAP_FAILED) return false;
	cableid_sha256(image, n, out);
	munmap(image, n);
	return true;
}

bool diatom_match_open(const char *system, unsigned seat, const char *socket, const char *library,
                       const char *game, bool gpu, bool (*leave)(void))
{
	char profile[128];
	const zn_link link = { send_bytes, recv_bytes, readable, NULL };

	diatom_match_close();
	m.leave = leave;
	m.cfg = (zn_config){ .host = !seat, .system = system_of(system), .mode = ZN_DELAY };
	const bool n64 = m.cfg.system == ZN_N64;
	if (!m.cfg.system || seat >= ZN_PORTS || !realpath(game, m.game) || !digest_file(library, m.cfg.core))
		return over(MATCH_REFUSED);
	/* What both must agree on beside the core: how the game starts, its
	 * options, that each end says when it is paused, and how the memory is
	 * compared */
	m.gpu = n64 && gpu;
	snprintf(profile, sizeof profile, "diatom-zn-3 %s joypad joypad cold %d",
	         !n64 ? "defaults" : m.gpu ? "glide64-hle-1" : "angrylion-cxd4-2", WARMUP_FRAMES);
	cableid_sha256(profile, strlen(profile), m.cfg.settings);
	m.file = open(m.game, O_RDONLY | O_CLOEXEC);
	m.bytes = map_file(m.file, zn_rom_limit(m.cfg.system), &m.size);
	if (m.bytes == MAP_FAILED || (n64 && !zn_n64_valid(m.bytes, m.size))) return over(MATCH_REFUSED);
	if (!connect_broker(socket)) return over(MATCH_LOST);
	enum zn_result r = zn_open(&m.session, &link, &m.cfg, (zn_rom){ m.bytes, m.size }, &m.agreed);
	return r == ZN_OK || failed(r);
}

bool diatom_match_start(diatom_core *core)
{
	struct retro_system_info info = {0};
	struct retro_game_info game = { .path = m.game };
	const bool n64 = m.cfg.system == ZN_N64;
	const char *expected = n64 ? "ParaLLEl N64" :
	                       m.cfg.system == ZN_NES ? "FCEUmm" : m.cfg.system == ZN_SNES ? "Snes9x 2010" : "mGBA ZyperNet";

	core->get_system_info(&info);
	if (!info.library_name || strcmp(info.library_name, expected)) return over(MATCH_REFUSED);
#define OPTION(key, value) if (!diatom_options_set(key, value)) return over(MATCH_REFUSED);
	if (m.gpu) {
		/* Each end's GPU draws its own picture, as in a game alone. None of
		 * it may get into the console's memory, which a core without this
		 * cannot promise. */
		if (!core->zn_same_memory) {
			fprintf(stderr, "diatom: ZyperNet: this core cannot keep the GPU's pixels out of the console\n");
			return over(MATCH_REFUSED);
		}
		core->zn_same_memory(true);
		ZN_N64_GPU_OPTIONS(OPTION)
	} else if (n64) {
		ZN_N64_OPTIONS(OPTION)
	}
#undef OPTION
	m.core = core;
	core->set_input_poll(no_poll);
	core->set_input_state(input);
	if (info.need_fullpath) {
#ifdef __linux__
		snprintf(m.game, sizeof m.game, "/proc/self/fd/%d", m.file);
#endif
	} else {
		game.data = m.agreed.data;
		game.size = m.agreed.size;
	}
	if (!strcmp(expected, "mGBA ZyperNet")) game.meta = m.cfg.host ? "zypernet:1" : "zypernet:2";
	/* The way of drawing that the two agreed on, and no other */
	if (!diatom_core_start_verified(core, &game) || diatom_hw_active() != m.gpu) return over(MATCH_REFUSED);
	for (unsigned i = 0; i < 4; i++)
		if (i < ZN_PORTS || n64)
			core->set_controller_port_device(i, i < ZN_PORTS ? RETRO_DEVICE_JOYPAD : RETRO_DEVICE_NONE);
	return true;
}

bool diatom_match_ready(double fps)
{
	const zn_core ops = { .run = run, .digest = digest };
	if (!(fps >= 1 && fps <= 1000)) return over(MATCH_REFUSED);
	enum zn_result r = zn_ready(m.session, &ops, (uint32_t)llround(fps * 1000000));
	if (r != ZN_OK) return failed(r);
	m.playing = true;
	m.heard = m.said = now_ms();
	return true;
}

bool diatom_match_offered(void) { return m.offered; }

void diatom_match_offer(void)
{
	zn_pad local = {0};
	local.buttons = m.cfg.system == ZN_N64
		? diatom_env_local_controls(&local.x, &local.y, &local.rx, &local.ry)
		: diatom_env_local_pad();
	local.buttons &= zn_buttons(m.cfg.system);
	/* MENU and START are the way home, and no START of the game's */
	if (diatom_env_input_state() & DIATOM_BIT(DIATOM_BTN_MENU))
		local.buttons &= ~(1u << RETRO_DEVICE_ID_JOYPAD_START);
	enum zn_result r = zn_offer(m.session, local);
	m.offered = r == ZN_OK;
	if (r != ZN_OK) failed(r);
}

/* Whether more can come: the broker closes its end once the match is over.
 * After turn(), which has read what there is */
static bool there(void)
{
	char c;
	struct pollfd p = { m.fd, POLLIN, 0 };
	if (poll(&p, 1, 0) > 0 && ((p.revents & (POLLHUP | POLLERR | POLLNVAL)) ||
	                           recv(m.fd, &c, 1, MSG_PEEK | MSG_DONTWAIT) == 0)) return failed(ZN_IO);
	return true;
}

/* Each end says where it stands again and again while it sends no pad, so
 * that a silence is always the link's. Not behind more of them than the broker
 * takes: it has those for the other one, for as long as the link is broken. */
static bool beat(void)
{
	struct pollfd p = { m.fd, POLLOUT, 0 };
	if (now_ms() - m.said < BEAT_MS || poll(&p, 1, 0) <= 0) return true;
	enum zn_result r = zn_say(m.session, m.paused);
	return r == ZN_OK || failed(r);
}

static diatom_match_turn turn(void)
{
	enum zn_result r = zn_turn(m.session);
	if (r == ZN_OK) return MATCH_RUN;
	if (r == ZN_WAITING && now_ms() - m.heard < AWAY_MS) {
		if (m.offered && !m.paused && !m.waits_since) m.waits_since = now_us();
		return MATCH_WAIT;
	}
	/* The other player's menu is no wait for the link or the console, and a
	 * broken link is the broker's to say */
	m.waits_since = 0;
	if (r == ZN_WAITING || r == ZN_AWAY) return MATCH_AWAY;
	failed(r);
	return MATCH_OVER;
}

diatom_match_turn diatom_match_look(bool wait)
{
	diatom_match_turn t = m.over ? MATCH_OVER : turn();
	if (t == MATCH_RUN || t == MATCH_OVER || !wait) return t;
	struct pollfd p = { m.fd, POLLIN, 0 };
	if (poll(&p, 1, LOOK_MS) < 0 && errno != EINTR) {
		failed(ZN_IO);
		return MATCH_OVER;
	}
	return turn();
}

void diatom_match_run(void)
{
	if (m.waits_since) {
		m.cost.waited++;
		spent(now_us() - m.waits_since, &m.cost.wait, &m.cost.wait_most);
		m.waits_since = 0;
	}
	enum zn_result r = zn_frame(m.session);
	m.offered = false;
	if (r != ZN_OK) failed(r);
}

void diatom_match_pause(bool paused)
{
	m.paused = paused;
	m.waits_since = 0;
	if (m.over || !m.playing) return;
	enum zn_result r = zn_say(m.session, paused);
	if (r != ZN_OK) failed(r);
}

bool diatom_match_alive(void)
{
	return diatom_match_look(false) != MATCH_OVER && beat() && there();
}

bool diatom_match_away(void) { return !m.over && turn() == MATCH_AWAY; }
bool diatom_match_menu(void) { return !m.over && zn_turn(m.session) == ZN_AWAY; }
int diatom_match_fd(void) { return m.fd; }
diatom_match_end diatom_match_over(void) { return m.over; }

/* What a match cost, for a report of a slow one: a link that is late shows in
 * the waits, a console that is slow in its own frames. */
static void say_cost(void)
{
	if (!m.ticks) return;
#define MS(us) (double)(us) / 1000
	printf("diatom: ZyperNet match: %u frames; %u waited for the other handheld, %.0f ms in all, %.1f at most; "
	       "this console %.2f ms a frame, %.1f at most; comparing %.3f, %.3f at most\n", m.ticks, m.cost.waited,
	       MS(m.cost.wait), MS(m.cost.wait_most), MS(m.cost.core) / m.ticks, MS(m.cost.core_most),
	       MS(m.cost.look) / m.ticks, MS(m.cost.look_most));
#undef MS
}

void diatom_match_close(void)
{
	say_cost();
	zn_close(m.session);
	if (m.fd >= 0) close(m.fd);
	if (m.bytes != MAP_FAILED) munmap(m.bytes, m.size);
	if (m.file >= 0) close(m.file);
	memset(&m, 0, sizeof m);
	m.fd = m.file = -1;
	m.bytes = MAP_FAILED;
}
