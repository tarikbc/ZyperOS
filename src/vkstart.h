/* SPDX-License-Identifier: GPL-3.0-only */
/* Games whose Vulkan start crashed (diatom/src/crashline.h, draw=vulkan).
 *
 * A Vulkan start that fails cleanly goes on with OpenGL ES inside Diatom. One
 * that crashes takes Diatom with it, and the next one tried Vulkan again and
 * crashed again, at every start of the game. So the launcher keeps it: that
 * game draws with OpenGL ES (RUN novulkan=1), at once in the second try of
 * the same press and at every start after it. On this handheld only, since
 * another has another GPU, and until ZyperOS has another version, which may
 * have the fix, or the player chooses Vulkan for it in Core Settings
 * (vkstart_picked). Only a crash Diatom reported counts: a power cut or a Quit
 * during the start leaves nothing.
 *
 *   novulkan.<tag>.<file> = <the version it crashed on>   in the handheld's
 *                                                         own database */
#ifndef ZYPEROS_VKSTART_H
#define ZYPEROS_VKSTART_H

#include <stdbool.h>

void vkstart_note(const char *tag, const char *file, const char *version);
/* The crash was a damaged file's, written again since: Vulkan once more. False
 * when the row could not be taken out: it stays, and so does OpenGL ES. */
bool vkstart_forget(const char *tag, const char *file);
bool vkstart_failed(const char *tag, const char *file, const char *version);

/* Core Settings over the running game (src/coreopts_page.h), for the core's
 * option `opt`. What its row says for `value`: a game with a row here draws
 * with OpenGL ES whatever it was sent, so Vulkan is said as OpenGL there. */
const char *vkstart_shown(const char *tag, const char *file, const char *version,
                          const char *opt, const char *value);
/* The player chose `value`: Vulkan lets this game's row go, so its next start
 * is on Vulkan again; any other choice leaves it. False when it had to go and
 * could not: the choice did not take. */
bool vkstart_picked(const char *tag, const char *file, const char *opt, const char *value);

#endif
