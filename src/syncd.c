/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's engine: Syncthing as the launcher's child (src/syncd.h) */
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "db.h"
#include "device/profile.h"
#include "platform.h"
#include "rajson.h"
#include "stapi.h"
#include "syncd.h"
#include "syncfile.h"
#include "syncfolders.h"
#include "synclists.h"
#include "syncpair.h"
#include "syncpeers.h"
#include "wifi.h"

#define SYNCD_SYSTEMS 96
#define POLL_MS       1000     /* the events, a second apart on the home */
#define ASK_MS        1000     /* a pairing datagram said again while unanswered */
#define NEAR_KEEP_MS  6000     /* a handheld not heard for this long is off the list */

typedef struct {
	char id[SYNCD_ID], name[SYNCD_NAME], addr[48];
	unsigned seen;
} near_hh;

static struct {
	bool engine, on, started_once;
	unsigned mask;
	char name[SYNCD_NAME];
	char *systems[SYNCD_SYSTEMS], *cores[SYNCD_SYSTEMS];
	int nsys;
	stapi api;
	char bin[512], home[600], log[600];
	long pid;
	bool stopped, ready, configured;
	char my_id[SYNCD_ID], my_short[SYNCPAIR_SHORT_MAX];
	syncstat st;
	long long ev_since;
	unsigned next_poll;
	sync_run run;
	bool in_game;
	syncd_device dev[SYNCD_DEVICES];
	int ndev;
	bool folders_dirty, devices_dirty, lists_dirty, settings_dirty, pending_dirty;
	unsigned changed;
	/* the launchers' datagrams */
	int beacon;
	near_hh near[SYNCD_NEAR];
	int nnear;
	unsigned asked_at;
	/* a pairing this one started, or another asks */
	struct {
		syncd_pair_state state;
		char id[SYNCD_ID], name[SYNCD_NAME], addr[48];
		bool initiator;
		unsigned said_at;
	} pair;
	struct {
		bool on, seen;          /* asked by datagram; seen in Syncthing's pending devices */
		char id[SYNCD_ID], name[SYNCD_NAME], addr[48];
	} in;
	/* a phone or a computer being added */
	char hub_id[SYNCD_ID];
	/* the devices the player confirmed (src/syncpeers.h), sync.trusted */
	char trusted[SYNCPEERS_TRUST_MAX];
	/* a shot's made-up state (syncd_shot): nothing runs, nothing is asked */
	bool shot;
	syncd_hub shot_hubs[2];
	char shot_ask[SYNCD_NAME];
} g = { .beacon = -1 };

static long long now_s(void)
{
	return (long long)time(NULL);
}

/* ---- paths -------------------------------------------------------------- */

static void path_of(char *out, size_t n, const char *base, const char *rel)
{
	snprintf(out, n, "%s/%s", base, rel);
}

static void lists_dir(char *out, size_t n)    { path_of(out, n, P_SHARED, "sync/lists"); }
static void settings_dir(char *out, size_t n) { path_of(out, n, P_SHARED, "sync/settings"); }
static void private_dir(char *out, size_t n)  { path_of(out, n, P_SHARED, "sync/private"); }

/* ---- the process --------------------------------------------------------- */

static bool alive(void)
{
	return g.pid > 0 && kill((pid_t)g.pid, 0) == 0;
}

/* A key for the REST API: 32 letters and digits from the kernel's random,
 * made once and kept in the handheld's database (sync.api.key, which
 * --dump does not show) */
static void api_key(void)
{
	static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
	unsigned char r[32];
	int fd, i;

	if (db_get_str(db_dev(), "sync.api.key", g.api.key, sizeof g.api.key, "") && strlen(g.api.key) >= 32)
		return;
	if ((fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC)) < 0) return;
	if (read(fd, r, sizeof r) == (ssize_t)sizeof r) {
		for (i = 0; i < 32; i++) g.api.key[i] = abc[r[i] % (sizeof abc - 1)];
		g.api.key[32] = '\0';
		db_set_str(db_dev(), "sync.api.key", g.api.key);
	}
	close(fd);
}

static void start(void)
{
	char addr[64], key[96], *argv[7];
	const char *env[5];
	char oom[64];
	FILE *f;

	if (alive()) return;
	api_key();
	if (!g.api.key[0]) return;
	syncfile_mkdirs(g.home);
	path_of(oom, sizeof oom, P_USERDATA, "logs");
	syncfile_mkdirs(oom);
	snprintf(addr, sizeof addr, "STGUIADDRESS=http://127.0.0.1:%d", g.api.port);
	snprintf(key, sizeof key, "STGUIAPIKEY=%s", g.api.key);
	/* One process (STMONITORED: Syncthing's own monitor would be a second
	 * one, restarting it; the launcher is its owner here), its log in a file
	 * of its own; the key and the address in its environment, not on its
	 * command line */
	env[0] = "STMONITORED=yes";
	env[1] = "STNODEFAULTFOLDER=1";
	env[2] = addr;
	env[3] = key;
	env[4] = NULL;
	argv[0] = "/bin/sh";
	argv[1] = "-c";
	argv[2] = "exec \"$0\" serve --home=\"$1\" --no-browser --no-upgrade --no-port-probing > \"$2\" 2>&1";
	argv[3] = g.bin;
	argv[4] = g.home;
	argv[5] = g.log;
	argv[6] = NULL;
	g.pid = plat_spawn_detached_pid(argv, env, g.home);
	g.stopped = false;
	g.ready = g.configured = false;
	g.ev_since = 0;
	g.folders_dirty = g.devices_dirty = g.lists_dirty = g.settings_dirty = true;
	if (g.pid <= 0) {
		fprintf(stderr, "sync: could not start %s\n", g.bin);
		g.pid = 0;
		return;
	}
	/* First to go when a game needs the memory: started again on the home */
	snprintf(oom, sizeof oom, "/proc/%ld/oom_score_adj", g.pid);
	if ((f = fopen(oom, "w"))) {
		fputs("1000", f);
		fclose(f);
	}
	fprintf(stderr, "sync: Syncthing started (pid %ld)\n", g.pid);
}

static void stop_process(void)
{
	if (!alive() || g.stopped) return;
	kill((pid_t)g.pid, SIGSTOP);
	g.stopped = true;
	syncstat_halt(&g.st, now_s());
}

static void cont_process(void)
{
	if (!alive() || !g.stopped) return;
	kill((pid_t)g.pid, SIGCONT);
	g.stopped = false;
}

void syncd_quit(void)
{
	int i;

	if (!alive()) { g.pid = 0; return; }
	if (g.stopped) cont_process();
	/* Syncthing closes its database and goes; a process that does not
	 * answer is told by its signal */
	if (!stapi_do(&g.api, "POST", "/rest/system/shutdown", NULL)) kill((pid_t)g.pid, SIGTERM);
	for (i = 0; i < 100 && alive(); i++) {
		struct timespec ts = { 0, 50 * 1000000L };

		nanosleep(&ts, NULL);
	}
	if (alive()) kill((pid_t)g.pid, SIGKILL);
	g.pid = 0;
	g.ready = false;
	fprintf(stderr, "sync: Syncthing stopped\n");
}

static bool rpath(char *out, size_t n, const char *head, const char *a, const char *mid, const char *b);
static void trust_save(void);

/* ---- the launchers' datagrams ------------------------------------------- */

static void beacon_open(void)
{
	struct sockaddr_in a;
	int one = 1, s;

	if (g.beacon >= 0) return;
	if ((s = socket(AF_INET, SOCK_DGRAM, 0)) < 0) return;
	fcntl(s, F_SETFD, FD_CLOEXEC);
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons(SYNCD_BEACON_PORT);
	a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) {
		close(s);
		return;
	}
	g.beacon = s;
}

static void beacon_close(void)
{
	if (g.beacon >= 0) close(g.beacon);
	g.beacon = -1;
	g.nnear = 0;
}

/* "ZSYNC1<TAB>word<TAB>this one's ID<TAB>its name", to `addr` or to all */
static void beacon_say(const char *word, const char *addr)
{
	struct sockaddr_in a;
	char msg[256];
	int n;

	if (g.beacon < 0 || !g.my_id[0]) return;
	n = snprintf(msg, sizeof msg, "ZSYNC1\t%s\t%s\t%s\n", word, g.my_id, g.name);
	if (n < 0 || (size_t)n >= sizeof msg) return;
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons(SYNCD_BEACON_PORT);
	if (!addr) a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
	else if (inet_pton(AF_INET, addr, &a.sin_addr) != 1) return;
	sendto(g.beacon, msg, (size_t)n, 0, (struct sockaddr *)&a, sizeof a);
}

static void near_put(const char *id, const char *name, const char *addr, unsigned now)
{
	int i;

	for (i = 0; i < g.nnear; i++)
		if (syncpair_same(g.near[i].id, id)) break;
	if (i == g.nnear) {
		if (g.nnear >= SYNCD_NEAR) return;
		g.nnear++;
	}
	snprintf(g.near[i].id, sizeof g.near[i].id, "%s", id);
	snprintf(g.near[i].name, sizeof g.near[i].name, "%s", name);
	snprintf(g.near[i].addr, sizeof g.near[i].addr, "%s", addr);
	g.near[i].seen = now;
}

static void beacon_read(unsigned now)
{
	char buf[512], from[48], id[SYNCD_ID], name[SYNCD_NAME];
	struct sockaddr_in a;
	socklen_t al;
	ssize_t n;

	if (g.beacon < 0) return;
	for (;;) {
		syncbeacon_kind k;
		char path[256];

		al = sizeof a;
		n = recvfrom(g.beacon, buf, sizeof buf - 1, 0, (struct sockaddr *)&a, &al);
		if (n <= 0) break;
		buf[n] = '\0';
		if (!inet_ntop(AF_INET, &a.sin_addr, from, sizeof from)) continue;
		if ((k = syncbeacon_parse(buf, id, sizeof id, name, sizeof name)) == SB_BAD) continue;
		if (syncpair_same(id, g.my_id)) continue;   /* our own broadcast */
		if (k == SB_ASK) {
			near_put(id, name, from, now);
			beacon_say("HERE", from);
		} else if (k == SB_HERE) {
			near_put(id, name, from, now);
		} else if (k == SB_PAIR) {
			/* Another handheld picked this one: asked here only once its
			 * own Syncthing asked too, under that ID (syncd_incoming) */
			if (g.pair.state == SYNCD_PAIR_NONE && (!g.in.on || !syncpair_same(g.in.id, id))) {
				memset(&g.in, 0, sizeof g.in);
				g.in.on = true;
				snprintf(g.in.id, sizeof g.in.id, "%s", id);
				snprintf(g.in.name, sizeof g.in.name, "%s", name);
				snprintf(g.in.addr, sizeof g.in.addr, "%s", from);
				g.pending_dirty = true;
			}
		} else if (k == SB_NO) {
			/* Only from the address the pairing is with */
			if (g.pair.state != SYNCD_PAIR_NONE && g.pair.state != SYNCD_PAIR_DONE &&
			    syncpair_same(g.pair.id, id) && syncbeacon_from_peer(from, g.pair.addr)) {
				g.pair.state = SYNCD_PAIR_REFUSED;
				if (syncpeers_trust_del(g.trusted, sizeof g.trusted, g.pair.id)) trust_save();
				if (rpath(path, sizeof path, "/rest/config/devices/", g.pair.id, NULL, NULL))
					stapi_do(&g.api, "DELETE", path, NULL);
				g.folders_dirty = true;
			}
			if (g.in.on && syncpair_same(g.in.id, id) && syncbeacon_from_peer(from, g.in.addr))
				memset(&g.in, 0, sizeof g.in);
		}
	}
	/* The ones not heard lately are gone */
	{
		int i, k = 0;

		for (i = 0; i < g.nnear; i++)
			if (now - g.near[i].seen < NEAR_KEEP_MS) g.near[k++] = g.near[i];
		g.nnear = k;
	}
}

/* ---- Syncthing's config ------------------------------------------------- */

static char *get(const char *path)
{
	int st;
	char *b = stapi_req(&g.api, "GET", path, NULL, &st);

	if (st != 200) { free(b); return NULL; }
	return b;
}

/* A REST path with a device's or a folder's ID, or a file's name, in it:
 * each part percent-encoded (src/stapi.h), never taken as it is */
static bool rpath(char *out, size_t n, const char *head, const char *a, const char *mid, const char *b)
{
	char ea[600], eb[1800];
	int w;

	if (!stapi_enc(a, ea, sizeof ea) || (b && !stapi_enc(b, eb, sizeof eb))) return false;
	w = snprintf(out, n, "%s%s%s%s", head, ea, mid ? mid : "", b ? eb : "");
	return w > 0 && (size_t)w < n;
}

static void trust_save(void)
{
	db_set_str(db_dev(), "sync.trusted", g.trusted);
}

/* "2026-12-12T00:37:01.123Z" as unix time; 0 for none (Syncthing's zero,
 * year 1) */
static long long iso_time(const char *s)
{
	struct tm tm;
	int y, mo, d, h, mi, se;

	if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) != 6 || y < 2000) return 0;
	memset(&tm, 0, sizeof tm);
	tm.tm_year = y - 1900;
	tm.tm_mon = mo - 1;
	tm.tm_mday = d;
	tm.tm_hour = h;
	tm.tm_min = mi;
	tm.tm_sec = se;
	return (long long)timegm(&tm);
}

static void devices_read(void)
{
	char *cfg = get("/rest/config/devices"), *con = get("/rest/system/connections");
	char *stats = get("/rest/stats/device");
	jsv it = { 0 }, e, v, conns = { 0 }, st = { 0 };
	int n = 0;

	if (stats) st = js_root(stats, strlen(stats));

	if (con) {
		jsv root = js_root(con, strlen(con));

		js_member(root, "connections", &conns);
	}
	if (cfg) {
		jsv root = js_root(cfg, strlen(cfg));

		while (js_next(root, &it, &e) && n < SYNCD_DEVICES) {
			syncd_device d;
			jsv c, cv;

			memset(&d, 0, sizeof d);
			if (!js_member(e, "deviceID", &v) || !js_str(v, d.id, sizeof d.id)) continue;
			if (syncpair_same(d.id, g.my_id)) continue;
			if (js_member(e, "name", &v)) js_str(v, d.name, sizeof d.name);
			if (js_member(e, "introducedBy", &v)) js_str(v, d.via, sizeof d.via);
			if (conns.b && js_member(conns, d.id, &c) && js_member(c, "connected", &cv))
				d.connected = js_is_true(cv);
			if (st.b && js_member(st, d.id, &c) && js_member(c, "lastSeen", &cv)) {
				char t[40];

				if (js_str(cv, t, sizeof t)) d.seen = iso_time(t);
			}
			/* A device being added that never answered yet is not one of
			 * the player's devices */
			if (!d.name[0] && !d.connected) continue;
			g.dev[n++] = d;
		}
	}
	g.ndev = n;
	/* Who introduced each: its name, not its ID */
	{
		int i, k;

		for (i = 0; i < n; i++) {
			char via[SYNCD_NAME] = "";

			if (!g.dev[i].via[0]) continue;
			for (k = 0; k < n; k++)
				if (syncpair_same(g.dev[k].id, g.dev[i].via)) snprintf(via, sizeof via, "%s", g.dev[k].name);
			snprintf(g.dev[i].via, sizeof g.dev[i].via, "%s", via[0] ? via : "Syncthing");
		}
	}
	free(cfg);
	free(con);
	free(stats);
}

/* The devices the folders are shared with: the trusted ones
 * (src/syncpeers.h) that Syncthing knows */
static int peers_all(char ids[][SYNCD_ID], int max)
{
	char *cfg = get("/rest/config/devices");
	jsv it = { 0 }, e, v;
	int n = 0;

	if (!cfg) return 0;
	{
		jsv root = js_root(cfg, strlen(cfg));

		while (js_next(root, &it, &e) && n < max) {
			char by[SYNCD_ID] = "";

			if (!js_member(e, "deviceID", &v) || !js_str(v, ids[n], SYNCD_ID)) continue;
			if (syncpair_same(ids[n], g.my_id)) continue;
			if (js_member(e, "introducedBy", &v)) js_str(v, by, sizeof by);
			/* Only the ones the player confirmed here, and the handhelds a
			 * confirmed computer introduced: a handheld still being paired
			 * or a computer not yet accepted gets no folder */
			if (!syncpeers_trusted(g.trusted, ids[n], by)) continue;
			n++;
		}
	}
	free(cfg);
	return n;
}

/* The Roms folders with a folder of their own in Saves/, and the cores' */
static int save_dirs(const char *dirs[], int max, const char *cores[], int *ncores)
{
	char base[600], p[1200];
	struct stat st;
	int n = 0, i;

	snprintf(base, sizeof base, "%s/Saves", P_CARD);
	for (i = 0; i < g.nsys && n < max; i++) {
		snprintf(p, sizeof p, "%s/%s", base, g.systems[i]);
		if (!stat(p, &st) && S_ISDIR(st.st_mode)) dirs[n++] = g.systems[i];
	}
	*ncores = 0;
	for (i = 0; SYNCFOLDERS_CORE_DIRS[i]; i++) {
		snprintf(p, sizeof p, "%s/%s", base, SYNCFOLDERS_CORE_DIRS[i]);
		if (!stat(p, &st) && S_ISDIR(st.st_mode)) cores[(*ncores)++] = SYNCFOLDERS_CORE_DIRS[i];
	}
	return n;
}

/* "ZyperOS Cores.txt" in the states' folder: each system's cores, since a
 * state loads only in the core that made it (its DIATOMST header names it),
 * for whoever opens the folder on another device */
static void cores_note(void)
{
	char p[700], line[256];
	char *t = NULL;
	size_t n = 0, cap = 0;
	int i;

	if (!(g.mask & (1u << SG_STATES))) return;
	for (i = 0; i <= g.nsys; i++) {
		int w = i < g.nsys ? snprintf(line, sizeof line, "%s: %s\n", g.systems[i], g.cores[i] ? g.cores[i] : "")
		                   : snprintf(line, sizeof line, "A save state loads only in the core that made it.\n");
		char *nt;

		if (w < 0) continue;
		if (n + (size_t)w + 1 > cap) {
			cap = (n + (size_t)w + 1) * 2;
			if (!(nt = realloc(t, cap))) { free(t); return; }
			t = nt;
		}
		memcpy(t + n, line, (size_t)w + 1);
		n += (size_t)w;
	}
	snprintf(p, sizeof p, "%s/.zyperos/ZyperOS Cores.txt", P_SHARED);
	if (t) syncfile_write_if_changed(p, t, n);
	free(t);
}

static void folders_apply(void)
{
	static sync_folder plan[SYNCFOLDERS_MAX];
	static char peers[SYNCD_DEVICES][SYNCD_ID];
	const char *dirs[SYNCD_SYSTEMS], *cores[8], *pp[SYNCD_DEVICES];
	syncfolders_card c = { P_CARD, P_SHARED };
	int nd, nc, np, n, i;
	char *have = get("/rest/config/folders");
	jsv root = { 0 }, it = { 0 }, e, v;

	if (!have) return;
	root = js_root(have, strlen(have));
	nd = save_dirs(dirs, SYNCD_SYSTEMS, cores, &nc);
	np = peers_all(peers, SYNCD_DEVICES);
	for (i = 0; i < np; i++) pp[i] = peers[i];
	n = syncfolders_plan(&c, g.mask, dirs, nd, cores, nc, plan);
	for (i = 0; i < n; i++) {
		static char json[8192];
		char path[1024];
		bool same = false;
		jsv it2 = { 0 }, f, fv;

		/* As it is already, devices and all: nothing to send */
		while (js_next(root, &it2, &f)) {
			char id[SYNCFOLDERS_ID], fp[SYNCFOLDERS_PATH];
			jsv dl, dit = { 0 }, de;
			int nd2 = 0;

			if (!js_member(f, "id", &fv) || !js_str(fv, id, sizeof id) || strcmp(id, plan[i].id)) continue;
			if (!js_member(f, "path", &fv) || !js_str(fv, fp, sizeof fp)) break;
			if (js_member(f, "devices", &dl)) while (js_next(dl, &dit, &de)) nd2++;
			same = !strcmp(fp, plan[i].path) && nd2 == np + 1;
			break;
		}
		if (same) continue;
		syncfile_mkdirs(plan[i].path);
		if (!syncfolders_json(&plan[i], g.my_id, pp, np, json, sizeof json)) continue;
		if (!rpath(path, sizeof path, "/rest/config/folders/", plan[i].id, NULL, NULL)) continue;
		if (stapi_do(&g.api, "PUT", path, json) && syncfolders_ignores_json(&plan[i], json, sizeof json) &&
		    rpath(path, sizeof path, "/rest/db/ignores?folder=", plan[i].id, NULL, NULL))
			stapi_do(&g.api, "POST", path, json);
	}
	/* Sync's folders a group off no longer names: out of the config (their
	 * files stay where they are) */
	while (js_next(root, &it, &e)) {
		char id[SYNCFOLDERS_ID], path[256];
		bool planned = false;

		if (!js_member(e, "id", &v) || !js_str(v, id, sizeof id) || syncfolders_group_of(id) == SG_COUNT) continue;
		for (i = 0; i < n && !planned; i++) planned = !strcmp(plan[i].id, id);
		if (planned) continue;
		if (rpath(path, sizeof path, "/rest/config/folders/", id, NULL, NULL)) stapi_do(&g.api, "DELETE", path, NULL);
		syncstat_drop_folder(&g.st, id);
	}
	free(have);
	cores_note();
}

/* A folder another device offers that is one of Sync's, with its group on
 * here: taken, at the path Sync keeps it in */
static void pending_folders(void)
{
	char *b = get("/rest/cluster/pending/folders");
	jsv root, it = { 0 }, k, v;
	bool any = false;
	int i;

	if (!b) return;
	root = js_root(b, strlen(b));
	while (js_next_member(root, &it, &k, &v)) {
		char id[SYNCFOLDERS_ID], slug[64], p[1024];
		sync_group grp;

		if (!js_str(k, id, sizeof id) || (grp = syncfolders_group_of(id)) == SG_COUNT) continue;
		if (grp == SG_LOOK) grp = SG_LOOK;   /* the settings' folder: any settings group */
		if (!(g.mask & (1u << grp)) && grp != SG_LOOK) continue;
		if (grp != SG_SAVES) { any = true; continue; }
		/* A system's saves this card has no folder for yet */
		for (i = 0; i < g.nsys; i++) {
			if (!syncfolders_slug(g.systems[i], slug, sizeof slug)) continue;
			snprintf(p, sizeof p, "zyperos-saves-%s", slug);
			if (strcmp(p, id)) continue;
			snprintf(p, sizeof p, "%s/Saves/%s", P_CARD, g.systems[i]);
			syncfile_mkdirs(p);
			any = true;
		}
	}
	free(b);
	if (any) g.folders_dirty = true;
}

static void configure(void)
{
	char *b = get("/rest/system/status"), path[256], body[256], esc[128];

	if (!b) return;
	{
		jsv root = js_root(b, strlen(b)), v;

		if (js_member(root, "myID", &v)) js_str(v, g.my_id, sizeof g.my_id);
	}
	free(b);
	if (!g.my_id[0]) return;
	syncpair_short(g.my_id, g.my_short, sizeof g.my_short);
	/* Its name the handheld's; no usage or crash reports; no browser.
	 * Global discovery, relays and NAT traversal stay as Syncthing ships
	 * them, so paired devices meet from any network with no port opened
	 * by hand: a direct connection where one reaches, QUIC through both
	 * NATs where STUN finds the way, a relay (which cannot read what it
	 * carries) where nothing else does. natEnabled stays on although a
	 * handheld on a hotel's or a school's Wi-Fi gains little from asking
	 * its router for a port (UPnP, NAT-PMP, which such routers refuse):
	 * Syncthing turns STUN off with it (OptionsConfiguration.
	 * IsStunDisabled), and with STUN off a handheld behind a NAT meets the
	 * others through a relay alone, and relays differ: measured, an
	 * 18.6 MB state took 3.7 s over one public relay and 101 s over
	 * another (a save about a second over both), and one relay's session
	 * port did not answer at all; with STUN on, a handheld behind a NAT
	 * moved from its relay to a direct QUIC connection by itself. */
	syncfolders_json_str(g.name, esc, sizeof esc);
	snprintf(body, sizeof body, "{\"name\":\"%s\"}", esc);
	if (rpath(path, sizeof path, "/rest/config/devices/", g.my_id, NULL, NULL)) stapi_do(&g.api, "PATCH", path, body);
	stapi_do(&g.api, "PATCH", "/rest/config/options",
	         "{\"urAccepted\":-1,\"crashReportingEnabled\":false,\"startBrowser\":false}");
	g.configured = true;
}

/* ---- the merges --------------------------------------------------------- */

static void lists_merge(void)
{
	char dir[600];
	synclists_result r;

	if (!(g.mask & (1u << SG_LISTS)) || !g.my_short[0]) return;
	lists_dir(dir, sizeof dir);
	syncfile_mkdirs(dir);
	if (synclists_merge(db_lib(), dir, g.my_short, g.name, now_s(), &r) && (r.favs_on || r.favs_off || r.sessions))
		g.changed |= 1u << SG_LISTS;
}

static void settings_merge(void)
{
	char dir[600], conf[700];
	syncgroups_result r;
	unsigned m = g.mask & ~((1u << SG_SAVES) | (1u << SG_STATES) | (1u << SG_LISTS) | (1u << SG_PRIVATE));
	int k;

	if (!g.my_short[0]) return;
	if (m) {
		settings_dir(dir, sizeof dir);
		syncfile_mkdirs(dir);
		if (syncgroups_merge(db_dev(), db_lib(), m, dir, g.my_short, g.name, now_s(), NULL, 0, NULL, NULL, &r))
			for (k = 0; k < SG_COUNT; k++)
				if (r.changed[k]) g.changed |= 1u << k;
	}
	if (g.mask & (1u << SG_PRIVATE)) {
		sync_net nets[SYNCGROUPS_NETS], add[SYNCGROUPS_NETS];
		int nnets = 0, nadd = 0, i;
		char *text;

		path_of(conf, sizeof conf, P_USERDATA, "wifi/wpa_supplicant.conf");
		if ((text = syncfile_read(conf, 1u << 20, NULL))) {
			nnets = syncgroups_wpa_parse(text, nets, SYNCGROUPS_NETS);
			free(text);
		}
		private_dir(dir, sizeof dir);
		syncfile_mkdirs(dir);
		if (syncgroups_merge(db_dev(), db_lib(), 1u << SG_PRIVATE, dir, g.my_short, g.name, now_s(), nets, nnets,
		                     add, &nadd, &r)) {
			if (r.changed[SG_PRIVATE]) g.changed |= 1u << SG_PRIVATE;
			for (i = 0; i < nadd; i++)
				if (wifi_remember(add[i].ssid, add[i].key_mgmt, add[i].psk)) g.changed |= 1u << SG_PRIVATE;
		}
	}
}

unsigned syncd_changed_take(void)
{
	unsigned c = g.changed;

	g.changed = 0;
	return c;
}

/* ---- the events ---------------------------------------------------------- */

static bool events_read(void)
{
	char path[256], *b;
	jsv root, it = { 0 }, e, v, d;
	bool any = false;

	snprintf(path, sizeof path, "/rest/events?since=%lld&timeout=0&events=DeviceConnected,DeviceDisconnected,"
	         "FolderCompletion,FolderSummary,StateChanged,ItemFinished,PendingDevicesChanged,"
	         "PendingFoldersChanged,ConfigSaved", g.ev_since);
	if (!(b = get(path))) return false;
	root = js_root(b, strlen(b));
	while (js_next(root, &it, &e)) {
		char type[40], folder[SYNCFOLDERS_ID] = "", dev[SYNCD_ID] = "";
		long long id;

		if (!js_member(e, "id", &v)) continue;
		id = js_int(v);
		if (id > g.ev_since) g.ev_since = id;
		if (!js_member(e, "type", &v) || !js_str(v, type, sizeof type) || !js_member(e, "data", &d)) continue;
		any = true;
		if (js_member(d, "folder", &v)) js_str(v, folder, sizeof folder);
		if (!strcmp(type, "DeviceConnected") || !strcmp(type, "DeviceDisconnected")) {
			if (js_member(d, "id", &v) && js_str(v, dev, sizeof dev))
				syncstat_peer_set(&g.st, dev, type[6] == 'C', now_s());
			g.devices_dirty = true;
		} else if (!strcmp(type, "FolderCompletion")) {
			jsv nb, gb;

			if (js_member(d, "device", &v) && js_str(v, dev, sizeof dev) && js_member(d, "needBytes", &nb) &&
			    js_member(d, "globalBytes", &gb))
				syncstat_remote(&g.st, folder, dev, js_int(nb), js_int(gb), now_s());
		} else if (!strcmp(type, "FolderSummary")) {
			jsv s, nb, gb;

			if (js_member(d, "summary", &s) && js_member(s, "needBytes", &nb) && js_member(s, "globalBytes", &gb))
				syncstat_local(&g.st, folder, js_int(nb), js_int(gb), now_s());
		} else if (!strcmp(type, "StateChanged")) {
			char to[32] = "";

			if (js_member(d, "to", &v)) js_str(v, to, sizeof to);
			syncstat_state(&g.st, folder, !strcmp(to, "syncing") || !strcmp(to, "sync-preparing"), now_s());
		} else if (!strcmp(type, "ItemFinished")) {
			/* Another device's file arrived: read into this one's */
			if (!strcmp(folder, "zyperos-lists")) g.lists_dirty = true;
			if (!strcmp(folder, "zyperos-settings") || !strcmp(folder, "zyperos-private")) g.settings_dirty = true;
		} else if (!strcmp(type, "PendingDevicesChanged") || !strcmp(type, "PendingFoldersChanged")) {
			g.pending_dirty = true;
		} else if (!strcmp(type, "ConfigSaved")) {
			g.devices_dirty = true;
		}
	}
	free(b);
	if (g.st.last_done > 0) {
		char was[32], now[32];

		db_get_str(db_dev(), "sync.last", was, sizeof was, "0");
		snprintf(now, sizeof now, "%lld", g.st.last_done);
		if (strcmp(was, now)) db_set_str(db_dev(), "sync.last", now);
	}
	return any;
}

/* Another handheld asked to pair, and this one's Syncthing saw its device
 * ask too: its ID proved by TLS, its name its own */
static void pending_devices(void)
{
	char *b;
	jsv root, v;

	if (!g.in.on) return;
	if (!(b = get("/rest/cluster/pending/devices"))) return;
	root = js_root(b, strlen(b));
	{
		jsv it = { 0 }, k;

		while (js_next_member(root, &it, &k, &v)) {
			char id[SYNCD_ID];
			jsv n;

			if (!js_str(k, id, sizeof id) || !syncpair_same(id, g.in.id)) continue;
			g.in.seen = true;
			snprintf(g.in.id, sizeof g.in.id, "%s", id);
			if (js_member(v, "name", &n)) js_str(n, g.in.name, sizeof g.in.name);
		}
	}
	free(b);
}

/* `id` connected now, and sharing at least one of Sync's folders back:
 * Syncthing's own word, over TLS, that the other side's player said yes */
static bool peer_shares(const char *id)
{
	char *cfg, path[600];
	jsv root, it = { 0 }, e, v;
	bool yes = false;
	int d;

	devices_read();
	for (d = 0; d < g.ndev; d++)
		if (syncpair_same(g.dev[d].id, id)) break;
	if (d == g.ndev || !g.dev[d].connected || !(cfg = get("/rest/config/folders"))) return false;
	root = js_root(cfg, strlen(cfg));
	while (!yes && js_next(root, &it, &e)) {
		char fid[SYNCFOLDERS_ID], st[32] = "", *b;
		jsv r;

		if (!js_member(e, "id", &v) || !js_str(v, fid, sizeof fid) || syncfolders_group_of(fid) == SG_COUNT) continue;
		if (!rpath(path, sizeof path, "/rest/db/completion?folder=", fid, "&device=", id) || !(b = get(path)))
			continue;
		r = js_root(b, strlen(b));
		if (js_member(r, "remoteState", &v)) js_str(v, st, sizeof st);
		yes = !strcmp(st, "valid");
		free(b);
	}
	free(cfg);
	return yes;
}

/* ---- the pass ------------------------------------------------------------ */

void syncd_init(const char *name, bool engine, const char *const *systems, const char *const *cores, int nsys)
{
	const char *bin = getenv("ZYPEROS_SYNCTHING"), *port = getenv("ZYPEROS_SYNC_PORT");
	char last[32];
	int i;

	snprintf(g.name, sizeof g.name, "%s", name && *name ? name : "ZyperOS");
	snprintf(g.bin, sizeof g.bin, "%s", bin && *bin ? bin : "/usr/bin/syncthing");
	g.engine = engine || (bin && *bin);
	g.api.port = port && *port ? atoi(port) : SYNCD_PORT;
	path_of(g.home, sizeof g.home, P_USERDATA, "sync");
	path_of(g.log, sizeof g.log, P_USERDATA, "logs/syncthing.log");
	for (i = 0; i < g.nsys; i++) { free(g.systems[i]); free(g.cores[i]); }
	g.nsys = 0;
	for (i = 0; i < nsys && g.nsys < SYNCD_SYSTEMS; i++)
		if (systems[i] && *systems[i]) {
			g.cores[g.nsys] = strdup(cores && cores[i] ? cores[i] : "");
			g.systems[g.nsys++] = strdup(systems[i]);
		}
	g.on = db_get_int(db_dev(), "sync.on", 0) == 1;
	db_get_str(db_dev(), "sync.trusted", g.trusted, sizeof g.trusted, "");
	g.mask = syncgroups_mask(db_dev());
	db_get_str(db_dev(), "sync.last", last, sizeof last, "0");
	syncstat_init(&g.st, strtoll(last, NULL, 10));
	g.run = g.engine ? (g.on ? SR_NO_NETWORK : SR_OFF) : SR_NO_ENGINE;
}

bool syncd_tick(const syncd_facts *f, unsigned now_ms)
{
	if (g.shot) return false;
	sync_facts sf = { g.on, g.engine, f->radio, f->network, g.in_game, f->battery, f->charging, f->hot };
	sync_run was = g.run;
	char before[96], after[96];
	int pct0, pct1;
	sync_mark m0 = syncstat_mark(&g.st, g.run, &pct0);

	syncd_value(before, sizeof before);
	g.run = syncrule_run(&sf);
	if (g.run == SR_RUN) {
		/* Started as it comes to run (Sync turned on, a game's end, the
		 * network, the battery or the heat as they allow it), never again
		 * and again: a Syncthing that ended by itself while it ran (its log
		 * says why) is started at the next of those, not at every pass */
		if (!alive()) {
			if (was != SR_RUN || !g.started_once) start();
			else if (g.pid) {
				fprintf(stderr, "sync: Syncthing ended by itself; see %s\n", g.log);
				g.pid = 0;
				g.ready = false;
			}
		} else cont_process();
		g.started_once = true;
		beacon_open();
	} else {
		if (g.run == SR_OFF || g.run == SR_NO_ENGINE) {
			if (alive()) syncd_quit();
		} else stop_process();
		if (g.run != SR_GAME) beacon_close();
	}
	if (g.run == SR_RUN && alive() && (int)(now_ms - g.next_poll) >= 0) {
		g.next_poll = now_ms + POLL_MS;
		if (!g.configured) configure();
		if (g.configured) {
			g.ready = true;
			events_read();
			if (g.pending_dirty) { g.pending_dirty = false; pending_folders(); pending_devices(); }
			if (g.folders_dirty) { g.folders_dirty = false; folders_apply(); }
			if (g.devices_dirty) { g.devices_dirty = false; devices_read(); }
			if (g.lists_dirty) { g.lists_dirty = false; lists_merge(); }
			if (g.settings_dirty) { g.settings_dirty = false; settings_merge(); }
		}
	}
	if (g.run == SR_RUN && g.ready) {
		beacon_read(now_ms);
		/* The ask said again while the other one has not answered: a
		 * datagram can be lost on the Wi-Fi, as the Link Cable's hello */
		if (g.pair.state == SYNCD_PAIR_ASKED && g.pair.initiator && now_ms - g.pair.said_at >= ASK_MS) {
			g.pair.said_at = now_ms;
			beacon_say("PAIR", g.pair.addr);
		}
		/* Done when Syncthing says so: the other one connected under its
		 * own ID and sharing the folders back, which it does only once its
		 * player confirmed the code there */
		if (g.pair.state == SYNCD_PAIR_WAITING && now_ms - g.pair.said_at >= ASK_MS) {
			g.pair.said_at = now_ms;
			if (peer_shares(g.pair.id)) {
				g.pair.state = SYNCD_PAIR_DONE;
				g.folders_dirty = g.devices_dirty = true;
				g.next_poll = now_ms;
			}
		}
	}
	syncd_value(after, sizeof after);
	{
		sync_mark m1 = syncstat_mark(&g.st, g.run, &pct1);

		return strcmp(before, after) || m0 != m1 || pct0 != pct1;
	}
}

bool syncd_on(void) { return g.on; }
bool syncd_engine(void) { return g.engine; }
sync_run syncd_run(void) { return g.run; }
unsigned syncd_groups(void) { return g.mask; }
const char *syncd_self_name(void) { return g.name; }
const char *syncd_self_id(void) { return g.my_id; }

/* The card's saves for the games of each system copied into the system's
 * folder of Saves/ where there is none there yet, as Sync starts syncing
 * saves: Syncthing shares them from the first sync. The ones in Saves/ stay
 * as they were; nothing of the player's is moved. A game's save is copied
 * again at its start only if this missed it (syncd_save_dir). */
static void copy_flat_saves(void)
{
	static const char *const EXT[] = { ".srm", ".rtc" };
	char roms[700], dir[1400], from[1400], to[1400];
	int i, k;

	if (!(g.mask & (1u << SG_SAVES))) return;
	for (i = 0; i < g.nsys; i++) {
		DIR *d;
		struct dirent *e;
		int made = 0;

		snprintf(roms, sizeof roms, "%s/Roms/%s", P_CARD, g.systems[i]);
		if (!(d = opendir(roms))) continue;
		snprintf(dir, sizeof dir, "%s/Saves/%s", P_CARD, g.systems[i]);
		while ((e = readdir(d))) {
			char stem[512];
			const char *dot = strrchr(e->d_name, '.');
			struct stat st;

			if (e->d_name[0] == '.') continue;
			snprintf(stem, sizeof stem, "%.*s", (int)(dot && dot != e->d_name ? dot - e->d_name
			                                                                 : (long)strlen(e->d_name)), e->d_name);
			for (k = 0; k < 2; k++) {
				if (snprintf(from, sizeof from, "%s/Saves/%s%s", P_CARD, stem, EXT[k]) >= (int)sizeof from ||
				    snprintf(to, sizeof to, "%s/%s%s", dir, stem, EXT[k]) >= (int)sizeof to)
					continue;
				if (stat(from, &st) || !S_ISREG(st.st_mode) || !stat(to, &st)) continue;
				if (!made++) syncfile_mkdirs(dir);
				if (!syncfile_copy(from, to)) fprintf(stderr, "sync: could not copy %s into %s\n", from, dir);
			}
		}
		closedir(d);
		if (made) fprintf(stderr, "sync: %s's saves copied into its folder\n", g.systems[i]);
	}
	g.folders_dirty = true;
}

void syncd_set_on(bool on)
{
	g.on = on;
	db_set_int(db_dev(), "sync.on", on ? 1 : 0);
	if (!on && alive()) syncd_quit();
	g.started_once = false;
	if (on) {
		g.folders_dirty = g.devices_dirty = g.lists_dirty = g.settings_dirty = true;
		copy_flat_saves();
	}
	g.next_poll = 0;
}

void syncd_set_group(sync_group grp, bool on)
{
	syncgroups_set(db_dev(), grp, on);
	g.mask = syncgroups_mask(db_dev());
	g.folders_dirty = true;
	if (grp == SG_SAVES && on && g.on) copy_flat_saves();
	if (grp == SG_LISTS) g.lists_dirty = true;
	else if (grp != SG_SAVES && grp != SG_STATES) g.settings_dirty = true;
	g.next_poll = 0;
}

void syncd_value(char *out, size_t n)
{
	syncstat_value(&g.st, g.run, now_s(), out, n);
}

sync_mark syncd_mark(int *pct)
{
	return syncstat_mark(&g.st, g.run, pct);
}

/* ---- devices ------------------------------------------------------------- */

int syncd_devices(syncd_device *out, int max)
{
	int i;

	if (g.run == SR_RUN && g.ready && !g.shot) devices_read();
	for (i = 0; i < g.ndev && i < max; i++) out[i] = g.dev[i];
	return i;
}

bool syncd_device_remove(const char *id)
{
	char path[256];
	bool ok;

	if (syncpeers_trust_del(g.trusted, sizeof g.trusted, id)) trust_save();
	ok = rpath(path, sizeof path, "/rest/config/devices/", id, NULL, NULL) && stapi_do(&g.api, "DELETE", path, NULL);
	g.folders_dirty = true;
	g.devices_dirty = true;
	g.next_poll = 0;
	return ok;
}

/* ---- pairing ------------------------------------------------------------- */

int syncd_near(syncd_device *out, int max)
{
	unsigned now = plat_now_ms();
	int i, n = 0, k;

	if (g.shot) {
		for (i = 0; i < g.nnear && i < max; i++) {
			snprintf(out[i].id, sizeof out[i].id, "%s", g.near[i].id);
			snprintf(out[i].name, sizeof out[i].name, "%s", g.near[i].name);
			out[i].via[0] = '\0';
			out[i].connected = false;
		}
		return i;
	}
	if (g.beacon >= 0 && now - g.asked_at >= ASK_MS) {
		g.asked_at = now;
		beacon_say("ASK", NULL);
	}
	beacon_read(now);
	for (i = 0; i < g.nnear && n < max; i++) {
		bool paired = false;

		for (k = 0; k < g.ndev && !paired; k++) paired = syncpair_same(g.dev[k].id, g.near[i].id);
		if (paired) continue;
		snprintf(out[n].id, sizeof out[n].id, "%s", g.near[i].id);
		snprintf(out[n].name, sizeof out[n].name, "%s", g.near[i].name);
		out[n].connected = false;
		n++;
	}
	return n;
}

/* Add `id` as a device of Syncthing's, at `addr` too where known */
static bool device_add(const char *id, const char *name, const char *addr, bool introducer)
{
	char path[256], body[640], esc[128], where[96] = "";

	char idj[SYNCD_ID * 2];

	if (!syncpair_id_norm(id, (char[SYNCPAIR_ID_LEN + 1]){ 0 }, SYNCPAIR_ID_LEN + 1) ||
	    !syncfolders_json_str(id, idj, sizeof idj) || !rpath(path, sizeof path, "/rest/config/devices/", id, NULL, NULL))
		return false;
	syncfolders_json_str(name ? name : "", esc, sizeof esc);
	if (addr && *addr) snprintf(where, sizeof where, ",\"tcp://%s:22000\"", addr);
	/* A computer or a server is the handhelds' introducer (Syncthing's):
	 * every other handheld it syncs ZyperOS's folders with is added here
	 * too, and taken out here when it is taken out there */
	snprintf(body, sizeof body, "{\"deviceID\":\"%s\",\"name\":\"%s\",\"addresses\":[\"dynamic\"%s],"
	         "\"introducer\":%s}", idj, esc, where, introducer ? "true" : "false");
	return stapi_do(&g.api, "PUT", path, body);
}

bool syncd_pair_pick(const char *id)
{
	int i;

	for (i = 0; i < g.nnear; i++)
		if (syncpair_same(g.near[i].id, id)) break;
	if (i == g.nnear || !g.ready) return false;
	memset(&g.pair, 0, sizeof g.pair);
	snprintf(g.pair.id, sizeof g.pair.id, "%s", g.near[i].id);
	snprintf(g.pair.name, sizeof g.pair.name, "%s", g.near[i].name);
	snprintf(g.pair.addr, sizeof g.pair.addr, "%s", g.near[i].addr);
	g.pair.initiator = true;
	/* Its Syncthing sees this one's ask (its pending devices), with no
	 * folder shared until both say yes */
	if (!device_add(g.pair.id, "", g.pair.addr, false)) return false;
	g.pair.state = SYNCD_PAIR_ASKED;
	beacon_say("PAIR", g.pair.addr);
	g.pair.said_at = plat_now_ms();
	return true;
}

void syncd_pair_yes(void)
{
	/* The asked one says yes to the one asking */
	if (g.pair.state == SYNCD_PAIR_NONE && g.in.on && g.in.seen) {
		memset(&g.pair, 0, sizeof g.pair);
		snprintf(g.pair.id, sizeof g.pair.id, "%s", g.in.id);
		snprintf(g.pair.name, sizeof g.pair.name, "%s", g.in.name);
		snprintf(g.pair.addr, sizeof g.pair.addr, "%s", g.in.addr);
		memset(&g.in, 0, sizeof g.in);
	}
	if (g.pair.state != SYNCD_PAIR_NONE && g.pair.state != SYNCD_PAIR_ASKED) return;
	device_add(g.pair.id, g.pair.name, g.pair.addr, false);
	g.pair.state = SYNCD_PAIR_WAITING;
	g.pair.said_at = plat_now_ms();
	/* The player confirmed the code here: the folders are shared with it
	 * from now (they move once the other one shares them back) */
	if (syncpeers_trust_add(g.trusted, sizeof g.trusted, g.pair.id)) trust_save();
	g.folders_dirty = g.devices_dirty = true;
	g.next_poll = 0;
}

void syncd_pair_no(void)
{
	char path[256];

	if (g.in.on) {
		beacon_say("NO", g.in.addr);
		if (rpath(path, sizeof path, "/rest/cluster/pending/devices?device=", g.in.id, NULL, NULL))
			stapi_do(&g.api, "DELETE", path, NULL);
		memset(&g.in, 0, sizeof g.in);
	}
	if (g.pair.state == SYNCD_PAIR_ASKED || g.pair.state == SYNCD_PAIR_WAITING) {
		beacon_say("NO", g.pair.addr);
		if (syncpeers_trust_del(g.trusted, sizeof g.trusted, g.pair.id)) trust_save();
		if (rpath(path, sizeof path, "/rest/config/devices/", g.pair.id, NULL, NULL))
			stapi_do(&g.api, "DELETE", path, NULL);
		g.folders_dirty = g.devices_dirty = true;
	}
	memset(&g.pair, 0, sizeof g.pair);
}

syncd_pair_state syncd_pair_now(char *name, size_t nn, char *code, size_t cn)
{
	if (name && nn) snprintf(name, nn, "%s", g.pair.name);
	if (code && cn && !syncpair_code(g.my_id, g.pair.id, code, cn)) code[0] = '\0';
	return g.pair.state;
}

bool syncd_incoming(char *name, size_t nn, char *code, size_t cn)
{
	if (g.shot && g.in.on && g.pair.state == SYNCD_PAIR_NONE) {
		if (name && nn) snprintf(name, nn, "%s", g.in.name);
		if (code && cn && !syncpair_code(g.my_id, g.in.id, code, cn)) return false;
		return true;
	}
	if (!g.in.on || !g.in.seen || g.pair.state != SYNCD_PAIR_NONE) return false;
	if (name && nn) snprintf(name, nn, "%s", g.in.name);
	if (code && cn && !syncpair_code(g.my_id, g.in.id, code, cn)) return false;
	return true;
}

/* ---- a phone or a computer ----------------------------------------------- */

int syncd_hubs(syncd_hub *out, int max)
{
	char *b;
	jsv root, it = { 0 }, k, v;
	int n = 0, i;
	unsigned now = plat_now_ms();

	if (g.shot) {
		for (i = 0; i < 2 && i < max && g.shot_hubs[i].id[0]; i++) out[i] = g.shot_hubs[i];
		return i;
	}
	/* The handhelds answer this, so they are told apart */
	if (g.beacon >= 0 && now - g.asked_at >= ASK_MS) {
		g.asked_at = now;
		beacon_say("ASK", NULL);
	}
	beacon_read(now);
	if (!g.ready || !(b = get("/rest/system/discovery"))) return 0;
	root = js_root(b, strlen(b));
	while (js_next_member(root, &it, &k, &v) && n < max) {
		char id[SYNCD_ID], a[128] = "";
		jsv addrs, ait = { 0 }, ae;
		bool skip = syncpair_same(id, g.my_id);

		if (!js_str(k, id, sizeof id)) continue;
		for (i = 0; i < g.nnear && !skip; i++) skip = syncpair_same(g.near[i].id, id);
		for (i = 0; i < g.ndev && !skip; i++) skip = syncpair_same(g.dev[i].id, id);
		if (skip) continue;
		/* Its first IPv4 address, "tcp://192.168.1.23:22000" */
		if (js_member(v, "addresses", &addrs))
			while (js_next(addrs, &ait, &ae)) {
				char s[128], *h, *colon;

				if (!js_str(ae, s, sizeof s) || strncmp(s, "tcp://", 6) || s[6] == '[') continue;
				h = s + 6;
				if ((colon = strrchr(h, ':'))) *colon = '\0';
				snprintf(a, sizeof a, "%s", h);
				break;
			}
		snprintf(out[n].id, sizeof out[n].id, "%s", id);
		/* An IPv4 address is 15 characters: anything longer is no row */
		if (snprintf(out[n].addr, sizeof out[n].addr, "%s", a) >= (int)sizeof out[n].addr) continue;
		n++;
	}
	free(b);
	return n;
}

bool syncd_hub_add(const char *id)
{
	snprintf(g.hub_id, sizeof g.hub_id, "%s", id);
	/* Added with no name: Syncthing takes the one its hello carries as it
	 * connects, once that side has added this handheld */
	if (!device_add(id, "", NULL, true)) return false;
	g.folders_dirty = g.devices_dirty = true;
	g.next_poll = 0;
	return true;
}

bool syncd_hub_connected(char *name, size_t n)
{
	int i;

	if (!g.hub_id[0]) return false;
	if (g.ready && !g.shot) devices_read();
	for (i = 0; i < g.ndev; i++)
		if (syncpair_same(g.dev[i].id, g.hub_id) && g.dev[i].connected) {
			snprintf(name, n, "%s", g.dev[i].name[0] ? g.dev[i].name : "Syncthing");
			return true;
		}
	return false;
}

bool syncd_hub_accept(void)
{
	if (!g.hub_id[0]) return false;
	/* Accepted here by name, once it reached this one: the folders, and
	 * the handhelds it syncs them with (it is the introducer) */
	if (syncpeers_trust_add(g.trusted, sizeof g.trusted, g.hub_id)) trust_save();
	g.folders_dirty = g.devices_dirty = true;
	g.next_poll = 0;
	return true;
}

bool syncd_hub_linked(char *name, size_t n)
{
	return syncd_hub_connected(name, n) && syncpeers_trusted(g.trusted, g.hub_id, NULL);
}

void syncd_hub_stop(void)
{
	char name[SYNCD_NAME];

	/* Not accepted: taken out again */
	(void)name;
	if (g.hub_id[0] && !syncpeers_trusted(g.trusted, g.hub_id, NULL)) syncd_device_remove(g.hub_id);
	g.hub_id[0] = '\0';
}

/* ---- a game's edges ------------------------------------------------------- */

static bool sync_saves(void)
{
	return g.engine && g.on && (g.mask & (1u << SG_SAVES));
}

void syncd_save_dir(const char *folder, const char *stem, char *out, size_t n)
{
	char sys[700], file[1400], flat[1400];
	struct stat st;
	static const char *const ext[] = { ".srm", ".rtc" };
	int i;
	bool have = false;

	snprintf(sys, sizeof sys, "%s/Saves/%s", P_CARD, folder ? folder : "");
	for (i = 0; i < 2 && !have; i++) {
		snprintf(file, sizeof file, "%s/%s%s", sys, stem, ext[i]);
		have = !stat(file, &st);
	}
	if (!folder || !*folder || (!have && !sync_saves())) {
		snprintf(out, n, "%s/Saves", P_CARD);
		return;
	}
	/* Its system's folder, the first time with the save the card had in
	 * Saves/ copied in: that one stays as it was (src/syncsaves.h's rule:
	 * nothing of the player's is moved) */
	if (!have) {
		syncfile_mkdirs(sys);
		for (i = 0; i < 2; i++) {
			snprintf(flat, sizeof flat, "%s/Saves/%s%s", P_CARD, stem, ext[i]);
			snprintf(file, sizeof file, "%s/%s%s", sys, stem, ext[i]);
			if (!stat(flat, &st) && !syncfile_copy(flat, file))
				fprintf(stderr, "sync: could not copy %s into %s\n", flat, sys);
		}
		g.folders_dirty = true;
	}
	snprintf(out, n, "%s", sys);
}

/* The file's local and global versions in a folder: needed when the
 * global one is newer, not a delete, and a device this one reaches has it */
static bool file_needed(const char *folder_id, const char *rel, char *from, size_t fn)
{
	char path[1200], enc[900], *b;
	jsv root, gl, lo, av, v1, v2, it = { 0 }, e;
	size_t i, k = 0;
	bool need = false;

	for (i = 0; rel[i] && k + 4 < sizeof enc; i++) {
		unsigned char c = (unsigned char)rel[i];

		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr("-_.~/", c))
			enc[k++] = (char)c;
		else k += (size_t)snprintf(enc + k, sizeof enc - k, "%%%02X", c);
	}
	enc[k] = '\0';
	(void)enc;
	if (!rpath(path, sizeof path, "/rest/db/file?folder=", folder_id, "&file=", rel) || !(b = get(path))) return false;
	root = js_root(b, strlen(b));
	if (js_member(root, "global", &gl) && js_member(root, "local", &lo) && js_member(gl, "sequence", &v1) &&
	    js_member(lo, "sequence", &v2)) {
		jsv del, gv, lv;
		char gs[256] = "", ls[256] = "";

		/* The version vectors differ, and the global one is no delete */
		if (js_member(gl, "version", &gv)) snprintf(gs, sizeof gs, "%.*s", (int)(gv.e - gv.b), gv.b);
		if (js_member(lo, "version", &lv)) snprintf(ls, sizeof ls, "%.*s", (int)(lv.e - lv.b), lv.b);
		need = strcmp(gs, ls) && !(js_member(gl, "deleted", &del) && js_is_true(del));
	}
	if (need) {
		need = false;
		if (js_member(root, "availability", &av))
			while (js_next(av, &it, &e)) {
				char id[SYNCD_ID];
				jsv iv;
				int d;

				if (!js_member(e, "id", &iv) || !js_str(iv, id, sizeof id)) continue;
				for (d = 0; d < g.ndev; d++)
					if (syncpair_same(g.dev[d].id, id) && g.dev[d].connected) {
						need = true;
						if (from && fn) snprintf(from, fn, "%s", g.dev[d].name);
					}
			}
	}
	free(b);
	return need;
}

bool syncd_fetching(const char *folder, const char *stem, const char *state_base, char *from, size_t fn,
                    int *pct)
{
	char slug[64], id[SYNCFOLDERS_ID], rel[1100];
	bool need = false;

	if (pct) *pct = -1;
	if (g.run != SR_RUN || !g.ready || !folder) return false;
	if ((g.mask & (1u << SG_SAVES)) && syncfolders_slug(folder, slug, sizeof slug)) {
		snprintf(id, sizeof id, "zyperos-saves-%s", slug);
		snprintf(rel, sizeof rel, "%s.srm", stem);
		need |= file_needed(id, rel, from, fn);
	}
	if (!need && (g.mask & (1u << SG_STATES)) && state_base) {
		snprintf(rel, sizeof rel, "%s/%s.auto.state", folder, state_base);
		need |= file_needed("zyperos-states", rel, from, fn);
	}
	return need;
}

/* Seven base32 characters, as a device's short ID is: anything else (a
 * copy's name made up by another device) names no file */
static bool short_ok(const char *who)
{
	int i;

	for (i = 0; i < 7; i++)
		if (!who || !((who[i] >= 'A' && who[i] <= 'Z') || (who[i] >= '2' && who[i] <= '7'))) return false;
	return who[7] == '\0';
}

/* How long a device played a game: its sessions of it, in its lists file */
static long played_by(const char *who_short, const char *tag, const char *file)
{
	if (!short_ok(who_short)) return 0;
	char path[800], line[2048], want[700];
	FILE *f;
	long s = 0;

	lists_dir(path, sizeof path);
	snprintf(path + strlen(path), sizeof path - strlen(path), "/%s.txt", who_short);
	if (!(f = fopen(path, "r"))) return 0;
	snprintf(want, sizeof want, ".%s\t%s\t", tag, file);
	while (fgets(line, sizeof line, f)) {
		char *p;

		if (strncmp(line, "sess\t", 5) || !(p = strstr(line, want))) continue;
		s += strtol(p + strlen(want), NULL, 10);
	}
	fclose(f);
	return s;
}

/* A device's name from the first seven of its ID: this one's, a paired
 * one's, or the name its lists file carries */
static void name_of(const char *who, char *out, size_t n)
{
	char path[800], line[256];
	FILE *f;
	int d;

	out[0] = '\0';
	if (!short_ok(who)) return;
	if (!strncmp(g.my_short, who, 7)) { snprintf(out, n, "%s", g.name); return; }
	for (d = 0; d < g.ndev; d++)
		if (!strncmp(g.dev[d].id, who, 7)) { snprintf(out, n, "%s", g.dev[d].name); return; }
	lists_dir(path, sizeof path);
	snprintf(path + strlen(path), sizeof path - strlen(path), "/%s.txt", who);
	if ((f = fopen(path, "r"))) {
		while (fgets(line, sizeof line, f))
			if (!strncmp(line, "name\t", 5)) {
				size_t l;

				line[strcspn(line, "\r\n")] = '\0';
				/* A name longer than the room is shown as far as it goes */
				l = strlen(line + 5);
				if (l >= n) l = n - 1;
				memcpy(out, line + 5, l);
				out[l] = '\0';
				break;
			}
		fclose(f);
	}
}

/* Who last changed a file, as Syncthing's database says (its first seven) */
static void modified_by(const char *folder_id, const char *rel, char *out, size_t n)
{
	char path[1200], *b;
	jsv root, gl, v;

	if (!g.ready || !rpath(path, sizeof path, "/rest/db/file?folder=", folder_id, "&file=", rel) ||
	    !(b = get(path)))
		return;
	root = js_root(b, strlen(b));
	if (js_member(root, "global", &gl) && js_member(gl, "modifiedBy", &v)) js_str(v, out, n);
	free(b);
}

bool syncd_conflict_find(const char *folder, const char *stem, const char *tag, const char *file,
                    syncd_conflict out[2])
{
	char dir[800], save[700], slug[64], id[SYNCFOLDERS_ID];
	syncconfl_file two[2];
	int i;

	if (!folder || !(g.mask & (1u << SG_SAVES))) return false;
	snprintf(dir, sizeof dir, "%s/Saves/%s", P_CARD, folder);
	snprintf(save, sizeof save, "%s.srm", stem);
	if (!syncconfl_pair(dir, save, two)) return false;
	syncfolders_slug(folder, slug, sizeof slug);
	snprintf(id, sizeof id, "zyperos-saves-%s", slug);
	for (i = 0; i < 2; i++) {
		char by[8] = "";

		memset(&out[i], 0, sizeof out[i]);
		out[i].f = two[i];
		/* Syncthing's record of who changed it; the copy's name says who
		 * made the copy, which is its own word when there is no record */
		modified_by(id, two[i].name, by, sizeof by);
		if (!by[0]) snprintf(by, sizeof by, "%s", two[i].by);
		snprintf(out[i].f.by, sizeof out[i].f.by, "%s", by);
		name_of(by, out[i].where, sizeof out[i].where);
		out[i].played_s = played_by(by, tag, file);
	}
	return true;
}

bool syncd_conflict_pick(const char *folder, const char *stem, const char *keep)
{
	char dir[800], save[700];

	snprintf(dir, sizeof dir, "%s/Saves/%s", P_CARD, folder);
	snprintf(save, sizeof save, "%s.srm", stem);
	return syncconfl_resolve(dir, save, keep);
}

void syncd_game_begin(void)
{
	g.in_game = true;
	if (g.run == SR_RUN) g.run = SR_GAME;
	stop_process();
}

void syncd_game_over(void)
{
	if (g.in_game) syncd_game_end(NULL);
}

void syncd_game_end(const char *folder)
{
	char path[512], slug[64];

	g.in_game = false;
	if (!g.engine || !g.on) return;
	g.lists_dirty = g.settings_dirty = true;
	if (!alive() || !g.ready) return;
	cont_process();
	g.run = SR_RUN;
	/* Favorites, Play Time and the settings out first, then the game's
	 * folders scanned at once: its save leaves as the game ends */
	lists_merge();
	settings_merge();
	g.lists_dirty = g.settings_dirty = false;
	if (folder && syncfolders_slug(folder, slug, sizeof slug) && (g.mask & (1u << SG_SAVES))) {
		char id[SYNCFOLDERS_ID];

		snprintf(id, sizeof id, "zyperos-saves-%s", slug);
		if (rpath(path, sizeof path, "/rest/db/scan?folder=", id, NULL, NULL)) stapi_do(&g.api, "POST", path, NULL);
	}
	if (g.mask & (1u << SG_STATES)) stapi_do(&g.api, "POST", "/rest/db/scan?folder=zyperos-states", NULL);
	if (g.mask & (1u << SG_LISTS)) stapi_do(&g.api, "POST", "/rest/db/scan?folder=zyperos-lists", NULL);
	stapi_do(&g.api, "POST", "/rest/db/scan?folder=zyperos-settings", NULL);
	g.next_poll = 0;
}

/* ---- pairing from away --------------------------------------------------- */

bool syncd_away_pending(char *id, size_t in, char *name, size_t nn)
{
	char *b;
	jsv root, it = { 0 }, k, v;
	bool found = false;

	if (g.shot) {
		if (!g.shot_ask[0]) return false;
		snprintf(id, in, "%s", g.my_id);
		snprintf(name, nn, "%s", g.shot_ask);
		return true;
	}
	if (!g.ready || !(b = get("/rest/cluster/pending/devices"))) return false;
	root = js_root(b, strlen(b));
	while (!found && js_next_member(root, &it, &k, &v)) {
		char pid[SYNCD_ID];
		jsv nm;
		int i;
		bool handheld = false;

		if (!js_str(k, pid, sizeof pid)) continue;
		/* A handheld asking is the handhelds' own question (syncd_incoming) */
		for (i = 0; i < g.nnear && !handheld; i++) handheld = syncpair_same(g.near[i].id, pid);
		if (handheld || (g.in.on && syncpair_same(g.in.id, pid))) continue;
		snprintf(id, in, "%s", pid);
		name[0] = '\0';
		if (js_member(v, "name", &nm)) js_str(nm, name, nn);
		if (!name[0]) snprintf(name, nn, "Syncthing");
		found = true;
	}
	free(b);
	return found;
}

bool syncd_away_accept(const char *id, const char *name)
{
	snprintf(g.hub_id, sizeof g.hub_id, "%s", id);
	if (!device_add(id, name, NULL, true)) return false;
	/* The player accepted it by name, after it reached this one */
	if (syncpeers_trust_add(g.trusted, sizeof g.trusted, id)) trust_save();
	g.folders_dirty = g.devices_dirty = true;
	g.next_poll = 0;
	return true;
}

void syncd_away_dismiss(const char *id)
{
	char path[256];

	if (rpath(path, sizeof path, "/rest/cluster/pending/devices?device=", id, NULL, NULL))
		stapi_do(&g.api, "DELETE", path, NULL);
}

long syncd_engine_pid(void)
{
	return alive() ? g.pid : 0;
}

bool syncd_ready(void)
{
	return g.run == SR_RUN && g.ready;
}

/* ---- shots --------------------------------------------------------------- */

/* Two IDs that are no device's, for the made-up handhelds */
#define SHOT_SELF  "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD"
#define SHOT_BRICK "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2"
#define SHOT_OTHER "I6KAH76-66SLLLB-5PFXSOA-UFJCDZC-YAOMLEK-CP2GB32-BV5RQST-3PSROAU"
#define SHOT_PC    "AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR"

void syncd_shot(const char *kind)
{
	long long now = now_s();

	g.shot = true;
	g.engine = true;
	g.on = strcmp(kind, "off") != 0;
	g.ready = true;
	g.run = !g.on ? SR_OFF : !strcmp(kind, "value-needs-wifi") ? SR_NEEDS_WIFI
	      : !strcmp(kind, "value-battery") ? SR_WAIT_BATTERY : !strcmp(kind, "value-hot") ? SR_WAIT_HEAT
	      : SR_RUN;
	g.mask = syncgroups_mask(db_dev());
	snprintf(g.my_id, sizeof g.my_id, "%s", SHOT_SELF);
	syncpair_short(g.my_id, g.my_short, sizeof g.my_short);
	g.ndev = 3;
	memset(g.dev, 0, sizeof g.dev);
	snprintf(g.dev[0].id, sizeof g.dev[0].id, "%s", SHOT_BRICK);
	snprintf(g.dev[0].name, sizeof g.dev[0].name, "Brick 0C11");
	g.dev[0].connected = true;
	snprintf(g.dev[1].id, sizeof g.dev[1].id, "%s", SHOT_PC);
	snprintf(g.dev[1].name, sizeof g.dev[1].name, "Den PC");
	snprintf(g.dev[2].id, sizeof g.dev[2].id, "%s", SHOT_OTHER);
	snprintf(g.dev[2].name, sizeof g.dev[2].name, "Pixel 2 3B90");
	snprintf(g.dev[2].via, sizeof g.dev[2].via, "Den PC");
	g.dev[1].seen = now - 9 * 60;
	g.nnear = 2;
	snprintf(g.near[0].id, sizeof g.near[0].id, "%s", SHOT_BRICK);
	snprintf(g.near[0].name, sizeof g.near[0].name, "Brick 0C11");
	snprintf(g.near[1].id, sizeof g.near[1].id, "%s", SHOT_OTHER);
	snprintf(g.near[1].name, sizeof g.near[1].name, "Pixel 2 3B90");
	if (!strcmp(kind, "handheld-looking") || !strcmp(kind, "computer-looking")) {
		g.nnear = 0;
	}
	snprintf(g.shot_hubs[0].id, sizeof g.shot_hubs[0].id, "%s", SHOT_PC);
	snprintf(g.shot_hubs[0].addr, sizeof g.shot_hubs[0].addr, "192.168.1.23");
	snprintf(g.shot_hubs[1].id, sizeof g.shot_hubs[1].id, "%s", SHOT_OTHER);
	snprintf(g.shot_hubs[1].addr, sizeof g.shot_hubs[1].addr, "192.168.1.104");
	if (!strcmp(kind, "computer-looking")) g.shot_hubs[0].id[0] = g.shot_hubs[1].id[0] = '\0';
	memset(&g.pair, 0, sizeof g.pair);
	memset(&g.in, 0, sizeof g.in);
	if (!strncmp(kind, "handheld-", 9) && strcmp(kind, "handheld-looking") && strcmp(kind, "handheld-list")) {
		snprintf(g.pair.id, sizeof g.pair.id, "%s", SHOT_BRICK);
		snprintf(g.pair.name, sizeof g.pair.name, "Brick 0C11");
		g.pair.state = !strcmp(kind, "handheld-code") ? SYNCD_PAIR_ASKED
		             : !strcmp(kind, "handheld-waiting") ? SYNCD_PAIR_WAITING
		             : !strcmp(kind, "handheld-paired") ? SYNCD_PAIR_DONE : SYNCD_PAIR_REFUSED;
	}
	if (!strcmp(kind, "incoming") || !strcmp(kind, "incoming-waiting")) {
		g.in.on = g.in.seen = true;
		snprintf(g.in.id, sizeof g.in.id, "%s", SHOT_BRICK);
		snprintf(g.in.name, sizeof g.in.name, "Brick 0C11");
		if (!strcmp(kind, "incoming-waiting")) {
			snprintf(g.pair.id, sizeof g.pair.id, "%s", SHOT_BRICK);
			snprintf(g.pair.name, sizeof g.pair.name, "Brick 0C11");
			g.pair.state = SYNCD_PAIR_WAITING;
		}
	}
	g.shot_ask[0] = '\0';
	if (!strcmp(kind, "away-asks")) snprintf(g.shot_ask, sizeof g.shot_ask, "Den PC");
	/* The row's words in each state */
	syncstat_init(&g.st, now - 125);
	if (!strcmp(kind, "value-syncing")) {
		syncstat_peer_set(&g.st, SHOT_BRICK, true, now);
		syncstat_remote(&g.st, "zyperos-states", SHOT_BRICK, 6 * 1000000, 10 * 1000000, now);
	} else if (!strcmp(kind, "value-cut")) {
		syncstat_peer_set(&g.st, SHOT_BRICK, true, now);
		syncstat_remote(&g.st, "zyperos-states", SHOT_BRICK, 6 * 1000000, 10 * 1000000, now);
		syncstat_peer_set(&g.st, SHOT_BRICK, false, now);
	} else if (!strcmp(kind, "value-never")) {
		g.st.last_done = 0;
	} else if (!strcmp(kind, "value-now")) {
		g.st.last_done = now - 10;
	} else if (!strcmp(kind, "value-hours")) {
		g.st.last_done = now - 3 * 3600;
	} else if (!strcmp(kind, "value-days")) {
		g.st.last_done = now - 2 * 86400;
	}
}
