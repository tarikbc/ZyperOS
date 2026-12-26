/* SPDX-License-Identifier: GPL-3.0-only */
/* A game whose emulator stopped, recorded where it stopped (src/gamestall.h) */
#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "gamestall.h"

void gamestall_begin(gamestall *g)
{
	memset(g, 0, sizeof *g);
}

/* A small file whole into `buf`, ended; its length, -1 for none */
static int slurp(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got, all = 0;

	if (fd < 0) return -1;
	while (all < (ssize_t)n - 1 && (got = read(fd, buf + all, n - 1 - (size_t)all)) > 0) all += got;
	close(fd);
	buf[all] = '\0';
	return (int)all;
}

/* utime and stime, fields 14 and 15, counted past the name's last ")",
 * which may hold spaces and parentheses itself */
static bool stat_ticks(const char *stat, unsigned long long *ticks, char *state)
{
	const char *p = strrchr(stat, ')');
	unsigned long long ut, st;
	int field;

	if (!p) return false;
	p++;
	/* field 3, the state, is the first after the name */
	while (*p == ' ') p++;
	if (state) *state = *p;
	for (field = 3; field < 14 && *p; field++) {
		p = strchr(p, ' ');
		if (!p) return false;
		while (*p == ' ') p++;
	}
	if (sscanf(p, "%llu %llu", &ut, &st) != 2) return false;
	*ticks = ut + st;
	return true;
}

bool gamestall_turns(const char *path, int pid, unsigned *turns)
{
	uint32_t words[2] = { 0, 0 };
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	if (fd < 0) return false;
	got = read(fd, words, sizeof words);
	close(fd);
	if (got != (ssize_t)sizeof words || pid <= 0 || words[0] != (uint32_t)pid) return false;
	*turns = words[1];
	return true;
}

/* A thread that plays the sound by itself, whatever the game does: SDL's
 * (SDL_audio.c names them SDLAudioP and the device's number), and the one of
 * Bluetooth's alsa-lib plugin */
static bool sounds(const char *comm)
{
	return !strncmp(comm, "SDLAudio", 8) || !strcmp(comm, "pcm-io\n") || !strcmp(comm, "pcm-io");
}

bool gamestall_work(const char *proc, int pid, unsigned long long *ticks, unsigned long long *bytes)
{
	char path[320], buf[1024];
	const char *p;
	struct dirent *e;
	DIR *d;
	bool any = false;

	*ticks = *bytes = 0;
	if (pid <= 0) return false;
	snprintf(path, sizeof path, "%s/%d/task", proc, pid);
	if (!(d = opendir(path))) return false;
	while ((e = readdir(d))) {
		unsigned long long t = 0;

		if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "%s/%d/task/%s/comm", proc, pid, e->d_name);
		if (slurp(path, buf, sizeof buf) > 0 && sounds(buf)) continue;
		snprintf(path, sizeof path, "%s/%d/task/%s/stat", proc, pid, e->d_name);
		if (slurp(path, buf, sizeof buf) <= 0 || !stat_ticks(buf, &t, NULL)) continue;
		*ticks += t;
		any = true;
	}
	closedir(d);
	snprintf(path, sizeof path, "%s/%d/io", proc, pid);
	if (slurp(path, buf, sizeof buf) > 0) {
		unsigned long long r = 0, w = 0;

		if ((p = strstr(buf, "\nread_bytes: "))) sscanf(p, " read_bytes: %llu", &r);
		if ((p = strstr(buf, "\nwrite_bytes: "))) sscanf(p, " write_bytes: %llu", &w);
		*bytes = r + w;
	}
	return any;
}

/* The game does something: nothing is counted from before now. True when it
 * had been said to be stuck */
static bool works(gamestall *g, unsigned now)
{
	bool was = g->said;

	if (was) g->stood = now - g->turned;
	g->since = g->turned = now;
	g->said = false;
	return was;
}

gamestall_word gamestall_look(gamestall *g, const char *proc, const char *turns, int pid, unsigned now)
{
	unsigned long long ticks, bytes;
	unsigned n = 0;
	bool counted = gamestall_turns(turns, pid, &n);

	if (counted && (!g->counted || n != g->turns)) {
		bool first = !g->counted;

		g->counted = true;
		g->turns = n;
		g->based = false;
		return works(g, now) && !first ? GAMESTALL_WENT_ON : GAMESTALL_NOTHING;
	}
	if (!counted && g->counted) {
		g->counted = false;
		g->based = false;
	}
	if (counted && g->said) return GAMESTALL_NOTHING;
	if (!gamestall_work(proc, pid, &ticks, &bytes)) {
		g->based = false;
		return GAMESTALL_NOTHING;
	}
	if (!g->based || ticks < g->ticks || ticks - g->ticks > GAMESTALL_IDLE || bytes != g->bytes) {
		bool first = !g->based;

		g->based = true;
		g->ticks = ticks;
		g->bytes = bytes;
		g->since = now;
		if (counted) return GAMESTALL_NOTHING;
		return works(g, now) && !first ? GAMESTALL_WENT_ON : GAMESTALL_NOTHING;
	}
	if (g->said || g->records >= GAMESTALL_MOST || now - g->since < GAMESTALL_MS) return GAMESTALL_NOTHING;
	g->said = true;
	g->records++;
	return GAMESTALL_STUCK;
}

/* One line out, as the log's own lines go */
static void put(int fd, const char *line)
{
	size_t n = strlen(line);

	if (write(fd, line, n) < 0) { /* nowhere else to say it */ }
}

void gamestall_record(const char *proc, int pid, int fd)
{
	char path[320], buf[4096], line[600], comm[64], wchan[96];
	DIR *d;
	struct dirent *e;
	unsigned long long ticks;
	bool told;
	int fs;

	snprintf(path, sizeof path, "%s/%d/io", proc, pid);
	told = access(path, R_OK) == 0;
	snprintf(line, sizeof line,
	         "game: Diatom (pid %d) stands still while its game runs: for %u s its loop has not come round, "
	         "only the sound used the CPU, and the card was not read%s. Where each of its threads is, for "
	         "the report:\n", pid, GAMESTALL_MS / 1000u, told ? "" : " (this kernel does not say)");
	put(fd, line);
	snprintf(path, sizeof path, "%s/%d/task", proc, pid);
	if ((d = opendir(path))) {
		while ((e = readdir(d))) {
			char state = '?', *s, *nl;

			if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
			snprintf(path, sizeof path, "%s/%d/task/%s/comm", proc, pid, e->d_name);
			if (slurp(path, comm, sizeof comm) < 0) snprintf(comm, sizeof comm, "?");
			if ((nl = strchr(comm, '\n'))) *nl = '\0';
			snprintf(path, sizeof path, "%s/%d/task/%s/stat", proc, pid, e->d_name);
			if (slurp(path, buf, sizeof buf) > 0) stat_ticks(buf, &ticks, &state);
			snprintf(path, sizeof path, "%s/%d/task/%s/wchan", proc, pid, e->d_name);
			if (slurp(path, wchan, sizeof wchan) < 0) snprintf(wchan, sizeof wchan, "?");
			if ((nl = strchr(wchan, '\n'))) *nl = '\0';
			snprintf(line, sizeof line, "game:   thread %s (%s), state %c, waiting in %s\n", e->d_name, comm,
			         state, wchan[0] && strcmp(wchan, "0") ? wchan : "-");
			put(fd, line);
			snprintf(path, sizeof path, "%s/%d/task/%s/stack", proc, pid, e->d_name);
			if (slurp(path, buf, sizeof buf) > 0)
				for (s = strtok(buf, "\n"); s; s = strtok(NULL, "\n")) {
					snprintf(line, sizeof line, "game:     %s\n", s);
					put(fd, line);
				}
		}
		closedir(d);
	} else {
		put(fd, "game:   its threads could not be read\n");
	}
	put(fd, "game: the kernel's blocked tasks follow in its own lines (sysrq w), and this log is written "
	        "to the card\n");
	snprintf(path, sizeof path, "%s/sysrq-trigger", proc);
	if ((fs = open(path, O_WRONLY | O_APPEND | O_CLOEXEC)) >= 0) {
		if (write(fs, "w", 1) < 0) { /* the record above stands */ }
		close(fs);
	}
	fsync(fd);
}

bool gamestall_watch(gamestall *g, int pid, unsigned now)
{
	const char *now_file = getenv("DIATOM_NOW");   /* as diatom/src/now.c reads it */
	char turns[520], line[160];

	if (g->looked && now - g->looked < GAMESTALL_LOOK) return false;
	g->looked = now ? now : 1;
	snprintf(turns, sizeof turns, "%s.turns", now_file && *now_file ? now_file : "/tmp/diatom-now");
	switch (gamestall_look(g, "/proc", turns, pid, now)) {
	case GAMESTALL_STUCK:
		gamestall_record("/proc", pid, 2);
		return true;
	case GAMESTALL_WENT_ON:
		snprintf(line, sizeof line, "game: Diatom went on after %u s: it was not stuck\n", g->stood / 1000u);
		put(2, line);
		return false;
	case GAMESTALL_NOTHING:
		break;
	}
	return false;
}
