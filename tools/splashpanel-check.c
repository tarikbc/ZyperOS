/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * make check-splash-panel, the C half: plastron's splash takes the boot
 * pictures of the mode the panel came up in (paneldir.h), so the R36S's card
 * plays the R36S Plus's 720x720 frames on a Plus, the R46H's 1024x768 on an
 * R46H and its own on an R36S.
 *
 * A pretend /usr/share/splash, as a list of the files there: a 720x720 and
 * a 1024x768 folder, with and without Beard's frames; then the folder and files each
 * mode and theme gets. tools/splashpanel-check.py checks the files
 * themselves and the boards that carry them.
 */
#include <stdio.h>
#include <string.h>

#include "../plastron/buildroot/package/splash/src/paneldir.h"

static const char *const *files;
static int fails, checks;

static int readable(const char *path)
{
	for (const char *const *f = files; *f; f++)
		if (!strcmp(*f, path)) return 1;
	return 0;
}

static void want(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("  FAIL %s\n", what);
	}
}

static void dir_is(unsigned w, unsigned h, const char *expect, const char *what)
{
	char dir[128], line[256];

	splash_panel_dir(dir, sizeof dir, SPLASH_DIR, w, h, readable);
	snprintf(line, sizeof line, "%s: %ux%u takes %s (got %s)", what, w, h, expect, dir);
	want(!strcmp(dir, expect), line);
}

static void files_are(const char *dir, int light, int light_out, const char *frames_want, const char *first_want,
                      const char *what)
{
	char frames[256], first[256], line[600];
	int got = splash_panel_files(dir, light, frames, sizeof frames, first, sizeof first, readable);

	snprintf(line, sizeof line, "%s: %s, %s (got %s, %s, %s)", what, frames_want, first_want, frames, first,
	         got ? "Beard" : "Salt & Pepper");
	want(got == light_out && !strcmp(frames, frames_want) && !strcmp(first, first_want), line);
}

int main(void)
{
	/* The R36S's card: its own at the top, the Plus's in 720x720/ and the R46H's in 1024x768/ */
	static const char *const card[] = {
		"/usr/share/splash/frames.bin", "/usr/share/splash/frames-light.bin",
		"/usr/share/splash/first-start.bin", "/usr/share/splash/first-start-light.bin",
		"/usr/share/splash/720x720/frames.bin", "/usr/share/splash/720x720/frames-light.bin",
		"/usr/share/splash/720x720/first-start.bin", "/usr/share/splash/720x720/first-start-light.bin",
		"/usr/share/splash/1024x768/frames.bin", "/usr/share/splash/1024x768/frames-light.bin",
		"/usr/share/splash/1024x768/first-start.bin", "/usr/share/splash/1024x768/first-start-light.bin",
		NULL,
	};
	/* A folder without Beard's frames, and one without frames at all */
	static const char *const dark_only[] = {
		"/usr/share/splash/frames.bin", "/usr/share/splash/frames-light.bin",
		"/usr/share/splash/720x720/frames.bin", "/usr/share/splash/720x720/first-start.bin",
		"/usr/share/splash/800x600/first-start.bin",
		NULL,
	};

	files = card;
	dir_is(720, 720, "/usr/share/splash/720x720", "an R36S Plus");
	dir_is(1024, 768, "/usr/share/splash/1024x768", "an R46H");
	dir_is(640, 480, "/usr/share/splash", "an R36S");
	dir_is(480, 640, "/usr/share/splash", "a panel turned");
	dir_is(0, 0, "/usr/share/splash", "no mode");
	files_are("/usr/share/splash/720x720", 1, 1, "/usr/share/splash/720x720/frames-light.bin",
	          "/usr/share/splash/720x720/first-start-light.bin", "an R36S Plus in Beard");
	files_are("/usr/share/splash/720x720", 0, 0, "/usr/share/splash/720x720/frames.bin",
	          "/usr/share/splash/720x720/first-start.bin", "an R36S Plus in Salt & Pepper");
	files_are("/usr/share/splash/1024x768", 1, 1, "/usr/share/splash/1024x768/frames-light.bin",
	          "/usr/share/splash/1024x768/first-start-light.bin", "an R46H in Beard");
	files_are("/usr/share/splash/1024x768", 0, 0, "/usr/share/splash/1024x768/frames.bin",
	          "/usr/share/splash/1024x768/first-start.bin", "an R46H in Salt & Pepper");
	files_are("/usr/share/splash", 1, 1, "/usr/share/splash/frames-light.bin",
	          "/usr/share/splash/first-start-light.bin", "an R36S in Beard");
	files_are("/usr/share/splash", 0, 0, "/usr/share/splash/frames.bin", "/usr/share/splash/first-start.bin",
	          "an R36S in Salt & Pepper");

	files = dark_only;
	dir_is(720, 720, "/usr/share/splash/720x720", "a folder with Salt & Pepper's only");
	files_are("/usr/share/splash/720x720", 1, 0, "/usr/share/splash/720x720/frames.bin",
	          "/usr/share/splash/720x720/first-start.bin", "Beard asked, the folder has none");
	dir_is(800, 600, "/usr/share/splash", "a folder without frames");

	if (fails) {
		printf("check-splash-panel: %d of %d failed\n", fails, checks);
		return 1;
	}
	printf("check-splash-panel: each mode takes its own folder's pictures, the top's where it has none"
	       " (%d checks)\n", checks);
	return 0;
}
