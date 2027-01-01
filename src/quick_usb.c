/* SPDX-License-Identifier: GPL-3.0-only */
/* The USB tile. A port's role and the means of changing its supply are
 * separate facts. Only usbrole controls the hardware. */
#include "quick_usb.h"

#include "aout_route.h"
#include "platform.h"
#include "ds/tiles.h"
#include "quickart_tex.h"
#include "uisound.h"
#include "usbcable_screen.h"
#include "usbport.h"
#include "wifinow.h"
#include "zyperdraw.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <string.h>

usbpower_control usb_accessories_read(usb_power *p)
{
	const usb_port *port = plat_usb_port();

	memset(p, 0, sizeof *p);
	if (plat_usb_radio_only() || !plat_usb_power(p) || !p->known || plat_usb_internal_radio()) return USBPOWER_UNSPECIFIED;
	if (port->host_demand) return USBPOWER_MANUAL;
	/* A device-first port used the plug question before usbrole reported
	 * capabilities. Some default hosts override their profile at boot. */
	if (!port->host_default) return USBPOWER_PIN;
	return p->control;
}

static bool explain(app *a, str_id why, const menu_style *over)
{
	result_message_over(a, T(S_SYSMENU_USB_ACCESSORIES), T(why), over, NULL);
	return false;
}

bool usb_accessories_set(app *a, bool on, const menu_style *over)
{
	usb_power p;

	if (usb_accessories_read(&p) != USBPOWER_MANUAL) return false;
	/* An Off while the role is still device cancels a pending demand
	 * (the USB gadget may still be unbinding). */
	if (on && p.host) return true;
	if (xs_row_value()) return explain(a, S_QUICKUSB_STOP, over);
	if (!on && p.host && !usbport_free()) {
		char question[512];
		cq_text(CQ_USB_OFF, question, sizeof question);
		if (!confirm_ask_over(a, CQ_USB_OFF, question, over, NULL)) return false;
		/* A different device or a cable may have arrived during the prompt. */
		if (usb_accessories_read(&p) != USBPOWER_MANUAL || !p.host || xs_row_value()) return false;
	}
	if (usbport_kept() || usbport_held() || usb_cable_here() ||
	    (on && plat_usb_port()->host_demand && p.vbus != 0) ||
	    !plat_usb_host_demand(on))
		return explain(a, S_QUICKUSB_BLOCKED, over);
	return true;
}

static void quick_usb_state(app *a, quick_where where, quick_state *out)
{
	/* The service writes a state file. Sample it at the cadence of
	 * power_follow, never at the frame rate. A press always reads afresh. */
	static unsigned at;
	static str_id line;
	static bool lit;
	unsigned now = plat_now_ms();

	out->line = xs_row_value();
	if (out->line) { out->phase = QUICK_ON; return; }
	if (plat_usb_radio_only()) {
		quick_tile_wifi.state(a, where, out);
		return;
	}
	if (!at || now - at >= 200u) {
		usb_power p;
		usbpower_control mode = usb_accessories_read(&p);

		at = now ? now : 1;
		lit = p.host;
		if (usb_cable_here()) { line = S_QUICKRADIO_USB_CABLE; lit = true; }
		else if (mode == USBPOWER_MANUAL) line = p.host ? S_QUICKUSB_ON : S_QUICKUSB_OFF;
		else if (mode == USBPOWER_FIXED) line = S_QUICKUSB_FIXED;
		else if (mode == USBPOWER_PIN) line = g_usb_auto ? S_SYSMENU_USB_AUTO : S_SYSMENU_USB_ASK;
		else line = plat_usb_internal_radio() ? S_QUICKUSB_BUILTIN : S_COUNT;
	}
	out->line = line == S_COUNT ? NULL : T(line);
	out->phase = lit ? QUICK_ON : QUICK_OFF;
}

typedef enum { ROOT, FILES, POLICY, CONNECT } usb_page;
typedef enum { POWER, FIXED, ASK_AUTO, ASK, AUTO, TRANSFER, RADIO, WIFI, CABLE, WAIT } usb_action;
typedef struct {
	const char *title;
	menu_row rows[3];
	int marks[2], n;
	usb_action actions[2];
	bool host, occupied, radio;
} usb_list;

static void add(usb_list *l, usb_action action, str_id name, const char *line, const char *art)
{
	int i = l->n++;
	l->actions[i] = action;
	l->rows[i] = (menu_row){ T(name), line, action != FIXED };
	l->marks[i] = QUICKART_MARK + quickart_at(art);
	if (action == FIXED) l->marks[i] |= DS_LIST_DISABLED;
	if (action == POWER)
		l->marks[i] |= l->host ? DS_LIST_ON : DS_LIST_OFF;
	if (action == ASK_AUTO || action == TRANSFER || action == WIFI || action == CABLE)
		l->marks[i] |= DS_LIST_CHEVRON;
}

/* Shared by the live USB menu and the pictures of its two main pages. */
static void transfer_choices(usb_list *l, usb_page page, usbpower_control mode, bool host_default, const char *live)
{
	l->title = T(S_AUDIO_USB);
	if (page == ROOT) {
		if (mode == USBPOWER_MANUAL)
			add(l, POWER, S_SYSMENU_USB_ACCESSORIES, T(l->host ? S_QUICKUSB_POWER_ON :
			    host_default ? S_QUICKUSB_UNPLUG_PC : S_QUICKUSB_POWER_OFF), "stick");
		if (mode == USBPOWER_FIXED)
			add(l, FIXED, S_SYSMENU_USB_ACCESSORIES, T(S_QUICKUSB_FIXED), "stick");
		if (mode == USBPOWER_PIN)
			add(l, ASK_AUTO, S_SYSMENU_USB_ACCESSORIES, T(g_usb_auto ? S_SYSMENU_USB_AUTO : S_SYSMENU_USB_ASK), "stick");
		/* A USB radio already occupies the port. Never offer to switch
		 * that bus to a computer underneath the radio. */
		if (live || !l->occupied || !l->radio) {
			add(l, TRANSFER, S_QUICKRADIO_TRANSFER, live ? live : T(S_QUICKUSB_WAYS), "transfer");
			return;
		}
	} else l->title = T(S_QUICKRADIO_TRANSFER);
	add(l, WIFI, S_SYSMENU_XFER_WIFI, l->radio ? T(S_QUICKUSB_ADDRESS) :
	    T(mode == USBPOWER_MANUAL && !l->host ? S_EMPTYHOME_USB_ACCESSORIES_FIRST : S_EMPTYHOME_PLUG_ADAPTER_FIRST),
	    "transfer");
	if (page == FILES)
		add(l, CABLE, S_QUICKRADIO_USB_CABLE, T(l->occupied ? S_QUICKUSB_UNPLUG : S_QUICKUSB_CONNECT), "cable");
}

static void choices(usb_list *l, usb_page page)
{
	usb_power p;
	usbpower_control mode = usb_accessories_read(&p);
	const char *live = xs_row_value();

	*l = (usb_list){ .host = p.host, .occupied = !usbport_free(), .radio = plat_has_wifi() };
	if (plat_usb_radio_only()) {
		const bool on = wifi_turn_now(NULL) == WIFI_TURN_ON;

		l->title = T(S_MENU_WIFI);
		add(l, RADIO, S_MENU_WIFI, T(on ? S_MENU_ON_TITLE : S_MENU_OFF_TITLE), "wifi-3");
		l->marks[0] |= on ? DS_LIST_ON : DS_LIST_OFF;
		add(l, WIFI, S_SYSMENU_XFER_WIFI, live ? live : T(l->radio ? S_QUICKUSB_ADDRESS : S_MENU_NEEDS_WIFI), "transfer");
		return;
	}
	if (page == CONNECT) {
		l->title = T(S_QUICKRADIO_USB_CABLE);
		if (plat_usb_port()->host_demand && !p.known)
			add(l, WAIT, S_SYSMENU_USB_ACCESSORIES, T(S_QUICKUSB_BLOCKED), "stick");
		else if (l->host)
			add(l, WAIT, S_SYSMENU_USB_ACCESSORIES, T(S_QUICKRADIO_TURNING_OFF), "stick");
		else
			add(l, WAIT, S_QUICKUSB_CONNECT, T(S_XFER_CABLE_A_TO_C), "cable");
		return;
	}
	if (page == POLICY) {
		l->title = T(S_SYSMENU_USB_ACCESSORIES);
		add(l, ASK, S_SYSMENU_USB_ASK, g_usb_auto ? NULL : T(S_XFER_CABLE_NOW), "stick");
		add(l, AUTO, S_SYSMENU_USB_AUTO, g_usb_auto ? T(S_XFER_CABLE_NOW) : NULL, "cable");
		return;
	}
	transfer_choices(l, page, mode, plat_usb_port()->host_default, live);
}

static void show_choices(app *a, usb_list *l, int sel)
{
	l->rows[l->n] = MENU_NOTE(list_hints(T(S_KEYHINT_CLOSE)));
	tiles_show(a, PANEL_LIST, l->title, l->rows, l->n + 1, l->marks, l->n, sel);
}

/* A picture's port, independent of the computer taking it. */
void quick_usb_preview(app *a, const char *pose)
{
	if (!strcmp(pose, "stop") || !strcmp(pose, "blocked")) {
		result_preview(a, T(S_SYSMENU_USB_ACCESSORIES), T(!strcmp(pose, "stop") ? S_QUICKUSB_STOP : S_QUICKUSB_BLOCKED));
		return;
	}
	usb_list l = { .host = !strcmp(pose, "power-on"), .occupied = !strcmp(pose, "unplug"), .radio = true };
	const bool files = l.occupied || !strcmp(pose, "files");
	const usbpower_control mode = !strcmp(pose, "fixed") ? USBPOWER_FIXED : USBPOWER_MANUAL;

	transfer_choices(&l, files ? FILES : ROOT, mode, !strcmp(pose, "pc"), NULL);
	show_choices(a, &l, files || mode == USBPOWER_FIXED ? 1 : 0);
}

/* Only acted on after the sheet closes. Leave a live transfer's transport
 * alone. A cable on a default host needs the transfer page's device hold. */
static int way;

static void quick_usb_after(app *a, quick_where where)
{
	(void)where;
	if (way < 0 || xs_row_value()) xfer_screen(a);
	else if (way == 1 && !usbport_free())
		result_message(a, T(S_QUICKRADIO_USB_CABLE), T(S_QUICKUSB_UNPLUG));
	else if (way == 0 && !plat_has_wifi())
		result_message(a, T(S_SYSMENU_XFER_WIFI), T(S_EMPTYHOME_PLUG_ADAPTER_FIRST));
	else xfer_screen_way(a, way);
}

static quick_result cable_list(app *a)
{
	return usb_cable_ask(a, quick_over(), true) ? QUICK_PAGE : QUICK_PANEL;
}

static quick_result quick_usb_press(app *a, quick_where where)
{
	const menu_style *over = quick_over();
	quick_result result = QUICK_PANEL;
	usb_list l;
	usb_page page = ROOT;
	usb_action at = POWER;
	int lv, sel = 0;
	bool computer = false, toggle = false;
	unsigned read_at = 0;
	float k;

	if (usb_cable_here()) return cable_list(a);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	g_menu_closing = false;
	lv = panel_open();
	for (;;) {
		int v, first;
		bool accept;
		plat_input_poll(&a->in);
		ui_sounds_follow();
		if (a->in.quit_requested || !a->running) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			panel_close(a, lv, true);
			over->on_power(a, NULL);
			return QUICK_PAGE;
		}
		if (menu_leaving(a)) {
			if (page == ROOT || g_menu_closing) break;
			at = page == CONNECT ? CABLE : page == POLICY ? ASK_AUTO : TRANSFER;
			page = page == CONNECT ? FILES : ROOT;
			read_at = 0;
		}
		accept = a->in.pressed[IN_ACCEPT];
		if (!read_at || accept || plat_now_ms() - read_at >= 100u) {
			bool prior = read_at != 0, was = prior && l.host;

			if (usb_cable_here()) { computer = true; break; }
			choices(&l, page);
			read_at = plat_now_ms();
			if (!read_at) read_at = 1;
			first = l.actions[0] == FIXED;
			sel = l.n == 2 && l.actions[1] == at ? 1 : first;
			/* Never apply a press to a row that has just changed. */
			if (!prior || l.actions[sel] != at || (at == POWER && was != l.host)) accept = false;
			at = l.actions[sel];
		}
		v = in_repeat_axis(&a->in, IN_UP, IN_DOWN);
		if (v && l.n == 2 && l.actions[0] != FIXED) {
			moved_sound(a, v < 0 ? IN_UP : IN_DOWN);
			sel = 1 - sel;
			at = l.actions[sel];
		}
		if (accept) {
			usb_power p;
			uisound_play(DS_SOUND_ACCEPT);
			read_at = 0;
			switch (at) {
			case POWER:
				/* Stay on this row while usbrole reports the new power state. */
				usb_accessories_set(a, !l.host, over);
				break;
			case ASK_AUTO: page = POLICY; at = g_usb_auto ? AUTO : ASK; break;
			case ASK: case AUTO:
				if (usb_accessories_read(&p) == USBPOWER_PIN && g_usb_auto != (at == AUTO)) {
					usb_auto_save(at == AUTO);
					if (g_usb_auto) usb_auto_message(a);
				}
				goto out;
			case TRANSFER: {
				char ip[64];
				if (xs_row_value()) { way = -1; result = QUICK_LEAVE; goto out; }
				if (l.occupied && plat_phone_link(false, NULL, 0, ip, sizeof ip) && ip[0]) {
					way = 2; result = QUICK_LEAVE; goto out;
				}
				page = FILES; at = WIFI;
				break;
			}
			case RADIO: toggle = true; goto out;
			case WIFI:
				if (xs_row_value()) { way = -1; result = QUICK_LEAVE; goto out; }
				if (!l.radio) {
					result_message_over(a, l.rows[sel].label, l.rows[sel].value, over, NULL);
					break;
				}
				way = 0; result = QUICK_LEAVE; goto out;
			case CABLE:
				if (l.occupied) {
					result_message_over(a, l.rows[sel].label, T(S_QUICKUSB_UNPLUG), over, NULL);
					break;
				}
				if (usb_accessories_read(&p) == USBPOWER_MANUAL) {
					if ((p.host || plat_usb_port()->host_demand) && !usb_accessories_set(a, false, over)) break;
				} else if (plat_usb_port()->host_demand) {
					explain(a, S_QUICKUSB_BLOCKED, over);
					break;
				}
				if (plat_usb_port()->host_default) { way = 1; result = QUICK_LEAVE; goto out; }
				page = CONNECT; at = WAIT;
				break;
			case WAIT: case FIXED: goto out;
			}
			continue;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		over->backdrop(a, NULL, k);
		show_choices(a, &l, sel);
#ifdef ZYPEROS_DESK
		desk_note_focus(l.title, sel, l.rows[sel].label);
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
out:
	g_menu_closing = false;
	panel_close(a, lv, !a->running);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	if (!a->running) return QUICK_PAGE;
	if (toggle) return quick_tile_wifi.press(a, where);
	return computer ? cable_list(a) : result;
}

static bool usb_has(app *a, quick_where where)
{
	(void)a;
	return where == QUICK_AT_HOME;
}

/* No Details shortcut. Every transfer goes through the transport choice. */
static const quick_tile quick_tile_usb = {
	.id = QUICK_TRANSFER, .kind = QUICK_KIND_ACTION, .name = S_AUDIO_USB, .mark = "cable",
	.says = (const str_id[]){ S_XFER_ROW_ON, S_XFER_ROW_RECEIVING, S_XFER_ROW_SENDING, S_XFER_ROW_CLOSING,
	                          S_QUICKRADIO_USB_CABLE, S_QUICKUSB_ON, S_QUICKUSB_OFF, S_QUICKUSB_FIXED,
	                          S_QUICKUSB_BUILTIN, S_SYSMENU_USB_AUTO, S_SYSMENU_USB_ASK, S_COUNT },
	.has = usb_has, .state = quick_usb_state, .press = quick_usb_press, .after = quick_usb_after,
};

/* Reuse Wi-Fi's state, switch and confirmation, with the same file
 * transfer handler as on boards that also have a data socket. */
const quick_tile *quick_connection_tile(void)
{
	static quick_tile wireless;

	if (!plat_usb_radio_only()) return &quick_tile_usb;
	if (!wireless.has) {
		wireless = quick_tile_usb;
		wireless.name = quick_tile_wifi.name;
		wireless.mark = quick_tile_wifi.mark;
		wireless.ask = quick_tile_wifi.ask;
		wireless.confirmed = quick_tile_wifi.confirmed;
		wireless.slides_w = quick_tile_wifi.slides_w;
	}
	return &wireless;
}
