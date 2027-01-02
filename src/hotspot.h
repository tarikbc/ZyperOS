/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HOTSPOT_H
#define ZYPEROS_HOTSPOT_H

#include <stdbool.h>

/* Wi-Fi File Transfer's hotspot: when the handheld is on no network, its
 * radio (a USB Wi-Fi adapter on the Pixel 2, the XR829 chip on the Brick)
 * becomes an access point for as long as the transfer screen is open, and a
 * phone joins it by the QR code on the screen.
 *
 *   hostapd       the access point, WPA2 with a password made each time
 *                 (plastron's, over nl80211)
 *   udhcpd        an address for each phone in CAPTIVE_ADDR's /24, the
 *                 handheld as its router and its DNS (busybox's)
 *   this file     the DNS: every name is the handheld, so a phone's internet
 *                 check reaches hare, which answers with the transfer page,
 *                 and the phone opens it in its sign-in sheet (captive.h)
 *
 * The supplicant is stopped for it and comes back as it was when the screen
 * closes, so the Wi-Fi the player had is the Wi-Fi they get back. Between
 * the two the platform has the radio on with no supplicant
 * (plat_wifi_radio_on: the Brick's chip goes off with its Wi-Fi).
 *
 * Like wifi.c, a client of programs the system already has, started with
 * fork/execv and never through a shell. On the host build every call fails
 * quietly and hotspot_available is false. Its end is a program beside the
 * launcher (hotend.h). */

typedef enum {
	HOTSPOT_OFF,
	HOTSPOT_STARTING,   /* the Wi-Fi off, the radio on, hostapd bringing the access
	                     * point up (hotspot_step says which) */
	HOTSPOT_UP,         /* phones can join */
	HOTSPOT_FAILED      /* it did not come up; hotspot_stop cleans up */
} hotspot_state;

/* A radio is here (plat_has_wifi: an adapter in, or a chip on the board,
 * on or off) and the system has hostapd. Two stats, no fork: safe to
 * ask every time a menu is built. */
bool hotspot_available(void);

/* Begins it, and waits on nothing: the supplicant's stop is started (a
 * child), and hotspot_poll takes on each step as the one before ends - the
 * radio, then the name, password and QR text, the configurations and
 * hostapd, then hostapd's ENABLED. A frame's work, a wpa_cli's answer at most,
 * so the screen that asked draws on (its loading bar, hotspot_step). A turn
 * of Wi-Fi's that is under way, the last hotspot's end too, comes first. False
 * when it could not even begin. The name, password and QR text are empty
 * until the radio is on (hotspot_step past HOTSPOT_STEP_RADIO), the caller's
 * at once for hotspot_start_named. */
bool hotspot_start(void);

/* True if the hotspot took this request for when it gives back the radio. */
bool hotspot_restore_wifi(bool on);
/* A hotspot under a name and password of the caller's: two handhelds' own in a
 * game (src/zypernet/launcher/device.c) and Share Games' (src/share_screen.c), whose joiner
 * makes the same password. No phone joins it to open a page, so there
 * is no DNS. In all else as hotspot_start: udhcpd, and the supplicant stopped
 * and brought back by hotspot_stop. False for a name of none or over 32 bytes, or a password
 * under WPA2's 8 or over the 15 this file keeps. */
bool hotspot_start_named(const char *ssid, const char *pass);

/* A network that FAILED because its adapter went away (a plug with a bad
 * contact, a chip whose driver began again), for a match that waits for it
 * (src/zypernet/launcher/ways.h): the same one again, name, password and address,
 * STARTING until an adapter is there and UP as at first. It waits for that one
 * with no end of its own. False for every other failure: those end it. */
bool hotspot_return(void);

/* Every frame while the screen is open: moves the start along, answers the
 * DNS questions waiting, and notices hostapd or the adapter going away.
 * Bounded work. */
hotspot_state hotspot_poll(void);
/* Last state, without driving a start or touching the adapter. */
hotspot_state hotspot_now(void);

/* While it starts, the step it is on, and in `ms` how long it has been on
 * it: for a screen's loading bar, a third a step (xfer_screen.c). The
 * supplicant going off (only when it ran), the radio coming on, and hostapd
 * until it says ENABLED (START_MS at most). */
enum { HOTSPOT_STEP_WIFI, HOTSPOT_STEP_RADIO, HOTSPOT_STEP_AP };
int hotspot_step(unsigned *ms);

/* Everything off, and the supplicant back if it was running before. Blocks
 * while it comes back (wifi_up), a second or two, and in a start cut short
 * for the step under way to end first. Safe to call in any state. */
void hotspot_stop(void);
/* At the launcher's start, the same for one that died with a hotspot up: what
 * it left running ended, and the Wi-Fi it had found back (hotend.h). Nothing
 * waited for. */
void hotspot_left(void);

/* What the screen shows. Empty strings until hotspot_start has run. */
const char *hotspot_ssid(void);
const char *hotspot_password(void);
const char *hotspot_qr_text(void);    /* the WIFI: form (captive_wifi_qr) */
const char *hotspot_addr(void);       /* CAPTIVE_ADDR */

/* Take the phone at `ip` off the network, for it to join again by itself. A
 * phone asks whether a network has the internet as it joins one, and our
 * answer to that can have changed (src/zypernet/web.c). */
void hotspot_again(const char *ip);

/* Phones joined, by hostapd's count, or -1 until it has answered. */
int hotspot_phones(void);

#endif
