/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Which folder the splash's pictures for this panel are in.
 *
 * Frames and the first start's pictures are made for one panel's pixels
 * (scripts/make-splash-frames.py). Most images run one panel, and theirs are
 * at the top of /usr/share/splash. An image that runs more than one handheld
 * (ZyperOS's config/handhelds: the R36S's card runs the R36S Plus, the same
 * board with a 720x720 panel, and the R46H, with a 1024x768 one) also carries
 * each other panel's in a folder named for its size,
 * /usr/share/splash/720x720/ and /usr/share/splash/1024x768/, its slow start's lines in
 * that folder's slow/ (slowio.h). The splash takes the
 * folder of the mode the panel came up in, when it holds frames, and the top
 * otherwise: a panel the image has no folder for gets the top's frames,
 * which splash.c then finds do not fit and shows the plain ground, as before.
 *
 * Plain C, no DRM: make check-splash-panel runs it on the computer.
 */
#ifndef SPLASH_PANELDIR_H
#define SPLASH_PANELDIR_H

#include <stdio.h>
#include <string.h>

#define SPLASH_DIR "/usr/share/splash"

/* `dir` (n bytes): the folder for a w x h mode, under `top`. `readable` says
 * whether a file is there to read (access(path, R_OK) == 0 on the device) */
static inline void splash_panel_dir(char *dir, size_t n, const char *top, unsigned w, unsigned h,
                                    int (*readable)(const char *path))
{
	char frames[256];

	snprintf(dir, n, "%s/%ux%u", top, w, h);
	snprintf(frames, sizeof frames, "%s/frames.bin", dir);
	if (!w || !h || !readable(frames)) snprintf(dir, n, "%s", top);
}

/* The theme's frames and first start's picture in `dir`: Beard's when the
 * card asks for it (`light`) and the folder has them, Salt & Pepper's
 * otherwise. Returns whether Beard's were taken. */
static inline int splash_panel_files(const char *dir, int light, char *frames, size_t fn, char *first, size_t ln,
                                     int (*readable)(const char *path))
{
	snprintf(frames, fn, "%s/frames-light.bin", dir);
	if (light && readable(frames)) {
		snprintf(first, ln, "%s/first-start-light.bin", dir);
		return 1;
	}
	snprintf(frames, fn, "%s/frames.bin", dir);
	snprintf(first, ln, "%s/first-start.bin", dir);
	return 0;
}

#endif
