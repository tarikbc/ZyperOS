/* SPDX-License-Identifier: GPL-3.0-only */
/* A record of every frame of a game drawn with the GPU, for comparing two
 * graphics drivers on one handheld: when the core began it, how long each
 * wait on its way took, when the GPU had finished it and when it was on
 * glass. Off unless DIATOM_FRAME_RECORD names a file.
 *
 * Fair to both drivers. The count of missed refreshes (diatom_port_
 * refreshes_missed) starts when the flip is asked for, and the drivers differ
 * in what is left to do by then: Panfrost puts its fence on the buffer, so
 * the kernel waits for the GPU after the flip was asked for; ARM's kernel
 * driver (kbase r42p0) puts none there, so whatever waits for its GPU does so
 * before, unseen by that count. Here each time starts where the game does the
 * same thing on both: at the core's start of the frame, or as the core hands
 * it over (present_gpu), and ends at the kernel's time of the refresh that
 * showed it, or at a fence of our own behind the last drawing.
 *
 * And the lines the launcher sent for the last game, into the file
 * DIATOM_LAST_GAME names, so the same game can be started the same way
 * without the launcher (tools/dtreplay.c). */
#ifndef DIATOM_FRAMEREC_H
#define DIATOM_FRAMEREC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* A frame's marks on the presenting thread, in their order. SWAPPED and
 * LOCKED tell where a driver that puts no fence on the buffer waits: in
 * eglSwapBuffers or in gbm_surface_lock_front_buffer. */
typedef enum {
	FR_TAKEN,      /* the presenting thread has it */
	FR_DRAWN,      /* its drawing onto the panel's buffer sent */
	FR_SWAPPED,    /* eglSwapBuffers came back */
	FR_LOCKED,     /* gbm_surface_lock_front_buffer came back */
	FR_ASKED,      /* the flip asked for */
	FR_GLASS,      /* the refresh that showed it, the kernel's own time */
	FR_GPU,        /* the GPU had finished it (a fence behind the drawing) */
	FR_MARKS
} framerec_mark;

typedef struct {
	uint64_t start, end;      /* the core's run, its wait for the target in it */
	uint32_t target_us;       /* of it, waiting for a texture to draw in */
	uint32_t cpu_us;          /* the run's processor time on this thread */
	uint32_t throttle_us;     /* after it, waiting for the frame before on the GPU */
	uint64_t handed;          /* handed to the presenting thread, 0 for none */
	uint32_t seq;             /* its picture's number, 0 for none */
	bool     shown;           /* drawn (frameskip leaves a late one undrawn) */
} framerec_frame;

typedef struct { uint64_t at[FR_MARKS]; } framerec_picture;

/* Everything the report is made from, so a test can make its own */
typedef struct {
	const framerec_frame   *frame;
	size_t                  frames;
	const framerec_picture *picture;   /* by seq, 0 unused */
	size_t                  pictures;
	double                  period_us; /* the panel's refresh, 0 unknown */
	uint64_t                from, to;  /* the part that counts */
} framerec_data;

void framerec_report(FILE *out, const framerec_data *d);

bool framerec_on(void);
void framerec_begin(uint64_t now);
void framerec_end(double period_us);

/* The core's thread */
void framerec_run_begin(uint64_t now);
void framerec_target(uint64_t us);
void framerec_run_end(uint64_t now, bool shown);
void framerec_handed(uint32_t seq, uint64_t now, uint64_t throttle_us);

/* Any thread, each mark one thread's alone */
void framerec_mark_at(uint32_t seq, framerec_mark m, uint64_t at);

/* The launcher's lines as they come, and the game's end, which writes them */
void framerec_line(const char *line);
void framerec_lines_done(void);

#endif
