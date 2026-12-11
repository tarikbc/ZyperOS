/* SPDX-License-Identifier: GPL-2.0 */
/* The world brick-pad.c sees on a computer, for make check-brick-pad: its
 * device tree node (nodes.h, which brick-pad-check.py writes from dtc's
 * build of the tree), pins, the PIO's pull registers, the I2C bus and the
 * sticks' converters, the input device it makes, its work and its lock.
 * Included by harness.c (the driver as patch 0057 has it) and by trace.c
 * (that driver or the one before it, on the same world). */
#include <stdarg.h>

#include "kstub.h"
#include "nodes.h"

static int fails, checks;
#define CK(c, ...) do { checks++; if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* ---- the world the driver sees ---- */

static const struct knode *g_node;           /* the brick-pad node */
static struct device_node g_np = { "brick-pad" }, g_bus_np = { "twi3" };
static int g_level[256];                      /* each pin: 1 up, 0 a press */
static bool g_requested[256];
static u32 g_pio[0x400 / 4];
static struct i2c_adapter g_bus = { "twi3" };
static bool g_bus_there = true, g_bus_got, g_bus_put;
/* Each converter's reading, X and Y, as the four bytes give them, or a
 * failure */
static struct { u16 addr; u8 bytes[4]; bool fail; int reads; } g_conv[2] = { { 0x29 }, { 0x28 } };
static int g_bad_msgs;
static char g_log[4096];

static bool g_registered;
static struct input_dev g_input;
static bool g_key_cap[0x300];
/* Each event type the device says it sends (its evbit), and any code of a
 * type other than EV_KEY and EV_ABS */
static bool g_evbit[32];
static int g_other_caps;
static struct { bool set; int min, max, fuzz, flat; } g_abs[8];
static int g_key[0x300], g_absv[8], g_syncs;
static bool g_abs_seen[8];
static bool g_key_seen[0x300];

static const struct attribute_group *g_group;

struct workqueue_struct sfw = { "system_freezable_wq" }, sw = { "system_wq" };
struct workqueue_struct *system_freezable_wq = &sfw, *system_wq = &sw;
static struct delayed_work *g_work[4];
static int g_nwork;

static int g_mutex_held;
/* Whether a report must be inside the driver's report lock: patch 0057's
 * two polls share one input device; the driver before it had one poll and
 * no lock */
static bool g_lock_rule = true;

struct platform_driver *kstub_driver;

void kstub_log(const char *fmt, ...)
{
	va_list ap;
	size_t at = strlen(g_log);

	va_start(ap, fmt);
	vsnprintf(g_log + at, sizeof g_log - at, fmt, ap);
	va_end(ap);
}

/* ---- memory: freed at the end of each probe's case ---- */
static void *g_mem[64];
static int g_nmem;
static void (*g_action)(void *);
static void *g_action_data;

void *devm_kzalloc(struct device *d, size_t n, gfp_t f)
{
	(void)d; (void)f;
	return g_mem[g_nmem++] = calloc(1, n);
}

void *devm_kcalloc(struct device *d, size_t n, size_t s, gfp_t f)
{
	return devm_kzalloc(d, n * s, f);
}

int devm_add_action_or_reset(struct device *d, void (*fn)(void *), void *data)
{
	(void)d;
	g_action = fn;
	g_action_data = data;
	return 0;
}

int sysfs_create_group(struct kobject *k, const struct attribute_group *g)
{
	(void)k;
	g_group = g;
	return 0;
}

void sysfs_remove_group(struct kobject *k, const struct attribute_group *g)
{
	(void)k;
	if (g == g_group) g_group = NULL;
}

/* ---- the tree, from nodes.h ---- */
static const struct kprop *prop(const char *name)
{
	int i;

	for (i = 0; g_node && i < g_node->n; i++)
		if (!strcmp(g_node->p[i].name, name)) return &g_node->p[i];
	return NULL;
}

struct device_node *of_parse_phandle(const struct device_node *n, const char *name, int i)
{
	const struct kprop *p = prop(name);

	(void)n;
	return p && i == 0 && p->n == 1 ? &g_bus_np : NULL;
}

int of_property_read_u32_array(const struct device_node *n, const char *name, u32 *out, size_t count)
{
	const struct kprop *p = prop(name);

	(void)n;
	if (!p) return -EINVAL;
	if ((size_t)p->n < count) return -EOVERFLOW;
	memcpy(out, p->v, count * sizeof *out);
	return 0;
}

int of_property_read_u32(const struct device_node *n, const char *name, u32 *out)
{
	return of_property_read_u32_array(n, name, out, 1);
}

int of_property_read_u32_index(const struct device_node *n, const char *name, u32 i, u32 *out)
{
	const struct kprop *p = prop(name);

	(void)n;
	if (!p || (int)i >= p->n) return -EINVAL;
	*out = p->v[i];
	return 0;
}

int of_property_read_string_index(const struct device_node *n, const char *name, int i, const char **out)
{
	const struct kprop *p = prop(name);

	(void)n;
	if (!p || i >= p->ns) return -EINVAL;
	*out = p->s[i];
	return 0;
}

bool of_property_read_bool(const struct device_node *n, const char *name)
{
	(void)n;
	return prop(name) != NULL;
}

int of_property_count_u32_elems(const struct device_node *n, const char *name)
{
	const struct kprop *p = prop(name);

	(void)n;
	return p ? p->n : -EINVAL;
}

/* key-gpios: <&pio bank pin mux pull drive data> each, seven cells */
int of_gpio_named_count(struct device_node *n, const char *name)
{
	const struct kprop *p = prop(name);

	(void)n;
	return p ? p->n / 7 : -ENOENT;
}

int of_get_named_gpio_flags(struct device_node *n, const char *name, int i, enum of_gpio_flags *flags)
{
	const struct kprop *p = prop(name);
	const u32 *c;
	struct gpio_config *cfg = (struct gpio_config *)flags;

	(void)n;
	if (!p || i >= p->n / 7) return -EINVAL;
	c = &p->v[i * 7];
	/* sunxi_pinctrl_gpio_of_xlate: the config after the phandle's cells */
	if (cfg) {
		cfg->gpio = c[1] * 32 + c[2];
		cfg->mul_sel = c[3];
		cfg->pull = c[4];
		cfg->drv_level = c[5];
		cfg->data = c[6];
	}
	return (int)(c[1] * 32 + c[2]);
}

/* ---- pins and registers ---- */
int devm_gpio_request_one(struct device *d, unsigned gpio, unsigned long flags, const char *label)
{
	(void)d; (void)label;
	if (gpio >= 256 || g_requested[gpio] || flags != GPIOF_IN) return -EBUSY;
	g_requested[gpio] = true;
	return 0;
}

/* The driver before patch 0057's: the same, freed by hand */
int gpio_request_one(unsigned gpio, unsigned long flags, const char *label)
{
	return devm_gpio_request_one(NULL, gpio, flags, label);
}

void gpio_free(unsigned gpio)
{
	if (gpio < 256) g_requested[gpio] = false;
}

int gpio_get_value(unsigned gpio)
{
	return gpio < 256 && g_requested[gpio] ? g_level[gpio] : -1;
}

void __iomem *ioremap(unsigned long phys, size_t size)
{
	return phys == 0x0300b000 && size <= sizeof g_pio ? g_pio : NULL;
}

void iounmap(void __iomem *p) { (void)p; }

/* The pin's two bits of its bank's pull register (the A133's PIO: banks
 * 0x24 apart, PULL0 at 0x1c) */
static unsigned pull_of(int gpio)
{
	const int bank = gpio / 32, pin = gpio % 32;

	return g_pio[(bank * 0x24 + 0x1c + (pin / 16) * 4) / 4] >> ((pin % 16) * 2) & 3u;
}

/* ---- I2C ---- */
int i2c_transfer(struct i2c_adapter *a, struct i2c_msg *m, int n)
{
	int s;

	for (s = 0; s < 2; s++) {
		if (a != &g_bus || n != 2 || m[0].addr != g_conv[s].addr) continue;
		/* the register written, then four bytes read, as TrimUI's daemon
		 * does (I2C_RDWR) */
		if (m[0].flags != 0 || m[0].len != 1 || m[0].buf[0] != BRICKPAD_REG || m[1].addr != m[0].addr ||
		    m[1].flags != I2C_M_RD || m[1].len != 4) {
			g_bad_msgs++;
			return -EINVAL;
		}
		g_conv[s].reads++;
		if (g_conv[s].fail) return -ETIMEDOUT;
		memcpy(m[1].buf, g_conv[s].bytes, 4);
		return 2;
	}
	g_bad_msgs++;
	return -ENXIO;
}

struct i2c_adapter *of_get_i2c_adapter_by_node(struct device_node *n)
{
	if (n != &g_bus_np || !g_bus_there) return NULL;
	g_bus_got = true;
	return &g_bus;
}

void i2c_put_adapter(struct i2c_adapter *a)
{
	if (a == &g_bus) g_bus_put = true;
}

static void reading(int s, unsigned x, unsigned y)
{
	g_conv[s].bytes[0] = (u8)(x >> 8);
	g_conv[s].bytes[1] = (u8)x;
	g_conv[s].bytes[2] = (u8)(y >> 8);
	g_conv[s].bytes[3] = (u8)y;
}

/* ---- input ---- */
struct input_dev *devm_input_allocate_device(struct device *d)
{
	(void)d;
	memset(&g_input, 0, sizeof g_input);
	return &g_input;
}

struct input_dev *input_allocate_device(void)
{
	return devm_input_allocate_device(NULL);
}

void input_free_device(struct input_dev *i) { (void)i; }
void input_unregister_device(struct input_dev *i) { (void)i; g_registered = false; }

int input_register_device(struct input_dev *i)
{
	g_registered = i == &g_input;
	return 0;
}

void input_set_capability(struct input_dev *i, unsigned type, unsigned code)
{
	(void)i;
	if (type < 32) g_evbit[type] = true;
	if (type == EV_KEY && code < 0x300) g_key_cap[code] = true;
	else if (type != EV_ABS) g_other_caps++;
}

void input_set_abs_params(struct input_dev *i, unsigned axis, int min, int max, int fuzz, int flat)
{
	g_evbit[EV_ABS] = true;
	(void)i;
	if (axis < 8) {
		g_abs[axis].set = true;
		g_abs[axis].min = min;
		g_abs[axis].max = max;
		g_abs[axis].fuzz = fuzz;
		g_abs[axis].flat = flat;
	}
}

void input_report_key(struct input_dev *i, unsigned code, int value)
{
	(void)i;
	CK(!g_lock_rule || g_mutex_held == 1, "a key reported inside the report lock");
	if (code < 0x300) {
		g_key[code] = value;
		g_key_seen[code] = true;
	}
}

void input_report_abs(struct input_dev *i, unsigned code, int value)
{
	(void)i;
	CK(!g_lock_rule || g_mutex_held == 1, "an axis reported inside the report lock");
	if (code < 8) {
		g_absv[code] = value;
		g_abs_seen[code] = true;
	}
}

void input_sync(struct input_dev *i)
{
	(void)i;
	g_syncs++;
}

/* ---- work ---- */
bool queue_delayed_work(struct workqueue_struct *wq, struct delayed_work *w, unsigned long delay)
{
	int i;

	for (i = 0; i < g_nwork && g_work[i] != w; i++) ;
	if (i == g_nwork && g_nwork < 4) g_work[g_nwork++] = w;
	if (w->pending) return false;
	w->pending = true;
	w->wq = wq;
	w->delay = delay;
	return true;
}

bool cancel_delayed_work_sync(struct delayed_work *w)
{
	const bool was = w->pending;

	w->pending = false;
	return was;
}

/* Every pending work once, as its workqueue would after its delay */
static void run_work(void)
{
	struct delayed_work *due[4];
	int i, n = 0;

	for (i = 0; i < g_nwork; i++)
		if (g_work[i]->pending) due[n++] = g_work[i];
	for (i = 0; i < n; i++) {
		due[i]->pending = false;
		due[i]->fn(&due[i]->work);
	}
}

static int pending(unsigned long *delay, bool *freezable)
{
	int i, n = 0;

	for (i = 0; i < g_nwork; i++)
		if (g_work[i]->pending) {
			n++;
			if (delay) delay[n - 1] = g_work[i]->delay;
			if (freezable) freezable[n - 1] = g_work[i]->wq == system_freezable_wq;
		}
	return n;
}

void mutex_lock(struct mutex *m) { m->held++; g_mutex_held++; }
void mutex_unlock(struct mutex *m) { m->held--; g_mutex_held--; }

