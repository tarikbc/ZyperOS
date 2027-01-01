/* SPDX-License-Identifier: GPL-3.0-only */
#include "usbcable_screen.h"

#include "aout_route.h"
#include "confirmq.h"
#include "db.h"
#include "devmode_screen.h"
#include "platform.h"
#include "quickart_tex.h"
#include "shareview_screen.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "usblink.h"
#include "usbpeer.h"
#include "usbport.h"
#include "usbpower.h"
#include "zyperdraw.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <stdio.h>
#include <string.h>

/* The marks, a color drawing a choice (src/quickart.h) */
static const char *const MARKS[USBCABLE_CHOICES] = {
	[USBCABLE_SHARE] = "share-screen",
	[USBCABLE_CHARGE] = "charge", [USBCABLE_PORTAL] = "globe",
	[USBCABLE_DRIVE] = "stick",   [USBCABLE_DEV] = "ssh",
};

bool g_usb_cable_shot;

static void facts_now(usbcable_facts *f)
{
	usb_power p;

	memset(f, 0, sizeof *f);
	f->computer = plat_usb_peer() == USB_PEER_COMPUTER || g_usb_cable_shot;
	if (!f->computer) return;
	f->handheld = plat_usb_power(&p) && p.known && p.fed == USBPOWER_FED_HANDHELD;
	f->xfer_on = xs_row_value() != NULL;
	f->xfer_cable = xs_row_cable();
	f->sharing = screenshare_uses_usb();
	/* On a port that is a host by default the card goes only to an image
	 * whose usbdrive holds the port after the launcher (usb_xfer_ask) */
	f->drive = plat_usb_port()->host_default ? plat_system_has("usbdrive-hold") : usb_drive_offered();
	f->dev_image = usblink_dev_image();
	f->dev_mode = usblink_developer(db_dev());
	f->dev_answer = usblink_dev_answer();
}

bool usb_cable_here(void)
{
	usbcable_facts f;

	facts_now(&f);
	return usbcable_here(&f);
}

usbcable_choice usb_cable_now(void)
{
	usbcable_facts f;

	facts_now(&f);
	return usbcable_now(&f);
}

bool usb_cable_charges(void)
{
	return !plat_profile()->usb_port.no_charge || plat_usb_port_charges();
}

/* SSH has the cable, its address there yet or not */
static bool ssh_kept(const char *host)
{
	return (host && host[0]) || usbport_kept() || g_dev_port_kept_shot;
}

usbcable_choice usb_cable_face_now(void)
{
	usbcable_facts f;

	facts_now(&f);
	return usbcable_face(&f, usbcable_now(&f), usb_cable_charges(), ssh_kept(dev_ssh_cable_host()));
}

const char *usb_cable_name(usbcable_choice c)
{
	switch (c) {
	case USBCABLE_SHARE:  return T(S_SCREENSHARE_ROW);
	case USBCABLE_PORTAL: return T(S_XFER_MODE_PORTAL);
	case USBCABLE_DRIVE:  return T(S_XFER_TILE_USB_DRIVE);
	case USBCABLE_DEV:    return T(S_XFER_DEV_HEADING);
	case USBCABLE_CHARGE:
	case USBCABLE_CHOICES: break;
	}
	return T(usb_cable_charges() ? S_XFER_MODE_CHARGE : S_MENU_OFF_TITLE);
}

static const char *line_of(usbcable_choice c)
{
	switch (c) {
	case USBCABLE_SHARE:  return T(S_SCREENSHARE_VALUE_ON);
	case USBCABLE_PORTAL: return T(S_XFER_MODE_PORTAL_LINE);
	case USBCABLE_DRIVE:  return T(S_XFER_MODE_DRIVE_LINE);
	case USBCABLE_DEV:    return T(S_XFER_MODE_DEV_LINE);
	case USBCABLE_CHARGE:
	case USBCABLE_CHOICES: break;
	}
	return usb_cable_charges() ? T(S_XFER_MODE_CHARGE_LINE) : "";
}

void usb_cable_draw(app *a, const usbcable_facts *f, const char *ssh, int sel)
{
	usbcable_choice list[USBCABLE_CHOICES];
	menu_row rows[USBCABLE_CHOICES + 1];
	int marks[USBCABLE_CHOICES], n = usbcable_list(f, list), i;
	const usbcable_choice now = usbcable_now(f);
	char line[128];

	if (sel >= n) sel = n - 1;
	for (i = 0; i < n; i++) {
		const bool has_ssh = !f->files_only && ssh && ssh[0];
		const usbcable_choice face = usbcable_face(f, list[i], usb_cable_charges(), ssh_kept(ssh));
		const char *under = list[i] == now ? T(S_XFER_CABLE_NOW) : line_of(list[i]);

		/* A release image's Developer Mode has SSH on the cable while it
		 * only charges: what to type, where the player looks. Under
		 * Developer (SSH) that alone, as in the toast */
		if (list[i] == USBCABLE_CHARGE && now == USBCABLE_CHARGE && has_ssh) {
			snprintf(line, sizeof line, face == USBCABLE_DEV ? "ssh root@%s" : T(S_XFER_SSH_ON), ssh);
			under = line;
		}
		marks[i] = QUICKART_MARK + quickart_at(face == USBCABLE_CHARGE && !usb_cable_charges() ? "cable" : MARKS[face]);
		rows[i] = (menu_row){ usb_cable_name(face), under, true };
	}
	rows[n] = MENU_NOTE(list_hints(T(S_KEYHINT_CLOSE)));
	tiles_show(a, PANEL_LIST, T(S_QUICKRADIO_USB_CABLE), rows, n + 1, marks, n, sel);
#ifdef ZYPEROS_DESK
	/* the row under the cursor, for desk mode's walks */
	desk_note_focus(T(S_QUICKRADIO_USB_CABLE), sel, rows[sel].label);
#endif
}

/* What was chosen, done. True when a screen of its own ran. The tile and the
 * list say which is on, so none of them needs a message of its own. */
static bool done(app *a, usbcable_choice c, const menu_style *over)
{
	const usbcable_choice now = usb_cable_now();

	/* The page over the cable, or the one that is open or behind the shelf */
	if (c == USBCABLE_SHARE) {
		if (!screenshare_uses_usb()) return false;
		if (over) screenshare_open_sheet(a, over);
		else screenshare_row_open(a);
		return true;
	}
	if (c == USBCABLE_PORTAL) {
		xfer_screen_way(a, XFER_WAY_PORTAL);
		return true;
	}
	if (now == USBCABLE_PORTAL) {
		/* The files on their way first; its end lets the link go */
		if (!xs_make_way(a) || !a->running) return true;
	}
	if (c == USBCABLE_DRIVE) {
		usb_drive(a);
		return true;
	}
	/* Charge Only lets the link go, but Developer Mode's (usblink_hold) */
	usblink_hold(c == USBCABLE_DEV);
	return now == USBCABLE_PORTAL;
}

/* Flash Drive takes the card, and SSH with it until the computer ejects it */
static bool ssh_may_end(app *a, const menu_style *over)
{
	char q[512];

	if (!dev_ssh_cable_host()) return true;
	cq_text(CQ_DRIVE_SSH, q, sizeof q);
	return over ? confirm_ask_over(a, CQ_DRIVE_SSH, q, over, NULL) : confirm_ask(a, CQ_DRIVE_SSH, q);
}

bool usb_cable_ask(app *a, const menu_style *over, bool files_only)
{
	usbcable_choice list[USBCABLE_CHOICES], at = USBCABLE_PORTAL;
	bool chosen = false, off = false;
	usbcable_facts f;
	unsigned read_at = 0;
	int lv;
	float k;

	fprintf(stderr, "usb: the cable's list asks\n");
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	/* MENU closes this list and not what it stands on, so it leaves no word
	 * for the screens after it (nor for this list, opened again) */
	g_menu_closing = false;
	lv = panel_open();
	for (;;) {
		int n, i, sel, v;

		plat_input_poll(&a->in);
		ui_sounds_follow();
		if (a->in.quit_requested || !a->running) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			panel_close(a, lv, true);
			if (over && over->on_power) over->on_power(a, NULL);
			else power_off(a);
			off = true;
			break;
		}
		if (menu_leaving(a)) break;
		/* ten times a second: small files, a file system's reads all the same */
		if (!read_at || plat_now_ms() - read_at >= 100u) {
			read_at = plat_now_ms();
			if (!read_at) read_at = 1;
			facts_now(&f);
			f.files_only = files_only;
		}
		/* Unplugged: nothing to choose any more */
		if (!usbcable_here(&f)) break;
		/* The rows as they are now, the cursor on its choice */
		n = usbcable_list(&f, list);
		for (sel = -1, i = 0; i < n; i++)
			if (list[i] == at) sel = i;
		if (sel < 0) at = list[sel = usbcable_start(list, n)];
		v = in_repeat_axis(&a->in, IN_UP, IN_DOWN);
		if (v) {
			moved_sound(a, v < 0 ? IN_UP : IN_DOWN);
			at = list[sel = (sel + v + n) % n];
		}
		if (a->in.pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			if (at != USBCABLE_DRIVE || ssh_may_end(a, over)) { chosen = true; break; }
			/* Cancel: back on the list */
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			if (!a->running) break;
			continue;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		if (over && over->backdrop) {
			over->backdrop(a, NULL, k);
		} else {
			draw_shelf(a);
			ui_scrim_k(a->r, 0, k);
		}
		usb_cable_draw(a, &f, files_only ? NULL : dev_ssh_cable_host(), sel);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	g_menu_closing = false;
	if (off) return true;
	panel_close(a, lv, !a->running);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	fprintf(stderr, "usb: the cable's list: %s\n", !chosen ? "closed, nothing chosen"
	        : at == USBCABLE_PORTAL ? "Web Portal" : at == USBCABLE_DRIVE ? "Flash Drive"
	        : at == USBCABLE_SHARE ? "Share Screen" : at == USBCABLE_DEV ? "Developer" : "Charge Only");
	if (!a->running) return true;
	return chosen && done(a, at, over);
}
