/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PLAYLIST_H
#define ZYPEROS_PLAYLIST_H

#include <stdbool.h>
#include <stddef.h>

/* MP4's playlists (DESIGN.md 11.92): lists of songs kept as files a computer
 * reads and writes too.
 *
 * A playlist is an .m3u8 file in Music/Playlists: UTF-8 text, a song a line,
 * each the song's path from the file's own folder ("../Low Tide/First
 * Light/01 First Light.mp3"), which is how every player that writes one for
 * a card writes it. Lines that begin with # are the format's own notes and
 * are no songs, a path with backslashes is a Windows program's and is
 * read the same, and a line that leaves the card is no song of it. A line
 * that is no song stays in the file all the same when a list is written
 * again, in its place among the songs; a song taken out takes its own notes
 * with it. The favorites are one more of them, Favorites.m3u8, so a card's
 * favorites play anywhere.
 *
 * Here a song is its path from the card ("Music/Low Tide/..."), as the
 * library has it (src/mp4lib.h). Pure: files and strings, no SDL, so
 * tools/playlist-check.c holds it. */

#define PL_DIR       "Music/Playlists"
#define PL_EXT       ".m3u8"
#define PL_FAVORITES "Favorites"
#define PL_NAME      128          /* a playlist's name with its end */

/* The songs, and what else the file has, so that a change made here loses
 * nothing a computer's player wrote: `note[i]` is song i's own notes (its
 * #EXTINF and the notes after that), `kept[i]` the lines before them that are
 * no song of the card (the file's own notes, a path from a computer's disk),
 * and `kept[n]` the lines after the last song. Each is whole lines, or NULL.
 * `part` is a file that was not read whole. Begin one with { 0 }. */
typedef struct {
	char **songs; int n, cap;
	char **note, **kept;
	bool part;
	/* With `part`: the file was read, and what is IN it is the reason (it is
	 * not text, or is past 8 MB). It will be so at every read. Without it,
	 * `part` is of this read alone: the card would not open or give the
	 * file, or there was no memory. */
	bool bad;
} pl_list;

/* The playlist `name` of the card at `card`: true when the card has its
 * file (an empty one is a playlist of no songs); false leaves `out` empty. A
 * file named .m3u is read where there is no .m3u8. A file that could not be
 * read whole (no memory, past 8 MB, not text) gives what was read and sets
 * `part`; so does a file the card has and would not open, with false. */
bool pl_read(const char *card, const char *name, pl_list *out);
/* Written whole or not at all (src/atomic.h), its folder made if it is not
 * there. False too for a list with `part` set: the file has more than the
 * list, and stays as it is. */
bool pl_write(const char *card, const char *name, const pl_list *l);
void pl_free(pl_list *l);

/* Where `song` is in the list, or -1 */
int  pl_find(const pl_list *l, const char *song);
/* At its end; false when it is in it already or there was no memory */
bool pl_add(pl_list *l, const char *song);
/* False for a place that is not in the list, or with no memory (nothing
 * changed then) */
bool pl_remove(pl_list *l, int i);
/* The song at `from` to place `to`, the songs between a place along; false
 * for a place that is not in the list, or the same one */
bool pl_move(pl_list *l, int from, int to);
/* Whether the card has a playlist of this name (.m3u8 or .m3u) */
bool pl_exists(const char *card, const char *name);
/* The playlist's file taken away (its .m3u too), never a song; false when
 * it had none */
bool pl_delete(const char *card, const char *name);
/* The playlist under another name: written whole as `to`, then `from`
 * taken away. False when `to` is no name a playlist can have, is one
 * another playlist of the card has, or could not be written: `from` stands
 * then. A name that differs only in its capitals is another name, on a card
 * that does not tell them apart too. */
bool pl_rename(const char *card, const char *from, const char *to);

/* The card's playlists by name, the favorites left out, up to `max`: how
 * many. In name order, case aside. */
int  pl_names(const char *card, char names[][PL_NAME], int max);
/* A name a playlist's file can have on the card: not empty, no / \ : * ? "
 * < > |, no dot first, not the favorites', and short enough */
bool pl_name_ok(const char *name);

/* One line of a playlist's file as a song of the card, the file being in
 * `dir` (from the card, "Music/Playlists"): false for a note, an empty line
 * and a path that leaves the card */
bool pl_line(const char *dir, const char *line, char *out, size_t n);
/* A song as its line: its path from `dir` */
bool pl_path_from(const char *dir, const char *song, char *out, size_t n);

#endif
