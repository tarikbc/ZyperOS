/* SPDX-License-Identifier: GPL-3.0-only */
/* The equalizer's settings (src/eq.c): the presets and their curves, each
 * output's own, Custom's bands kept, a band's step making a preset Custom,
 * the words SETEQ and MP4's EQ carry, and the file a port's plugin reads:
 *
 *     make check-eq
 *
 * No SDL, no device. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include <math.h>

#include "../src/db.h"
#include "../src/eq.h"
#include "../src/eqdsp.h"
#include "../src/i18n.h"

static int fails;

static void report(int ok, const char *name)
{
	printf("  %s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) fails++;
}

static int same(const int8_t *a, const int8_t *b) { return !memcmp(a, b, EQ_BANDS); }

static void words(void)
{
	int8_t db[EQ_BANDS];
	const int8_t want[EQ_BANDS] = { 5, -2, 0, 3, -6 };
	char w[40], name[16];

	report(eq_out_of(AOUT_SPK) == EQ_OUT_SPEAKER && eq_out_of(AOUT_WIRED) == EQ_OUT_PHONES &&
	       eq_out_of(AOUT_BT) == EQ_OUT_PHONES && eq_out_of(AOUT_USB) == EQ_OUT_PHONES,
	       "the_speaker_or_headphones");
	report(eq_preset_parse("bass", EQ_OFF) == EQ_BASS && eq_preset_parse("loud", EQ_VOICE) == EQ_VOICE &&
	       eq_preset_parse(NULL, EQ_OFF) == EQ_OFF && !strcmp(eq_preset_id(EQ_TREBLE), "treble"),
	       "preset_words");
	report(!strcmp(eq_preset_name(EQ_OFF), "Off") && !strcmp(eq_preset_name(EQ_CUSTOM), "Custom") &&
	       !strcmp(eq_out_name(EQ_OUT_SPEAKER), "Speaker") && !strcmp(eq_out_name(EQ_OUT_PHONES), "Headphones"),
	       "names_in_english");
	eq_band_name(0, name, sizeof name);
	report(!strcmp(name, "120 Hz") && (eq_band_name(4, name, sizeof name), !strcmp(name, "7 kHz")), "band_names");
	eq_bands_wire(want, w, sizeof w);
	report(!strcmp(w, "5,-2,0,3,-6"), "bands_on_the_wire");
	report(eq_bands_parse(w, db) && same(db, want), "and_back");
	memset(db, 9, sizeof db);
	report(!eq_bands_parse("1,2,3,4", db) && !eq_bands_parse("1,2,3,4,7", db) &&
	       !eq_bands_parse("1,2,3,4,5,6", db) && !eq_bands_parse("a,2,3,4,5", db) && db[0] == 9,
	       "anything_else_is_refused_and_changes_nothing");
	report(EQ_CURVE[EQ_BASS][0] == 6 && EQ_CURVE[EQ_VOICE][2] == 3 && EQ_CURVE[EQ_TREBLE][4] == 6 &&
	       eq_flat(EQ_CURVE[EQ_OFF]), "the_labs_curves");
}

static void store(void)
{
	int8_t db[EQ_BANDS];
	const int8_t mine[EQ_BANDS] = { 2, 0, -1, 0, 3 };

	report(eq_preset_get(EQ_OUT_SPEAKER) == EQ_OFF && eq_preset_get(EQ_OUT_PHONES) == EQ_OFF,
	       "off_on_a_new_card");
	eq_bands(EQ_OUT_PHONES, db);
	report(eq_flat(db), "and_flat");
	eq_preset_set(EQ_OUT_PHONES, EQ_BASS);
	eq_bands(EQ_OUT_PHONES, db);
	report(same(db, EQ_CURVE[EQ_BASS]) && eq_preset_get(EQ_OUT_SPEAKER) == EQ_OFF,
	       "headphones_bass_the_speaker_still_off");
	eq_custom_set(EQ_OUT_SPEAKER, mine);
	eq_preset_set(EQ_OUT_SPEAKER, EQ_CUSTOM);
	eq_bands(EQ_OUT_SPEAKER, db);
	report(same(db, mine), "custom_is_its_own_bands");
	eq_preset_set(EQ_OUT_SPEAKER, EQ_TREBLE);
	eq_preset_set(EQ_OUT_SPEAKER, EQ_CUSTOM);
	eq_bands(EQ_OUT_SPEAKER, db);
	report(same(db, mine), "a_preset_tried_leaves_custom_as_it_was");
	/* A step on Bass: Bass's curve with the step becomes Custom's */
	report(eq_band_step(EQ_OUT_PHONES, 1, 1), "a_step_on_a_preset");
	eq_bands(EQ_OUT_PHONES, db);
	report(eq_preset_get(EQ_OUT_PHONES) == EQ_CUSTOM && db[0] == 6 && db[1] == 4 && db[4] == 0,
	       "makes_it_custom_with_the_step");
	eq_preset_set(EQ_OUT_PHONES, EQ_CUSTOM);
	db[0] = 6;
	eq_custom_set(EQ_OUT_PHONES, db);
	report(!eq_band_step(EQ_OUT_PHONES, 0, 1), "a_band_stops_at_plus_6");
	eq_preset_set(EQ_OUT_PHONES, EQ_OFF);
	report(!db_has(db_dev(), "eq.phones"), "off_keeps_no_key");
	memset(db, 0, sizeof db);
	eq_custom_set(EQ_OUT_PHONES, db);
	report(!db_has(db_dev(), "eq.phones.bands"), "flat_custom_keeps_no_key");
	db_set_str(db_dev(), "eq.speaker", "loud");
	report(eq_preset_get(EQ_OUT_SPEAKER) == EQ_OFF, "a_word_it_cannot_read_is_off");
}

/* A curve's lift of a tone, dB: a second of it at 48 kHz, its second half
 * measured */
static double lift(const int8_t *db, float hz)
{
	static int16_t buf[48000 * 2];
	double sq = 0;
	eq_state e;
	int i;

	for (i = 0; i < 48000; i++)
		buf[i * 2] = buf[i * 2 + 1] = (int16_t)(3276.7 * sin(2.0 * 3.14159265358979 * hz * i / 48000.0));
	eq_init(&e, 48000);
	eq_jump(&e, db);
	eq_run(&e, buf, 48000);
	for (i = 24000; i < 48000; i++) sq += (double)buf[i * 2] * buf[i * 2];
	return 20.0 * log10(sqrt(sq / 24000) / (3276.7 / sqrt(2.0)));
}

/* Bass and Treble plain to hear on a small speaker (2026-11-24): Bass lifts
 * 100 to 300 Hz, where the speaker plays, by 2.5 dB and more, never less at
 * a lower tone than at a higher one (the dip at 100-120 Hz the 60 Hz shelf
 * left); Treble lifts 6 to 14 kHz by 3 dB and more, 8 kHz by 4 */
static void heard(void)
{
	static const float LOW[] = { 300, 200, 150, 120, 100, 80 };
	double was = -99, d;
	int ok = 1;
	size_t i;

	for (i = 0; i < sizeof LOW / sizeof LOW[0]; i++) {
		d = lift(EQ_CURVE[EQ_BASS], LOW[i]);
		if (d < 2.5 || d < was - 0.3) ok = 0;
		if (ok == 0) { printf("  bass at %.0f Hz: %.2f dB\n", LOW[i], d); break; }
		was = d;
	}
	report(ok, "bass_lifts_100_to_300_hz_with_no_dip");
	report(lift(EQ_CURVE[EQ_BASS], 1000) < 0.5 && lift(EQ_CURVE[EQ_TREBLE], 1000) < 0.5,
	       "neither_moves_1_khz");
	report(lift(EQ_CURVE[EQ_TREBLE], 6000) > 3.0 && lift(EQ_CURVE[EQ_TREBLE], 8000) > 4.0 &&
	       lift(EQ_CURVE[EQ_TREBLE], 14000) > 5.0, "treble_lifts_6_to_14_khz");
}

static void share(void)
{
	char path[] = "/tmp/eq-check-share-XXXXXX";
	int fd = mkstemp(path);
	const int8_t bass[EQ_BANDS] = { 6, 3, 0, 0, 0 };
	int8_t got[EQ_BANDS];
	eq_share s;
	FILE *f;

	if (fd >= 0) close(fd);
	unlink(path);
	setenv("ZYPEROS_EQ_FILE", path, 1);
	report(eq_share_write(bass), "the_file_written");
	f = fopen(path, "rb");
	report(f && fread(&s, sizeof s, 1, f) == 1 && s.magic == EQ_SHARE_MAGIC && !(s.seq & 1) &&
	       eq_share_read(&s, got, NULL) && same(got, bass), "and_read_back_whole");
	if (f) fclose(f);
	/* The volume boost's gain beside the bands, which it leaves as they are */
	report(eq_share_gain(8), "the_boost_written");
	f = fopen(path, "rb");
	{
		int8_t gain = -1;

		report(f && fread(&s, sizeof s, 1, f) == 1 && eq_share_read(&s, got, &gain) && gain == 8 &&
		       same(got, bass), "and_read_back_with_the_bands");
	}
	if (f) fclose(f);
	/* And read back as MP4's follower beside your PICO-8 reads it, to pass
	 * on to MP4: what portkeys wrote, written by another process into the
	 * same file in place (its own map, eqdsp.h's eq_share_put) */
	report(eq_share_gain_get() == 8, "the_boost_read_back_for_mp4");
	eq_share_port_set(12, true, false);
	report(eq_share_port_get() == (EQ_PORT_VALID | EQ_PORT_MUTE | 12),
	       "the_follower_sees_mute_and_the_real_volume_together");
	{
		int mfd = open(path, O_RDWR);
		eq_share *m = mfd < 0 ? NULL : mmap(NULL, sizeof *m, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);

		if (mfd >= 0) close(mfd);
		if (m && m != MAP_FAILED) {
			eq_share_port_route(true, 20);
			unsigned route = eq_port_word(m);
			report(eq_port_step(m, route, 40) && (eq_share_port_word() & EQ_BT_RUNG) == 40,
			       "a_port_shares_all_twenty_red_steps_separately_from_gain");
			report(!eq_share_port_step(route, 15), "a_stale_report_cannot_replace_a_newer_key");
			route = eq_port_word(m);
			eq_share_port_route(true, 7);
			report(!eq_port_step(m, route, 39) && (eq_share_port_word() & EQ_BT_RUNG) == 7,
			       "a_stale_port_write_cannot_raise_the_new_headset");
			eq_share_port_route(false, 0);
			report(!eq_port_step(m, eq_port_word(m), 22), "the_codec_has_no_bluetooth_override");
			eq_share_put(m, NULL, 4);
			eq_port_put(m, 0, false, true);
			report(eq_share_port_get() == (EQ_PORT_VALID | EQ_PORT_JACK) &&
			       eq_share_read(m, got, NULL) && same(got, bass), "portkeys_reports_the_jack_without_changing_bands");
			report(eq_share_gain_get() == 4, "a_gain_another_writer_put_is_read_at_once");
			m->seq++;   /* that writer halfway through its next write */
			report(eq_share_gain_get() == -1, "none_while_it_is_being_written");
			m->seq++;
			report(eq_share_gain_get() == 4, "and_again_once_written");
			/* If the previous band writer died mid-update, only a full
			 * band write can make the file readable again. */
			m->seq++;
			report(eq_share_gain(9) && eq_share_gain_get() == -1, "gain_does_not_publish_partial_bands");
			report(eq_share_write(bass) && eq_share_read(m, got, NULL) && same(got, bass) &&
			       eq_share_gain_get() == 9, "full_band_write_repairs_an_interrupted_update_even_if_bands_match");
			munmap(m, sizeof *m);
		} else {
			report(0, "a_gain_another_writer_put_is_read_at_once");
		}
	}
	unlink(path);
}

int main(void)
{
	char dev[] = "/tmp/eq-check-dev-XXXXXX", lib[] = "/tmp/eq-check-lib-XXXXXX";
	int fd = mkstemp(dev), fl = mkstemp(lib);

	printf("eq: the words\n");
	words();
	printf("eq: Bass and Treble heard\n");
	heard();
	printf("eq: kept on the handheld\n");
	if (fd >= 0) close(fd);
	if (fl >= 0) close(fl);
	if (fd < 0 || fl < 0 || !db_init(dev, lib, "/dev/null")) {
		printf("  (no temporary database)\n");
		fails++;
	} else {
		store();
		db_shutdown();
	}
	unlink(dev);
	unlink(lib);
	printf("eq: the file a port's plugin reads\n");
	share();
	if (fails) {
		printf("\n%d failure%s\n", fails, fails == 1 ? "" : "s");
		return 1;
	}
	printf("ok\n");
	return 0;
}
