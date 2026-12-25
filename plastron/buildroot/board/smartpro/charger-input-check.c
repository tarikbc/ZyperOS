/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for what the TrimUI Smart Pro asks of the cable: the five
 * functions axp2202_input_*, with their two times, taken out of the kernel
 * patch as they stand (linux/patches/0018-*.patch) into input-rule.c, and
 * the two currents out of its device tree, run here against a PMIC of
 * registers and a clock of this check's. plastron's `make
 * charger-input-check` builds it; no Docker, no kernel, no device. Every
 * check states the rule it holds, so a failure says which one broke.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define AXP2202_COMM_STAT0      0x00
#define AXP2202_IIN_LIM         0x17
#define AXP2202_MASK_VBUS_STATE (1u << 5)
#define GENMASK(h, l)           (((~0u) << (l)) & (~0u >> (31 - (h))))
#define clamp_val(v, lo, hi)    ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define pr_info(...)            ((void)0)

struct regmap { unsigned int reg[256]; int writes; };
struct mutex { int held; };
struct work_struct { int unused; };
struct delayed_work { struct work_struct work; bool ready; long due; };
struct axp2202_device_info {
	struct regmap *regmap;
	struct mutex limit_lock;
	bool limit_held;
	unsigned int iin_saved;
	struct delayed_work input_look;
	int usbpc_cur;
	int usbad_cur;
	bool input_computer;
};

static int fails, checks;
static long now;
static bool locked(void);

static int regmap_read(struct regmap *m, unsigned int reg, unsigned int *v)
{
	*v = m->reg[reg & 0xff];
	return 0;
}

static int regmap_update_bits(struct regmap *m, unsigned int reg, unsigned int mask, unsigned int v)
{
	if (!locked()) { fails++; printf("FAIL: the limit written without limit_lock\n"); }
	m->reg[reg & 0xff] = (m->reg[reg & 0xff] & ~mask) | (v & mask);
	m->writes++;
	return 0;
}

static void mutex_lock(struct mutex *l)
{
	if (l->held) { fails++; printf("FAIL: limit_lock taken twice\n"); }
	l->held = 1;
}

static void mutex_unlock(struct mutex *l) { l->held = 0; }

/* The kernel's delayed work, on this check's clock. A work that was never
 * set up may be neither started nor cancelled */
#define INIT_DELAYED_WORK(w, f) ((void)(f), (w)->ready = true, (w)->due = 0)
#define msecs_to_jiffies(ms)    (ms)
#define container_of(p, t, m)   ((t *)((char *)(p) - __builtin_offsetof(t, m)))

static struct axp2202_device_info di;
static bool locked(void) { return di.limit_lock.held != 0; }

static void set_up(struct delayed_work *w, const char *what)
{
	if (!w->ready) { fails++; printf("FAIL: the look %s before it was set up\n", what); }
	if (di.limit_lock.held) { fails++; printf("FAIL: the look %s with limit_lock held\n", what); }
}

/* As the kernel's: a work that waits already keeps its time */
static bool schedule_delayed_work(struct delayed_work *w, long ms)
{
	set_up(w, "started");
	if (w->due) return false;
	w->due = now + ms;
	return true;
}

static bool cancel_delayed_work_sync(struct delayed_work *w)
{
	bool waited = w->due != 0;

	set_up(w, "cancelled");
	w->due = 0;
	return waited;
}

#include "input-rule.c"

#define CHECK(cond, ...) do { \
	checks++; \
	if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static struct regmap pmic;

static int input(void) { return 100 + (int)(pmic.reg[AXP2202_IIN_LIM] & GENMASK(5, 0)) * 50; }
static void cable(bool in) { pmic.reg[AXP2202_COMM_STAT0] = in ? AXP2202_MASK_VBUS_STATE : 0; }

/* The clock goes on; the look runs when it is due */
static void pass(long ms)
{
	now += ms;
	if (di.input_look.due && di.input_look.due <= now) {
		di.input_look.due = 0;
		axp2202_input_look_work(&di.input_look.work);
	}
}

/* A start: the PMIC as its last system left it, the cable in or not */
static void start(int left, bool in, int pc, int ad)
{
	memset(&pmic, 0, sizeof pmic);
	memset(&di, 0, sizeof di);
	di.regmap = &pmic;
	now = 200;
	pmic.reg[AXP2202_IIN_LIM] = 0x80 | (unsigned int)(left - 100) / 50;
	cable(in);
	axp2202_input_start(&di, pc, ad);
}

int main(void)
{
	CHECK(TREE_TYPEC_USED == 0, "the Smart Pro's tree: Type-C not in use, so the driver sets the limit");
	CHECK(TREE_USBPC == 500 && TREE_USBAD == 2500, "the tree's two currents are TrimUI's, 500 and 2500 mA (%d and %d)",
	      TREE_USBPC, TREE_USBAD);
	CHECK(AXP2202_LOOK_PLUG_MS == 5000 && AXP2202_LOOK_START_MS == 20000,
	      "TrimUI's times: 5 s after a plug-in, 20 s after a start");

	/* A charger starts it, or was in at the start: the charging screen */
	start(2000, true, TREE_USBPC, TREE_USBAD);
	CHECK(input() == 500, "a start with a cable in: 500 mA until it is known what is on it, not %d", input());
	pass(19999);
	CHECK(input() == 500, "nothing before 20 s");
	pass(1);
	CHECK(input() == TREE_USBAD, "a charger that was in at the start gets its own current, not a computer's: %d", input());
	CHECK(pmic.reg[AXP2202_IIN_LIM] & 0x80, "the register's bit 7 left alone");
	pass(600000);
	CHECK(input() == TREE_USBAD, "and keeps it");

	/* A computer in at the start: it resets the bus, and the USB driver asks for 500 */
	start(2000, true, TREE_USBPC, TREE_USBAD);
	pass(1500);
	axp2202_input_ask(&di, 500);
	pass(60000);
	CHECK(input() == 500, "a computer that was in at the start keeps 500 mA, not %d", input());

	/* No cable, then a charger */
	start(500, false, TREE_USBPC, TREE_USBAD);
	pass(20000);
	CHECK(input() == 500 && pmic.writes == 1, "no cable at the look: nothing asked");
	pmic.reg[AXP2202_IIN_LIM] = 0x80 | 38;   /* the PMIC's own 2000 after a cable came out */
	cable(true);
	axp2202_input_plugged(&di);
	CHECK(input() == 500, "a plug-in: 500 mA first");
	pass(4999);
	CHECK(input() == 500, "nothing before 5 s");
	pass(1);
	CHECK(input() == TREE_USBAD, "a charger plugged in: its own current after 5 s, not %d", input());

	/* A plug-in while the start's look still waits */
	start(500, false, TREE_USBPC, TREE_USBAD);
	pass(15000);
	cable(true);
	axp2202_input_plugged(&di);
	pass(5000);
	CHECK(input() == TREE_USBAD, "a plug-in before the start's look: 5 s from the plug-in");
	CHECK(di.input_look.due == 0, "and one look, not two");
	start(500, false, TREE_USBPC, TREE_USBAD);
	pass(19000);
	cable(true);
	axp2202_input_plugged(&di);
	pass(1500);
	CHECK(input() == 500, "a plug-in just before the start's look: a computer still has its 5 s to be seen");

	/* A computer, then a charger, then a computer */
	cable(true);
	axp2202_input_plugged(&di);
	pass(700);
	axp2202_input_ask(&di, 500);
	pass(5000);
	CHECK(input() == 500, "a computer plugged in keeps 500 mA");
	cable(false);
	pass(1000);
	cable(true);
	axp2202_input_plugged(&di);
	pass(5000);
	CHECK(input() == TREE_USBAD, "the charger after it is no computer any more");
	axp2202_input_ask(&di, 500);
	CHECK(input() == 500, "a computer that answers late still gets its 500");
	axp2202_input_plugged(&di);
	cable(false);
	pass(5000);
	CHECK(input() == 500, "a cable that went out before the look: nothing asked");

	/* Another handheld feeds it: usbrole holds the input to its number, in uA */
	start(500, true, TREE_USBPC, TREE_USBAD);
	pass(2000);
	axp2202_input_ask(&di, 500000);
	pass(60000);
	CHECK(input() == 500, "a limit asked for in uA holds too");

	/* The charge limit has the input at 100 mA */
	start(500, true, TREE_USBPC, TREE_USBAD);
	di.limit_held = true;
	pmic.reg[AXP2202_IIN_LIM] = 0x80;
	di.iin_saved = 8;
	pass(20000);
	CHECK(input() == 100 && di.iin_saved == 48,
	      "at the charge limit the input stays at 100 mA, and the charger's current is what it goes back to");
	axp2202_input_plugged(&di);
	CHECK(input() == 100 && di.iin_saved == 8, "a plug-in there, the same");

	/* The Brick: Type-C in use, the PMIC sets the limit itself */
	start(3000, true, TREE_USBPC, 0);
	pass(20000);
	axp2202_input_plugged(&di);
	pass(5000);
	CHECK(input() == 3000 && pmic.writes == 0, "with Type-C in use the PMIC's own limit stands, nothing written");
	axp2202_input_ask(&di, 500);
	CHECK(input() == 500, "and a computer's 500 mA still go in");
	cancel_delayed_work_sync(&di.input_look);

	printf("charger-input-check: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
