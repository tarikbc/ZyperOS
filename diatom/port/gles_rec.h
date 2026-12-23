/* SPDX-License-Identifier: GPL-3.0-only */
/* The presenting thread's side of the frame record (src/framerec.h): each
 * mark, and a fence of its own behind the frame's drawing, which a second
 * thread waits on to say when the GPU had finished it. The same on every
 * driver, and nothing at all while no record is asked for. */
#ifndef DIATOM_GLES_REC_H
#define DIATOM_GLES_REC_H

#include "framerec.h"
#include <sys/prctl.h>

#define REC_FENCES 8

/* The picture being presented, 0 for one that is not recorded */
static uint32_t g_rec_seq;

static struct {
	pthread_mutex_t mx;
	pthread_cond_t  cv;
	pthread_t       thread;
	bool            up, stop;
	EGLSyncKHR      sync[REC_FENCES];
	uint32_t        seq[REC_FENCES];
	int             head, n;
} g_rec = { .mx = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER };

static void rec_mark(framerec_mark m)
{
	if (g_rec_seq) framerec_mark_at(g_rec_seq, m, diatom_port_now_us());
}

/* A thread's name in the record's list of them */
static void rec_name(const char *name)
{
	if (framerec_on()) prctl(PR_SET_NAME, name, 0, 0, 0);
}

static void *rec_thread(void *arg)
{
	rec_name("frame-record");
	pthread_mutex_lock(&g_rec.mx);
	for (;;) {
		EGLSyncKHR s;
		uint32_t seq;
		EGLint got;

		while (!g_rec.n && !g_rec.stop) pthread_cond_wait(&g_rec.cv, &g_rec.mx);
		if (!g_rec.n) break;
		s = g_rec.sync[g_rec.head];
		seq = g_rec.seq[g_rec.head];
		g_rec.head = (g_rec.head + 1) % REC_FENCES;
		g_rec.n--;
		pthread_mutex_unlock(&g_rec.mx);
		got = p_client_wait(g_egl_display, s, 0, 1000000000ull);
		if (got == EGL_CONDITION_SATISFIED_KHR)
			framerec_mark_at(seq, FR_GPU, diatom_port_now_us());
		p_destroy_sync(g_egl_display, s);
		pthread_mutex_lock(&g_rec.mx);
	}
	pthread_mutex_unlock(&g_rec.mx);
	return arg;
}

/* Behind the frame's drawing, before it is flushed */
static void rec_fence(void)
{
	EGLSyncKHR s;

	if (!g_rec_seq) return;
	if (!g_rec.up) {
		if (pthread_create(&g_rec.thread, NULL, rec_thread, NULL) != 0) return;
		g_rec.up = true;
	}
	s = p_create_sync(g_egl_display, EGL_SYNC_FENCE_KHR, NULL);
	if (s == EGL_NO_SYNC_KHR) return;
	pthread_mutex_lock(&g_rec.mx);
	if (g_rec.n < REC_FENCES) {
		int i = (g_rec.head + g_rec.n++) % REC_FENCES;

		g_rec.sync[i] = s;
		g_rec.seq[i] = g_rec_seq;
		s = EGL_NO_SYNC_KHR;
		pthread_cond_signal(&g_rec.cv);
	}
	pthread_mutex_unlock(&g_rec.mx);
	/* Eight frames behind: the GPU is stuck, and this one goes unmarked */
	if (s != EGL_NO_SYNC_KHR) p_destroy_sync(g_egl_display, s);
}

/* Before the display goes: what is still waited on is waited for */
static void rec_stop(void)
{
	if (!g_rec.up) return;
	pthread_mutex_lock(&g_rec.mx);
	g_rec.stop = true;
	pthread_cond_signal(&g_rec.cv);
	pthread_mutex_unlock(&g_rec.mx);
	pthread_join(g_rec.thread, NULL);
	g_rec.up = g_rec.stop = false;
}

#endif
