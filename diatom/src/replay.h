/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef DIATOM_REPLAY_H
#define DIATOM_REPLAY_H

/* The pad of a test start written down, and given again (replay.c). Only in
 * a build made with REPLAY=1 (the Makefile then defines DIATOM_REPLAY and
 * adds replay.c): no other build has a line of it. env.c asks these in place
 * of the port's own input functions, which replay.c then asks itself. */
#ifdef DIATOM_REPLAY
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void     diatom_replay_start(void *(*mem_data)(unsigned), size_t (*mem_size)(unsigned));
void     diatom_replay_frame(void);
void     diatom_replay_poll(void);
uint32_t diatom_replay_state(void);
uint32_t diatom_replay_pressed(void);
bool     diatom_replay_axes(int16_t axes[4]);
bool     diatom_replay_lstick(int16_t *x, int16_t *y);
void     diatom_replay_video(const void *data, unsigned w, unsigned h, size_t pitch, unsigned bytes);
void     diatom_replay_audio(const int16_t *data, size_t frames);
#endif

#endif
