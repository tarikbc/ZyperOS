/* Why a port closed (src/portwhy.c), on lines of real runs: most of these are
 * from players' logs and from PortMaster ports on a Pixel 2, an R36S and a
 * Smart Pro. The ones marked "form" are as the program that writes them has
 * them in its source, with no run of it in a log yet.
 *
 *     make check-portwhy
 *
 * With file names it says what it reads in each, a run at a time:
 *
 *     build-native/portwhy-check LOG... */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/portwhy.h"

static int fails, count;

static const char *const NAMES[] = {
	"no cause", "library", "the port's library too old", "the system's library too old", "runtime",
	"RetroArch", "PortMaster", "memory", "files", "crash",
};

static void is(const char *text, portwhy_cause cause, const char *name)
{
	portwhy w = { 0 };

	count++;
	portwhy_text(&w, text);
	if (w.cause == cause && !strcmp(w.name, name)) return;
	printf("  FAIL %s \"%s\", not %s \"%s\": %.120s\n", NAMES[w.cause], w.name, NAMES[cause], name, text);
	fails++;
}

#define P "/mnt/SDCARD/Roms/Ports/"
#define NOFILE "No such file or directory"
#define LOADING ": error while loading shared libraries: "
#define CANNOT ": cannot open shared object file: " NOFILE

/* A log, one run after the other as launch.sh writes them */
static int read_log(const char *path)
{
	static char l[8192];
	FILE *f = fopen(path, "r");
	portwhy w = { 0 };
	char port[256] = "(before a port)";
	int c, n = 0;

	if (!f) { perror(path); return 1; }
	for (;;) {
		c = fgetc(f);
		if (c != '\n' && c != EOF) {
			if (n < (int)sizeof l - 1) l[n++] = (char)c;
			continue;
		}
		l[n] = 0;
		portwhy_line(&w, l, (size_t)n);
		if (!strncmp(l, "port: ", 6) || c == EOF) {
			if (w.cause) printf("%s\t%s\t%s\t%s\n", path, port, NAMES[w.cause], w.name);
			memset(&w, 0, sizeof w);
			snprintf(port, sizeof port, "%s", l);
		}
		n = 0;
		if (c == EOF) break;
	}
	fclose(f);
	return 0;
}

int main(int argc, char **argv)
{
	int i, bad = 0;
	char big[3000];

	if (argc > 1) {
		for (i = 1; i < argc; i++) bad |= read_log(argv[i]);
		return bad;
	}
	printf("check-portwhy:\n");

	/* The loader: a library nobody has */
	is("./nblood" LOADING "libFLAC.so.8" CANNOT "\n", PORTWHY_LIBRARY, "libFLAC.so.8");
	is("bin/blupimania" LOADING "libwebpdemux.so.2" CANNOT, PORTWHY_LIBRARY, "libwebpdemux.so.2");
	is("/roms/ports/xmoto/xmoto" LOADING "libbz2.so.1.0" CANNOT "\r\n", PORTWHY_LIBRARY, "libbz2.so.1.0");
	is("./tecnoballz" LOADING "libpulse-simple.so.0" CANNOT "\n"
	   "/roms/ports/PortMaster/funcs.txt: line 140:  5307 Killed                  $GPTOKEYB \"tecnoballz\" -c \"./tecnoballz.gptk\"\n",
	   PORTWHY_LIBRARY, "libpulse-simple.so.0");
	/* and one too old: the port's (form), then the system's (form) */
	is("./game: /roms/ports/game/libs/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by ./game)",
	   PORTWHY_OLD_PORT, "libstdc++.so.6");
	is("./game: /lib/libc.so.6: version `GLIBC_2.99' not found (required by ./game)",
	   PORTWHY_OLD_SYSTEM, "libc.so.6");
	is("/roms/ports/a b/game: /usr/lib/libstdc++.so.6: version `GLIBCXX_3.4.99' not found (required by /roms/ports/a b/libs/libx.so.1)",
	   PORTWHY_OLD_SYSTEM, "libstdc++.so.6");

	/* A runtime that is not on the card */
	is(P "Charge Kid.sh: line 62: frt_3.2.3: command not found\n"
	   "umount: can't unmount /mnt/SDCARD/.userdata/smartpro/godot: Invalid argument\n", PORTWHY_RUNTIME, "frt_3.2.3");
	is(P "Ocean's Heart.sh: line 58: solarus-1.6.5: command not found", PORTWHY_RUNTIME, "solarus-1.6.5");
	is(P "Cave Crawler 2.sh: line 80: /tmp/weston/westonwrap.sh: " NOFILE, PORTWHY_RUNTIME, "weston");
	is("env: can't execute '/tmp/weston/westonwrap.sh': " NOFILE, PORTWHY_RUNTIME, "weston");
	is("mount: mounting /roms/ports/PortMaster/libs/dotnet-8.0.12.squashfs on /mnt/SDCARD/.userdata/r36s/mono failed: " NOFILE "\n"
	   "/roms/ports/Stardew Valley.sh: line 134: 16310 Segmentation fault      \"$DOTNET_ROOT/dotnet\" \"$entry_assembly\"\n",
	   PORTWHY_RUNTIME, "dotnet-8.0.12");

	/* RetroArch, which ZyperOS does not have */
	is(P "2048.sh: line 56: /usr/bin/retroarch: " NOFILE, PORTWHY_RETROARCH, "");
	is(P "Paprium.sh: line 59: retroarch: command not found", PORTWHY_RETROARCH, "");

	/* PortMaster, not whole; not there at all (form) */
	is("/roms/ports/PortMaster/control.txt: line 71: /roms/ports/PortMaster/funcs.txt: " NOFILE, PORTWHY_PORTMASTER, "");
	is(P "Sheepo.sh: line 15: /roms/ports/PortMaster/control.txt: " NOFILE, PORTWHY_PORTMASTER, "");

	/* A crash, by the shell's own word */
	is(P "LBreakoutHD.sh: line 43: 16035 Segmentation fault      ./lbreakouthd", PORTWHY_CRASH, "");
	is("/tmp/weston/westonwrap.sh: line 48:  6446 Aborted                 XDG_DATA_HOME=/roms/ports/x/conf/ /tmp/godot", PORTWHY_CRASH, "");
	is(P "X.sh: line 9: 77 Segmentation fault      ./x\n" P "X.sh: line 9: 78 Bus error      ./x\n", PORTWHY_CRASH, "");
	/* and it gives way to what is a cause, before it or after */
	is(P "X.sh: line 9: 77 Segmentation fault      ./x\n./y" LOADING "libz.so.9" CANNOT, PORTWHY_LIBRARY, "libz.so.9");

	/* The kernel's (form: mm/oom_kill.c, 6.x and 4.9; fs/squashfs; fs/fat;
	 * block/blk-core.c), with its time as the log has it */
	is("<3>[  812.114203] Out of memory: Killed process 4120 (dotnet) total-vm:2913044kB, anon-rss:611232kB, file-rss:0kB, shmem-rss:0kB, UID:0 pgtables:1500kB oom_score_adj:0\n"
	   P "Stardew Valley.sh: line 134:  4120 Killed                  dotnet\n", PORTWHY_MEMORY, "");
	is("kernel: [  812.114203] Out of memory: Kill process 4120 (gmloadernext) score 701 or sacrifice child", PORTWHY_MEMORY, "");
	is("<3>[  812.114203] Out of memory: Killed process 911 (portkeys) total-vm:100kB", PORTWHY_NONE, "");
	is("<3>[   91.5] SQUASHFS error: Unable to read data cache entry [1a2b3c]", PORTWHY_FILES, "");
	is("[   91.5] FAT-fs (mmcblk0p5): error, fat_get_cluster: invalid cluster chain (i_pos 0)", PORTWHY_FILES, "");
	is("kernel: [   91.5] blk_update_request: I/O error, dev mmcblk0, sector 812032 op 0x0:(READ) flags 0x80700 phys_seg 1 prio class 0", PORTWHY_FILES, "");

	/* The kernel's lines that say nothing of the port, all real */
	is("[    0.90] I/O error, dev mmcblk0, sector 0 op 0x1:(WRITE) flags 0x800 phys_seg 0 prio class 2\n"
	   "[    0.63] FAT-fs (mmcblk0p5): Volume was not properly unmounted. Some data may be corrupt. Please run fsck.\n"
	   "<4>[    2.114210] FAT-fs (mmcblk0p5): utf8 is not a recommended IO charset for FAT filesystems, filesystem will be case sensitive!\n"
	   "<3>[  730.351583] exFAT-fs (mmcblk0p5): failed to exfat_utf8_to_utf16 (estr:ENAMETOOLONG) nls len : 463, unilen : 257 > 255\n"
	   "<6>[    0.311201] squashfs: version 4.0 (2009/01/31) Phillip Lougher\n"
	   "kernel: [    7.098283] /roms/ports/PortMaster/libs/dotnet-8.0.12.squashfs: Can't lookup blockdev\n", PORTWHY_NONE, "");
	/* and the kernel's words in a program's own line are not the kernel's */
	is("Out of memory: Killed process 1 (x)\ngame: SQUASHFS error: no\n[12:01:09] SQUASHFS error: x\n", PORTWHY_NONE, "");

	/* What ports that ran well say too, all real */
	is("umount: can't unmount /roms/ports/PortMaster/libs/frt_3.5.2.squashfs: Invalid argument\n"
	   "/roms/ports/PortMaster/funcs.txt: line 140:  1253 Killed                  $GPTOKEYB \"retroarch\" -c \"x.gptk\"\n"
	   P "ClassiCube.sh: line 55: systemctl: command not found\n"
	   P "Daytona USA.sh: line 12: sudo: command not found\n"
	   P "Mini Doom II.sh: line 40: pm_plateform_helper: command not found\n"
	   "chmod: /dev/tty0: " NOFILE "\n"
	   "Failed to open PWM: " NOFILE "\n"
	   "ls: /dev/dri: " NOFILE "\n"
	   "Failed to create secure directory (/run/user/0//pulse): " NOFILE "\n"
	   "Sourcing PortMaster control.txt: /roms/ports/PortMaster/control.txt\n"
	   "vkprobe: vkprobe: no Vulkan loader: libvulkan.so.1" CANNOT "\n"
	   "Error: libGL.so.1" CANNOT "\n"
	   "mix: set up bt_XX_XX_XX_XX_XX_08 at 48000 Hz: Input/output error\n"
	   "Segmentation fault\n", PORTWHY_NONE, "");
	/* Mesa and a port's own list of what it tried: graphics, no cause */
	is("MESA-LOADER: failed to open dri: /roms/ports/deadspace/libs.armhf/libstdc++.so.6: version `GLIBCXX_3.4.29' not found "
	   "(required by /usr/lib32/libgallium-26.2.6.so) (search paths /usr/lib32/gbm, suffix _gbm)\n"
	   "GL:   deps: libgallium-26.2.6.so -> MISSING (/roms/ports/mc3/libs.armhf/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by /usr/lib32/libgallium-26.2.6.so))\n"
	   "GL: rejecting /usr/lib32/libEGL.so - /roms/ports/mc3/libs.armhf/libstdc++.so.6: version `GLIBCXX_3.4.29' not found (required by /usr/lib32/libgallium-26.2.6.so)\n",
	   PORTWHY_NONE, "");
	is(P "X.sh: line 9: 77 Segmentation fault      $GPTOKEYB \"x\"\n", PORTWHY_NONE, "");

	/* Lines cut off anywhere, long ones, and none */
	is("", PORTWHY_NONE, "");
	is("\n\n: line \n: line 5\n: line 5:\n<3>\n<3>[\nkernel: \n[1.\nmount: mounting /\n: version `\n: : version `", PORTWHY_NONE, "");
	is("x" LOADING CANNOT, PORTWHY_NONE, "");
	memset(big, 'a', sizeof big - 1);
	big[sizeof big - 1] = 0;
	is(big, PORTWHY_NONE, "");
	snprintf(big, sizeof big, "./x" LOADING "lib%0200d.so" CANNOT, 1);
	{
		portwhy w = { 0 };

		portwhy_text(&w, big);
		if (w.cause != PORTWHY_LIBRARY || strlen(w.name) != sizeof w.name - 1) { printf("  FAIL a long name\n"); fails++; }
	}

	if (fails) { printf("check-portwhy: %d of %d wrong\n", fails, count); return 1; }
	printf("check-portwhy: ok, %d\n", count);
	return 0;
}
