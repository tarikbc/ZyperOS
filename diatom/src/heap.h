/* A game's freed memory goes back to the system when the game ends.
 *
 * A core's buffers, a state's, a rewind's and a frame's are many blocks from
 * the process heap, and glibc keeps the pages of what is freed: the heap
 * shrinks only past its top, and anything the frontend allocated later sits
 * above the rest. Diatom is resident, so those pages stayed in its resident
 * set after the game and the next game, a port or the launcher had that much
 * less free RAM on a handheld that has little (test/heaptrim.py measures it:
 * a 96 MB game left 96 MB held).
 *
 * Every image's libc is glibc (plastron's Buildroot configs), whose own
 * mechanism for it is malloc_trim: it returns the free pages inside the heap
 * to the kernel, not only its top. Called once, after the game is unloaded
 * and EXIT sent, with Diatom idle. A libc without it (the desktop build on
 * another system) has nothing to give back and this does nothing.
 */
#ifndef DIATOM_HEAP_H
#define DIATOM_HEAP_H

#ifdef __GLIBC__
#include <malloc.h>
static inline void diatom_heap_release(void) { malloc_trim(0); }
#else
static inline void diatom_heap_release(void) {}
#endif

#endif
