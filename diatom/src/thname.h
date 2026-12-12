/* The first thread's name.
 *
 * /proc/<pid>/comm is the name of the process's first thread, and everything
 * that finds Diatom by name reads it: pidof diatom, the launcher's process
 * checks, launch.sh. A libretro core runs on that thread, in Diatom's own
 * loop (core.c, main.c): its GPU context, its cothreads and its callbacks
 * all expect it, so it is not moved. Some cores name the thread they run on
 * for their own debugging (prctl(PR_SET_NAME), pthread_setname_np), and the
 * process was then no longer called "diatom".
 *
 * Diatom's own prctl and pthread_setname_np (thname.c, exported to the cores
 * by thname.dynlist) are the ones a core's calls reach, and they leave the
 * first thread's name as it is; every other thread is named as asked.
 * Restoring the name after each call into the core would leave it wrong for
 * as long as the core runs, which is most of every frame.
 *
 * Linux only: elsewhere there is no comm to lose.
 */
#ifndef DIATOM_THNAME_H
#define DIATOM_THNAME_H

/* From main, on the first thread: names it as it is and keeps it so */
void diatom_thname_keep(void);

#endif
