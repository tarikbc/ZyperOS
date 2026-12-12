/* See thname.h. */
#include "thname.h"

#ifdef __linux__
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

static pthread_t g_first;
static int g_kept;
static int g_told;

void diatom_thname_keep(void) { g_first = pthread_self(); g_kept = 1; }

static void told(const char *name)
{
	if (g_told) return;     /* once: a core that names every frame would fill the log */
	g_told = 1;
	fprintf(stderr, "diatom: a core named the first thread \"%.15s\"; it keeps its name\n", name);
}

int pthread_setname_np(pthread_t t, const char *name)
{
	static int (*real)(pthread_t, const char *);

	if (g_kept && pthread_equal(t, g_first)) { told(name); return 0; }
	if (!real) real = (int (*)(pthread_t, const char *))dlsym(RTLD_NEXT, "pthread_setname_np");
	return real ? real(t, name) : 0;
}

int prctl(int option, ...)
{
	va_list ap;
	unsigned long a2, a3, a4, a5;

	va_start(ap, option);
	a2 = va_arg(ap, unsigned long);
	a3 = va_arg(ap, unsigned long);
	a4 = va_arg(ap, unsigned long);
	a5 = va_arg(ap, unsigned long);
	va_end(ap);
	/* The first thread is the one whose id is the process's */
	if (g_kept && option == PR_SET_NAME && syscall(SYS_gettid) == getpid()) {
		told((const char *)a2);
		return 0;
	}
	return (int)syscall(SYS_prctl, option, a2, a3, a4, a5);
}
#else
void diatom_thname_keep(void) {}
#endif
