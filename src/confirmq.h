/* SPDX-License-Identifier: GPL-3.0-only */
/* Every question the launcher asks with two answers (DESIGN.md 11.3, "A
 * question with two answers"), in one table: its heading (the action, "Delete
 * Game"), how its words are made, its two answers in their places - the safe
 * one on the left, where the cursor starts - and what each answer does.
 *
 * One table, so one pattern: a screen names its question (CQ_GAME_DELETE)
 * and the words it puts in it (the game's name), and this says the rest. The
 * panel itself is src/ds/confirm.h and the run of it src/main.c's
 * confirm_ask. Plain C over the string tables (src/i18n.h), no SDL, so
 * tools/confirm-check.c holds every question without a screen.
 *
 * My picks in the confirm panels lab (2026-11-22): the two answers side by
 * side, Cancel on the left with the cursor on it, the answer that loses
 * something in **warning**, a short heading with the item's name in the
 * question, B's glyph in the answer B gives, a press before the panel goes,
 * each answer a raised slab. */
#ifndef ZYPEROS_CONFIRMQ_H
#define ZYPEROS_CONFIRMQ_H

#include <stdbool.h>
#include <stddef.h>

#include "i18n.h"

typedef enum {
	CQ_WIFI_FORGET,          /* Forget in a saved network's details (MENU > Wi-Fi) */
	CQ_WIFI_FORGET_JOINED,   /* ...the network the handheld is on */
	CQ_P8_RESTART_DISPLAY,   /* your PICO-8's Display row, a mode not on */
	CQ_P8_RESTART_BUTTONS,   /* your PICO-8's menu closing after new buttons */
	CQ_P8_RESET,             /* your PICO-8's Reset row, its Reset Game hotkey */
	CQ_GAME_RESET,           /* the Reset Game hotkey over a game */
	CQ_SPLORE_WIFI,          /* Splore with no network and a radio */
	CQ_CHEATS_CRASH,         /* a game that stopped last time with cheats on */
	CQ_CHEATS_FIRST,         /* a game's first cheat while achievements count */
	CQ_HOTKEYS_SWAP,         /* keys another hotkey has */
	CQ_HOTKEYS_RESET_GAME,   /* Reset Hotkeys, Applies To This Game */
	CQ_HOTKEYS_RESET_SYSTEM, /* ...a system */
	CQ_HOTKEYS_RESET_EVERY,  /* ...Every Game, or MENU > System > Hotkeys */
	CQ_STORE_UNUSED_ART,     /* Storage's Unused Art */
	CQ_STORE_OLD_STATES,     /* Storage's Old Save States */
	CQ_STORE_SYS_SNAPS,      /* a system's page of Storage, Delete Video Snaps */
	CQ_STORE_MEDIA_FOLDER,   /* an album, a book, a folder of videos */
	CQ_STORE_MEDIA_FILE,     /* a song, a book, a video */
	CQ_STORE_ORPHAN_PORT,    /* a port folder whose script is not on the card */
	CQ_STORE_FREE,           /* Storage's Free Games */
	CQ_STORE_FREE_SYNC,      /* ...while Sync is on: their saves stay */
	CQ_GAME_DELETE,          /* Delete Game */
	CQ_PORT_DELETE,          /* Delete Game on a PortMaster port */
	CQ_PORT_DELETE_STATES,   /* and on one with save states */
	CQ_ROLLBACK,             /* System Update's Roll Back */
	CQ_COLLECT_DELETE,       /* Delete Collection */
	CQ_PLAYLIST_DELETE,      /* MP4's Delete Playlist */
	CQ_ALBUM_SWAP,           /* a button another of Album's shortcuts has */
	CQ_ALBUM_FOREVER,        /* Delete Forever, on a picture in Album's Recently Deleted */
	CQ_ALBUM_FOREVER_STAYS,  /* the same, for one the player's Immich server has, it said so just now */
	CQ_ALBUM_FULL,           /* Delete on a card with no room for Recently Deleted: off it at once */
	CQ_ALBUM_FULL_STAYS,
	CQ_IMMICH_DISCONNECT,    /* Immich's Disconnect */
	CQ_IMMICH_GONE,          /* files that were backed up and are not in Immich any more, sent again */
	CQ_IMMICH_CARD,          /* a card whose backup is another Immich account's */
	CQ_IMMICH_NET,           /* another private network than the one Immich was signed in on */
	CQ_IMMICH_NEW_CARD,      /* a card with pictures that the backup has not seen */
	CQ_MEDIA_VIDEO_DELETE,   /* a game's Video page, Delete */
	CQ_SGDB_UNLINK,          /* SteamGridDB's Unlink */
	CQ_SS_UNLINK,            /* ScreenScraper's Unlink */
	CQ_SNAPS_DELETE_ALL,     /* the Video Snaps page's Delete */
	CQ_BUTTONS_RESET_GAME,   /* Reset Buttons, Applies To This Game */
	CQ_BUTTONS_RESET_ALL,    /* ...All <System> */
	CQ_USB_OFFER,            /* Zyper's one-time offer of Automatic */
	CQ_RA_SIGN_OUT,          /* RetroAchievements' Sign Out */
	CQ_MESH_SIGN_OUT,        /* Private Network's: %s its service */
	CQ_DL_DELETE_VIDEOS,     /* Downloads > On the Card's Videos */
	CQ_DL_DELETE_CHEATS,     /* ...Cheats */
	CQ_DL_DELETE_SETS,       /* ...Achievements */
	CQ_DL_SYS_VIDEOS,        /* Downloads' Systems, X on a Videos cell */
	CQ_DL_SYS_SETS,          /* ...an Achievements cell */
	CQ_DL_SYS_CHEATS,        /* ...a Cheats cell */
	CQ_BT_FORGET,            /* Forget in a paired headset's details (MENU > Bluetooth) */
	CQ_LINK_GAMBATTE,        /* the Link Cable row on a Game Boy game on mGBA */
	CQ_STORE_DS_COPIES,      /* Storage's Unpacked DS Games (src/dscache.h) */
	CQ_UPDATE_TEST,          /* MENU > Update Channel going to Test */
	CQ_STICKS_RESET,         /* START on Calibrate Sticks, a calibration kept */
	CQ_PHONE_NET,            /* a phone's tethering on a port that is a host by default */
	CQ_IPHONE_NET,           /* an iPhone there, which has to trust the handheld first */
	CQ_CARD2_ASK,            /* a second card not seen yet, in its slot (src/card2_shelf.h) */
	CQ_STORE_BOTH,           /* Storage's Games on Both Cards: the second card's copies */
	CQ_STORE_REPAIR,         /* Storage's Repair of the second card (cardslot's fsck) */
	CQ_SYNC_STOP,            /* A on a device on Sync's Devices page */
	CQ_GAME_DELETE_SYNC,     /* Delete Game while Sync is on: its saves and states stay */
	CQ_COREOPTS_RESET,       /* Core Settings' Reset Core Settings, for every game of the system */
	CQ_REPORT_METERED,       /* Report a Bug's logs, online through a phone's tethering */
	CQ_REPORT_WIFI,          /* Report a Bug with Wi-Fi off on a handheld that has it */
	CQ_TEST_START,           /* a test build's first start (src/testbuild_screen.h) */
	CQ_TEST_DONE,            /* Test This Build's I'm Done, the logs to go */
	CQ_TEST_DONE_OFF,        /* ...with no internet: the report without logs */
	CQ_BT_STOP,              /* B or MENU while a Board Test runs (src/boardtest_screen.h) */
	CQ_BT_EARLY,             /* a Board Test that was cut short: its answers, kept or not */
	CQ_BT_DONE,              /* ...or that was done, and nobody said */
	CQ_COREOPTS_RESET_SHELF, /* a system's menu's Reset Core Settings, no game running */
	CQ_COREOPTS_START,       /* a start that ended before its first frame, with picks */
	CQ_SHARE_LEAVE,          /* B on the home in Share Games' pick mode, with games picked */
	CQ_DRIVE_SSH,            /* the USB cable's Flash Drive while Developer Mode's SSH runs on the cable */
	CQ_PORT_QUIT_UNSAVED,    /* Quit over a port that cannot be saved now (src/port_saves.h) */
	CQ_PORT_OFF_UNSAVED,     /* ...POWER */
	/* A port that closed as it started, and why (src/portclosed.h): the
	 * first five with Close alone, as no report can change them */
	CQ_WHY_RETROARCH, CQ_WHY_MEMORY, CQ_WHY_PORTMASTER, CQ_WHY_FILES,
	CQ_WHY_ROOM,
	CQ_WHY_LIBRARY, CQ_WHY_OLD_SYSTEM, CQ_WHY_OLD_PORT, CQ_WHY_BAD_LIBRARY,
	CQ_WHY_BAD_RUNTIME, CQ_WHY_PROGRAM, CQ_WHY_CRASH, CQ_WHY_ERROR,
	CQ_DL_METERED,           /* Downloads and Get What's Missing, online through a phone's tethering */
	CQ_APP_REMOVE,           /* Remove App (DESIGN.md 11.105) */
	CQ_APP_REMOVE_FOLDER,    /* ...on an app with a card folder: the player's files in it stay */
	CQ_APP_INSTALL,          /* Install App: an app that asks for something, before it is installed */
	CQ_APP_UPDATE,           /* Update App: an update that asks for more than the version on the card */
	CQ_APP_STOPPED,          /* Stopped App: A on an app the catalog stopped, a safe version in the store */
	CQ_APP_STOPPED_NONE,     /* ...and no safe version yet */
	CQ_POWER_OFF,            /* turning the handheld off from the screen (src/powerask.h) */
	CQ_WIFI_STOP_USERS,       /* A in a paused game on a page-only device */
	CQ_WIFI_OFF_PLAYER,
	CQ_WIFI_OFF_LINK,
	CQ_HOT_OFF_PLAYER,
	CQ_HOT_OFF_LINK,
	CQ_HOT_OFF_XFER,
	CQ_HOT_OFF_SHARE,
	CQ_WIFI_OFF_XFER,        /* Quick Settings' Wi-Fi off while File Transfer runs over it */
	CQ_WIFI_OFF_SSH,         /* ...an SSH session */
	CQ_WIFI_OFF_SHARE,       /* ...Share Screen, while somebody watches */
	CQ_SHARE_SHOW_ALL,       /* Show private screens during this share only */
	CQ_USB_OFF,              /* turning off power to devices on the USB port */
	CQ_COUNT
} cq_id;

/* What an answer does, beside its words */
enum {
	/* The right answer loses what no press brings back (files, a password,
	 * play since a save, your own buttons): its words in **warning** */
	CQ_LOSES  = 1u << 0,
	/* B gives no answer: it leaves with nothing done, and no answer carries
	 * its glyph. The two that both go on (Splore's, the cheats'), and the
	 * two where the left answer itself does something that stays (the USB
	 * offer's Keep Asking, saved for good; PICO-8's Later, the cart going on
	 * with the menu closed). Otherwise B gives the left answer, Cancel. */
	CQ_B_NONE = 1u << 1,
	/* cq_text's first argument is a count, which picks the question's plural
	 * form (TN): its first conversion (%d), or a number the words do not say */
	CQ_COUNTED = 1u << 2,
	/* The cursor starts on the right answer: a question whose right answer
	 * is the one nearly everybody gives and loses nothing, where the left
	 * is only a "not now" that something else can undo later (a second
	 * card's Add Its Games, which Storage's Use for Games turns off again) */
	CQ_START_RIGHT = 1u << 3,
	/* Its heading is a format with one %s, the second card slot's name as
	 * the handheld prints it ("TF2", plat_slot2_name): cq_heading */
	CQ_HEAD_SLOT2 = 1u << 4,
	/* Its heading is a name alone (a port's), no action: it says what
	 * happened to it and asks nothing. `heading` is S_COUNT */
	CQ_HEAD_NAME = 1u << 5,
	/* One answer, the left, as wide as the panel: there is nothing to
	 * choose. `right` is S_COUNT */
	CQ_ONE = 1u << 6,
};

typedef struct {
	const char *name;   /* its shot's name (--ask NAME) and the check's */
	str_id heading;     /* the action, in Title Case: never a question */
	str_id text;        /* the question's words, a format */
	str_id text2;       /* what goes with it, joined after (panel.join), or S_COUNT */
	str_id left;        /* the safe answer, where the cursor starts */
	str_id right;       /* the action; S_COUNT with CQ_ONE */
	unsigned flags;
} cq_def;

const cq_def *cq_of(cq_id q);
/* By its name; CQ_COUNT for none */
cq_id cq_named(const char *name);

/* The question's words with the screen's in it: `text` formatted, and
 * `text2`'s after it, joined as panel.join joins two sentences. A question
 * with a `text2` takes only strings (const char *), `text`'s first and then
 * `text2`'s, as many as their conversions say; one without, whatever its
 * format takes. */
void cq_text(cq_id q, char *out, size_t n, ...);
/* The two sentences a question of two was made of by cq_text, lately, for
 * the host's check of what is drawn (each is its own string there) */
bool cq_parts(const char *whole, const char **one, const char **two);

/* The answer a question was given, as confirm_ask says it */
enum { CQ_NONE = 0, CQ_LEFT = 1, CQ_RIGHT = 2 };

/* ---- the keys (DESIGN.md 11.3): the run's rule, without a screen ---------- */

/* What one pass's input is to the panel: a direction (fresh or held), A, B,
 * MENU or POWER. One at a time, in that order of strength. */
typedef enum {
	CQK_NONE, CQK_LEFT, CQK_RIGHT, CQK_UP, CQK_DOWN, CQK_A, CQK_B, CQK_MENU, CQK_POWER
} cq_key;

typedef struct {
	int sel;        /* the answer under the cursor: 0 left, 1 right */
	bool side;      /* side by side (Left and Right move) or stacked (Up and Down) */
} cq_state;

typedef struct {
	int sel;        /* where the cursor is after */
	bool moved;     /* it moved: a step sound */
	bool edge;      /* a press that goes nowhere: the edge sound */
	int answer;     /* CQ_NONE while it stays; else the answer, and the panel goes */
	int press;      /* the answer that presses before it goes, -1 for none */
	bool done;      /* the panel goes (an answer, or left with nothing) */
} cq_step;

/* The cursor starts on the left answer, the safe one; on the right one
 * where the question says so (CQ_START_RIGHT) */
cq_state cq_start(const cq_def *d, bool side);
/* The heading as the panel writes it: its words, with the second slot's name
 * `name` in them (CQ_HEAD_SLOT2), or `name` alone (CQ_HEAD_NAME) */
const char *cq_heading(cq_id q, const char *name, char *out, size_t n);
/* One key. `fresh`: pressed this pass, not a held repeat. A press on the
 * last answer goes round to the first; a held one stops at the end (the
 * caller's step sound plays edge once for it, step_sound). B gives the left
 * answer, pressed, unless CQ_B_NONE; MENU and POWER leave at once. */
cq_step cq_press(const cq_def *d, cq_state s, cq_key k, bool fresh);

#endif
