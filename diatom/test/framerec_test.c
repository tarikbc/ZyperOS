/* SPDX-License-Identifier: GPL-3.0-only */
/* The frame record's report (src/framerec.h) over made-up frames: a 60 Hz
 * game on a 62.5 Hz panel, whose GPU takes 5 ms a frame, seen as each of two
 * drivers shows it to the flip. The two must read the same everywhere but in
 * where the wait is, and the summary's own count, from the flip on, must be
 * the one that tells them apart: why it can't judge them. */
#include "../src/framerec.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define N 4200
#define PER 16000.0

static int fails;
static void check(const char *what, int ok) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }

static framerec_frame F[N];
static framerec_picture P[N + 1];

/* after: the kernel waits for the GPU once the flip is asked for (a fence on
 * the buffer); not after: the swap does. slow: each 100th frame's GPU time */
static void make(int after, double slow)
{
	double prev = 0;
	int i;

	memset(F, 0, sizeof F);
	memset(P, 0, sizeof P);
	for (i = 0; i < N; i++) {
		double s = 1000000 + i * 1e6 / 60, end = s + 3000, draw = end + 200;
		double gpu = draw + (i % 100 == 99 ? slow : 5000), asked = after ? draw + 100 : gpu + 100;
		double can = gpu > asked ? gpu : asked, g = ceil(can / PER) * PER;

		if (g <= prev) g = prev + PER;
		prev = g;
		F[i].start = (uint64_t)s;
		F[i].end = (uint64_t)end;
		F[i].cpu_us = 2500;
		F[i].target_us = 100;
		F[i].shown = true;
		F[i].seq = (uint32_t)i + 1;
		F[i].handed = (uint64_t)end;
		P[i + 1].at[FR_TAKEN] = (uint64_t)end + 50;
		P[i + 1].at[FR_DRAWN] = (uint64_t)draw;
		P[i + 1].at[FR_SWAPPED] = (uint64_t)(after ? draw + 50 : gpu + 50);
		P[i + 1].at[FR_LOCKED] = P[i + 1].at[FR_SWAPPED] + 10;
		P[i + 1].at[FR_ASKED] = (uint64_t)asked;
		P[i + 1].at[FR_GLASS] = (uint64_t)g;
		P[i + 1].at[FR_GPU] = (uint64_t)gpu;
	}
}

static char *report(void)
{
	static char *text;
	size_t n;
	FILE *f;
	framerec_data d = { F, N, P, N + 1, PER, 1000000 + 10000000, 1000000 + 70000000 };

	free(text);
	text = NULL;
	f = open_memstream(&text, &n);
	framerec_report(f, &d);
	fclose(f);
	return text;
}

static double num(const char *t, const char *line, const char *key)
{
	const char *p = strstr(t, line);

	p = p ? strstr(p, key) : NULL;
	return p ? strtod(p + strlen(key), NULL) : -1;
}

int main(void)
{
	double fps[2], slow[2], ready[2], show[2], late[2], own[2], swap[2];
	int i;
	char *t;

	for (i = 0; i < 2; i++) {
		make(i, 5000);
		t = report();
		fps[i] = num(t, "GATE", "average ");
		slow[i] = num(t, "frame time on glass", "slowest1% ");
		ready[i] = num(t, "core start to GPU done", "avg ");
		show[i] = num(t, "handed over to glass", "avg ");
		late[i] = num(t, "late:", "late: ");
		own[i] = num(t, "late:", "from the flip on: ");
		swap[i] = num(t, "in eglSwapBuffers", "avg ");
		if (i) fputs(t, stdout);
	}
	check("60 frames a second on glass, whichever waits", fabs(fps[0] - 60) < 0.05 && fabs(fps[1] - 60) < 0.05);
	check("  ...the slowest frames the same", slow[0] == slow[1]);
	check("the time to the GPU's end the same, 8.2 ms", fabs(ready[0] - 8.2) < 0.02 && ready[0] == ready[1]);
	check("handed over to glass the same", fabs(show[0] - show[1]) < 0.02);
	check("no frame late on either", late[0] == 0 && late[1] == 0);
	check("the wait is in the swap on one only", swap[0] > 4.9 && swap[1] < 0.1);
	check("the count from the flip on blames one only", own[0] == 0 && own[1] > 20);

	make(1, 34000);
	t = report();
	check("a slow GPU frame in a hundred is late", num(t, "late:", "late: ") >= 36);
	check("  ...and is in the slowest 1 %", num(t, "frame time on glass", "slowest1% ") > slow[0] + 5);

	make(0, 5000);
	for (i = 0; i < N; i++) P[i + 1].at[FR_GPU] = P[i + 1].at[FR_GLASS] + (i % 10 ? 0 : 3000);
	t = report();
	check("a frame shown before its GPU was done is said", fabs(num(t, "on glass before", "finished: ") - 360) <= 1);

	make(0, 5000);
	for (i = 0; i < N; i++) if (i % 2) P[i + 1].at[FR_GLASS] = 0;
	t = report();
	check("frames never shown halve the rate", fabs(num(t, "GATE", "average ") - 30) < 0.05);

	printf(fails ? "framerec: %d FAILED\n" : "framerec: ok\n", fails);
	return fails != 0;
}
