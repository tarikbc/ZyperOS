/* SPDX-License-Identifier: GPL-3.0-only */
/* Developer Tools' rules, plain: src/devtools.h. */
#include "devtools.h"

#include <stdlib.h>
#include <string.h>

#include "design.h"
#include "device/evcode.h"

/* ---- the groups and their pages ------------------------------------------ */

static const char *const GROUP_NAME[DT_GROUPS] = {
	"Input", "Output", "Hardware", "System", "Design",
};

static const struct { const char *name, *id; dt_group group; } PAGE[DT_PAGES] = {
	[DT_BUTTONS] = { "Buttons and Input", "buttons", DT_INPUT },
};

const char *devtools_group_name(dt_group g)
{
	return g >= 0 && g < DT_GROUPS ? GROUP_NAME[g] : "";
}

const char *devtools_page_name(dt_page p)
{
	return p >= 0 && p < DT_PAGES ? PAGE[p].name : "";
}

const char *devtools_page_id(dt_page p)
{
	return p >= 0 && p < DT_PAGES ? PAGE[p].id : "";
}

dt_group devtools_page_group(dt_page p)
{
	return p >= 0 && p < DT_PAGES ? PAGE[p].group : DT_GROUPS;
}

int devtools_group_pages(dt_group g, dt_page out[DT_PAGES])
{
	int p, n = 0;

	for (p = 0; p < DT_PAGES; p++)
		if (PAGE[p].group == g) out[n++] = (dt_page)p;
	return n;
}

int devtools_groups(dt_group out[DT_GROUPS])
{
	dt_page pages[DT_PAGES];
	int g, n = 0;

	for (g = 0; g < DT_GROUPS; g++)
		if (devtools_group_pages((dt_group)g, pages) > 0) out[n++] = (dt_group)g;
	return n;
}

/* ---- what A does ----------------------------------------------------------- */

static const dt_act ACTS[] = {
	/* The test reads the keys and changes nothing: no question */
	{ DT_BUTTONS, "Start Test", DT_ACT_TEST, NULL },
};

const dt_act *devtools_acts(int *n)
{
	*n = (int)(sizeof ACTS / sizeof ACTS[0]);
	return ACTS;
}

/* ---- the button test ------------------------------------------------------ */

void devtools_cap_start(dt_capture *c, unsigned now)
{
	dt_cap_end ended = c->ended;
	int seen = c->ended_events;

	memset(c, 0, sizeof *c);
	c->ended = ended;
	c->ended_events = seen;
	c->on = true;
	c->start = c->last = now;
}

static void cap_log(dt_capture *c, const dt_event *e)
{
	if (c->nlog < DT_LOG) c->nlog++;
	memmove(&c->log[1], &c->log[0], (size_t)(c->nlog - 1) * sizeof c->log[0]);
	c->log[0] = *e;
	c->events++;
}

/* The key `code` held now: its place in c->held, -1 for none */
static int held_at(const dt_capture *c, int code)
{
	int i;

	for (i = 0; i < c->nheld; i++)
		if (c->held[i].code == code) return i;
	return -1;
}

void devtools_cap_key(dt_capture *c, int code, in_button b, int value, unsigned now)
{
	dt_event e = { code, b, DT_EV_DOWN, now, 0 };
	int i;

	if (!c->on) return;
	c->last = now;
	i = held_at(c, code);
	if (value == 1) {
		/* A down while down already (a lost up) starts it again */
		if (i < 0 && c->nheld < (int)(sizeof c->held / sizeof c->held[0])) i = c->nheld++;
		if (i >= 0) {
			c->held[i].code = code;
			c->held[i].since = c->held[i].last = now;
		}
	} else if (value == 2) {
		e.kind = DT_EV_REPEAT;
		if (i >= 0) {
			e.ms = now - c->held[i].last;
			c->held[i].last = now;
		}
	} else {
		e.kind = DT_EV_UP;
		if (i >= 0) {
			e.ms = now - c->held[i].since;
			c->held[i] = c->held[--c->nheld];
		}
	}
	cap_log(c, &e);
	/* B: its hold is the way out, and a short one is tested as any key */
	if (b == IN_BACK) {
		if (value == 1) {
			c->b_down = true;
			c->b_since = now;
		} else if (value == 0) {
			c->b_down = false;
		}
	}
}

void devtools_cap_push(dt_capture *c, unsigned now)
{
	if (c->on) c->last = now;
}

dt_cap_end devtools_cap_step(dt_capture *c, unsigned now)
{
	dt_cap_end end = DT_CAP_ON;

	if (!c->on) return DT_CAP_ON;
	if (c->b_down && now - c->b_since >= DS_MS_HOLD_TEST_END) end = DT_CAP_END_HOLD;
	/* B held is input too: its hold is under way, not idle */
	else if (!c->b_down && now - c->last >= DS_MS_HOLD_TEST_IDLE) end = DT_CAP_END_IDLE;
	if (end != DT_CAP_ON) {
		c->on = false;
		c->ended = end;
		c->ended_events = c->events;
		c->b_down = false;
	}
	return end;
}

float devtools_cap_ring(const dt_capture *c, unsigned now)
{
	unsigned t;

	if (!c->on || !c->b_down) return 0.0f;
	t = now - c->b_since;
	return t >= DS_MS_HOLD_TEST_END ? 1.0f : (float)t / DS_MS_HOLD_TEST_END;
}

/* ---- names ---------------------------------------------------------------- */

static const struct { int code; const char *name; } CODES[] = {
	{ EVC_KEY_VOLUMEDOWN, "KEY_VOLUMEDOWN" }, { EVC_KEY_VOLUMEUP, "KEY_VOLUMEUP" },
	{ EVC_KEY_POWER, "KEY_POWER" },
	{ EVC_BTN_SOUTH, "BTN_SOUTH" }, { EVC_BTN_EAST, "BTN_EAST" },
	{ 0x132, "BTN_C" },
	{ EVC_BTN_NORTH, "BTN_NORTH" }, { EVC_BTN_WEST, "BTN_WEST" },
	{ 0x135, "BTN_Z" },
	{ EVC_BTN_TL, "BTN_TL" }, { EVC_BTN_TR, "BTN_TR" },
	{ EVC_BTN_TL2, "BTN_TL2" }, { EVC_BTN_TR2, "BTN_TR2" },
	{ EVC_BTN_SELECT, "BTN_SELECT" }, { EVC_BTN_START, "BTN_START" },
	{ EVC_BTN_MODE, "BTN_MODE" },
	{ EVC_BTN_THUMBL, "BTN_THUMBL" }, { EVC_BTN_THUMBR, "BTN_THUMBR" },
	{ EVC_BTN_DPAD_UP, "BTN_DPAD_UP" }, { EVC_BTN_DPAD_DOWN, "BTN_DPAD_DOWN" },
	{ EVC_BTN_DPAD_LEFT, "BTN_DPAD_LEFT" }, { EVC_BTN_DPAD_RIGHT, "BTN_DPAD_RIGHT" },
	{ EVC_BTN_TRIGGER_HAPPY1, "BTN_TRIGGER_HAPPY1" },
	{ 0x2c1, "BTN_TRIGGER_HAPPY2" }, { 0x2c2, "BTN_TRIGGER_HAPPY3" },
	{ 0x2c3, "BTN_TRIGGER_HAPPY4" },
	{ 103, "KEY_UP" }, { 108, "KEY_DOWN" }, { 105, "KEY_LEFT" }, { 106, "KEY_RIGHT" },
	{ 28, "KEY_ENTER" }, { 1, "KEY_ESC" }, { 139, "KEY_MENU" },
	{ 224, "KEY_BRIGHTNESSDOWN" }, { 225, "KEY_BRIGHTNESSUP" },
};

const char *devtools_code_name(int code)
{
	size_t i;

	for (i = 0; i < sizeof CODES / sizeof CODES[0]; i++)
		if (CODES[i].code == code) return CODES[i].name;
	return NULL;
}

void devtools_code_text(int code, char *out, size_t n)
{
	const char *name = devtools_code_name(code);

	if (name) snprintf(out, n, "%s 0x%x", name, code);
	else snprintf(out, n, "0x%x", code);
}

void devtools_event_text(const dt_event *e, char *out, size_t n)
{
	switch (e->kind) {
	case DT_EV_DOWN:   snprintf(out, n, "Down"); break;
	case DT_EV_UP:     snprintf(out, n, "Up \xc2\xb7 %u ms", e->ms); break;
	case DT_EV_REPEAT: snprintf(out, n, "Repeat \xc2\xb7 %u ms", e->ms); break;
	}
}
