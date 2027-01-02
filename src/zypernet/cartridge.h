/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_CARTRIDGE_H
#define ZYPERNET_CARTRIDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One DS game per paired broker process. The peer chooses no path. Both
 * sides agree on the core and the exact cartridge bytes before play.
 * Success keeps dir/game.nds available until radio_cartridge_close. `approval`
 * before a copy, of its size, and `moved` with each part that has gone.
 * `own`: whose the game is on this side. RADIO_OWN for `rom`, the line of the
 * library from 1 for a game of that list, RADIO_COPY for the host's, copied. */
enum { RADIO_COPY = -1, RADIO_OWN = 0 };
const char *radio_cartridge(bool host, const char *dir, const char *rom,
                            const char *library, const char *title,
                            const uint8_t core[32], bool (*approval)(bool sending, size_t n),
                            void (*moved)(size_t n), int *own);
/* Stage just the host's cartridge. Borrow the read-only contents until
 * radio_cartridge_close, the same lifetime as the native match. */
const char *radio_cartridge_local(const char *dir, const char *rom, int *fd,
                                  size_t *size, uint8_t sha[32]);
void radio_cartridge_close(void);

#endif
