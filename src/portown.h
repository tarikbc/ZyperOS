/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORTOWN_H
#define ZYPEROS_PORTOWN_H
/* A port's own copy of a library that cannot load here, where the system has
 * that library too: the system's is used, for as long as the port runs.
 *
 * A port brings libraries from the system it was made on, and its script puts
 * them before the handheld's. A copy from Debian or Ubuntu asks for more than
 * ours does: their OpenAL for libsndio, their SDL2 for X11's, their curl for
 * nine more. The loader ends the port at the first one nobody has
 * ("libsndio.so.7: cannot open shared object file", exit code 127), with an
 * OpenAL of the system's in /usr/lib that it never came to. Of 53 libraries
 * Debian 11 and 12 and Ubuntu 22.04 share with our images, 25 ask for one the
 * images lack in at least one of the three, 95 names in all (2026-12): so it
 * is the copy that gives way, and the images are not filled up with them.
 *
 * Only a library that cannot load with what is on the card gives way: it asks
 * for one that is neither in the system nor anywhere in the port, or for one of
 * the port's that cannot load itself. In the port one is looked for as the
 * loader and the card may find it: in every folder, in any case, and by the name
 * a library calls itself (DT_SONAME). A port with a folder or a library that
 * cannot be read keeps all of its own. A library the system does not have stays
 * too: that port stops as before, and the launcher says which one is missing
 * (src/portwhy.h).
 *
 * What is not on the card yet is not seen: a library that the port's script
 * unpacks at its first start, or that a PortMaster runtime other than Weston
 * brings, counts as one nobody has. Names alone are compared, never a library's
 * symbols or their versions.
 *
 * It is a few KB of a library that are read, and only of those the system has
 * too and of what they ask for; of all of them where one would give way. Of
 * PortMaster's 1,131 ports with libraries 17 have one that does (2026-12).
 *
 * The launcher writes the list as it hands a port to launch.sh, which binds
 * each file of the system's over the port's in the port's own mounts, as it
 * does with ZyperOS's FNA3D (src/portgfx.h). The card's files stay as they
 * are.
 *
 * No SDL: tools/portown-check.c links it, with src/portinfo.c and
 * src/card2io.c. */
#include <stdbool.h>
#include <stddef.h>

/* The list, a library a line: the system's file, the port's file and the name
 * the port's asks for and nobody has, a tab between. No file: none. In /tmp
 * (plat_flag); launch.sh reads it as the port starts */
#define PORTOWN_LIST "/tmp/zyperos_port_libs"

#define PORTOWN_MAX 64
typedef struct {
	char ours[128];     /* /usr/lib/libopenal.so.1 */
	char theirs[1024];  /* .../Ports/folder/libs/libopenal.so.1 */
	char asks[128];     /* libsndio.so.7 */
} portown_lib;

/* The libraries of the port `script` at the top of `dir` (Roms/Ports) that
 * give way, at most `max`: how many. 0 too where it cannot be told, for a port
 * with more files than are read or one that cannot be read. The system's are
 * looked for in /lib and /usr/lib, a 32-bit port's in /usr/lib32 (under
 * $ZYPEROS_LIBROOT, a check's). */
int portown_find(const char *dir, const char *script, portown_lib *out, int max);

/* The same into the file `path`, written whole and renamed into place; the
 * file is removed where there are none. How many, -1 when it could not be
 * written */
int portown_write(const char *path, const char *dir, const char *script);
#endif
