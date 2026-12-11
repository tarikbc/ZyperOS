/* SPDX-License-Identifier: GPL-3.0-only */
/* src/pathat.c, files under a root with no link followed: on a made-up card in a temporary folder that holds links out
 * of it (a folder link, a file link named like an upload's .part) and a folder swapped for a link after it was opened. Nothing
 * may be written, renamed or deleted outside the card. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "pathat.h"

#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#ifdef __linux__
#include <sys/sysmacros.h>   /* makedev */
#endif
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, checks;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

static char top[512], card[600], out[600];

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f || fputs(text, f) < 0 || fclose(f)) {
		perror(path);
		exit(2);
	}
}

static int same(const char *path, const char *text)
{
	char buf[256] = "";
	FILE *f = fopen(path, "r");
	size_t n;

	if (!f) return 0;
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = 0;
	return !strcmp(buf, text);
}

static int exists(const char *path)
{
	struct stat st;

	return !lstat(path, &st);
}

static void P(char *buf, size_t n, const char *a, const char *b) { snprintf(buf, n, "%s/%s", a, b); }

/* An open that waits for ever (a FIFO opened as a file) is a failure, not
 * a hung check */
static void on_alarm(int sig)
{
	static const char m[] = "FAIL an open waited (a FIFO under a file's name)\n";

	(void)sig;
	if (write(1, m, sizeof m - 1) < 0) _exit(1);
	_exit(1);
}

int main(void)
{
	char p[700], q[700];
	struct stat st;
	int root, fd, dir;
	const char *leaf;

	snprintf(top, sizeof top, "%s/pathat-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(top)) { perror("mkdtemp"); return 2; }
	P(card, sizeof card, top, "card");
	P(out, sizeof out, top, "systemcard");
	mkdir(card, 0755);
	mkdir(out, 0755);
	P(p, sizeof p, out, "secret.gba");
	put(p, "the only copy");
	P(p, sizeof p, card, "roms");
	mkdir(p, 0755);
	P(p, sizeof p, card, "roms/gba");
	mkdir(p, 0755);
	P(p, sizeof p, card, "roms/gba/game.gba");
	put(p, "a game");
	/* links out of the card: a folder, and a file named as an upload's part */
	P(p, sizeof p, card, "roms/psx");
	if (symlink(out, p)) { perror("symlink"); return 2; }
	P(p, sizeof p, card, "roms/gba/new.gba.part");
	P(q, sizeof q, out, "secret.gba");
	if (symlink(q, p)) { perror("symlink"); return 2; }

	root = at_root(card);
	ck(root >= 0, "the card's root opens");

	/* writes */
	errno = 0;
	fd = at_open(root, "roms/psx/x.bin", O_WRONLY | O_CREAT | O_EXCL, 0644);
	ck(fd < 0 && errno == ELOOP, "a new file through a folder link is refused (ELOOP)");
	P(p, sizeof p, out, "x.bin");
	ck(!exists(p), "nothing made beyond the folder link");
	errno = 0;
	fd = at_open(root, "roms/gba/new.gba.part", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	ck(fd < 0 && errno == ELOOP, "an upload's .part that is a link is refused (ELOOP)");
	errno = 0;
	fd = at_open(root, "roms/gba/new.gba.part", O_WRONLY | O_CREAT | O_EXCL, 0644);
	ck(fd < 0, "a fresh .part (O_EXCL) is refused where a link has its name");
	errno = 0;
	fd = at_open(root, "roms/gba/new.gba.part", O_WRONLY | O_APPEND, 0);
	ck(fd < 0 && errno == ELOOP, "a resumed .part that is a link is refused (ELOOP)");
	ck(same(q, "the only copy"), "the file the links point at is untouched");
	errno = 0;
	fd = at_open(root, "../systemcard/secret.gba", O_WRONLY, 0);
	ck(fd < 0 && errno == EPERM, "\"..\" is refused (EPERM)");
	errno = 0;
	fd = at_open(root, "roms/gba/../../../systemcard/secret.gba", O_WRONLY, 0);
	ck(fd < 0 && errno == EPERM, "\"..\" inside a path is refused (EPERM)");
	fd = at_open(root, "roms/gba/ok.gba", O_WRONLY | O_CREAT | O_EXCL, 0644);
	ck(fd >= 0 && write(fd, "x", 1) == 1 && !close(fd), "a plain file in a plain folder is written");
	P(p, sizeof p, card, "roms/gba/ok.gba");
	ck(same(p, "x"), "...where it was asked for");
	dir = at_dir(root, "roms/gba/.media/covers", true);
	ck(dir >= 0, "missing folders are made inside");
	if (dir >= 0) close(dir);
	P(p, sizeof p, card, "roms/gba/.media/covers");
	ck(!lstat(p, &st) && S_ISDIR(st.st_mode), "...as folders on the card");
	errno = 0;
	dir = at_dir(root, "roms/psx/.media", true);
	ck(dir < 0 && errno == ELOOP, "no folder is made through a folder link");
	P(p, sizeof p, out, ".media");
	ck(!exists(p), "...nothing beyond it");

	/* deletes and renames */
	ck(!at_unlink(root, "roms/gba/new.gba.part", 0), "deleting a link deletes the link");
	ck(same(q, "the only copy"), "...never what it points at");
	errno = 0;
	ck(at_unlink(root, "roms/psx/secret.gba", 0) < 0 && errno == ELOOP, "a delete through a folder link is refused");
	ck(same(q, "the only copy"), "...the system card's file stays");
	errno = 0;
	ck(at_rename(root, "roms/gba/ok.gba", "roms/psx/ok.gba") < 0 && errno == ELOOP,
	   "a rename into a folder link is refused");
	P(p, sizeof p, out, "ok.gba");
	ck(!exists(p), "...nothing moved off the card");
	ck(!at_rename(root, "roms/gba/ok.gba", "roms/gba/ok2.gba"), "a rename inside the card works");
	ck(!at_lstat(root, "roms/psx", &st) && S_ISLNK(st.st_mode), "lstat describes a link, never follows it");
	ck(!at_inside(card, "roms/psx/secret.gba") && at_inside(card, "roms/gba/game.gba"),
	   "at_inside: a path through a link is not inside, a plain one is");

	/* what is not a plain file under a game's or a part's name: a FIFO
	 * (its open would wait for a writer for ever), a device node, a
	 * socket; only a plain file opens */
	signal(SIGALRM, on_alarm);
	alarm(10);
	P(p, sizeof p, card, "roms/gba/fifo.gba");
	ck(!mkfifo(p, 0644), "a FIFO named as a game");
	errno = 0;
	fd = at_open(root, "roms/gba/fifo.gba", O_RDONLY, 0);
	ck(fd < 0 && errno == EINVAL, "a FIFO is refused at once (EINVAL), not waited on");
	if (fd >= 0) close(fd);
	errno = 0;
	fd = at_open(root, "roms/gba/fifo.gba", O_WRONLY | O_TRUNC, 0);
	ck(fd < 0, "a FIFO is refused for writing too");
	if (fd >= 0) close(fd);
	P(p, sizeof p, card, "roms/gba/node.part");
	if (!mknod(p, S_IFCHR | 0644, makedev(1, 3))) {
		/* root (CI's container): a character node, /dev/null's numbers */
		errno = 0;
		fd = at_open(root, "roms/gba/node.part", O_WRONLY, 0);
		ck(fd < 0 && errno == EINVAL, "a device node is refused (EINVAL)");
		if (fd >= 0) close(fd);
	} else {
		/* not root: a socket stands for a node that is not a file */
		struct sockaddr_un su = { .sun_family = AF_UNIX };
		int s = socket(AF_UNIX, SOCK_STREAM, 0);
		char rel[sizeof su.sun_path];

		if (chdir(card)) perror(card);
		snprintf(su.sun_path, sizeof su.sun_path, "roms/gba/sock.part");
		ck(s >= 0 && !bind(s, (struct sockaddr *)&su, sizeof su), "a socket named as a part file");
		snprintf(rel, sizeof rel, "%s", su.sun_path);
		errno = 0;
		fd = at_open(root, rel, O_WRONLY, 0);
		ck(fd < 0, "a socket is refused");
		if (fd >= 0) close(fd);
		if (s >= 0) close(s);
	}
	fd = at_open(root, "roms/gba/game.gba", O_RDONLY, 0);
	ck(fd >= 0 && (fcntl(fd, F_GETFL) & O_NONBLOCK) == 0, "a plain file opens, blocking as asked");
	if (fd >= 0) close(fd);
	alarm(0);

	/* a folder swapped for a link after it was opened: what is open stays
	 * on the card */
	P(p, sizeof p, card, "roms/nes");
	mkdir(p, 0755);
	dir = at_parent(root, "roms/nes/new.nes.part", false, &leaf);
	ck(dir >= 0 && !strcmp(leaf, "new.nes.part"), "the parent folder opens, with the name");
	P(q, sizeof q, card, "roms/nes-moved");
	ck(!rename(p, q) && !symlink(out, p), "the folder is moved away and a link put in its place");
	fd = dir >= 0 ? openat(dir, leaf, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644) : -1;
	ck(fd >= 0, "the open folder still takes the new file");
	if (fd >= 0) close(fd);
	if (dir >= 0) close(dir);
	P(p, sizeof p, out, "new.nes.part");
	ck(!exists(p), "...not beyond the link put in after");
	P(p, sizeof p, card, "roms/nes-moved/new.nes.part");
	ck(exists(p), "...but in the card's own folder");
	errno = 0;
	fd = at_open(root, "roms/nes/again.part", O_WRONLY | O_CREAT | O_EXCL, 0644);
	ck(fd < 0 && errno == ELOOP, "a new walk meets the link and refuses it");

	close(root);

	{
		char cmd[700];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", top);
		if (system(cmd)) printf("note: could not remove %s\n", top);
	}
	printf("pathat: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
