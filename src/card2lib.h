/* SPDX-License-Identifier: GPL-3.0-only */
/* The second card's games (DESIGN.md "A second card"): on a handheld with a
 * second card slot (plat_card_slots() > 1), the games of the card in it, read
 * while cardslot has it mounted (src/card2.h) and its Use for Games is on,
 * join the shelves as one library with the system card's.
 *
 * THE CARD AS IT IS. A second card often comes from another firmware, with
 * its own tree: its games root is its "roms" or "Roms" folder in any case,
 * else its top (card2_games_root). Each system's folder there is chosen by
 * the shelves' own rule (src/folderpick.h): ZyperOS's folder while it has
 * games, else the EmulationStation folder with the most (ROCKNIX's "gba"),
 * and every other of its folders with games beside it (Knulli's cps1, cps2
 * and cps3). Nothing on it is moved or renamed.
 *
 * THE SAME GAME ON BOTH CARDS (the same system, the same launch path under
 * each card's folder for it) is listed once: the system card's copy, which
 * plays, whose saves, states, title and play time are the game's. The second
 * card's copy is kept apart, in `both`: MENU > System > Storage offers to
 * delete it ("Games on Both Cards"), and the shelf never shows it.
 *
 * This half reads and compares: no SDL, no shelf. card2_listing_read runs on
 * any thread (the library's listing thread, Storage's walk), and
 * tools/card2lib-check.c links it with src/folderpick.c, src/library.c,
 * src/config.c, src/db.c and the strings (card2_card_name). */
#ifndef ZYPEROS_CARD2LIB_H
#define ZYPEROS_CARD2LIB_H

#include "card2.h"
#include "config.h"
#include "device/profile.h"
#include "library.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Whether anything of a second card can show at all: a handheld whose
 * profile has a second slot (`plat_card_slots() > 1`) running a system that
 * has cardslot, which finds, mounts and ejects the card (its "has" line,
 * plat_system_has). An R36S on a system older than its ZyperOS folder has
 * no cardslot, and then nothing of a second card is drawn, asked or read:
 * the question, the pop-ups, the Card row, the status corner's mark,
 * Storage's second card. It reads the system's file each time: a caller
 * that asks every frame keeps the answer, which cannot change while the
 * launcher runs. Inline, so only a caller links src/profile.c. */
static inline bool card2_offered(void)
{
	return plat_card_slots() > 1 && plat_system_has("cardslot");
}

/* One system's games in one folder of the second card. A system whose games
 * are in several folders there has one of these for each, the one its shelf
 * reads as its own first and then its siblings (src/library.h, "The folders
 * of one shelf"), all with its tag. */
typedef struct {
	char tag[16];
	int  sib;               /* 0 the shelf's own, else its games' game_entry.sib */
	/* Its folder on the second card, under the games root ("gba"), as the
	 * card spells it; and the system card's for the same system, the one
	 * its shelf reads there (systems.cfg's folder after the choice) */
	char folder[LIB_NAME];
	char sys_folder[CFG_STR];
	char exts[CFG_STR];
	bool hooked;            /* its games are folders (lib_shelf_hooked) */
	/* What joins the shelf: a listing (lib_scan_listing), each entry's
	 * `card` 1, the copies the system card also has taken out */
	game_list list;
	/* Those copies, the second card's, never on a shelf; and each one's
	 * size on the second card (its file, or a game that is a folder whole) */
	game_list both;
	unsigned long long *both_bytes;
} card2_shelf;

typedef struct {
	char root[LIB_PATH];    /* the games root read: "/mnt/SDCARD2/roms" */
	card2_shelf *shelves;   /* the systems with a game there, in systems.cfg's order */
	int count;
	int games;              /* on the shelves, the both copies not counted */
	int both;               /* the copies the system card also has */
	unsigned ms;            /* how long the read took */
	/* The folders it reads that the card could not (lib_read_fault: a
	 * damaged exFAT's EIO): each one's name under `root` ("gba"), "" for
	 * `root` itself. Not empty folders and not an error that stops the
	 * read: they have no games, and the rest of the card is read. Only the
	 * folders a listing reads: the root and each system's, by ZyperOS's
	 * name and its EmulationStation names on the card. Under the card's
	 * mount, card2_root_shown(root) "/" name. */
	char (*unread)[LIB_NAME];
	int unread_n;
} card2_listing;

/* Read the second card's games root `root` (card2_games_root) for every
 * system of `s` but MP4's, which stays on the system card. Its Ports folder's
 * scripts are ports like the system card's, but PortMaster's own: PortMaster
 * and its runtimes are the system card's (res/portmaster/control.txt).
 * `s` is systems.cfg with each system's folder the one its shelf reads on
 * the system card (shelf_folders_apply); `sys_roms` is the system card's
 * games root (P_ROMS), where a game the second card has too is looked for.
 * False when the root cannot be read; `out` is then empty. */
bool card2_listing_read(const systems_cfg *s, const char *sys_roms, const char *root,
                        card2_listing *out);
/* The same, saying as it goes how many games it has found on the card so
 * far, the ones the system card has too among them (lib_seen_fn's rules, and
 * the number never goes back). `seen` NULL is card2_listing_read. */
bool card2_listing_read_seen(const systems_cfg *s, const char *sys_roms, const char *root,
                             card2_listing *out, lib_seen_fn seen, void *ctx);
void card2_listing_free(card2_listing *l);
/* A listing's fingerprint: its systems, their folders, and their games and
 * the copies the system card has too, in any order. The same card read
 * again after it was out says whether its games moved meanwhile. */
uint64_t card2_listing_digest(const card2_listing *l);
/* The shelf of system `tag` in it, or NULL: its own folder's. Then its next
 * folder's after `after`, NULL past the last. */
card2_shelf *card2_listing_find(card2_listing *l, const char *tag);
card2_shelf *card2_listing_next(card2_listing *l, const card2_shelf *after);
/* The folder of system `tag` with the game of launch path `file` among the
 * ones that join its shelf, its place in it into `k`; NULL for none */
card2_shelf *card2_listing_game(card2_listing *l, const char *tag, const char *file, int *k);

/* THE LISTING KEPT FOR THE NEXT START. A big card takes seconds to list, so
 * after a power-on its games came long after the home, which said "No games
 * yet" where only the second card has any (15,000 games there, a few seconds
 * at every start: 2026-12-24). The listing the shelves hold is
 * kept in a file on the system card, beside the saved library, under a key
 * of what it was read from: the card's serial and size, where it is mounted,
 * this ZyperOS, and what systems.cfg says (the folders a listing reads). A
 * start whose key is the same shows the kept games at once and reads the
 * card again behind them, so a game a computer added or took is right a few
 * seconds later; another card, another ZyperOS, a bad or cut file, or a
 * listing that had folders it could not read is never used, and the card is
 * read as before. The key has nothing that a power-off changes: not
 * cardslot's sequence nor the boot's id, and not systems.cfg's inode or
 * time, which FAT and exFAT do not keep from one mount to the next. A native
 * port's exit, which starts a new launcher, finds the same file.
 * Nothing of it is ever written on the second card.
 *
 * card2_keep_path: `saved-library-card2` in `userdata`, the system card's own
 * data; ZYPEROS_CARD2_KEEP when set ("" for none), and none on a host
 * standing in for cardslot (ZYPEROS_CARDSLOT_STATE). False for none. */
typedef struct {
	char serial[40];
	unsigned long long size;     /* the card's, in bytes */
	char mount[128];
	char version[48];            /* ZyperOS's */
	uint64_t systems;            /* a sum of systems.cfg's bytes */
} card2_keep_key;

bool card2_keep_path(const char *userdata, char *out, size_t n);
/* The key of the mounted card `st` for this `version` and the systems file at
 * `systems_path`; false for a card not mounted or a systems file that cannot
 * be read */
bool card2_keep_key_of(const card2_state *st, const char *systems_path, const char *version,
                       card2_keep_key *k);
bool card2_keep_key_same(const card2_keep_key *a, const card2_keep_key *b);
/* `l` as the file's bytes under `k` (malloc'd, `*len` of them); NULL for a
 * listing with folders it could not read, which is not one to keep */
void *card2_keep_pack(const card2_keep_key *k, const card2_listing *l, size_t *len);
/* Those bytes at `path`, replaced whole (src/atomic.h): with the power gone or
 * the card full while they are written, what was kept is as it was */
bool card2_keep_put(const char *path, const void *bytes, size_t len);
/* Both; a listing with folders it could not read removes what was kept: the
 * next start says what the card could not read, rather than show its games */
bool card2_keep_save(const char *path, const card2_keep_key *k, const card2_listing *l);
/* How many games the read behind the file at `path` found on card `serial`,
 * the ones on both cards among them: what a bar over the next read of that
 * card fills against, though its listing itself is not to be used (another
 * version of ZyperOS, a changed systems file). 0 when it is not known. */
int card2_keep_games(const char *path, const char *serial);
/* The listing kept at `path`, when its key is `want` and the file is whole;
 * false, `out` empty, otherwise */
bool card2_keep_load(const char *path, const card2_keep_key *want, card2_listing *out);
void card2_keep_drop(const char *path);

/* A game on both cards: the second card's copy, which Storage may delete
 * (src/gamedel.h's rules: its file, or its own folder for a game that is a
 * folder); the system card's stays */
typedef struct {
	const char *tag;
	const char *root;        /* the second card's games root */
	const char *folder;      /* its folder there */
	const char *sys_folder;  /* the system card's folder for the system */
	const char *file;        /* the launch path under each folder */
	const char *name;        /* the stem: art and identity */
	unsigned dir;            /* game_entry.dir: the folders it is only kept in */
	bool hooked;
	unsigned long long bytes; /* the second card's copy */
} card2_both;

void card2_listing_both_each(const card2_listing *l, void (*fn)(const card2_both *b, void *ctx),
                             void *ctx);
int card2_listing_both_count(const card2_listing *l);

/* The same, of the listing the library holds now (the shelves' last read of
 * the second card), on the main thread: none while its Use for Games is off
 * or no second card was read. card2_lib_hold gives the library's listing
 * (NULL: none), which it keeps until the next. */
void card2_both_each(void (*fn)(const card2_both *b, void *ctx), void *ctx);
void card2_lib_hold(const card2_listing *l);
const card2_listing *card2_lib_held(void);

/* The games root as a person reads it, from the card's mount: "roms" for
 * "/mnt/SDCARD2/roms", "" when the games are at the card's top. The
 * question's "1,019 games in roms/", Storage's "212 games · roms/psx". */
void card2_root_shown(const char *root, const char *mount, char *out, size_t n);

/* Where a game of the shelves is, by its card (game_entry.card): its games
 * root, `sys_roms` (P_ROMS) for the system card's, the second card's for
 * its (the library's listing's, card2_lib_hold); and its folder there, by
 * its number (game_entry.sib): on the system card `sys_folder` (the
 * system's, systems.cfg's) or its sibling, by the system's `home`; on the
 * second card the ones its system's shelf reads there. src/card2_shelf.h's
 * game_roms_root and game_folder ask these for a shelf's game.
 * card2_system_folder is for a game known by its system and launch path
 * alone: the system's `k`th folder of them all, from 0, the system card's
 * and then the second card's, its games root into `root`; NULL past the
 * last. */
const char *card2_game_root(const char *sys_roms, int card);
const char *card2_game_folder(const system_cfg *s, int card, int sib);
const char *card2_system_folder(const system_cfg *s, const char *sys_roms, int k, const char **root);
/* The folder of the system card a copy of a system's game `file` is in: its
 * own, `sys_folder`, or one of its siblings, by its `home`; NULL for none */
const char *card2_twin_folder(const char *sys_roms, const char *home, const char *sys_folder,
                              const char *file);
/* Whether another folder of the shelf (src/library.h, "The folders of one
 * shelf") on the card whose games root is `root` has a file at `file`,
 * `folder` being the game's own: the shelf lists one of the two, so a delete
 * or a rename of the one listed brings the other back, and a rename onto
 * that name would take a game off the shelf */
bool card2_game_twice(const system_cfg *s, const char *sys_roms, const char *root,
                      const char *folder, const char *file);

/* cardslot's state as the launcher last read it (src/card2.h), followed in
 * one place: card2_follow takes card2_changed's news and reads the file
 * again when it moved, true then. Every loop that follows the card calls it
 * (the shelf's, Storage's): card2_changed's news are taken once, by
 * whichever asks first, so none calls card2_changed itself. card2_gen
 * counts the reads that changed what it says, so a part can tell it moved
 * while another loop ran. */
bool card2_follow(void);
const card2_state *card2_now(void);
unsigned card2_gen(void);

/* ---- the library's rules, as the shelf follows the card (src/card2_shelf.c)
 *
 * What the library holds of the second card, and what it does as cardslot's
 * state moves or Storage turns Use for Games over, apart from the shelves
 * so tools/card2lib-check.c holds every case. */
typedef struct {
	char serial[40];   /* the card whose games are on the shelves; "" for none */
	bool out;          /* ...and it is out of its slot: they are grey */
	bool away;         /* the slot was empty, or its card unusable, since the start */
	/* ...and it is in its slot for the repair Storage asked for (cardslot's
	 * "repairing"): grey too, and nothing said, as it did not leave */
	bool repairing;
	/* The slot was seen empty (cardslot's "absent"), so the card in it now
	 * went in while the handheld ran: the first pop-up after it says to
	 * put it in with the handheld off next time, and takes this
	 * (card2_put_in_take). A card in at the start never sets it. */
	bool put_in;
} card2_lib;

/* Whether a card went in while the handheld ran and that is not said yet;
 * false after it is asked once (until the slot is empty again) */
bool card2_put_in_take(card2_lib *lib);

typedef enum {
	CARD2_DO_NOTHING,
	CARD2_DO_GREY,     /* its games stay, grey: "Second card out" */
	CARD2_DO_ASK,      /* a card not seen: listed, then the question */
	CARD2_DO_READY,    /* in at the start and used: listed and joined, "Second card ready" */
	CARD2_DO_BACK,     /* in again, or put in later, and used: "Second card back" */
	CARD2_DO_JOIN,     /* Use for Games turned on: listed and joined (Storage says so) */
	CARD2_DO_DROP,     /* another card in, or Use for Games off: its games leave */
	CARD2_DO_REPAIR,   /* the asked repair begun: its games grey, nothing said */
	CARD2_DO_MENDED,   /* mounted after the repair: read again, nothing said */
} card2_do;

/* The state as it moved, `use` the card's Use for Games (card2_use): what
 * comes first. After CARD2_DO_DROP the caller asks again. Notes the slot
 * left empty in `lib` (away), which tells a card put in later from one
 * that was in at the start. */
card2_do card2_decide(card2_lib *lib, const card2_state *st, int use);
/* Use for Games turned over for the card in */
card2_do card2_decide_use(const card2_lib *lib, const card2_state *st, int use);
/* Whether `g` is drawn grey: a second card's game while its card is out */
bool card2_grey(const card2_lib *lib, const game_entry *g);

/* A system's second card games, of every folder of it there, added to its
 * shelf's finished listing `l` (card2_join); how many */
int card2_join_all(card2_listing *from, const char *tag, game_list *l);

/* The system card's copy of a game on both cards deleted: the second
 * card's copy, kept apart until now, back with the card's games to join
 * (`card` 1). True when there was one. */
bool card2_unhide(card2_listing *l, const char *tag, const char *file);

/* A shelf's second card games added to the listing `l` of its system, which
 * is finished (lib_scan_finish): `sh`'s games, titled by their own folder's
 * rows in the card's library (a key apart from the system card's), each
 * `card` 1, but those whose launch path the system card's listing has (in
 * any case: they were copied over since the second card was read), as one
 * list in the shelf's order (lib_list_join). How many joined. */
int card2_join(const card2_shelf *sh, game_list *l);

/* A card's name in the language that is on: 0 "System Card", 1 "Second
 * Card" (res/strings/card2.txt, GLOSSARY.md) */
const char *card2_card_name(int card);

/* Whether a second card's game can start: its launch file `file` in its
 * system's folder `dir` opens as a plain file with no link on the way or
 * at its end (src/card2io.h), and every file its sheet names (a .cue's
 * tracks, an .m3u's discs and theirs, src/sheet.h) is one too, none of
 * them out of the folder. The listing lists no link and no FIFO; this is
 * the card as it is when the game would start, since the core opens these
 * files by their paths itself. */
typedef enum {
	CARD2_GAME_PLAIN,
	CARD2_GAME_GONE,     /* the launch path itself no longer exists */
	CARD2_GAME_REFUSED,  /* unsafe file, unreadable or a bad disc sheet */
} card2_game_check;
card2_game_check card2_game_plain(const char *dir, const char *file);

#endif
