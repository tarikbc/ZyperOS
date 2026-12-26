/* SPDX-License-Identifier: GPL-3.0-only */
/* See bt.h. fork/execv rather than popen, for the reason wifi.c gives at
 * length: a device NAME is arbitrary bytes chosen by whoever owns the headset
 * and it arrives here over the air, into a process running as root. execv
 * passes a vector and never parses it, which removes the class rather than
 * escaping around it. A MAC is validated besides, because it is the one thing
 * here that is ever passed back out as an argument.
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "bt.h"
#include "atomic.h"
#include "i18n.h"
#include "spawn.h"

#define BLUETOOTHCTL "/usr/bin/bluetoothctl"
#ifndef BONDS
#define BONDS        "/var/lib/bluetooth"   /* bluetoothd's own default */
#endif
#define BT_SCRIPT    "/etc/init.d/bluetooth"
#ifndef USB_CONTROLLER
#define USB_CONTROLLER "/run/usb-bt/controller"
#endif

bool bt_usb_enabled(void) { return getenv("ZYPEROS_USB_BT") != NULL; }

/* A saved bond belongs to the adapter that paired it. USB indices can
 * be reused on the very next plug. */
static bool usb_controller(char addr[BT_MAC_MAX])
{
	FILE *f = fopen(USB_CONTROLLER, "r");
	if (!f) return false;
	bool ok = fgets(addr, BT_MAC_MAX, f) && bt_mac_valid(addr);
	fclose(f);
	return ok;
}

static bool selected_adapter(const char *name)
{
	char addr[BT_MAC_MAX];
	return !bt_usb_enabled() || (usb_controller(addr) && !strcasecmp(name, addr));
}

#ifdef __linux__
static bool bond_section(const char *line)
{
	return !strcmp(line, "[LinkKey]") || !strcmp(line, "[LongTermKey]") ||
	       !strcmp(line, "[PeripheralLongTermKey]") || !strcmp(line, "[SlaveLongTermKey]");
}
#endif

/* AA:BB:CC:DD:EE:FF and nothing else. Everything that reaches bluetoothctl as
 * an argument goes through this first: a name can be arbitrary, an address
 * cannot, and refusing what is not an address is cheaper than trusting the
 * source of one. */
/* The first 17 bytes only, so a line like "Device AA:.. Some Name" can be
 * validated where it sits without being copied out first. */
static bool mac_ok_prefix(const char *m)
{
	int i;

	if (!m) return false;
	for (i = 0; i < 17; i++) {
		if (!m[i]) return false;
		if (i % 3 == 2) { if (m[i] != ':') return false; continue; }
		if (!((m[i] >= '0' && m[i] <= '9') ||
		      (m[i] >= 'A' && m[i] <= 'F') ||
		      (m[i] >= 'a' && m[i] <= 'f'))) return false;
	}
	return true;
}

/* Exactly an address and nothing after it. Everything that reaches
 * bluetoothctl as an argument goes through this: a name can be arbitrary, an
 * address cannot, and refusing what is not one is cheaper than trusting where
 * it came from. */
bool bt_mac_valid(const char *m)
{
	return m && strlen(m) == 17 && mac_ok_prefix(m);
}

/* BlueZ prints an address as the name when it has none, in either punctuation.
 * Returns false when the "name" is just the address again. */
static bool name_is_address(const char *name, const char *mac)
{
	int i;

	if (!name || !*name) return false;
	for (i = 0; i < 17; i++) {
		char a = name[i], b = mac[i];
		if (!a) return true;                          /* shorter: a real name */
		if (a == '-' && b == ':') continue;           /* AA-BB-.. for AA:BB:.. */
		if (a >= 'a' && a <= 'z') a = (char)(a - 32);
		if (b >= 'a' && b <= 'z') b = (char)(b - 32);
		if (a != b) return true;
	}
	return name[17] != '\0';                          /* trailing text: a name */
}

/* "Device AA:BB:CC:DD:EE:FF Some Name" - one per line. */
int bt_parse_devices(const char *text, bt_device *out, int max)
{
	const char *p = text;
	int n = 0;

	while (p && *p && n < max) {
		const char *eol = strchr(p, '\n');
		size_t len = eol ? (size_t)(eol - p) : strlen(p);
		char line[256];

		snprintf(line, sizeof line, "%.*s", (int)(len < sizeof line ? len : sizeof line - 1), p);
		p = eol ? eol + 1 : NULL;

		if (strncmp(line, "Device ", 7)) continue;
		if (!mac_ok_prefix(line + 7)) continue;
		snprintf(out[n].mac, BT_MAC_MAX, "%.17s", line + 7);

		/* NAMED ONLY. A scan in an ordinary room finds a dozen BLE beacons,
		 * a television and somebody's phone, and BlueZ prints an address for
		 * every one it has no name for - so the list filled with rows nobody
		 * could identify or use, and the headset was somewhere off the bottom.
		 *
		 * "No name" has two spellings: the field is absent, or BlueZ has
		 * substituted the address with dashes. Both are skipped. A device
		 * that is BONDED is added back by bt_visible whatever its name, so
		 * one that was paired before it had a name can still be forgotten. */
		if (!line[24]) continue;
		if (!name_is_address(line + 25, out[n].mac)) continue;

		/* Truncated deliberately, and bounded so the device compiler can see
		 * it is: a headset may advertise a name far longer than a menu row. */
		snprintf(out[n].name, BT_NAME_MAX, "%.*s", BT_NAME_MAX - 1, line + 25);
		out[n].bonded = false;
		out[n].connected = false;
		n++;
	}
	return n;
}

void bt_label(const bt_device *d, char *out, size_t n)
{
	if (!out || !n) return;
	if (!d)           { out[0] = '\0'; return; }
	if (d->connected)   snprintf(out, n, "%s", T(S_BTLINK_CONNECTED));
	else if (d->bonded) snprintf(out, n, "%s", T(S_BTLINK_PAIRED));
	else                snprintf(out, n, "%s", T(S_BTLINK_IN_RANGE));
}

/* "\t> ACL A8:F5:E1:4A:93:71 handle 128 state 1 lm MASTER AUTH ENCRYPT" */
int bt_mark_connected(const char *text, bt_device *list, int n)
{
	const char *p = text;
	int marked = 0, i;

	if (!text || !list) return 0;
	for (i = 0; i < n; i++) list[i].connected = false;

	while (p && *p) {
		const char *eol = strchr(p, '\n');
		size_t len = eol ? (size_t)(eol - p) : strlen(p);
		char line[256];
		const char *acl;

		snprintf(line, sizeof line, "%.*s",
		         (int)(len < sizeof line ? len : sizeof line - 1), p);
		p = eol ? eol + 1 : NULL;

		/* ACL only. A SCO link is the headset's microphone channel and says
		 * nothing about whether audio is going out to it. */
		if (!(acl = strstr(line, "ACL "))) continue;
		if (!mac_ok_prefix(acl + 4)) continue;

		/* AND ESTABLISHED. A link being set up is listed too, and reads
		 * exactly like a working one to anything that only looks for the
		 * address:
		 *
		 *   working    > ACL <mac> handle 128 state 1 lm MASTER AUTH ENCRYPT
		 *   half-open  < ACL <mac> handle 0   state 5 lm MASTER
		 *
		 * Seen on the device 2026-09-06 with the headset still held by a
		 * phone: bluetoothctl said Connected: no while this said yes. Which
		 * is the same wrong-status bug as the sink file and the per-cursor
		 * query, in a third disguise - so state is checked rather than
		 * assumed. */
		{
			const char *st = strstr(line, "state ");
			/* The NUMBER, not a substring. Matching "state 1 " with a
			 * trailing space looked fine and broke on a line where state was
			 * the last field - which the check caught immediately. */
			if (!st || atoi(st + 6) != 1) continue;
		}
		for (i = 0; i < n; i++)
			if (!strncasecmp(list[i].mac, acl + 4, 17)) {
				list[i].connected = true;
				marked++;
				break;
			}
	}
	return marked;
}

/* Outside the __linux__ block on purpose: this is dirent, stat and unlink,
 * which are POSIX, and it is the one function here that DELETES FILES. Inside
 * it, the check ran against a stub returning 0 and passed while proving
 * nothing - which is what happened the first time it was written. */
int bt_sweep_cache(const char *root)
{
	DIR *ad;
	struct dirent *a;
	int gone = 0;

	if (!root) root = BONDS;
	if (!(ad = opendir(root))) return 0;
	while ((a = readdir(ad))) {
		char cdir[600];
		DIR *cd;
		struct dirent *c;

		if (a->d_name[0] == '.' || !selected_adapter(a->d_name)) continue;
		snprintf(cdir, sizeof cdir, "%s/%s/cache", root, a->d_name);
		if (!(cd = opendir(cdir))) continue;
		while ((c = readdir(cd))) {
			char bond[700], path[700];
			struct stat sb;

			if (!bt_mac_valid(c->d_name)) continue;
			/* The bond directory sits beside the cache one, named the same
			 * way. Present means the player chose this device and the cache
			 * is doing its job; absent means a scan put it there. */
			snprintf(bond, sizeof bond, "%s/%s/%s", root, a->d_name, c->d_name);
			if (stat(bond, &sb) == 0 && S_ISDIR(sb.st_mode)) continue;
			snprintf(path, sizeof path, "%s/%s", cdir, c->d_name);
			if (unlink(path) == 0) gone++;
		}
		closedir(cd);
	}
	closedir(ad);
	return gone;
}

/* Outside __linux__ too, as the sweep is: a file edited, checked on the
 * host. Read whole (a line per headset the player let go, a few at most),
 * written beside and renamed over, so the shell loop never reads half. */
bool bt_held(const char *path, const char *mac)
{
	char line[64];
	bool found = false;
	FILE *f;

	if (!bt_mac_valid(mac) || !path || !(f = fopen(path, "r"))) return false;
	while (!found && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = '\0';
		found = !strcasecmp(line, mac);
	}
	fclose(f);
	return found;
}

bool bt_hold_edit(const char *path, const char *mac, bool on)
{
	char lines[BT_MAX][BT_MAC_MAX], line[64], tmp[512];
	int n = 0, i;
	FILE *f;

	if (!bt_mac_valid(mac) || !path) return false;
	if ((f = fopen(path, "r"))) {
		while (n < BT_MAX && fgets(line, sizeof line, f)) {
			line[strcspn(line, "\r\n")] = '\0';
			if (!bt_mac_valid(line) || !strcasecmp(line, mac)) continue;
			snprintf(lines[n++], BT_MAC_MAX, "%s", line);
		}
		fclose(f);
	}
	if (on && n < BT_MAX) snprintf(lines[n++], BT_MAC_MAX, "%s", mac);
	if (!n) return unlink(path) == 0 || access(path, F_OK) != 0;
	if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp || !(f = fopen(tmp, "w")))
		return false;
	for (i = 0; i < n; i++) fprintf(f, "%s\n", lines[i]);
	if (fclose(f) != 0) { unlink(tmp); return false; }
	return rename(tmp, path) == 0;
}

#ifdef __linux__

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/inotify.h>
#include <time.h>
#include <sys/stat.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

/* bluetoothctl with the agent always supplied. A headset will not pair without
 * one, and bluetoothctl registers a default agent only in interactive mode -
 * which is the single fact that made pairing work at all. */
/* Asking something costs a second or two; pairing legitimately takes longer,
 * because the headset has to answer. Neither may take forever. */
#define BT_ASK_S   6
#define BT_ACT_S  20
/* How many more looks, half a second apart, a connect gets for BlueZ to say
 * Connected: yes after bluetoothctl came back (bt_connect) */
#define BT_SETTLE_TRIES 10

static int btctl(char *out, size_t cap, int timeout_s, const char *a, const char *b)
{
	char *argv[8];
	int n = 0;

	argv[n++] = (char *)BLUETOOTHCTL;
	argv[n++] = (char *)"--agent";
	argv[n++] = (char *)"NoInputNoOutput";
	if (a) argv[n++] = (char *)a;
	if (b) argv[n++] = (char *)b;
	argv[n] = NULL;
	return spawn_capture(argv, out, cap, timeout_s);
}

static bool usb_action(const char *action)
{
	char out[512] = "";
	char *argv[] = { (char *)BT_SCRIPT, (char *)action, NULL };
	if (spawn_capture(argv, out, sizeof out, 60) == 0) return true;
	fprintf(stderr, "bt: USB Bluetooth %s failed: %s\n", action, out);
	return false;
}

bool bt_usb_switch(bool on)
{
	if (!on) return usb_action("stop");
	return usb_action("start") && bt_status() == BT_READY;
}

/* One call for all of them. See bt.h for the two cheaper-looking sources this
 * replaced and why each was wrong. */
int bt_mark_connected_now(bt_device *list, int n)
{
	char con[2048];
	char *argv[] = { (char *)"/usr/bin/hcitool", (char *)"con", NULL };

	if (bt_usb_enabled()) {
		bt_device connected[BT_MAX];
		int count = 0;
		char *devices[] = { (char *)BLUETOOTHCTL, "devices", "Connected", NULL };
		if (spawn_capture(devices, con, sizeof con, BT_ASK_S) != 0) {
			fprintf(stderr, "bt: cannot read connected devices\n");
			return 0;
		}
		int nc = bt_parse_devices(con, connected, BT_MAX);
		for (int i = 0; i < n; ++i) {
			list[i].connected = false;
			for (int j = 0; j < nc; ++j)
				if (!strcasecmp(list[i].mac, connected[j].mac)) {
					list[i].connected = true;
					count++;
					break;
				}
		}
		return count;
	}
	if (spawn_capture(argv, con, sizeof con, BT_ASK_S) != 0) return 0;
	return bt_mark_connected(con, list, n);
}

bt_state bt_status(void)
{
	char out[512];

	if (bt_usb_enabled()) {
		if (access(USB_CONTROLLER, F_OK) != 0) return BT_POWERED_OFF;
	} else if (access("/sys/class/bluetooth/hci0", F_OK) != 0) return BT_NO_ADAPTER;
	if (btctl(out, sizeof out, BT_ASK_S, "show", NULL) != 0) return BT_NO_ADAPTER;
	return strstr(out, "Powered: yes") ? BT_READY : BT_POWERED_OFF;
}

/* Read Name= out of a bond's info file. */
static bool bond_name(const char *dir, const char *mac, char *out, size_t n)
{
	char path[600], line[256];
	FILE *f;
	bool trusted = false, named = false, keyed = false;

	snprintf(path, sizeof path, "%s/%s/info", dir, mac);
	if (!(f = fopen(path, "r"))) return false;
	snprintf(out, n, "%s", mac);
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = '\0';
		if (!strncmp(line, "Name=", 5) && line[5]) {
			/* Truncated on purpose: a headset can advertise a name far
			 * longer than a menu row, and a short one is what the screen
			 * wants anyway. Bounded explicitly so it is not a warning. */
			snprintf(out, n, "%.*s", (int)n - 1, line + 5);
			named = true;
		} else if (!strcmp(line, "Trusted=true")) {
			trusted = true;
		} else if (bond_section(line)) {
			keyed = true;
		}
	}
	fclose(f);
	(void)named;
	/* Trusted AND keyed. Trust alone is what a memory-only pairing leaves on
	 * the card after bluetoothd restarts: a record that connects and drops
	 * every 25 seconds, which this listed as paired and bt_reconnect kept
	 * dialing. Without the key it is a device to pair, not one that is. */
	return trusted && keyed;
}

/* One address per controller, on the card beside the saved bonds. exFAT
 * does not allow ':' in a file name. Never derive a path from a peer name. */
static bool audio_path(const char *adapter, char *path, size_t n)
{
	const char *dir = getenv("USERDATA_PATH");
	char id[BT_MAC_MAX];
	if (!dir || !*dir || !bt_mac_valid(adapter)) return false;
	strcpy(id, adapter);
	for (char *s = id; *s; s++) if (*s == ':') *s = '_';
	int len = snprintf(path, n, "%s/bt-audio-%s", dir, id);
	return len > 0 && (size_t)len < n;
}

static bool audio_read(const char *path, char mac[BT_MAC_MAX])
{
	FILE *f = fopen(path, "r");
	if (!f) {
		if (errno != ENOENT) perror("bt: reading audio preference");
		return false;
	}
	size_t len = fread(mac, 1, BT_MAC_MAX, f);
	bool ok = !ferror(f) && len == BT_MAC_MAX - 1;
	if (fclose(f) != 0) ok = false;
	mac[BT_MAC_MAX - 1] = 0;
	if (ok && bt_mac_valid(mac)) return true;
	fprintf(stderr, "bt: invalid audio preference\n");
	return false;
}

/* Whether this arrival of the controller was followed before, by a launcher
 * that has ended since (a port played): usb-bt writes the file anew at each */
static bool arrival_known(void)
{
	struct stat st;
	char now[64], was[64] = "";
	FILE *f = fopen(USB_CONTROLLER ".seen", "r");

	if (f) { if (!fgets(was, sizeof was, f)) was[0] = 0; fclose(f); }
	if (stat(USB_CONTROLLER, &st) != 0) return false;
	snprintf(now, sizeof now, "%llu %lld.%09ld", (unsigned long long)st.st_ino, (long long)st.st_mtim.tv_sec, st.st_mtim.tv_nsec);
	if (!strcmp(now, was)) return true;
	if ((f = fopen(USB_CONTROLLER ".seen", "w"))) { fputs(now, f); fclose(f); }
	return false;
}

static void audio_clear(const char *mac)
{
	char adapter[BT_MAC_MAX], path[512], saved[BT_MAC_MAX];
	if (usb_controller(adapter) && audio_path(adapter, path, sizeof path) &&
	    audio_read(path, saved) && !strcasecmp(saved, mac) && unlink(path) != 0)
		perror("bt: clearing audio preference");
}

static void audio_save(const char *path, const char *mac)
{
	char saved[BT_MAC_MAX];
	if (audio_read(path, saved) && !strcasecmp(saved, mac)) return;
	FILE *f = atomic_open(path, 0600);
	if (!f || fputs(mac, f) == EOF) {
		if (f) atomic_abort(f, path);
		fprintf(stderr, "bt: could not write audio preference\n");
	} else if (!atomic_commit(f, path)) {
		fprintf(stderr, "bt: could not commit audio preference\n");
	}
}

/* The service restores the bonds, starts BlueALSA, then publishes a single
 * powered adapter. The first observation of it is the resume event. A
 * missing sink later can mean Disconnect, or earbuds back in their case. */
void bt_usb_follow(const char *sink)
{
	static char adapter[BT_MAC_MAX], previous[BT_MAC_MAX];
	static long child;
	static bool begun;
	char live[BT_MAC_MAX], mac[BT_MAC_MAX], path[512], dir[512], name[BT_NAME_MAX];
	bool present = usb_controller(live);
	bool arrived = present && strcasecmp(adapter, live) != 0;
	int status;
	if (child > 0 && spawn_ended(child, &status)) {
		if (status) fprintf(stderr, "bt: USB audio connect exited %d\n", status);
		child = 0;
	}
	if (child > 0 && (!present || arrived)) {
		/* A pending bluetoothctl must not follow the default controller
		 * over a swap. Reap our own command before using its slot again. */
		if (kill(child, SIGKILL) != 0 && errno != ESRCH) perror("bt: cancelling USB audio connect");
		if (waitpid(child, NULL, 0) < 0) perror("bt: reaping USB audio connect");
		child = 0;
	}
	if (!present) {
		adapter[0] = previous[0] = 0;
		return;
	}
	if (arrived) {
		strcpy(adapter, live);
		previous[0] = 0;
		if (arrival_known() && !begun) arrived = false;
	}
	begun = true;
	if (!*sink) {
		previous[0] = 0;
		if (!arrived || !audio_path(live, path, sizeof path) || !audio_read(path, mac)) return;
	} else {
		if (strncmp(sink, "bt_", 3) || strlen(sink + 3) != sizeof mac - 1) return;
		strcpy(mac, sink + 3);
		for (char *s = mac; *s; s++) if (*s == '_') *s = ':';
		if (!bt_mac_valid(mac) || !strcasecmp(mac, previous)) return;
		strcpy(previous, mac);
		if (!audio_path(live, path, sizeof path)) return;
	}
	snprintf(dir, sizeof dir, "%s/%s", BONDS, live);
	if (!bond_name(dir, mac, name, sizeof name) || !selected_adapter(live)) return;
	if (*sink) {
		audio_save(path, mac);
		return;
	}
	/* Keep the UI responsive. As for a manual Connect, the actual route
	 * comes only from a playback PCM, regardless of the command's result.
	 * In BlueZ 5.79 --timeout keeps the shell open even after the reply. */
	char *argv[] = { BLUETOOTHCTL, "connect", mac, NULL };
	fprintf(stderr, "bt: resuming last USB audio device\n");
	child = spawn_child(argv);
	if (child < 0) perror("bt: starting USB audio connect");
}

int bt_bonded(bt_device *out, int max)
{
	DIR *ad;
	struct dirent *a;
	int n = 0;

	if (!out || max <= 0) return 0;
	if (!(ad = opendir(BONDS))) return 0;
	while ((a = readdir(ad)) && n < max) {
		char adapter[512];
		DIR *dd;
		struct dirent *d;

		if (a->d_name[0] == '.' || !selected_adapter(a->d_name)) continue;
		snprintf(adapter, sizeof adapter, "%s/%s", BONDS, a->d_name);
		if (!(dd = opendir(adapter))) continue;
		while ((d = readdir(dd)) && n < max) {
			if (!bt_mac_valid(d->d_name)) continue;
			if (!bond_name(adapter, d->d_name, out[n].name, BT_NAME_MAX))
				continue;                     /* bonded but not trusted */
			snprintf(out[n].mac, BT_MAC_MAX, "%s", d->d_name);
			out[n].bonded = true;
			out[n].connected = false;
			n++;
		}
		closedir(dd);
	}
	closedir(ad);
	return n;
}

int bt_visible(bt_device *out, int max)
{
	char text[4096];
	int n, i, j, nb;
	bt_device bond[BT_MAX];

	if (!out || max <= 0) return 0;
	if (btctl(text, sizeof text, BT_ASK_S, "devices", NULL) != 0) return bt_bonded(out, max);
	n = bt_parse_devices(text, out, max);

	/* Mark the ones that are bonded, so the screen can say which will come
	 * back on their own and which are merely in range. */
	nb = bt_bonded(bond, BT_MAX);
	for (i = 0; i < n; i++)
		for (j = 0; j < nb; j++)
			if (!strcasecmp(out[i].mac, bond[j].mac)) {
				out[i].bonded = true;
				if (bond[j].name[0]) snprintf(out[i].name, BT_NAME_MAX, "%s", bond[j].name);
				break;
			}

	bt_mark_connected_now(out, n);

	/* A bonded device out of range does not appear in `devices` at all, and
	 * leaving it out would make forgetting one impossible. */
	for (j = 0; j < nb && n < max; j++) {
		for (i = 0; i < n; i++)
			if (!strcasecmp(out[i].mac, bond[j].mac)) break;
		if (i == n) out[n++] = bond[j];
	}
	return n;
}

bool bt_scan(int secs)
{
	pid_t pid;
	char timeout[16];

	if (secs < 1) secs = 1;
	snprintf(timeout, sizeof timeout, "%d", secs);

	/* Double-forked and never waited on: `scan on` runs for the timeout and
	 * the UI must not stop for it. The same shape wifi.c uses for its own
	 * slow calls. */
	pid = fork();
	if (pid < 0) return false;
	if (pid == 0) {
		if (fork() == 0) {
			char *argv[] = { (char *)BLUETOOTHCTL, (char *)"--timeout",
			                 timeout, (char *)"scan", (char *)"on", NULL };
			int null = open("/dev/null", O_RDWR);
			if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
			execv(argv[0], argv);
			_exit(127);
		}
		_exit(0);
	}
	waitpid(pid, NULL, 0);
	return true;
}

/* `connect` reports Failed for a2dp even when the link came up, so success is
 * read from `info` rather than from the exit status. That is the single most
 * expensive thing anyone learned about this stack. */
static bool info_says(const char *mac, const char *needle)
{
	char out[1024];

	if (!bt_mac_valid(mac)) return false;
	if (btctl(out, sizeof out, BT_ASK_S, "info", mac) < 0) return false;
	return strstr(out, needle) != NULL;
}

/* Whether BlueZ wrote a link key for this device, which is the only thing
 * that makes a bond survive bluetoothd restarting. `Paired: yes` does not say
 * so: it is true of a key held in memory too. */
static bool bond_has_key(const char *mac)
{
	DIR *ad;
	struct dirent *a;
	bool found = false;

	if (!(ad = opendir(BONDS))) return false;
	while (!found && (a = readdir(ad))) {
		char path[700], line[64];
		FILE *f;

		if (a->d_name[0] == '.' || !selected_adapter(a->d_name)) continue;
		snprintf(path, sizeof path, "%s/%s/%.17s/info", BONDS, a->d_name, mac);
		if (!(f = fopen(path, "r"))) continue;
		while (fgets(line, sizeof line, f)) {
			line[strcspn(line, "\r\n")] = 0;
			if (bond_section(line)) { found = true; break; }
		}
		fclose(f);
	}
	closedir(ad);
	return found;
}

/* What bluetoothctl said when a pair or a connect failed, into the
 * launcher's log: BlueZ's error (org.bluez.Error.*) or its "Failed" line,
 * the first one found, so a report says why a pad or a headset stayed
 * paired and never connected (a tester's Brick, 2026-11-21, said nothing).
 * The address goes in as it is: the logs pack masks it (src/logpack.h). */
static void log_failed(const char *what, const char *mac, const char *out)
{
	const char *p = out ? strstr(out, "org.bluez.Error.") : NULL;
	int n;

	if (!p && out) p = strstr(out, "Failed");
	if (!p) p = "no answer";
	n = (int)strcspn(p, "\r\n\033");
	fprintf(stderr, "bt: %s %s failed: %.*s\n", what, mac, n > 120 ? 120 : n, p);
}

/* BlueZ 5.79's set_trust replies before store_device_info_cb writes
 * Trusted=true from the idle queue. Subscribe before reading the file.
 * g_file_set_contents replaces it atomically, so watch the directory. */
static bool trusted_on_disk(int fd, const char *dir, const char *mac)
{
	char name[BT_NAME_MAX];
	struct timespec start, now;
	struct pollfd watch = { .fd = fd, .events = POLLIN };
	clock_gettime(CLOCK_MONOTONIC, &start);
	if (bond_name(dir, mac, name, sizeof name)) return true;
	/* The same directory can receive service attributes and CCCs during
	 * pairing. Only a replacement of info commits the trust flag. */
	for (;;) {
		char events[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
		clock_gettime(CLOCK_MONOTONIC, &now);
		long ms = (now.tv_sec - start.tv_sec) * 1000 + (now.tv_nsec - start.tv_nsec) / 1000000;
		if (ms >= BT_ASK_S * 1000 || poll(&watch, 1, BT_ASK_S * 1000 - ms) != 1) return false;
		ssize_t length = read(fd, events, sizeof events);
		if (length <= 0) return false;
		for (ssize_t i = 0; i < length; ) {
			const struct inotify_event *ev = (const struct inotify_event *)(events + i);
			if (ev->mask & (IN_DELETE_SELF | IN_IGNORED | IN_Q_OVERFLOW)) return false;
			if ((ev->mask & IN_MOVED_TO) && !strcmp(ev->name, "info") &&
			    bond_name(dir, mac, name, sizeof name)) return true;
			i += sizeof *ev + ev->len;
		}
	}
}

static bool save_usb_bond(const char *adapter, const char *mac)
{
	char dir[80], peer[112];
	snprintf(dir, sizeof dir, "%s/%s", BONDS, adapter);
	snprintf(peer, sizeof peer, "%s/%s", dir, mac);
	int fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
	if (fd < 0) return false;
	bool saved = inotify_add_watch(fd, peer, IN_MOVED_TO | IN_DELETE_SELF) >= 0 &&
	             trusted_on_disk(fd, dir, mac) && selected_adapter(adapter) && usb_action("store");
	close(fd);
	return saved;
}

bool bt_pair(const char *mac, char *err, size_t n)
{
	char out[1024], scratch[256], adapter[BT_MAC_MAX] = "";

	if (err && n) err[0] = '\0';
	if (!bt_mac_valid(mac)) { if (err) snprintf(err, n, "%s", T(S_BTLINK_NOT_ADDRESS)); return false; }
	if (bt_usb_enabled() && !usb_controller(adapter)) {
		if (err) snprintf(err, n, "%s", T(S_BTLINK_PAIR_FAILED));
		return false;
	}

	/* Bondable for the pairing and no longer. The adapter comes up
	 * non-bondable, and then the kernel negotiates no-bonding: the pairing
	 * succeeds, the link encrypts, `Paired: yes`, and the key arrives with
	 * store_hint 0, so BlueZ never writes it. Everything works until
	 * bluetoothd restarts, and then the headset is a trust record with no key
	 * that connects and drops every 25 seconds. Measured 2026-09-24; every
	 * pairing made from this screen before then was memory-only. Left on
	 * permanently, anything that knows the address could bond at any time.
	 *
	 * Built in, what bluetoothctl exits with is not read: one stopped at its
	 * deadline has often done the work, and BlueZ and the bond are asked
	 * below. */
	if (btctl(scratch, sizeof scratch, BT_ASK_S, "pairable", "on") != 0 && bt_usb_enabled()) {
		if (err) snprintf(err, n, "%s", T(S_BTLINK_PAIR_FAILED));
		return false;
	}
	btctl(out, sizeof out, BT_ACT_S, "pair", mac);
	if (btctl(scratch, sizeof scratch, BT_ASK_S, "pairable", "off") != 0 && bt_usb_enabled()) {
		fprintf(stderr, "bt: could not leave pairing mode\n");
		if (err) snprintf(err, n, "%s", T(S_BTLINK_PAIR_FAILED));
		return false;
	}

	if ((bt_usb_enabled() && !selected_adapter(adapter)) || !info_says(mac, "Paired: yes")) {
		log_failed("pair", mac, out);
		if (err) snprintf(err, n, "%s", strstr(out, "AuthenticationFailed")
		                  ? T(S_BTLINK_PAIR_REFUSED)
		                  : T(S_BTLINK_PAIR_FAILED));
		return false;
	}
	/* Judged by the key on disk, not by `Paired: yes`, which was the check
	 * that let a memory-only pairing through. Removed rather than left, or a
	 * retry finds it already paired and never gets a new key. */
	if (!bond_has_key(mac)) {
		fprintf(stderr, "bt: pair %s: paired, but no key saved; removed\n", mac);
		if (btctl(scratch, sizeof scratch, BT_ASK_S, "remove", mac) != 0)
			fprintf(stderr, "bt: could not remove pairing without a key\n");
		if (err) snprintf(err, n, "%s", T(S_BTLINK_PAIR_NOT_SAVED));
		return false;
	}
	/* Trusted, or it will not reconnect on its own at the next boot - which
	 * is the whole reason the bond is worth having. */
	if (btctl(out, sizeof out, BT_ASK_S, "trust", mac) != 0 && !bt_usb_enabled())
		log_failed("trust", mac, out);
	if (bt_usb_enabled() && !save_usb_bond(adapter, mac)) {
		if (selected_adapter(adapter) &&
		    btctl(scratch, sizeof scratch, BT_ASK_S, "remove", mac) != 0)
			fprintf(stderr, "bt: failed to remove unsaved pairing\n");
		if (err) snprintf(err, n, "%s", T(S_BTLINK_PAIR_NOT_SAVED));
		return false;
	}
	fprintf(stderr, "bt: pair %s: paired and trusted\n", mac);
	return true;
}

/* Ask launch.sh's bt_reconnect for a pass now rather than at the end of its
 * twenty seconds, so the published sink follows what this screen just did.
 * A file it polls once a second; see bt_reconnect. */
static void publish_soon(void)
{
	if (bt_usb_enabled()) return; /* BlueALSA's PCM events own the route. */
	int fd = open("/tmp/zyperos_btpass", O_WRONLY | O_CREAT, 0644);

	if (fd >= 0) close(fd);
}

bool bt_connect(const char *mac, char *err, size_t n)
{
	char out[1024];

	if (err && n) err[0] = '\0';
	if (!bt_mac_valid(mac)) { if (err) snprintf(err, n, "%s", T(S_BTLINK_NOT_ADDRESS)); return false; }
	btctl(out, sizeof out, BT_ACT_S, "connect", mac);
	/* And for a few seconds after: `connect` can come back, with Failed or
	 * with nothing, before BlueZ says Connected: yes, and "It did not
	 * connect" then showed over a headset that played a moment later
	 * (1.1.1-rc.1, a Brick). Half a second apart, five seconds at most.
	 * On a USB adapter too: BlueZ's device state is authoritative even if
	 * one of its profiles failed, and only BlueALSA decides whether to
	 * route audio. */
	for (int i = 0; i <= BT_SETTLE_TRIES; i++) {
		if (i) usleep(500 * 1000);
		if (!info_says(mac, "Connected: yes")) continue;
		fprintf(stderr, "bt: connect %s: connected%s\n", mac, i ? " after a wait" : "");
		publish_soon();
		return true;
	}
	log_failed("connect", mac, out);
	if (err) snprintf(err, n, "%s", T(S_BTLINK_NO_CONNECT));
	return false;
}

bool bt_power(bool on)
{
	char out[512];
	return btctl(out, sizeof out, BT_ASK_S, "power", on ? "on" : "off") == 0;
}

/* The stack itself, from the system's script: the chip attached, bluetoothd
 * and bluealsa. A clean start takes about 5 s; the deadline covers the
 * script's three tries with a power cycle between. */
bool bt_up(void)
{
	char out[512];
	char *argv[] = { (char *)BT_SCRIPT, (char *)"start", NULL };

	bool up = spawn_capture(argv, out, sizeof out, 70) == 0 &&
	          access("/sys/class/bluetooth/hci0", F_OK) == 0;

	fprintf(stderr, "bt: the stack %s\n", up ? "is up" : "did not come up");
	return up;
}

void bt_down(void)
{
	char out[512];
	char *argv[] = { (char *)BT_SCRIPT, (char *)"stop", NULL };

	spawn_capture(argv, out, sizeof out, 15);
}

bool bt_disconnect(const char *mac)
{
	char out[512];
	if (!bt_mac_valid(mac)) return false;
	btctl(out, sizeof out, BT_ACT_S, "disconnect", mac);
	publish_soon();
	if (info_says(mac, "Connected: yes")) return false;
	if (bt_usb_enabled()) audio_clear(mac);
	return true;
}

int bt_disconnect_others(const char *keep)
{
	bt_device bonded[BT_MAX];
	int n = bt_bonded(bonded, BT_MAX), i, gone = 0;

	bt_mark_connected_now(bonded, n);
	for (i = 0; i < n; i++)
		if (bonded[i].connected && strcasecmp(bonded[i].mac, keep) &&
		    bt_disconnect(bonded[i].mac))
			gone++;
	return gone;
}

/* BlueZ keeps a cache entry per device beside the bonds, named for the address
 * and holding the friendly name and the A2DP endpoint capabilities. `remove`
 * deletes the bond and leaves this - observed on 5.54; whether that is
 * deliberate is not something I know.
 *
 * It carries no key material, so leaving it cannot let a forgotten headset
 * reconnect. What it does leave is a record on the card that the device was
 * here, with its name and address, and the row is called Forget rather than
 * Unpair. Deleting it costs a slower first reconnect next time - the name is
 * re-fetched and the endpoints renegotiated - and cannot break pairing,
 * because nothing in it is needed to pair. */
static void forget_cache(const char *mac)
{
	DIR *ad;
	struct dirent *a;

	if (!(ad = opendir(BONDS))) return;
	while ((a = readdir(ad))) {
		char path[700];

		if (a->d_name[0] == '.' || !selected_adapter(a->d_name)) continue;
		snprintf(path, sizeof path, "%s/%s/cache/%.17s", BONDS, a->d_name, mac);
		unlink(path);
	}
	closedir(ad);
}


bool bt_forget(const char *mac)
{
	char out[512];

	if (!bt_mac_valid(mac)) return false;
	if (btctl(out, sizeof out, BT_ASK_S, "remove", mac) != 0 && bt_usb_enabled()) return false;
	if (info_says(mac, "Paired: yes")) return false;
	forget_cache(mac);
	if (bt_usb_enabled()) {
		audio_clear(mac);
		if (!usb_action("store")) return false;
	}
	publish_soon();
	return true;
}

bool bt_asoundrc(const char *zyperos_dir, const char *userdata_dir)
{
	char script[512];
	char *argv[6];
	pid_t pid;
	int st;

	if (!zyperos_dir || !*zyperos_dir || !userdata_dir || !*userdata_dir) return false;
	if (snprintf(script, sizeof script, "%s/bt-alsa.sh", zyperos_dir)
	    >= (int)sizeof script)
		return false;

	/* The paths go in as $0 and $1, never pasted into the command, so no path
	 * is ever read as shell. The same reason the rest of this file uses execv
	 * and not popen. */
	argv[0] = (char *)"/bin/sh";
	argv[1] = (char *)"-c";
	argv[2] = (char *)". \"$0\" && USERDATA_PATH=$1 && bt_write_asoundrc";
	argv[3] = script;
	argv[4] = (char *)userdata_dir;
	argv[5] = NULL;

	pid = fork();
	if (pid < 0) return false;
	if (pid == 0) {
		/* Nothing between fork and exec that is not async-signal-safe: the
		 * launcher has threads. stderr stays, so a failure lands in the log. */
		int null = open("/dev/null", O_RDONLY);
		if (null >= 0) { dup2(null, 0); close(null); }
		execv(argv[0], argv);
		_exit(127);
	}
	if (waitpid(pid, &st, 0) != pid) return false;
	return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

bool bt_loop_start(const char *zyperos_dir)
{
	char script[512];
	char *argv[5];
	pid_t pid;
	int st;

	if (!zyperos_dir || !*zyperos_dir) return false;
	if (snprintf(script, sizeof script, "%s/bt-alsa.sh", zyperos_dir) >= (int)sizeof script ||
	    access(script, R_OK) != 0)
		return false;
	argv[0] = (char *)"/bin/sh";
	argv[1] = (char *)"-c";
	argv[2] = (char *)". \"$0\" && command -v bt_reconnect > /dev/null && bt_reconnect";
	argv[3] = script;
	argv[4] = NULL;

	/* Double-forked into a session of its own and never waited on: the
	 * loop runs for as long as the handheld does, past the launcher's own
	 * restarts, as the boot's does. Nothing between fork and exec that is
	 * not async-signal-safe: the launcher has threads. */
	pid = fork();
	if (pid < 0) return false;
	if (pid == 0) {
		if (fork() == 0) {
			int null = open("/dev/null", O_RDWR);

			setsid();
			if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
			execv(argv[0], argv);
			_exit(127);
		}
		_exit(0);
	}
	if (waitpid(pid, &st, 0) != pid) return false;
	fprintf(stderr, "bt: the reconnect loop asked for\n");
	return true;
}

#else   /* not __linux__ */

bool bt_usb_switch(bool on) { (void)on; return false; }
void bt_usb_follow(const char *sink) { (void)sink; }

bt_state bt_status(void) { return BT_NO_ADAPTER; }
int  bt_bonded(bt_device *out, int max) { (void)out; (void)max; return 0; }
int  bt_visible(bt_device *out, int max) { (void)out; (void)max; return 0; }
bool bt_scan(int secs) { (void)secs; return false; }
bool bt_pair(const char *m, char *e, size_t n) { (void)m; if (e && n) e[0] = 0; return false; }
bool bt_connect(const char *m, char *e, size_t n) { (void)m; if (e && n) e[0] = 0; return false; }
int  bt_mark_connected_now(bt_device *l, int n) { (void)l; (void)n; return 0; }
bool bt_power(bool on) { (void)on; return false; }
bool bt_up(void) { return false; }
void bt_down(void) { }
bool bt_disconnect(const char *m) { (void)m; return false; }
int  bt_disconnect_others(const char *k) { (void)k; return 0; }
bool bt_forget(const char *m) { (void)m; return false; }
bool bt_asoundrc(const char *t, const char *d) { (void)t; (void)d; return false; }
bool bt_loop_start(const char *d) { (void)d; return false; }

#endif
