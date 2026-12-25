/* SPDX-License-Identifier: GPL-3.0-only */
/* Games whose Vulkan start crashed (diatom/src/crashline.h, draw=vulkan).
 *
 * A Vulkan start that fails cleanly goes on with OpenGL ES inside Diatom. One
 * that crashes takes Diatom with it, and the next one tried Vulkan again and
 * crashed again, at every start of the game. So the launcher keeps it: that
 * game draws with OpenGL ES (RUN novulkan=1), at once in the second try of
 * the same press and at every start after it. On this handheld only, since
 * another has another GPU, and until ZyperOS has another version, which may
 * have the fix. Only a crash Diatom reported counts: a power cut or a Quit
 * during the start leaves nothing.
 *
 *   novulkan.<tag>.<file> = <the version it crashed on>   in the handheld's
 *                                                         own database */
#ifndef ZYPEROS_VKSTART_H
#define ZYPEROS_VKSTART_H

#include <stdbool.h>

void vkstart_note(const char *tag, const char *file, const char *version);
/* The crash was a damaged file's, written again since: Vulkan once more */
void vkstart_forget(const char *tag, const char *file);
bool vkstart_failed(const char *tag, const char *file, const char *version);

#endif
