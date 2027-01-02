/* SPDX-License-Identifier: GPL-3.0-only */
/* Nintendo DS cartridges can be larger than the room left on the device.
 * Work one block at a time. The local library and saves are read-only to
 * this helper. The only new name is game.nds in a private session folder. */
#include "cartridge.h"
#include "peer.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/magic.h>
#include <sys/vfs.h>
#endif
#include <openssl/evp.h>
#include <zlib.h>

enum { BLOCK = 65536, ROM_MAX = 512 * 1024 * 1024, RESERVE = 192 * 1024 * 1024 };
#define GAME "game.nds"
typedef struct { uint32_t size, crc, prefix; uint8_t sha[32]; } identity;
static int directory = -1, game = -1;
static struct stat created;
static volatile sig_atomic_t owned;

/* Keep data off the stack on the small systems. */
static uint8_t block[BLOCK], compressed[BLOCK + 22];

static void release_game(void)
{
	struct stat now;
	if (owned && fstatat(directory, GAME, &now, AT_SYMLINK_NOFOLLOW) == 0 &&
	    now.st_dev == created.st_dev && now.st_ino == created.st_ino)
		unlinkat(directory, GAME, 0);
	owned = 0;
	if (game >= 0) close(game);
	game = -1;
}

void radio_cartridge_close(void)
{
	release_game();
	if (directory >= 0) close(directory);
	directory = -1;
}

static bool room(uint32_t size)
{
	struct statvfs fs;
	if (fstatvfs(directory, &fs) || !fs.f_frsize ||
	    fs.f_bavail < ((uint64_t)size + fs.f_frsize - 1) / fs.f_frsize) return false;
#ifdef __linux__
	/* DSperate maps local files on demand. A file in tmpfs needs its
	 * full size in RAM in addition to the emulator's working space. */
	struct statfs type;
	if (fstatfs(directory, &type)) return false;
	if (type.f_type == TMPFS_MAGIC || type.f_type == RAMFS_MAGIC) {
		FILE *f = fopen("/proc/meminfo", "r");
		char line[256];
		unsigned long long kb = 0;
		if (!f) return false;
		while (fgets(line, sizeof line, f))
			if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1) break;
		fclose(f);
		if (kb < ((uint64_t)size + RESERVE + 1023) / 1024) return false;
	}
#endif
	return true;
}

static bool create(uint32_t size)
{
	if (!room(size)) return false;
	game = openat(directory, GAME, O_RDWR | O_CLOEXEC | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
	if (game < 0 || fstat(game, &created)) return false;
	owned = 1;
	return true;
}

static bool append(const uint8_t *src, size_t n)
{
	while (n) {
		ssize_t k = write(game, src, n);
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) return false;
		src += k;
		n -= (size_t)k;
	}
	return true;
}

static bool read_at(int fd, uint64_t at, void *data, size_t n)
{
	uint8_t *dst = data;
	while (n) {
		ssize_t k = pread(fd, dst, n, (off_t)at);
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) return false;
		dst += k;
		at += (size_t)k;
		n -= (size_t)k;
	}
	return true;
}

static bool fits(uint64_t n) { return n >= 4096 && n <= ROM_MAX; }

/* The prefix and ZIP directory CRC are only search filters. SHA-256 is
 * always taken from the actual uncompressed cartridge, including its header. */
static bool measure(int fd, identity *id, const identity *want)
{
	struct stat st;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || !fits(st.st_size)) return false;
	id->size = (uint32_t)st.st_size;
	if (want && id->size != want->size) return false;
	EVP_MD_CTX *ctx = EVP_MD_CTX_new();
	bool ok = ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1;
	id->crc = 0;
	for (uint32_t at = 0; ok && at < id->size;) {
		unsigned n = id->size - at < BLOCK ? id->size - at : BLOCK;
		if (!read_at(fd, at, block, n)) { ok = false; break; }
		id->crc = (uint32_t)crc32(id->crc, block, n);
		if (!at) {
			id->prefix = id->crc;
			if (want && id->prefix != want->prefix) { ok = false; break; }
		}
		ok = EVP_DigestUpdate(ctx, block, n) == 1;
		at += n;
	}
	unsigned len;
	ok = ok && EVP_DigestFinal_ex(ctx, id->sha, &len) == 1 && len == 32 &&
	     (!want || (id->crc == want->crc && !memcmp(id->sha, want->sha, 32)));
	EVP_MD_CTX_free(ctx);
	return ok;
}

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static unsigned le16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

typedef struct { uint32_t size, crc, used; unsigned method; uint64_t at; } member;

/* First largest file, as Diatom chooses. Only stored or raw deflate.
 * No extracted names, encryption, multiple disks or ZIP64. */
static bool index_zip(int fd, uint64_t len, member *m)
{
	uint8_t h[46];
	if (len < 22 || len > UINT32_MAX || !read_at(fd, len - 22, h, 22)) return false;
	const uint8_t *e = h;
	if (le32(e) != 0x06054b50u) {
		size_t n = len < sizeof compressed ? (size_t)len : sizeof compressed;
		if (!read_at(fd, len - n, compressed, n)) return false;
		e = NULL;
		for (size_t i = n - 22 + 1; i-- > 0;)
			if (le32(compressed + i) == 0x06054b50u && i + 22 + le16(compressed + i + 20) == n) {
				e = compressed + i;
				break;
			}
		if (!e) return false;
	}
	unsigned count = le16(e + 10);
	if (le32(e + 4) || !count || count == 65535 || le16(e + 8) != count) return false;
	uint64_t start = le32(e + 16), pos = start;
	if (start + le32(e + 12) > len - 22) return false;
	bool nds = false;
	for (unsigned i = 0; i < count; i++) {
		if (pos + sizeof h > len || !read_at(fd, pos, h, sizeof h) || le32(h) != 0x02014b50u) return false;
		unsigned name = le16(h + 28);
		uint32_t size = le32(h + 24);
		pos += sizeof h;
		if (size > m->size && name) {
			char tail[4] = {0};
			if (name >= 4 && !read_at(fd, pos + name - 4, tail, 4)) return false;
			if (size > ROM_MAX) return false;
			nds = !strncasecmp(tail, ".nds", 4) && !(le16(h + 8) & 1u);
			*m = (member){ size, le32(h + 16), le32(h + 20), le16(h + 10), le32(h + 42) };
		}
		pos += (uint64_t)name + le16(h + 30) + le16(h + 32);
	}
	if (!nds || !fits(m->size) || (m->method != 0 && m->method != 8) ||
	    (!m->method && m->size != m->used) || m->used > compressBound(m->size) ||
	    !read_at(fd, m->at, h, 30) || le32(h) != 0x04034b50u || le16(h + 8) != m->method ||
	    (le16(h + 6) & 1u)) return false;
	m->at += 30u + le16(h + 26) + le16(h + 28);
	return m->at + m->used <= start;
}

static bool unpack(int fd, const member *m)
{
	z_stream z = {0};
	uint32_t taken = 0;
	if (m->method && inflateInit2(&z, -MAX_WBITS) != Z_OK) return false;
	bool ok = true, ended = false;
	while (taken < m->used && ok && !ended) {
		unsigned n = m->used - taken < BLOCK ? m->used - taken : BLOCK;
		if (!read_at(fd, m->at + taken, compressed, n)) { ok = false; break; }
		taken += n;
		if (!m->method) {
			ok = append(compressed, n);
			continue;
		}
		z.next_in = compressed;
		z.avail_in = n;
		/* Even with all input consumed, a full final output block may
		 * leave the stream terminator for one more call. */
		while (z.avail_in || (taken == m->used && !ended)) {
			z.next_out = block;
			z.avail_out = BLOCK;
			int r = inflate(&z, Z_NO_FLUSH);
			if ((r != Z_OK && r != Z_STREAM_END) || z.total_out > m->size ||
			    !append(block, BLOCK - z.avail_out)) { ok = false; break; }
			if (r == Z_STREAM_END) { ended = true; break; }
		}
	}
	if (m->method) {
		ok = ok && ended && !z.avail_in && taken == m->used && z.total_out == m->size;
		inflateEnd(&z);
	}
	return ok;
}

enum found { NONE, AVAILABLE, NO_ROOM };

static enum found source(const char *path, const identity *want, identity *id)
{
	const char *ext = strrchr(path, '.');
	bool zip = ext && !strcasecmp(ext, ".zip");
	if (!zip && (!ext || strcasecmp(ext, ".nds"))) return NONE;
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
	if (fd < 0) return NONE;
	struct stat st;
	enum found r = NONE;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode)) goto done;
	if (zip) {
		member m = {0};
		if (!index_zip(fd, st.st_size, &m) || (want && (want->size != m.size || want->crc != m.crc))) goto done;
		if (!create(m.size)) r = NO_ROOM;
		else if (unpack(fd, &m) && measure(game, id, want) && id->crc == m.crc) r = AVAILABLE;
	} else {
		if (!measure(fd, id, want)) goto done;
#ifdef __linux__
		/* Keep this exact read-only descriptor alive. The DS core maps
		 * the file through the broker's descriptor without another copy. */
		char target[96];
		snprintf(target, sizeof target, "/proc/%ld/fd/%d", (long)getpid(), fd);
		if (symlinkat(target, directory, GAME)) { r = NO_ROOM; goto done; }
		if (fstatat(directory, GAME, &created, AT_SYMLINK_NOFOLLOW)) { unlinkat(directory, GAME, 0); goto done; }
		owned = 1;
		game = fd;
		return AVAILABLE;
#else
		/* /dev/fd on the development host refers to the reader's own
		 * process. Make a bounded private copy there instead. */
		if (!create(id->size)) { r = NO_ROOM; goto done; }
		for (uint32_t at = 0; at < id->size;) {
			unsigned n = id->size - at < BLOCK ? id->size - at : BLOCK;
			if (!read_at(fd, at, block, n) || !append(block, n)) goto done;
			at += n;
		}
		if (measure(game, id, want)) r = AVAILABLE;
#endif
	}
done:
	close(fd);
	if (r != AVAILABLE) release_game();
	return r;
}

static int64_t now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* `row`: which of the list's lines it was, from 1, as the launcher counts them
 * (mp_found) */
static enum found find_game(const char *dir, const char *list, const char *title,
                            const identity *want, identity *id, int *row)
{
	char expected[PATH_MAX], line[PATH_MAX + 8];
	if (!list || snprintf(expected, sizeof expected, "%s/library", dir) >= (int)sizeof expected ||
	    strcmp(list, expected)) return NONE;
	int fd = openat(directory, "library", O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
	if (fd < 0) return NONE;
	struct stat st;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077)) {
		close(fd);
		return NONE;
	}
	FILE *f = fdopen(fd, "r");
	if (!f) { close(fd); return NONE; }
	enum found found = NONE;
	int64_t end = now_ms() + 5000;
	for (int pass = 0; pass < 2 && found != AVAILABLE; pass++) {
		if (pass) rewind(f);
		for (int at = 1; now_ms() < end && fgets(line, sizeof line, f); at++) {
			char *p = line + 4, *eol = strchr(line, '\n');
			if (!eol) {
				int c;
				while (now_ms() < end && (c = fgetc(f)) != EOF && c != '\n') {}
				continue;
			}
			*eol = 0;
			if (strncmp(line, "NDS\t/", 5) || strpbrk(p, "\t\r") || strstr(p, "//") ||
			    strstr(p, "/../") || strstr(p, "/./")) continue;
			const char *name = strrchr(p, '/') + 1, *dot = strrchr(name, '.');
			if (!dot) continue;
			size_t n = (size_t)(dot - name);
			bool match = title && strlen(title) == n && !strncasecmp(name, title, n);
			if (match != (pass == 0)) continue;
			char canonical[PATH_MAX];
			if (!realpath(p, canonical) || strcmp(p, canonical)) continue;
			enum found r = source(p, want, id);
			if (r == AVAILABLE) { found = r; *row = at; break; }
			if (r == NO_ROOM) found = r;
		}
	}
	fclose(f);
	return found;
}

/* A one-byte phase followed, where applicable, by an exact-length body.
 * Nothing from a remote device ever supplies a path. */
static bool say(uint8_t code) { return peer_send(&code, 1); }

static const char *send_game(const char *rom, bool (*approve)(bool, size_t), void (*moved)(size_t))
{
	identity id = {0};
	enum found have = rom ? source(rom, NULL, &id) : NONE;
	if (have != AVAILABLE) {
		say(have == NO_ROOM ? 'S' : 'E');
		return have == NO_ROOM ? "storage" : "rom";
	}
	uint32_t meta[] = { htonl(id.size), htonl(id.crc), htonl(id.prefix) };
	uint8_t reply, proof[32];
	if (!say('I') || !peer_send(meta, sizeof meta) || !peer_send(id.sha, 32) ||
	    !peer_recv(&reply, 1)) return "connection";
	if (reply == 'S') return "storage";
	if (reply == 'N') {
		if (!approve || !approve(true, id.size)) { say('D'); return "declined"; }
		if (!say('O') || !peer_recv(&reply, 1)) return "connection";
		if (reply != 'A') return reply == 'D' ? "declined" : reply == 'S' ? "storage" : "connection";
		for (uint32_t at = 0; at < id.size;) {
			unsigned n = id.size - at < BLOCK ? id.size - at : BLOCK;
			if (!read_at(game, at, block, n)) return "rom";
			if (!peer_send(block, n)) return "connection";
			moved(n);
			at += n;
		}
	} else if (reply != 'H') return "connection";
	if (!peer_recv(&reply, 1)) return "connection";
	if (reply != 'V') return reply == 'E' ? "rom" : reply == 'S' ? "storage" : "connection";
	if (!peer_recv(proof, sizeof proof) || memcmp(proof, id.sha, sizeof proof)) return "rom";
	return say('V') && peer_send(id.sha, 32) ? NULL : "connection";
}

static const char *take_game(const char *dir, const char *rom, const char *library,
                             const char *title, bool (*approve)(bool, size_t), void (*moved)(size_t), int *own)
{
	identity want = {0}, id = {0};
	uint8_t reply, proof[32];
	uint32_t meta[3];
	if (!peer_recv(&reply, 1)) return "connection";
	if (reply != 'I') return reply == 'S' ? "storage" : "rom";
	if (!peer_recv(meta, sizeof meta) || !peer_recv(want.sha, 32)) return "connection";
	want.size = ntohl(meta[0]);
	want.crc = ntohl(meta[1]);
	want.prefix = ntohl(meta[2]);
	if (!fits(want.size)) return "rom";
	/* The game that the player opened this from comes first: another file of
	 * the same game can have another save */
	enum found found = rom ? source(rom, &want, &id) : NONE;
	if (found == AVAILABLE) *own = RADIO_OWN;
	else if (found == NONE) found = find_game(dir, library, title, &want, &id, own);
	if (found == AVAILABLE) {
		if (!say('H')) return "connection";
	} else {
		if (found == NO_ROOM || !room(want.size)) { say('S'); return "storage"; }
		if (!say('N') || !peer_recv(&reply, 1)) return "connection";
		if (reply != 'O') return reply == 'D' ? "declined" : "connection";
		if (!approve || !approve(false, want.size)) { say('D'); return "declined"; }
		if (!create(want.size)) { say('S'); return "storage"; }
		if (!say('A')) return "connection";
		for (uint32_t left = want.size; left;) {
			unsigned n = left < BLOCK ? left : BLOCK;
			if (!peer_recv(block, n)) return "connection";
			if (!append(block, n)) { say('S'); return "storage"; }
			moved(n);
			left -= n;
		}
		/* Read the staged file itself. A send that changed in flight or a
		 * short write can never enter the radio session. */
		if (!measure(game, &id, &want)) { say('E'); return "rom"; }
	}
	if (!say('V') || !peer_send(id.sha, 32) || !peer_recv(&reply, 1) ||
	    reply != 'V' || !peer_recv(proof, sizeof proof)) return "connection";
	return memcmp(proof, id.sha, sizeof proof) ? "rom" : NULL;
}

static bool open_directory(const char *dir)
{
	struct stat st;
	directory = open(dir, O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);
	if (directory < 0 || fstat(directory, &st) || st.st_uid != geteuid() || (st.st_mode & 077)) {
		radio_cartridge_close();
		return false;
	}
	return true;
}

const char *radio_cartridge_local(const char *dir, const char *rom, int *fd,
                                  size_t *size, uint8_t sha[32])
{
	identity id = {0};
	if (!dir || *dir != '/' || directory >= 0 || !rom || !fd || !size || !sha) return "config";
	if (!open_directory(dir)) return "storage";
	enum found r = source(rom, NULL, &id);
	if (r != AVAILABLE) {
		radio_cartridge_close();
		return r == NO_ROOM ? "storage" : "rom";
	}
	*fd = game;
	*size = id.size;
	memcpy(sha, id.sha, 32);
	return NULL;
}

const char *radio_cartridge(bool host, const char *dir, const char *rom, const char *library,
                            const char *title, const uint8_t core[32], bool (*approval)(bool, size_t),
                            void (*moved)(size_t), int *own)
{
	uint8_t hello[37] = { 'Z', 'D', 'C', 1, host ? 0 : 1 }, other[37];
	if (!core || !dir || *dir != '/' || directory >= 0) return "config";
	memcpy(hello + 5, core, 32);
	if (!peer_send(hello, sizeof hello) || !peer_recv(other, sizeof other)) return "connection";
	hello[4] ^= 1;
	if (memcmp(hello, other, sizeof hello)) return "incompatible";
	if (!open_directory(dir)) return "storage";
	*own = host ? RADIO_OWN : RADIO_COPY;
	const char *err = host ? send_game(rom, approval, moved) : take_game(dir, rom, library, title, approval, moved, own);
	if (err) radio_cartridge_close();
	return err;
}
