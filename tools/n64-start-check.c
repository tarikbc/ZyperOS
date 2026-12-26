/* What a Nintendo 64 core leaves behind when its game ends: the built core
 * itself, opened, played and closed as a resident Diatom does it, against a
 * stand-in OpenGL ES that draws nothing. Every malloc, mmap and GL object is
 * counted; what is alive after a start and was not before it is a leak.
 *
 *     n64-start-check CORE ROM [starts] [pictures] [limit]
 *
 * The first two starts may keep things for the life of the process (the C++
 * library's own). After them a start may leave at most `limit` bytes and no GL
 * object, and it must have drawn with a shader program. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>
#include "libretro.h"

/* ---- memory: the core's calls come here, this is the first in its scope ---- */
extern void *__libc_malloc(size_t), *__libc_calloc(size_t, size_t), *__libc_realloc(void *, size_t), *__libc_memalign(size_t, size_t);
extern void __libc_free(void *);
#define SLOTS (1 << 20)
static struct slot { void *p; size_t n; void *from; int start; } slot[SLOTS];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int start;
static char *base;              /* the core's */

static unsigned at(void *p) { return (uint32_t)(((uintptr_t)p >> 4) * 2654435761u) >> 12; }
static void in(void *p, size_t n, void *from)
{
	unsigned i;

	if (!p || !start) return;
	pthread_mutex_lock(&lock);
	for (i = at(p); slot[i].p && slot[i].p != (void *)1 && slot[i].p != p; i = (i + 1) % SLOTS) ;
	slot[i] = (struct slot){ p, n, from, start };
	pthread_mutex_unlock(&lock);
}
static void out(void *p)
{
	unsigned i;

	if (!p) return;
	pthread_mutex_lock(&lock);
	for (i = at(p); slot[i].p; i = (i + 1) % SLOTS)
		if (slot[i].p == p) { slot[i].p = (void *)1; slot[i].n = 0; break; }
	pthread_mutex_unlock(&lock);
}
#define FROM __builtin_return_address(0)
void *malloc(size_t n) { void *p = __libc_malloc(n); in(p, n, FROM); return p; }
void *calloc(size_t a, size_t b) { void *p = __libc_calloc(a, b); in(p, a * b, FROM); return p; }
void *realloc(void *o, size_t n) { void *p; out(o); p = __libc_realloc(o, n); in(p, n, FROM); return p; }
void *memalign(size_t a, size_t n) { void *p = __libc_memalign(a, n); in(p, n, FROM); return p; }
void *aligned_alloc(size_t a, size_t n) { void *p = __libc_memalign(a, n); in(p, n, FROM); return p; }
int posix_memalign(void **o, size_t a, size_t n) { *o = __libc_memalign(a, n); in(*o, n, FROM); return *o ? 0 : 12; }
void free(void *p) { out(p); __libc_free(p); }
char *strdup(const char *s) { size_t n = strlen(s) + 1; char *p = __libc_malloc(n); in(p, n, FROM); return p ? memcpy(p, s, n) : p; }
void *mmap(void *a, size_t n, int pr, int fl, int fd, off_t o)
{
	void *p = (void *)syscall(SYS_mmap, a, n, pr, fl, fd, o);

	if (p != MAP_FAILED) in(p, n, FROM);
	return p;
}
int munmap(void *p, size_t n) { out(p); return (int)syscall(SYS_munmap, p, n); }

/* ---- the stand-in GL: names, and the rule that a shader lives while a program holds it ---- */
#define NAMES 65536
static struct { char kind; bool gone; int held, sh[4], nsh; } obj[NAMES];
static unsigned last, used, draws, drawn_with, programs;
static const char kinds[] = "psbtfrvqmy";
static void drop(unsigned n)
{
	int i;

	if (!obj[n].kind || !obj[n].gone || obj[n].held) return;
	obj[n].kind = 0;
	for (i = 0; i < obj[n].nsh; i++) { obj[obj[n].sh[i]].held--; drop(obj[n].sh[i]); }
}
static unsigned make(char k) { if (++last >= NAMES) { puts("too many GL names"); exit(2); } memset(&obj[last], 0, sizeof obj[0]); obj[last].kind = k; return last; }
static void gone(unsigned n, char k) { if (n && n < NAMES && obj[n].kind == k) { obj[n].gone = true; drop(n); } }
#define SET(gen, del, k) void gen(int n, unsigned *v) { while (n-- > 0) *v++ = make(k); } \
	void del(int n, const unsigned *v) { while (n-- > 0) gone(*v++, k); }
SET(glGenBuffers, glDeleteBuffers, 'b') SET(glGenTextures, glDeleteTextures, 't')
SET(glGenFramebuffers, glDeleteFramebuffers, 'f') SET(glGenRenderbuffers, glDeleteRenderbuffers, 'r')
SET(glGenVertexArrays, glDeleteVertexArrays, 'v') SET(glGenQueries, glDeleteQueries, 'q')
SET(glGenSamplers, glDeleteSamplers, 'm')
unsigned glCreateProgram(void) { programs++; return make('p'); }
unsigned glCreateShader(unsigned t) { (void)t; return make('s'); }
void glDeleteProgram(unsigned n) { gone(n, 'p'); }
void glDeleteShader(unsigned n) { gone(n, 's'); }
unsigned char glIsProgram(unsigned n) { return n < NAMES && obj[n].kind == 'p'; }
void glAttachShader(unsigned p, unsigned s) { obj[p].sh[obj[p].nsh++ & 3] = s; obj[s].held++; }
void glDetachShader(unsigned p, unsigned s)
{
	int i;

	for (i = 0; i < obj[p].nsh; i++)
		if (obj[p].sh[i] == (int)s) { obj[p].sh[i] = obj[p].sh[--obj[p].nsh]; obj[s].held--; drop(s); return; }
}
void glUseProgram(unsigned p)
{
	unsigned was = used;

	if (p) obj[p].held++;
	used = p;
	if (was) { obj[was].held--; drop(was); }
}
static void draw(void) { draws++; if (used) drawn_with++; }
void glDrawArrays(unsigned m, int f, int n) { (void)m; (void)f; (void)n; draw(); }
void glDrawElements(unsigned m, int n, unsigned t, const void *i) { (void)m; (void)n; (void)t; (void)i; draw(); }
void glDrawRangeElements(unsigned m, unsigned a, unsigned b, int n, unsigned t, const void *i) { (void)m; (void)a; (void)b; (void)n; (void)t; (void)i; draw(); }
#define ONE(name) void name(unsigned s, unsigned n, int *v) { (void)s; *v = n == 0x8B84 ? 0 : 1; }   /* no log; compiled, linked */
ONE(glGetShaderiv) ONE(glGetProgramiv)
void glGetShaderInfoLog(unsigned s, int m, int *l, char *t) { (void)s; if (l) *l = 0; if (m) *t = 0; }
void glGetProgramInfoLog(unsigned s, int m, int *l, char *t) { (void)s; if (l) *l = 0; if (m) *t = 0; }
int glGetUniformLocation(unsigned p, const char *n) { (void)p; (void)n; return 0; }
int glGetAttribLocation(unsigned p, const char *n) { (void)p; (void)n; return 0; }
unsigned glCheckFramebufferStatus(unsigned t) { (void)t; return 0x8CD5; }
unsigned glGetError(void) { return 0; }
const unsigned char *glGetString(unsigned n) { return (const unsigned char *)(n == 0x1F02 ? "OpenGL ES 3.1 stand-in" : n == 0x8B8C ? "OpenGL ES GLSL ES 3.10" : n == 0x1F01 ? "stand-in for Mali-G31 (Panfrost)" : "stand-in"); }
const unsigned char *glGetStringi(unsigned n, unsigned i) { (void)n; (void)i; return (const unsigned char *)""; }
void glGetIntegerv(unsigned n, int *v)
{
	switch (n) {
	case 0x821B: *v = 3; break;                  /* 3.1, no extension */
	case 0x821C: *v = 1; break;
	case 0x821D: *v = 0; break;
	case 0x0BA2: case 0x0C10: v[0] = v[1] = 0; v[2] = 640; v[3] = 480; break;
	case 0x0D33: *v = 4096; break;
	case 0x8872: case 0x8B4D: *v = 16; break;
	default: *v = 0;
	}
}
void glGetFloatv(unsigned n, float *v) { (void)n; *v = 1; }
static char mapped[1 << 24];
void *glMapBufferRange(unsigned t, long o, long n, unsigned a) { (void)t; (void)a; return n <= (long)sizeof mapped ? mapped + 0 * o : NULL; }
unsigned char glUnmapBuffer(unsigned t) { (void)t; return 1; }
void *glFenceSync(unsigned c, unsigned f) { (void)c; (void)f; return (void *)(uintptr_t)make('y'); }
void glDeleteSync(void *s) { gone((unsigned)(uintptr_t)s, 'y'); }
unsigned glClientWaitSync(void *s, unsigned f, uint64_t t) { (void)s; (void)f; (void)t; return 0x911A; }
/* Mupen64Plus-Next asks EGL for its functions and its extensions. As EGL
 * does, a name nobody has gets an answer too: one that does nothing. */
static uintptr_t nothing(void) { return 0; }
void *eglGetProcAddress(const char *n) { void *p = dlsym(RTLD_DEFAULT, n); return p ? p : (void *)nothing; }
void *eglGetDisplay(void *d) { (void)d; return (void *)1; }
unsigned eglInitialize(void *d, int *a, int *b) { (void)d; if (a) *a = 1; if (b) *b = 4; return 1; }
const char *eglQueryString(void *d, int n) { (void)d; (void)n; return ""; }
static int alive(void) { unsigned i; int n = 0; for (i = 1; i <= last; i++) n += obj[i].kind != 0; return n; }

/* ---- the frontend ---- */
static struct retro_hw_render_callback hw;
static struct { char key[96], value[96]; } opt[256];
static int nopt, frames, said;
static bool loud;

static retro_proc_address_t proc(const char *n) { return (retro_proc_address_t)eglGetProcAddress(n); }
static uintptr_t screen(void) { return 0; }
static void say(enum retro_log_level l, const char *f, ...)
{
	va_list a;

	if (!loud && (l < RETRO_LOG_ERROR || said++ > 5)) return;
	va_start(a, f); vprintf(f, a); va_end(a);
}
static bool environ_cb(unsigned c, void *d)
{
	int i;

	switch (c) {
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)d)->log = say; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return true;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)d = "/tmp"; return true;
	case RETRO_ENVIRONMENT_SET_HW_RENDER: {
		struct retro_hw_render_callback *h = d;

		if (h->context_type != RETRO_HW_CONTEXT_OPENGLES2 && h->context_type != RETRO_HW_CONTEXT_OPENGLES3 &&
		    h->context_type != RETRO_HW_CONTEXT_OPENGLES_VERSION) return false;
		h->get_proc_address = proc; h->get_current_framebuffer = screen; hw = *h;
		return true;
	}
	case RETRO_ENVIRONMENT_SET_VARIABLES: {     /* the first value of each is its default */
		const struct retro_variable *v = d;

		for (nopt = 0; v && v->key && nopt < 256; v++) {
			const char *s = strstr(v->value, "; ");

			if (!s) continue;
			snprintf(opt[nopt].key, sizeof opt[0].key, "%s", v->key);
			snprintf(opt[nopt].value, sizeof opt[0].value, "%.*s", (int)strcspn(s + 2, "|"), s + 2);
			nopt++;
		}
		return true;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = d;

		v->value = NULL;
		for (i = 0; i < nopt; i++) if (!strcmp(opt[i].key, v->key)) v->value = opt[i].value;
		return v->value != NULL;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)d = false; return true;
	default: return false;
	}
}
static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)w; (void)h; (void)p; if (d) frames++; }
static void sample(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t batch(const int16_t *d, size_t n) { (void)d; return n; }
static void poll_cb(void) { }
static int16_t state(unsigned p, unsigned d, unsigned i, unsigned n) { (void)p; (void)d; (void)i; (void)n; return 0; }

#define F(ret, name, ...) ret (*name)(__VA_ARGS__) = (ret (*)(__VA_ARGS__))dlsym(h, "retro_" #name); if (!name) { printf("no retro_" #name "\n"); return 2; }
static int play(const char *core, struct retro_game_info *g, int n)
{
	void *h = dlopen(core, RTLD_NOW | RTLD_LOCAL);
	Dl_info di;
	int i;

	if (!h) { puts(dlerror()); return 2; }
	F(void, set_environment, retro_environment_t) F(void, set_video_refresh, retro_video_refresh_t)
	F(void, set_audio_sample, retro_audio_sample_t) F(void, set_audio_sample_batch, retro_audio_sample_batch_t)
	F(void, set_input_poll, retro_input_poll_t) F(void, set_input_state, retro_input_state_t)
	F(void, init, void) F(void, deinit, void) F(void, run, void) F(void, unload_game, void)
	F(bool, load_game, const struct retro_game_info *) F(void, get_system_av_info, struct retro_system_av_info *)
	struct retro_system_av_info av;

	dladdr((void *)init, &di); base = di.dli_fbase;
	set_environment(environ_cb); set_video_refresh(video); set_audio_sample(sample); set_audio_sample_batch(batch);
	set_input_poll(poll_cb); set_input_state(state);
	init();
	if (!load_game(g)) { puts("the core refused the program"); return 2; }
	get_system_av_info(&av);
	hw.context_reset();
	for (i = 0; i < n; i++) run();
	unload_game();                  /* diatom_core_stop's order */
	if (hw.context_destroy) hw.context_destroy();
	deinit();
	glUseProgram(0);                /* the frontend draws with its own next */
	dlclose(h);
	return 0;
}

static void crash(int sig, siginfo_t *si, void *u)
{
	unsigned long pc = ((ucontext_t *)u)->uc_mcontext.pc, lr = ((ucontext_t *)u)->uc_mcontext.regs[30];

	(void)si;
	printf("signal %d at core+0x%lx, called from core+0x%lx: FAIL\n", sig, pc - (unsigned long)base, lr - (unsigned long)base);
	_exit(3);
}

static size_t left(int of, bool show)
{
	static struct { void *from; size_t n; int c; } by[4096];
	size_t sum = 0;
	int i, j, n = 0;

	for (i = 0; i < SLOTS; i++) {
		if (!slot[i].p || slot[i].p == (void *)1 || slot[i].start != of) continue;
		sum += slot[i].n;
		for (j = 0; j < n && by[j].from != slot[i].from; j++) ;
		if (j == n) { if (n == 4096) continue; by[n++] = (typeof(by[0])){ slot[i].from, 0, 0 }; }
		by[j].n += slot[i].n; by[j].c++;
	}
	while (show && n) {
		for (i = j = 0; i < n; i++) if (by[i].n > by[j].n) j = i;
		if (by[j].n < 16) break;
		printf("    %8zu bytes in %d, asked for at core+0x%lx\n", by[j].n, by[j].c, (long)((char *)by[j].from - base));
		by[j] = by[--n];
	}
	return sum;
}

int main(int c, char **v)
{
	int starts = c > 3 ? atoi(v[3]) : 5, pictures = c > 4 ? atoi(v[4]) : 60, bad = 0, i, k;
	size_t limit = c > 5 ? strtoul(v[5], 0, 0) : 4096;
	struct retro_game_info g = { 0 };
	FILE *f;

	if (c < 3 || !(f = fopen(v[2], "rb"))) { printf("usage: %s CORE ROM [starts] [pictures] [limit]\n", v[0]); return 2; }
	setvbuf(stdout, NULL, _IONBF, 0);
	sigaction(SIGSEGV, &(struct sigaction){ .sa_sigaction = crash, .sa_flags = SA_SIGINFO }, NULL);
	loud = getenv("LOUD") != NULL;
	g.path = v[2]; fseek(f, 0, SEEK_END); g.size = ftell(f); rewind(f);
	g.data = malloc(g.size);
	if (fread((void *)g.data, 1, g.size, f) != g.size) return 2;
	fclose(f);
	for (i = 1; i <= starts; i++) {
		int gl = alive(), l;
		size_t m;

		start = i; draws = drawn_with = programs = 0; frames = 0;
		if ((k = play(v[1], &g, pictures))) return k;
		m = left(i, false); l = alive() - gl;
		printf("  start %d: %d pictures, %u draws, %u of them with a program, %u programs; left behind: %zu bytes, %d GL objects%s\n",
		       i, frames, draws, drawn_with, programs, m, l, i <= 2 ? " (not judged)" : m > limit || l ? " FAIL" : " ok");
		if (i > 2 && (m > limit || l)) bad = 1;
		if (drawn_with < (unsigned)pictures / 4 || programs < 3) { printf("  start %d drew too little to say anything: FAIL\n", i); bad = 1; }
		if (i == starts) {
			unsigned j;

			left(i, true);
			for (k = 0; kinds[k]; k++) { l = 0; for (j = 1; j <= last; j++) l += obj[j].kind == kinds[k]; if (l) printf("    alive in GL, kind %c: %d\n", kinds[k], l); }
		}
	}
	return bad;
}
