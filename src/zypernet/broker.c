/* SPDX-License-Identifier: GPL-3.0-only */
/* One session: with another handheld (--host, --join), or with a browser
 * (--browser) that plays the game shared at --share (stream.h) or a DS of its
 * own (ds.h). The launcher supplies only local paths and keeps stdin open.
 * Its first line is SESSION and the ID of --session, which the share of a
 * running game has too. What a browser session says next is in web.h.
 *
 * Between two handhelds: WAIT; VERSION 1 or 0 as one with another version of
 * this protocol comes or goes; PEER with the other one's
 * name, and the host's system and title, once it is in; COPY and COPIED with
 * the bytes, when the guest has no copy of the game; OWN and where the guest's
 * is (below), on a Game Boy and a DS; READY system. Two Game Boys
 * run a game each: after READY, UP from the
 * launcher on stdin once its own game is out of the way, and LINKED with the
 * game's end of the cable between them. The guest picked
 * the host by its name before this program started, and that is the last thing
 * that a player is asked: the first ZyperOS handheld that joins is in. Only through a relay, which others run, are two codes compared
 * first (PAIR).
 *
 * The private directory and the Diatom process belong to the launcher. No
 * persistent keys or saves. */
#include "profiles.h"
#include "n64.h"
#include "peer.h"
#include "radio.h"
#include "door.h"
#include "ds.h"
#include "gameshare.h"
#include "stream.h"
#include "room.h"
#include "cartridge.h"
#include "cableid.h"
#include "diatom.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <limits.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

enum { WAITING = 4, PORT = 56396, SETUP_MS = 120000, FIND_MS = 1000, SEEN_MS = 3500, PROBE = 16, TITLE = 64, NAME = 24, PIECE = 32768 };
/* Of what two handhelds say to each other, from the search on. Another one is
 * told apart by its digit, in the first four bytes of each packet. */
#define WIRE '4'
#define FOREVER INT64_MAX

static struct {
	bool host, direct, browser, open, hotspot, again, explicit_port;
	const char *web, *lang, *label, *name, *theme, *share, *session;
	const char *relay;
	const char *dir, *rom, *core, *cores, *library;
	unsigned system, port;
	struct in_addr own, other, mask;
} cfg;

/* The expected cartridge, from this session's paired host. The CRC is
 * only a fast local ZIP index filter. The full SHA-256 decides identity. */
static struct {
	char title[TITLE];
	uint32_t size, crc;
	uint8_t sha[32];
} wanted;

/* A linked Game Boy: the other one goes on with the game it has, and the two
 * games' own connection, which ends with this program however that ends */
static bool brings;
static volatile sig_atomic_t games = -1;

static struct sockaddr_un local = { .sun_family = AF_UNIX };
static char game_path[PATH_MAX];
static volatile sig_atomic_t own_game, own_socket;

static void cleanup(void)
{
	if (games >= 0) shutdown(games, SHUT_RDWR);
	radio_cartridge_close();
	if (own_socket) unlink(local.sun_path);
	if (own_game) unlink(game_path);
}

static void cancel(int sig)
{
	(void)sig;
	if (peer_leave()) return;      /* the other one is told first */
	cleanup();
	_exit(0);
}

static int64_t now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* Every network wait includes the launcher pipe. A reply outside a prompt
 * cannot be saved up as approval for the next one. */
static int wait_until(int fd, short events, int second, int64_t end)
{
	struct pollfd p[] = { { fd, events, 0 }, { second, POLLIN, 0 }, { STDIN_FILENO, POLLIN, 0 }, { peer_leaving(), POLLIN, 0 } };
	for (;;) {
		int64_t left = end - now();
		if (left <= 0) return 0;
		int n = poll(p, 4, left > INT_MAX ? -1 : (int)left);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) return n;
		if (p[2].revents || p[3].revents) return -1;
		if (p[0].revents & events) return 1;
		return p[1].revents & POLLIN ? 2 : -1;
	}
}

/* The launcher's next line, `word` and nothing else, while the other one is there */
static bool launcher_says(const char *word)
{
	char line[5];
	size_t used = 0;
	int64_t end = now() + SETUP_MS;
	while (used < sizeof line && peer_wait_answer(end)) {
		ssize_t n = read(STDIN_FILENO, line + used, sizeof line - used);
		if (n <= 0) return false;
		used += (size_t)n;
		if (memchr(line, '\n', used)) return used == strlen(word) && !memcmp(line, word, used);
	}
	return false;
}

/* Two codes, for a connection that somebody else carries */
static bool confirm(unsigned code)
{
	struct pollfd p = { STDIN_FILENO, POLLIN, 0 };
	if (poll(&p, 1, 0) != 0) return false;
	printf("PAIR %08u\n", code);
	return launcher_says("YES\n");
}

/* The game on its way to the guest, as the two pages show it: how much there
 * is, then how much has gone, ten times a second at most. */
static struct { size_t total, done; int64_t said; } copy;

static bool copying(size_t n)
{
	copy.total = n;
	copy.done = 0;
	copy.said = now();
	printf("COPY %zu\n", n);
	return true;
}

static void copied(size_t n)
{
	if (!copy.total) return;
	copy.done += n;
	if (copy.done < copy.total && now() - copy.said < 100) return;
	copy.said = now();
	printf("COPIED %zu\n", copy.done);
	if (copy.done >= copy.total) copy.total = 0;
}

/* zn_open has the whole game in one call, and no other message of its size */
static bool send_game(const void *data, size_t n)
{
	const uint8_t *p = data;
	if (n != copy.total) return peer_send(p, n);
	for (size_t part; n; p += part, n -= part) {
		part = n < PIECE ? n : PIECE;
		if (!peer_send(p, part)) return false;
		copied(part);
	}
	return true;
}

static bool recv_game(void *data, size_t n)
{
	uint8_t *p = data;
	if (n != copy.total) return peer_recv(p, n);
	for (size_t part; n; p += part, n -= part) {
		part = n < PIECE ? n : PIECE;
		if (!peer_recv(p, part)) return false;
		copied(part);
	}
	return true;
}

/* The game that the host named, and no other one */
static bool approve(bool sending, size_t n, const uint8_t hash[32])
{
	(void)sending;
	return n == wanted.size && !memcmp(hash, wanted.sha, sizeof wanted.sha) && copying(n);
}

/* The addresses are IPv4 in network order. Discovery is a hint, never
 * authority to disclose a game. Accept only the selected local subnet. */
static bool local_ip(struct in_addr a)
{
	uint32_t ip = ntohl(a.s_addr);
	return ip >> 24 == 127 || ip >> 24 == 10 || ip >> 20 == 0xac1 ||
	       ip >> 16 == 0xc0a8 || ip >> 16 == 0xa9fe;
}

static bool eligible(struct in_addr a)
{
	return local_ip(a) && !((a.s_addr ^ cfg.own.s_addr) & cfg.mask.s_addr) &&
	       (!cfg.other.s_addr || a.s_addr == cfg.other.s_addr);
}

static bool network(void)
{
	struct ifaddrs *list;
	/* A browser is held to the same network as the handheld, whatever its
	 * numbers are (web.c) */
	if ((!cfg.browser && !local_ip(cfg.own)) || getifaddrs(&list)) return false;
	for (struct ifaddrs *it = list; it; it = it->ifa_next) {
		if (!it->ifa_addr || !it->ifa_netmask || it->ifa_addr->sa_family != AF_INET) continue;
		if (((struct sockaddr_in *)it->ifa_addr)->sin_addr.s_addr != cfg.own.s_addr) continue;
		cfg.mask = ((struct sockaddr_in *)it->ifa_netmask)->sin_addr;
		break;
	}
	freeifaddrs(list);
	return cfg.mask.s_addr && (!cfg.other.s_addr || eligible(cfg.other));
}

static int bound(int type, struct in_addr ip, unsigned port)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr = ip };
	int fd = socket(AF_INET, type, 0), one = 1;
	if (fd < 0) return -1;
	if ((type == SOCK_STREAM && setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one)) ||
	    fcntl(fd, F_SETFL, O_NONBLOCK) || bind(fd, (struct sockaddr *)&a, sizeof a)) {
		close(fd);
		return -1;
	}
	return fd;
}

/* Only the selected address gets TCP. Recheck the channel code even on
 * USB or a private relay. */
static int connect_to(int tcp, struct sockaddr_in *a, int64_t end)
{
	int error;
	socklen_t size = sizeof error;
	if (connect(tcp, (struct sockaddr *)a, sizeof *a) &&
	    (errno != EINPROGRESS || wait_until(tcp, POLLOUT, -1, end) != 1 ||
	     getsockopt(tcp, SOL_SOCKET, SO_ERROR, &error, &size) || error)) return -1;
	return tcp;
}

static size_t character(const uint8_t *b, size_t n);
static void title(uint8_t out[TITLE], const char *path);

/* One line of text, whole: what a page can show */
static bool valid(const uint8_t *label, size_t n)
{
	for (size_t i = 0; i < n;) {
		size_t width = character(label + i, n - i);
		if (!width) return false;
		i += width;
	}
	return true;
}

/* A library display name can contain periods. Copy only whole characters,
 * and fall back to the basename if the label resembles a path or includes
 * control bytes. Never turn a label into a path. */
static void display_title(uint8_t out[TITLE])
{
	if (cfg.label && *cfg.label) {
		const uint8_t *label = (const uint8_t *)cfg.label;
		size_t size = strlen(cfg.label), i = 0, kept = 0;
		bool visible = false;
		while (i < size) {
			size_t width = character(label + i, size - i);
			if (!width) break;
			if (i + width < TITLE) {
				kept = i + width;
				if (label[i] != ' ') visible = true;
			}
			i += width;
		}
		if (i == size && visible) {
			memcpy(out, label, kept);
			out[kept] = 0;
			return;
		}
	}
	title(out, cfg.rom);
}

/* The search. A guest knows the host's address, from the cable or from the
 * host's own network, which it just joined, and not when the host is there. So
 * it asks that address, and no other one, with ZND4 and twelve random bytes,
 * and the host answers ZNH4 and those bytes. Neither has a word of who it is
 * or what it plays: that is said once they have met, in TLS. */
static struct {
	int tcp, udp;
	struct sockaddr_in target;
	uint8_t probe[PROBE];
	int64_t next, other;   /* other: until when another version was here */
} find = { .tcp = -1, .udp = -1 };

/* This handheld's own name, with nothing in it that a line cannot have */
static void own_name(uint8_t out[NAME])
{
	const size_t n = cfg.name ? strlen(cfg.name) : 0;
	strcpy((char *)out, n && n < NAME && valid((const uint8_t *)cfg.name, n) ? cfg.name : "ZyperOS");
}

static void find_close(void)
{
	if (find.udp >= 0) close(find.udp);
	if (find.tcp >= 0) close(find.tcp);
	find.udp = find.tcp = -1;
}

static bool find_open(void)
{
	find.target = (struct sockaddr_in){ .sin_family = AF_INET, .sin_port = htons((uint16_t)cfg.port) };
	find.target.sin_addr = cfg.other;
	find.udp = bound(SOCK_DGRAM, cfg.own, cfg.host ? cfg.port : 0);
	if (find.udp < 0) return false;
	if (cfg.host) {
		find.tcp = bound(SOCK_STREAM, cfg.own, cfg.port);
		return find.tcp >= 0 && !listen(find.tcp, WAITING);
	}
	memcpy(find.probe, (char[4]){ 'Z', 'N', 'D', WIRE }, 4);
	return RAND_bytes(find.probe + 4, PROBE - 4) == 1;
}

/* One that speaks another version is here, or has gone */
static void other_version(bool here)
{
	if (here == (find.other != 0)) {
		if (here) find.other = now() + SEEN_MS;
		return;
	}
	find.other = here ? now() + SEEN_MS : 0;
	printf("VERSION %d\n", here);
}

/* To this address, and only to it: a connection, or -1 */
static int reach(struct sockaddr_in *to)
{
	int tcp = bound(SOCK_STREAM, cfg.own, 0);
	if (tcp >= 0 && connect_to(tcp, to, now() + 2 * FIND_MS) < 0) { close(tcp); tcp = -1; }
	return tcp;
}

/* The next one that may be the other handheld: a connection, or -1 when the
 * network went or the launcher did. As long as it takes: the player says when
 * it was long enough. */
static int find_next(void)
{
	for (;;) {
		const bool asks = !cfg.host;
		if (find.other && now() >= find.other) other_version(false);
		if (asks && now() >= find.next) {
			if (sendto(find.udp, find.probe, sizeof find.probe, 0, (struct sockaddr *)&find.target, sizeof find.target) < 0) return -1;
			find.next = now() + FIND_MS;
		}
		const int r = wait_until(find.tcp, POLLIN, find.udp, asks ? find.next : find.other ? find.other : FOREVER);
		if (r < 0) return -1;
		if (!r) continue;
		struct sockaddr_in from;
		socklen_t len = sizeof from;
		if (r == 1) {
			const int fd = accept(find.tcp, (struct sockaddr *)&from, &len);
			if (fd < 0) continue;
			if (eligible(from.sin_addr)) return fd;
			close(fd);
			continue;
		}
		/* Extra byte so an oversized packet also fails. */
		uint8_t b[PROBE + 1];
		const ssize_t n = recvfrom(find.udp, b, sizeof b, 0, (struct sockaddr *)&from, &len);
		if (n != PROBE || !eligible(from.sin_addr) || memcmp(b, cfg.host ? "ZND" : "ZNH", 3)) continue;
		if (cfg.host) {
			/* Another version reads the four bytes and what it asked with */
			if (b[3] != WIRE) other_version(true);
			memcpy(b, (char[4]){ 'Z', 'N', 'H', WIRE }, 4);
			(void)sendto(find.udp, b, PROBE, 0, (struct sockaddr *)&from, len);
			continue;
		}
		if (from.sin_port != find.target.sin_port || memcmp(b + 4, find.probe + 4, PROBE - 4)) continue;
		if (b[3] != WIRE) { other_version(true); continue; }
		const int fd = reach(&from);
		if (fd >= 0) return fd;
	}
}

static bool core_id(const char *path, uint8_t digest[32])
{
	struct stat st;
	unsigned char b[16384];
	unsigned len;
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	EVP_MD_CTX *ctx = EVP_MD_CTX_new();
	bool ok = !fstat(fileno(f), &st) && S_ISREG(st.st_mode) && st.st_size > 0 && ctx &&
	          EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1;
	while (ok) {
		size_t n = fread(b, 1, sizeof b, f);
		if (!n) break;
		ok = EVP_DigestUpdate(ctx, b, n) == 1;
	}
	ok = ok && feof(f) && !ferror(f) && EVP_DigestFinal_ex(ctx, digest, &len) == 1 && len == 32;
	EVP_MD_CTX_free(ctx);
	fclose(f);
	return ok;
}

static bool cartridge(unsigned system, const void *data, size_t n)
{
	if (!data || n > zn_rom_limit(system)) return false;
	switch (system) {
	case ZN_NES: return n >= 16 && !memcmp(data, "NES\x1a", 4);
	case ZN_SNES: return n >= 32768;
	case ZN_N64: return zn_n64_valid(data, n);
	case ZN_GBA: return n >= 192;
	case ZN_GB:
	case ZN_GBC: return n >= 0x150;
	default: return false;
	}
}

static bool extension(const char *path, unsigned system)
{
	const char *ext = strrchr(path, '.');
	return zn_extension(&zn_profiles[system], ext);
}

/* A local ZIP goes through the same member selection as the core. Only
 * the uncompressed cartridge bytes can ever cross the wire. */
static void *load_local(const char *path, unsigned system, size_t *size)
{
	char member[512];
	struct stat st;
	void *data = NULL;
	if (diatom_zip_is(path)) {
		if (lstat(path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0) return NULL;
		if (!diatom_zip_load(path, &data, size, member, sizeof member)) return NULL;
		path = member;
	} else {
		/* Opened first, so the file that is asked is the one that is read:
		 * never a link, and a pipe is not waited for */
		int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
		FILE *f = fd < 0 ? NULL : fdopen(fd, "rb");
		if (!f) {
			if (fd >= 0) close(fd);
			return NULL;
		}
		bool ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0 &&
		          (uint64_t)st.st_size <= zn_rom_limit(system);
		if (ok) {
			*size = (size_t)st.st_size;
			data = malloc(*size);
			ok = data && fread(data, 1, *size, f) == *size && fgetc(f) == EOF && !ferror(f);
		}
		fclose(f);
		if (!ok) { free(data); return NULL; }
	}
	if ((system == ZN_N64 && !zn_n64_normalize(data, *size)) ||
	    !cartridge(system, data, *size) || !extension(path, system)) {
		free(data);
		return NULL;
	}
	return data;
}

/* Keep whole UTF-8 characters. Strip controls, path separators, line
 * separators and direction overrides from the one-line display label.
 * No dependency on the handheld's locale. */
static size_t character(const uint8_t *b, size_t n)
{
	unsigned c = b[0], width;
	if (c < 128) return c >= 32 && c != 127 && c != '/' && c != '\\';
	if (c < 0xc2 || c > 0xf4) return 0;
	width = c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
	if (width > n) return 0;
	c &= 0x7fu >> width;
	for (unsigned i = 1; i < width; i++) {
		if ((b[i] & 0xc0) != 0x80) return 0;
		c = (c << 6) | (b[i] & 0x3f);
	}
	if (c < 0xa0 || (width == 3 && c < 0x800) || (width == 4 && c < 0x10000) ||
	    c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff) || c == 0xfeff || c == 0x061c ||
	    (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e) ||
	    (c >= 0x2060 && c <= 0x206f)) return 0;
	return width;
}

static void title(uint8_t out[TITLE], const char *path)
{
	const char *base = strrchr(path, '/');
	base = base ? base + 1 : path;
	const char *win = strrchr(base, '\\');
	if (win) base = win + 1;
	const char *dot = strrchr(base, '.');
	size_t n = dot ? (size_t)(dot - base) : strlen(base), used = 0;
	while (used < n && used < TITLE - 1) {
		size_t k = character((const uint8_t *)base + used, n - used);
		if (!k) { out[used++] = '_'; continue; }
		if (used + k >= TITLE) break;
		memcpy(out + used, base + used, k);
		used += k;
	}
	out[used] = 0;
}

/* Whether a guest with a game of `mine` links that one to a host's of `theirs`:
 * two editions trade, and a Game Boy's with a Game Boy Color's */
static bool links(unsigned mine, unsigned theirs)
{
	return zn_profiles[mine].cable && zn_profiles[theirs].cable;
}

/* The first thing that each one says in the secured connection: the version,
 * the system, the name and the title. A guest has a system and a title only
 * where it goes on with a game of its own. All of it is for the screen. No
 * path, filename or core supplied by a remote peer ever reaches a file
 * operation. NULL, or why not: the host lets such a one go. */
static const char *greet(unsigned *system)
{
	struct { char magic[4]; uint8_t system, name[NAME], title[TITLE]; } mine = { { 'Z', 'N', 'B', WIRE }, 0, {0}, {0} }, theirs;
	_Static_assert(sizeof mine == 5 + NAME + TITLE, "no padding in what crosses");
	own_name(mine.name);
	if (cfg.host) {
		mine.system = (uint8_t)cfg.system;
		display_title(mine.title);
	}
	if (cfg.host && !peer_send(&mine, sizeof mine)) return "connection";
	if (!peer_recv(theirs.magic, sizeof theirs.magic) || memcmp(theirs.magic, "ZNB", 3)) return "connection";
	if (theirs.magic[3] != WIRE) return "version";
	if (!peer_recv(&theirs.system, sizeof theirs - sizeof theirs.magic) || theirs.system >= ZN_PROFILE_COUNT) return "connection";
	if (!cfg.host && cfg.rom && links(cfg.system, theirs.system)) {
		mine.system = (uint8_t)cfg.system;
		display_title(mine.title);
	}
	brings = cfg.host ? theirs.system != 0 : mine.system != 0;
	if ((!cfg.host && !peer_send(&mine, sizeof mine)) ||
	    theirs.name[NAME - 1] || !theirs.name[0] || !valid(theirs.name, strlen((char *)theirs.name)) ||
	    theirs.title[TITLE - 1] || !valid(theirs.title, strlen((char *)theirs.title)) ||
	    (theirs.system != 0) != (theirs.title[0] != 0) ||
	    (cfg.host ? brings && !links(cfg.system, theirs.system) : !theirs.system)) return "connection";
	if (!cfg.host) memcpy(wanted.title, theirs.title, TITLE);
	*system = cfg.host ? cfg.system : theirs.system;
	printf("PEER %s\t%s\t%s\n", theirs.name, zn_profiles[theirs.system].tag ? zn_profiles[theirs.system].tag : "", theirs.title);
	return NULL;
}

/* The uncompressed size and CRC-32 (big-endian), then SHA-256.
 * A guest never sends a library list or the hashes of unrelated games. */
static bool identity(zn_rom rom, unsigned system)
{
	uint8_t info[40];
	uint32_t n, crc;

	if (cfg.host) {
		n = htonl((uint32_t)rom.size);
		crc = htonl((uint32_t)crc32(0, rom.data, (uInt)rom.size));
		memcpy(info, &n, 4);
		memcpy(info + 4, &crc, 4);
		if (EVP_Digest(rom.data, rom.size, info + 8, NULL, EVP_sha256(), NULL) != 1 ||
		    !peer_send(info, sizeof info)) return false;
	} else if (!peer_recv(info, sizeof info)) return false;
	memcpy(&n, info, 4);
	memcpy(&crc, info + 4, 4);
	wanted.size = ntohl(n);
	wanted.crc = ntohl(crc);
	memcpy(wanted.sha, info + 8, sizeof wanted.sha);
	return wanted.size && wanted.size <= zn_rom_limit(system);
}

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static unsigned le16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

/* Read just the end record and directory in the common case. A ZIP with
 * a comment needs the tail scan. Only Diatom ever extracts the member.
 * The first largest file must have the offered size and CRC. */
static bool zip_candidate(int fd, off_t length, int64_t end, unsigned system)
{
	uint8_t tail[65535 + 22], h[46];
	if (length < 22 || pread(fd, tail, 22, length - 22) != 22) return false;
	const uint8_t *eocd = tail;
	if (le32(tail) != 0x06054b50u) {
		size_t n = length < (off_t)sizeof tail ? (size_t)length : sizeof tail;
		if (pread(fd, tail, n, length - (off_t)n) != (ssize_t)n) return false;
		eocd = NULL;
		for (size_t i = n - 22 + 1; i-- > 0;)
			if (le32(tail + i) == 0x06054b50u) { eocd = tail + i; break; }
		if (!eocd) return false;
	}
	unsigned count = le16(eocd + 10);
	uint64_t at = le32(eocd + 16);
	bool found = false;
	for (unsigned i = 0; i < count; i++) {
		if (now() >= end || at + sizeof h > (uint64_t)length ||
		    pread(fd, h, sizeof h, (off_t)at) != (ssize_t)sizeof h || le32(h) != 0x02014b50u) return false;
		unsigned name = le16(h + 28);
		uint32_t size = le32(h + 24);
		at += sizeof h + name + le16(h + 30) + le16(h + 32);
		if (size > wanted.size || at > (uint64_t)length || name >= 512) return false;
		if (name && !found && size == wanted.size) {
			/* A swapped N64 dump has a different ZIP CRC. Compare
			 * SHA-256 after normalization, as for a raw cartridge. */
			if ((system != ZN_N64 && le32(h + 16) != wanted.crc) || le32(h + 20) > (uint64_t)length ||
			    le32(h + 20) > compressBound(zn_rom_limit(system)) + 65536u) return false;
			found = true;
		}
	}
	return found;
}

/* Accept only canonical absolute files named on this device. Open once,
 * use the same descriptor for the directory scan and the extraction.
 * Ignore a removed card, a bad archive or a symlink. */
static void *candidate(const char *path, unsigned system, int64_t end)
{
	struct stat st;
	char resolved[PATH_MAX], member[512], source[64];
	bool zip = diatom_zip_is(path);
	if ((!zip && !extension(path, system)) || !realpath(path, resolved) || strcmp(resolved, path)) return NULL;
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
	if (fd < 0) return NULL;
	void *data = NULL;
	size_t n = 0;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode)) goto done;
	if (zip) {
		if (!zip_candidate(fd, st.st_size, end, system)) goto done;
#ifdef __linux__
		snprintf(source, sizeof source, "/proc/self/fd/%d", fd);
#else
		snprintf(source, sizeof source, "/dev/fd/%d", fd);
#endif
		if (!diatom_zip_load(source, &data, &n, member, sizeof member) || !extension(member, system)) goto reject;
	} else {
		if (st.st_size < 0 || (uint64_t)st.st_size != wanted.size) goto done;
		data = malloc(wanted.size);
		if (!data) goto done;
		while (n < wanted.size && now() < end) {
			size_t chunk = wanted.size - n;
			if (chunk > 65536) chunk = 65536;
			ssize_t got = read(fd, (uint8_t *)data + n, chunk);
			if (got <= 0) goto reject;
			n += (size_t)got;
		}
	}
	uint8_t digest[32];
	if (n == wanted.size && (system != ZN_N64 || zn_n64_normalize(data, n)) &&
	    cartridge(system, data, n) &&
	    EVP_Digest(data, n, digest, NULL, EVP_sha256(), NULL) == 1 &&
	    !memcmp(digest, wanted.sha, sizeof digest)) goto done;
reject:
	free(data);
	data = NULL;
done:
	close(fd);
	return data;
}

/* A local, temporary list of TAG<TAB>absolute path records. Prefer names
 * matching the host's stem, then look for renamed copies. No recursive
 * walk and no list in a network message. Spend at most five seconds on
 * candidates between reads; an incomplete lookup falls back to a copy.
 * `row`: which of the list's lines it was, from 1. */
static zn_rom lookup(unsigned system, unsigned *row)
{
	zn_rom rom = {0};
	unsigned at = 0;
	char expected[PATH_MAX], line[PATH_MAX + 8];
	struct stat st;
	int64_t end = now() + 5000;
	if (!cfg.library || snprintf(expected, sizeof expected, "%s/library", cfg.dir) >= (int)sizeof expected ||
	    strcmp(cfg.library, expected)) return rom;
	int fd = open(expected, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0) return rom;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077)) {
		close(fd);
		return rom;
	}
	FILE *f = fdopen(fd, "r");
	if (!f) { close(fd); return rom; }
	for (int pass = 0; pass < 2 && !rom.data; pass++) {
		if (pass) rewind(f);
		for (at = 0; now() < end && fgets(line, sizeof line, f);) {
			at++;
			char *eol = strchr(line, '\n'), *path = strchr(line, '\t');
			if (!eol) {
				int c;
				while (now() < end && (c = fgetc(f)) != EOF && c != '\n') {}
				continue;
			}
			*eol = '\0';
			if (!path) continue;
			*path++ = '\0';
			if (strcmp(line, zn_profiles[system].tag) || *path != '/' || strpbrk(path, "\t\r") ||
			    strstr(path, "/../") || strstr(path, "/./") || strstr(path, "//")) continue;
			char label[TITLE];
			title((uint8_t *)label, path);
			bool same_name = !strcasecmp(label, wanted.title);
			if (same_name != (pass == 0)) continue;
			rom.data = candidate(path, system, end);
			if (rom.data) { rom.size = wanted.size; *row = at; break; }
		}
	}
	fclose(f);
	return rom;
}

static int stage(unsigned system, zn_rom game)
{
	if (!cartridge(system, game.data, game.size) ||
	    snprintf(game_path, sizeof game_path, "%s/%s", cfg.dir, zn_profiles[system].game) >= (int)sizeof game_path) return -1;
	int file = open(game_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
	if (file < 0) return -1;
	own_game = true;
	size_t at = 0;
	while (at < game.size) {
		ssize_t n = write(file, (const uint8_t *)game.data + at, game.size - at);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		at += (size_t)n;
	}
	if (close(file) || at != game.size) return -1;
	return 0;
}

static int listen_local(int type)
{
	struct sockaddr_un *a = &local;
	int fd = socket(AF_UNIX, type, 0);
	if (fd < 0) return -1;
	if (!bind(fd, (struct sockaddr *)a, sizeof *a)) {
		own_socket = true;
		if (!chmod(a->sun_path, 0600) && !listen(fd, 1) && !fcntl(fd, F_SETFL, O_NONBLOCK)) return fd;
	}
	close(fd);
	return -1;
}

static bool share_cartridge(bool sending, size_t n)
{
	(void)sending;
	return copying(n);
}

static const char *radio(int *listener, const uint8_t core[32])
{
	int own;
	const char *error = radio_cartridge(cfg.host, cfg.dir, cfg.system == ZN_DS ? cfg.rom : NULL,
	                                    cfg.library, wanted.title, core, share_cartridge, copied, &own);
	if (error) return error;
	if (!cfg.host && own != RADIO_COPY) printf("OWN %d\n", own);
	*listener = listen_local(SOCK_SEQPACKET);
	return *listener < 0 ? "storage" : NULL;
}

/* Both have the game, and the other one knows it */
static const char *settled(const char *error)
{
	uint8_t ready = 'R', reply;
	if (error) return error;
	return peer_send(&ready, 1) && peer_recv(&reply, 1) && reply == ready ? NULL : "connection";
}

/* Two handhelds have the same copy of the system's match core. Two linked
 * Game Boys do not compare theirs: each runs its own game, and nothing of the
 * one's state has to be the other's.
 *
 * What a linked guest plays is its own wherever it has it, and the launcher
 * learns which: OWN 0, the game that it said it goes on with; OWN and a line
 * of its own list, the same game as the host's; nothing said, a copy of the
 * host's for this match. A DS guest's is said the same way, as each DS is a
 * console of its own too. Every other system says nothing. */
static const char *negotiate(int *listener, unsigned system)
{
	const bool linked = zn_profiles[system].cable != NULL;
	unsigned row = 0;
	zn_link link = { send_game, recv_game, NULL, approve };
	zn_session *s = NULL;
	zn_config config = { .host = cfg.host, .mode = ZN_DELAY };
	zn_rom game, rom = {0};
	char path[PATH_MAX];
	if (!cfg.host) {
		int n = snprintf(path, sizeof path, "%s/%s", cfg.cores, zn_profiles[system].library);
		if (n < 0 || n >= (int)sizeof path) return "core";
		cfg.core = path;
	}
	if (linked && brings) {
		if (!cfg.host) puts("OWN 0");
		return settled(NULL);
	}
	if (!linked && !core_id(cfg.core, config.core)) return "core";
	if (zn_profiles[system].transport == MP_RADIO) return settled(radio(listener, config.core));
	config.system = (enum zn_system)system;
	const char profile[] = "ZyperNet handheld preflight 1";
	cableid_sha256(profile, sizeof profile - 1, config.settings);
	if (cfg.rom && cfg.system == system) {
		rom.data = load_local(cfg.rom, system, &rom.size);
		if (!rom.data) return "rom";
	}
	if (!identity(rom, system)) { free((void *)rom.data); return "connection"; }
	if (!cfg.host && !rom.data) rom = lookup(system, &row);
	/* The first zn_open handles selection and the copy only. Diatom checks
	 * the staged file and actual core settings again over the same TLS
	 * connection, with no approval callback, before the first frame. */
	enum zn_result r = zn_open(&s, &link, &config, rom, &game);
	const char *failure = NULL;
	if (r == ZN_OK && linked) {
		if (row) printf("OWN %u\n", row);
		else if (!cfg.host && stage(system, game)) failure = "storage";
	} else if (r == ZN_OK) {
		*listener = stage(system, game) ? -1 : listen_local(SOCK_STREAM);
		if (*listener < 0) failure = "storage";
	} else if (r == ZN_DECLINED) failure = "declined";
	else if (r == ZN_INCOMPATIBLE) failure = "incompatible";
	else if (r == ZN_BAD_ROM) failure = "rom";
	else failure = "connection";
	zn_close(s);
	free((void *)rom.data);
	return settled(failure);
}

/* The line and the connection with it. This program's copy stays open: the
 * launcher's is a copy of it, and macOS ends the reading side of a socket whose
 * only copy is still on its way. */
static bool give(int fd)
{
	char line[] = "LINKED\n";
	union { struct cmsghdr head; char room[CMSG_SPACE(sizeof(int))]; } ctl = { 0 };
	struct iovec v = { line, sizeof line - 1 };
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = ctl.room, .msg_controllen = sizeof ctl.room };
	struct cmsghdr *c = CMSG_FIRSTHDR(&m);

	c->cmsg_level = SOL_SOCKET;
	c->cmsg_type = SCM_RIGHTS;
	c->cmsg_len = CMSG_LEN(sizeof fd);
	memcpy(CMSG_DATA(c), &fd, sizeof fd);
	fflush(stdout);
	return sendmsg(STDOUT_FILENO, &m, MSG_NOSIGNAL) == (ssize_t)v.iov_len;
}

/* Exactly these bytes, as the first ones on `fd`, before `end` */
static bool opens_with(int fd, const uint8_t *key, size_t n, int64_t end)
{
	uint8_t b[32];
	size_t used = 0;
	while (used < n) {
		if (wait_until(fd, POLLIN, -1, end) != 1) return false;
		const ssize_t k = recv(fd, b + used, n - used, 0);
		if (k <= 0) return false;
		used += (size_t)k;
	}
	return !CRYPTO_memcmp(b, key, n);
}

/* On a USB cable the two games have a connection of their own: each transfer
 * between two Game Boys waits for the other one's byte, and through this
 * program and its TLS a byte takes three times as long. It is between the same
 * two addresses as the secured one, and opens with a key that was said there.
 * Over the air the games' bytes stay in the secured one. */
enum { KEY = 16, THROUGH = -2 };

/* The connection, -1 for none, or THROUGH */
static int games_host(void)
{
	uint8_t offer[2 + KEY] = {0}, in;      /* the port, big-endian, 0 for none */
	struct sockaddr_in a, other;
	socklen_t n = sizeof a;
	int door, fd = -1;

	if (!cfg.direct) return peer_send(offer, sizeof offer) ? THROUGH : -1;
	door = bound(SOCK_STREAM, cfg.own, 0);
	if (door < 0) return -1;
	if (!listen(door, 1) && !getsockname(door, (struct sockaddr *)&a, &n) && RAND_bytes(offer + 2, KEY) == 1 &&
	    peer_address(&other) && memcpy(offer, &a.sin_port, 2) && peer_send(offer, sizeof offer)) {
		const int64_t end = now() + 5 * FIND_MS;
		while (fd < 0 && wait_until(door, POLLIN, -1, end) == 1) {
			n = sizeof a;
			fd = accept(door, (struct sockaddr *)&a, &n);
			if (fd >= 0 && (a.sin_addr.s_addr != other.sin_addr.s_addr || fcntl(fd, F_SETFL, O_NONBLOCK) ||
			                !opens_with(fd, offer + 2, KEY, end))) { close(fd); fd = -1; }
		}
	}
	close(door);
	in = 1;
	if (fd >= 0 && !peer_send(&in, 1)) { close(fd); fd = -1; }
	return fd;
}

static int games_join(void)
{
	uint8_t offer[2 + KEY], in;
	struct sockaddr_in a;

	if (!peer_recv(offer, sizeof offer) || !peer_address(&a)) return -1;
	memcpy(&a.sin_port, offer, 2);
	if (!a.sin_port) return THROUGH;
	const int fd = reach(&a);
	if (fd < 0 || (send(fd, offer + 2, KEY, MSG_NOSIGNAL) == KEY && peer_recv(&in, 1) && in == 1)) return fd;
	close(fd);
	return -1;
}

/* Two Game Boys and the cable between them. Each launcher says UP once its game
 * is held, on the core that has the link, where it takes the cable. Then each
 * has its end of the cable for the core (mk/patches/gambatte-link.patch), and
 * this program stays and watches the other one, as the core cannot while it
 * waits in its read. */
static const char *link_games(void)
{
	const int one = 1;
	int ends[2] = { -1, -1 };

	if (!launcher_says("UP\n") || !peer_both()) return "connection";
	int fd = cfg.host ? games_host() : games_join();
	if (fd == THROUGH) fd = socketpair(AF_UNIX, SOCK_STREAM, 0, ends) ? -1 : ends[1];
	else if (fd >= 0 && setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one)) return "connection";
	if (fd < 0) return "connection";
	games = fd;
	/* Without O_NONBLOCK: the core waits in its read */
	return !fcntl(fd, F_SETFL, 0) && give(fd) && peer_link(ends[0], ends[0] < 0 ? fd : -1) ? NULL : "connection";
}

static bool arguments(int argc, char **argv)
{
	struct stat st;
	if (argc < 2) return false;
	cfg.browser = !strcmp(argv[1], "--browser");
	if (!cfg.browser && strcmp(argv[1], "--host") && strcmp(argv[1], "--join")) return false;
	cfg.host = !strcmp(argv[1], "--host");
	cfg.port = PORT;
	for (int i = 2; i < argc; i += 2) {
		const char *key = argv[i], *v = argv[i + 1];
		if (v && !strcmp(key, "--label")) { cfg.label = v; continue; }
		if (v && !strcmp(key, "--name")) { cfg.name = v; continue; }
		if (!v || !*v) return false;
		if (!strcmp(key, "--bind")) {
			if (inet_pton(AF_INET, v, &cfg.own) != 1) return false;
		} else if (!strcmp(key, "--peer")) {
			if (inet_pton(AF_INET, v, &cfg.other) != 1 || !local_ip(cfg.other)) return false;
		} else if (!cfg.browser && !strcmp(key, "--direct") && !strcmp(v, "1")) cfg.direct = true;
		else if (!strcmp(key, "--relay")) cfg.relay = v;
		else if (cfg.browser && !strcmp(key, "--web")) cfg.web = v;
		else if (cfg.browser && !strcmp(key, "--lang")) cfg.lang = v;
		else if (cfg.browser && !strcmp(key, "--theme")) cfg.theme = v;
		else if (cfg.browser && !strcmp(key, "--share")) cfg.share = v;
		else if (cfg.browser && !strcmp(key, "--open") && !strcmp(v, "1")) cfg.open = true;
		else if (cfg.browser && !strcmp(key, "--hotspot") && !strcmp(v, "1")) cfg.hotspot = true;
		else if (cfg.browser && !strcmp(key, "--again") && !strcmp(v, "1")) cfg.again = true;
		else if (!strcmp(key, "--session") && strlen(v) == ZN_SHARE_ID) cfg.session = v;
		else if (!strcmp(key, "--dir")) cfg.dir = v;
		else if (!strcmp(key, "--core")) cfg.core = v;
		else if (!strcmp(key, "--cores")) cfg.cores = v;
		else if (!strcmp(key, "--library")) cfg.library = v;
		else if (!strcmp(key, "--rom")) cfg.rom = v;
		else if (!strcmp(key, "--system")) {
			if (!strcmp(v, "SNES")) v = "SFC";
			unsigned k = 1;
			while (k < ZN_PROFILE_COUNT && strcmp(zn_profiles[k].tag, v)) k++;
			if (k == ZN_PROFILE_COUNT) return false;
			cfg.system = k;
		} else if (!strcmp(key, "--port")) {
			char *end;
			long port = strtol(v, &end, 10);
			if (*end || port < (cfg.browser ? 0 : 1024) || port > 65535) return false;
			cfg.explicit_port = true;
			cfg.port = (unsigned)port;
		} else return false;
	}
	if ((cfg.label && !cfg.rom && !cfg.share) || (cfg.direct && !cfg.host)) return false;
	if (cfg.browser && (!cfg.web || *cfg.web != '/' || !cfg.rom == !cfg.share || (cfg.open && cfg.again) ||
	                    cfg.other.s_addr || cfg.relay || cfg.library || cfg.system || cfg.core ||
	                    cfg.cores)) return false;
	if (cfg.share) return *cfg.share == '/';
	/* Of two handhelds the guest has the other one's address, or a relay */
	if (cfg.relay ? cfg.other.s_addr != 0 : !cfg.browser && !cfg.host && !cfg.other.s_addr) return false;
	if (!cfg.dir || cfg.dir[0] != '/' || lstat(cfg.dir, &st) || !S_ISDIR(st.st_mode) ||
	    st.st_uid != geteuid() || (st.st_mode & 077) ||
	    snprintf(local.sun_path, sizeof local.sun_path, "%s/play.sock", cfg.dir) >= (int)sizeof local.sun_path)
		return false;
	if (cfg.browser) return true;
	return cfg.host ? cfg.core && cfg.rom && cfg.system : cfg.cores && (!cfg.rom || cfg.system);
}

/* Who may play, as door.h has it. With --again the launcher's first line is
 * the "DOOR" line of this game's session before, so a friend's page comes back
 * with the key it has, and a stop and a start gives a guesser no new count. */
static bool door(void)
{
	char line[DOOR_LINE + 5];
	size_t n = 0;

	if (cfg.open) { door_open(); return true; }
	if (!cfg.again) return door_new();
	while (n < sizeof line && read(STDIN_FILENO, line + n, 1) == 1 && line[n] != '\n') n++;
	if (n == sizeof line || line[n] != '\n') return false;
	line[n] = 0;
	const bool ok = !strncmp(line, "DOOR ", 5) && door_again(line + 5);
	OPENSSL_cleanse(line, sizeof line);
	return ok;
}

static const char *browser(void)
{
	web_page page = { .own = cfg.own, .mask = cfg.mask, .port = cfg.explicit_port ? (int)cfg.port : -1,
	                  .root = cfg.web, .lang = cfg.lang, .theme = cfg.theme,
	                  .hotspot = cfg.hotspot, .local = local_ip(cfg.own) };
	uint8_t digest[32], label[TITLE];
	ds_game game = { .title = (const char *)label, .sha = digest, .listen_local = listen_local };
	const char *error;

	if (!door()) return "config";
	if (cfg.share) return stream_serve(page, cfg.share, cfg.session);
	if ((error = radio_cartridge_local(cfg.dir, cfg.rom, &game.cart, &game.size, digest))) return error;
	display_title(label);
	return ds_serve(page, &game);
}

/* The other handheld, in TLS and with its name said. On the two's own network
 * the first one that says what a ZyperOS handheld says is in; any other one,
 * a silent one too, takes no seat and the host waits on. */
static const char *meet(unsigned *system)
{
	const char *error = "network";
	int fd;

	if (cfg.relay) {
		if ((fd = room_open(cfg.own, cfg.relay, cfg.host)) < 0) return error;
		if (!peer_pair(cfg.host, fd, confirm)) return "pair";
		error = greet(system);
	} else if (find_open()) {
		puts("WAIT");
		while ((fd = find_next()) >= 0) {
			error = peer_pair(cfg.host, fd, NULL) ? greet(system) : "connection";
			if (!error || !cfg.host) break;
			peer_close();
			if (!strcmp(error, "version")) other_version(true);
			error = "network";
		}
		find_close();
	}
	if (!error) peer_setup();
	return error;
}

static const char *run(void)
{
	if (!network()) return "network";
	if (cfg.browser) return browser();
	int listener = -1;
	unsigned system = 0;
	const char *error = meet(&system);
	if (!error) error = negotiate(&listener, system);
	if (!error && !peer_match()) error = "connection";
	if (!error) {
		printf("READY %s\n", zn_profiles[system].tag);
		const bool cable = zn_profiles[system].cable;
		int local_fd = cable ? -1 : peer_attach(listener);
		if (cable) error = link_games();
		else if (local_fd < 0) error = "connection";
		else if (zn_profiles[system].transport == MP_RADIO) {
			if (!peer_radio(local_fd, cfg.host ? 0 : 1)) error = "connection";
		} else if (!peer_relay(local_fd)) error = "connection";
		/* Said before the game here has its end, for which the launcher
		 * then has the reason */
		peer_close();
		if (peer_left()) puts("LEFT");
		if (local_fd >= 0) close(local_fd);
	}
	if (listener >= 0) close(listener);
	return error;
}

int main(int argc, char **argv)
{
	umask(077);
	setvbuf(stdout, NULL, _IOLBF, 0);
	signal(SIGPIPE, SIG_IGN);
	signal(SIGTERM, cancel);
	signal(SIGINT, cancel);
	atexit(cleanup);
	const char *error = "config";
	if (arguments(argc, argv)) {
		if (cfg.session) printf("SESSION %s\n", cfg.session);
		error = run();
	}
	peer_close();
	if (error) printf("ERROR %s\n", error);
	return error != NULL;
}
