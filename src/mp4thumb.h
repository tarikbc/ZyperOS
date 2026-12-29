/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4THUMB_H
#define ZYPEROS_MP4THUMB_H

#include <SDL.h>
#include <stdbool.h>

#include "app.h"

/* An album's cover at the size a page draws it, decoded behind the frame.
 *
 * MP4's shelf has its cards from the launcher's loader, keyed by a shelf's
 * place; Now Playing decodes its one cover on the frame, 30 to 100 ms on the
 * Pixel 2 for a cover of 1400 pixels. A page of rows shows seven covers at
 * once and a new seven a press later, so these are decoded by one thread of
 * their own, made small there (a row's is 56 units), and only made into
 * textures on the frame. A list never waits for one: a row's box stays empty
 * until its cover is in, and mp4thumb_landed says to draw again.
 *
 * An album with no picture gets the cover ZyperOS draws (ui_make_cover).
 * Kept by album and size, the least lately drawn dropped past MP4THUMB_KEEP;
 * all dropped when the library is read again. A page's one large cover is a
 * megabyte where a row's is sixteen kilobytes, so of those at
 * MP4THUMB_LARGE or over only MP4THUMB_KEEP_LARGE are kept: a list whose
 * cover goes with its cursor would hold forty-eight of them. */

#define MP4THUMB_KEEP       48
#define MP4THUMB_LARGE      512
#define MP4THUMB_KEEP_LARGE 4

/* Album `al`'s cover, `side` pixels square at most; NULL while it is not in.
 * The texture is the keeper's: do not destroy it. */
SDL_Texture *mp4thumb(app *a, int al, int side);
/* A picture as wide as a video's, 16:9, `w` pixels across at most, its middle
 * where its own shape is another: an album's cover, and one video's own
 * picture by its number in the library. NULL while it is not in, and for one
 * that has none: the page draws its own ground there. */
SDL_Texture *mp4thumb_wide(app *a, int al, int w);
SDL_Texture *mp4thumb_video(app *a, int track, int w);
/* A whole poster, book or record. Fit both dimensions inside side, keeping
 * the source ratio. No generated cover: home draws its pixel object. */
SDL_Texture *mp4thumb_whole(app *a, int al, int side);
#define MP4THUMB_FEATURE_PX 768
/* Optional local artwork and plain text. The worker loads both from
 * the same directory. The caller supplies space for a copy of the text. */
SDL_Texture *mp4thumb_feature(app *a, int al, bool artist, int side, char *text, size_t n);
/* True once after covers came in: the page is to be drawn again. What the
 * thread has done is taken here too, so a cover is on the next frame and
 * does not wait for a frame drawn for another reason */
bool mp4thumb_landed(void);
void mp4thumb_forget(void);

#endif
