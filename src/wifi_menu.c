/* The Wi-Fi screen, minus the screen.
 *
 * State and row building only. This file must never include SDL: a build
 * function has to be callable with no renderer and no device, and
 * tools/menu-check.c links it directly to prove it. If that stops being true
 * the menu design has failed and should be reopened rather than the
 * requirement quietly dropped.
 *
 * The half that needs a screen - wifi_key, wifi_screen - stays in main.c.
 */
#include "wifi_menu.h"
#include "keyhints.h"
#include "i18n.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* Signal as a word. dBm is the honest number and it is also jargon; the list
 * is sorted strongest first anyway, so the word only has to separate "this
 * will work" from "this will not". */
const char *wifi_strength(int dbm)
{
	if (dbm >= -60) return T(S_WIFIMENU_STRONG);
	if (dbm >= -72) return T(S_WIFIMENU_GOOD);
	return T(S_WIFIMENU_WEAK);
}

void wifi_not_seen(int band, char *out, size_t cap)
{
	/* A no-break space: the number stays on its unit's line */
	snprintf(out, cap, T(S_WIFIMENU_NOT_SEEN), band == WIFI_24 ? "2.4\u00a0GHz" : "5\u00a0GHz");
}

/* The right-hand column for every row, rebuilt whenever the list changes.
 *
 * "connected" outranks "saved": after a successful connect the list was redrawn
 * saying only that the network was known, which is what it said before the
 * connect too, so the screen gave no sign anything had happened. */
void wifi_label(wifi_ui *w)
{
	char cur[WIFI_SSID_MAX];
	int i, mhz;

	if (wifi_association(cur, sizeof cur, &mhz) != WIFI_CONNECTED) cur[0] = '\0';
	w->connected = cur[0] != '\0';
	for (i = 0; i < w->n; i++) {
		/* The signal, and what the network is to us */
		bool joined = cur[0] && !strcmp(cur, w->nets[i].ssid);
		const char *fmt = joined
		                  ? T(S_WIFIMENU_SIGNAL_CONNECTED)
		                  : w->nets[i].known ? T(S_WIFIMENU_SIGNAL_SAVED)
		                  : w->nets[i].secured ? "%s" : T(S_WIFIMENU_SIGNAL_OPEN);

		/* A saved network listed before the scan has no signal reading, and
		 * printing "weak" for one that has simply not been heard from yet
		 * would be a measurement we do not have. */
		if (!w->nets[i].signal && w->nets[i].known && (!joined || !wifi_band(mhz)))
			snprintf(w->vals[i], sizeof w->vals[i], "%s",
			         joined ? T(S_BTLINK_CONNECTED) : T(S_WIFIMENU_SAVED));
		else {
			const wifi_net *net = &w->nets[i];
			int b = joined ? wifi_band(mhz) : net->only ? net->only : net->bands;
			const char *band = b == WIFI_24 ? "2.4 GHz" : b == WIFI_5 ? "5 GHz" :
			                   b == WIFI_6 ? "6 GHz" : b == (WIFI_24 | WIFI_5) ? "2.4/5 GHz" :
			                   b == (WIFI_24 | WIFI_5 | WIFI_6) ? "2.4/5/6 GHz" :
			                   b == (WIFI_5 | WIFI_6) ? "5/6 GHz" : b == (WIFI_24 | WIFI_6) ? "2.4/6 GHz" : "";
			char label[64], kept[32];
			/* Kept to a band by the picker: the row says so, or a
			 * network heard on the other looks as if it should join */
			if (*band && !joined && net->only) {
				snprintf(kept, sizeof kept, T(S_WIFIMENU_ONLY), band);
				band = kept;
			}
			snprintf(label, sizeof label, fmt, *band ? band : wifi_strength(net->signal));
			if (*band && !joined && !net->known && net->secured)
				snprintf(w->vals[i], sizeof w->vals[i], "%s  %s", band, wifi_strength(net->signal));
			else
				snprintf(w->vals[i], sizeof w->vals[i], "%s", label);
		}
	}
}

static bool band_row(const wifi_ui *w)
{
	return w->on && w->dual;
}

int wifi_net_index(const wifi_ui *w, int row)
{
	int i = row - (band_row(w) ? 2 : 1);
	return i >= 0 && i < w->n ? i : -1;
}

static int band_index(int band)
{
	return band == WIFI_24 ? 1 : band == WIFI_5 ? 2 : 0;
}

void wifi_step_band(wifi_ui *w, int row, int dir)
{
	static const int modes[] = { WIFI_AUTO, WIFI_24, WIFI_5 };

	if (!band_row(w) || row != 1) return;
	w->band = modes[menu_step_index(3, band_index(w->band), dir, true)];
}

/* The two lists wifi_list holds against each other */
typedef struct { const wifi_net *now, *was; } two_lists;

static bool same_net(const void *ctx, int i, int j)
{
	const two_lists *l = ctx;

	return !strcmp(l->now[i].ssid, l->was[j].ssid);
}

void wifi_list(wifi_ui *w, const wifi_net *nets, int n)
{
	unsigned char id[WIFI_MAX_NETS];
	two_lists l = { nets, w->nets };

	if (n > WIFI_MAX_NETS) n = WIFI_MAX_NETS;
	if (n < 0) n = 0;
	menu_ids_keep(id, n, w->id, w->n, same_net, &l);
	memcpy(w->id, id, sizeof id[0] * (size_t)n);
	memcpy(w->nets, nets, sizeof nets[0] * (size_t)n);
	w->n = n;
}

/* Start a scan and show what we already know while it runs.
 *
 * Entering this screen used to stand still behind a "Scanning..." panel for up
 * to nine seconds, because a scan settles slowly on purpose. The saved networks
 * need no scan at all - the supplicant is holding them - so they go up
 * immediately and the scan fills in around them. */
void wifi_begin_scan(wifi_ui *w)
{
	wifi_net saved[WIFI_MAX_NETS];

	w->scanned = false;
	w->dual = wifi_dual_band();
	if (!w->dual) w->band = WIFI_AUTO;
	wifi_list(w, saved, wifi_known(saved, WIFI_MAX_NETS));
	wifi_label(w);
	wifi_watch_start();
	w->scanning = wifi_scan_start();
}

bool wifi_look_due(const wifi_ui *w, long now)
{
	if (!w->on || w->scanning) return false;
	return !w->look_next || (!w->connected && now >= w->look_next);
}

/* The live screen advances the radio. Row building itself only reads
 * the supplied state, including a scan that is still in progress. */
int wifi_frame(void *ctx, menu_row *rows, int max, const char **heading)
{
	wifi_ui *w = ctx;

	/* A failed scan leaves the saved list intact. */
	int scan = w->scanning ? wifi_scan_poll() : 0;
	if (scan < 0) w->scanning = false;
	if (scan == 1) {
		wifi_net heard[WIFI_MAX_NETS];
		int got = wifi_scan_take(heard, WIFI_MAX_NETS);

		w->scanning = false;
		w->scanned = true;
		if (got >= 0) wifi_list(w, heard, got);
		w->look_next = 0;
	}

	/* A saved network can rejoin after the scan, and its address comes a
	 * few seconds later: looked for once a second until it has one. Then
	 * only when the supplicant says it changed (a drop, a roam to the other
	 * band): each look forks wpa_cli out of the launcher. */
	if (wifi_watch_changed()) w->look_next = 0;
	if (wifi_look_due(w, (long)time(NULL))) {
		w->look_next = (long)time(NULL) + 1;
		wifi_label(w);
	}
	return wifi_build(ctx, rows, max, heading);
}

int wifi_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	wifi_ui *w = ctx;
	int nrows = 0, i;
	bool any_saved = false;
	bool phone = w->via_phone && w->via_phone();
	int footer = phone ? 3 : 2; /* rule, optional phone notice, status */

	*heading = T(S_MENU_WIFI);
	if (max <= footer) return 0;

	/* The switch is row 0, so the state of the radio is the first thing read
	 * and the first thing reachable. */
	rows[nrows++] = (menu_row){ T(S_MENU_WIFI), w->on ? T(S_MENU_ON_TITLE) : T(S_MENU_OFF_TITLE), true };
	memset(w->row_id, 0, sizeof w->row_id);
	w->sound[1] = 0;
	w->choices[1] = (menu_choice){ 0 };
	if (band_row(w) && nrows < max - footer) {
		/* menu_ids_keep uses the lowest free ids. Even two full network
		 * lists (old and new) leave 255 free for this fixed control. */
		w->row_id[nrows] = 255;
		w->sound[nrows] = MENU_SND_RING;
		w->band_names[0] = T(S_SLOTS_AUTO);
		w->band_names[1] = "2.4 GHz";
		w->band_names[2] = "5 GHz";
		int cur = band_index(w->band);
		w->choices[nrows] = (menu_choice){ .n = 3, .cur = (unsigned char)cur, .labels = w->band_names };
		rows[nrows++] = (menu_row){ T(S_WIFIMENU_BAND), w->band_names[cur], true };
	}
	for (i = 0; i < w->n && nrows < max - footer; i++) {
		w->row_id[nrows] = w->id[i];
		rows[nrows++] = (menu_row){ w->nets[i].ssid, w->vals[i], true };
	}

	/* These are footers, not list items - they say something about the list
	 * rather than offering anything - so they sit under a rule like the key
	 * legend does. The way out to the internet first, when it is not Wi-Fi. */
	rows[nrows++] = MENU_RULE;
	if (phone) rows[nrows++] = MENU_NOTE(T(S_XFER_PHONE_ONLINE));
	if (!w->on) {
		rows[nrows++] = MENU_NOTE(T(S_WIFIMENU_TURN_ON));
		return nrows;
	}
	if (w->n == 0 && !w->scanning) {
		rows[nrows++] = MENU_NOTE(T(S_WIFIMENU_NONE_FOUND));
		return nrows;
	}
	for (i = 0; i < w->n; i++)
		if (w->nets[i].known) { any_saved = true; break; }
	/* What is happening, then what you can do. The footer is the honest place
	 * for progress: it is already outside the list, and swapping its text
	 * means the screen never has to put a modal in front of you. */
	rows[nrows++] = w->scanning
	              ? MENU_NOTE(T(S_WIFIMENU_SCANNING))
	              : MENU_NOTE(any_saved
	                          ? keyhints_legend((key_hint[]){ { "Y", T(S_KEYHINT_RESCAN) },
	                                                          { "X", T(S_KEYHINT_FORGET) } }, 2)
	                          : keyhints_legend((key_hint[]){ { "Y", T(S_KEYHINT_RESCAN) } }, 1));
	return nrows;
}

