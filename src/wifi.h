/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_WIFI_H
#define ZYPEROS_WIFI_H

#include <stdbool.h>
#include <stddef.h>

/* WiFi, over the stock wpa_supplicant.
 *
 * ZyperOS ships no supplicant and no DHCP client of its own. The device has
 * wpa_supplicant, wpa_cli, udhcpc and iw already, procd supervises the
 * supplicant, and /usr/share/udhcpc/default.script already knows how to put
 * an address on an interface. All of that is firmware, and the whole of this
 * file is talking to it rather than replacing it -- the same position taken
 * on volume and brightness, and for the same reason.
 *
 * Everything here is a no-op returning failure on the host build. The shelf
 * has to keep running under `make native` with no radio anywhere near it.
 */

#define WIFI_SSID_MAX  33     /* 32 octets plus the terminator */
#define WIFI_BSSID_MAX 18     /* "aa:bb:cc:dd:ee:ff" plus the terminator */
#define WIFI_MAX_NETS  24

enum { WIFI_AUTO = 0, WIFI_24 = 1, WIFI_5 = 2, WIFI_6 = 4 };
int wifi_band(int mhz);
/* Station frequencies that the supplicant reports for this radio. */
bool wifi_freq_list(const char *caps, int band, char *out, size_t cap);
bool wifi_dual_band(void);
/* The bands of a network's freq_list ("5180 5240"), as wpa_cli prints it. 0
 * for no limit: "0", "FAIL" or nothing. */
int wifi_list_bands(const char *freqs);

typedef struct {
	char ssid[WIFI_SSID_MAX];
	/* The radio heard ("02:1a:11:f0:7f:2a"): the strongest one of the
	 * network's in the Wi-Fi screen's list, the one row's own in
	 * wifi_scan_take_named's. "" when the scan gave none that is one. */
	char bssid[WIFI_BSSID_MAX];
	int  signal;              /* dBm, less negative is stronger */
	int  mhz;                 /* frequency of this BSSID, 0 if unknown */
	int  bands;               /* bands heard with matching security */
	int  only;                /* a saved network's band, 0 for any */
	bool secured;             /* needs a passphrase */
	bool known;               /* already saved in wpa_supplicant.conf */
} wifi_net;

typedef enum {
	WIFI_OFF,                 /* the supplicant is not running */
	WIFI_IDLE,                /* running, not associated */
	WIFI_CONNECTING,
	WIFI_CONNECTED
} wifi_state;

/* Start or stop the stock service. `wifi_up` is idempotent and waits for the
 * control socket, so a caller can treat it as "make wifi usable". */
bool wifi_up(void);
void wifi_down(void);
/* wifi_down without the wait, for a screen that draws on while it happens
 * (the hotspot's start, hotspot.h): the service's stop started as a child,
 * its pid for spawn_ended, or -1 when it could not be started. The stop
 * takes up to two seconds, its own script's wait for the supplicant to go. */
long wifi_down_begin(void);
/* The radio on or off without waiting for it, for the FN switch's Wi-Fi Off
 * (src/fnswitch.h): the service's start or stop as a program of its own
 * (spawn_detached), and only when the supplicant is not already as asked,
 * so a radio that is on keeps its network. The status corner and the Wi-Fi
 * screen see it come and go as they always do. */
void wifi_turn(bool on);

/* Trigger a scan and read the results, strongest first, one entry per SSID.
 * Returns the count, or -1 if the supplicant is not reachable. Hidden
 * networks are dropped: without an SSID there is nothing to show or select. */
int wifi_scan(wifi_net *out, int max);

/* The networks the supplicant already holds, with no scan and no radio time.
 * Instant, so a screen can show something while a scan runs. `signal` is 0 and
 * meaningless: a saved network is not necessarily in range. */
int wifi_known(wifi_net *out, int max);

/* A scan the caller does not wait for. A full scan takes several seconds by
 * design - the weak networks arrive last, and cutting it short drops exactly
 * the ones somebody is looking for - so this splits the waiting out.
 *
 *   wifi_scan_start()  kick it off; false if the supplicant is not answering
 *   wifi_scan_poll()   0 running, 1 results ready, -1 failed or inactive.
 *                      Safe every frame. Reads pending control events.
 *   wifi_scan_cancel() release the subscription on leaving the screen
 *   wifi_scan_take()   fill the array from the results poll reported ready
 *
 * wifi_scan() above is these three with the waiting put back in. */
bool wifi_scan_start(void);
void wifi_scan_cancel(void);
int  wifi_scan_poll(void);
/* The supplicant's events for the network joined, for as long as a screen
 * shows it. wifi_watch_changed() is one recv that never waits, so it is for
 * every frame: true when the network came, went or roamed since the last
 * call, and wifi_association() is then worth its fork. */
void wifi_watch_start(void);
void wifi_watch_stop(void);
bool wifi_watch_changed(void);
int  wifi_scan_take(wifi_net *out, int max);
/* The same results, only the networks whose name starts with `prefix`, and
 * one row per radio (BSSID), strongest first: the Link Cable's hosts
 * (src/link.h), where two radios under one name are two handhelds that
 * share a name, never one network's two access points. `known` is not
 * read (no fork of wpa_cli for it). */
int  wifi_scan_take_named(const char *prefix, wifi_net *out, int max);

/* A scan_results block as wpa_cli prints it (a header line, then bssid,
 * frequency, signal, flags and SSID a line, tab-separated) read into
 * `out`, strongest first; their count. With no `prefix` (NULL), the Wi-Fi
 * screen's list: one row per network name, its signal and radio the
 * strongest's, and those in `known` (`nknown` names) marked known. With a
 * `prefix`, wifi_scan_take_named's rows. Hidden networks are dropped.
 * Destroys `buf`. Pure, and on every build, so a check reads it on any
 * machine. */
int  wifi_scan_parse(char *buf, char known[][WIFI_SSID_MAX], int nknown,
                     const char *prefix, wifi_net *out, int max);
/* `s` is a radio's address as wpa_cli prints one: six pairs of hex digits
 * with colons between */
bool wifi_bssid_ok(const char *s);

/* The supplicant on its way back to a network after a drop, by its own
 * state: associating or handshaking, joined with no address yet, or
 * scanning (or just dropped) while its last scan hears a network it holds
 * and has not turned off (a list_networks row with no [DISABLED] or
 * [TEMP-DISABLED]: a network turned off for a wrong key is no way back).
 * Away from every network it holds, or with none: false, so nothing waits
 * on a rejoin that cannot come. `status` is wpa_cli status, `scan` its
 * scan_results and `nets` its list_networks. Destroys `scan` and `nets`.
 * `limit` gives the bands a network id is kept to (0 any; NULL: none is),
 * and is asked only of one that the scan hears: heard on the other band
 * alone, it is no way back. Pure, and on every build, for the check. */
typedef int (*wifi_limit_fn)(const char *id);
bool wifi_rejoin_parse(const char *status, char *scan, char *nets, wifi_limit_fn limit);
/* The same, asked of the supplicant: three wpa_cli forks, and one more for
 * each saved network heard, so a caller on a
 * per-frame path keeps its own clock. False with no supplicant. */
bool wifi_rejoining(void);

/* Associate, and on success write the credential to wpa_supplicant.conf and
 * take a DHCP lease. `psk` may be NULL or empty for an open network. Blocking,
 * with an internal timeout. */
bool wifi_connect(const char *ssid, const char *psk);
/* WIFI_AUTO clears a previous limit. An explicit band is saved for this
 * network only after the station is on that band and has an address. */
bool wifi_join_network(const wifi_net *net, const char *psk, int band);

/* Current state. `ssid` and `ip` may be NULL. */
wifi_state wifi_status(char *ssid, int ssid_cap, char *ip, int ip_cap);
/* Read frequency and SSID in the same STATUS response. */
wifi_state wifi_association(char *ssid, int cap, int *mhz);

/* What `wpa_cli signal_poll` answers for the network joined ("RSSI=-56",
 * LINKSPEED and the rest; src/status.c reads it), into `out`. False when the
 * supplicant does not answer. A fork, like wifi_status: a caller on a
 * per-frame path keeps its own clock (see the shelf's status_signal). */
bool wifi_signal_poll(char *out, int cap);

/* Drop a saved network and forget its credential. */
bool wifi_forget(const char *ssid);
/* A network another handheld has, saved here as its wpa_supplicant.conf
 * wrote it (Sync's Wi-Fi Networks and Accounts, src/syncgroups.h): `psk`
 * in its quotes or as hex, "" for an open one. Enabled for later, never
 * joined now. False for one saved already, or when the supplicant says no. */
bool wifi_remember(const char *ssid, const char *key_mgmt, const char *psk);

/* A network joined for a while and never saved: the Game Boy's Link Cable
 * joins the other handheld's own network for a game's time (src/link.h).
 *
 *   wifi_join_temp(ssid, bssid, psk)
 *                               the supplicant up if it was not, the network
 *                               added and selected, nothing written to
 *                               wpa_supplicant.conf; false if it could not
 *                               even ask. `bssid` ("" or NULL for any) holds
 *                               the join to that one radio (the network
 *                               block's own `bssid`), so of two hosts under
 *                               one name it is the one chosen, never the one
 *                               the supplicant would pick; false for one
 *                               that is no address. Some forks of wpa_cli,
 *                               no wait.
 *   wifi_join_temp_poll(ip, n)  1 once it is joined and has an address in
 *                               `ip` (the system's DHCP client asks for a
 *                               lease as it joins: wifi.c's wifi_status),
 *                               0 not yet, -1 when no join is asked. A fork
 *                               of wpa_cli: a caller keeps its own clock.
 *   wifi_join_temp_end()        the network removed, every saved one enabled
 *                               again and joined as the supplicant picks
 *                               (a lease for it as it joins), and the
 *                               supplicant down if it was down before. Some
 *                               forks; the lease comes after.
 *
 * No-ops returning failure on the host build. */
bool wifi_join_temp(const char *ssid, const char *bssid, const char *psk);
int  wifi_join_temp_poll(char *ip, int n);
void wifi_join_temp_end(void);

#endif
