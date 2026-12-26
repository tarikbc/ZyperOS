/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-resumesave: a game's resume when its battery save is not the
 * one its auto state was made with (src/resumesave.h). States made up as
 * Diatom writes them (diatom/src/statefile.h: the header, the core's bytes,
 * the save mark last, built here from Diatom's own constants), each beside a
 * save, and the decision:
 *
 *   - the file is the one Diatom reads, named by Diatom's own function;
 *   - the save the state was made with resumes, and so does one whose time
 *     a card or Sync cut down (exFAT keeps 10 ms, FAT an even second,
 *     Syncthing's folders call 2 s the same file);
 *   - a save of another size, a time more than 2 s off, gone, or there where
 *     the mark says none was (a save put in after the game ran once with
 *     none) starts the game from that save;
 *   - a game Diatom kept no save name for, a state from before the mark, a
 *     file too short to hold one, and no state at all resume as before.
 *
 * Plain C, scratch files under build-native/resumesave. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "../diatom/include/diatom_save.h"
#include "../diatom/src/statefile.h"
#include "../src/recsum.h"
#include "../src/resumesave.h"

static int failures;
#define CHECK(c, what) do { if (c) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); failures++; } } while (0)

static const char *D = "build-native/resumesave";
static char ST[256], SRM[256];

/* A file of `n` bytes of `fill`, its mtime `t` seconds (and `ns` over) */
static void put(const char *path, size_t n, int fill, time_t t, long us)
{
	FILE *f = fopen(path, "wb");
	struct timeval tv[2];
	size_t i;

	if (!f) { perror(path); exit(2); }
	for (i = 0; i < n; i++) fputc(fill, f);
	fclose(f);
	tv[0].tv_sec = tv[1].tv_sec = t;
	tv[0].tv_usec = tv[1].tv_usec = us;
	utimes(path, tv);
}

/* A state as Diatom writes it: a version 2 header, a little payload, then
 * the save mark (mark false: a state from before it) */
static void state(bool mark, uint32_t flags, uint64_t size, int64_t mtime, size_t payload)
{
	uint8_t h[SF_HEADER], m[SF_SAVEMARK];
	FILE *f = fopen(ST, "wb");
	size_t i;

	if (!f) { perror(ST); exit(2); }
	memset(h, 0, sizeof h);
	memcpy(h, "DIATOMST", 8);
	h[8] = 2;
	h[12] = (uint8_t)payload;
	memcpy(h + 16, "Gambatte", 8);
	h[116] = (uint8_t)payload;
	fwrite(h, 1, sizeof h, f);
	for (i = 0; i < payload; i++) fputc((int)(i * 7), f);
	if (mark) {
		memcpy(m, SF_SAVEMARK_MAGIC, 4);
		for (i = 0; i < 4; i++) m[4 + i] = (uint8_t)(flags >> (8 * i));
		for (i = 0; i < 8; i++) {
			m[8 + i] = (uint8_t)(size >> (8 * i));
			m[16 + i] = (uint8_t)((uint64_t)mtime >> (8 * i));
		}
		fwrite(m, 1, sizeof m, f);
	}
	fclose(f);
}

/* A Java game's state: version 3, then the records' folder and their sum as
 * the folder has them now, and a payload that is no part of it */
static void java_state(const char *dir)
{
	uint8_t  h[SF_HEADER] = "DIATOMST", t[12];
	uint64_t sum;
	uint32_t files;
	FILE    *f = fopen(ST, "wb");
	int      i;

	if (!f || !recsum(dir, "", &sum, &files)) exit(2);
	h[8] = 3;
	fwrite(h, 1, sizeof h, f);
	fputc('S', f);
	fputc((int)(strlen(dir) & 255), f);
	fputc((int)(strlen(dir) >> 8), f);
	fwrite(dir, 1, strlen(dir), f);
	for (i = 0; i < 4; i++) t[i] = (uint8_t)(files >> (8 * i));
	for (i = 0; i < 8; i++) t[4 + i] = (uint8_t)(sum >> (8 * i));
	fwrite(t, 1, sizeof t, f);
	fputs("E and the rest", f);
	fclose(f);
}

static void records(void)
{
	const time_t T = 1797030000;
	char here[200], rms[300], dir[320], a[400], b[400], c[400];

	printf("a Java game's resume, by the records it was made with:\n");
	/* As the state says it: from the root */
	if (!getcwd(here, sizeof here)) here[0] = '\0';
	snprintf(rms, sizeof rms, "%s/%s/rms", here, D);
	mkdir(rms, 0755);
	snprintf(dir, sizeof dir, "%s/game", rms);
	mkdir(dir, 0755);
	snprintf(a, sizeof a, "%s/save.rms", dir);
	snprintf(b, sizeof b, "%s/save.1", dir);
	snprintf(c, sizeof c, "%s/save.2", dir);
	put(a, 40, 1, T, 0);
	put(b, 300, 2, T, 0);
	unlink(c);
	java_state(dir);
	CHECK(!rsv_records_changed(ST), "the records of the state: resumes");
	put(b, 300, 2, T + 99999, 0);
	CHECK(!rsv_records_changed(ST), "the same bytes with another time: resumes");
	/* Play B saved in the game, and the power went: no state of it */
	put(b, 300, 3, T, 0);
	CHECK(rsv_records_changed(ST), "a record written since, its size and time the same: starts from the records");
	put(b, 300, 2, T, 0);
	put(c, 10, 2, T, 0);
	CHECK(rsv_records_changed(ST), "a record more: starts from the records");
	unlink(c);
	CHECK(!rsv_records_changed(ST), "as it was: resumes");
	unlink(a);
	CHECK(rsv_records_changed(ST), "a record gone: starts from the records");
	put(a, 40, 1, T, 0);
	chmod(b, 0);
	if (geteuid()) CHECK(rsv_records_changed(ST), "one that cannot be read: nothing goes over it");
	chmod(b, 0644);
	put(c, 10, 9, T, 0);
	{
		char n[420];

		snprintf(n, sizeof n, "%s" RECSUM_NEW, c);
		rename(c, n);
		CHECK(!rsv_records_changed(ST), "one left on its way there is no record");
		unlink(n);
	}
	unlink(a);
	unlink(b);
	java_state(dir);
	CHECK(!rsv_records_changed(ST), "a game with no record yet: resumes");
	rmdir(dir);
	CHECK(!rsv_records_changed(ST), "nor a folder: resumes");
	mkdir(dir, 0755);
	put(a, 40, 1, T, 0);
	CHECK(rsv_records_changed(ST), "its first record since: starts from it");
	/* One that names a folder of its own choosing: not read, not resumed */
	java_state(rms);
	CHECK(rsv_records_changed(ST), "a folder that is no game's records: not resumed");
	{
		char up[340];

		snprintf(up, sizeof up, "%s/../rms/game", rms);
		java_state(up);
		CHECK(rsv_records_changed(ST), "nor by a way up and round to one");
	}
	java_state("");
	CHECK(!rsv_records_changed(ST), "a state that puts no record anywhere: resumes");
	CHECK(truncate(ST, SF_HEADER + 2) == 0, "a state cut short");
	CHECK(rsv_records_changed(ST), "a state that does not say: nothing goes over the records");
	state(true, SF_SAVEMARK_KNOWN, 0, 0, 64);
	CHECK(!rsv_records_changed(ST), "another core's state: none of this");
	unlink(ST);
	CHECK(!rsv_records_changed(ST), "no state: nothing said");
	unlink(a);
	rmdir(dir);
	rmdir(rms);
}

int main(void)
{
	const uint32_t THERE = SF_SAVEMARK_KNOWN | SF_SAVEMARK_THERE;
	const time_t T = 1797030000;

	mkdir("build-native", 0755);
	mkdir(D, 0755);
	snprintf(ST, sizeof ST, "%s/Pokemon Gold.gbc.auto.state", D);
	snprintf(SRM, sizeof SRM, "%s/Pokemon Gold.srm", D);
	unlink(SRM);

	/* The file the launcher checks is the one Diatom reads: both name it
	 * with Diatom's own function, in the folder the game is handed */
	printf("a game's save, named as Diatom names it:\n");
	{
		char p[512];

		CHECK(diatom_save_file(p, sizeof p, "/c/Saves/Game Boy Color",
		                       "/c/Roms/Game Boy Color/Pokemon Gold.gbc", ".srm") &&
		      !strcmp(p, "/c/Saves/Game Boy Color/Pokemon Gold.srm"), "a cartridge: its name, .srm");
		CHECK(diatom_save_file(p, sizeof p, "/c/Saves", "/c/Roms/SNES/Mega Man X2 (v1.1).sfc.zip", ".srm") &&
		      !strcmp(p, "/c/Saves/Mega Man X2 (v1.1).sfc.srm"), "a zip: its last extension off");
		CHECK(diatom_save_file(p, sizeof p, "/c/Saves", "/c/Roms/GBA/Hacks/Moss Knight DX.gba", ".rtc") &&
		      !strcmp(p, "/c/Saves/Moss Knight DX.rtc"), "a game in a folder of its Roms folder: the name alone");
		CHECK(!diatom_save_file(p, 16, "/c/Saves", "/c/Roms/GB/Long Name.gb", ".srm"),
		      "a name that does not fit: refused, never cut");
	}

	printf("a game's resume, by the battery save it was made with:\n");
	state(true, THERE, 32768, T, 64);
	put(SRM, 32768, 0x11, T, 0);
	CHECK(!rsv_save_changed(ST, SRM), "the save the state was made with: resumes");
	put(SRM, 32768, 0x11, T, 730000);
	CHECK(!rsv_save_changed(ST, SRM), "a copy that kept its time to the second (Sync's): resumes");
	put(SRM, 32768, 0x11, T - 1, 0);
	CHECK(!rsv_save_changed(ST, SRM), "through a FAT folder, its time cut to an even second: resumes");
	put(SRM, 32768, 0x11, T + 2, 0);
	CHECK(!rsv_save_changed(ST, SRM), "2 s off, Syncthing's own window for the same file: resumes");
	put(SRM, 32768, 0x22, T + 3, 0);
	CHECK(rsv_save_changed(ST, SRM), "3 s off, the same size: another save, from it");
	put(SRM, 32816, 0x22, T, 0);
	CHECK(rsv_save_changed(ST, SRM), "a save of another size put in: starts from that save");
	put(SRM, 32768, 0x22, T + 3600, 0);
	CHECK(rsv_save_changed(ST, SRM), "a save of the same size and another time: starts from that save");
	put(SRM, 32768, 0x22, T - 86400, 0);
	CHECK(rsv_save_changed(ST, SRM), "one older than the state (a copy that kept another's time): from that save");
	unlink(SRM);
	CHECK(rsv_save_changed(ST, SRM), "the save gone: starts without the state's old one");

	state(true, SF_SAVEMARK_KNOWN, 0, 0, 64);
	CHECK(!rsv_save_changed(ST, SRM), "no save then and none now: resumes");
	put(SRM, 32768, 0x33, T, 0);
	CHECK(rsv_save_changed(ST, SRM), "no save then, one put in since: starts from it");

	state(true, 0, 0, 0, 64);
	CHECK(!rsv_save_changed(ST, SRM), "a game Diatom kept no save name for: resumes as before");
	state(false, 0, 0, 0, 64);
	CHECK(!rsv_save_changed(ST, SRM), "a state from before the mark: resumes as before");
	state(false, 0, 0, 0, 0);
	CHECK(!rsv_save_changed(ST, SRM), "a file too short to hold a mark: resumes as before");
	unlink(ST);
	CHECK(!rsv_save_changed(ST, SRM), "no state: nothing to resume, nothing said");

	printf("a state and the save it was made with, one version (Sync's Two Saves):\n");
	state(true, THERE, 32768, T, 64);
	put(SRM, 32768, 0x11, T + 1, 0);
	CHECK(rsv_made_with(ST, SRM), "its own save: one version");
	put(SRM, 32768, 0x22, T + 3600, 0);
	CHECK(!rsv_made_with(ST, SRM), "another handheld's save: not its own");
	unlink(SRM);
	CHECK(!rsv_made_with(ST, SRM), "its save not here: none of its own");
	state(true, SF_SAVEMARK_KNOWN, 0, 0, 64);
	CHECK(rsv_made_with(ST, SRM), "made with no save, none here: one version");
	state(false, 0, 0, 0, 64);
	put(SRM, 32768, 0x11, T, 0);
	CHECK(!rsv_made_with(ST, SRM) && !rsv_save_changed(ST, SRM),
	      "a state from before the mark: neither (it goes on with any save, as before)");
	unlink(ST);
	CHECK(!rsv_made_with(ST, SRM), "no state: no version");

	records();
	if (failures) {
		printf("\n%d resumesave check(s) failed\n", failures);
		return 1;
	}
	printf("\nok: a resume only with the battery save it was made with\n");
	return 0;
}
