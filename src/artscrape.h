/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ARTSCRAPE_H
#define ZYPEROS_ARTSCRAPE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "dlcard2.h"

/* Box art, from libretro's thumbnail collection.
 *
 * A port of tools/scrape-art.py, which is still the way to fill a card from a
 * host. The rules are the tool's and were measured there over 178 ROMs on
 * 2026-08-29; carrying them over exactly is the point, because the tempting
 * simplification is the one that loses a sixth of the library:
 *
 *     exact filename only                       148/178   83%
 *     plus stripping (Translated) and friends   158/178   88%
 *     fetch the index, match normalized titles  174/178   97%
 *
 * MATCHING IS AGAINST THE DIRECTORY INDEX, NOT BY GUESSING FILENAMES. Guessing
 * cannot find what it does not know to guess: Master System sat at 9 of 20
 * under every variant scheme, because libretro carries `Sonic The Hedgehog
 * (USA, Europe, Brazil) (En)` and the card has the same game without the
 * `(En)`. One index fetch shows that immediately and costs nine requests for
 * the whole library rather than one probe per ROM per guess.
 *
 * No account, no API key. That is why this source was chosen: ScreenScraper
 * refuses every call without a devid it issues by hand, and TheGamesDB now
 * refuses keyless requests outright.
 *
 * The four it cannot match are fan translations - romhacks, absent from any
 * No-Intro-derived database under those names. No provider has them and they
 * want art supplied by hand, which is what Over The Hare is for.
 *
 * AND WHERE NO NAME MATCHES, THE CHECKSUM. A file can carry a name the catalog
 * no longer uses - an older No-Intro name, a GoodTools one - and then no name
 * rule finds a cover libretro does have. A zip's own record of its ROM's CRC
 * names the dump in No-Intro's list, and No-Intro's names are what libretro
 * files its covers under. Measured 2026-09-14 on the main card: 29 more covers,
 * every one the right game, and all 50 Neo Geo Pocket misses turned out to be
 * names, not missing art.
 */

/* One index fetch per system, then one download per game that has no art. Art
 * that is already there is never replaced. With a ScreenScraper
 * account, a game with existing art but no stored title gets a metadata-only
 * request. A game with both keeps the no-request skip.
 *
 * Driven from a frame loop, one art_step per frame. No step waits on the
 * network: each starts a request or polls the one already running, so the
 * loop calling it goes on reading the power button - see art_step.
 *
 * The library is passed in rather than reached for. Nothing here should know
 * how the launcher stores its config, and a scraper that reads a global is a
 * scraper no check can hand a fixture to.
 *
 * `only` is NULL for the ordinary run. Given a ROM's name without its
 * extension, the run is that one game and nothing else.
 *
 * No run replaces a cover, one game's or all's, nor one that comes while its
 * own is on the way (mf_file_landed): a game's Cover and Video page does that,
 * and keeps the one there was. */
void art_begin(const systems_cfg *sys, const char *roms_dir, const char *only);
/* The second card for the next art_begin alone (src/dlcard2.h; NULL for
 * none): after `sys`'s consoles on the system card, the same consoles'
 * games on the second card, each cover and video in .media beside the game
 * on its card, its names under its own folder; a game the system card has
 * too left out. A run for one game (`only`) is the system card's. Once the
 * card's `there` says no, its part of the run ends: what was on its way for
 * it is dropped and nothing more is written there. */
void art_card2(const dl_card2 *c);
void art_cancel(void);
/* A run is under way: begun and neither finished nor cancelled. Auto Off waits
 * for it (src/taskhold.h): it is the one place that knows, whichever screen
 * stepped it. */
bool art_running(void);

/* One unit of work, so the caller can draw between them. Returns:
 *
 *    1  still going    - `now` says what it is doing
 *    0  finished
 *   -1  nothing started, or it could not begin at all
 *
 * A step starts one request - an index or an image - or polls the one in
 * flight, and never waits for it; the transfer runs in curl while the caller
 * draws. What a step can still cost is local work: parsing an index once it
 * has arrived, or checking whether a game's art is already on the card. */
int art_step(void);

/* What to put on screen. `now` is a game or a system name, never a URL. */
typedef struct {
	int  systems, systems_done;
	int  found, missing, skipped;
	int  named;         /* metadata-only successes, not downloaded covers */
	char now[128];       /* what it is doing: a game, or a system */
	/* Why a whole system was passed over, if one was. Kept apart from `now`
	 * because the two are wanted at different times: `now` is progress and is
	 * meaningless once the run ends, while this is the only thing worth
	 * saying afterwards. Showing `now` at the end left the panel naming the
	 * last game it fetched, which reads as still working on it. */
	char problem[128];
	int  passed;         /* consoles passed over, each with a reason */
	/* Who found what, for MENU > Scraper: covers from each source, in the
	 * order they are asked. `found` is their sum. */
	int  ss_found, lr_found, sg_found;
	int  snaps;          /* video snaps fetched (src/snaps.h) */
	/* Progress that moves with every game, for MENU > Scraper's first row.
	 * `looked`: games with no cover the run has asked about, each once,
	 * whichever source answered, and every one of a console it passed
	 * over; found + missing moved only when a console's last source was
	 * done with it. Then the run's second part, `details`: names, years
	 * and synopses for games that have a cover, `dlooked` of `dtotal`. */
	int  looked;
	bool details;
	int  dlooked, dtotal;
	/* The source being asked now, and the ones that said no for the run */
	int  src;            /* ART_SRC_* */
	bool ss_stopped, sg_stopped;
	/* What arrived last, for a screen that shows them coming in (MENU >
	 * Scraper's page): `found_seq` counts arrivals; the newest's picture,
	 * game and system, its source (ART_SRC_*), and whether a video came
	 * with it. A video for a game that had its cover arrives the same way,
	 * with that cover. */
	unsigned found_seq;
	char found_path[512], found_game[128], found_folder[64];
	int  found_src;
	bool found_video;
	bool found_names;    /* names and details came for it (with its video, or alone) */
	/* The system the run is on (its folder), for the screen's icon */
	char folder_now[64];
} art_progress;
enum { ART_SRC_NONE, ART_SRC_SS, ART_SRC_LR, ART_SRC_SG };

void art_status(art_progress *out);

/* Which systems get covers (MENU > Scraper's Systems): NULL, the default,
 * is every one. A system with covers off gets no cover pass and no names;
 * its videos, if it wants them, still come (ss_run_videos). A run for
 * one game (art_begin's `only`) wants its cover whatever the rule says. */
void art_covers_rule(bool (*on)(const char *folder));
/* Whether the details part asks names (and years, synopses) for covered
 * games with none: MENU > Scraper > Settings > Names and Details, on unless
 * the player turned it off (1.0.6). Off, the part asks only for the videos
 * a system with videos on is missing. For the runs that follow. */
void art_names(bool on);
/* Which systems' games get names: NULL, the default, is the covers rule's
 * (art_covers_rule) - names only where covers come. The Downloads page hands
 * its own when a run's covers are out and its names in, so names still come
 * for a system whose covers switch is on. A system whose cover pass is off
 * asks about every game, covered or not. For the runs that follow. */
void art_names_rule(bool (*on)(const char *folder));

/* How many games on these shelves have no cover yet: what MENU > Scraper
 * says it would fetch. One directory read and a stat per game, so for when a
 * screen opens, never per frame. Not while a run is going (art_missing). */
int art_count_missing(const systems_cfg *sys, const char *roms_dir);

/* EmulationStation's cover and video for a game in Roms/<folder>, `dir`
 * that folder's path (src/esmedia.h): a game with one counts as having a
 * cover, or a video, in the count above and in every pass of a run, so Box
 * Art fetches only for games with neither. The game's Cover and Video page
 * fetches whatever the game has. Set once by the launcher; unset, a game has
 * only its own. */
void art_es_media(bool (*cover)(const char *dir, const char *file, const char *stem),
                  bool (*video)(const char *dir, const char *file, const char *stem));

/* Whether what was fetched to `path` is a cover: a file that starts as a PNG or
 * a JPEG does. For the runs here and SteamGridDB's (src/sgdbrun.c). */
bool art_is_cover(const char *path);

/* Whether the shelf has a cover for the game now, its own
 * (<dir>/.media/<stem>.png, mf_file_there) or EmulationStation's: `dir` is
 * Roms/<folder>, `file` the game in it. Asked of the card each time, so the
 * card says what a name in capitals is, and no list that was read before.
 * What has one is not missing, and no run fetches one for it. */
bool art_has_cover(const char *dir, const char *file, const char *stem);

/* How the request that just finished went, for a log line: "HTTP 404,
 * 312 ms", or "no answer (curl 28), 60004 ms" when it never reached a server.
 * Here and in src/sgdbrun.c. */
const char *art_answer(void);

/* The matching rule, exposed because it IS the feature.
 *
 * Every percentage in the comment above rests on this one function agreeing
 * with tools/scrape-art.py's norm(). A port that drifts here does not fail -
 * it quietly finds a sixth fewer games, which looks exactly like libretro
 * having less art than it does. tools/artscrape-check.c runs both over the
 * real library and compares, the same way the two ROM hashers are checked
 * against each other. */
void art_norm(const char *in, char *out, size_t outn);
/* libretro's name for a shelf's games (its nth collection, 0 or 1), as its
 * thumbnails, its databases and its cheat list file them: "Nintendo - Super
 * Nintendo Entertainment System"; NULL when it has no more */
const char *art_lr_collection(const char *folder, int n);

/* How well `cand`'s region and language tags match `want`'s. Higher is better
 * and it may go negative.
 *
 * Exposed because it decides which of several identical-looking candidates a
 * game gets, and getting that wrong is silent: 1703 of the 13418 NES entries
 * normalize to a title some other entry also normalizes to, so a US dump could
 * be handed Japanese box art and nothing would say so. tools/artscrape-check.c
 * asserts the orderings that matter. */
int art_tag_score(const char *want, const char *cand);

/* The CRC32 of the ROM inside <dir>/<stem>.zip, as the zip itself records it.
 *
 * Exposed because ScreenScraper wants the same number and one implementation
 * of it is enough. It reads the central directory, so nothing is decompressed
 * and nothing is hashed - a few kilobytes, which is why it can run inside a
 * frame. The entry taken is the first the shelf's extensions allow, so a zip
 * carrying a readme beside the ROM is still named by the ROM.
 *
 * Zips only. 1,680 of this card's ROMs are zips and a loose file would have to
 * be read whole; false for one, which the caller treats as "ask by name". */
bool art_rom_crc(const char *dir, const char *stem, const char *exts,
                 uint32_t *crc);

/* ---- for the web page's Box art (Over The Hare, Down To The Wire) -------
 *
 * The browser on the other end fetches libretro's covers itself, from their
 * GitHub mirror, which lets a page read it where thumbnails.libretro.com does
 * not; the GKD Pixel 2 has no network of its own to ask. The device still
 * does the matching, with the rule above, so there is one copy of it. */

/* The nth libretro collection a shelf's covers are filed under (0, then 1),
 * or NULL when it has no more or the shelf is not in the table. */
const char *art_collection(const char *folder, int n);

/* Every game in `dir` (games are the files `exts` allows) with no cover yet,
 * by stem, handed to `fn` in folder order. Returns how many. Not while a Box
 * Art run is going: it reads the folder into the same list a run uses. */
int art_missing(const char *dir, const char *exts,
                void (*fn)(const char *stem, void *ctx), void *ctx);
/* The same for one of a system's folders on either card, less the games that
 * are another folder's on the shelf (src/dlcard2.h; NULL: none is) */
struct dl_apart;
int art_missing_apart(const char *dir, const char *exts, const struct dl_apart *apart,
                      void (*fn)(const char *stem, void *ctx), void *ctx);

/* Whether a run looks for a shelf's missing covers at all: libretro has a
 * collection for it, or SteamGridDB a key to ask (src/sgdb.h). A run passes
 * a shelf with neither over ("not in the table"), so a count of the covers
 * a run would look for (scraper_count_sys) has none of that shelf's. */
bool art_covers_source(const char *folder);

/* The match for `base` among `names`, one catalog name a line without its
 * .png, as the web page sends a collection's listing: exact first, then
 * normalized, tags scoring a tie, exactly as a Box Art run matches. */
bool art_match_list(const char *base, const char *names, char *out, size_t outn);

/* The loose pass, the last try for a game every other pass missed: (...) and
 * GoodTools' [...] flags dropped, accents folded, "and" and "&" dropped, and
 * "The" dropped where it opens or closes the title. art_norm is untouched, so
 * nothing the other passes matched changes. */
void art_norm_loose(const char *in, char *out, size_t outn);
bool art_match_loose(const char *base, const char *names, char *out, size_t outn);

/* The last try of all, for the web page's run: a card title with no subtitle
 * matched to a catalog title that adds one (Baseball Stars to Baseball Stars -
 * Pocket Sports Series), only when every title it fits is the same game. */
bool art_match_subtitle(const char *base, const char *names, char *out, size_t outn);

/* The name a No-Intro list (libretro-database's .dat, as text) gives the dump
 * with this CRC32, or false. With art_rom_crc, the checksum pass: a game whose
 * file carries a name the catalog no longer uses, found by what it is. */
bool art_dat_name(const char *dat, uint32_t crc, char *out, size_t outn);

/* ---- for a game's Cover and Video page (DESIGN.md 11.34) ----------------
 *
 * libretro's picture of `kind` - "Named_Boxarts", "Named_Titles" or
 * "Named_Snaps" - for `name` in `collection` (art_collection), and the
 * listing of a collection's covers; false when either would be cut short. */
bool art_lr_url(const char *collection, const char *kind, const char *name,
                char *out, size_t n);
bool art_lr_index_url(const char *collection, char *out, size_t n);
/* The name libretro files `base`'s cover under in that listing (as fetched,
 * HTML, NUL-ended): exact, then normalized with tags scoring a tie, then
 * loosely - a Box Art run's passes, but the checksum's */
bool art_match_index(const char *html, const char *base, char *out, size_t outn);

#endif
