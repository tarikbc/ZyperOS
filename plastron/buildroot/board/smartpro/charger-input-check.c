/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for what the TrimUI Smart Pro asks of the cable: the seven
 * functions axp2202_input_*, with their numbers, taken out of the kernel
 * patch as they stand (linux/patches/0018-*.patch) into input-rule.c, the
 * charge limit's three out of the Brick's 0047 beside them, the battery's
 * temperature they go by out of its 0086 into ts-rule.c, and the two currents
 * and the thermistor's lines out of its device tree, run here against a PMIC
 * of registers and a clock of this check's. plastron's `make
 * charger-input-check` builds it; no Docker, no kernel, no device. Every
 * check states the rule it holds, so a failure says which one broke.
 */
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t u32;
typedef uint8_t u8;

#define BIT(n)                  (1u << (n))
#define ARRAY_SIZE(a)           ((int)(sizeof(a) / sizeof((a)[0])))
#define EIO                     5
#define min(a, b)               ((a) < (b) ? (a) : (b))
#define max(a, b)               ((a) > (b) ? (a) : (b))
#define AXP2202_COMM_STAT0      0x00
#define AXP2202_IIN_LIM         0x17
#define AXP2202_TS_CFG          0x50
#define AXP2202_VLTF_CHG        0x54
#define AXP2202_VHTF_CHG        0x55
#define AXP2202_VLTF_WORK       0x56
#define AXP2202_VHTF_WORK       0x57
#define AXP2202_JEITA_CFG       0x58
#define AXP2202_JEITA_CV_CFG    0x59
#define AXP2202_JEITA_COOL      0x5a
#define AXP2202_JEITA_WARM      0x5b
#define AXP2202_ADC_CH_EN0      0xc0
#define AXP2202_ADC_DATA_SEL    0xcd
#define AXP2202_ADC_DATA_H      0xce
#define AXP2202_GAUGE_SOC       0xa4
#define AXP2202_SOC_MAX         100
#define READ_ONCE(x)            (x)
#define AXP2202_MASK_VBUS_STATE (1u << 5)
#define GENMASK(h, l)           (((~0u) << (l)) & (~0u >> (31 - (h))))
#define clamp_val(v, lo, hi)    ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

/* The registers; the thermistor's millivolts at 50 uA, a value for each
 * reading in turn; the register that answers nothing, or -1 */
struct regmap { unsigned int reg[256]; int writes; int mv[5]; int reads; int fail_reg; };

/* A device tree's node: its lines, by name */
struct prop { const char *name; u32 value; };
struct device_node { const struct prop *lines; int n; };

static const char *off_line;    /* a line this tree does not have */
static int of_property_read_u32(const struct device_node *np, const char *name, u32 *out)
{
	int i;

	for (i = 0; i < np->n; i++)
		if (!strcmp(np->lines[i].name, name) && (!off_line || strcmp(name, off_line))) {
			*out = np->lines[i].value;
			return 0;
		}
	return -22;
}

#include "ts-trees.c"

/* The kernel's log: how many lines, and the last one */
static int said;
static char line[256];
__attribute__((format(printf, 1, 2)))
static void pr_info(const char *f, ...)
{
	va_list a;

	va_start(a, f);
	vsnprintf(line, sizeof line, f, a);
	va_end(a);
	said++;
}

struct mutex { int held; };
struct work_struct { int unused; };
struct delayed_work { struct work_struct work; bool ready; long due; };
static int regmap_write(struct regmap *m, unsigned int reg, unsigned int v);
static int regmap_update_bits(struct regmap *m, unsigned int reg, unsigned int mask, unsigned int v);
static int regmap_update_bits_check(struct regmap *m, unsigned int reg, unsigned int mask, unsigned int v, bool *changed);
static int regmap_bulk_read(struct regmap *m, unsigned int reg, u8 *to, int n);
static void usleep_range(int from, int to);

#include "ts-rule.c"

struct axp2202_state { int bat_stat; int bat_full; int bat_read; int usb_connect; };
struct axp2202_device_info {
	void *bat;
	struct axp2202_state stat;
	int limit_end;
	int limit_start;
	unsigned int input_plugs;
	struct axp2202_ts ts;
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
	if ((int)reg == m->fail_reg) return -EIO;
	*v = m->reg[reg & 0xff];
	return 0;
}

static int regmap_write(struct regmap *m, unsigned int reg, unsigned int v)
{
	if ((int)reg == m->fail_reg) return -EIO;
	if (reg == AXP2202_IIN_LIM) {
		if (!locked()) { fails++; printf("FAIL: the limit written without limit_lock\n"); }
		m->writes++;
	}
	m->reg[reg & 0xff] = v;
	return 0;
}

static int regmap_update_bits(struct regmap *m, unsigned int reg, unsigned int mask, unsigned int v)
{
	return regmap_write(m, reg, (m->reg[reg & 0xff] & ~mask) | (v & mask));
}

static int regmap_update_bits_check(struct regmap *m, unsigned int reg, unsigned int mask, unsigned int v, bool *changed)
{
	*changed = ((m->reg[reg & 0xff] ^ v) & mask) != 0;
	return regmap_update_bits(m, reg, mask, v);
}

/* The ADC's data, 0.5 mV a step: the thermistor's, with its 50 uA on */
static int regmap_bulk_read(struct regmap *m, unsigned int reg, u8 *to, int n)
{
	int raw = m->mv[m->reads++ % ARRAY_SIZE(m->mv)] * 2;

	if ((int)reg == m->fail_reg) return -EIO;
	if (reg != AXP2202_ADC_DATA_H || n != 2) { fails++; printf("FAIL: 0x%x read, %d bytes\n", reg, n); }
	if ((m->reg[AXP2202_TS_CFG] & 0xf) != 0xe || m->reg[AXP2202_ADC_DATA_SEL] & 3) raw = 0;
	to[0] = (u8)(raw >> 8);
	to[1] = (u8)raw;
	return 0;
}

static void mutex_lock(struct mutex *l)
{
	if (l->held) { fails++; printf("FAIL: limit_lock taken twice\n"); }
	l->held = 1;
}

static void mutex_unlock(struct mutex *l) { l->held = 0; }
static void power_supply_changed(void *ps) { (void)ps; }

/* The kernel's delayed work, on this check's clock. A work that was never
 * set up may be neither started nor cancelled */
#define INIT_DELAYED_WORK(w, f) ((void)(f), (w)->ready = true, (w)->due = 0)
#define msecs_to_jiffies(ms)    (ms)
#define container_of(p, t, m)   ((t *)((char *)(p) - __builtin_offsetof(t, m)))

static struct axp2202_device_info di;
static bool locked(void) { return di.limit_lock.held != 0; }

/* Time asleep, inside a look too, and what happens meanwhile, once: nobody
 * may wait for that long, so not with the lock */
static void (*meanwhile)(void);
static void usleep_range(int from, int to) { (void)from; (void)to; }
static void msleep(int ms)
{
	void (*it)(void) = meanwhile;

	if (locked()) { fails++; printf("FAIL: asleep for %d ms with limit_lock held\n", ms); }
	now += ms;
	meanwhile = NULL;
	if (it) it();
}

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

/* And one that waits gets a new time, one that runs now runs again */
#define system_wq NULL
__attribute__((unused))
static bool mod_delayed_work(void *wq, struct delayed_work *w, long ms)
{
	bool waited = w->due != 0;

	(void)wq;
	set_up(w, "started again");
	w->due = now + ms;
	return waited;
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

/* The battery of the next start: 25 C, and every register answers */
static int battery_mv[5] = { 500, 500, 500, 500, 500 };
static int dead_reg = -1;
static void battery(int a, int b, int c, int d, int e)
{
	battery_mv[0] = a; battery_mv[1] = b; battery_mv[2] = c; battery_mv[3] = d; battery_mv[4] = e;
}

/* A start: the PMIC as its last system left it, the cable in or not */
static void start(int left, bool in, int pc, int ad)
{
	memset(&pmic, 0, sizeof pmic);
	memset(&di, 0, sizeof di);
	memcpy(pmic.mv, battery_mv, sizeof pmic.mv);
	pmic.fail_reg = dead_reg;
	pmic.reg[AXP2202_TS_CFG] = 0x0e;        /* the last start's watch */
	di.regmap = &pmic;
	now = 200;
	said = 0;
	line[0] = 0;
	meanwhile = NULL;
	di.stat.bat_stat = di.stat.bat_read = 1;
	di.limit_end = 100;
	axp2202_ts_start(&pmic, &smartpro_node, &di.ts);
	pmic.fail_reg = -1;
	pmic.reg[AXP2202_IIN_LIM] = 0x80 | (unsigned int)(left - 100) / 50;
	cable(in);
	axp2202_input_start(&di, pc, ad);
}

/* A charger that is in at the start, and one plugged in after it: what is
 * asked in the end, and one line in the log each time */
static void asked(int mA, const char *who)
{
	start(2000, true, TREE_USBPC, TREE_USBAD);
	pass(20000);
	CHECK(input() == mA && said == 1, "%s, a charger in at the start: %d mA, not %d (%d lines: %s)", who, mA, input(), said, line);
	CHECK((strstr(line, "2500 mA") != NULL) == (mA == 2500) && (strstr(line, "500 mA stay") != NULL) == (mA == 500),
	      "%s: the log says which: %s", who, line);
	pmic.reg[AXP2202_IIN_LIM] = 0x80 | 38;
	axp2202_input_plugged(&di);
	pass(5000);
	CHECK(input() == mA && said == 2, "%s, a charger plugged in: %d mA, not %d (%d lines: %s)", who, mA, input(), said, line);
	pass(600000);
	CHECK(input() == mA && said == 2, "%s: and it stays so", who);
}

/* What may happen in the 200 ms of a look */
static void computer_asks(void) { axp2202_input_ask(&di, 500); }
static void computer_in(void) { axp2202_input_plugged(&di); axp2202_input_ask(&di, 500); }
static void charger_in(void) { axp2202_input_plugged(&di); }
static void cable_out(void) { cable(false); }

/* The cable out and in again between two of the charge limit's looks: the PMIC
 * puts its own 2000 mA */
static void again(void)
{
	pmic.reg[AXP2202_IIN_LIM] = 0x80 | 38;
	axp2202_input_plugged(&di);
}

/* At the charge limit, at 80 of 100, with a charger in since the start */
static void at_limit(void)
{
	start(500, true, TREE_USBPC, TREE_USBAD);
	pass(20000);
	di.limit_end = 80;
	di.limit_start = 78;
	pmic.reg[AXP2202_GAUGE_SOC] = 80;
	axp2202_limit_check(&di);
}
static void let_go(void)
{
	pmic.reg[AXP2202_GAUGE_SOC] = 78;
	axp2202_limit_check(&di);
}

int main(void)
{
	static const int set_up[] = { AXP2202_ADC_CH_EN0, AXP2202_TS_CFG, AXP2202_VLTF_CHG, AXP2202_VHTF_CHG, AXP2202_VLTF_WORK,
		AXP2202_VHTF_WORK, AXP2202_JEITA_COOL, AXP2202_JEITA_WARM, AXP2202_JEITA_CV_CFG, AXP2202_JEITA_CFG };
	int i;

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

	/* A charger's current only for a battery whose temperature is known */
	asked(2500, "a battery at 25 C");
	battery(498, 503, 500, 497, 501);
	asked(2500, "a reading's own noise, some millivolts");
	battery(900, 900, 900, 900, 900);
	asked(2500, "10 C: half the current, the PMIC's own part");
	battery(1370, 1370, 1370, 1370, 1370);
	asked(2500, "just over 0 C");
	battery(210, 210, 210, 210, 210);
	asked(2500, "just under 50 C");
	battery(1390, 1390, 1390, 1390, 1390);
	asked(500, "0 C, where the PMIC charges nothing");
	battery(206, 206, 206, 206, 206);
	asked(500, "50 C, the PMIC's other limit");
	battery(200, 200, 200, 200, 200);
	asked(500, "over 50 C");
	battery(0, 0, 0, 0, 0);
	asked(500, "a short, 0 mV");
	battery(3300, 3300, 3300, 3300, 3300);
	asked(500, "a broken wire, the pin at 3.3 V: the table calls it a cold battery");
	battery(8191, 8191, 8191, 8191, 8191);
	asked(500, "the ADC's end");
	battery(500, 500, 0, 500, 500);
	asked(500, "a contact that comes and goes");
	battery(500, 900, 500, 500, 500);
	asked(500, "one cold reading among four others");
	battery(500, 560, 440, 620, 480);
	asked(500, "a pin that nothing holds, inside the limits");
	battery(500, 500, 500, 500, 560);
	asked(500, "the last reading 3 C away");
	battery(500, 500, 500, 500, 500);
	for (i = 0; i < ARRAY_SIZE(set_up); i++) {
		char who[64];

		snprintf(who, sizeof who, "the set-up failed at REG %02x", (unsigned int)set_up[i]);
		dead_reg = set_up[i];
		asked(500, who);
	}
	dead_reg = -1;
	off_line = "pmu_bat_temp_enable";
	asked(500, "a tree with no thermistor");
	off_line = "pmu_bat_temp_para16";
	asked(500, "a tree whose table is not whole");
	off_line = NULL;

	/* The temperature cannot be read at the look */
	start(500, true, TREE_USBPC, TREE_USBAD);
	pmic.fail_reg = AXP2202_ADC_DATA_H;
	pass(20000);
	CHECK(input() == 500 && said == 1 && strstr(line, "cannot be read") && strstr(line, "500 mA stay"), "a reading that fails: 500 mA, and said (%s)", line);
	pmic.fail_reg = -1;
	axp2202_input_plugged(&di);
	pass(5000);
	CHECK(input() == TREE_USBAD, "the next plug-in looks again: %d", input());

	/* Nothing read and nothing said with no charger to ask */
	start(500, false, TREE_USBPC, TREE_USBAD);
	pass(20000);
	CHECK(!said && !pmic.reads, "no cable: the battery not looked at, nothing said");
	start(500, true, TREE_USBPC, TREE_USBAD);
	axp2202_input_ask(&di, 500);
	pass(20000);
	CHECK(!said && !pmic.reads, "a computer: the same");

	/* At the charge limit a battery that is not known goes back to 500 mA */
	battery(0, 0, 0, 0, 0);
	start(500, true, TREE_USBPC, TREE_USBAD);
	di.limit_held = true;
	pmic.reg[AXP2202_IIN_LIM] = 0x80;
	di.iin_saved = 8;
	pass(20000);
	CHECK(input() == 100 && di.iin_saved == 8, "at the charge limit: 100 mA, and 500 after it, not %u", 100 + di.iin_saved * 50);

	/* The charge limit and a cable that goes out and in again under it */
	battery(500, 500, 500, 500, 500);
	at_limit();
	CHECK(input() == 100 && di.iin_saved == 48, "the limit holds a charger's 2500: %d, %u kept", input(), di.iin_saved);
	let_go();
	CHECK(input() == 2500, "and lets it go again: %d", input());
	at_limit();
	again();
	CHECK(input() == 100, "a cable in again at the limit: 100 mA at once, not the PMIC's own %d", input());
	axp2202_limit_check(&di);
	pass(5000);
	axp2202_limit_check(&di);
	CHECK(input() == 100, "and it stays held");
	let_go();
	CHECK(input() == 2500, "a charger again: its 2500 after the limit, %d", input());
	at_limit();
	again();
	axp2202_input_ask(&di, 500);
	axp2202_limit_check(&di);
	pass(5000);
	let_go();
	CHECK(input() == 500, "a computer in its place: 500 after the limit, not %d", input());
	battery(0, 0, 0, 0, 0);
	at_limit();
	CHECK(input() == 100 && di.iin_saved == 8, "a short on the thermistor, at the limit: 500 kept, not %u", 100 + di.iin_saved * 50);
	again();
	axp2202_limit_check(&di);
	pass(5000);
	let_go();
	CHECK(input() == 500, "a short on the thermistor, the cable in again at the limit: 500 after it, not %d", input());

	/* What comes in the 200 ms of a look has the last word */
	battery(500, 500, 500, 500, 500);
	start(500, true, TREE_USBPC, TREE_USBAD);
	meanwhile = computer_asks;
	pass(20000);
	CHECK(input() == 500, "a computer that asks in the middle of a look: 500, not %d", input());
	pass(60000);
	CHECK(input() == 500, "and it keeps them");
	start(500, true, TREE_USBPC, TREE_USBAD);
	meanwhile = computer_in;
	pass(20000);
	pass(60000);
	CHECK(input() == 500, "a computer plugged in in the middle of a look: 500, not %d", input());
	start(500, true, TREE_USBPC, TREE_USBAD);
	meanwhile = charger_in;
	pass(20000);
	CHECK(input() == 500, "another plug-in in the middle of a look: this look asks for nothing, %d", input());
	pass(4849);      /* it came 150 ms before that look's end */
	CHECK(input() == 500, "nothing before its own 5 s");
	pass(1);
	CHECK(input() == 2500, "and then its own look asks: %d", input());
	start(500, true, TREE_USBPC, TREE_USBAD);
	meanwhile = cable_out;
	pass(20000);
	CHECK(input() == 500, "a cable that goes out in the middle of a look: nothing asked, %d", input());

	printf("charger-input-check: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
