/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_XFER_SCREEN_H
#define ZYPEROS_XFER_SCREEN_H

/* File Transfer (DESIGN.md 11.35, src/hare.h): its way in (Wi-Fi, the cable,
 * the hotspot) and its steps, the loading bar, the session kept open or
 * behind the shelf, the moving page, its calls into MP4 and the logs, and
 * System Update over the cable. The screens are src/xfer_screen.c. */
#include "app.h"
#include "panel.h"

/* File Transfer's steps (linksteps.h, DESIGN.md 11.35), while a step before
 * the browser stalls (xs_way_hint) and no one has come in yet: Cable,
 * Address and Browser over the cable, Wi-Fi and Browser over the air, each
 * a tick once done, the one waited on saying so and the ones after it
 * quiet, over the rule and the legend. The stalled step's hint takes the
 * others' room: its row alone and the hint under it, balanced onto at most
 * three lines, over the rule and the legend. Three rows and a three-line
 * hint do not fit the panel under a two-line heading, and a hint is about
 * one step. The screen and its shot (--hare-steps) build them here. */
#define STEP_ROWS 8

#define XS_STOP_L xs_words(0)

#define XS_STOP_W xs_words(1)

#define XS_STOP_LEGEND tiles_hints(T(S_KEYHINT_KEEP_GOING))

#define XS_STOP_M XS_MARKS[0]

#define XS_GAME_L xs_words(2)

#define XS_GAME_W xs_words(3)

#define XS_GAME_LEGEND tiles_hints(T(S_KEYHINT_NOT_NOW))

#define XS_GAME_M XS_MARKS[1]

/* What main.c uses of it; each is described where it is defined */
extern const int XS_MARKS[2][3];
const char *const *xs_words(int which);
/* Download logs' pack (src/logpack.h), as File Transfer makes it: written
 * to /tmp, its path and its file's name into `path` and `name`; false where
 * it could not be made. Developer Tools' Logs page saves the same pack. The
 * one Report a Bug saved on the card is in it (src/reportcard.h) until that is
 * with the Board; where it does not fit, the file's name says so. */
bool xfer_logs_pack(char *path, size_t pn, char *name, size_t nn);
/* The same pack in two halves, for a pack made on a thread of its own
 * (MENU > Help > Report a Bug): what goes in, gathered on the screens'
 * thread (the names to hide, about.txt, the kernel's and the system's
 * logs: the launcher's state); then the pack written to `out` from it, on
 * any thread, tar as long as it takes; then freed. `with_saved`: the pack Report a Bug saved
 * on the card goes in too, if there is one; xfer_logs_has_saved, once made,
 * whether it did. */
typedef struct xfer_logs_kit xfer_logs_kit;
xfer_logs_kit *xfer_logs_gather(bool with_saved);
bool xfer_logs_has_saved(const xfer_logs_kit *k);
bool xfer_logs_build(xfer_logs_kit *k, const char *out);
void xfer_logs_free(xfer_logs_kit *k);
void hare_head(char *out, size_t n, int room, bool cable, const char *name, const char *addr,
               const char *pin);
/* Whose network the way in is on, where it is a phone's tethering. An iPhone's
 * browser does not open the files over it, so its page says what does. */
typedef enum { XS_NO_PHONE, XS_PHONE, XS_IPHONE } xs_phone;
void xs_way_set(bool cable, xs_phone phone, bool there, const char *name, const char *addr, const char *away, const char *pin);
/* The way in's rows; `cable_note`, a line under the Cable row while it
 * waits (the port's cable_hint, usbport.h), NULL for none */
int xs_way_rows(menu_row *out, const link_steps *s, bool cable, const char *cable_note,
                const char *legend);
bool xs_way_hint(int h);
/* The way in's legend */
const char *xs_way_legend(void);
void xs_way_draw(app *a, const menu_row *rows, int n);
float xs_load_target(const link_steps *s, unsigned now);
void xs_load_draw(app *a, const menu_row *rows, int n, float k);
void hot_head(char *out, size_t n, int room, const char *ssid, const char *pass,
              const char *pin);
int xs_step_rows(app *a, menu_row *out, char lines[3][LB_LINE], char *hint, size_t hn,
                 const link_steps *s, int h, bool cable, const char *legend);
void hot_panel(app *a, const char *heading, const menu_row *rows, int n,
               mm_pose pose);
void hot_preview(app *a, const char *ssid, const char *pass, int joined, const char *now);
void hot_load_preview(app *a);
void xs_move_set(const xs_flow flow[2], long long got, long long of);
int xs_page_rows(menu_row *out, const char *who, const char *ssh, const char *now, str_id word);
void move_page(app *a, const char *heading, const menu_row *rows, int n, mm_pose pose);
void xs_page_show(app *a, const char *heading, const menu_row *rows, int n);
/* The screen's views (xfer_screen_way): the way in, the cable's loading bar,
 * a stalled step's steps and hint, the news (Flash Drive's page), the
 * hotspot's way in, which is hot_show's, the hotspot's loading bar while
 * it starts (the cable's bar and panel, its own line over the bar), and
 * Web Portal or Flash Drive over the cable on a port that is a host by
 * default (usb_mode_draw's, the question MENU's row asks elsewhere) */
enum { XS_VIEW_IN, XS_VIEW_LOAD, XS_VIEW_STEPS, XS_VIEW_NEWS, XS_VIEW_HOT, XS_VIEW_HOT_LOAD, XS_VIEW_ASK };
/* One frame of the panel for `view` (not XS_VIEW_HOT), for the screen and
 * the shot harness alike: the rows are the view's own (xs_way_rows,
 * xs_step_rows, xs_page_rows), `head` the heading, `load_k` the bar's fill */
void xs_view_draw(app *a, int view, const char *head, const menu_row *rows, int n,
                  float load_k);
void hare_preview(app *a, bool cable, const char *name, const char *addr, const char *pin,
                  const char *who, const char *ssh, const char *now, str_id word);
void up_cable_tidy(void);
/* System Update's own rule: this image takes updates (the program, the
 * system file, a release key); else why not in `why`, when given */
bool up_supported(char *why, size_t wn);
/* The note on this handheld ZyperOS Installer reads over Flash Drive, at the
 * card's root (docs/updates.md, "Over Flash Drive") */
#define UP_HANDHELD_FILE ".zyperos-handheld"
bool up_handheld_write(void);
bool xs_moving(void);
/* File Transfer's page is open, in sight or with the sheet over it: the
 * cable is its own (usb_computer_look) */
bool xs_page_open(void);
/* The card read again behind the shelves, Zyper's pop-up saying so
 * (DESIGN.md 11.79): lib_read_step once a pass of the shelf's loop (the
 * start's read after its first frame, `drawn`; the count; a read that is done
 * applied); lib_read_again for a read asked for later, by the player
 * (`asked`: Rescan Folder, closing File Transfer; the pop-up at once and its
 * end said) or not (the files File Transfer brought behind the shelf) */
void lib_read_step(app *a, bool drawn);
void lib_read_again(app *a, bool asked);
/* A read's thread at work, its tidying too: Auto Off waits for it
 * (long_task_busy). A count the thread takes back as it ends, so it cannot
 * be left set. */
bool lib_read_busy(void);
/* The library can still change, including a finished read not yet applied. */
bool lib_read_pending(void);
void xs_tick(app *a);
bool xs_shelf_due(void);
void xs_mark(status_marks *m);
int xs_finish_rows(menu_row *rows, char *line, size_t ln, const char *file);

/* Changes when the radio owner is replaced during a confirmation. */
unsigned xs_radio_session(void);
#endif
