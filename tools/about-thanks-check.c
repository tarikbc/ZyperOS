/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-about-thanks: About's Thanks page has every name of its tables
 * (src/about_thanks.h), whole and in order, in every language and at every
 * width a panel has, and ends with its rule and note. The page once stopped at
 * a fixed number of rows and said nothing of the names past it. */
#include "../src/about_thanks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)

#define AIR 60
#define STD 700      /* a row of the panel every page has */
/* A stand-in for the rows' font: 20 units a character, 36 for one as wide as
 * a CJK one (three bytes) */
static int width(const char *s)
{
	int w = 0;

	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;

		if (c >= 0xE0) w += 36;
		else if (c < 0x80 || c >= 0xC0) w += 20;
	}
	return w;
}

/* The rule and the heading over a group, at row `at`; the row after */
static int headed(const about_thanks_page *p, int at, str_id heading)
{
	CK(at + 1 < p->n && p->rows[at].value == MENU_HR_MARK, "row %d is no rule over a group", at);
	CK(at + 1 < p->n && ROW_IS_NOTE(p->rows[at + 1]) && !strcmp(p->rows[at + 1].label, T(heading)),
	   "row %d is not the heading %s", at + 1, T(heading));
	return at + 2;
}

/* `list` under `heading`, from row `at` of the page: every person of it, their
 * text the rows' joined with a space. Returns the row after. */
static int group(const about_thanks_page *p, int at, str_id heading, const about_person *list, int most)
{
	for (at = headed(p, at, heading); list->who; list++) {
		const char *what = list->what ? list->what : T(list->what_s);
		char got[4096] = "";
		int first = at;

		if (at >= p->n || !p->rows[at].label || strcmp(p->rows[at].label, list->who)) {
			CK(0, "%s is not on the page at %d units", *list->who ? list->who : what, most);
			return at;
		}
		do {
			const char *v = p->rows[at].value;
			int room = most - AIR - (at == first ? width(list->who) : 0);

			CK(width(v) <= room || !strchr(v, ' '), "\"%s\" is wider than its row at %d units", v, most);
			if (at > first) strncat(got, " ", sizeof got - strlen(got) - 1);
			strncat(got, v, sizeof got - strlen(got) - 1);
			at++;
		} while (at < p->n && strlen(got) < strlen(what) && p->rows[at].label && !*p->rows[at].label);
		CK(!strcmp(got, what), "%s: \"%s\" is on the page as \"%s\" at %d units", list->who, what, got, most);
	}
	return at;
}

/* The testers from row `at`: a handheld's name on a row of its own, the gap
 * over each but the first, and its testers under it from the left edge, every
 * name whole in one line. Returns the row after. */
static int tested(const about_thanks_page *p, int at, int most)
{
	at = headed(p, at, S_ABOUT_THANKS_TESTING);
	for (const about_person *t = ABOUT_TESTING; t->who; t++) {
		char got[4096] = "";

		if (t != ABOUT_TESTING) {
			CK(at < p->n && ROW_IS_GAP(p->rows[at]), "no gap over %s at %d units", t->who, most);
			at++;
		}
		if (at >= p->n || !p->rows[at].label || strcmp(p->rows[at].label, t->who) || p->rows[at].value) {
			CK(0, "%s is not on a row of its own at %d units", t->who, most);
			return at;
		}
		for (at++; at < p->n && p->rows[at].label && ROW_IS_BODY(p->rows[at]); at++) {
			const char *v = p->rows[at].label;

			CK(width(v) <= most || !strchr(v, ',') || strchr(v, ',') == v + strlen(v) - 1,
			   "\"%s\" is wider than the panel at %d units", v, most);
			CK(width(v) < 1200, "\"%s\" makes a panel of any width", v);
			if (*got) strncat(got, " ", sizeof got - strlen(got) - 1);
			strncat(got, v, sizeof got - strlen(got) - 1);
			CK(v[strlen(v) - 1] == ',' || !strcmp(got, t->what), "%s: a name is in two lines at \"%s\", at %d units",
			   t->who, v, most);
		}
		CK(!strcmp(got, t->what), "%s: \"%s\" is on the page as \"%s\" at %d units", t->who, t->what, got, most);
	}
	return at;
}

/* The tables themselves: no name twice in one handheld's row, a comma and a
 * space between two, no comma or space at an end */
static void testers(void)
{
	for (const about_person *t = ABOUT_TESTING; t->who; t++) {
		char copy[4096], *names[512];
		int n = 0;

		CK(strlen(t->what) < sizeof copy, "%s has more names than this check reads", t->who);
		snprintf(copy, sizeof copy, "%s", t->what);
		for (char *c = copy; c && n < 512; ) {
			char *end = strstr(c, ", ");

			if (end) *end = '\0';
			CK(*c && *c != ' ' && !strchr(c, ',') && c[strlen(c) - 1] != ' ', "%s: a name is \"%s\"", t->who, c);
			for (int i = 0; i < n; i++) CK(strcmp(names[i], c), "%s: %s is there twice", t->who, c);
			names[n++] = c;
			c = end ? end + 2 : NULL;
		}
	}
}

int main(void)
{
	/* the narrowest panel's rows and wider, past the Smart Pro's */
	static const int MOST[] = { 480, 640, 760, 900, 1200, 1600, 40000 };
	about_thanks_page p = { 0 };
	int rows = 0;

	testers();
	for (int l = 0; l < LANG_COUNT; l++) {
		i18n_set((lang)l);
		for (size_t i = 0; i < sizeof MOST / sizeof MOST[0]; i++) {
			int at = 0;

			about_thanks_build(&p, "KERNEL", "its kernel", STD < MOST[i] ? STD : MOST[i], MOST[i], AIR, width);
			while (at < p.n && p.rows[at].value != MENU_HR_MARK) at++;
			CK(at > 10, "the page starts with the projects");
			at = group(&p, at, S_ABOUT_THANKS_CODE, ABOUT_CODE, MOST[i]);
			at = group(&p, at, S_ABOUT_THANKS_TRANSLATIONS, ABOUT_TRANSLATIONS, MOST[i]);
			at = tested(&p, at, MOST[i]);
			CK(at + 5 == p.n, "%d rows are after the testers, not the tips' three and the foot's two", p.n - at);
			if (at + 5 == p.n) {
				CK(!strcmp(p.rows[at + 1].label, T(S_ABOUT_THANKS_TIPS)), "the tips have no heading");
				CK(!strcmp(p.rows[at + 2].value, ABOUT_TIP_ADDRESS), "the tips have no address");
				CK(!p.rows[at + 3].label && !p.rows[at + 3].value, "the foot has no rule");
				CK(!strcmp(p.rows[at + 4].label, T(S_ABOUT_LICENSES)), "the foot has no note");
			}
			if (p.n > rows) rows = p.n;
		}
	}
	about_thanks_free(&p);
	CK(!p.rows && !p.text && !p.n, "a page let go of is empty");
	if (!fails) printf("ok: every name of the Thanks tables is on the page, whole, in %d languages (at most %d rows)\n",
	                   LANG_COUNT, rows);
	return fails != 0;
}
