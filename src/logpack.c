/* SPDX-License-Identifier: GPL-3.0-only */
/* See logpack.h. */
#include "logpack.h"
#include "boardtest.h"   /* BTEST_LOG_NAME */
#include "pminstall.h"   /* PM_FOLDER, PM_LOG */

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>

void logpack_mask_word(const char *word, char *out, size_t n)
{
	size_t len = strlen(word);

	if (len < 3) { snprintf(out, n, "***"); return; }
	snprintf(out, n, "%c...%c", word[0], word[len - 1]);
}

/* Replace `len` bytes at `at` in `line` with `with`, within `cap`. Not
 * "splice": glibc's fcntl.h has one under _GNU_SOURCE. */
static void line_splice(char *line, size_t cap, char *at, size_t len, const char *with)
{
	size_t wl = strlen(with), tail = strlen(at + len);

	if ((size_t)(at - line) + wl + tail + 1 > cap) {
		/* No room for the rest: keep what fits, masked, and cut the tail. */
		if ((size_t)(at - line) + wl + 1 > cap) { *at = '\0'; return; }
		tail = cap - (size_t)(at - line) - wl - 1;
	}
	memmove(at + wl, at + len, tail);
	memcpy(at, with, wl);
	at[wl + tail] = '\0';
}

/* Six hex pairs joined by `sep`, starting at `p`. */
static bool mac_at(const char *p, char sep)
{
	int k;

	for (k = 0; k < 6; k++) {
		if (!isxdigit((unsigned char)p[k * 3]) || !isxdigit((unsigned char)p[k * 3 + 1]))
			return false;
		if (k < 5 && p[k * 3 + 2] != sep) return false;
	}
	/* Not the middle of a longer run of hex, which would be something else. */
	return !isxdigit((unsigned char)p[17]);
}

/* The name in a Wi-Fi supplicant line, whatever it is: `SSID 'name'`,
 * `(SSID='name' freq=...)` and `ssid="name"`, as wpa_supplicant writes them
 * (wifi.log). By where it stands, not by the saved names: a network forgotten
 * since is no longer one, and the supplicant writes a name with its odd
 * characters escaped (printf_encode: \xNN, \", \\), which a saved name would
 * not match. A name in single quotes runs to the line's last single quote,
 * since a quote inside it is not escaped; one in double quotes to the first
 * double quote that is not part of an escape. With no closing quote, the
 * rest of the line is masked: a name is never let through. */
static void mask_ssids(char *line, size_t cap)
{
	static const char *const opens[] = { "SSID '", "SSID='", "ssid=\"" };
	char word[256], masked[128];
	size_t k;

	for (k = 0; k < sizeof opens / sizeof opens[0]; k++) {
		char q = opens[k][strlen(opens[k]) - 1], *p = line;

		while ((p = strstr(p, opens[k]))) {
			char *name = p + strlen(opens[k]), *end;
			size_t len;

			if (q == '\'') {
				end = strrchr(name, '\'');
			} else {
				/* An escape is a backslash and the character after it
				 * (\\, \", or the x of \xNN, whose digits are no quote) */
				for (end = name; *end && *end != '"'; end++)
					if (*end == '\\' && end[1]) end++;
				if (!*end) end = NULL;
			}
			if (end == name) { p = name; continue; }
			/* No closing quote (a line cut short): the rest of the line is
			 * the name, rather than a name let through */
			if (!end) end = name + strlen(name);
			while (end > name && (end[-1] == '\n' || end[-1] == '\r') && !*end) end--;
			if (end == name) break;
			len = (size_t)(end - name);
			snprintf(word, sizeof word, "%.*s", (int)(len < sizeof word ? len : sizeof word - 1), name);
			logpack_mask_word(word, masked, sizeof masked);
			line_splice(line, cap, name, len, masked);
			p = name + strlen(masked);
			if (p >= line + strlen(line)) break;
		}
	}
}

/* A serial number in a kernel line: the chip's own ("rockchip-cpuinfo
 * cpuinfo: Serial\t\t: 0123456789abcdef", its tabs as they are or written
 * \x09, by how the log was read) and a USB device's ("usb 1-1:
 * SerialNumber: R3AB12C3DEF"), to the line's end. The strings line's
 * "SerialNumber=3" is an index and names nothing. */
static void mask_serials(char *line, size_t cap)
{
	static const char CHIP[] = "cpuinfo: Serial", USB[] = "SerialNumber: ";
	char word[256], masked[128], *p, *v = NULL;
	size_t len;

	if ((p = strstr(line, CHIP))) {
		p += sizeof CHIP - 1;
		while (*p == ' ' || *p == '\t' || !strncmp(p, "\\x09", 4)) p += *p == '\\' ? 4 : 1;
		if (*p == ':') v = p + 1;
	} else if ((p = strstr(line, USB))) {
		v = p + sizeof USB - 1;
	}
	if (!v) return;
	while (*v == ' ' || *v == '\t') v++;
	len = strcspn(v, "\r\n");
	if (!len) return;
	snprintf(word, sizeof word, "%.*s", (int)(len < sizeof word ? len : sizeof word - 1), v);
	logpack_mask_word(word, masked, sizeof masked);
	line_splice(line, cap, v, len, masked);
}

/* A private network's address at `p`, 100.64.0.0 to 100.127.255.255: its
 * length, 0 for none. The range is no home's, so it is the player's own
 * network whoever wrote the line, and however long ago. */
static size_t shared_at(const char *line, const char *p)
{
	const char *q = p;
	int k, v[4];

	if (p > line && (isalnum((unsigned char)p[-1]) || p[-1] == '.')) return 0;
	for (k = 0; k < 4; k++) {
		int d = 0;

		for (v[k] = 0; d < 3 && isdigit((unsigned char)*q); d++) v[k] = v[k] * 10 + (*q++ - '0');
		if (!d || v[k] > 255 || (k < 3 && *q++ != '.')) return 0;
	}
	if (isalnum((unsigned char)*q) || (*q == '.' && isdigit((unsigned char)q[1]))) return 0;
	return v[0] == 100 && v[1] >= 64 && v[1] < 128 ? (size_t)(q - p) : 0;
}

void logpack_mask_line(char *line, size_t cap, const char *const *secrets, int n)
{
	char masked[128], *p;
	int order[LOGPACK_SECRETS_MAX], m = 0, a, b;

	mask_ssids(line, cap);
	mask_serials(line, cap);

	/* Longest first, so a network named "Home" cannot eat into one named
	 * "Home 5G" before that one is found. */
	for (a = 0; a < n && m < LOGPACK_SECRETS_MAX; a++)
		if (secrets[a] && strlen(secrets[a]) >= 3) order[m++] = a;
	for (a = 1; a < m; a++)
		for (b = a; b > 0 && strlen(secrets[order[b]]) > strlen(secrets[order[b - 1]]); b--) {
			int t = order[b];

			order[b] = order[b - 1];
			order[b - 1] = t;
		}
	for (a = 0; a < m; a++) {
		const char *s = secrets[order[a]];
		size_t sl = strlen(s);

		logpack_mask_word(s, masked, sizeof masked);
		for (p = strstr(line, s); p; p = strstr(p + strlen(masked), s))
			line_splice(line, cap, p, sl, masked);
	}

	for (p = strstr(line, "100."); p; p = strstr(p + 4, "100.")) {
		const size_t len = shared_at(line, p);

		if (len) line_splice(line, cap, p, len, "100.x.x.x");
	}

	for (p = line; strlen(p) >= 17; p++) {
		char sep;
		int k;

		if (!mac_at(p, ':') && !mac_at(p, '_')) continue;
		/* Not the tail of a longer run of hex either. */
		if (p > line && isxdigit((unsigned char)p[-1])) continue;
		sep = p[2];
		for (k = 0; k < 5; k++) {
			p[k * 3] = 'X';
			p[k * 3 + 1] = 'X';
			p[k * 3 + 2] = sep;
		}
		p += 16;
	}
}

/* ---- the system log ------------------------------------------------------- */

/* The tag of a logread line, "Nov 21 22:10:01 host daemon.err bluetoothd[812]:
 * ...": the word that ends at the first ": " (its "[pid]" left out), one of
 * the three this pack is for */
static bool syslog_wanted(const char *line)
{
	static const char *const tags[] = { "bluetoothd", "bluealsa", "btplayer" };
	const char *colon = strstr(line, ": "), *w, *end;
	size_t i;

	if (!colon) return false;
	end = colon;
	if (end > line && end[-1] == ']') {
		while (end > line && *end != '[') end--;
		if (*end != '[') return false;
	}
	for (w = end; w > line && w[-1] != ' '; w--) {}
	for (i = 0; i < sizeof tags / sizeof tags[0]; i++)
		if ((size_t)(end - w) == strlen(tags[i]) && !strncmp(w, tags[i], strlen(tags[i])))
			return true;
	return false;
}

/* line[at, at+len) cut as logpack_mask_word cuts a name */
static size_t mask_span(char *line, size_t cap, size_t at, size_t len)
{
	char word[256], masked[256];

	if (!len) return 0;
	snprintf(word, sizeof word, "%.*s", (int)(len < sizeof word ? len : sizeof word - 1), line + at);
	logpack_mask_word(word, masked, sizeof masked);
	line_splice(line, cap, line + at, len, masked);
	return strlen(masked);
}

/* IPv4 addresses: four runs of digits joined by dots, each "x.x.x.x" */
static void mask_ipv4(char *line, size_t cap)
{
	char *p;

	for (p = line; *p; p++) {
		char *q = p;
		int parts = 0;

		if (!isdigit((unsigned char)*p) || (p > line && (isalnum((unsigned char)p[-1]) || p[-1] == '.')))
			continue;
		while (parts < 4) {
			char *d = q;

			while (isdigit((unsigned char)*q) && q - d < 3) q++;
			if (q == d) break;
			parts++;
			if (parts < 4 && *q == '.' && isdigit((unsigned char)q[1])) q++;
			else break;
		}
		if (parts == 4 && !isalnum((unsigned char)*q)) {
			line_splice(line, cap, p, (size_t)(q - p), "x.x.x.x");
			p += 6;
		}
	}
}

/* IPv6 addresses: a run of hex digits, colons and dots with two colons or
 * more and a pair of them or a hex letter in it (a time, 12:00:00, has
 * neither), and its zone after a %, each "x:x" */
static void mask_ipv6(char *line, size_t cap)
{
	size_t i;

	for (i = 0; line[i]; i++) {
		size_t e = i, colons = 0;
		bool v6 = false;

		if (i > 0 && (isalnum((unsigned char)line[i - 1]) || line[i - 1] == ':' || line[i - 1] == '.')) continue;
		if (!isxdigit((unsigned char)line[i]) && line[i] != ':') continue;
		for (; isxdigit((unsigned char)line[e]) || line[e] == ':' || line[e] == '.'; e++) {
			if (line[e] == ':') {
				colons++;
				if (line[e + 1] == ':') v6 = true;
			} else if (isalpha((unsigned char)line[e])) {
				v6 = true;
			}
		}
		if (line[e] == '%')
			for (e++; isalnum((unsigned char)line[e]); e++) {}
		if (colons >= 2 && v6 && !isalnum((unsigned char)line[e])) {
			line_splice(line, cap, line + i, e - i, "x:x");
			i += 2;
			if (i >= strlen(line)) break;
		}
	}
}

static void mask_syslog_line(char *line, size_t cap)
{
	char *p;
	size_t i;

	mask_ipv4(line, cap);
	/* Quoted words, '...' and "..." */
	for (i = 0; line[i]; i++) {
		char qc = line[i];
		char *close;

		/* A quote opens only where a word starts: the one in "Couldn't"
		 * is an apostrophe */
		if (qc != '\'' && qc != '"') continue;
		if (i > 0 && isalnum((unsigned char)line[i - 1])) continue;
		if (!(close = strchr(line + i + 1, qc))) continue;
		i += 1 + mask_span(line, cap, i + 1, (size_t)(close - line - i - 1));
	}
	/* What follows a Name or an Alias, to the end of the line */
	{
		static const char *const keys[] = { "Name: ", "Name=", "name: ", "Alias: ", "Alias=", "alias: " };
		size_t k;

		for (k = 0; k < sizeof keys / sizeof keys[0]; k++)
			for (p = strstr(line, keys[k]); p; p = strstr(p + 1, keys[k])) {
				size_t at = (size_t)(p - line) + strlen(keys[k]);

				mask_span(line, cap, at, strcspn(line + at, "\r\n"));
			}
	}
}

/* A line of Board Tests' results (src/boardtest.h). What the script printed is
 * set in two spaces there, and can name what a system log does: it is masked
 * as that is. The test's own lines, its words and the answers, stay */
static void mask_board_tests(char *line, size_t cap)
{
	if (strncmp(line, "  ", 2)) return;
	mask_syslog_line(line, cap);
	mask_ipv6(line, cap);
}

int logpack_syslog(const char *raw, char *out, size_t cap,
                   const char *const *secrets, int n)
{
	size_t used = 0;
	int kept = 0;

	if (!out || !cap) return 0;
	out[0] = '\0';
	while (raw && *raw) {
		const char *nl = strchr(raw, '\n');
		size_t len = nl ? (size_t)(nl - raw) : strlen(raw);
		char line[1024];
		size_t l;

		snprintf(line, sizeof line, "%.*s", (int)(len < sizeof line ? len : sizeof line - 1), raw);
		raw += len + (nl ? 1 : 0);
		if (!syslog_wanted(line)) continue;
		logpack_mask_line(line, sizeof line, secrets, n);
		mask_syslog_line(line, sizeof line);
		l = strlen(line);
		if (used + l + 2 > cap) break;
		memcpy(out + used, line, l);
		used += l;
		out[used++] = '\n';
		out[used] = '\0';
		kept++;
	}
	return kept;
}

/* ---- Syncthing's log ------------------------------------------------------ */

/* A base32 character, as a Syncthing device ID is written */
static bool b32(char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= '2' && c <= '7');
}

/* A whole device ID at `p`, eight groups of seven base32 characters joined
 * by dashes: its length, else 0 */
static size_t st_id_at(const char *p)
{
	size_t i = 0;
	int g, k;

	for (g = 0; g < 8; g++) {
		if (g && p[i++] != '-') return 0;
		for (k = 0; k < 7; k++, i++)
			if (!b32(p[i])) return 0;
	}
	return isalnum((unsigned char)p[i]) || p[i] == '-' ? 0 : i;
}

/* One line of Syncthing's log, masked in place (logpack.h) */
void logpack_mask_syncthing(char *line, size_t cap)
{
	size_t i, n;

	/* Whole device IDs, wherever they are */
	for (i = 0; line[i]; i++) {
		if (i > 0 && (isalnum((unsigned char)line[i - 1]) || line[i - 1] == '-')) continue;
		if ((n = st_id_at(line + i))) i += mask_span(line, cap, i, n) - 1;
		if (i >= strlen(line)) break;
	}
	/* A short one as a key's value: device=ABCDEFG (deviceID=, device.id=),
	 * seven base32 characters after a key that names a device */
	for (i = 0; line[i]; i++) {
		size_t k = i, v = i + 1;

		if (line[i] != '=') continue;
		while (k > 0 && !isspace((unsigned char)line[k - 1]) && line[k - 1] != '(' && line[k - 1] != ',') k--;
		if (strncasecmp(line + k, "device", 6) != 0) continue;
		for (n = 0; n < 7 && b32(line[v + n]); n++) {}
		if (n == 7 && !isalnum((unsigned char)line[v + n]) && line[v + n] != '-')
			i = v + mask_span(line, cap, v, n) - 1;
		if (i >= strlen(line)) break;
	}
	/* And one after the word, as older lines put it: Device ABCDEFG */
	for (i = 0; line[i]; i++) {
		size_t v = i + 7;

		if ((i > 0 && isalnum((unsigned char)line[i - 1])) || strncasecmp(line + i, "device ", 7) != 0) continue;
		for (n = 0; n < 7 && b32(line[v + n]); n++) {}
		if (n == 7 && !isalnum((unsigned char)line[v + n]) && line[v + n] != '-')
			i = v + mask_span(line, cap, v, n) - 1;
		if (i >= strlen(line)) break;
	}
	mask_ipv4(line, cap);
	mask_ipv6(line, cap);
}

/* ---- the pack ------------------------------------------------------------- */

/* `in` copied to `to`, every line masked, and closed. With `tail` above 0,
 * only the last `tail` bytes of a longer file, from its first whole line:
 * wifi.log grows for as long as the radio stays on (it is cut when the radio
 * starts), and the pack must stay small whatever its size. */
static bool copy_masked_from(FILE *in, const char *to,
                             const char *const *secrets, int n, long tail,
                             void (*more)(char *, size_t))
{
	FILE *out;
	char *raw = NULL, *line = NULL;
	size_t rawcap = 0, cap = 0;
	ssize_t len;

	if (!(out = fopen(to, "w"))) { fclose(in); return false; }
	if (tail > 0 && fseek(in, 0, SEEK_END) == 0 && ftell(in) > tail) {
		int c;

		fseek(in, -tail, SEEK_END);
		while ((c = fgetc(in)) != EOF && c != '\n') {}
	} else {
		rewind(in);
	}
	/* Each line whole, however long: one read in pieces could cut a name,
	 * an ID or an address in two, and neither half would be masked. And
	 * room for every mask, so line_splice never cuts it either: a name is
	 * 3 bytes or more and its mask 5 ("a...c"), a short SSID's "***" 3 in
	 * the place of 1 inside its quotes, an ID's and an address's never
	 * longer than what they replace, so a line grows to 5/3 of its length
	 * at most: twice it is room enough */
	while ((len = getline(&raw, &rawcap, in)) >= 0) {
		size_t room = 2 * (size_t)len + 64;

		if (room > cap) {
			char *more_room = realloc(line, room);

			if (!more_room) break;
			line = more_room;
			cap = room;
		}
		memcpy(line, raw, (size_t)len + 1);
		logpack_mask_line(line, cap, secrets, n);
		if (more) more(line, cap);
		fputs(line, out);
	}
	free(raw);
	free(line);
	fclose(in);
	return fclose(out) == 0;
}

/* The same from the file at `from` */
static bool copy_masked(const char *from, const char *to,
                        const char *const *secrets, int n, long tail,
                        void (*more)(char *, size_t))
{
	FILE *in = fopen(from, "r");

	return in && copy_masked_from(in, to, secrets, n, tail, more);
}

/* ---- the ports' own logs -------------------------------------------------- */

/* A port's log in the running: its folder's name, when the log was written */
typedef struct {
	char   name[256];
	time_t when;
} port_log;

/* Whether `a` goes in before `b`: written later, or at the same second the
 * first by name, so the same card always makes the same pack */
static bool port_before(const port_log *a, const port_log *b)
{
	return a->when != b->when ? a->when > b->when : strcmp(a->name, b->name) < 0;
}

/* `folder`'s log `name` in the Ports folder `pfd`, open to read, or NULL: a
 * folder that is not a link, then a log that is not a link and is a file.
 * Opened a step at a time with O_NOFOLLOW, so what the listing saw cannot be
 * swapped for a link to somewhere else before the read. `st` gets the log's
 * stat. */
static FILE *open_port_log(int pfd, const char *folder, const char *name, struct stat *st)
{
	int dfd = openat(pfd, folder, O_RDONLY | O_DIRECTORY | O_NOFOLLOW), fd;
	FILE *f;

	if (dfd < 0) return NULL;
	/* O_NONBLOCK: a pipe by that name cannot hold the pack up before fstat
	 * turns it away */
	fd = openat(dfd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
	close(dfd);
	if (fd < 0) return NULL;
	if (fstat(fd, st) != 0 || !S_ISREG(st->st_mode) || !(f = fdopen(fd, "r"))) {
		close(fd);
		return NULL;
	}
	return f;
}

/* One of a port's logs, `name`, into `dir`/ports/<folder>/<name>, masked,
 * its last `tail` only, with the time it was written (tar keeps it, so
 * whoever reads the pack sees when the port last ran) */
static bool pack_one_port_log(int pfd, const char *folder, const char *name, const char *dir,
                              const char *const *secrets, int n, long tail)
{
	char path[1024];
	struct stat st;
	struct utimbuf when;
	FILE *in;

	if (!(in = open_port_log(pfd, folder, name, &st))) return false;
	snprintf(path, sizeof path, "%s/ports/%s", dir, folder);
	if (mkdir(path, 0755) != 0 && errno != EEXIST) { fclose(in); return false; }
	snprintf(path, sizeof path, "%s/ports/%s/%s", dir, folder, name);
	if (!copy_masked_from(in, path, secrets, n, tail, NULL)) return false;
	when.actime = when.modtime = st.st_mtime;
	utime(path, &when);
	return true;
}

/* One port's logs: its log.txt, and with it the logs its first-time setup
 * writes beside it (LOGPACK_SETUP_LOGS, logpack.h) where they are there.
 * Whether its log.txt went in. */
static bool pack_port_log(int pfd, const char *folder, const char *dir,
                          const char *const *secrets, int n)
{
	static const char *const setup[] = { LOGPACK_SETUP_LOGS };
	size_t i;

	if (!pack_one_port_log(pfd, folder, PM_LOG, dir, secrets, n, LOGPACK_WIFI_TAIL)) return false;
	for (i = 0; i < sizeof setup / sizeof setup[0]; i++)
		pack_one_port_log(pfd, folder, setup[i], dir, secrets, n, LOGPACK_SETUP_TAIL);
	return true;
}

/* The ports' logs (logpack.h) from the Ports folder `ports` into `dir`:
 * PortMaster's, and the LOGPACK_PORT_LOGS written last. How many went in. */
static int pack_ports(const char *ports, const char *dir,
                      const char *const *secrets, int n)
{
	port_log best[LOGPACK_PORT_LOGS], pm = { "", 0 };
	char path[1024];
	int pfd, ld, kept = 0, packed = 0, i;
	DIR *d;
	struct dirent *e;

	if (!ports || !*ports || (pfd = open(ports, O_RDONLY | O_DIRECTORY)) < 0) return 0;
	/* The listing on a copy of the folder's descriptor: closedir closes it */
	if ((ld = dup(pfd)) < 0 || !(d = fdopendir(ld))) {
		if (ld >= 0) close(ld);
		close(pfd);
		return 0;
	}
	while ((e = readdir(d))) {
		port_log l;
		struct stat st;

		/* ".", "..", and the shelf's .media: none is a port */
		if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof l.name) continue;
		/* Looked at, not opened: a folder that is no link, with a log in it
		 * that is no link and a file. Two stats a port, the whole cost of a
		 * card with hundreds */
		if (fstatat(pfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISDIR(st.st_mode))
			continue;
		snprintf(path, sizeof path, "%s/%s", e->d_name, PM_LOG);
		if (fstatat(pfd, path, &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISREG(st.st_mode))
			continue;
		snprintf(l.name, sizeof l.name, "%s", e->d_name);
		l.when = st.st_mtime;
		/* PortMaster's own, whenever it is there; in any case, as the
		 * card (exFAT) matches names */
		if (!strcasecmp(l.name, PM_FOLDER)) { pm = l; continue; }
		/* Into the newest, in order, the oldest falling off the end */
		if (kept == LOGPACK_PORT_LOGS && !port_before(&l, &best[kept - 1])) continue;
		if (kept < LOGPACK_PORT_LOGS) kept++;
		for (i = kept - 1; i > 0 && port_before(&l, &best[i - 1]); i--) best[i] = best[i - 1];
		best[i] = l;
	}
	closedir(d);
	if (pm.name[0] || kept) {
		snprintf(path, sizeof path, "%s/ports", dir);
		if (mkdir(path, 0755) != 0 && errno != EEXIST) { close(pfd); return 0; }
	}
	if (pm.name[0] && pack_port_log(pfd, pm.name, dir, secrets, n)) packed++;
	for (i = 0; i < kept; i++)
		if (pack_port_log(pfd, best[i].name, dir, secrets, n)) packed++;
	close(pfd);
	return packed;
}

/* ---- the setup record ------------------------------------------------------ */

void logpack_setup_read(const char *boot, logpack_setup *out)
{
	char path[1024];
	struct stat st;
	FILE *f = NULL;
	int fd;

	memset(out, 0, sizeof *out);
	if (!*boot) {
		snprintf(out->say, sizeof out->say, "the boot partition could not be read (zyperos.log says why)");
		return;
	}
	snprintf(path, sizeof path, "%s/" LOGPACK_SETUP, boot);
	/* O_CLOEXEC: a program another thread starts meanwhile never keeps it,
	 * and the partition busy with it */
	fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0 && errno == ENOENT) {
		snprintf(out->say, sizeof out->say, "none on the boot partition");
		return;
	}
	snprintf(out->say, sizeof out->say, "could not be read");
	if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || !(f = fdopen(fd, "r"))) {
		if (fd >= 0) close(fd);
		return;
	}
	if ((out->text = malloc(LOGPACK_SETUP_MAX))) {
		out->len = fread(out->text, 1, LOGPACK_SETUP_MAX - 1, f);
		if (!ferror(f)) {
			while (out->len && (out->text[out->len - 1] == '\n' || !out->text[out->len - 1])) out->len--;
			snprintf(out->say, sizeof out->say, "%s", out->len ? LOGPACK_SETUP : "empty");
			if (out->len) out->text[out->len++] = '\n';
		} else {
			out->len = 0;
		}
	}
	fclose(f);
}

void logpack_setup_free(logpack_setup *s)
{
	free(s->text);
	memset(s, 0, sizeof *s);
}

/* The record into `dir`, masked as the rest; whether it went in */
static bool pack_setup(const logpack_setup *s, const char *dir, const char *const *secrets, int n)
{
	char path[1024];
	FILE *mem;

	if (!s || !s->len || !(mem = fmemopen(s->text, s->len, "r"))) return false;
	snprintf(path, sizeof path, "%s/" LOGPACK_SETUP, dir);
	return copy_masked_from(mem, path, secrets, n, 0, NULL);
}

static bool run(char *const argv[])
{
	pid_t pid = fork();
	int status;

	if (pid < 0) return false;
	if (pid == 0) {
		execvp(argv[0], argv);
		_exit(127);
	}
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR) return false;
	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* Those of them that grow, so their ends only: wifi.log, Sync's engine's own
 * and Board Tests' results */
static bool grows(const char *name)
{
	return !strncmp(name, "wifi.log", 8) || !strcmp(name, "syncthing.log") || !strcmp(name, BTEST_LOG_NAME);
}

/* What a file's lines are masked with beyond logpack_mask_line, or NULL */
static void (*more_for(const char *name))(char *, size_t)
{
	if (!strcmp(name, "syncthing.log")) return logpack_mask_syncthing;
	if (!strcmp(name, BTEST_LOG_NAME)) return mask_board_tests;
	return NULL;
}

/* Which files of the logs folder go in: every boot's zyperos.log, the USB
 * port's plugs (usblog.h), the Wi-Fi supplicant's joins and drops (wifi.log
 * and wifi.log.1, /etc/init.d/wpa_supplicant on the Pixel 2), Sync's engine's
 * own (syncthing.log, src/syncd.c: why it stopped is only there), Board Tests'
 * results (board-tests.log, src/boardtest.h), and the card
 * checks after a power-off that left the card dirty (card-check.txt,
 * plastron's /etc/init.d/datapart: what fsck.exfat found and did), and the
 * second card's (second-card-check.txt, plastron's cardslot: its check at
 * each mount and a Repair's, where a check that left errors is told), and the
 * battery's level and voltage at each start, jump and power-off (battery.log,
 * plastron's battlog on the Brick, the Brick Pro and the Smart Pro: whether a
 * battery runs down while the handheld is off is only there). The system log
 * is not one of them: logpack_build takes it as text, never from the card */
static bool packed(const char *name)
{
	return !strncmp(name, "zyperos.log", 10) || !strcmp(name, "usb.log") ||
	       !strcmp(name, "kernel.log") ||
	       !strcmp(name, "wifi.log") || !strcmp(name, "wifi.log.1") ||
	       !strcmp(name, "syncthing.log") ||
	       /* Board Tests' results (src/boardtest.h) */
	       !strcmp(name, BTEST_LOG_NAME) ||
	       !strcmp(name, "card-check.txt") || !strcmp(name, "second-card-check.txt") ||
	       !strcmp(name, "battery.log") ||
	       /* and the reports of a panic or a reset before a start
	        * (crash-*.txt, plastron's /usr/sbin/crashlog) */
	       (!strncmp(name, "crash-", 6) && strlen(name) > 10 &&
	        !strcmp(name + strlen(name) - 4, ".txt"));
}

const char *logpack_system_logs[LOGPACK_SYSTEM_LOGS] = { "/tmp/sppad.log", NULL };

static bool pack_build(const char *logs_dir, const char *update_dir, const char *ports_dir, const logpack_setup *setup,
                       const char *about, const char *syslog, const char *const *secrets, int n,
                       const char *folder, const char *out, char *err, size_t en)
{
	char stage[] = "/tmp/zyperos-logpack.XXXXXX", dir[512], path[1024], from[1024];
	DIR *d;
	struct dirent *e;
	FILE *f;
	int logs = 0;
	bool ok;

	err[0] = '\0';
	if (!mkdtemp(stage)) { snprintf(err, en, "no room in /tmp"); return false; }
	snprintf(dir, sizeof dir, "%s/%s", stage, folder);
	if (mkdir(dir, 0755) != 0) { snprintf(err, en, "no room in /tmp"); ok = false; goto out; }

	if ((d = opendir(logs_dir))) {
		while ((e = readdir(d))) {
			if (!packed(e->d_name)) continue;
			snprintf(from, sizeof from, "%s/%s", logs_dir, e->d_name);
			snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
			if (copy_masked(from, path, secrets, n, grows(e->d_name) ? LOGPACK_WIFI_TAIL : 0,
			                more_for(e->d_name))) logs++;
		}
		closedir(d);
	}
	/* System Update's own log, in its state folder beside the logs: what
	 * zyperos-update did at each check, download and Roll Back and why it
	 * refused one, and what the boot switch (update/apply.sh) did at each
	 * start. The one before it rotated too, as the program keeps it. Its
	 * end only, as wifi.log's */
	if (update_dir) {
		static const char *const NAMES[][2] = { { "log", "update.log" }, { "log.1", "update.log.1" } };
		size_t i;

		for (i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
			snprintf(from, sizeof from, "%s/%s", update_dir, NAMES[i][0]);
			snprintf(path, sizeof path, "%s/%s", dir, NAMES[i][1]);
			if (copy_masked(from, path, secrets, n, LOGPACK_WIFI_TAIL, NULL)) logs++;
		}
	}
	/* The system log, its Bluetooth lines alone and masked, into the pack
	 * only (src/logpack.h) */
	if (syslog && *syslog) {
		static char kept[1 << 16];

		if (logpack_syslog(syslog, kept, sizeof kept, secrets, n) > 0) {
			snprintf(path, sizeof path, "%s/system.log", dir);
			if ((f = fopen(path, "w"))) {
				fputs(kept, f);
				fclose(f);
			}
		}
	}
	{
		int i;

		for (i = 0; i < LOGPACK_SYSTEM_LOGS && logpack_system_logs[i]; i++) {
			const char *name = strrchr(logpack_system_logs[i], '/');

			snprintf(path, sizeof path, "%s/%s", dir, name ? name + 1 : logpack_system_logs[i]);
			if (copy_masked(logpack_system_logs[i], path, secrets, n, LOGPACK_WIFI_TAIL, NULL)) logs++;
		}
	}
	logs += pack_ports(ports_dir, dir, secrets, n);
	if (pack_setup(setup, dir, secrets, n)) logs++;
	snprintf(path, sizeof path, "%s/about.txt", dir);
	if ((f = fopen(path, "w"))) {
		const char *line = about ? about : "";

		/* about.txt names the same things a log does, so it is masked too.
		 * Line by line and blank lines kept: strtok ran two newlines into
		 * one and lost the gap before the shelves. */
		while (*line) {
			const char *nl = strchr(line, '\n');
			size_t len = nl ? (size_t)(nl - line) : strlen(line);
			char buf[1024];

			snprintf(buf, sizeof buf, "%.*s", (int)(len < sizeof buf ? len : sizeof buf - 1), line);
			logpack_mask_line(buf, sizeof buf, secrets, n);
			fprintf(f, "%s\n", buf);
			line += len + (nl ? 1 : 0);
		}
		if (setup) fprintf(f, "\nSetup record: %s\n", setup->say);
		fclose(f);
	}
	if (!logs) { snprintf(err, en, "no logs found"); ok = false; goto out; }

	{
		char *argv[] = { (char *)"tar", (char *)"-czf", (char *)out, (char *)"-C",
		                 stage, (char *)folder, NULL };

		remove(out);
		ok = run(argv);
		if (!ok) snprintf(err, en, "tar failed");
	}
out:
	{
		char *argv[] = { (char *)"rm", (char *)"-rf", stage, NULL };

		run(argv);
	}
	return ok;
}

/* One pack at a time: its system log is kept in a buffer of its own, and
 * Report a Bug packs on a thread of its own while File Transfer's Download
 * logs packs on the screens' (logpack.h) */
bool logpack_build(const char *logs_dir, const char *update_dir, const char *ports_dir, const logpack_setup *setup,
                   const char *about, const char *syslog, const char *const *secrets, int n,
                   const char *folder, const char *out, char *err, size_t en)
{
	static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
	bool ok;

	pthread_mutex_lock(&one);
	ok = pack_build(logs_dir, update_dir, ports_dir, setup, about, syslog, secrets, n, folder, out, err, en);
	pthread_mutex_unlock(&one);
	return ok;
}
