/* SPDX-License-Identifier: GPL-3.0-only */
/* Before every source of build-native/meshd-check (mk/checks/check-mesh.mk):
 * the calls that can wait, each told to the check first. That no pass waits
 * is then told by what it calls, and not by the clock, which other programs
 * on the computer move. A socket that would wait gives nothing instead, so
 * a pass that waits for a program that never answers fails and does not hang. */
#ifndef MESHD_WAITS_H
#define MESHD_WAITS_H
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

void wait_call(const char *what);          /* one that waits */
bool wait_none(int fd, const char *what);  /* false, and told: this one would */

#define nanosleep(...)              (wait_call("nanosleep"), nanosleep(__VA_ARGS__))
#define usleep(...)                 (wait_call("usleep"), usleep(__VA_ARGS__))
#define sleep(...)                  (wait_call("sleep"), sleep(__VA_ARGS__))
#define poll(...)                   (wait_call("poll"), poll(__VA_ARGS__))
#define select(...)                 (wait_call("select"), select(__VA_ARGS__))
#define fsync(...)                  (wait_call("fsync"), fsync(__VA_ARGS__))
#define system(...)                 (wait_call("system"), system(__VA_ARGS__))
#define pthread_join(...)           (wait_call("pthread_join"), pthread_join(__VA_ARGS__))
#define pthread_cond_wait(...)      (wait_call("pthread_cond_wait"), pthread_cond_wait(__VA_ARGS__))
#define pthread_cond_timedwait(...) (wait_call("pthread_cond_timedwait"), pthread_cond_timedwait(__VA_ARGS__))
#define waitpid(p, s, o)            ((void)((o) & WNOHANG || (wait_call("waitpid"), 0)), waitpid(p, s, o))
#define connect(fd, a, n)           ((void)wait_none(fd, "connect"), connect(fd, a, n))
#define read(fd, b, n)              ((void)wait_none(fd, "read"), read(fd, b, n))
#define write(fd, b, n)             ((void)wait_none(fd, "write"), write(fd, b, n))
#define accept(fd, a, n)            (wait_none(fd, "accept") ? accept(fd, a, n) : -1)
#define send(fd, b, n, f)           ((f) & MSG_DONTWAIT || wait_none(fd, "send") ? send(fd, b, n, f) : -1)
#define recv(fd, b, n, f)           ((f) & MSG_DONTWAIT || wait_none(fd, "recv") ? recv(fd, b, n, f) : -1)

#endif
