/* SPDX-License-Identifier: GPL-3.0-only */
/* The phone's DHCP client (src/phoneclient.h), on a folder of stand-ins for
 * /proc, /sys/class/net and /var/run, with a stand-in for udhcpc that writes
 * its pid and stays: one client for each plug, the one before a replug ended,
 * another program's pid left alone, and the kernel's settings written. */
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/phoneclient.h"
#include "../src/rmtree.h"

static int failed;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failed++; } } while (0)

/* gone-links is tools/gone-links-check.sh's: here only that it is asked */
static int asked, renames, rename_result;
int spawn_capture(char *const argv[], char *out, size_t cap, int timeout_s)
{
	(void)out; (void)cap; (void)timeout_s;
	asked += strstr(argv[1], "gone-links") != NULL;
	if (strcmp(argv[1], "link")) return 0;
	renames++;
	return rename_result;
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f) { perror(path); exit(1); }
	fputs(text, f);
	fclose(f);
}

static bool is(const char *path, const char *text)
{
	char buf[256] = "";
	FILE *f = fopen(path, "r");

	if (!f) return false;
	buf[fread(buf, 1, sizeof buf - 1, f)] = '\0';
	fclose(f);
	return !strcmp(buf, text);
}

/* The stand-in's pid, once it has written its file whole (its last: the
 * comm file); 0 when it never does */
static int client(const char *file)
{
	struct timespec t = { 0, 10 * 1000 * 1000 };
	int i, pid = 0;

	for (i = 0; i < 1500; i++) {
		char comm[64];
		FILE *f = fopen(file, "r");

		if (f) {
			if (fscanf(f, "%d", &pid) != 1) pid = 0;
			fclose(f);
			snprintf(comm, sizeof comm, "proc/%d/comm", pid);
			if (pid && is(comm, "udhcpc\n")) return pid;
		}
		nanosleep(&t, NULL);
	}
	return 0;
}

/* The stand-in has written `text`, a line for each renewal asked of it */
static bool renewed(const char *text)
{
	struct timespec t = { 0, 10 * 1000 * 1000 };
	int i;

	for (i = 0; i < 1500 && !is("renews", text); i++) nanosleep(&t, NULL);
	return is("renews", text);
}

/* Ended: init has it as its child, so its pid goes soon after the signal */
static bool ended(int pid)
{
	struct timespec t = { 0, 10 * 1000 * 1000 };
	int i;

	for (i = 0; i < 1500; i++) {
		if (kill(pid, 0) != 0) return true;
		nanosleep(&t, NULL);
	}
	return false;
}

int main(void)
{
	const char *tmp = getenv("TMPDIR");
	char dir[512], text[64], path[64];
	int first, second, other;

	snprintf(dir, sizeof dir, "%s/phoneclient-check.XXXXXX", tmp && tmp[0] ? tmp : "/tmp");
	if (!mkdtemp(dir) || chdir(dir) != 0) { perror(dir); return 1; }
	mkdir("run", 0755); mkdir("proc", 0755); mkdir("net", 0755); mkdir("net/phone0", 0755);
	mkdir("proc/sys", 0755); mkdir("proc/sys/net", 0755);
	mkdir("proc/sys/net/ipv4", 0755); mkdir("proc/sys/net/ipv4/conf", 0755);
	mkdir("proc/sys/net/ipv4/conf/phone0", 0755);
	put("proc/sys/net/ipv4/conf/phone0/ignore_routes_with_linkdown", "0\n");
	/* -p's file is the argument after it; the comm file last. The wait is
	 * the shell's own, so the signal ends it at once */
	put("udhcpc", "#!/bin/sh\necho \"$*\" > args\nwhile [ \"$1\" != -p ]; do shift; done\n"
	              "mkdir -p proc/$$\necho $$ > \"$2\"\necho udhcpc > proc/$$/comm\n"
	              "trap 'kill $s; exit 0' TERM\ntrap 'echo renew >> renews' USR1\nsleep 60 &\n"
	              "s=$!\nwhile kill -0 $s 2> /dev/null; do wait $s; done\n");
	chmod("udhcpc", 0755);

	/* A kernel with no IPv6 has no file to write, and that is no fault */
	phoneclient_prepare("phone0");
	CHECK(is("proc/sys/net/ipv4/conf/phone0/ignore_routes_with_linkdown", "1\n"),
	      "a route with no carrier still counts");

	put("net/phone0/ifindex", "7\n");
	phoneclient_follow("phone0");
	first = client("run/udhcpc.phone0.7.pid");
	CHECK(first > 0, "no client for the phone's network");
	CHECK(is("args", "-i phone0 -S -t 10 -T 3 -b -p run/udhcpc.phone0.7.pid\n"), "the client's arguments");
	put("args", "");
	phoneclient_follow("phone0");
	CHECK(is("args", "") && kill(first, 0) == 0, "a second client beside the first");

	/* The phone shares no more and keeps its interface: its name servers go
	 * once, and its link's return asks for the lease again, once */
	CHECK(!phoneclient_linked(), "a link with no carrier file taken for up");
	put("net/phone0/carrier", "1\n");
	CHECK(phoneclient_linked(), "a link that is up not seen");
	put("resolv.conf", "nameserver 192.168.42.129 # phone0\n");
	put("renews", "");
	asked = 0;
	phoneclient_follow("phone0");
	renewed("renew\n");
	CHECK(asked == 0, "the name server of a link that is up taken out");
	put("net/phone0/carrier", "0\n");
	phoneclient_follow("phone0");
	CHECK(asked == 1 && !phoneclient_linked(), "the name server of a link that went down left");
	put("resolv.conf", "");
	phoneclient_follow("phone0");
	CHECK(asked == 1 && kill(first, 0) == 0, "asked again, or the client ended with the link");
	put("net/phone0/carrier", "1\n");
	phoneclient_follow("phone0");
	phoneclient_follow("phone0");
	CHECK(renewed("renew\nrenew\n"), "the lease not asked for again when the link came back");
	asked = 0;

	/* The name first: without it the interface is not used */
	CHECK(phoneclient_name("phone0") && renames == 0, "a phone's name given again");
	CHECK(phoneclient_name("usb1") && renames == 1, "a new interface not named");
	rename_result = 1;
	CHECK(!phoneclient_name("usb1"), "an interface with another name taken for the phone's");

	/* A quick replug: the same name, another index, the old client alive */
	put("net/phone0/ifindex", "8\n");
	phoneclient_follow("phone0");
	second = client("run/udhcpc.phone0.8.pid");
	CHECK(second > 0 && second != first, "no client for the phone plugged in again");
	CHECK(first > 0 && ended(first), "the client from before the replug still there");
	CHECK(access("run/udhcpc.phone0.7.pid", F_OK) != 0, "its pid file still there");

	/* Wi-Fi's client is not the phone's */
	put("run/udhcpc.wlan0.pid", "1\n");
	put("resolv.conf", "nameserver 192.168.42.129 # phone0\n");
	phoneclient_gone();
	CHECK(second > 0 && ended(second), "the client still there after the phone went");
	CHECK(access("run/udhcpc.wlan0.pid", F_OK) == 0, "Wi-Fi's pid file taken away");
	CHECK(asked == 1, "the phone's name server not taken out");
	put("resolv.conf", "nameserver 192.168.1.1 # wlan0\n");
	phoneclient_gone();
	CHECK(asked == 1, "Wi-Fi's name server asked about");

	/* A pid file left behind, its number another program's by now */
	if ((other = fork()) == 0) { pause(); _exit(0); }
	snprintf(text, sizeof text, "%d\n", other);
	put("run/udhcpc.phone0.9.pid", text);
	snprintf(path, sizeof path, "proc/%d", other);
	mkdir(path, 0755);
	snprintf(path, sizeof path, "proc/%d/comm", other);
	put(path, "diatom\n");
	put("net/phone0/ifindex", "9\n");
	phoneclient_follow("phone0");
	{
		int i, now = 0;
		struct timespec t = { 0, 10 * 1000 * 1000 };

		for (i = 0; i < 1500 && (now == 0 || now == other); i++) {
			now = client("run/udhcpc.phone0.9.pid");
			nanosleep(&t, NULL);
		}
		CHECK(now > 0 && now != other, "another program's pid taken for the client");
	}
	CHECK(waitpid(other, NULL, WNOHANG) == 0, "another program ended");
	kill(other, SIGKILL);
	waitpid(other, NULL, 0);
	phoneclient_gone();

	/* No interface, no client */
	unlink("net/phone0/ifindex");
	put("args", "");
	phoneclient_follow("phone0");
	CHECK(is("args", ""), "a client for an interface that is gone");

	if (chdir("/") == 0 && !rm_tree(dir)) printf("phoneclient-check: %s left\n", dir);
	if (failed) { printf("phoneclient-check: %d failed\n", failed); return 1; }
	printf("phoneclient-check: all passed\n");
	return 0;
}
