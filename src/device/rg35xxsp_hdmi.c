/* SPDX-License-Identifier: GPL-3.0-only */
/* See rg35xxsp_hdmi.h. Included by src/device/rg35xxsp.c, as
 * rg35xxsp_usb.c is, and linked alone by tools/outmode-check.c. */
#include "rg35xxsp_hdmi.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/netlink.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* tools/outmode-check.c points it at a stub tree */
#ifndef RG35XXSP_DRM_SYSFS
#define RG35XXSP_DRM_SYSFS "/sys/class/drm"
#endif
#define DRM_SYSFS RG35XXSP_DRM_SYSFS

bool rg35xxsp_hdmi_uevent_is_hotplug(const char *buf, size_t len)
{
	bool drm = false, hotplug = false;
	size_t i = 0;

	if (!buf || len == 0) return false;
	/* The kernel's own messages start "ACTION@DEVPATH"; udevd's "libudev" */
	if (!memchr(buf, '@', strnlen(buf, len))) return false;
	while (i < len) {
		const char *s = buf + i;
		size_t n = strnlen(s, len - i);

		if (n == sizeof "SUBSYSTEM=drm" - 1 && !memcmp(s, "SUBSYSTEM=drm", n)) drm = true;
		if (n == sizeof "HOTPLUG=1" - 1 && !memcmp(s, "HOTPLUG=1", n)) hotplug = true;
		i += n + 1;
	}
	return drm && hotplug;
}

/* "card1-HDMI-A-1" and the like: a connector is "card<N>-<name>" */
static bool is_connector(const char *name)
{
	if (strncmp(name, "card", 4) != 0) return false;
	name += 4;
	if (*name < '0' || *name > '9') return false;
	while (*name >= '0' && *name <= '9') name++;
	return *name == '-' && name[1] != '\0';
}

bool rg35xxsp_hdmi_open(rg35xxsp_hdmi *h)
{
	DIR *d = opendir(DRM_SYSFS);
	struct dirent *e;
	char card_of_hdmi[16] = "";

	h->hdmi[0] = h->panel[0] = h->card[0] = '\0';
	h->uevent_fd = -1;
	if (!d) return false;
	while ((e = readdir(d))) {
		const char *dash;

		if (!is_connector(e->d_name)) continue;
		dash = strchr(e->d_name, '-');
		if (!strncmp(dash + 1, "HDMI-A-", 7) && !h->hdmi[0]) {
			snprintf(h->hdmi, sizeof h->hdmi, DRM_SYSFS "/%s", e->d_name);
			snprintf(card_of_hdmi, sizeof card_of_hdmi, "%.*s", (int)(dash - e->d_name), e->d_name);
		}
	}
	/* The panel: the other connector on the HDMI port's card (a writeback
	 * connector is never a display) */
	rewinddir(d);
	while (card_of_hdmi[0] && (e = readdir(d))) {
		size_t cn = strlen(card_of_hdmi);
		const char *rest;

		if (!is_connector(e->d_name) || strncmp(e->d_name, card_of_hdmi, cn) || e->d_name[cn] != '-')
			continue;
		rest = e->d_name + cn + 1;
		if (!strncmp(rest, "HDMI-A-", 7) || !strncmp(rest, "Writeback-", 10)) continue;
		if (!h->panel[0]) snprintf(h->panel, sizeof h->panel, DRM_SYSFS "/%s", e->d_name);
	}
	closedir(d);
	if (!h->hdmi[0] || !h->panel[0]) {
		fprintf(stderr, "hdmi: no HDMI and panel pair under " DRM_SYSFS "\n");
		return false;
	}
	snprintf(h->card, sizeof h->card, "/dev/dri/%s", card_of_hdmi);
	{
		struct sockaddr_nl a;
		int fd = socket(AF_NETLINK, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC,
		                NETLINK_KOBJECT_UEVENT);

		memset(&a, 0, sizeof a);
		a.nl_family = AF_NETLINK;
		a.nl_groups = 1;            /* the kernel's uevents, not udevd's */
		if (fd >= 0 && bind(fd, (struct sockaddr *)&a, sizeof a) == 0) {
			h->uevent_fd = fd;
		} else {
			fprintf(stderr, "hdmi: no uevent socket (%s): a TV plugged in is "
			        "seen at the next start only\n", strerror(errno));
			if (fd >= 0) close(fd);
		}
	}
	fprintf(stderr, "hdmi: %s, panel %s\n", h->hdmi, h->panel[0] ? h->panel : "none");
	return true;
}

/* A connector's status file: "connected", "disconnected" or "unknown" */
static bool status_is(const char *dir, const char *want)
{
	char path[352], s[24] = "";
	FILE *f;

	if (!dir[0]) return false;
	snprintf(path, sizeof path, "%s/status", dir);
	if (!(f = fopen(path, "r"))) return false;
	if (!fgets(s, sizeof s, f)) s[0] = '\0';
	fclose(f);
	s[strcspn(s, "\n")] = '\0';
	return !strcmp(s, want);
}

bool rg35xxsp_hdmi_tv_plugged(const rg35xxsp_hdmi *h) { return status_is(h->hdmi, "connected"); }
bool rg35xxsp_hdmi_panel_off(const rg35xxsp_hdmi *h) { return status_is(h->panel, "disconnected"); }

bool rg35xxsp_hdmi_hotplug_seen(rg35xxsp_hdmi *h)
{
	char buf[4096];
	bool seen = false;
	ssize_t n;

	while (h->uevent_fd >= 0 && (n = recv(h->uevent_fd, buf, sizeof buf, 0)) > 0)
		if (rg35xxsp_hdmi_uevent_is_hotplug(buf, (size_t)n)) seen = true;
	return seen;
}
