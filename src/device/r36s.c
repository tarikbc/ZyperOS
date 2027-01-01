/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36S: the GKD Pixel 2's device file (src/device/pixel2.c), whose RK3326,
 * RK817, Panfrost and DRM handover it shares, with what tells the two apart
 * (docs/devices/r36s.md, "The hardware"):
 *
 * - its folder on the card, .userdata/r36s;
 * - its keys and its two sticks, its profile's table (src/device/
 *   r36s_input.h): the A cap BTN_EAST and the B cap BTN_SOUTH (the Pixel 2's
 *   the other way round), FN BTN_MODE, L2 and R2 plain keys (it has no
 *   light that can flash four levels for them), the left stick the d-pad, the right
 *   one its own four, their clicks L3 and R3;
 * - no headphone jack read (RK_JACK 0): the jack's line (gpio2 PC6) reads
 *   high with headphones in and with none, at the start and through plugs in
 *   and out, its interrupt never counted (my R36S-V21 on test.8 and
 *   test.9, 2026-12-01; R36S-V12 read it the same, 2026-11-26), and the
 *   stock firmware reads no jack either. A switch that never moves would
 *   only say "no headphones" with headphones in, so there is none: no
 *   headphones in the status bar, the speaker's volume window. The output
 *   stays held at HP (plastron's board/r36s etc/default/jackswitch), which
 *   plays the speaker and the headphones both (docs/devices/r36s.md,
 *   "Sound");
 * - its charger: the DC port, which its stock device tree watches on a GPIO
 *   of its own (the BSP charger's dc_det_gpio, gpio0 PB3, high with a
 *   charger in) and the RK817's plug-in bit does not follow. plastron's tree
 *   makes that line a gpio-charger, dc-charger, whose online is the cable
 *   (RK_DC_ONLINE): for the status bar's charging, the charging screen and
 *   the power-off onto it (docs/devices/r36s.md, "Charging");
 * - its levels (RK_LEVELS_H, src/device/r36s_levels.h): the volume's windows
 *   for a speaker on the headphone output through an amplifier of its own,
 *   the top where distortion began on my V21; its profile's four boost
 *   cells come from there too.
 *
 * Its panel scans 640x480 as it is seen, so pixel2.c's turn, which follows
 * the panel's mode, is none here. Nothing in this file was run on an R36S
 * yet: the key codes are the device tree's, not measured (evtest on a real
 * one says; docs/devices/r36s.md, "For a tester"). */
#define RK_ID            "r36s"
#define RK_DC_ONLINE     "/sys/class/power_supply/dc-charger/online"
#define RK_LEVELS_H      "r36s_levels.h"
#define RK_JACK          0
#define RK_DC_ENDS_OFF   1

#include "pixel2.c"
#include "reportlink.h"

/* A board with no DC port (a Y3506: its tree has no dc-charger) charges
 * through the RK817 on its one port, a computer's cable too */
bool plat_usb_port_charges(void)
{
	return access(RK_DC_ONLINE, F_OK) != 0;
}

/* ---- the OTG port ---------------------------------------------------------
 *
 * A USB host by default, its policy in its profile (r36s_profile.c's
 * usb_port, src/usbport.h's usbport_of): plat_usb_port is the default's. */

/* Some boards share a profile with units that have no radio. The boot
 * names the board, and an overlay names the R36XX even on cards without
 * a board id. Other units have a place for a chip that may be empty
 * (docs/devices/r36s.md, Wi-Fi, The R36S-V30's Wi-Fi and The R46H). */
enum board_radio { NO_RADIO, RADIO_ONLY, MAYBE_8723BU, MAYBE_8188ETV };

static enum board_radio read_board_wifi(void)
{
	char model[128] = "", line[4096], id[64] = "";

	if (read_small("/proc/device-tree/model", model, sizeof model) &&
	    !strcmp(model, "GameConsole R36XX")) return RADIO_ONLY;
	if (read_small("/proc/cmdline", line, sizeof line))
		report_board_from_cmdline(line, id, sizeof id);
	if (!strcmp(id, "r36xx-v21")) return RADIO_ONLY;
	if (!strcmp(id, "v22") || !strcmp(id, "v22-2534") || !strcmp(id, "v30"))
		return MAYBE_8723BU;
	if (!strcmp(id, "hl-r46h-v20") || !strcmp(model, "HL-R46H-V20 2025-09-09"))
		return MAYBE_8188ETV;
	return NO_RADIO;
}

static enum board_radio board_wifi(void)
{
	static int board = -1;

	if (board < 0) board = read_board_wifi();
	return (enum board_radio)board;
}

/* Only the board documented without an OTG socket. An optional chip
 * (or an identical adapter) on another board says nothing about its port. */
bool plat_usb_radio_only(void) { return board_wifi() == RADIO_ONLY; }

bool plat_usb_internal_radio(void)
{
	const enum board_radio board = board_wifi();
	char vendor[16], product[16];

	if (plat_profile()->wifi == DEV_WIFI_BUILTIN || board == RADIO_ONLY) return true;
	if (board == NO_RADIO) return false;
	/* The chip is directly on port 1, with no hub. An identical adapter
	 * plugged straight into that particular board looks the same, so
	 * protect it too, only while present. */
	if (!usbhost_read("/sys/bus/usb/devices/1-1/idVendor", vendor, sizeof vendor) ||
	    !usbhost_read("/sys/bus/usb/devices/1-1/idProduct", product, sizeof product)) return false;
	vendor[strcspn(vendor, "\r\n")] = product[strcspn(product, "\r\n")] = '\0';
	return !strcmp(vendor, "0bda") && !strcmp(product, board == MAYBE_8723BU ? "b720" : "0179");
}
