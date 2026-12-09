/* SPDX-License-Identifier: GPL-3.0-or-later */
/* usbdrive's hostport.c on files in a folder: usbrole's request written
 * whole and root's alone, written again, removed, never through a link; and
 * the gadget's "suspended" found where the kernel puts it, under the gadget
 * controller's device (/sys/class/udc/<udc>/device/gadget.N/suspended),
 * whatever N, and unreadable with no gadget bound. Then the R36S's cable
 * pulled out, through those files and drive.c's rule: the controller's
 * state stays "configured" and the bus goes suspended, which ends the drive
 * at that look. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/drive.h"
#include "../src/hostport.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f) { fputs(text, f); fclose(f); }
}

static void get(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");
	size_t k = 0;

	if (f) { k = fread(out, 1, n - 1, f); fclose(f); }
	out[k] = '\0';
}

int main(void)
{
	/* each path room enough for the one it is made from and its name, as
	 * gcc's -Wformat-truncation counts them */
	char base[] = "/tmp/hostport-checkXXXXXX", req[64], tmp[80], p[256], text[64];
	char udcs[64], dev[64], gadget[96], sus[128], state[272];
	struct stat st;
	drv_wait w;

	if (!mkdtemp(base)) { perror("mkdtemp"); return 1; }

	/* 1. The hold */
	snprintf(req, sizeof req, "%s/device", base);
	snprintf(tmp, sizeof tmp, "%s.new", req);
	CHECK(hostport_hold(req, 1234), "the request not written");
	get(req, text, sizeof text);
	CHECK(!strcmp(text, "1234\n"), "the request reads \"%s\", not the id and a line end", text);
	CHECK(stat(req, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 0777) == 0600,
	      "the request is not a regular file of its owner's alone (usbrole drops any other)");
	CHECK(access(tmp, F_OK) != 0, "the request's .new left beside it");
	CHECK(hostport_hold(req, 98765), "written again: refused");
	get(req, text, sizeof text);
	CHECK(!strcmp(text, "98765\n"), "written again, it reads \"%s\"", text);
	CHECK(!hostport_hold(req, 0) && !hostport_hold(req, -5), "a hold for no process written");
	get(req, text, sizeof text);
	CHECK(!strcmp(text, "98765\n"), "a refused hold changed the request (\"%s\")", text);
	/* never through a link put where it writes first */
	snprintf(p, sizeof p, "%s/elsewhere", base);
	put(p, "keep\n");
	CHECK(symlink(p, tmp) == 0, "the link not made");
	CHECK(!hostport_hold(req, 4321), "written through a link at its .new");
	get(p, text, sizeof text);
	CHECK(!strcmp(text, "keep\n"), "the link's file written (\"%s\")", text);
	unlink(tmp);
	hostport_let_go(req);
	CHECK(access(req, F_OK) != 0, "the request still there after it was let go");
	hostport_let_go(req);    /* again: nothing to do, nothing wrong */

	/* 2. The gadget's "suspended", as sysfs lays it out: the controller's
	 * class entry, its device a link to the platform device, the gadget's
	 * device under that from its bind on */
	snprintf(udcs, sizeof udcs, "%s/class-udc", base);
	snprintf(dev, sizeof dev, "%s/ff300000.usb", base);
	mkdir(udcs, 0755);
	mkdir(dev, 0755);
	CHECK(hostport_suspended(udcs, "") == -1 && hostport_suspended(udcs, NULL) == -1, "no controller read as something");
	CHECK(hostport_suspended(udcs, "ff300000.usb") == -1, "a controller that is not there read as something");
	snprintf(p, sizeof p, "%s/ff300000.usb", udcs);
	mkdir(p, 0755);
	snprintf(state, sizeof state, "%s/state", p);
	CHECK(hostport_suspended(udcs, "ff300000.usb") == -1, "a controller with no device read as something");
	snprintf(p, sizeof p, "%s/ff300000.usb/device", udcs);
	CHECK(symlink(dev, p) == 0, "the device link not made");
	snprintf(p, sizeof p, "%s/power", dev);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/gadgetx", dev);
	mkdir(p, 0755);
	CHECK(hostport_suspended(udcs, "ff300000.usb") == -1, "no gadget bound, and the bus read as something");
	snprintf(gadget, sizeof gadget, "%s/gadget.0", dev);
	mkdir(gadget, 0755);
	CHECK(hostport_suspended(udcs, "ff300000.usb") == -1, "a gadget with no attribute read as something");
	snprintf(sus, sizeof sus, "%s/suspended", gadget);
	put(sus, "0\n");
	CHECK(hostport_suspended(udcs, "ff300000.usb") == 0, "an awake bus not read as awake");
	put(sus, "1\n");
	CHECK(hostport_suspended(udcs, "ff300000.usb") == 1, "a suspended bus not read as suspended");
	put(sus, "x\n");
	CHECK(hostport_suspended(udcs, "ff300000.usb") == -1, "a word that is no answer taken as one");
	unlink(sus);
	rmdir(gadget);
	snprintf(gadget, sizeof gadget, "%s/gadget.3", dev);
	mkdir(gadget, 0755);
	snprintf(sus, sizeof sus, "%s/suspended", gadget);
	put(sus, "1\n");
	CHECK(hostport_suspended(udcs, "ff300000.usb") == 1, "gadget.3 (the kernel's next number) not found");

	/* 3. The R36S's cable pulled out, as the files read at each of
	 * usbdrive's looks */
	memset(&w, 0, sizeof w);
	put(sus, "0\n");
	put(state, "not attached\n");
	get(state, text, sizeof text);
	CHECK(drv_wait_bus(&w, hostport_suspended(udcs, "ff300000.usb") == 1, true,
	                   !strcmp(text, "configured\n"), false, 0) == DRV_STAY, "bound, no computer yet: ended");
	put(state, "configured\n");
	get(state, text, sizeof text);
	CHECK(drv_wait_bus(&w, hostport_suspended(udcs, "ff300000.usb") == 1, true,
	                   !strcmp(text, "configured\n"), false, 200) == DRV_STAY, "the computer took it: ended");
	put(sus, "1\n");             /* the cable out: the state stays */
	get(state, text, sizeof text);
	CHECK(drv_wait_bus(&w, hostport_suspended(udcs, "ff300000.usb") == 1, true,
	                   !strcmp(text, "configured\n"), false, 400) == DRV_SUSPENDED,
	      "the cable out (\"configured\", the bus suspended): not ended");

	snprintf(p, sizeof p, "rm -rf '%s'", base);
	if (system(p) != 0) { /* a folder left in /tmp */ }
	if (!fails)
		printf("  ok   hostport: usbrole's request written whole, its owner's alone, written again, never "
		       "through a link, refused with no process, removed; the gadget's \"suspended\" read under the "
		       "controller's device whatever its number, unreadable with no gadget; the R36S's cable out "
		       "(\"configured\" kept, the bus suspended) ends the drive\n");
	return fails != 0;
}
