/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * railnote: what a TrimUI Brick's supplies, clocks and heat were in the last
 * two seconds before everything stopped (Board #225). A test card's program,
 * not a release's.
 *
 * Every EACH_S it writes one record into the RTC's general-purpose words 0,
 * 1 and 3, which keep it through the power chip's cut with the battery in,
 * where the RAM keeps nothing and the card was not given the last lines. At
 * the next start it says that record in the kernel's log, beside hwdog's own
 * (word 4 its last pet, word 7 its note). TrimUI's and our boot loaders use
 * words 2, 5 and 6 only.
 *
 * Word 3 is lent to the kernel's corewatch: a core that finds another one
 * stopped writes there which, and where it was. A record with that word is
 * said without its battery and memory, and from then on nothing more is noted.
 * A core that came back when it was called leaves such a word too (0x2b): then
 * words 0 and 1 go on.
 *
 * And with -m it changes one thing from one start to the next, so a session
 * that stops says which of the two setups it had: the system and GPU supply
 * (the AXP2202's DCDC2) always in PWM, as TrimUI has it, or free to switch
 * by the load, as ZyperOS had it so far. The voltage is the kernel's own in
 * both (patch 0072). The setup of the session before is in its record; the
 * first start has PWM.
 *
 *   railnote [-m] NVMEM I2C
 *
 *   word 0  31:16 seconds since the start / 2, 15 the supply always in PWM,
 *           14:8 its voltage code (REG 84h), 7:0 a sum over the others
 *   word 1  31:24 CPU supply / 10 mV, 23:16 CPU clock / 8 MHz, 15:8 CPU C, 7:0 GPU C
 *   word 3  31:24 battery / 20 mV, 23:16 memory free / 4 MB, 15:8 GPU clock / 8 MHz,
 *           7:0 battery's current / 20 mA + 128. Or corewatch's, by 31:24
 *           being 0x2a, 0.84 V (0x2b for one that came back), which no
 *           battery has here: 23:22 the core,
 *           21:16 its step, 15:8 its interrupt (255 none), 7:4 the cores
 *           that stood, 3 it still took interrupts, 2 the CPU's speed was
 *           changing, 1:0 the core that saw it
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define EACH_S     2
#define AXP_ADDR   0x34
#define AXP_MODE   0x81        /* bit 3: DCDC2 always in PWM */
#define AXP_DCDC2  0x84        /* bits 6:0 its voltage */
#define PWM_BIT    0x08
#define DEBUG_DIR  "/run/railnote"

static const char *g_kmsg = "/dev/kmsg";
static int g_axp = -1;

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
	char line[400];
	va_list ap;
	int n = snprintf(line, sizeof line, "<13>railnote: "), fd;

	va_start(ap, fmt);
	n += vsnprintf(line + n, sizeof line - (size_t)n - 1, fmt, ap);
	va_end(ap);
	if (n > (int)sizeof line - 2) n = (int)sizeof line - 2;
	line[n++] = '\n';
	if ((fd = open(g_kmsg, O_WRONLY | O_APPEND | O_CLOEXEC)) >= 0) {
		if (write(fd, line, (size_t)n) < 0) { /* nowhere else to say it */ }
		close(fd);
	}
}

/* The pure half: records in and out of their words */
struct rec { unsigned s, dcdc2, cpu_mv, cpu_mhz, cpu_c, gpu_c, batt_mv, free_mb, gpu_mhz; int batt_ma; bool pwm; };

static unsigned clip(long v, long max) { return (unsigned)(v < 0 ? 0 : v > max ? max : v); }

static uint8_t sum(const uint32_t *w, int n)
{
	uint8_t s = 0x5a;
	int i;

	for (i = 0; i < n; i++) s = (uint8_t)(s * 3 + (w[i] >> 24) + (w[i] >> 16) + (w[i] >> 8) + w[i]);
	return s;
}

static void rec_pack(const struct rec *r, uint32_t w[3])
{
	w[1] = clip(r->cpu_mv / 10, 255) << 24 | clip(r->cpu_mhz / 8, 255) << 16 | clip(r->cpu_c, 255) << 8 | clip(r->gpu_c, 255);
	w[2] = clip(r->batt_mv / 20, 255) << 24 | clip(r->free_mb / 4, 255) << 16 | clip(r->gpu_mhz / 8, 255) << 8 |
	       clip(r->batt_ma / 20 + 128, 255);
	w[0] = clip(r->s / 2, 65535) << 16 | (r->pwm ? 0x8000u : 0) | (r->dcdc2 & 0x7f) << 8;
	w[0] |= sum(w, 3);
}

static void rec_fields(uint32_t w0, uint32_t w1, uint32_t w3, struct rec *r)
{
	*r = (struct rec){ .s = (w0 >> 16) * 2, .pwm = w0 >> 15 & 1, .dcdc2 = w0 >> 8 & 0x7f,
		.cpu_mv = (w1 >> 24) * 10, .cpu_mhz = (w1 >> 16 & 0xff) * 8, .cpu_c = w1 >> 8 & 0xff, .gpu_c = w1 & 0xff,
		.batt_mv = (w3 >> 24) * 20, .free_mb = (w3 >> 16 & 0xff) * 4, .gpu_mhz = (w3 >> 8 & 0xff) * 8,
		.batt_ma = ((int)(w3 & 0xff) - 128) * 20 };
}

static bool rec_unpack(const uint32_t in[3], struct rec *r)
{
	uint32_t w[3] = { in[0] & ~0xffu, in[1], in[2] };

	if (sum(w, 3) != (in[0] & 0xff)) return false;
	rec_fields(w[0], w[1], w[2], r);
	return true;
}

/* The AXP2202's DCDC2: 0.5 to 1.2 V in 10 mV steps, then 20 mV to 1.54 V */
static unsigned dcdc2_mv(unsigned code) { return code <= 70 ? 500 + code * 10 : 1220 + (code - 71) * 20; }

/* corewatch's word, its steps as the kernel's include/linux/corewatch.h has them */
static bool is_back(uint32_t w) { return w >> 24 == 0x2b; }
static bool is_watch(uint32_t w) { return w >> 24 == 0x2a || is_back(w); }

static const char *step_name(unsigned step)
{
	static const char *const names[] = { "no step", "idle in WFI", "idle, a deeper state asked of the firmware",
		"the GPU power unit's interrupt, its status", "the GPU's core power off, isolating it",
		"the GPU's core power off, the switch", "the GPU's core power on, the switches",
		"the GPU's core power on, isolation out", "the GPU power unit's answer", "the GPU's clock register" };

	return step < sizeof names / sizeof *names ? names[step] : "a step not known here";
}

static int watch_text(uint32_t w, char *out, size_t size)
{
	return snprintf(out, size, "core %u %s: %s; interrupt %u%s; cores standing 0x%x%s; seen by core %u (word %08x)",
		(unsigned)(w >> 22 & 3), is_back(w) ? "stood for 5 s and came back when it was called"
		: w & 8 ? "lost its timer and still took interrupts" : "stopped", step_name(w >> 16 & 63),
		(unsigned)(w >> 8 & 255), (w >> 8 & 255) == 255 ? " (none)" : "", (unsigned)(w >> 4 & 15),
		w & 4 ? "; the CPU's speed was changing" : "", (unsigned)(w & 3), (unsigned)w);
}

static bool pwm_next(bool have, bool before) { return !have || !before; }

/* The handheld's half */
static long file_long(const char *path, long none)
{
	char b[32];
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0) return none;
	n = read(fd, b, sizeof b - 1);
	close(fd);
	if (n <= 0) return none;
	b[n] = '\0';
	return strtol(b, NULL, 10);
}

static int axp_read(uint8_t reg)
{
	uint8_t v = 0;
	struct i2c_msg m[2] = { { AXP_ADDR, 0, 1, &reg }, { AXP_ADDR, I2C_M_RD, 1, &v } };
	struct i2c_rdwr_ioctl_data d = { m, 2 };

	return ioctl(g_axp, I2C_RDWR, &d) == 2 ? v : -1;
}

static bool axp_write(uint8_t reg, uint8_t v)
{
	uint8_t b[2] = { reg, v };
	struct i2c_msg m = { AXP_ADDR, 0, 2, b };
	struct i2c_rdwr_ioctl_data d = { &m, 1 };

	return ioctl(g_axp, I2C_RDWR, &d) == 1;
}

/* DIR's first entry whose FILE starts with WANT, as DIR/entry/LEAF */
static bool named(char *out, size_t size, const char *dir, const char *file, const char *want, const char *leaf)
{
	char p[300], b[64];
	struct dirent *e;
	bool found = false;
	DIR *d = opendir(dir);

	while (d && !found && (e = readdir(d))) {
		int fd;
		ssize_t n;

		if (e->d_name[0] == '.') continue;
		if (snprintf(p, sizeof p, "%s/%s/%s", dir, e->d_name, file) >= (int)sizeof p) continue;
		if ((fd = open(p, O_RDONLY | O_CLOEXEC)) < 0) continue;
		n = read(fd, b, sizeof b - 1);
		close(fd);
		b[n > 0 ? n : 0] = '\0';
		found = !strncmp(b, want, strlen(want)) && snprintf(out, size, "%s/%s/%s", dir, e->d_name, leaf) < (int)size;
	}
	if (d) closedir(d);
	if (!found) out[0] = '\0';
	return found;
}

static long mem_free_mb(void)
{
	char b[512], *p;
	int fd = open("/proc/meminfo", O_RDONLY | O_CLOEXEC);
	ssize_t n = fd < 0 ? -1 : read(fd, b, sizeof b - 1);

	if (fd >= 0) close(fd);
	b[n > 0 ? n : 0] = '\0';
	return (p = strstr(b, "MemAvailable:")) ? strtol(p + 13, NULL, 10) / 1024 : 0;
}

int main(int argc, char **argv)
{
	static char cpu_uv[300], cpu_t[300], gpu_t[300], batt_v[300], batt_i[300];
	uint32_t w[8];
	struct rec r;
	struct timespec t;
	bool alternate = argc > 1 && !strcmp(argv[1], "-m"), have, pwm;
	int nv, mode, i;

	argv += alternate;
	argc -= alternate;
	if (argc != 3) return 2;
	if ((nv = open(argv[1], O_RDWR | O_CLOEXEC)) < 0 || pread(nv, w, sizeof w, 0) != sizeof w) {
		say("%s not read (%s): nothing kept", argv[1], strerror(errno));
		return 1;
	}
	have = rec_unpack((uint32_t[3]){ w[0], w[1], w[3] }, &r);
	if (is_watch(w[3])) {
		char text[300];

		/* Words 0 and 1 stand, but their sum was over the battery's too */
		rec_fields(w[0], w[1], 0, &r);
		have = true;
		watch_text(w[3], text, sizeof text);
		say("the session before %s: %s", is_back(w[3]) ? "had a core that stood" : "ended in a stopped core", text);
		say("the session before, last noted %u s after its start: system and GPU supply %u mV, %s; CPU %u mV "
		    "at %u MHz, %u C; GPU %u C; battery and memory not kept", r.s, dcdc2_mv(r.dcdc2),
		    r.pwm ? "always PWM" : "by the load", r.cpu_mv, r.cpu_mhz, r.cpu_c, r.gpu_c);
	} else if (have) {
		say("the session before, last noted %u s after its start: system and GPU supply %u mV, %s; CPU %u mV "
		    "at %u MHz, %u C; GPU %u MHz, %u C; battery %u mV, %d mA; %u MB free",
		    r.s, dcdc2_mv(r.dcdc2), r.pwm ? "always PWM" : "by the load", r.cpu_mv, r.cpu_mhz, r.cpu_c, r.gpu_mhz,
		    r.gpu_c, r.batt_mv, r.batt_ma, r.free_mb);
	} else {
		r = (struct rec){ 0 };
		say("no record of the session before (%08x %08x %08x)", w[0], w[1], w[3]);
	}
	if ((g_axp = open(argv[2], O_RDWR | O_CLOEXEC)) < 0 || (mode = axp_read(AXP_MODE)) < 0) {
		say("the power chip not read on %s (%s): nothing kept", argv[2], strerror(errno));
		/* Said once: no note goes over a watch's word in this session */
		w[3] = 0;
		if (pwrite(nv, &w[3], 4, 12) != 4) say("the old word stays (%s)", strerror(errno));
		return 1;
	}
	if (alternate) {
		pwm = pwm_next(have, r.pwm);
		if (!axp_write(AXP_MODE, (uint8_t)(pwm ? mode | PWM_BIT : mode & ~PWM_BIT)))
			say("the supply's mode not set (%s)", strerror(errno));
		mode = axp_read(AXP_MODE);
	}
	say("this session: system and GPU supply %u mV, %s (REG 81h 0x%02x)", dcdc2_mv((unsigned)axp_read(AXP_DCDC2) & 0x7f),
	    mode >= 0 && mode & PWM_BIT ? "always PWM" : "by the load", (unsigned)mode & 0xff);
	mkdir(DEBUG_DIR, 0700);
	if (mount("debugfs", DEBUG_DIR, "debugfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) && errno != EBUSY)
		say("no debugfs (%s): the GPU's clock not noted", strerror(errno));
	named(cpu_t, sizeof cpu_t, "/sys/class/thermal", "type", "cpu_thermal", "temp");
	named(gpu_t, sizeof gpu_t, "/sys/class/thermal", "type", "gpu_thermal", "temp");
	named(batt_v, sizeof batt_v, "/sys/class/power_supply", "type", "Battery", "voltage_now");
	named(batt_i, sizeof batt_i, "/sys/class/power_supply", "type", "Battery", "current_now");
	if (daemon(0, 0)) return 1;
	for (i = 0;; i++) {
		int v = axp_read(AXP_DCDC2);
		uint32_t o[3];

		/* The CPU's supply registers late in the start on some boards */
		if (!cpu_uv[0] && i < 15) named(cpu_uv, sizeof cpu_uv, "/sys/class/regulator", "name", "tcs4838-dcdc0", "microvolts");
		mode = axp_read(AXP_MODE);
		clock_gettime(CLOCK_MONOTONIC, &t);
		r = (struct rec){ .s = (unsigned)t.tv_sec, .pwm = mode >= 0 && mode & PWM_BIT, .dcdc2 = v < 0 ? 0 : (unsigned)v & 0x7f,
			.cpu_mv = clip(file_long(cpu_uv, 0) / 1000, 5000),
			.cpu_mhz = clip(file_long("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", 0) / 1000, 4000),
			.cpu_c = clip(file_long(cpu_t, 0) / 1000, 255), .gpu_c = clip(file_long(gpu_t, 0) / 1000, 255),
			.batt_mv = clip(file_long(batt_v, 0) / 1000, 5100), .free_mb = clip(mem_free_mb(), 1020),
			.gpu_mhz = clip(file_long(DEBUG_DIR "/clk/pll_gpu/clk_rate", 0) / 1000000, 2040),
			.batt_ma = (int)(file_long(batt_i, 0) / 1000) };
		rec_pack(&r, o);
		/* A core stopped in this session: its word stays (the first round's is the session before's) */
		if (i && pread(nv, w, 4, 12) == 4 && is_watch(w[0])) {
			if (!is_back(w[0])) return 0;
			o[2] = w[0];
		}
		if (pwrite(nv, &o[1], 4, 4) != 4 || pwrite(nv, &o[2], 4, 12) != 4 || pwrite(nv, &o[0], 4, 0) != 4) return 1;
		if (!i) say("noted every %d s: CPU supply %s, heat %s %s, battery %s", EACH_S, cpu_uv, cpu_t, gpu_t, batt_v);
		sleep(EACH_S);
	}
}
