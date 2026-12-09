/* SPDX-License-Identifier: GPL-3.0-only */
/* src/p2d/door.c, p2d's door on the network the handheld has joined, with
 * no socket: several browsers at once, each its own address, which the
 * host's loopback cannot give tools/p2d-check.py (a Mac has 127.0.0.1
 * alone). What it holds: the right PIN plays; wrong ones count down by
 * address, and the fifth in a row makes that address wait 30 s while
 * another address plays and has its own count; the wait ends; ten wrong in
 * all for the PIN, from any addresses, close the door to every address and
 * the right PIN; the count read back at a start goes on from where it was,
 * so a stop and a start gives no new count; a count of ten at the start is
 * closed at once; the count file written whole and read back, and one that
 * cannot be read is closed. Run by make check-p2d. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../src/p2d/door.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define PIN "4071"

static door_peer peer4(unsigned char last)
{
	door_peer p = { { 192, 168, 1, last }, 4 };

	return p;
}

static door_says knock(const door_peer *who, const char *pin, long now, int *left)
{
	return door_knock(who, pin, (int)strlen(pin), now, left);
}

static void right_and_wrong(void)
{
	door_peer a = peer4(20);
	int left;

	door_init(PIN, 0);
	CHECK(door_on());
	CHECK(knock(&a, PIN, 1000, &left) == DOOR_IN);
	CHECK(knock(&a, "1234", 1000, &left) == DOOR_WRONG && left == 4);
	CHECK(knock(&a, "407", 1000, &left) == DOOR_WRONG && left == 3);     /* the start of it */
	CHECK(knock(&a, "40712", 1000, &left) == DOOR_WRONG && left == 2);   /* and more */
	CHECK(door_wrong() == 3);
	/* The right one starts its address's count in a row over, not the PIN's */
	CHECK(knock(&a, PIN, 1000, &left) == DOOR_IN);
	CHECK(knock(&a, "1111", 1000, &left) == DOOR_WRONG && left == 4);
	CHECK(door_wrong() == 4);
	door_init("", 0);
	CHECK(!door_on());
}

static void one_address_waits_another_plays(void)
{
	door_peer a = peer4(20), b = peer4(21), a6 = { { 0xfe, 0x80, [15] = 1 }, 16 };
	int left;

	door_init(PIN, 0);
	for (int k = 0; k < DOOR_TRIES - 1; k++)
		CHECK(knock(&a, "1111", 1000, &left) == DOOR_WRONG && left == DOOR_TRIES - 1 - k);
	CHECK(knock(&a, "1111", 1000, &left) == DOOR_LOCKED);
	/* A waits, the right PIN too, not counted */
	CHECK(knock(&a, PIN, 2000, &left) == DOOR_LOCKED);
	CHECK(knock(&a, "2222", 2000, &left) == DOOR_LOCKED);
	CHECK(door_wrong() == DOOR_TRIES);
	/* B, on another address, plays, and its wrong ones count from its own 5
	 * (and the PIN's 5 left) */
	CHECK(knock(&b, PIN, 2000, &left) == DOOR_IN);
	CHECK(knock(&b, "3333", 2000, &left) == DOOR_WRONG && left == 4);
	/* an IPv6 address is another address, with the same first bytes too */
	CHECK(knock(&a6, PIN, 2000, &left) == DOOR_IN);
	/* A's wait ends 30 s after its fifth */
	CHECK(knock(&a, PIN, 1000 + DOOR_LOCK_MS - 1, &left) == DOOR_LOCKED);
	CHECK(knock(&a, PIN, 1000 + DOOR_LOCK_MS, &left) == DOOR_IN);
}

static void ten_in_all_close_it(void)
{
	door_peer p[4] = { peer4(30), peer4(31), peer4(32), peer4(33) };
	int left, k;

	door_init(PIN, 0);
	/* 4, 4 and 1 from three addresses: none waits, and the tries left are
	 * the address's, or the PIN's once those are fewer */
	for (k = 0; k < 4; k++) CHECK(knock(&p[0], "1000", 1000, &left) == DOOR_WRONG);
	for (k = 0; k < 4; k++) CHECK(knock(&p[1], "1001", 1000, &left) == DOOR_WRONG);
	CHECK(left == 1);
	CHECK(knock(&p[2], "1002", 1000, &left) == DOOR_WRONG && left == 1);
	CHECK(door_wrong() == 9);
	CHECK(knock(&p[3], PIN, 1000, &left) == DOOR_IN);
	/* The tenth, from yet another address, closes it for every address */
	CHECK(knock(&p[3], "1003", 1000, &left) == DOOR_CLOSED);
	CHECK(door_wrong() == P2_WRONG_MAX);
	for (k = 0; k < 4; k++) CHECK(knock(&p[k], PIN, 1000 + DOOR_LOCK_MS * 10, &left) == DOOR_CLOSED);
	CHECK(door_wrong() == P2_WRONG_MAX);
}

static void the_count_goes_on(void)
{
	door_peer a = peer4(40), b = peer4(41);
	int left;

	/* A p2d started again with the PIN's 7 wrong ones: 3 more close it,
	 * from addresses that never waited */
	door_init(PIN, 7);
	CHECK(knock(&a, "1000", 1000, &left) == DOOR_WRONG && left == 2);
	CHECK(knock(&b, "1001", 1000, &left) == DOOR_WRONG && left == 1);
	CHECK(knock(&a, "1002", 1000, &left) == DOOR_CLOSED);
	/* Ten at the start: closed at once, the right PIN too */
	door_init(PIN, P2_WRONG_MAX);
	CHECK(knock(&a, PIN, 1000, &left) == DOOR_CLOSED);
	door_init(PIN, P2_WRONG_MAX + 5);
	CHECK(door_wrong() == P2_WRONG_MAX);
}

static void the_file(void)
{
	char path[] = "/tmp/zyperos-p2door-check-XXXXXX", file[64];
	door_peer a = peer4(50);
	FILE *f;
	int left;

	CHECK(mkdtemp(path) != NULL);
	snprintf(file, sizeof file, "%s/wrong", path);
	CHECK(p2_wrong_read(file) == 0);                 /* none yet: no wrong PIN */
	door_init(PIN, 0);
	knock(&a, "1000", 1000, &left);
	knock(&a, "1001", 1000, &left);
	CHECK(door_keep(file));
	CHECK(p2_wrong_read(file) == 2);
	/* written by a rename: nothing left beside it */
	{
		char tmp[80];

		snprintf(tmp, sizeof tmp, "%s.new", file);
		CHECK(access(tmp, F_OK) != 0);
	}
	door_init(PIN, p2_wrong_read(file));
	CHECK(door_wrong() == 2);
	/* Not a count, or not readable: closed */
	f = fopen(file, "w");
	fputs("two\n", f);
	fclose(f);
	CHECK(p2_wrong_read(file) == P2_WRONG_MAX);
	f = fopen(file, "w");
	fclose(f);
	CHECK(p2_wrong_read(file) == P2_WRONG_MAX);
	f = fopen(file, "w");
	fputs("-3\n", f);
	fclose(f);
	CHECK(p2_wrong_read(file) == P2_WRONG_MAX);
	f = fopen(file, "w");
	fputs("99\n", f);
	fclose(f);
	CHECK(p2_wrong_read(file) == P2_WRONG_MAX);
	unlink(file);
	CHECK(p2_wrong_read(path) == P2_WRONG_MAX);     /* a folder reads as nothing */
	rmdir(path);
}

int main(void)
{
	right_and_wrong();
	one_address_waits_another_plays();
	ten_in_all_close_it();
	the_count_goes_on();
	the_file();
	if (fails) { printf("p2door: %d failed\n", fails); return 1; }
	printf("p2door: ok\n");
	return 0;
}
