/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SAVEONE_STEP_H
#define SAVEONE_STEP_H
/* Before every source of tools/saveone-check.c (mk/checks/check-saveone.mk):
 * a move of src/safemove.h's is a step the program can end before, as each
 * rename and unlink is. The name it calls is safemove.h's own, declared by
 * the time it is used. */
void before_step(void);
#define SAFEMOVE_NO_REPLACE(fd, from, td, to) (before_step(), safemove_no_replace(fd, from, td, to))
#endif
