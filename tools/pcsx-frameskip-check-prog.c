/* SPDX-License-Identifier: GPL-3.0-only */
/* The PlayStation program tools/pcsx-frameskip-check.c boots: it draws a
 * picture every vblank, `quads` blended ones over the whole screen, and says
 * where the picture is (GP1 05) every `every` vblanks.
 *
 *   two = 1   two buffers, the finished one shown at each write
 *   two = 0   one buffer, drawn while it is shown
 *
 * Built with no linker and no data, so only its jumps are relocated, which
 * the check does as it writes the PS-EXE:
 *
 *   clang --target=mipsel-unknown-none -march=mips1 -msoft-float -O1 \
 *       -fno-jump-tables -ffreestanding -fno-pic -mno-abicalls -G0 \
 *       -fomit-frame-pointer -c tools/pcsx-frameskip-check-prog.c -o p.o
 *   llvm-objcopy -O binary --only-section=.text p.o p.bin
 *
 * and p.bin's words are PROGRAM in the check, loaded at 0x80010000. */
typedef unsigned int u32;

#define R(a) (*(volatile u32 *)(a))
#define GP0  R(0x1f801810)
#define GP1  R(0x1f801814)
#define STAT R(0x1f801070)

__attribute__((noreturn)) void _start(void)
{
	volatile u32 *arg = (volatile u32 *)0x80010780;
	u32 two = arg[0], quads = arg[1], every = arg[2], left = every, back = two, i;

	__asm__ volatile("mtc0 $zero, $12\n\tnop");     /* no interrupt: STAT is polled */
	R(0x1f801074) = 0;
	GP1 = 0;
	GP1 = 0x06c60260;
	GP1 = 0x07040010;
	GP1 = 0x08000001;                               /* 320x240, NTSC, 15-bit */
	GP1 = 0x05000000;
	GP1 = 0x03000000;
	for (;;) {
		u32 y = back * 240;

		GP0 = 0xe1000400;
		GP0 = 0xe3000000 | y << 10;
		GP0 = 0xe4000000 | (y + 239) << 10 | 319;
		GP0 = 0xe5000000 | y << 11;
		GP0 = 0xe6000000;
		for (i = 0; i < quads; i++) {
			GP0 = 0x3a102030;
			GP0 = 0;
			GP0 = 0x00203040;
			GP0 = 319;
			GP0 = 0x00403020;
			GP0 = 239 << 16;
			GP0 = 0x00102030;
			GP0 = 239 << 16 | 319;
		}
		while (!(STAT & 1)) ;
		STAT = ~1u;
		if (--left == 0) {
			left = every;
			GP1 = 0x05000000 | y << 10;
			back ^= two;
		}
	}
}
