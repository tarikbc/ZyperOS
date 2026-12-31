/* The two menus behind the MENU button, as rows rather than as pixels.
 *
 * MENU has two menus behind it, chosen by where it was pressed. From the
 * systems row it is about the firmware. From inside a system it is about THAT
 * system, because a menu that repeated the firmware's settings while a shelf
 * of NES games sat behind it would be answering a question nobody asked.
 *
 * Split out of main.c so that what these menus CONTAIN can be checked on a
 * build machine. Nothing here may include SDL: tools/menu-check.c links this
 * file without it, and that is the whole point.
 *
 * The caller reads the device and fills a sys_ui; this file turns that into
 * rows. Wi-Fi state in particular is asked for by the caller because asking
 * costs a fork - see menu_wifi in main.c - and this file must not care. */
#ifndef SYS_MENU_H
#define SYS_MENU_H

#include <stdbool.h>
#include <stddef.h>

#include "menu.h"
#include "collect.h"   /* COLL_MAX */
#include "config.h"
#include "wifi.h"
#include "audioout.h"
#include "sidelights.h"
#include "i18n.h"

/* The ZyperOS menu, in the order it is read.
 *
 * Play Time leads because it is the only row here anyone opens twice. Wi-Fi,
 * Bluetooth and Audio Output are setup: you use them when something is wrong
 * or new, and then never again. A menu ordered by what a device needs on its
 * first day puts the thing you actually come back to five rows down. */
/* Random Game under Play Time: the other row about playing rather than about
 * the device - one game from every system, picked for you (src/randgame.h). */
/* Help is the last tab: what you come to when you need help or something is
 * wrong (Controls, Show Tutorial, Report a Bug, Suggest an Idea). About
 * ZyperOS and Developer Tools are about the handheld, so they close System
 * (2026-12-22). */
/* Date & Time is setup too, so it ends that group: on the Pixel 2, which has
 * no network to take the time from, it is the first thing to set. */
/* Search Games above them all: a game from any system by a few letters of its
 * name, on the keyboard (src/search.h) - the way to a game that is not on the
 * shelf in front of you, and a row reached for as often as Play Time. */
/* Audio Channels directly under Audio Output: the two together are how the
 * sound reaches you, where it goes and which ears hear what. */
/* PM_HOURS is the Clock row, 12-hour or 24-hour, directly under Date & Time:
 * how the time is written, for the shelf's corner and Date & Time's own row.
 * My note in the status lab, 2026-11-04. */
/* UI Sounds under them: the launcher's own sounds, which voice or none, are
 * the third thing about what you hear. my place for it, 2026-11-04, in
 * the sound lab, over beside Appearance with the look. */
/* Menu Music directly under UI Sounds: the other sound the launcher makes on
 * its own, from the card's Menu Music folder and ZyperOS's tracks
 * (src/bgm.h). */
/* System Update, over Update Channel (the update lab, 2026-11-05): its value is
 * the installed version, or the news when there is some. Only on a device
 * whose card has the update program (docs/updates.md). */
/* PM_CHANNEL is Update Channel, under System Update and only with it:
 * Stable, as it ships, or Test, release candidates too (docs/updates.md,
 * "Channels"). Left, right and A turn it over; Test asks first
 * (CQ_UPDATE_TEST). My call, 2026-11-30, from the Discord. */
/* PM_CHARGE is Charge Limit, directly under Auto Off: where charging stops,
 * Off, 80%, 85% or 90%, stepped round (DESIGN.md 11.26; my picks in
 * the charge limit lab, 2026-11-06). Only where the charger can stop short
 * (no_charge_limit). */
/* PM_SAVER is Screensaver, on Display after Battery Icon (1.0.5's tabs): the
 * video snaps of random games over the whole screen
 * after this long with nothing pressed on the shelf (src/saver.h, DESIGN.md
 * 11.37). Its value is the delay, in Auto Off's words, or off; A opens the
 * page it shares with Auto Off (src/putdown_page.h). On every device. */
/* PM_THROTTLE is Slow Down At, under LED Lights and over Storage, the last of
 * the rows about the handheld's own hardware: the temperature at which the
 * kernel starts to slow the chip down to cool it, the device tree's (85 C)
 * as it ships, or 5 or 10 C over it, stepped round as Charge Limit is, A
 * opening the three with a note under them (src/throttle.h, DESIGN.md
 * 11.23). Only where the profile has such a trip (no_throttle): the RK3326
 * handhelds. */
/* PM_LIGHTS is Side Lights, under Auto Off and Charge Limit: what the battery
 * lights show (src/sidelights.h), the other row about the battery, a page of
 * switches since the side lights lab (2026-11-06). Only where the device has
 * such lights (no_lights: plat_side_light_parts is none). */
/* Show Tutorial under Controls: the same buttons, taught a step at a time
 * rather than listed (DESIGN.md 11.10). */
/* PM_SCRAPER is Downloads (src/dl_screen.h): every download of game data -
 * covers, videos, names, achievements - in one row and its page, in place of
 * the Scraper and Achievements rows (my pick in the downloads lab, 2026-11-19:
 * one door). Before it, Scraper, where Box Art was: the run that fetches
 * missing box art, Video Snaps, and the three sources it asks - ScreenScraper,
 * libretro and SteamGridDB - each linked on a page of its own. One row in
 * place of Box Art, ScreenScraper and SteamGridDB (My picks in the Scraper lab,
 * 2026-11-06; DESIGN.md 11.19). On every device: with no network it cannot
 * fetch, but Video Snaps still play and a key pasted over the USB cable
 * still wants a place to be seen. */
/* PM_STORAGE is Storage, just above System Update, as a phone keeps its
 * storage beside its software update: how the card is used, part by part
 * (src/storage.h, DESIGN.md 11.32). Its value is the room left. My pick in
 * the Storage lab, 2026-11-07. */
/* PM_DEVELOPER is Developer Mode, under About ZyperOS. On a release image it is
 * there once unlocked and opens its page; on a development image it is a
 * switch: the USB link and its SSH always on with the cable in, rather than the question a computer
 * gets (src/usblink.h). My pick in the USB lab, 2026-11-05. */
/* PM_DEVTOOLS is Developer Tools, System's last row, under Developer Mode:
 * the pages for debugging ZyperOS on the handheld (src/devtools.h, DESIGN.md
 * 11.80), there only while Developer Mode is on (`no_devtools`), so a player
 * who never unlocks it sees no new row. Beside the handheld's facts
 * (2026-12-11, on System since 2026-12-22); its name in the language on
 * (sysmenu.devtools), its pages in English. */
/* PM_LANGUAGE is Language, under Date & Time and Clock: the regional
 * settings together, as a phone keeps Language and Region (My pick in
 * the languages lab, 2026-11-07; DESIGN.md 11.30). Its value is the
 * language's own name; A opens the five. */
/* PM_RUMBLE is Rumble, the Sound tab's last row, under Menu Music: how hard
 * the motor runs in every game, Off, Low, Medium or Full (src/rumble.h),
 * Full on a new card; each step buzzes once. Only where the handheld has a
 * motor ZyperOS runs (no_rumble). My picks in the Sound lab, 2026-11-19. */
/* PM_EQ is Equalizer, under Audio Channels: the third thing about how the
 * sound reaches you, its shape. Its value is the preset of the output in use
 * (the speaker's or the headphones'), Off on a new card; A opens its page
 * (src/eq.h, DESIGN.md 11.60). My picks in the Sound lab, 2026-11-19. */
/* PM_SPEAKER is Improved Speaker, under Equalizer: On or Off, Off for a new
 * card. The handheld's speaker tuned by a profile made for it
 * (src/spktune.h, docs/speaker-tuning.md), after the Equalizer and for the
 * speaker only; where no profile was made for the handheld
 * (no_speaker_tune), no row. */
/* PM_STICKS is Sticks, under Hotkeys and Rewind and Speed: Calibrated or Default, A opens
 * Calibrate Sticks (src/stickcal_screen.h, DESIGN.md 11.74), the same as a
 * game's Controls tab's row; only where the sticks can be calibrated
 * (no_sticks). My picks in the stick calibration lab, 2026-12-01. */
/* PM_SYNC is Sync, under Wi-Fi File Transfer: both move the card's files
 * to other devices (DESIGN.md 11.83; my pick, 2026-12-12).
 * Its value is the state, never "On"; A opens its page. Only where the
 * image has Syncthing (no_sync); with no radio and no other network it stays
 * and says Needs Wi-Fi, and A says what it needs. */
/* PM_IMMICH is the player's own photo server, under Sync (DESIGN.md 11.68;
 * my pick in the Album lab, 2026-12-22). Its value is the state: Off, On,
 * Backup off, Sign in again; with no radio and no other network it stays
 * and says Needs Wi-Fi, as Sync's does. */
/* PM_MESH is Private Network, under Immich: the network of the player's own
 * devices, reached from any Wi-Fi (DESIGN.md 11.98). Its value is the state;
 * A opens its page, which says what it needs. Only where the image has the
 * program of a service (no_mesh). */
/* PM_SHARE is Share Games, under Private Network: games copied to another ZyperOS
 * handheld (src/share_screen.h; my picks in the Share Games lab,
 * 2026-12-16). No value while nothing moves, then Sending 41%, Receiving
 * 41% or Waiting; A opens its page, or the page of the games moving. On
 * every handheld; with no radio it stays and says Needs Wi-Fi, and A says
 * what it needs. */
/* PM_SCREENSHARE is Share Screen, under Share Games: what the handheld shows and plays,
 * live, in a browser on the same network (src/screenshare.h). Its value is the
 * state: Off, On, or how many watch; A starts a share if none runs and
 * opens its screen, where the code is. Only where the image has its
 * sender (no_screenshare); on no network it stays and says Needs Wi-Fi, and A
 * says what it needs. My picks in the Share Screen lab, 2026-12-23. */
/* PM_FNSWITCH is FN Switch, under Sticks and over Power Button, with the
 * rows about the handheld's own controls: what the switch does while it is
 * on (src/fnswitch.h, DESIGN.md 11.82), Mute, Fast Forward, Night Mode,
 * Lights Off, Wi-Fi Off or Nothing, the ones the handheld can do. Its value
 * is the job; A opens the list, a note under each. Only where the handheld
 * has the switch (no_fnswitch). 2026-12-12, asked for on the Discord. */
/* MENU IS IN TABS (DESIGN.md 11.3, my picks 2026-11-12): Games, Display,
 * Sound, Connections, System and Help, L1 and R1 going round them. The rows
 * are in the enum by tab, and in a tab in the enum's order; which tab a row
 * is in is sys_menu_tab_of's to say. A row added to MENU goes into this enum
 * where its tab's rows are, and into sys_menu_tab_of's switch, which the
 * compiler checks has every row (-Wswitch), and tools/menu-check.c that each
 * row is in a tab. */
/* PM_POWER is Power Button, over Auto Off: A opens its page, Turn On (how
 * long POWER is held to start the handheld, where its power chip has a time
 * to set: src/pwron.h) and Turn Off (Press, POWER pressed turns it off, as
 * it always has, or Hold, POWER held for one second: src/powerhold.h, 1.0.6,
 * asked for on the Discord). The row says no value: the page has two
 * (1.1.3; until then the row was Turn Off's own, turned over in place). */
/* PM_HOMESYS is Home Systems, under System Order: which shelves the home
 * shows, each system with games, Favorites, Recents and Collections (src/homesys.h). Its
 * value "All", or how many of them are on; A opens the page of switches
 * (sys_menu_homesys_rows). 1.0.6, asked for on the Discord. */
/* PM_NAMES is Game Names, under Home Systems: how every shelf names its
 * games, Short as it ships (a downloaded title, or the file's name less its
 * brackets) or File Name (the file's whole name, every bracket in it), with
 * a note under each in its list (src/library.h, lib_names_set; DESIGN.md
 * 11.71). 2026-11-23, asked for on the Discord. */
/* PM_THEME is Theme, under Appearance: the accent, a background tone for
 * each theme, the corners and Zyper (src/look.h, DESIGN.md 3.5). My picks
 * 2026-11-12. Appearance is Light, Dark or Auto (1.0.6: Auto went, its
 * hours became Night Hours; 1.1.0: Auto back, on those Night Hours). */
/* PM_SCREEN is Screen Colors, Display's last row: Temperature, Tint,
 * Contrast, Saturation, Gamma and the looks for the whole screen, in the
 * display's own table
 * (src/panelgamma.h); only where the device has one (no_screen_colors).
 * 1.0.6, asked for on the Discord; the page approved 2026-11-16. */
/* PM_NIGHT is Night Mode, under Screen Colors: warmer colors for the night,
 * its value Off, On or By Hours; A opens its page, as Screen Colors' does:
 * Night Mode, Night Warmth (1 to 10, 8 as it ships), Night From and Until
 * by the half hour (21:00 and 7:00 as it ships; 1.0.5's Auto Hours), which
 * Appearance's Auto turns the theme by too. Only
 * where the display has a table (no_night, plat_night_here). My move,
 * approved on the sheet 2026-11-16; one row and its page, mine for 1.0.6
 * rc.2 (DESIGN.md 11.42). */
typedef enum {
	/* Games */
	PM_SEARCH, PM_STATS, PM_RANDOM, PM_SCRAPER,
	/* Display */
	PM_APPEARANCE, PM_THEME, PM_HOME, PM_ORDER, PM_HOMESYS, PM_NAMES, PM_BATTERY, PM_SAVER,
	PM_SHADER,
	PM_STRENGTH,
	PM_SCREEN,
	PM_NIGHT,
	/* Sound */
	PM_AUDIO, PM_CHANNELS, PM_EQ, PM_SPEAKER, PM_SOUNDS, PM_MUSIC, PM_RUMBLE,
	/* Connections: USB Device first, while a plug waits for its answer */
	PM_USB_WAIT, PM_WIFI, PM_BT, PM_XFER, PM_SYNC, PM_IMMICH, PM_MESH, PM_SHARE, PM_SCREENSHARE, PM_USB, PM_SS, PM_RA,
	/* System */
	PM_CLOCK, PM_HOURS, PM_LANGUAGE, PM_HOTKEYS, PM_SPEED, PM_STICKS, PM_FNSWITCH, PM_POWER, PM_SLEEP, PM_CHARGE,
	PM_LIGHTS, PM_THROTTLE,
	PM_STORAGE, PM_UPDATE, PM_CHANNEL, PM_ABOUT,
	/* and the developer's two, last: Developer Mode (in System, with no value
	 * on a release image, where it only opens its page) and its tools */
	PM_DEVELOPER, PM_DEVTOOLS,
	/* Help */
	PM_TEST, PM_CONTROLS, PM_TOUR, PM_NEWS, PM_REPORT, PM_IDEA, PM_BOARDTEST,
	PM_ROWS
} pm_row;

/* MENU's tabs, in the order L1 and R1 go round them. MENU opens on Games
 * after a start, and on the tab and row it was closed on after that, until
 * the handheld powers off; on Connections' USB Device while a plug waits. */
typedef enum { PT_GAMES, PT_DISPLAY, PT_SOUND, PT_CONNECTIONS, PT_SYSTEM,
               PT_HELP, PT_TABS } pm_tab;


/* Random Game is under Games: one of the games that row counts, picked and
 * started (src/randgame.h). */
/* The system menu. Games and Core carry real values rather than invented ones,
 * because a placeholder that lies about the machine it is describing is worse
 * than no row. The rest name capabilities that already exist on the emulator
 * side - Diatom has per-system display modes and core-supplied button labels -
 * so these are hooks waiting to be wired, not wishes. */
/* View, under Sort By (1.0.5, DESIGN.md 11.39): the shelf's covers in a
 * row, or its games as a list, this shelf's own choice as Sort By is. */
/* Favorites First, between them (DESIGN.md 11.70): Off, as it ships, or On,
 * the shelf's favorites ahead of its other games in its Sort By; a console's
 * shelf only, so none of the shelves below with rows of their own has it. */
/* The width an option list's note wraps to under the list, in pixels of
 * the menu's font (menu_pick_note) */
#define SM_NOTE_W 760

typedef enum {
	SM_GAMES, SM_RANDOM, SM_CORE, SM_DSLANG, SM_SGB, SM_PACE, SM_COREOPTS_RESET, SM_SORT, SM_FAVFIRST, SM_VIEW,
	SM_DISPLAY, SM_BORDER, SM_BORDER_COLOR, SM_SHADER, SM_STRENGTH, /* SM_BUTTONS, */ SM_BOXART,
	SM_RESCAN, SM_ROWS
} sm_row;

/* What the Favorites shelf's menu is, which is two of those rows.
 *
 * Favorites is not a system: build_favorites_shelf memsets one and fills in a
 * name, a tag, a card and an accent, leaving no core, no folder and no
 * extensions. Four of the six rows have nothing to work with - Core is blank,
 * Box Art and Rescan have no folder to scrape or sweep, and Display Mode is
 * worse than blank, because launch() resolves a game's CORE through its owner
 * and its display mode through the shelf it was started from. Setting one here
 * would give a game a different aspect depending on which shelf launched it.
 *
 * Games and Sort By are both true of a shelf of favorites, so those are what
 * it gets. Eric's call, 2026-09-17. */
/* Random Game joined them 2026-11-05: a favorite picked for you is the shelf's
 * own question, and it is between the two as it is on a console's menu. View
 * (1.0.5) is the shelf's, under Sort By as on a console's. */
#define SM_FAV_ROWS 4
/* Recents' has a fifth, Card Picture (DESIGN.md 11.48): each card its cover,
 * as it ships, or the screen the game was left on */
#define SM_RECENTS_ROWS (SM_FAV_ROWS + 1)

/* All Games' menu (DESIGN.md 11.88): Favorites' rows, Search Games under
 * Games (MENU's own, its results landing the cursor on the game here), and
 * Favorites First, as a console's shelf has it: Games, Search Games, Random
 * Game, Sort By, Favorites First, View */
typedef enum { SMA_GAMES, SMA_SEARCH, SMA_RANDOM, SMA_SORT, SMA_FAVFIRST, SMA_VIEW } sm_all_row;
#define SM_ALL_ROWS 6

/* What the Collections shelf's menu is (src/collect.h, DESIGN.md 11.56),
 * headed by the collection's name: on its top, the collection under the
 * cursor's Rename and Delete Collection, the shelf's Sort By (its own four,
 * Added first) and View between them; in one, that collection's count and
 * Random Game first, and Remove from Collection, the game under the cursor
 * out of it, before Delete Collection, which asks first. After View, on both:
 * Filter, the words that put games in it by their names, and Show on
 * Home, which takes it out of the Collections shelf to a place of its own;
 * there its menu is the one in a collection. */
typedef enum { SMC_GAMES, SMC_RANDOM, SMC_SORT, SMC_VIEW, SMC_FILTER, SMC_HOME, SMC_RENAME, SMC_REMOVE,
               SMC_DELETE } sm_coll_row;
#define SM_COLL_ROWS 9
/* Which rows, top (`inside` false) or in a collection, in order, into out;
 * how many */
int sys_menu_coll_rows(bool inside, sm_coll_row *out);

/* MP4's menu, MENU on every MP4 screen: one order everywhere, and only the
 * rows that mean something where it opens (my picks in the MP4 Menu lab,
 * 2026-12-23; until then it was the album shelf's menu on every page, with a
 * count, Show and Shuffle All that the Library took over). Four groups, a
 * rule between them:
 *
 * Sort By and View, on a shelf of covers alone: its order - by artist or by
 * album, by author or title for books, Folder and Title for videos - and its
 * Covers, Grid or List, START's turn of it there (DESIGN.md 11.67).
 *
 * Player Look and Tape Style, wherever songs are: how Now Playing draws a
 * song (src/mp4look.h, DESIGN.md 11.64), each a list showing the choice
 * under the cursor, playing. Tape Style is live only while the look is
 * Cassette. Over a song's Now Playing the two say their keys after their
 * values, START and L2 R2, which turn them there.
 *
 * Sleep Timer (songs: Off, 15, 30 or 60 minutes or End of Song, its value
 * the minutes it has left, DESIGN.md 11.92), Repeat (videos' own play mode:
 * Off, One or All, on the Videos shelf and over a video), Equalizer (MENU's
 * row and page) and Lock Screen (the pocket lock: live while something
 * plays, and saying so when nothing does).
 *
 * Album Art and Get Lyrics, wherever songs are and gone with no Wi-Fi at
 * all, and Rescan Folder for what was copied onto the card while the
 * handheld was on.
 *
 * Quit, the last row, leaves MP4 for the screen it was opened from, as the
 * in-game menu's Quit leaves a game, and X does it from any row (its glyph
 * at the row's right, MENU_KEY_X). What plays keeps playing. */
typedef enum { SMM_RULE, SMM_SORT, SMM_VIEW, SMM_LOOK, SMM_TAPE, SMM_SLEEP, SMM_REPEAT, SMM_EQ,
               SMM_LOCK, SMM_ART, SMM_LYRICS, SMM_RESCAN, SMM_QUIT } sm_mp4_row;
#define SM_MP4_ROWS 16

/* Where MP4's menu opens: over a shelf of covers (Albums, Audiobooks,
 * Videos), over a page of the Library, over one of its Videos pages, or
 * over Now Playing */
typedef enum { SMP_SHELF, SMP_PAGE, SMP_VIDEOS, SMP_NOW } sm_mp4_place;

/* MP4's rows in order, a rule (SMM_RULE) between the groups. `music`: the
 * songs' rows belong here - the Albums shelf, a page of a card with songs,
 * a song's Now Playing; `videos`: Repeat does - the Videos shelf and
 * pages, a video playing. no_wifi: no radio and no other way out (a phone's tethering), so
 * no Album Art and no Get Lyrics. Returns how many. The build and the key
 * handler both ask this, so the two cannot disagree about what row 2 is. */
int sys_menu_mp4_rows(sm_mp4_place place, bool music, bool videos, bool no_wifi, sm_mp4_row *out);

/* 40: the ZyperOS menu reached 24 with Developer Mode, Random Game made 25,
 * and the two USB rows (USB Device, USB Accessories) 29 in all; 1.0.5's
 * Auto Hours, Theme, Screensaver and Shader made 34, every tab's rows
 * together (a tab shows its own, but the build for every tab, PT_TABS, holds
 * them all); room for a few more. Game Names (2026-11-23) made 41, and 44 was
 * room again. The two accounts in Connections made 47, and 48 is room again.
 * Report a Bug (1.1.2) made 49, and 52 is room again; Test This
 * Build and Suggest an Idea (1.1.2) made 51. Slow Down At made 52, and 56 is
 * room again. Improved Speaker made 59 and Rewind and Speed 60, and 62 is
 * room again.
 * The menu runner holds MENU_RUN_ROWS (src/menu_runner.h), which must stay at
 * least this. */
#define MENU_MAX_ROWS 62

/* The array every caller declares must hold every row a build can produce, and
 * on 2026-09-16 it stopped: PM_ROWS went to 13 against a cap of 12 when the
 * ScreenScraper row landed, so sys_menu_build wrote one past the end of the
 * caller's stack array. The launcher aborted on its first frame and
 * tools/menu-check.c passed, because it overflows identically and nothing
 * there was watching that memory.
 *
 * A number that has to be kept in step with an enum, by hand, in another file.
 * Now it is the compiler's job.
 *
 * _Static_assert and not #if: PM_ROWS is an enum constant, and the
 * preprocessor reads an identifier it does not know as 0 - so `#if
 * MENU_MAX_ROWS < PM_ROWS` is `13 < 0`, false forever, a guard that compiles
 * and protects nothing. Written that way first, and only caught by putting the
 * cap back to 12 and watching the build succeed. */
_Static_assert(MENU_MAX_ROWS >= PM_ROWS, "MENU_MAX_ROWS < PM_ROWS");
_Static_assert(MENU_MAX_ROWS >= SM_ROWS, "MENU_MAX_ROWS < SM_ROWS");
_Static_assert(PM_ROWS <= 255, "a pm_row does not fit menu_bufs's id");

/* The file server's two names, one per way the files travel: over the air,
 * Wi-Fi File Transfer; over the USB cable (the GKD Pixel 2), USB File Transfer.
 * Eric's, 2026-10-05. Only what people see takes the cable name; the code
 * and the server stay the hare's, one for both. In the language that is on,
 * so not for a static initializer. */
#define XFER_NAME_WIFI  T(S_SYSMENU_XFER_WIFI)
#define XFER_NAME_CABLE T(S_SYSMENU_XFER_CABLE)

/* A value in **accent-ink** (src/panel.h's VCOL_EARNED, which this file
 * does not see) */
#define SM_VCOL_INK 1u

/* Where the built rows' text lives. A row holds pointers, not copies, so the
 * strings a build formats have to outlive the build; the caller owns this and
 * keeps it alive as long as it keeps the rows. */
/* And each row's sound class (MENU_SND_*, menu.h), set by the build by the
 * row's identity, so the runner can answer a press before the screen's
 * handler. Beside the rows rather than in them: a field on menu_row would
 * have every { label, value, live } initializer warn under -Wextra. */
typedef struct {
	char a[24], b[CFG_STR], c[24], d[40], e[8], ch[40], sv[24], th[8];
	/* the two accounts' values: Linked as and the name */
	char ss[96], ra[96];
	unsigned char sound[MENU_MAX_ROWS];
	/* Which row each is and how many: a pm_row on the ZyperOS menu's tabs,
	 * an sm_mp4_row on MP4's shelf, an sm_row on a system's. What a key acts
	 * on is what was drawn, not the device asked again. A shelf whose rows
	 * never move (Favorites, Recents, Album, Collections) has its
	 * places there, and n_ids 0. */
	unsigned char id[MENU_MAX_ROWS];
	int n_ids;
	/* And each row's value color by place (menu_style's vcolors): SM_VCOL_INK
	 * for Test This Build's name, 0 the rest */
	unsigned vcol[MENU_MAX_ROWS];
	/* And each row's choices by place (menu.h's menu_choice), copied from
	 * the ones the caller gave by row (sys_ui's pm_choice and the rest), so
	 * the runner opens an option row's list on A */
	menu_choice choice[MENU_MAX_ROWS];
} menu_bufs;

/* Everything either menu needs to know about the device, gathered by the
 * caller. A struct rather than a dozen arguments so that adding a fact to a
 * row does not change every call site, and so a check can state a device's
 * whole situation in one initializer. */
typedef struct {
	bool games;              /* the system menu, rather than ZyperOS's own */
	bool fav;                /* and that shelf is Favorites; see SM_FAV_ROWS */
	bool coll;               /* or Collections; see SM_COLL_ROWS */
	bool recents;            /* or Recents, whose fifth row is Card Picture */
	bool all;                /* or All Games; see SM_ALL_ROWS */
	bool recents_screen;     /* and its value Last Screen, not Cover */
	/* Card Picture's two, as a list with a picture (A opens it) */
	const struct menu_choice *pic_choice;
	bool coll_inside;        /* and it shows one collection, coll_name */
	const char *coll_name;   /* the collection under the cursor, or shown */
	const char *coll_filter; /* its filter as written, "" or NULL for none */
	bool coll_home;          /* and it has a place of its own on the home */
	bool mp4;               /* or MP4's; see SM_MP4_ROWS */
	bool mp4_books;         /* and it shows books rather than music */
	bool mp4_videos;        /* or videos */
	bool mp4_all;           /* or every kind, mixed (ML_ALL) */
	int  mp4_place;         /* where the menu opened, an sm_mp4_place */
	bool mp4_music;         /* and the songs' rows belong there */
	bool mp4_vids;          /* and Repeat does */
	bool mp4_playing;       /* and music is playing, so it can lock */
	const char *mp4_look;   /* Player Look's value: the look that is on */
	const char *mp4_tape;   /* Tape Style's value: the style that is on */
	bool mp4_tape_live;     /* and the look is Cassette, so it does something */
	const char *mp4_repeat; /* videos' Repeat, as its row says it */
	const char *mp4_sleep;  /* the Sleep Timer's value: Off, the minutes left, End of Song */

	/* What the device HAS, rather than what state it is in. A radio that is
	 * merely off keeps its rows, saying "needs Wi-Fi", because turning it on
	 * is the fix; a device with no radio at all loses them, because nothing
	 * is. False means present, so a caller or a check that says nothing about
	 * it gets the Brick. */
	bool        no_wifi;
	/* No radio seen because SSH over USB keeps the port a computer's
	 * (dev_usb_keeps_wifi_off): the Wi-Fi row stays, saying that switch comes
	 * first, and opens its page. Only read with no_wifi. */
	bool        wifi_port_kept;
	bool        no_bt;
	/* Files move over the USB cable rather than Wi-Fi (plat_cable_way), so
	 * the transfer row stays without a radio, under its cable name. */
	bool        cable_xfer;
	/* A way out to the internet (Wi-Fi, or a phone's USB tethering: the
	 * launcher's net_internet), so what fetches from it stays without a
	 * radio: Achievements, Box Art, Album Art, the two accounts. The Wi-Fi
	 * rows do not. */
	bool        online;
	/* A release image, which has no Developer Mode (src/usblink.h); false,
	 * as for the radios, is the row present: a development image. And
	 * whether Developer Mode is on there. */
	bool        no_developer;
	bool        developer;
	bool        dev_switch;   /* the row a switch (a development image's), else a page with no value */
	/* Developer Mode off, as the Developer Mode row says it: no Developer
	 * Tools row (PM_DEVTOOLS). False means present, as for the radios, so
	 * a check that says nothing gets every row: a handheld with Developer
	 * Mode on. */
	bool        no_devtools;
	/* Not a test build (src/testbuild_screen.h): no Test This Build row
	 * (PM_TEST), Help's first on one, its value the build's name
	 * (`test_build`, "rc.3") in **accent-ink**. False means present, as
	 * for the radios. */
	bool        no_test_build;
	/* Nothing for What's New to show here (src/whatsnew.h): no row */
	bool        no_news;
	/* No signed test on the card, or an image that can check none: no Tests
	 * and Fixes, Help's last row (boardtest_here, src/boardtest_screen.h).
	 * False means present, as for the radios. */
	bool        no_board_tests;
	const char *test_build;
	/* On no network, the adapter can make one of its own for the transfer
	 * (hotspot_available): the Wi-Fi row stays live, saying so. */
	bool        hotspot;
	/* File Transfer on, behind the shelf (main.c, xs_*): what it is doing,
	 * "on", "receiving", "closing", which the row says under the name of the
	 * way it runs, `xfer_cable` saying which; NULL when it is off */
	const char *xfer;
	bool        xfer_cable;
	/* The internet comes through a phone on the USB cable (net_via_phone):
	 * USB File Transfer's row, which is that phone's, says so. The Wi-Fi
	 * page has the room to say it whole */
	bool        via_phone;
	/* No lights of its own that Side Lights sets (plat_side_light_parts),
	 * so no Side Lights row. False means present like the two above, so a check that
	 * says nothing gets every row in the enum's order - on a Brick the
	 * launcher sets it. */
	bool        no_lights;
	/* No charge limit on this device's charger (plat_charge_limit_supported),
	 * so no Charge Limit row, as no_lights is for Side Lights */
	bool        no_charge_limit;
	/* No slow-down trip a row can move (the profile's throttle), so no Slow
	 * Down At row, as no_lights is for Side Lights */
	bool        no_throttle;
	/* The Pixel 2's USB port powers an accessory only when told (plastron's
	 * usbrole, src/usbpower.h): USB Accessories, Ask or Automatic, under
	 * File Transfer; no row where nothing decides that (the Brick). And
	 * USB Device at the top while a plug waits for an answer, opening the
	 * question again for it (What did you plug in?, DESIGN.md 11.36). */
	bool        no_usb_power;
	bool        usb_auto;
	bool        usb_demand;    /* host_demand port: MENU > USB Accessories toggles Off/On */
	bool        usb_host;
	bool        no_usb_wait;   /* no plug waits: no USB Device row (every
	                            * row shows with the struct zeroed, as the
	                            * checks build it) */

	wifi_state  wifi;        /* already cached by the caller; see menu_wifi */
	const char *ssid;        /* the network's name when connected, else NULL */

	/* The ZyperOS menu: the tab it shows (pm_tab), or PT_TABS for every row
	 * in the enum's order (a measure, a check) */
	int         tab;
	/* Night Mode's value, the mode's word (NULL reads Off) */
	const char *night;
	/* No table for Night Mode here (plat_night_here): no row */
	bool        no_night;
	/* Theme's value: the accent's name (src/look.h); NULL reads Lime */
	const char *theme;
	/* No gamma table for Screen Colors here (plat_screen_colors_here): no
	 * row. Its value otherwise, the look's name; NULL reads Standard. */
	bool        no_screen_colors;
	const char *screen_colors;
	/* Connections' two accounts (DESIGN.md 11.53): linked, and as whom; a
	 * build made with no ScreenScraper key (its row says so; false, as for
	 * the radios, is the key present); and the row's Sign in again: the
	 * last sign-in from it failed, or RetroAchievements refused the account
	 * in a download (src/signin_screen.h) */
	bool        ss_in, ss_no_key, ss_again;
	const char *ss_name;     /* only read when ss_in */
	bool        ra_in, ra_again;
	const char *ra_name;     /* only read when ra_in */
	/* The Scraper row's value: "142 missing", "complete", or NULL until a
	 * count has been taken (art_count_missing, when its screen opens). */
	const char *scraper;
	const char *sys_downloads;  /* a console's Downloads row: its count, or NULL */
	/* System Update (src/sysupdate.h): the row's value, or NULL on a device
	 * or card without the update program, which has no row (nor Update
	 * Channel) */
	const char *update;
	bool update_test;           /* Update Channel is Test */
	/* Storage's value, the room left on the card ("7.4 GB free") */
	const char *storage;
	/* The Appearance setting's name, "Light", "Dark" or "Auto" - what
	 * appearance_name says, and not the theme it comes to now, which for Auto
	 * is the clock's to say. NULL reads Light, the default. A label and not
	 * an enum, as cards and dmode are, so this file need not link theme.c. */
	const char *appearance;
	/* Shader, ZyperOS's own screens' (src/screenfx.h, 1.0.6): Off or an old
	 * screen's name. NULL reads Off. A label, for the reason appearance is
	 * one. Each system's own is in its menu. */
	const char *shader_screens;
	/* Strength, under it (src/strength.h): "50%". NULL reads 100%. */
	const char *strength_screens;
	/* No Strength row, in MENU nor in the system menu: the screens' shader
	 * is not an old screen (MENU), or this system's is not. False means
	 * present, as no_lights does, so a check that says nothing gets every
	 * row. */
	bool        no_strength;
	/* No Shader row in MENU: the device draws no old screen
	 * (plat_gpu_shaders), so the screens' row would have Off alone */
	bool        no_shader;
	const char *home;       /* Spotlight (default) or Gallery */
	/* System Order, under Home Screen: "A to Z" (default, NULL reads it) or
	 * "Release Date", systems.cfg's order (2026-11-06) */
	const char *order;
	/* Home Systems' value: "All", or "12 of 15"; NULL reads All */
	const char *homesys;
	/* Game Names: Short (NULL reads it) or File Name */
	const char *names;
	const char *battery;    /* the corner's battery: Bars (default), Percentage or Time Left */
	int         auto_off;    /* seconds, 0 for off */
	int         saver;       /* the screensaver's delay, seconds, 0 for off */
	int         charge_limit;   /* percent, 0 for Off */
	/* Slow Down At's degrees C (src/throttle.h), its value as "85°C"; 0
	 * for no value, which the launcher never leaves where the row is */
	int         throttle;
	/* Side Lights: side_lights_value's, "All on", "3 on" or "Off". NULL
	 * reads All on, the default. A label, for the reason appearance is one. */
	const char *lights;
	const char *clock;       /* the local date and time, "Oct 3, 6:12 AM" */
	bool        clock_24h;   /* MENU > Clock is 24-hour; false is 12-hour */
	/* Where sound goes: the policy the player set, and where it actually ends
	 * up under that policy. Both, because the row has to name a place - "Auto"
	 * on its own is a rule, not somewhere you can hear. */
	aout_policy audio_policy;
	aout_dest   audio_dest;
	/* Which ears hear what, as chosen. The row names the choice, not what a
	 * speaker makes of it: "mono left" stays mono left with the cable out.
	 * Auto is a rule, as Audio Output's is, so its row names the mix it makes
	 * now, `audio_mix`: "auto (mono)" on the Pixel 2's speaker. */
	aout_channels audio_channels;
	aout_channels audio_mix;
	/* UI Sounds: the voice's name, "Wood", "Glass" or "Bubble", or "Off" -
	 * uisound_setting_name's. NULL reads the default voice, as Appearance's
	 * NULL reads Light. A label, for the reason appearance is one. */
	const char *ui_sounds;
	/* Menu Music: "On", "Off" or "no tracks" - bgm_menu_value's. NULL reads
	 * "Off". A label, for the reason ui_sounds is one. */
	const char *menu_music;
	/* Rumble: the level's name, rumble_level_name's. NULL reads Full. And
	 * no motor ZyperOS runs here (plat_has_rumble): no row. */
	const char *rumble;
	bool        no_rumble;
	/* Improved Speaker: on or off (spktune_on), and no tuning made for this
	 * handheld's speaker (spktune_here): no row */
	bool        speaker_tune;
	bool        no_speaker_tune;
	/* Sticks: Calibrated or Default (stickcal_row_value), and no sticks the
	 * driver can scale here (plat_stick_tuning_here): no row */
	const char *sticks;
	bool        no_sticks;
	/* Sync (src/sync_screen.h): no row where the image has no Syncthing
	 * (no_sync); its value the state (Off, Synced 2 min ago, Syncing 40%,
	 * Not finished, Needs Wi-Fi), and dead only while it is off with
	 * no radio and no other network (sync_dead) */
	bool        no_sync;
	const char *sync;
	bool        sync_dead;
	/* Immich (src/immich_screen.h): its value, NULL for Off, and dead
	 * only with no account and no way to a network */
	const char *immich;
	bool        immich_dead;
	/* Private Network: whether the image has a service for it, and the state */
	bool        no_mesh;
	const char *mesh;
	/* Share Games (src/share_screen.h): its value while games move
	 * (Sending 41%, Receiving 41%, Waiting), NULL for none; dead, saying
	 * Needs Wi-Fi and why on A, with no radio and no network (share_dead) */
	const char *share;
	bool        share_dead;
	/* Share Screen (src/shareview_screen.h): no row where the image has no
	 * zystream (no_screenshare); its value the state (Off, On, 2 watching, Needs
	 * Wi-Fi), and dead, saying why on A, on no network (screenshare_dead) */
	bool        no_screenshare;
	const char *screenshare;
	bool        screenshare_dead;
	/* FN Switch: the job's name, fns_job_name's; NULL reads Nothing. And
	 * no switch on the handheld (plat_has_fn_switch): no row */
	const char *fnswitch;
	bool        no_fnswitch;
	/* Equalizer, in MENU and MP4's menu: the preset's name for the output
	 * in use, eq_preset_name's. NULL reads Off. */
	const char *eq;

	/* Bluetooth: the name of the connected headset, or NULL. The row used to
	 * read "not yet" and be dead, which was true of the pairing screen and
	 * false of the feature - game audio has gone to a headset since
	 * 2026-09-03. */
	const char *bt_name;

	/* The system menu */
	const char *sys_name;
	const char *sys_core;
	/* The shelf lists more than one core (the Dreamcast: flycast2021 and
	 * the standalone Flycast 2.7), so its Core row is a choice rather than a
	 * fact. */
	bool        core_choice;
	/* Game Language, under Core, on the Nintendo DS shelf (src/dslang.h):
	 * the row's value, "Auto (English)" or a language's name. NULL: the
	 * shelf has no such row, and every other shelf's menu is as it was. */
	const char *dslang;
	/* Super Game Boy, under Core, on the Game Boy and Game Boy Color shelves
	 * on mGBA (src/sgbmode.h): "Off" or "Its Games". NULL: no
	 * such row. */
	const char *sgb;
	/* Timing, under Core (and Game Language), on a shelf whose system has a
	 * pace line in systems.cfg (src/pacing.h): "Smooth" or "Exact". NULL:
	 * no such row. */
	const char *pace;
	/* Reset Core Settings, under them (DESIGN.md 11.65): live while the
	 * core the system's games run on has picks of the player's for it
	 * (coreopts_shelf_picks), quiet and passed by the cursor otherwise */
	bool        coreopts_own;
	int         game_count;
	const char *dmode;
	/* Border's value under Display (src/border.h) while the display mode
	 * leaves room around the system's games; NULL: no such row */
	const char *border;
	/* Handheld Color's value under it (src/border_pic.h); NULL: no row */
	const char *border_color;
	/* This system's shader's label, after Display Mode; NULL reads Off */
	const char *shader;
	/* Its strength, "50%", when it is an old screen (no_strength says
	 * when); NULL reads 100% */
	const char *strength;
	/* The label of the shelf's sort order. A label rather than an index for
	 * the same reason dmode is one: this file must not know the table, or a
	 * check that links it would have to link the table too. */
	const char *sort;
	/* Favorites First, under Sort By on a console's shelf (DESIGN.md
	 * 11.70): its favorites ahead of its other games */
	bool        fav_first;
	/* The shelf shows a list rather than its covers (View, SM_VIEW) */
	bool        listed;
	bool        grid;       /* the shelf is a grid of covers (MENU > View) */
	bool        video;      /* or its video snaps (MENU > View, DESIGN.md 11.57) */
	/* Each option row's choices, by its row (MENU's by pm_row, the system
	 * menu's by sm_row, the MP4 shelf's by sm_mp4_row), which the screen
	 * fills from what it knows and the build copies to its rows' places
	 * (menu_bufs's choice). NULL: none. */
	const menu_choice *pm_choice, *sm_choice, *smm_choice;
} sys_ui;

/* The ZyperOS menu's rows and the system menu's, in order, for what the device
 * has - see no_wifi in sys_ui. Return how many. The build and the key handler
 * both ask, so the two cannot disagree about what row 3 is, the same reason
 * sys_menu_mp4_rows exists. */
int sys_menu_zyperos_rows(const sys_ui *u, pm_row *out);
int sys_menu_system_rows(const sys_ui *u, sm_row *out);

/* The tab `r` is in; PT_TABS for a value that is no row */
pm_tab sys_menu_tab_of(pm_row r);
/* A tab's name, in the language that is on: the tab row's words */
const char *sys_menu_tab_name(pm_tab t);
/* The rows of tab `t` the device has, in order (sys_menu_zyperos_rows,
 * kept to the tab). Returns how many. The build and the key handler both
 * ask, so they cannot disagree about what row 3 of a tab is. */
int sys_menu_tab_rows(const sys_ui *u, pm_tab t, pm_row *out);

/* Seconds to the label a row shows. Pure, and here rather than in main.c so
 * the check can hold it to "never", "30s" and "2m" without a device. */
void sys_menu_auto_off_label(int seconds, char *out, size_t n);
/* The screensaver's delay in the same words: "off" for 0, then "30s", "1m" */
void sys_menu_saver_label(int seconds, char *out, size_t n);
/* Screensaver Shows' note under its list while the clock is under the cursor:
 * what it shows, or, on a handheld whose clock was never set, that the clock
 * is to be set first and where (the row, as MENU names it), written into
 * `out`. The clock is not shown until then (src/saver_screen.c); the choice
 * stays the player's. The tutorial's screensaver step says the same sentence
 * (tour_set_clock_first). */
const char *sys_menu_saver_clock_note(bool clock_set, char *out, size_t n);

/* System Order's value, "A to Z" or "Release Date", and Battery Icon's,
 * "Bars" (0), "Percentage" (1) or "Time Left" (2), in the language that is
 * on: what sys_ui's order and battery take */
const char *sys_menu_order_name(bool release);
const char *sys_menu_battery_name(int mode);

/* ScreenScraper's page: the account, whether it works, Unlink, and what it
 * brings. `user` NULL is not linked; `status` the Status value. */
typedef enum { SSP_NONE, SSP_ACCOUNT, SSP_STATUS, SSP_UNLINK } ssp_row;
#define SSP_ROWS 7
int sys_menu_ss_rows(bool have, const char *user, const char *status,
                     menu_row *out, ssp_row *ids);

/* The RetroAchievements row's value, and its page's Account's: Sign in, Linked
 * as and the name, or Sign in again. `name` NULL is signed out. */
void sys_menu_ra_value(const char *name, bool again, char *out, size_t n);

/* RetroAchievements' page: the account; Progress Pop-ups, whether an
 * achievement's count moving is said over the game (src/cheevos.h); and Show
 * Game on Profile, whether the site is told what is played (src/raplaying.h).
 * `account` is sys_menu_ra_value's. */
typedef enum { RAP_ACCOUNT, RAP_PROGRESS, RAP_PLAYING, RAP_ROWS } rap_row;
int sys_menu_ra_rows(const char *account, bool popups, bool playing,
                     menu_row *out, rap_row *ids);

/* SteamGridDB's page: the key, masked - its last four characters - and what
 * is known about it, Unlink, and where else a key can come from. `masked` is
 * NULL with no key; `state` is the status value ("works", "not checked",
 * "refused"). */
typedef enum { SG_NONE, SG_KEY, SG_STATUS, SG_REMOVE } sg_row;
#define SG_ROWS 7
int sys_menu_sgdb_rows(const char *masked, const char *state, menu_row *out,
                       sg_row *ids);

/* The Video Snaps page: playing them, their sound, then every console with
 * the room its snaps take and whether the shelf plays them, and Delete All.
 * Which systems GET videos is MENU > Scraper's Systems grid (2026-11-13). */
typedef enum { SN_NONE, SN_PLAY, SN_SOUND, SN_CONSOLE, SN_DELETE } sn_row;
enum { SNAP_MUTED, SNAP_QUIET, SNAP_FULL };
/* The words the settings database keeps for them; the row says them in the
 * language that is on */
extern const char *const SNAP_SOUND_NAME[3];
typedef struct { const char *name; bool on; unsigned long long bytes; } snaps_console;
typedef struct {
	bool play, ss_in;
	bool ss_have;                     /* this build has ScreenScraper's key */
	int  sound;                       /* SNAP_MUTED ... */
	const snaps_console *c;
	int  nc;
	unsigned long long total;
} snaps_ui;
#define SN_ROWS (CFG_MAX_SYSTEMS + 7)
typedef struct { char size[CFG_MAX_SYSTEMS][32]; char total[32]; } snaps_bufs;
/* `console` gets, for a SN_CONSOLE row, its index in u->c. */
int sys_menu_snaps_rows(const snaps_ui *u, snaps_bufs *b, menu_row *out,
                        sn_row *ids, int *console);
/* Bytes as the rows write them: "212 MB", "1.4 GB", "3.9 TB". */
void sys_menu_bytes(unsigned long long n, char *out, size_t outn);
/* The size a card is sold as (st_nominal's answer): "128 GB", "1.5 TB", with
 * a tenth only where there is one. */
void sys_menu_card_size(unsigned long long n, char *out, size_t outn);

/* MENU > Side Lights' page (src/sidelights.h): a row for each part the
 * device's lights show (`parts`, plat_side_light_parts), On or Off, stepped
 * by Left, Right or A. `ids` gets each row's part. */
int sys_menu_lights_rows(side_lights on, side_lights parts, menu_row *out, side_light_part *ids);

/* ...and under them, where the lights are RGB (plat_rgb_lights), a rule and
 * the look at rest (src/sidelights.h, side_rest): Color, Effect and
 * Brightness, each its choice's name, A opening its list; then each zone
 * (`zone_names`, `zones` of them, the profile's light_zones), On or Off,
 * stepped by Left, Right or A. `ids` gets each row's LR_* (LR_ZONE + k for
 * zone k), LR_NONE for the rule. Returns how many rows, the rule's too. */
typedef enum { LR_NONE = -1, LR_COLOR, LR_EFFECT, LR_GLOW, LR_ONE, LR_ZONE } lights_rest_row;
#define LIGHTS_REST_ROWS (1 + 3 + SIDE_ZONES_MAX)
int sys_menu_lights_rest_rows(side_lights on, const char *const *zone_names, int zones, menu_row *out, int *ids);

/* ...or, where the lights are one LED whose tree names its colours
 * (src/sidelights.h, side_one_read), a rule and Color (`colors`' low or
 * high one, as the setting has it, side_one_name: "Green or Blue" where
 * the board's low colour is not known; or Off, where the light can go dark),
 * stepped by Left or Right through what the light can show (A turns two
 * over and opens three's list). `ids` gets LR_ONE for Color, LR_NONE for the rule. Returns how
 * many rows, at most LIGHTS_REST_ROWS. */
int sys_menu_lights_one_rows(side_lights on, side_one colors, menu_row *out, int *ids);

/* MENU > Display > Home Systems' page (src/homesys.h): Favorites, Recents, Collections (with one) and Album (with
 * a picture), a rule, then every system the card has games for (`names` and `tags`, `n`
 * of them, in the home's order), each On or Off as homesys_shown says,
 * stepped by Left, Right or A; then the note. While one system alone is on,
 * its row is dead and a second note says why. `ids` gets each row's tag, NULL
 * for a rule or a note. Returns how many rows. */
typedef struct {
	const char *const *names;
	const char *const *tags;
	int n;
	/* The card has a collection (src/collect.h): Collections has its row,
	 * as a system has one only with games */
	bool coll;
	/* The card has a picture (shelf_shots_have): Album has its row */
	bool shots;
	/* The smart collections (one with a filter, or a place of its own on the
	 * home: src/collect.h), in a box of their own before the systems: HS_SMART,
	 * a switch for all of them, On with any on; each by its tag; HS_NEW, which
	 * makes one */
	const char *const *pins, *const *pin_tags;
	const bool *pin_on;
	int n_pins;
} homesys_ui;
#define HS_NEW "+"
#define HS_SMART "+*"
/* The groups' rows first: Favorites, Recents, Collections, Album and
 * All Games (DESIGN.md 11.88), in the home's order. Home Systems' value
 * counts the first four and the systems: All Games is Off as it ships, so a
 * new card's value is All, as before it came (my pick in its lab). */
#define HS_GROUPS 5
#define HS_COUNTED 4
#define HS_ROWS (CFG_MAX_SYSTEMS + HS_GROUPS + COLL_MAX + 9)
int sys_menu_homesys_rows(const homesys_ui *u, menu_row *out, const char **ids);

/* Find a translated label in this build, or -1 when the row is absent.
 * Call before changing language (T strings have stable addresses within it). */
int sys_menu_find(const menu_row *rows, int n, str_id label);

/* Build whichever menu u->games calls for. Returns the row count, so the input
 * loop never needs to know which of the two it is driving. */
int sys_menu_build(const sys_ui *u, menu_row *out, menu_bufs *b,
                   const char **heading);

#endif
