/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_REPORTLINK_H
#define ZYPEROS_REPORTLINK_H

#include <stdbool.h>
#include <stddef.h>

/* The Board's address, the link's base and where the logs go
 * (BASE/tickets). A test build points at the try-out with
 * `make BOARD_URL=https://...` (mk/native.mk, mk/cross.mk); a host's desk
 * build reads $ZYPEROS_BOARD_URL too (src/report_screen.c). */
#ifndef ZYPEROS_BOARD_URL
#define ZYPEROS_BOARD_URL "https://zyperos.com/board"
/* The Board's answer to logs sent (POST BASE/tickets, 201): the ticket,
 * ten of "abcdefghjkmnpqrstuvwxyz23456789", then at most a line end. Into
 * `out`; false, and "" there, for anything else, so a reply that is not one
 * never goes into the link. */
bool report_ticket(const char *body, char *out, size_t n);

#endif

/* MENU > Help > Report a Bug's link: the Board's short report address,
 * zyperos.com/board/r, with one-letter keys, so the QR code a phone reads
 * off a 2.4-inch screen has few, large squares (33 a side with a board and a
 * restart code, 37 with a logs ticket). The Board opens its bug form filled
 * in from it. Only what About already shows goes in: the handheld, the
 * version, the board, the Last Restart code; no name, no network. Plain C,
 * no SDL, so tools/reportlink-check.c holds it on the host. */

typedef struct {
	const char *handheld;  /* the profile's id: pixel2, r36s, brick... */
	const char *version;   /* ZYPEROS_VERSION */
	const char *board;     /* zyperos.board= from the kernel's line: the Installer's
	                          board id (v21), panel:ID or clone:ID; NULL for none */
	const char *restart;   /* lastboot's code ("K1W · 0.6 s"), or NULL */
	const char *ticket;    /* the Board's ticket for the logs sent, or NULL */
	/* The Board's page: NULL or "r" its report form; "t" a test build's
	 * tests (Tests and Fixes > Test This Build), which takes the board as
	 * b= alone, never an older card's panel or clone */
	const char *page;
	/* k=: the form's kind, "i" an idea (MENU > Help > Suggest an Idea), or
	 * NULL for a bug */
	const char *kind;
} report_facts;

/* `base` (https://zyperos.com/board) + "/r?h=..&v=..&b=..&r=..&t=..&k=.."
 * into `out` ("/t?h=..&v=..&b=..&t=.." for page "t"): the board as b=, p=
 * or c=, the restart code's first word alone (K1W). A value with anything
 * but letters, digits, '.', '_' and '-' is left out. Returns the length, or
 * -1 when it does not fit in `n`. */
int report_link(const char *base, const report_facts *f, char *out, size_t n);

/* The word zyperos.board=VALUE of a kernel line into `out`, "" when none */
void report_board_from_cmdline(const char *line, char *out, size_t n);

/* The Board's answer to logs sent (POST BASE/tickets, 201): the ticket,
 * ten of "abcdefghjkmnpqrstuvwxyz23456789", then at most a line end. Into
 * `out`; false, and "" there, for anything else, so a reply that is not one
 * never goes into the link. */
bool report_ticket(const char *body, char *out, size_t n);

/* A test build's name, the version's pre-release part, into `out`: "rc.3"
 * of 1.1.2-rc.3, "r36s-test.7" of 1.1.1-r36s-test.7. A test build is a
 * release candidate (-rc.N) or a test card's build whose last word is test
 * (-...-test.N, tools/test-card.sh); a release, a kit and any other
 * pre-release are not: false, and "" in `out`. MENU > Help > Tests and
 * Fixes > Test This Build (src/testbuild_screen.h) is there only on one. */
bool report_test_build(const char *version, char *out, size_t n);

#endif
