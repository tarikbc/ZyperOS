/* SPDX-License-Identifier: GPL-3.0-only */
/* Every question with two answers, and the keys on its panel (src/confirmq.h) */
#include "confirmq.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define NONE S_COUNT
#define CANCEL S_PANEL_CANCEL
#define DEL S_GAMEMENU_DELETE_YES

static const cq_def CQ[CQ_COUNT] = {
	[CQ_WIFI_FORGET] = { "wifi-forget", S_WIFI_FORGET_HEADING, S_WIFI_FORGET_ASK, NONE,
	                     CANCEL, S_WIFI_FORGET, CQ_LOSES },
	[CQ_WIFI_FORGET_JOINED] = { "wifi-forget-joined", S_WIFI_FORGET_HEADING, S_WIFI_FORGET_JOINED, NONE,
	                            CANCEL, S_WIFI_FORGET, CQ_LOSES },
	[CQ_P8_RESTART_DISPLAY] = { "pico8-restart-display", S_PICO8_RESTART_HEADING, S_PICO8_RESTART_ASK,
	                            S_PICO8_RESTART_DISPLAY, CANCEL, S_PICO8_RESTART_YES, CQ_LOSES },
	[CQ_P8_RESTART_BUTTONS] = { "pico8-restart-buttons", S_PICO8_RESTART_HEADING, S_PICO8_RESTART_ASK,
	                            S_PICO8_RESTART_BUTTONS, S_PICO8_RESTART_LATER, S_PICO8_RESTART_YES,
	                            CQ_LOSES | CQ_B_NONE },
	[CQ_P8_RESET] = { "pico8-reset", S_HOTKEYS_RESET_HEADING, S_HOTKEYS_RESET_ASK, S_HOTKEYS_RESET_LOST,
	                  CANCEL, S_GAMEMENU_RESET, CQ_LOSES },
	[CQ_GAME_RESET] = { "game-reset", S_HOTKEYS_RESET_HEADING, S_HOTKEYS_RESET_ASK, S_HOTKEYS_RESET_LOST,
	                    CANCEL, S_GAMEMENU_RESET, CQ_LOSES },
	[CQ_SPLORE_WIFI] = { "splore-wifi", S_PICO8_WIFI_HEADING, S_PICO8_WIFI_BODY, NONE,
	                     S_PICO8_WIFI_ON, S_PICO8_OFFLINE, CQ_B_NONE },
	[CQ_CHEATS_CRASH] = { "cheats-crash", S_CHEATS_CRASH_HEADING, S_CHEATS_CRASH_TITLE, S_CHEATS_CRASH_BODY,
	                      S_CHEATS_CRASH_WITHOUT, S_CHEATS_CRASH_WITH, CQ_B_NONE },
	[CQ_CHEATS_FIRST] = { "cheats-first", S_CHEATS_ASK_HEADING, S_CHEATS_ASK_TITLE, S_CHEATS_ASK_BODY,
	                      CANCEL, S_CHEATS_ASK_YES, 0 },
	[CQ_HOTKEYS_SWAP] = { "hotkeys-swap", S_HOTKEYS_SWAP_HEADING, S_HOTKEYS_SWAP_Q, NONE,
	                      CANCEL, S_HOTKEYS_SWAP, 0 },
	[CQ_HOTKEYS_RESET_GAME] = { "hotkeys-reset-game", S_HOTKEYS_RESET_ALL, S_HOTKEYS_RESET_GAME, NONE,
	                            CANCEL, S_HOTKEYS_RESET_YES, CQ_LOSES },
	[CQ_HOTKEYS_RESET_SYSTEM] = { "hotkeys-reset-system", S_HOTKEYS_RESET_ALL, S_HOTKEYS_RESET_SYSTEM, NONE,
	                              CANCEL, S_HOTKEYS_RESET_YES, CQ_LOSES },
	[CQ_HOTKEYS_RESET_EVERY] = { "hotkeys-reset-every", S_HOTKEYS_RESET_ALL, S_HOTKEYS_RESET_EVERY, NONE,
	                             CANCEL, S_HOTKEYS_RESET_YES, CQ_LOSES },
	[CQ_STORE_UNUSED_ART] = { "storage-unused-art", S_STORAGE_UNUSED_HEADING, S_STORAGE_UNUSED_ASK, NONE,
	                          CANCEL, DEL, CQ_LOSES },
	[CQ_STORE_OLD_STATES] = { "storage-old-states", S_STORAGE_OLD_HEADING, S_STORAGE_OLD_ASK, NONE,
	                          CANCEL, DEL, CQ_LOSES | CQ_COUNTED },
	[CQ_STORE_DS_COPIES] = { "storage-ds-copies", S_STORAGE_DS_HEADING, S_STORAGE_DS_ASK, NONE,
	                         CANCEL, DEL, CQ_LOSES },
	[CQ_STORE_SYS_SNAPS] = { "storage-system-snaps", S_STORAGE_DELETE_SNAPS, S_DOWNLOADS_DELETE_SYS_VIDEOS_ASK,
	                         S_DOWNLOADS_DELETE_VIDEOS_BODY, CANCEL, DEL, CQ_LOSES },
	[CQ_STORE_MEDIA_FOLDER] = { "storage-media-folder", S_STORAGE_MEDIA_HEADING_FOLDER, S_STORAGE_MEDIA_ASK_FOLDER,
	                            NONE, CANCEL, DEL, CQ_LOSES },
	[CQ_STORE_MEDIA_FILE] = { "storage-media-file", S_STORAGE_MEDIA_HEADING_FILE, S_STORAGE_MEDIA_ASK_FILE, NONE,
	                          CANCEL, DEL, CQ_LOSES },
	[CQ_STORE_ORPHAN_PORT] = { "storage-orphan-port", S_GAMEMENU_DELETE, S_STORAGE_ORPHAN_ASK, NONE,
	                           CANCEL, DEL, CQ_LOSES },
	[CQ_STORE_FREE] = { "storage-free-games", S_STARTER_DELETE_HEADING, S_STARTER_DELETE_ASK, NONE,
	                    CANCEL, DEL, CQ_LOSES | CQ_COUNTED },
	[CQ_STORE_FREE_SYNC] = { "storage-free-games-sync", S_STARTER_DELETE_HEADING, S_STARTER_DELETE_ASK_SYNC, NONE,
	                         CANCEL, DEL, CQ_LOSES | CQ_COUNTED },
	[CQ_GAME_DELETE] = { "game-delete", S_GAMEMENU_DELETE, S_GAMEMENU_DELETE_ASK, NONE, CANCEL, DEL, CQ_LOSES },
	/* Sync on: the game, its cover and its video go; its saves and states
	 * stay, here and on the other devices (DESIGN.md 11.83) */
	[CQ_GAME_DELETE_SYNC] = { "game-delete-sync", S_GAMEMENU_DELETE, S_SYNC_DELETE_ASK, NONE, CANCEL, DEL, CQ_LOSES },
	[CQ_SYNC_STOP] = { "sync-stop", S_SYNC_STOP_HEADING, S_SYNC_STOP_ASK, NONE, CANCEL, S_SYNC_STOP_YES, 0 },
	[CQ_PORT_DELETE] = { "port-delete", S_GAMEMENU_DELETE, S_GAMEMENU_DELETE_ASK_PORT, NONE, CANCEL, DEL, CQ_LOSES },
	[CQ_PORT_DELETE_STATES] = { "port-delete-states", S_GAMEMENU_DELETE, S_GAMEMENU_DELETE_ASK_PORT_STATES, NONE,
	                            CANCEL, DEL, CQ_LOSES },
	[CQ_ROLLBACK] = { "update-rollback", S_UPDATEPAGE_ROLLBACK, S_UPDATEPAGE_ROLLBACK_ASK, NONE,
	                  CANCEL, S_UPDATEPAGE_ROLLBACK, 0 },
	[CQ_COLLECT_DELETE] = { "collection-delete", S_COLLECT_DELETE, S_COLLECT_DELETE_ASK, NONE,
	                        CANCEL, DEL, CQ_LOSES },
	[CQ_PLAYLIST_DELETE] = { "playlist-delete", S_MP4_PL_DELETE, S_MP4_PL_DELETE_ASK, NONE,
	                         CANCEL, DEL, CQ_LOSES },
	[CQ_ALBUM_SWAP] = { "album-swap", S_ALBUM_SWAP_HEADING, S_HOTKEYS_SWAP_Q, NONE, CANCEL, S_HOTKEYS_SWAP, 0 },
	[CQ_ALBUM_FOREVER] = { "album-forever", S_ALBUM_FOREVER, S_ALBUM_FOREVER_ASK, NONE, CANCEL, DEL, CQ_LOSES },
	[CQ_ALBUM_FOREVER_STAYS] = { "album-forever-stays", S_ALBUM_FOREVER, S_ALBUM_FOREVER_ASK, S_IMMICH_STAYS, CANCEL, DEL, CQ_LOSES },
	[CQ_ALBUM_FULL] = { "album-full", S_ALBUM_FOREVER, S_ALBUM_FULL_ASK, NONE, CANCEL, DEL, CQ_LOSES },
	[CQ_ALBUM_FULL_STAYS] = { "album-full-stays", S_ALBUM_FOREVER, S_ALBUM_FULL_ASK, S_IMMICH_STAYS, CANCEL, DEL, CQ_LOSES },
	[CQ_IMMICH_DISCONNECT] = { "immich-disconnect", S_KEYHINT_DISCONNECT, S_IMMICH_DISCONNECT_ASK,
	                           S_IMMICH_DISCONNECT_BODY, CANCEL,
	                           S_KEYHINT_DISCONNECT, CQ_LOSES },
	[CQ_IMMICH_GONE] = { "immich-gone", S_IMMICH_BACK_UP, S_IMMICH_GONE_ASK, NONE, CANCEL, S_IMMICH_GONE_YES, CQ_COUNTED },
	[CQ_IMMICH_CARD] = { "immich-card", S_IMMICH_ST_OTHER, S_IMMICH_CARD_ASK, NONE, CANCEL, S_IMMICH_CARD_YES, 0 },
	[CQ_IMMICH_NEW_CARD] = { "immich-new-card", S_IMMICH_ST_NEW, S_IMMICH_CARD_ASK, NONE, CANCEL, S_IMMICH_CARD_YES, 0 },
	/* Yes sends the key to whatever is at that address, so the cursor starts
	 * on Not Now */
	[CQ_IMMICH_NET] = { "immich-net", S_IMMICH_ST_NET, S_IMMICH_NET_ASK, NONE, S_IMMICH_NOT_NOW, S_IMMICH_NET_YES, 0 },
	[CQ_MEDIA_VIDEO_DELETE] = { "media-video-delete", S_MEDIA_DELETE_HEADING, S_MEDIA_DELETE_ASK, NONE,
	                            CANCEL, DEL, CQ_LOSES },
	[CQ_SGDB_UNLINK] = { "sgdb-unlink", S_SCRAPER_UNLINK_KEY_HEADING, S_SCRAPER_UNLINK_KEY_ASK, NONE,
	                     CANCEL, S_SCRAPER_UNLINK, CQ_LOSES },
	[CQ_SS_UNLINK] = { "ss-unlink", S_SCRAPER_UNLINK_ACCOUNT_HEADING, S_SCRAPER_UNLINK_ACCOUNT_ASK, NONE,
	                   CANCEL, S_SCRAPER_UNLINK, CQ_LOSES },
	[CQ_SNAPS_DELETE_ALL] = { "snaps-delete-all", S_STORAGE_DELETE_SNAPS, S_DOWNLOADS_DELETE_VIDEOS_ASK,
	                          S_DOWNLOADS_DELETE_VIDEOS_BODY, CANCEL, DEL, CQ_LOSES },
	[CQ_BUTTONS_RESET_GAME] = { "reset-buttons-game", S_GAMEMENU_RESET_BUTTONS, S_GAMEMENU_RESET_BUTTONS_GAME,
	                            NONE, CANCEL, S_GAMEMENU_RESET_BUTTONS_YES, CQ_LOSES },
	[CQ_BUTTONS_RESET_ALL] = { "reset-buttons-all", S_GAMEMENU_RESET_BUTTONS, S_GAMEMENU_RESET_BUTTONS_ALL,
	                           NONE, CANCEL, S_GAMEMENU_RESET_BUTTONS_YES, CQ_LOSES },
	[CQ_USB_OFFER] = { "usb-offer", S_XFER_USB_OFFER_HEADING, S_XFER_USB_OFFER, S_XFER_USB_OFFER_SAID,
	                   S_XFER_USB_OFFER_KEEP, S_SYSMENU_USB_AUTO, CQ_B_NONE },
	[CQ_RA_SIGN_OUT] = { "dl-sign-out", S_DOWNLOADS_SIGN_OUT, S_DOWNLOADS_SIGN_OUT_ASK, S_DOWNLOADS_SIGN_OUT_BODY,
	                     CANCEL, S_DOWNLOADS_SIGN_OUT, CQ_LOSES },
	/* Nothing on the card goes, but the handheld leaves the network and a new
	 * token is needed to come back */
	[CQ_MESH_SIGN_OUT] = { "mesh-sign-out", S_DOWNLOADS_SIGN_OUT, S_MESH_SIGN_OUT_ASK, S_MESH_SIGN_OUT_BODY,
	                       CANCEL, S_DOWNLOADS_SIGN_OUT, 0 },
	[CQ_DL_DELETE_VIDEOS] = { "dl-delete-videos", S_STORAGE_DELETE_SNAPS, S_DOWNLOADS_DELETE_VIDEOS_ASK,
	                          S_DOWNLOADS_DELETE_VIDEOS_BODY, CANCEL, DEL, CQ_LOSES },
	[CQ_DL_DELETE_CHEATS] = { "dl-delete-cheats", S_DOWNLOADS_DELETE_CHEATS_HEADING, S_DOWNLOADS_DELETE_CHEATS_ASK,
	                          S_DOWNLOADS_DELETE_CHEATS_BODY, CANCEL, DEL, CQ_LOSES },
	[CQ_DL_DELETE_SETS] = { "dl-delete-sets", S_DOWNLOADS_DELETE_SETS_HEADING, S_DOWNLOADS_DELETE_SETS_ASK,
	                        S_DOWNLOADS_DELETE_SETS_BODY, CANCEL, DEL, CQ_LOSES },
	[CQ_DL_SYS_VIDEOS] = { "dl-sys-videos", S_STORAGE_DELETE_SNAPS, S_DOWNLOADS_DELETE_SYS_VIDEOS_ASK,
	                       S_DOWNLOADS_DELETE_VIDEOS_BODY, CANCEL, DEL, CQ_LOSES },
	[CQ_DL_SYS_SETS] = { "dl-sys-sets", S_DOWNLOADS_DELETE_SETS_HEADING, S_DOWNLOADS_DELETE_SYS_SETS_ASK,
	                     S_DOWNLOADS_DELETE_SETS_BODY, CANCEL, DEL, CQ_LOSES },
	[CQ_DL_SYS_CHEATS] = { "dl-sys-cheats", S_DOWNLOADS_DELETE_CHEATS_HEADING, S_DOWNLOADS_DELETE_SYS_CHEATS_ASK,
	                       S_DOWNLOADS_DELETE_CHEATS_BODY, CANCEL, DEL, CQ_LOSES },
	/* My call after the lab (2026-11-23): Bluetooth's Forget asks, as Wi-Fi's does */
	[CQ_BT_FORGET] = { "bt-forget", S_BT_FORGET_HEADING, S_BT_FORGET_ASK, NONE, CANCEL, S_BT_FORGET, CQ_LOSES },
	/* My decision, 2026-11-27: the link is Gambatte's, so on mGBA the
	 * game starts again on it; play since its last save is lost */
	[CQ_LINK_GAMBATTE] = { "link-gambatte", S_LINK_GAMBATTE_HEADING, S_LINK_GAMBATTE_ASK,
	                       S_LINK_GAMBATTE_LOST, CANCEL, S_LINK_GAMBATTE_YES, CQ_LOSES },
	/* My call, 2026-11-30, from the Discord: the Test channel says what it
	 * means before it is on; Stable comes back with no question, so nothing
	 * is lost */
	[CQ_UPDATE_TEST] = { "update-test", S_UPDATE_TEST_HEADING, S_UPDATE_TEST_ASK, NONE,
	                     CANCEL, S_UPDATE_TEST_HEADING, 0 },
	/* My pick in the stick calibration lab, 2026-12-01: X on the screen,
	 * asked first; a calibration once gone takes a new one */
	[CQ_STICKS_RESET] = { "sticks-reset", S_STICKS_RESET_HEADING, S_STICKS_RESET_ASK, S_STICKS_RESET_LOST,
	                      CANCEL, S_STICKS_RESET, CQ_LOSES },
	/* A port that is a host by default powers a phone with no question, so
	 * its tethering is asked about as it comes (DESIGN.md 11.36): only a yes
	 * gives the handheld a lease and a way out through it; B is Cancel, and
	 * nothing is lost */
	[CQ_PHONE_NET] = { "phone-net", S_XFER_PHONE_NET_HEADING, S_XFER_PHONE_NET_ASK, NONE,
	                   CANCEL, S_XFER_PHONE_NET_YES, 0 },
	/* The same for an iPhone, whose network comes only after it trusts the
	 * handheld: the question says what to do on it (DESIGN.md 11.36) */
	[CQ_IPHONE_NET] = { "iphone-net", S_XFER_PHONE_NET_HEADING, S_XFER_IPHONE_NET_ASK, NONE,
	                    CANCEL, S_XFER_PHONE_NET_YES, 0 },
	/* A second card not seen yet, in its slot (DESIGN.md "A second card",
	 * my pick in the second card lab, 2026-12-10): its size, its format and
	 * its games, and whether they join the shelves. Nothing is lost by
	 * either answer (Storage's Use for Games changes it after), so the
	 * cursor starts on Add Its Games, and B is Not Now */
	[CQ_CARD2_ASK] = { "card2-ask", S_CARD2_ASK_HEADING, S_CARD2_ASK_FACTS, S_CARD2_ASK_ADD,
	                   S_CARD2_NOT_NOW, S_CARD2_ADD, CQ_START_RIGHT | CQ_HEAD_SLOT2 },
	[CQ_STORE_BOTH] = { "storage-both-cards", S_STORAGE_CARD2_BOTH_HEADING, S_STORAGE_CARD2_BOTH_ASK, NONE,
	                    CANCEL, DEL, CQ_LOSES | CQ_COUNTED },
	/* A few damaged files may be cut: it loses what no press brings back */
	[CQ_STORE_REPAIR] = { "storage-repair", S_STORAGE_CARD2_REPAIR_HEADING, S_STORAGE_CARD2_REPAIR_ASK, NONE,
	                      CANCEL, S_STORAGE_CARD2_REPAIR, CQ_LOSES },
	/* Core Settings' last row, as Reset Buttons asks: every game of the
	 * system loses the picks of its own; some options wait for a Reset */
	/* Report a Bug online through a phone's USB tethering, its mobile data
	 * likely (src/report_screen.h): the logs go only on a yes. Nothing is
	 * lost either way (the code opens the form without them), and sending is
	 * what the screen is for, so the cursor starts on Send Logs: A sends, B
	 * is Not Now */
	[CQ_REPORT_METERED] = { "report-metered", S_REPORT_SEND_LOGS, S_REPORT_METERED_ASK, NONE,
	                        S_REPORT_NOT_NOW, S_REPORT_SEND, CQ_START_RIGHT },
	/* The same before a run of MENU > Downloads and a game's Get What's
	 * Missing: once a run, and Not Now leaves the page as it was */
	[CQ_DL_METERED] = { "dl-metered", S_DOWNLOADS_HEADING, S_DOWNLOADS_METERED_ASK, NONE,
	                    S_REPORT_NOT_NOW, S_RADL_KEY_DOWNLOAD, CQ_START_RIGHT },
	/* Report a Bug with Wi-Fi off on a handheld that has it (the Report a
	 * Bug lab's second round, 2026-12-19): turned on, the saved network
	 * joined, the logs go with the report; Not Now saves them on the card.
	 * Nothing is lost either way, and the logs going is what it asks for,
	 * so the cursor starts on Turn On Wi-Fi */
	[CQ_REPORT_WIFI] = { "report-wifi", S_REPORT_ROW, S_REPORT_WIFI_ASK, NONE,
	                     S_REPORT_NOT_NOW, S_REPORT_WIFI_ON, CQ_START_RIGHT },
	/* Test This Build (src/testbuild_screen.h; the Tests and Pack lab,
	 * 2026-12-18): once a version, at its first start, thanks and where
	 * the tests are; then I'm Done, the logs to go, or with no internet the
	 * report without them. Nothing is lost by any answer, and the right one
	 * is what the question is for, so the cursor starts on it: A starts
	 * testing, or sends; B is Later, or Not Yet */
	[CQ_TEST_START] = { "test-start", S_REPORT_TEST_HEADING, S_REPORT_TEST_ASK, NONE,
	                    S_REPORT_TEST_LATER, S_REPORT_TEST_START, CQ_START_RIGHT },
	[CQ_TEST_DONE] = { "test-done", S_REPORT_TEST_DONE_HEADING, S_REPORT_TEST_DONE_ASK, NONE,
	                   S_REPORT_TEST_NOT_YET, S_REPORT_SEND, CQ_START_RIGHT },
	[CQ_TEST_DONE_OFF] = { "test-done-off", S_REPORT_TEST_DONE_HEADING, S_REPORT_TEST_OFFLINE, NONE,
	                       S_REPORT_TEST_NOT_YET, S_REPORT_TEST_SEND_WITHOUT, CQ_START_RIGHT },
	/* A Board Test's (src/boardtest_screen.h; the board tests lab,
	 * 2026-12-22). Stopped, it puts everything back, so nothing is lost;
	 * the cursor starts on Go On, so an A by habit stops nothing. Answers
	 * nobody has decided about are asked about once, in Your Answers' own
	 * words: Don't Keep, which is B's and gives them up, and Keep, what is
	 * wanted, the cursor on it */
	[CQ_BT_STOP] = { "boardtest-stop", S_BOARDTEST_STOP_HEADING, S_BOARDTEST_STOP_ASK, NONE,
	                 S_BOARDTEST_GO_ON, S_KEYHINT_STOP, 0 },
	[CQ_BT_EARLY] = { "boardtest-early", S_BOARDTEST_EARLY_HEADING, S_BOARDTEST_EARLY_ASK, NONE,
	                  S_BOARDTEST_DONT_KEEP, S_BOARDTEST_KEEP, CQ_START_RIGHT },
	[CQ_BT_DONE] = { "boardtest-done", S_BOARDTEST_ANSWERS, S_BOARDTEST_DONE_ASK, NONE,
	                 S_BOARDTEST_DONT_KEEP, S_BOARDTEST_KEEP, CQ_START_RIGHT },
	/* Flash Drive takes the card, and ZyperOS with it, so Developer Mode's
	 * SSH on the cable stops until the computer ejects it (DESIGN.md 11.18;
	 * my pick in the USB SSH lab, 2026-12-19: a question first) */
	/* The question is the reason, port_saves_why's sentence; this one is the
	 * commonest */
	[CQ_PORT_QUIT_UNSAVED] = { "port-quit-unsaved", S_PORTSAVE_QUIT_UNSAVED, S_PORTSAVE_FAILED, NONE,
	                           S_PORTSAVE_KEEP_PLAYING, S_GAMEMENU_QUIT, CQ_LOSES },
	[CQ_PORT_OFF_UNSAVED] = { "port-off-unsaved", S_PORTSAVE_OFF_UNSAVED, S_PORTSAVE_FAILED, NONE,
	                          S_PORTSAVE_KEEP_PLAYING, S_PORTSAVE_TURN_OFF, CQ_LOSES },
	[CQ_DRIVE_SSH] = { "drive-ssh", S_DEVMODE_DRIVE_HEADING, S_DEVMODE_DRIVE_ASK, NONE,
	                   CANCEL, S_XFER_TILE_USB_DRIVE, 0 },
	/* Only the ticks go, every game is still on its shelf: nothing to warn
	 * of, and one sentence whatever was picked */
	[CQ_SHARE_LEAVE] = { "share-leave", S_SHARE_PICK_STOP, S_SHARE_PICK_STOP_ASK, NONE,
	                     S_SHARE_PICK_KEEP, S_SHARE_PICK_LEAVE, 0 },
	/* Remove App (DESIGN.md 11.105), built on Delete Game's: Cancel with the
	 * cursor, Remove in warning. An app's own folder goes, its saves in
	 * it; a card folder it named is the player's and stays, and the
	 * question says so */
	[CQ_APP_REMOVE] = { "app-remove", S_APPS_REMOVE, S_APPS_REMOVE_ASK, NONE, CANCEL, S_APPS_REMOVE_YES,
	                    CQ_LOSES },
	[CQ_APP_REMOVE_FOLDER] = { "app-remove-folder", S_APPS_REMOVE, S_APPS_REMOVE_ASK,
	                           S_APPS_REMOVE_FOLDER_STAYS, CANCEL, S_APPS_REMOVE_YES, CQ_LOSES },
	/* The store's three (DESIGN.md 11.105). Install App and Update App list
	 * what the app asks for in rows under their words (confirm_ask_rows):
	 * the yes is exactly those. Nothing is lost by either: Cancel installs
	 * nothing, Not Now keeps the version on the card. Stopped App is what A
	 * opens on a stopped app: the catalog's own reason is put between its
	 * two sentences by whoever asks (src/store_page.c); Update gets the
	 * safe version, and with none yet the right answer is Remove, which
	 * asks Remove App's own question before anything goes */
	[CQ_APP_INSTALL] = { "app-install", S_STORE_INSTALL_HEADING, S_STORE_INSTALL_ASK, NONE,
	                     CANCEL, S_UPDATE_INSTALL, 0 },
	[CQ_APP_UPDATE] = { "app-update", S_STORE_UPDATE_HEADING, S_STORE_UPDATE_ASK, NONE,
	                    S_KEYHINT_NOT_NOW, S_STORE_UPDATE, 0 },
	[CQ_APP_STOPPED] = { "app-stopped", S_STORE_STOPPED_HEADING, S_STORE_STOPPED_ASK, S_STORE_STOPPED_SAFE,
	                     S_GAMES_BACK, S_STORE_UPDATE, 0 },
	[CQ_APP_STOPPED_NONE] = { "app-stopped-none", S_STORE_STOPPED_HEADING, S_STORE_STOPPED_ASK,
	                          S_STORE_NO_SAFE_VERSION, S_GAMES_BACK, S_APPS_REMOVE_YES, CQ_LOSES },
	[CQ_COREOPTS_RESET] = { "coreopts-reset", S_SYSMENU_CORE_SETTINGS_RESET, S_SYSMENU_CORE_SETTINGS_RESET_Q,
	                        S_SYSMENU_CORE_SETTINGS_RESET_AFTER, CANCEL, S_SYSMENU_CORE_SETTINGS_RESET_YES,
	                        CQ_LOSES },
	/* The same from a system's menu, with no game running: nothing waits
	 * for a Reset, so the question alone (DESIGN.md 11.65) */
	[CQ_COREOPTS_RESET_SHELF] = { "coreopts-reset-shelf", S_SYSMENU_CORE_SETTINGS_RESET,
	                              S_SYSMENU_CORE_SETTINGS_RESET_Q, NONE, CANCEL,
	                              S_SYSMENU_CORE_SETTINGS_RESET_YES, CQ_LOSES },
	/* A start that ended before its first frame with picks of the player's:
	 * what happened, then the same question. It says no cause: a missing
	 * BIOS or a damaged game stops a start early too */
	[CQ_COREOPTS_START] = { "coreopts-start", S_SYSMENU_CORE_SETTINGS_RESET, S_SYSMENU_CORE_SETTINGS_START,
	                        S_SYSMENU_CORE_SETTINGS_RESET_Q, CANCEL, S_SYSMENU_CORE_SETTINGS_RESET_YES,
	                        CQ_LOSES },
	/* Why a port closed as it started (src/portclosed.h), the port's name
	 * the heading: my picks of 2026-12-25. Close alone where no report can
	 * change it; Report a Bug where one can lead to a repair */
	[CQ_WHY_RETROARCH] = { "why-retroarch", NONE, S_LAUNCH_WHY_RETROARCH, NONE, S_KEYHINT_CLOSE, NONE, CQ_HEAD_NAME | CQ_ONE },
	[CQ_WHY_MEMORY] = { "why-memory", NONE, S_LAUNCH_WHY_MEMORY, NONE, S_KEYHINT_CLOSE, NONE, CQ_HEAD_NAME | CQ_ONE },
	[CQ_WHY_PORTMASTER] = { "why-portmaster", NONE, S_LAUNCH_WHY_PORTMASTER, NONE, S_KEYHINT_CLOSE, NONE, CQ_HEAD_NAME | CQ_ONE },
	[CQ_WHY_FILES] = { "why-files", NONE, S_LAUNCH_WHY_FILES, NONE, S_KEYHINT_CLOSE, NONE, CQ_HEAD_NAME | CQ_ONE },
	[CQ_WHY_ROOM] = { "why-room", NONE, S_PORTSAVE_FULL, NONE, S_KEYHINT_CLOSE, NONE, CQ_HEAD_NAME | CQ_ONE },
	[CQ_WHY_LIBRARY] = { "why-library", NONE, S_LAUNCH_WHY_LIBRARY, NONE, S_KEYHINT_CLOSE, S_REPORT_WHY_ROW, CQ_HEAD_NAME },
	[CQ_WHY_OLD_SYSTEM] = { "why-old-system", NONE, S_LAUNCH_WHY_OLD_SYSTEM, NONE, S_KEYHINT_CLOSE, S_REPORT_WHY_ROW, CQ_HEAD_NAME },
	[CQ_WHY_OLD_PORT] = { "why-old-port", NONE, S_LAUNCH_WHY_OLD_PORT, NONE, S_KEYHINT_CLOSE, S_REPORT_WHY_ROW, CQ_HEAD_NAME },
	[CQ_WHY_BAD_LIBRARY] = { "why-bad-library", NONE, S_LAUNCH_WHY_BAD_LIBRARY, NONE, S_KEYHINT_CLOSE, S_REPORT_WHY_ROW, CQ_HEAD_NAME },
	[CQ_WHY_BAD_RUNTIME] = { "why-bad-runtime", NONE, S_LAUNCH_WHY_BAD_RUNTIME, NONE, S_KEYHINT_CLOSE, S_REPORT_WHY_ROW, CQ_HEAD_NAME },
	[CQ_WHY_PROGRAM] = { "why-program", NONE, S_LAUNCH_WHY_PROGRAM, NONE, S_KEYHINT_CLOSE, S_REPORT_WHY_ROW, CQ_HEAD_NAME },
	[CQ_WHY_CRASH] = { "why-crash", NONE, S_LAUNCH_WHY_CRASH, NONE, S_KEYHINT_CLOSE, S_REPORT_WHY_ROW, CQ_HEAD_NAME },
	[CQ_WHY_ERROR] = { "why-error", NONE, S_LAUNCH_WHY_ERROR, NONE, S_KEYHINT_CLOSE, S_REPORT_WHY_ROW, CQ_HEAD_NAME },
	/* POWER's own way off, which saves a game that runs: nothing is lost. A
	 * program of its own (a port) ends as POWER ends it, with no question. */
	[CQ_POWER_OFF] = { "power-off", S_POWER_OFF, S_POWER_OFF_ASK, NONE, CANCEL, S_POWER_OFF, 0 },
	[CQ_WIFI_OFF_XFER] = { "wifi-off-xfer", S_FNSWITCH_WIFI_OFF, S_QUICKRADIO_WIFI_OFF_ASK, S_QUICKRADIO_WIFI_OFF_XFER,
	                       CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_WIFI_OFF_SSH] = { "wifi-off-ssh", S_FNSWITCH_WIFI_OFF, S_QUICKRADIO_WIFI_OFF_ASK, S_QUICKRADIO_WIFI_OFF_SSH,
	                      CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_SHARE_SHOW_ALL] = { "share-show-all", S_SCREENSHARE_SHOW_YES, S_SCREENSHARE_SHOW_ASK, S_SCREENSHARE_SHOW_RECORD,
	                        CANCEL, S_SCREENSHARE_SHOW_YES, CQ_LOSES },
	[CQ_WIFI_OFF_SHARE] = { "wifi-off-share", S_FNSWITCH_WIFI_OFF, S_QUICKRADIO_WIFI_OFF_ASK, S_QUICKRADIO_WIFI_OFF_SHARE,
	                        CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_WIFI_STOP_USERS] = { "wifi-stop-users", S_MENU_WIFI, S_QUICKRADIO_STOP_USERS, NONE, CANCEL, S_KEYHINT_STOP, 0 },
	[CQ_WIFI_OFF_PLAYER] = { "wifi-off-player", S_FNSWITCH_WIFI_OFF, S_QUICKRADIO_WIFI_OFF_ASK, S_QUICKRADIO_WIFI_OFF_PLAYER,
	                       CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_WIFI_OFF_LINK] = { "wifi-off-link", S_FNSWITCH_WIFI_OFF, S_QUICKRADIO_WIFI_OFF_ASK, S_QUICKRADIO_WIFI_OFF_LINK,
	                       CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_HOT_OFF_PLAYER] = { "hot-off-player", S_SYSMENU_HOTSPOT, S_QUICKRADIO_HOT_OFF_ASK, S_QUICKRADIO_WIFI_OFF_PLAYER,
	                       CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_HOT_OFF_LINK] = { "hot-off-link", S_SYSMENU_HOTSPOT, S_QUICKRADIO_HOT_OFF_ASK, S_QUICKRADIO_WIFI_OFF_LINK,
	                       CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_HOT_OFF_XFER] = { "hot-off-xfer", S_SYSMENU_HOTSPOT, S_QUICKRADIO_HOT_OFF_ASK, S_QUICKRADIO_WIFI_OFF_XFER,
	                       CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_HOT_OFF_SHARE] = { "hot-off-share", S_SYSMENU_HOTSPOT, S_QUICKRADIO_HOT_OFF_ASK, S_QUICKRADIO_WIFI_OFF_SHARE,
	                       CANCEL, S_KEYHINT_TURN_OFF, 0 },
	[CQ_USB_OFF] = { "usb-off", S_SYSMENU_USB_ACCESSORIES, S_QUICKRADIO_USB_OFF_ASK, S_QUICKRADIO_USB_OFF_DEVICES,
	                 CANCEL, S_KEYHINT_TURN_OFF, 0 },
};

const cq_def *cq_of(cq_id q)
{
	return q >= 0 && q < CQ_COUNT ? &CQ[q] : &CQ[CQ_GAME_DELETE];
}

cq_id cq_named(const char *name)
{
	int i;

	for (i = 0; name && i < CQ_COUNT; i++)
		if (CQ[i].name && !strcmp(CQ[i].name, name)) return (cq_id)i;
	return CQ_COUNT;
}

/* How many arguments a format takes: its conversions, %% not one */
static int conversions(const char *f)
{
	int n = 0;

	for (; *f; f++) {
		if (*f != '%') continue;
		if (f[1] == '%') { f++; continue; }
		n++;
	}
	return n;
}

/* The two sentences of the last few questions made of two, by the whole
 * they made (cq_parts) */
#define PARTS_KEPT 4
static struct { char whole[1024], one[512], two[512]; } g_parts[PARTS_KEPT];
static int g_parts_at;

static void parts_keep(const char *whole, const char *one, const char *two)
{
	snprintf(g_parts[g_parts_at].whole, sizeof g_parts[0].whole, "%s", whole);
	snprintf(g_parts[g_parts_at].one, sizeof g_parts[0].one, "%s", one);
	snprintf(g_parts[g_parts_at].two, sizeof g_parts[0].two, "%s", two);
	g_parts_at = (g_parts_at + 1) % PARTS_KEPT;
}

bool cq_parts(const char *whole, const char **one, const char **two)
{
	int i;

	for (i = 0; whole && i < PARTS_KEPT; i++)
		if (g_parts[i].whole[0] && !strcmp(g_parts[i].whole, whole)) {
			*one = g_parts[i].one;
			*two = g_parts[i].two;
			return true;
		}
	return false;
}

void cq_text(cq_id q, char *out, size_t n, ...)
{
	const cq_def *d = cq_of(q);
	va_list ap;

	if (!out || !n) return;
	out[0] = '\0';
	va_start(ap, n);
	if (d->text2 == S_COUNT) {
		if (d->flags & CQ_COUNTED) {
			va_list cp;
			int count;

			va_copy(cp, ap);
			count = va_arg(cp, int);
			va_end(cp);
			vsnprintf(out, n, TN(d->text, count), ap);
		} else {
			vsnprintf(out, n, T(d->text), ap);
		}
	} else {
		/* Two sentences, every argument a string: the first's, then the
		 * second's, as many as each one's conversions take */
		const char *s[8] = { "", "", "", "", "", "", "", "" };
		const char *f1 = T(d->text), *f2 = T(d->text2);
		int k1 = conversions(f1), k2 = conversions(f2), i;
		char one[512], two[512];

		if (k1 > 4) k1 = 4;
		if (k2 > 4) k2 = 4;
		for (i = 0; i < k1 + k2; i++) s[i] = va_arg(ap, const char *);
		snprintf(one, sizeof one, f1, s[0], s[1], s[2], s[3]);
		snprintf(two, sizeof two, f2, s[k1], s[k1 + 1], s[k1 + 2], s[k1 + 3]);
		snprintf(out, n, T(S_PANEL_JOIN), one, two);
		parts_keep(out, one, two);
	}
	va_end(ap);
}

cq_state cq_start(const cq_def *d, bool side)
{
	return (cq_state){ d && (d->flags & CQ_START_RIGHT) ? 1 : 0, side };
}

const char *cq_heading(cq_id q, const char *name, char *out, size_t n)
{
	const cq_def *d = cq_of(q);

	if (d->flags & CQ_HEAD_NAME) {
		snprintf(out, n, "%s", name ? name : "");
		return out;
	}
	if (!(d->flags & CQ_HEAD_SLOT2)) return T(d->heading);
	snprintf(out, n, T(d->heading), name ? name : "");
	return out;
}

cq_step cq_press(const cq_def *d, cq_state s, cq_key k, bool fresh)
{
	cq_step r = { s.sel, false, false, CQ_NONE, -1, false };
	bool along = s.side ? (k == CQK_LEFT || k == CQK_RIGHT) : (k == CQK_UP || k == CQK_DOWN);
	bool across = s.side ? (k == CQK_UP || k == CQK_DOWN) : (k == CQK_LEFT || k == CQK_RIGHT);

	/* One answer: no direction goes anywhere */
	if ((along || across) && (d->flags & CQ_ONE)) {
		r.edge = fresh;
		return r;
	}
	/* A direction that opened the privacy warning can still repeat. */
	if (d == cq_of(CQ_SHARE_SHOW_ALL) && !fresh && (along || across)) return r;
	if (along) {
		int dir = (k == CQK_LEFT || k == CQK_UP) ? -1 : +1, to = s.sel + dir;

		/* Lists go round (DESIGN.md 11.3): a fresh press past an end lands
		 * on the other end; a held one stops there */
		if (to < 0 || to > 1) to = fresh ? (to < 0 ? 1 : 0) : s.sel;
		r.sel = to;
		r.moved = to != s.sel;
		r.edge = !r.moved;
		return r;
	}
	/* Across the answers there is nowhere to go: said once, by the edge */
	if (across) {
		r.edge = fresh;
		return r;
	}
	switch (k) {
	case CQK_A:
		r.answer = s.sel + 1;
		r.press = s.sel;
		r.done = true;
		break;
	case CQK_B:
		/* B is the safe answer, and never an answer that stays */
		if (!(d->flags & CQ_B_NONE)) {
			r.answer = CQ_LEFT;
			r.press = 0;
		}
		r.done = true;
		break;
	case CQK_MENU:
	case CQK_POWER:
		r.done = true;
		break;
	default:
		break;
	}
	return r;
}
