/* SPDX-License-Identifier: GPL-3.0-only */
/* The USB cable's network on the TrimUI Brick and the Smart Pro (which runs
 * the Brick's system): usb0 up with its address and the computer's DHCP
 * server when the launcher binds the link, and down again when it lets the
 * link go. brick.c's Linux half includes this file, after its CABLE_ADDR
 * and CABLE_PEER; tools/cableway-check.sh includes it too, with folders and
 * programs of its own.
 *
 * plastron's usbgadget sets usb0 up (its own address, cableid.h) and starts
 * udhcpd at boot,
 * but the kernel registers NCM's usb0 only at the gadget's first bind
 * (f_ncm.c's ncm_bind calls gether_register_netdev), and a release image
 * binds nothing at boot: its ifconfig and its udhcpd both failed, with no
 * usb0 yet. Bound later for File Transfer, usb0 came up down, with no
 * address and no DHCP server. A netdev that is down has no carrier to read
 * (the kernel's carrier file answers EINVAL), so plat_cable_link said no
 * computer for as long as the cable was in, and NCM told the computer the
 * network was disconnected (ncm_notify sends is_open, which only usb0 going
 * up sets): the cable could not carry a file, whatever the screen said. The
 * Pixel 2 had the same on its release image and brings usb0 up the same way
 * (pixel2.c's cable_netdev_up); this is that, with the Brick's own tools
 * (busybox's ifconfig, as usbgadget uses). The Link Cable's joiner takes
 * usb0 down while it joins (brick.c's plat_cable_join). */
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef __linux__
#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#endif

#include "cableid.h"
#include "linksteps.h"
#include "spawn.h"

/* The folders and programs, the check's own in tools/cableway-check.sh */
#ifndef CABLENET_NET
#define CABLENET_NET      "/sys/class/net"
#endif
#ifndef CABLENET_PROC
#define CABLENET_PROC     "/proc"
#endif
#ifndef CABLENET_IFCONFIG
#define CABLENET_IFCONFIG "/sbin/ifconfig"
#endif
#ifndef CABLENET_UDHCPD
#define CABLENET_UDHCPD   "/usr/sbin/udhcpd"
#endif
/* The cable's udhcpd is the one started on this file, as usbgadget starts
 * it: it gives the computer CABLE_PEER (the hotspot's runs on its own).
 * tools/cableid writes it at boot (cableid.h). */
#ifndef CABLENET_CONF
#define CABLENET_CONF     CABLEID_UDHCPD_CONF
#endif
/* usbgadget's netmask for CABLE_ADDR: the link's two ends */
#define CABLENET_MASK     CABLEID_MASK

static bool cn_read(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	buf[0] = '\0';
	if (fd < 0) return false;
	got = read(fd, buf, n - 1);
	close(fd);
	buf[got > 0 ? got : 0] = '\0';
	return got > 0;
}

/* usb0 is registered (the gadget was bound once since the start) */
static bool cn_there(void)
{
	return access(CABLENET_NET "/usb0", F_OK) == 0;
}

/* usb0 is there and up (IFF_UP) */
static bool cn_up(void)
{
	char buf[32];

	return cn_read(CABLENET_NET "/usb0/flags", buf, sizeof buf) && (strtoul(buf, NULL, 16) & 1);
}

/* The check's stand-in for usb0's IPv4 address (cablenet_test_addr) */
static bool (*cn_addr_test)(void);

#ifdef CABLENET_CHECK
static void cablenet_test_addr(bool (*has)(void)) { cn_addr_test = has; }
#endif

/* usb0 has an IPv4 address */
static bool cn_has_addr(void)
{
	if (cn_addr_test) return cn_addr_test();
#ifdef __linux__
	{
		struct ifreq ifr;
		int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
		bool has;

		if (fd < 0) return false;
		memset(&ifr, 0, sizeof ifr);
		snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "usb0");
		ifr.ifr_addr.sa_family = AF_INET;
		has = ioctl(fd, SIOCGIFADDR, &ifr) == 0;
		close(fd);
		return has;
	}
#else
	return false;
#endif
}

/* Whether cablenet_up has work: usb0 there, and down or with no address.
 * Two small reads, for the main thread (the work is the network thread's).
 * No usb0 yet is no work: the bind that registers it ends in after_bind. */
static bool cablenet_missing(void)
{
	if (!cn_there()) return false;
	return !cn_up() || !cn_has_addr();
}

/* The cable's udhcpd: a udhcpd whose last argument is CABLENET_CONF. Its
 * process id, 0 for none, -1 when the process list cannot be read. */
static pid_t cn_dhcpd_pid(void)
{
	DIR *d = opendir(CABLENET_PROC);
	struct dirent *e;
	pid_t found = 0;

	if (!d) return -1;
	while (!found && (e = readdir(d))) {
		char path[600], comm[32], cmd[256];
		int fd;
		ssize_t got;

		if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "%s/%s/comm", CABLENET_PROC, e->d_name);
		if (!cn_read(path, comm, sizeof comm) || strcmp(comm, "udhcpd\n")) continue;
		/* its arguments, each ended by a 0: the last one names the file */
		snprintf(path, sizeof path, "%s/%s/cmdline", CABLENET_PROC, e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		got = read(fd, cmd, sizeof cmd - 1);
		close(fd);
		if (got <= 0) continue;
		cmd[got] = '\0';
		while (got > 0 && cmd[got - 1] == '\0') got--;
		while (got > 0 && cmd[got - 1] != '\0') got--;
		if (!strcmp(cmd + got, CABLENET_CONF)) found = (pid_t)atoi(e->d_name);
	}
	closedir(d);
	return found;
}

/* usb0 up, with CABLE_ADDR and the computer's udhcpd, as usbgadget does at
 * boot when the gadget is bound then. Only what is missing is done: an
 * address already there is left alone. */
static void cn_net_up(void)
{
	if (!cn_there()) return;
	if (!cn_up()) {
		char *argv[] = { CABLENET_IFCONFIG, "usb0", "up", NULL };

		fprintf(stderr, "usb: usb0 was down, up (%d)\n", spawn_capture(argv, NULL, 0, 3));
	}
	if (!cn_has_addr()) {
		char addr[16];
		char *argv[] = { CABLENET_IFCONFIG, "usb0", addr, "netmask", CABLENET_MASK, NULL };

		snprintf(addr, sizeof addr, "%s", CABLE_ADDR);
		fprintf(stderr, "usb: usb0 had no address, %s (%d)\n", CABLE_ADDR, spawn_capture(argv, NULL, 0, 3));
	}
	if (cn_dhcpd_pid() == 0 && access(CABLENET_CONF, R_OK) == 0) {
		char *argv[] = { CABLENET_UDHCPD, CABLENET_CONF, NULL };

		fprintf(stderr, "usb: udhcpd started for the cable (%d)\n", spawn_capture(argv, NULL, 0, 3));
	}
}

/* The cable's network undone when the link is let go (the screen closed,
 * Charge Only, the cable out): usb0 down and the cable's udhcpd stopped.
 * usb0 stays registered after its first bind, so without this the next
 * plug's probe, which binds the gadget to tell a computer from a charger
 * (brick.c's plat_usb_peer), found it up with udhcpd answering: the
 * handheld reachable before the player answered. Down, the gadget's network
 * queues no receive at all (u_ether's gether_connect starts it only for a
 * running netdev), so nothing the computer sends reaches the handheld. The
 * address stays on usb0, down: nothing reaches it there. */
static void cn_net_down(void)
{
	pid_t pid;

	if (!cn_there()) return;
	if (cn_up()) {
		char *argv[] = { CABLENET_IFCONFIG, "usb0", "down", NULL };

		fprintf(stderr, "usb: usb0 down, the link let go: nothing on the handheld reachable over the cable (%d)\n",
		        spawn_capture(argv, NULL, 0, 3));
	}
	if ((pid = cn_dhcpd_pid()) > 0 && kill(pid, SIGTERM) == 0)
		fprintf(stderr, "usb: the cable's udhcpd stopped with the link (%d)\n", (int)pid);
}

/* The work off the main thread: ifconfig and udhcpd are programs
 * (spawn_capture, up to 3 s each). A thread that takes each ask once; asks
 * while it works are one more turn, not one each, and of up and down the
 * last asked wins. */
enum { CN_UP = 1, CN_DOWN = 2 };
static pthread_mutex_t cn_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  cn_cv = PTHREAD_COND_INITIALIZER;
static unsigned        cn_asked;
static bool            cn_thread, cn_working;

static void *cn_run(void *arg)
{
	(void)arg;
	pthread_mutex_lock(&cn_mx);
	for (;;) {
		unsigned what;

		while (!cn_asked) pthread_cond_wait(&cn_cv, &cn_mx);
		what = cn_asked;
		cn_asked = 0;
		cn_working = true;
		pthread_mutex_unlock(&cn_mx);
		if (what & CN_DOWN) cn_net_down();
		if (what & CN_UP) cn_net_up();
		pthread_mutex_lock(&cn_mx);
		cn_working = false;
	}
	return NULL;
}

static void cablenet_ask(unsigned what)
{
	pthread_mutex_lock(&cn_mx);
	if (!cn_thread) {
		pthread_t t;

		cn_thread = pthread_create(&t, NULL, cn_run, NULL) == 0;
		if (cn_thread) pthread_detach(t);
	}
	/* up or down, the last asked: the other one not done after it */
	if (what & CN_DOWN) cn_asked &= ~(unsigned)CN_UP;
	if (what & CN_UP) cn_asked &= ~(unsigned)CN_DOWN;
	cn_asked |= what;
	pthread_cond_signal(&cn_cv);
	pthread_mutex_unlock(&cn_mx);
	if (!cn_thread) {                        /* no thread: here, as before */
		if (what & CN_DOWN) cn_net_down();
		if (what & CN_UP) cn_net_up();
	}
}

#ifdef CABLENET_CHECK
/* Nothing asked and nothing on its way */
static bool cablenet_idle(void)
{
	bool idle;

	pthread_mutex_lock(&cn_mx);
	idle = !cn_asked && !cn_working;
	pthread_mutex_unlock(&cn_mx);
	return idle;
}
#endif

/* The computer answers at its address over the cable: a complete entry on
 * usb0 in the neighbour table */
static bool cablenet_peer_known(void)
{
	char buf[2048];

	return cn_read(CABLENET_PROC "/net/arp", buf, sizeof buf) && link_arp_complete(buf, "usb0", NULL, 0);
}

/* An empty datagram to the computer's address (the discard port), which
 * makes the kernel ask for it by ARP: a computer that took its address
 * answers, whatever its firewall says (the Pixel 2's plat_cable_sense) */
static void cablenet_nudge(void)
{
#ifdef __linux__
	struct sockaddr_in to;
	int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);

	if (fd < 0) return;
	memset(&to, 0, sizeof to);
	to.sin_family = AF_INET;
	to.sin_port = htons(9);
	inet_pton(AF_INET, CABLE_PEER, &to.sin_addr);
	setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, "usb0", 5);
	if (sendto(fd, "", 0, MSG_DONTWAIT, (struct sockaddr *)&to, sizeof to) < 0) { }
	close(fd);
#endif
}
