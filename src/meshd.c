/* SPDX-License-Identifier: GPL-3.0-only */
/* Private Network's engine (src/meshd.h) */
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "db.h"
#include "meshd.h"
#include "meshspeed.h"
#include "platform.h"
#include "wipe.h"

#ifdef MSG_NOSIGNAL
#define NOSIGPIPE MSG_NOSIGNAL
#else
#define NOSIGPIPE 0      /* the Mac's host check: SO_NOSIGPIPE, at the accept */
#endif

#define KEY_ON "mesh.on"
/* The longest line of the program: 64 devices, their names as long as they come */
#define LINE_MAX_ (64 * 1024)
/* How long the program has to end. To tell its service that this handheld
 * leaves takes a request, which may wait 20 seconds for its answer. */
#define QUIT_MS  5000
#define LEAVE_MS 30000

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
#define LOCK()   pthread_mutex_lock(&mu)
#define UNLOCK() pthread_mutex_unlock(&mu)

static struct {
	char name[64], sock[108];
	const mesh_service *have[4];
	int nhave;
	const mesh_service *svc;   /* signed in to, or signing out of */
	bool signed_in, on, in_game;
	mesh_run run;
	uint32_t lan_ip;
	mesh_status st;
	char word[MESH_WORD];      /* which network this is (mesh_network) */
	bool other;                /* a sign-in since: the next one that is up is another */
	/* the program */
	long pid;
	bool stopped;
	bool may_start;            /* something changed since it last ended by itself */
	bool ending, forget;       /* told to go; and its folder goes after it */
	unsigned end_by, stopped_at;
	int listener, conn;
	char *in;
	size_t in_len;
	bool in_skip;              /* the rest of a line too long to be one */
	/* what it has still to be told */
	char token[MESH_TOKEN_LEN + 1];
	bool gave_token, refresh, network, leave;
	bool needed;               /* a start of the launcher does not hold it back */
	/* what the launcher last drew */
	bool changed;
	bool shot;       /* a made-up network (meshd_shot): a pass does nothing */
	char drawn[96];
} g = { .listener = -1, .conn = -1 };

/* ---- the card ------------------------------------------------------------- */

static void dir_of(const mesh_service *svc, char *out, size_t n)
{
	snprintf(out, n, "%s/mesh/%s", P_USERDATA, svc->id);
}

/* Beside the folder: the player signed out, and what is in it still goes */
static void mark_of(const mesh_service *svc, char *out, size_t n)
{
	snprintf(out, n, "%s/mesh/%s.signed-out", P_USERDATA, svc->id);
}

/* Signed in to it, whatever a sign-out has not taken away yet */
static bool kept(const mesh_service *svc)
{
	char path[600], dir[512];

	mark_of(svc, path, sizeof path);
	if (!access(path, F_OK)) return false;
	dir_of(svc, dir, sizeof dir);
	snprintf(path, sizeof path, "%s/%s", dir, svc->state);
	return access(path, F_OK) == 0;
}

/* The names in the engine's own folder, on the card and not in memory alone */
static bool sync_names(void)
{
	char dir[512];
	int fd;
	bool ok;

	snprintf(dir, sizeof dir, "%s/mesh", P_USERDATA);
	if ((fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) return false;
	ok = fsync(fd) == 0;
	close(fd);
	return ok;
}

/* A sign-out counts from here. Its program can take 30 seconds more, and a
 * crash or a power cut in them would leave the sign-in whole. */
static void mark_out(const mesh_service *svc)
{
	char dir[512], path[600];
	int fd;
	bool ok;

	snprintf(dir, sizeof dir, "%s/mesh", P_USERDATA);
	mkdir(dir, 0700);
	mark_of(svc, path, sizeof path);
	fd = open(path, O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
	ok = fd >= 0 && fsync(fd) == 0;
	if (fd >= 0) close(fd);
	if (ok && sync_names()) return;
	/* A card with no room for it: the sign-in itself goes now, and a program
	 * that does not run cannot tell its service */
	dir_of(svc, dir, sizeof dir);
	snprintf(path, sizeof path, "%s/%s", dir, svc->state);
	unlink(path);
	sync_names();
}

static void forget_files(const mesh_service *svc)
{
	char dir[512], path[800];
	struct dirent *e;
	DIR *d;

	dir_of(svc, dir, sizeof dir);
	if ((d = opendir(dir))) {
		while ((e = readdir(d))) {
			snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
			unlink(path);
		}
		closedir(d);
		rmdir(dir);
	}
	/* The mark is the last to go, and only from a folder that is gone on the
	 * card too. With none there, unlink has nothing to do */
	mark_of(svc, path, sizeof path);
	if (access(dir, F_OK) && sync_names()) unlink(path);
	snprintf(path, sizeof path, "%s/mesh", P_USERDATA);
	rmdir(path);
}

/* At a start, before anything runs: the rest of a sign-out, and what a sign-in
 * that was cut left, which is none and still has a key in it */
static void clear_left(const mesh_service *svc)
{
	char dir[512], path[600];

	dir_of(svc, dir, sizeof dir);
	mark_of(svc, path, sizeof path);
	if (kept(svc)) {
		snprintf(path, sizeof path, "%s/%s.tmp", dir, svc->state);
		unlink(path);
	} else if (!access(path, F_OK) || !access(dir, F_OK)) forget_files(svc);
}

/* ---- which network --------------------------------------------------------- */

static void word_path(const mesh_service *svc, char *out, size_t n)
{
	char dir[512];

	dir_of(svc, dir, sizeof dir);
	snprintf(out, n, "%s/which", dir);
}

static bool word_read(const char *path, char *out)
{
	char b[MESH_WORD + 1] = "";
	FILE *f = fopen(path, "r");
	size_t n;

	if (!f) return false;
	n = fread(b, 1, sizeof b - 1, f);
	fclose(f);
	/* One the power cut in the middle is none, and a new one is made */
	if (n != MESH_WORD - 1 || strspn(b, "0123456789abcdef") != n) return false;
	memcpy(out, b, MESH_WORD);
	return true;
}

static void word_new(const char *path, char *out)
{
	unsigned char r[(MESH_WORD - 1) / 2];
	int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
	bool got = fd >= 0 && read(fd, r, sizeof r) == (ssize_t)sizeof r;

	if (fd >= 0) close(fd);
	out[0] = '\0';
	if (!got) return;
	for (size_t i = 0; i < sizeof r; i++) snprintf(out + 2 * i, 3, "%02x", r[i]);
	unlink(path);
	/* A card that does not take it: good until the launcher ends */
	fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0) return;
	if (write(fd, out, MESH_WORD - 1) != MESH_WORD - 1) unlink(path);
	close(fd);
}

/* Its devices can be reached: it has its word by now, a new one when the
 * player signed in since */
static void word_now(void)
{
	char path[600];

	/* What the program said before it was given the new sign-in is of the
	 * network before */
	if (g.token[0] || (g.st.state != MS_UP && g.st.state != MS_KNOWN_ONLY)) return;
	word_path(g.svc, path, sizeof path);
	if (g.other && g.st.state == MS_UP) {
		word_new(path, g.word);
		g.other = false;
	} else if (!g.word[0] && !word_read(path, g.word)) word_new(path, g.word);
}

/* ---- the process ------------------------------------------------------------ */

static const char *program(const mesh_service *svc)
{
	const char *other = getenv(svc->env);

	return other && *other ? other : svc->program;
}

static bool alive(void)
{
	return g.pid > 0 && kill((pid_t)g.pid, 0) == 0;
}

static void close_fd(int *fd)
{
	if (*fd >= 0) close(*fd);
	*fd = -1;
}

static void pid_path(char *out, size_t n)
{
	snprintf(out, n, "%s.pid", g.sock);
}

/* One an earlier launcher left as it crashed: in a game it is stopped, so it
 * never saw its socket close */
static void end_left_over(void)
{
	char path[128], cmdline[1024] = "";
	const char *name;
	long pid = 0;
	size_t len, i;
	FILE *f;

	pid_path(path, sizeof path);
	if (!(f = fopen(path, "r"))) return;
	if (fscanf(f, "%ld", &pid) != 1) pid = 0;
	fclose(f);
	unlink(path);
	if (pid <= 1 || kill((pid_t)pid, 0)) return;
	/* Another program may have its number by now */
	snprintf(path, sizeof path, "/proc/%ld/cmdline", pid);
	if ((f = fopen(path, "r"))) {
		len = fread(cmdline, 1, sizeof cmdline - 1, f);
		fclose(f);
		for (i = 0; i < len; i++) if (!cmdline[i]) cmdline[i] = ' ';
		for (i = 0, name = NULL; mesh_services[i] && !name; i++) name = strstr(cmdline, program(mesh_services[i]));
		if (!name) return;
	}
	kill((pid_t)pid, SIGKILL);
	/* Until it is gone it can write to its folder */
	for (i = 0; i < 100 && !kill((pid_t)pid, 0); i++) {
		struct timespec ts = { 0, 10 * 1000000L };

		nanosleep(&ts, NULL);
	}
	fprintf(stderr, "mesh: ended the program an earlier launcher left\n");
}

static int listen_here(void)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int s = socket(AF_UNIX, SOCK_STREAM, 0);

	if (s < 0) return -1;
	fcntl(s, F_SETFD, FD_CLOEXEC);
	fcntl(s, F_SETFL, O_NONBLOCK);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", g.sock);
	unlink(g.sock);
	if (bind(s, (struct sockaddr *)&a, sizeof a) || chmod(g.sock, 0600) || listen(s, 1)) {
		close(s);
		return -1;
	}
	return s;
}

static void set_state(mesh_state s, mesh_why w)
{
	g.st.state = s;
	g.st.why = w;
	g.changed = true;
}

static void start(void)
{
	/* The tunnel's driver is a module on some kernels. A service's library may
	 * print each of its parts' names as they start: that is not for the log,
	 * and its errors are. */
	static const char SH[] = "[ -c /dev/net/tun ] || modprobe tun 2>/dev/null; exec \"$@\" >/dev/null";
	const char *argv[5 + 16];
	char dir[512], buf[700], path[600];
	FILE *f;

	g.may_start = false;
	g.gave_token = false;
	g.in_len = 0;
	g.in_skip = false;
	dir_of(g.svc, dir, sizeof dir);
	argv[0] = "/bin/sh";
	argv[1] = "-c";
	argv[2] = SH;
	argv[3] = "sh";
	argv[4] = program(g.svc);
	if (!g.leave) {
		/* A new sign-in's: the one before is done with, even one whose files
		 * did not go */
		mark_of(g.svc, path, sizeof path);
		unlink(path);
	}
	g.svc->args(argv + 5, 16, g.sock, dir, g.name, buf, sizeof buf);
	g.listener = listen_here();
	if (g.listener >= 0) g.pid = plat_spawn_detached_pid((char *const *)argv, NULL, "/");
	if (g.listener < 0 || g.pid <= 0) {
		fprintf(stderr, "mesh: could not start the program: %s\n", strerror(errno));
		close_fd(&g.listener);
		g.pid = 0;
		set_state(MS_FAILED, MW_NONE);
		return;
	}
	g.stopped = false;
	set_state(MS_JOINING, MW_NONE);
	pid_path(path, sizeof path);
	if ((f = fopen(path, "w"))) {
		fprintf(f, "%ld\n", g.pid);
		fclose(f);
	}
	/* First to go when a game needs the memory: started again after it */
	snprintf(path, sizeof path, "/proc/%ld/oom_score_adj", g.pid);
	if ((f = fopen(path, "w"))) {
		fputs("1000", f);
		fclose(f);
	}
	fprintf(stderr, "mesh: started (pid %ld)\n", g.pid);
}

static void stop(void)
{
	if (g.stopped || !alive()) return;
	kill((pid_t)g.pid, SIGSTOP);
	g.stopped = true;
	g.stopped_at = plat_now_ms();
}

static void cont(void)
{
	if (!g.stopped || !alive()) return;
	kill((pid_t)g.pid, SIGCONT);
	g.stopped = false;
	/* The time it was stopped was not its own */
	if (g.ending) g.end_by += plat_now_ms() - g.stopped_at;
}

/* It is gone */
static void gone(void)
{
	char path[128];

	close_fd(&g.conn);
	close_fd(&g.listener);
	unlink(g.sock);
	pid_path(path, sizeof path);
	unlink(path);
	g.pid = 0;
	g.stopped = false;
	g.network = false;
	if (g.ending) {
		if (g.forget) forget_files(g.svc);
		g.ending = g.forget = false;
		g.may_start = true;
		fprintf(stderr, "mesh: ended\n");
	} else {
		fprintf(stderr, "mesh: the program ended by itself\n");
		set_state(MS_FAILED, MW_NONE);
	}
}

/* ---- its lines -------------------------------------------------------------- */

/* All of a line or none: the socket holds far more than is ever sent, so one
 * that takes less has a program that reads no more */
static bool say(const char *line)
{
	size_t len = strlen(line);

	if (g.conn < 0) return false;
	if (send(g.conn, line, len, MSG_DONTWAIT | NOSIGPIPE) == (ssize_t)len) return true;
	close_fd(&g.conn);
	return false;
}

/* Told to go, with this long to do it */
static void end(bool forget, unsigned grace)
{
	if (!g.ending) g.end_by = plat_now_ms() + grace;
	g.ending = true;
	g.forget |= forget;
	cont();
}

static void quit_it(bool forget)
{
	end(forget, QUIT_MS);
	say("{\"do\":\"quit\"}\n");
	/* Not connected yet: it finds nobody there */
	close_fd(&g.listener);
	close_fd(&g.conn);
}

/* The service refused the token, or the player took this handheld off the
 * network: signed out, and the page says why */
static void refused(mesh_why why)
{
	fprintf(stderr, "mesh: signed out by the service (%d)\n", (int)why);
	memset(&g.st, 0, sizeof g.st);
	g.word[0] = '\0';
	set_state(MS_NEED_TOKEN, why);
	g.signed_in = false;
	g.run = MR_SIGNED_OUT;
	mark_out(g.svc);
	quit_it(true);
}

static void heard(const char *line)
{
	mesh_status s;

	if (g.ending || !meshline_read(line, &s)) return;
	if (s.state == MS_NEED_TOKEN) {
		/* What it says before it has read the token it was just given */
		if (s.why == MW_NONE && (g.gave_token || g.token[0])) return;
		refused(s.why);
		return;
	}
	g.st = s;
	g.changed = true;
	word_now();
}

static void listen_to_it(void)
{
	ssize_t got;
	char *nl;
	int s;

	if (g.conn < 0 && g.listener >= 0 && (s = accept(g.listener, NULL, NULL)) >= 0) {
#ifdef SO_NOSIGPIPE
		int one = 1;

		setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
		fcntl(s, F_SETFD, FD_CLOEXEC);
		fcntl(s, F_SETFL, O_NONBLOCK);
		g.conn = s;
		close_fd(&g.listener);
		unlink(g.sock);
	}
	if (g.conn < 0 || (!g.in && !(g.in = malloc(LINE_MAX_)))) return;
	while (g.conn >= 0 && (got = recv(g.conn, g.in + g.in_len, LINE_MAX_ - 1 - g.in_len, MSG_DONTWAIT)) > 0) {
		g.in_len += (size_t)got;
		g.in[g.in_len] = '\0';
		while ((nl = memchr(g.in, '\n', g.in_len))) {
			size_t used = (size_t)(nl - g.in) + 1;

			*nl = '\0';
			if (!g.in_skip) heard(g.in);
			g.in_skip = false;
			g.in_len -= used;
			memmove(g.in, nl + 1, g.in_len + 1);
		}
		if (g.in_len == LINE_MAX_ - 1) {
			g.in_len = 0;
			g.in_skip = true;
		}
	}
}

static void tell_it(void)
{
	char line[128];

	if (g.conn < 0 || g.stopped) return;
	if (g.leave) {
		if (say("{\"do\":\"signout\"}\n")) g.leave = false;
		return;
	}
	if (g.ending) return;
	if (g.token[0]) {
		snprintf(line, sizeof line, "{\"do\":\"token\",\"token\":\"%s\"}\n", g.token);
		if (say(line)) {
			wipe(g.token, sizeof g.token);
			g.gave_token = true;
			g.network = g.refresh = false;
		}
		wipe(line, sizeof line);
	}
	if (g.network && say("{\"do\":\"network\"}\n")) g.network = g.refresh = false;
	if (g.refresh && say("{\"do\":\"refresh\"}\n")) g.refresh = false;
}

/* ---- the launcher's side ------------------------------------------------------ */

void meshd_init(const char *name, bool (*has)(const char *part))
{
	const char *sock = getenv("ZYPEROS_MESH_SOCKET"), *other;
	int i;

	LOCK();
	close_fd(&g.conn);
	close_fd(&g.listener);
	free(g.in);
	memset(&g, 0, sizeof g);
	g.conn = g.listener = -1;
	snprintf(g.name, sizeof g.name, "%s", name && *name ? name : "ZyperOS");
	snprintf(g.sock, sizeof g.sock, "%s", sock && *sock ? sock : "/tmp/zyper-mesh.sock");
	for (i = 0; mesh_services[i] && g.nhave < (int)(sizeof g.have / sizeof g.have[0]); i++) {
		other = getenv(mesh_services[i]->env);
		if ((has && has(mesh_services[i]->id)) || (other && *other)) g.have[g.nhave++] = mesh_services[i];
	}
	end_left_over();
	for (i = 0; mesh_services[i]; i++) clear_left(mesh_services[i]);
	for (i = 0; i < g.nhave && !g.svc; i++)
		if (kept(g.have[i])) g.svc = g.have[i];
	g.signed_in = g.svc != NULL;
	g.on = !g.signed_in || db_get_int(db_dev(), KEY_ON, 1) == 1;
	g.may_start = true;
	g.run = !g.nhave ? MR_NO_ENGINE : !g.signed_in ? MR_SIGNED_OUT : !g.on ? MR_OFF : MR_NO_NETWORK;
	UNLOCK();
}

bool meshd_tick(const mesh_facts *f, unsigned now_ms)
{
	mesh_facts now = *f;
	mesh_run was;
	bool redraw;
	char value[96];

	LOCK();
	if (!g.nhave || g.shot) { UNLOCK(); return false; }
	if (g.pid && !alive()) {
		/* its last words first: why it went */
		listen_to_it();
		gone();
	}
	now.engine = true;
	now.signed_in = g.signed_in;
	now.on = g.on;
	now.in_game = g.in_game;
	was = g.run;
	g.run = meshrule_run(&now);
	if (g.run != was) fprintf(stderr, "mesh: %s\n", meshrule_run_name(g.run));
	if (g.run == MR_RUN && (was != MR_RUN || now.lan_ip != g.lan_ip)) {
		g.may_start = true;
		if (now.lan_ip != g.lan_ip || was == MR_NO_NETWORK) g.network = g.pid > 0;
	}
	if (g.run == MR_RUN) g.lan_ip = now.lan_ip;

	if (g.leave && !g.ending) {
		/* It is the one to tell the service, so it is started for that alone */
		if (!g.pid) start();
		if (g.pid) end(true, LEAVE_MS);
		else {
			forget_files(g.svc);
			g.leave = false;
		}
	} else if (g.ending) {
		if (!g.in_game) cont();
		if (!g.stopped && (int)(now_ms - g.end_by) >= 0) kill((pid_t)g.pid, SIGKILL);
	} else if (g.run == MR_RUN) {
		if (!g.pid && g.may_start) {
			if (!f->starting || g.needed) start();
			else if (g.st.state != MS_JOINING) set_state(MS_JOINING, MW_NONE);
		}
		cont();
	} else if (g.run == MR_OFF || g.run == MR_SIGNED_OUT || g.run == MR_CLASH) {
		if (g.pid) quit_it(false);
	} else stop();
	listen_to_it();
	tell_it();

	meshrule_value(g.run, &g.st, value, sizeof value);
	redraw = g.changed || g.run != was || strcmp(value, g.drawn);
	g.changed = false;
	snprintf(g.drawn, sizeof g.drawn, "%s", value);
	UNLOCK();
	return redraw;
}

uint32_t meshd_lan_ip(void)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53) }, me = { 0 };
	socklen_t n = sizeof me;
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	bool ok;

	if (s < 0) return 0;
	inet_pton(AF_INET, "1.1.1.1", &a.sin_addr);
	/* No datagram goes: a connect only picks the route and its address */
	ok = connect(s, (struct sockaddr *)&a, sizeof a) == 0 && getsockname(s, (struct sockaddr *)&me, &n) == 0;
	close(s);
	return ok ? ntohl(me.sin_addr.s_addr) : 0;
}

int meshd_services(const mesh_service **out, int max)
{
	int i;

	for (i = 0; i < g.nhave && i < max; i++) out[i] = g.have[i];
	return i;
}

const mesh_service *meshd_service(void) { return g.signed_in ? g.svc : NULL; }
bool meshd_signed_in(void)              { return g.signed_in; }
bool meshd_on(void)                     { return g.on; }
long meshd_pid(void)                    { return g.pid; }

mesh_run meshd_run(void)
{
	mesh_run r;

	LOCK();
	r = g.run;
	UNLOCK();
	return r;
}

void meshd_status(mesh_status *out)
{
	LOCK();
	*out = g.st;
	UNLOCK();
}

bool meshd_address(char *out, size_t n)
{
	bool up;

	LOCK();
	up = g.run == MR_RUN && (g.st.state == MS_UP || g.st.state == MS_KNOWN_ONLY) && g.st.addr[0];
	snprintf(out, n, "%s", up ? g.st.addr : "");
	UNLOCK();
	return up;
}

mesh_mark meshd_mark(void)
{
	mesh_mark m;

	LOCK();
	m = meshrule_mark(g.run, &g.st);
	UNLOCK();
	return m;
}

void meshd_value(char *out, size_t n)
{
	LOCK();
	meshrule_value(g.run, &g.st, out, n);
	UNLOCK();
}

void meshd_sign_in(const mesh_service *svc, const char *token)
{
	char path[600];

	LOCK();
	if (!svc) svc = g.svc ? g.svc : g.nhave ? g.have[0] : NULL;
	if (svc && strlen(token) == MESH_TOKEN_LEN) {
		/* Another service is signed out of first (the page sees to it) */
		if (!g.pid) g.svc = svc;
		snprintf(g.token, sizeof g.token, "%s", token);
		if (!g.signed_in) memset(&g.st, 0, sizeof g.st);
		/* Off the card first: the power gone from here on, it cannot
		 * name a network it was not made for */
		word_path(svc, path, sizeof path);
		unlink(path);
		g.other = true;
		set_state(MS_JOINING, MW_NONE);
		g.signed_in = g.on = g.may_start = g.needed = true;
		db_set_int(db_dev(), KEY_ON, 1);
		/* What the row says until the next pass */
		if (g.run == MR_SIGNED_OUT || g.run == MR_OFF) g.run = MR_RUN;
	}
	UNLOCK();
}

void meshd_shot(const mesh_service *svc, mesh_run run, const mesh_status *st)
{
	LOCK();
	g.shot = true;
	g.svc = g.have[0] = svc;
	g.nhave = 1;
	g.run = run;
	g.st = *st;
	g.signed_in = run != MR_SIGNED_OUT;
	g.on = run != MR_OFF;
	UNLOCK();
}

void meshd_set_on(bool on)
{
	LOCK();
	if (g.signed_in && on != g.on) {
		g.on = on;
		g.may_start = g.needed = true;
		db_set_int(db_dev(), KEY_ON, on);
		if (!on) g.run = MR_OFF;
		g.refresh = on;   /* its first word, once it runs: a new list */
		g.changed = true;
	}
	UNLOCK();
}

void meshd_refresh(void)
{
	LOCK();
	g.needed = true;
	g.refresh = g.pid > 0;
	UNLOCK();
}

void meshd_retry(void)
{
	LOCK();
	g.refresh = g.pid > 0;
	g.may_start = g.needed = true;
	if (g.st.state == MS_FAILED) set_state(MS_JOINING, MW_NONE);
	UNLOCK();
}

void meshd_sign_out(void)
{
	LOCK();
	if (g.signed_in) {
		mark_out(g.svc);
		g.signed_in = false;
		g.leave = true;
		g.run = MR_SIGNED_OUT;
		wipe(g.token, sizeof g.token);
		memset(&g.st, 0, sizeof g.st);
		g.word[0] = '\0';
		g.changed = true;
		db_del(db_dev(), KEY_ON);
	}
	UNLOCK();
}

void meshd_game_begin(void)
{
	LOCK();
	g.in_game = true;
	if (g.signed_in && g.on) g.run = MR_GAME;
	if (g.pid) stop();
	UNLOCK();
}

void meshd_game_end(void)
{
	LOCK();
	if (g.in_game) {
		g.in_game = false;
		g.may_start = true;
		if (g.ending) cont();
		/* A join the game stopped is asked for again at once: its own
		 * next try can be minutes away */
		if (g.st.state == MS_JOINING) g.refresh = g.pid > 0;
	}
	UNLOCK();
}

void meshd_quit(void)
{
	int i;

	LOCK();
	if (alive()) {
		bool leaving = g.leave || g.forget;

		if (leaving && !g.ending) end(true, LEAVE_MS);
		cont();
		listen_to_it();
		tell_it();
		if (!leaving && !g.ending) quit_it(false);
		for (i = 0; i < 100 && alive(); i++) {
			struct timespec ts = { 0, 10 * 1000000L };

			nanosleep(&ts, NULL);
		}
		if (alive()) kill((pid_t)g.pid, SIGKILL);
		for (i = 0; i < 20 && alive(); i++) {
			struct timespec ts = { 0, 10 * 1000000L };

			nanosleep(&ts, NULL);
		}
		g.ending = true;
		gone();
	} else if (g.pid) gone();
	/* Signed out with no pass since: nobody told the service, but the card
	 * forgets */
	if (g.leave) forget_files(g.svc);
	g.leave = false;
	UNLOCK();
}

static bool up(void) { return g.run == MR_RUN && g.pid > 0 && !g.stopped && !g.ending; }

bool mesh_carries(const char *host)
{
	bool yes;

	LOCK();
	yes = meshrule_carries(&g.st, up(), host);
	UNLOCK();
	return yes;
}

bool mesh_network(char *out, size_t n)
{
	bool yes;

	LOCK();
	yes = n >= sizeof g.word && g.word[0] && up() && (g.st.state == MS_UP || g.st.state == MS_KNOWN_ONLY);
	if (n) snprintf(out, n, "%s", yes ? g.word : "");
	UNLOCK();
	return yes;
}

void meshd_note_closed(int fd, const char *peer, unsigned open_ms)
{
	meshspeed s;
	char line[256];

	if (meshd_run() != MR_RUN || !meshspeed_read(fd, &s)) return;
	s.open_ms = open_ms;
	meshspeed_line(&s, mesh_carries(peer), line, sizeof line);
	if (line[0]) fprintf(stderr, "%s\n", line);
}

int meshd_private(const mesh_status *s, const char **out, int max)
{
	int n = 0, i;

	if (s->name[0] && n < max) out[n++] = s->name;
	if (s->addr[0] && n < max) out[n++] = s->addr;
	for (i = 0; i < s->ndev; i++) {
		if (s->dev[i].name[0] && n < max) out[n++] = s->dev[i].name;
		if (s->dev[i].addr[0] && n < max) out[n++] = s->dev[i].addr;
	}
	return n;
}
