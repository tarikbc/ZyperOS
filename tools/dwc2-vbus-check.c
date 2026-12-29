/* SPDX-License-Identifier: GPL-3.0-only */
/* tools/dwc2-vbus-check.sh's bench: the driver's own two functions that turn
 * the port's 5 V on and off (driver.h, out of the kernel patch), under the
 * two paths of drivers/usb/dwc2/hcd.c that call them, in an order forced step
 * by step: the root hub's resume, which looks at the mode at its start alone,
 * and the role's switch to a device. */
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>

struct mutex { pthread_mutex_t m; };
struct regulator { int on, ons, offs, fail; };
struct dwc2_hsotg {
	struct regulator *vbus_supply;
	bool vbus_supply_enabled;
	struct mutex vbus_supply_lock;
	void *role_sw;
	atomic_uint gotgctl;
};
#define GOTGCTL 0
#define GOTGCTL_CONID_B (1u << 16)

static atomic_int role_waits, role_done;
static _Thread_local int is_role;
static void (*in_enable)(struct dwc2_hsotg *);
static struct dwc2_hsotg *in_enable_of;

__attribute__((unused)) static unsigned dwc2_readl(struct dwc2_hsotg *h, int reg)
{
	(void)reg;
	return atomic_load(&h->gotgctl);
}

__attribute__((unused)) static void mutex_lock(struct mutex *m)
{
	if (is_role) role_waits = 1;
	pthread_mutex_lock(&m->m);
}

__attribute__((unused)) static void mutex_unlock(struct mutex *m)
{
	pthread_mutex_unlock(&m->m);
}

static int regulator_enable(struct regulator *r)
{
	if (r->fail) return -5;
	r->on++;
	r->ons++;
	if (in_enable) in_enable(in_enable_of);
	return 0;
}

static int regulator_disable(struct regulator *r)
{
	r->on--;
	r->offs++;
	return 0;
}

#include "driver.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad = 1; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The role's switch: the ID reads B, and only then the 5 V off
 * (dwc2_conn_id_status_change) */
static void to_device(struct dwc2_hsotg *h)
{
	atomic_store(&h->gotgctl, GOTGCTL_CONID_B);
	dwc2_vbus_supply_exit(h);
}

static void to_host(struct dwc2_hsotg *h)
{
	atomic_store(&h->gotgctl, 0);
	dwc2_vbus_supply_init(h);
}

/* The resume (_dwc2_hcd_resume): the mode, then the time without the lock
 * (`between`), then the 5 V on */
static void resume(struct dwc2_hsotg *h, void (*between)(struct dwc2_hsotg *))
{
	if (atomic_load(&h->gotgctl) & GOTGCTL_CONID_B) return;
	if (between) between(h);
	dwc2_vbus_supply_init(h);
}

static pthread_t role;
static void *role_run(void *h)
{
	is_role = 1;
	to_device(h);
	role_done = 1;
	return NULL;
}

/* The role's switch while the regulator is on its way on, as far as it gets:
 * to its end, or to the lock */
static void role_meets_enable(struct dwc2_hsotg *h)
{
	in_enable = NULL;
	pthread_create(&role, NULL, role_run, h);
	while (!role_done && !role_waits) sched_yield();
}

static struct dwc2_hsotg port(struct regulator *r, void *sw, unsigned id)
{
	struct dwc2_hsotg h = { .vbus_supply = r, .role_sw = sw };

	pthread_mutex_init(&h.vbus_supply_lock.m, NULL);
	h.gotgctl = id;
	return h;
}

int main(void)
{
	int sw;
	struct regulator r = { 0 };
	struct dwc2_hsotg h = port(&r, &sw, 0);

	resume(&h, NULL);
	CHECK(r.on == 1, "a host's hub that wakes has no 5 V");
	resume(&h, NULL);
	CHECK(r.ons == 1, "the 5 V turned on twice");
	to_device(&h);
	CHECK(r.on == 0, "a device with 5 V on");
	to_host(&h);
	CHECK(r.on == 1, "a host again without 5 V");

	/* the hub asleep, its 5 V off, and the role changed as it wakes */
	dwc2_vbus_supply_exit(&h);
	resume(&h, to_device);
	CHECK(r.on == 0, "the hub's resume left a device's 5 V on");
	to_host(&h);
	CHECK(r.on == 1, "a host after that without 5 V");

	/* the role changed in the regulator's own time */
	dwc2_vbus_supply_exit(&h);
	in_enable = role_meets_enable;
	in_enable_of = &h;
	resume(&h, NULL);
	pthread_join(role, NULL);
	CHECK(r.on == 0, "the 5 V on their way on stayed on in a device");
	to_host(&h);
	CHECK(r.on == 1, "a host after that without 5 V, too");

	/* a regulator that says no is tried again */
	dwc2_vbus_supply_exit(&h);
	r.fail = 1;
	CHECK(dwc2_vbus_supply_init(&h) == -5 && !h.vbus_supply_enabled, "a regulator's no is lost");
	r.fail = 0;
	CHECK(dwc2_vbus_supply_init(&h) == 0 && r.on == 1, "no 5 V after a regulator's no");

	/* no role switch: the ID says nothing; and no supply at all */
	r = (struct regulator){ 0 };
	h = port(&r, NULL, GOTGCTL_CONID_B);
	dwc2_vbus_supply_init(&h);
	CHECK(r.on == 1, "a host for good without 5 V");
	h = port(NULL, &sw, 0);
	CHECK(dwc2_vbus_supply_init(&h) == 0 && dwc2_vbus_supply_exit(&h) == 0, "no supply is a fault");
	return bad;
}
