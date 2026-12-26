/* The Wi-Fi screen's state and its row building, with no SDL and no renderer.
 *
 * Split from main.c so `make check` can ask what the menu contains for a given
 * state - the requirement the menus rest on. The half that needs a screen
 * (wifi_key, wifi_screen) stays in main.c; this half is answerable offline.
 */
#ifndef ZYPEROS_WIFI_MENU_H
#define ZYPEROS_WIFI_MENU_H

#include "menu.h"
#include "wifi.h"

typedef struct {
	wifi_net nets[WIFI_MAX_NETS];
	char     vals[WIFI_MAX_NETS][96];
	int      n;
	/* Which network each row is, kept from one list to the next by its
	 * name (menu_ids_keep), and the built rows' (menu_style's ids): the
	 * switch 0, optional band picker 255, then the networks' */
	unsigned char id[WIFI_MAX_NETS];
	/* Switch, band, networks, rule, phone notice and status. */
	unsigned char row_id[WIFI_MAX_NETS + 5];
	unsigned char sound[WIFI_MAX_NETS + 5];
	menu_choice choices[WIFI_MAX_NETS + 5];
	const char *band_names[3];
	bool     dual;       /* this radio offers both 2.4 and 5 GHz */
	int      band;       /* requested for the next join, not the current link */
	bool     on;
	bool     scanning;   /* a scan is running; the list is provisional */
	bool     scanned;    /* a scan has finished at least once this visit */
	bool     connected;  /* the last labeling found a connection */
	long     look_next;  /* when to look for one again (time(), seconds) */
	/* The internet comes through a phone on the USB cable, Wi-Fi joined or
	 * not (net_via_phone): the page says so, as it costs mobile data. Asked
	 * each frame, for a phone that comes or goes with the page open; NULL is
	 * no */
	bool   (*via_phone)(void);
} wifi_ui;

/* Signal as a word. dBm is the honest number and it is also jargon; the list is
 * sorted strongest first anyway, so the word only has to separate "this will
 * work" from "this will not".
 *
 * The -72 boundary is NOT validated. Measured throughput exists at two points
 * only - unusable at -73, fine at -58 - and the cliff is somewhere in that 15
 * dB. Left where it is rather than moved on a hunch. */
const char *wifi_strength(int dbm);

/* A network not heard on the band chosen, in `out`. The longest of the ten
 * languages needs 104 bytes; the check reads each. */
#define WIFI_SAID_MAX 160
void wifi_not_seen(int band, char *out, size_t cap);

void wifi_label(wifi_ui *w);
/* Network index for a menu row, or -1 for controls and footers. */
int wifi_net_index(const wifi_ui *w, int row);
void wifi_step_band(wifi_ui *w, int row, int dir);
void wifi_begin_scan(wifi_ui *w);
/* Whether the list is to be labeled again now: at once when look_next is 0
 * (a scan's results, or the network changed), and once a second while
 * nothing shows as connected */
bool wifi_look_due(const wifi_ui *w, long now);
int wifi_frame(void *ctx, menu_row *rows, int max, const char **heading);
/* `n` networks in the list's place, each that was in it keeping its id */
void wifi_list(wifi_ui *w, const wifi_net *nets, int n);
/* Fills `rows` and names the screen. The heading is a function of the same
 * state the rows are, so it is produced here rather than being handed to the
 * runner separately and then having to be kept in step with what is below it. */
int  wifi_build(void *ctx, menu_row *rows, int max, const char **heading);

#endif
