/* SPDX-License-Identifier: GPL-3.0-only */
/* See bt_menu.h. No SDL, deliberately. */
#include "bt_menu.h"
#include "i18n.h"
#include "keyhints.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

/* Button hints (keyhints.h): up to three of A, Y and X with their words */
static const char *legend(const char *a, const char *y, const char *x)
{
	key_hint h[3];
	int n = 0;

	if (a) h[n++] = (key_hint){ "A", a };
	if (y) h[n++] = (key_hint){ "Y", y };
	if (x) h[n++] = (key_hint){ "X", x };
	return keyhints_legend(h, n);
}

bool bt_pref_now(bool usb, bool done, bool switched)
{
	return usb ? done && switched : !done;
}

const char *bt_menu_footer(const bt_ui *u)
{
	if (!u) return "";
	if (u->note[0]) return u->note;
	/* No adapter means the stack was never started, which only launch.sh can
	 * do and only at boot. A toggle is still worth offering - it saves the
	 * preference - but it must not promise anything for right now. */
	if (u->state == BT_NO_ADAPTER)  return legend(T(S_KEYHINT_TURN_ON_BOOT), NULL, NULL);
	if (u->state == BT_POWERED_OFF) return legend(T(S_KEYHINT_TURN_ON), NULL, NULL);
	if (u->scanning)                return T(S_BTMENU_SEARCHING);
	if (u->n == 0)                  return legend(NULL, T(S_KEYHINT_SEARCH), NULL);
	/* On the toggle row rather than a device. */
	/* Not "turn Bluetooth off": the heading and the row it is under both
	 * say Bluetooth already, and a footer repeating it is noise. */
	if (u->cursor < 0) return legend(T(S_KEYHINT_TURN_OFF), T(S_KEYHINT_SEARCH), NULL);
	if (u->cursor >= u->n) return legend(NULL, T(S_KEYHINT_SEARCH), NULL);
	if (u->dev[u->cursor].connected)
		return legend(T(S_KEYHINT_DISCONNECT), T(S_KEYHINT_SEARCH), T(S_KEYHINT_UNPAIR));
	if (u->dev[u->cursor].bonded)
		return legend(T(S_KEYHINT_CONNECT), T(S_KEYHINT_SEARCH), T(S_KEYHINT_UNPAIR));
	return legend(T(S_KEYHINT_PAIR), T(S_KEYHINT_SEARCH), NULL);
}

int bt_menu_build(const bt_ui *u, menu_row *out, int max, int visible)
{
	int nrows = 0, i;

	if (!u || !out || max < 3) return 0;

	/* The toggle first, the way the Wi-Fi screen leads with its own. Without
	 * it there was no way to turn the radio off at all from the device.
	 *
	 * Live even with no adapter, because it still does something there: it
	 * saves the preference launch.sh reads at the next boot, which is the
	 * only thing that can start the stack. Drawn quiet while the footer said
	 * to press it would have been the screen contradicting itself. */
	out[nrows++] = (menu_row){ "Bluetooth",
	                           u->state == BT_NO_ADAPTER ? T(S_BTMENU_NO_ADAPTER)
	                           : u->state == BT_READY ? T(S_MENU_ON_TITLE) : T(S_MENU_OFF_TITLE),
	                           true };

	for (i = u->top; i < u->n && nrows < max - 2 && i < u->top + visible; i++)
		out[nrows++] = (menu_row){ u->dev[i].name, u->vals[i], true };

	/* A footer says something about the list rather than offering anything,
	 * so it sits under a rule - the same reason and the same shape as the key
	 * legend and the Wi-Fi screen's. */
	out[nrows++] = MENU_RULE;
	out[nrows++] = MENU_NOTE(bt_menu_footer(u));
	return nrows;
}

/* The two lists bt_menu_list holds against each other */
typedef struct { const bt_device *now, *was; } two_lists;

static bool same_device(const void *ctx, int i, int j)
{
	const two_lists *l = ctx;

	return !strcasecmp(l->now[i].mac, l->was[j].mac);
}

int bt_menu_list(bt_ui *u, const bt_device *dev, int n, int sel)
{
	unsigned char id[BT_MAX];
	two_lists l = { dev, u->dev };
	int held = sel > 0 && sel <= u->n ? u->id[sel - 1] : -1;

	if (n > BT_MAX) n = BT_MAX;
	if (n < 0) n = 0;
	menu_ids_keep(id, n, u->id, u->n, same_device, &l);
	memcpy(u->id, id, sizeof id[0] * (size_t)n);
	memcpy(u->dev, dev, sizeof dev[0] * (size_t)n);
	u->n = n;
	return sel > 0 ? menu_sel_held(u->id, n, sel - 1, held) + 1 : sel;
}

int bt_menu_place(bt_ui *u, int sel, int visible)
{
	if (sel > u->n) sel = u->n;
	if (sel < 0) sel = 0;
	u->cursor = sel - 1;
	/* No more of the list off the top than it needs, and none past its end */
	if (u->top > u->n - visible) u->top = u->n - visible;
	if (u->top < 0) u->top = 0;
	if (u->cursor < 0) return 0;
	if (u->cursor < u->top) u->top = u->cursor;
	if (u->cursor >= u->top + visible) u->top = u->cursor - visible + 1;
	return u->cursor - u->top + 1;
}
