/* SPDX-License-Identifier: GPL-2.0 */
/* Just enough of Linux 4.9's kernel API for brick-pad.c to build on a
 * computer, as patch 0057 leaves it and as the patches before it had it,
 * every call recorded or answered by harness.c and trace.c:
 * make check-brick-pad (plastron/scripts/brick-pad-check.py). Each
 * linux/<name>.h here includes this. */
#ifndef KSTUB_H
#define KSTUB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/types.h>

#define EPROBE_DEFER 517

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint32_t gfp_t;
#define GFP_KERNEL 0
#define PAGE_SIZE 4096
#define __iomem
#define __init
#define __exit
#define __maybe_unused __attribute__((unused))

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define container_of(p, t, m) ((t *)((char *)(p) - offsetof(t, m)))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define clamp(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x, v) ((x) = (v))
#define scnprintf snprintf

static inline int kstrtouint(const char *s, unsigned int base, unsigned int *out)
{
	char *end;
	unsigned long v;

	if (!*s || *s == '-') return -EINVAL;
	v = strtoul(s, &end, base);
	if (*end == '\n') end++;
	if (*end) return -EINVAL;
	*out = (unsigned int)v;
	return 0;
}

/* ---- the device model ---- */
struct kobject { int unused; };
struct device_node;
struct device {
	struct device_node *of_node;
	struct kobject kobj;
	void *drvdata;
};
struct platform_device { struct device dev; };
static inline void *dev_get_drvdata(struct device *d) { return d->drvdata; }
static inline void platform_set_drvdata(struct platform_device *p, void *d) { p->dev.drvdata = d; }
static inline void *platform_get_drvdata(struct platform_device *p) { return p->dev.drvdata; }

void kstub_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#define pr_err(...) kstub_log(__VA_ARGS__)
#define dev_err(d, ...) kstub_log(__VA_ARGS__)
#define dev_info(d, ...) kstub_log(__VA_ARGS__)
#define dev_err_ratelimited(d, ...) kstub_log(__VA_ARGS__)

void *devm_kzalloc(struct device *d, size_t n, gfp_t f);
void *devm_kcalloc(struct device *d, size_t n, size_t s, gfp_t f);
int devm_add_action_or_reset(struct device *d, void (*fn)(void *), void *data);

struct attribute { const char *name; unsigned short mode; };
struct device_attribute {
	struct attribute attr;
	ssize_t (*show)(struct device *, struct device_attribute *, char *);
	ssize_t (*store)(struct device *, struct device_attribute *, const char *, size_t);
};
#define __ATTR(n, m, s, st) { .attr = { .name = #n, .mode = m }, .show = s, .store = st }
struct attribute_group { struct attribute **attrs; };
int sysfs_create_group(struct kobject *k, const struct attribute_group *g);
void sysfs_remove_group(struct kobject *k, const struct attribute_group *g);

struct dev_pm_ops { int (*suspend)(struct device *); int (*resume)(struct device *); };
#define SIMPLE_DEV_PM_OPS(name, s, r) const struct dev_pm_ops name = { .suspend = s, .resume = r }

struct of_device_id { char compatible[128]; };
struct platform_driver {
	int (*probe)(struct platform_device *);
	int (*remove)(struct platform_device *);
	struct { const char *name; const struct of_device_id *of_match_table; const struct dev_pm_ops *pm; } driver;
};
extern struct platform_driver *kstub_driver;
#define module_platform_driver(d) struct platform_driver *kstub_driver = &(d)
#define MODULE_DEVICE_TABLE(t, n)
/* The driver before patch 0057: a module that starts itself */
#define module_init(f) int (*kstub_init)(void) = f
#define module_exit(f) void (*kstub_exit)(void) = f
#define MODULE_DESCRIPTION(s)
#define MODULE_LICENSE(s)

/* ---- the device tree ---- */
struct device_node { const char *name; };
struct device_node *of_parse_phandle(const struct device_node *n, const char *prop, int i);
static inline void of_node_put(struct device_node *n) { (void)n; }
int of_property_read_u32(const struct device_node *n, const char *prop, u32 *out);
int of_property_read_u32_array(const struct device_node *n, const char *prop, u32 *out, size_t count);
int of_property_read_u32_index(const struct device_node *n, const char *prop, u32 i, u32 *out);
int of_property_read_string_index(const struct device_node *n, const char *prop, int i, const char **out);
bool of_property_read_bool(const struct device_node *n, const char *prop);
int of_property_count_u32_elems(const struct device_node *n, const char *prop);
enum of_gpio_flags { OF_GPIO_ACTIVE_LOW = 1 };
int of_gpio_named_count(struct device_node *n, const char *prop);
int of_get_named_gpio_flags(struct device_node *n, const char *prop, int i, enum of_gpio_flags *flags);

/* ---- sunxi's gpio_config, which its of_xlate fills ---- */
struct gpio_config { u32 data, gpio, mul_sel, pull, drv_level; };
#define GPIO_PULL_DEFAULT ((u32)-1)

/* ---- GPIO ---- */
#define GPIOF_IN 1
int devm_gpio_request_one(struct device *d, unsigned gpio, unsigned long flags, const char *label);
int gpio_request_one(unsigned gpio, unsigned long flags, const char *label);
void gpio_free(unsigned gpio);
int gpio_get_value(unsigned gpio);

/* ---- registers ---- */
void __iomem *ioremap(unsigned long phys, size_t size);
void iounmap(void __iomem *p);
static inline u32 readl(const volatile void __iomem *p) { return *(const volatile u32 *)p; }
static inline void writel(u32 v, volatile void __iomem *p) { *(volatile u32 *)p = v; }

/* ---- I2C ---- */
struct i2c_adapter { char name[48]; };
struct i2c_msg { u16 addr, flags, len; u8 *buf; };
#define I2C_M_RD 1
int i2c_transfer(struct i2c_adapter *a, struct i2c_msg *m, int n);
struct i2c_adapter *of_get_i2c_adapter_by_node(struct device_node *n);
void i2c_put_adapter(struct i2c_adapter *a);

/* ---- input ---- */
#define EV_KEY 1
#define EV_ABS 3
#define ABS_X 0
#define ABS_Y 1
#define ABS_RX 3
#define ABS_RY 4
#define BUS_HOST 0x19
struct input_id { u16 bustype; };
struct input_dev { const char *name, *phys; struct input_id id; };
struct input_dev *devm_input_allocate_device(struct device *d);
struct input_dev *input_allocate_device(void);
void input_free_device(struct input_dev *i);
void input_unregister_device(struct input_dev *i);
int input_register_device(struct input_dev *i);
void input_set_capability(struct input_dev *i, unsigned type, unsigned code);
void input_set_abs_params(struct input_dev *i, unsigned axis, int min, int max, int fuzz, int flat);
void input_report_key(struct input_dev *i, unsigned code, int value);
void input_report_abs(struct input_dev *i, unsigned code, int value);
void input_sync(struct input_dev *i);

/* ---- work ---- */
struct work_struct { int unused; };
struct workqueue_struct { const char *name; };
struct delayed_work {
	struct work_struct work;
	void (*fn)(struct work_struct *);
	struct workqueue_struct *wq;
	unsigned long delay;
	bool pending;
};
extern struct workqueue_struct *system_freezable_wq, *system_wq;
#define INIT_DELAYED_WORK(w, f) ((w)->fn = (f), (w)->pending = false, (w)->wq = NULL)
#define to_delayed_work(w) container_of(w, struct delayed_work, work)
bool queue_delayed_work(struct workqueue_struct *wq, struct delayed_work *w, unsigned long delay);
static inline bool schedule_delayed_work(struct delayed_work *w, unsigned long delay)
{
	return queue_delayed_work(system_wq, w, delay);
}
bool cancel_delayed_work_sync(struct delayed_work *w);
static inline unsigned long msecs_to_jiffies(unsigned ms) { return ms; }

/* ---- a mutex, held count only ---- */
struct mutex { int held; };
#define mutex_init(m) ((m)->held = 0)
void mutex_lock(struct mutex *m);
void mutex_unlock(struct mutex *m);

#endif
