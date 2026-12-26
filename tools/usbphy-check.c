/* SPDX-License-Identifier: GPL-3.0-only */
/* The Pixel 2's USB PHY driver over a port that this file plays: see
 * tools/usbphy-check.sh, which takes driver.h, the driver's state machine and
 * its charger detection, out of the kernel patch. Each case is one start of
 * the handheld and a process of its own, as the driver keeps a static. */
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define container_of(p, t, m) ((t *)((char *)(p) - offsetof(t, m)))
#define fallthrough __attribute__((__fallthrough__))
#define HZ 300
#define msecs_to_jiffies(x) ((x) * HZ / 1000)
enum power_supply_type { POWER_SUPPLY_TYPE_UNKNOWN, POWER_SUPPLY_TYPE_USB, POWER_SUPPLY_TYPE_USB_DCP, POWER_SUPPLY_TYPE_USB_CDP };
enum { OTG_STATE_UNDEFINED, OTG_STATE_B_IDLE, OTG_STATE_B_PERIPHERAL, OTG_STATE_A_HOST };
enum { EXTCON_NONE, EXTCON_USB, EXTCON_USB_HOST, EXTCON_CHG_USB_SDP, EXTCON_CHG_USB_DCP, EXTCON_CHG_USB_CDP, NCABLE };
enum reg { R_BVALID, R_OPMODE, R_DP, R_CP, R_DCP, R_IDM, R_IDP, R_VDM, R_VDP, R_RDM };
struct usb2phy_reg { enum reg r; };
struct work_struct { int x; };
struct delayed_work { struct work_struct work; bool on; long at; };
struct regmap { int x; };
struct device { void *drv; struct device *parent; };
struct phy { struct device dev; };
struct extcon_dev { int st[NCABLE]; };
struct chg_regs { struct usb2phy_reg cp_det, dcp_det, dp_det, idm_sink_en, idp_sink_en, idp_src_en, rdm_pdwn_en, vdm_src_en, vdp_src_en, opmode; };
struct cfg { struct chg_regs chg_det; };
struct port_cfg { struct usb2phy_reg utmi_bvalid; };
/* The driver's times and steps around the two functions */
#define OTG_SCHEDULE_DELAY	(2 * HZ)
#define CHG_DCD_POLL_TIME	(100 * HZ / 1000)
#define CHG_DCD_MAX_RETRIES	6
#define CHG_PRIMARY_DET_TIME	(40 * HZ / 1000)
#define CHG_SECONDARY_DET_TIME	(40 * HZ / 1000)
enum usb_chg_state { USB_CHG_STATE_UNDEFINED, USB_CHG_STATE_WAIT_FOR_DCD, USB_CHG_STATE_DCD_DONE, USB_CHG_STATE_PRIMARY_DONE, USB_CHG_STATE_SECONDARY_DONE, USB_CHG_STATE_DETECTED };
struct rockchip_usb2phy { struct regmap *grf; struct cfg *phy_cfg; struct extcon_dev *edev; enum usb_chg_state chg_state; enum power_supply_type chg_type; int dcd_retries; };
struct rockchip_usb2phy_port { struct phy *phy; struct port_cfg *port_cfg; bool suspended, vbus_attached; int state; struct delayed_work chg_work, otg_sm_work; };

/* the port as the test plays it */
static struct { bool vbus, dp, cp, dcp; } port;
static long now;
static int said;
static bool talk;
static char which;
static struct regmap *get_reg_base(struct rockchip_usb2phy *r) { return r->grf; }
static void *dev_get_drvdata(struct device *d) { return d->drv; }
static bool property_enabled(struct regmap *b, const struct usb2phy_reg *r)
{
	(void)b;
	return r->r == R_BVALID ? port.vbus : r->r == R_DP ? port.dp : r->r == R_CP ? port.cp : r->r == R_DCP ? port.dcp : false;
}
static int property_enable(struct regmap *b, const struct usb2phy_reg *r, bool en) { (void)b; (void)r; (void)en; return 0; }
static int extcon_get_state(struct extcon_dev *e, unsigned c) { return e->st[c]; }
static int extcon_set_state_sync(struct extcon_dev *e, unsigned c, bool s) {
	const char *f = getenv("TRACE");
	FILE *o = f ? fopen(f, "a") : NULL;
	if (o) { fprintf(o, "%c %ld cable %u %d\n", which, now, c, s); fclose(o); }
	e->st[c] = s;
	return 0;
}
static const char *usb_otg_state_string(int s) { (void)s; return ""; }
static void schedule_delayed_work(struct delayed_work *w, unsigned long d) { if (w->on) return; w->on = true; w->at = now + (long)d; }
static int rockchip_usb2phy_power_on(struct phy *p);
static int rockchip_usb2phy_power_off(struct phy *p);
__attribute__((format(printf, 2, 3))) static void dev_dbg(struct device *d, const char *f, ...) { (void)d; if (talk) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); } }
__attribute__((format(printf, 2, 3), unused)) static void dev_info(struct device *d, const char *f, ...) { va_list a; (void)d; va_start(a, f); said++; if (talk) vprintf(f, a); va_end(a); }
static const char *chg_to_string(enum power_supply_type t) { return t == POWER_SUPPLY_TYPE_USB ? "SDP" : t == POWER_SUPPLY_TYPE_USB_DCP ? "DCP" : t == POWER_SUPPLY_TYPE_USB_CDP ? "CDP" : "none"; }
static void rockchip_chg_enable_dcd(struct rockchip_usb2phy *r, bool en) { (void)r; (void)en; }
static void rockchip_chg_enable_primary_det(struct rockchip_usb2phy *r, bool en) { (void)r; (void)en; }
static void rockchip_chg_enable_secondary_det(struct rockchip_usb2phy *r, bool en) { (void)r; (void)en; }
#include "driver.h"

static struct extcon_dev ed;
static struct cfg cfg = { { {R_CP}, {R_DCP}, {R_DP}, {R_IDM}, {R_IDP}, {R_IDP}, {R_RDM}, {R_VDM}, {R_VDP}, {R_OPMODE} } };
static struct port_cfg pc = { { R_BVALID } };
static struct regmap grf;
static struct rockchip_usb2phy rphy;
static struct device par;
static struct phy phy;
static struct rockchip_usb2phy_port rp;
static int offs;	/* times that the PHY went off with 5 V on the cable */
static int rockchip_usb2phy_power_on(struct phy *p) { (void)p; rp.suspended = false; return 0; }
static int rockchip_usb2phy_power_off(struct phy *p) { (void)p; if (!rp.suspended && port.vbus) offs++; rp.suspended = true; return 0; }
static void run(long ms)
{
	long end = now + ms * HZ / 1000;
	for (;;) {
		struct delayed_work *w = NULL;
		if (rp.chg_work.on && rp.chg_work.at <= end) w = &rp.chg_work;
		if (rp.otg_sm_work.on && rp.otg_sm_work.at <= end && (!w || rp.otg_sm_work.at < w->at)) w = &rp.otg_sm_work;
		if (!w) break;
		w->on = false;
		if (w->at > now) now = w->at;
		if (w == &rp.chg_work) rockchip_chg_detect_work(&w->work); else rockchip_usb2phy_otg_sm_work(&w->work);
	}
	now = end;
}
/* a cable's change: B-valid's interrupt and the extcon's notifier both only schedule the state machine */
static void cable(bool vbus, bool dp, bool cp, bool dcp)
{
	port.vbus = vbus; port.dp = dp; port.cp = cp; port.dcp = dcp;
	schedule_delayed_work(&rp.otg_sm_work, OTG_SCHEDULE_DELAY);
}
/* The start: dwc2 has powered the PHY on, the notifier asks for the state machine 2 s later. The driver's own
 * "cable" is a static that lives for one start, as every case here is one start of its own: a new process. */
static void start(bool vbus, bool dp, bool cp, bool dcp)
{
	par.drv = &rphy; phy.dev.parent = &par;
	rphy = (struct rockchip_usb2phy){ &grf, &cfg, &ed, USB_CHG_STATE_UNDEFINED, POWER_SUPPLY_TYPE_UNKNOWN, 0 };
	rp = (struct rockchip_usb2phy_port){ .phy = &phy, .port_cfg = &pc, .state = OTG_STATE_UNDEFINED };
	cable(vbus, dp, cp, dcp);
}
static int bad;
static void is(const char *what, bool ok) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) bad++; }
#define ST(c) (ed.st[EXTCON_CHG_USB_##c])
int main(int argc, char **argv)
{
	int c = argc > 1 ? argv[1][0] - 'a' : -1;
	if (c < 0) {
		int n = 0; char cmd[600];
		for (int i = 0; i < 10; i++) { snprintf(cmd, sizeof cmd, "%s %c", argv[0], 'a' + i); if (system(cmd)) n++; }
		printf(n ? "charger check: %d cases RED\n" : "charger check: all green\n", n);
		return n ? 1 : 0;
	}
	which = (char)('a' + c);
	switch (c) {
	case 0: puts("a computer's port at the start (SDP)"); start(true, true, false, false); run(5000);
		is("the PHY never went off", !rp.suspended && !offs); is("SDP and USB are said", ST(SDP) && ed.st[EXTCON_USB] && !ST(DCP)); is("one line in the log", said == 1); break;
	case 1: puts("a computer's charging port at the start (CDP)"); start(true, true, true, false); run(5000);
		is("the PHY never went off", !rp.suspended && !offs); is("CDP is said", ST(CDP) && !ST(DCP)); is("one line in the log", said == 1); break;
	case 2: puts("a link in use, the second look reads wrong (answer: wall charger)"); start(true, true, true, true); run(2200);
		is("the answer is there 2.2 s after the driver's start", ST(DCP)); run(60000);
		is("the PHY never went off", !rp.suspended && !offs); is("one line in the log", said == 1); break;
	case 3: puts("a link in use, no contact seen in six tries (answer: wall charger)"); start(true, false, false, false); run(60000);
		is("wall charger is said", ST(DCP)); is("the PHY never went off", !rp.suspended && !offs); break;
	case 4: puts("a wall charger, its cable out, then a computer"); start(true, true, true, true); run(10000);
		is("wall charger is said", ST(DCP) && !ST(SDP) && !ST(CDP)); cable(false, false, false, false); run(5000);
		is("the cable out: nothing is said", !ST(DCP)); is("the cable out: the PHY is off", rp.suspended);
		cable(true, true, false, false); run(5000); is("the computer: SDP, the PHY on", ST(SDP) && !ST(DCP) && !rp.suspended); is("two lines in the log", said == 2); break;
	case 5: puts("a computer, its cable out, then a wall charger"); start(true, true, false, false); run(10000); cable(false, false, false, false); run(5000);
		is("the cable out: nothing is said, the PHY is off", !ST(SDP) && !ed.st[EXTCON_USB] && rp.suspended); cable(true, true, true, true); run(5000);
		is("the charger: wall charger is said, the PHY stays off", ST(DCP) && rp.suspended && !offs); break;
	case 6: puts("no cable at the start"); start(false, false, false, false); run(5000);
		is("the PHY is off, nothing is said", rp.suspended && !ST(SDP) && !ST(DCP) && !ST(CDP) && !said); break;
	case 7: puts("a host cable, in and out"); start(false, false, false, false); run(5000); ed.st[EXTCON_USB_HOST] = 1; cable(false, false, false, false); run(5000);
		is("the PHY is on", !rp.suspended && rp.state == OTG_STATE_A_HOST); ed.st[EXTCON_USB_HOST] = 0; cable(false, false, false, false); run(5000);
		is("out: the PHY is off", rp.suspended && rp.state == OTG_STATE_B_IDLE); break;
	case 8: puts("a wall charger, then a host cable"); start(true, true, true, true); run(10000); cable(false, false, false, false); run(5000);
		ed.st[EXTCON_USB_HOST] = 1; cable(false, false, false, false); run(5000); is("the PHY is on", !rp.suspended && rp.state == OTG_STATE_A_HOST); break;
	case 9: puts("no cable, a gadget or a host turns the PHY on, the state machine looks again"); start(false, false, false, false); run(5000);
		rp.suspended = false; cable(false, false, false, false); run(5000); is("the PHY stays on, as its user left it", !rp.suspended); break;
	}
	return bad ? 1 : 0;
}
