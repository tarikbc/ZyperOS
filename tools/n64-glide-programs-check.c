/* What Glide64 leaves in the GL driver when a Nintendo 64 game ends: the
 * core's own glitch64_combiner.c, included below, against a stand-in for its
 * GL functions that keeps count of the programs and shaders alive, with GL's
 * rule that a shader lives on while a program holds it
 * (mk/n64-glide-programs-check.sh).
 *
 * Three games of PROGRAMS shader programs each. After each one nothing may be
 * left: Diatom's own GL context shares them, and stays between games. */
#include "glide2gl/src/Glitch64/glitch64_combiner.c"

#define PROGRAMS 20
#define MAX 4096

retro_log_printf_t log_cb;
int width, height, tex_width[2], tex_height[2], tex_exactWidth[2], tex_exactHeight[2];
float lambda;
int three_point_filter[2];

/* A name's kind, whether it was deleted, and how many hold it (a program its
 * shaders, the context the program in use) */
static struct { char kind; int deleted, held, sh[2], nsh; } obj[MAX];
static GLuint last, used;

static void drop(GLuint n)
{
	int i;

	if (!obj[n].kind || !obj[n].deleted || obj[n].held) return;
	obj[n].kind = 0;
	for (i = 0; i < obj[n].nsh; i++) { obj[obj[n].sh[i]].held--; drop(obj[n].sh[i]); }
}

static int alive(char kind)
{
	int i, n = 0;

	for (i = 1; i < MAX; i++) n += obj[i].kind == kind;
	return n;
}

static GLuint make(char kind) { obj[++last].kind = kind; return last; }

GLuint rglCreateProgram(void) { return make('p'); }
GLuint rglCreateShader(GLenum t) { (void)t; return make('s'); }
void rglAttachShader(GLuint p, GLuint s) { obj[p].sh[obj[p].nsh++] = s; obj[s].held++; }
void rglDeleteShader(GLuint s) { obj[s].deleted = 1; drop(s); }
void rglDeleteProgram(GLuint p) { obj[p].deleted = 1; drop(p); }
GLboolean rglIsProgram(GLuint p) { return obj[p].kind == 'p'; }
void rglUseProgram(GLuint p)
{
	GLuint was = used;

	if (p) obj[p].held++;
	used = p;
	if (was) { obj[was].held--; drop(was); }
}
void rglGetShaderiv(GLuint s, GLenum n, GLint *v) { (void)s; (void)n; *v = 1; }
void rglGetProgramiv(GLuint s, GLenum n, GLint *v) { (void)s; (void)n; *v = 1; }
void rglGetShaderInfoLog(GLuint s, GLsizei m, GLsizei *l, GLchar *t) { (void)s; (void)m; (void)l; (void)t; }
void rglGetProgramInfoLog(GLuint s, GLsizei m, GLsizei *l, GLchar *t) { (void)s; (void)m; (void)l; (void)t; }
void rglShaderSource(GLuint s, GLsizei c, const GLchar **t, const GLint *l) { (void)s; (void)c; (void)t; (void)l; }
void rglCompileShader(GLuint s) { (void)s; }
void rglLinkProgram(GLuint p) { (void)p; }
void rglBindAttribLocation(GLuint p, GLuint i, const GLchar *n) { (void)p; (void)i; (void)n; }
GLint rglGetUniformLocation(GLuint p, const GLchar *n) { (void)p; (void)n; return 0; }
void rglUniform1f(GLint l, GLfloat a) { (void)l; (void)a; }
void rglUniform1i(GLint l, GLint a) { (void)l; (void)a; }
void rglUniform3f(GLint l, GLfloat a, GLfloat b, GLfloat c) { (void)l; (void)a; (void)b; (void)c; }
void rglUniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { (void)l; (void)a; (void)b; (void)c; (void)d; }
void rglBlendFuncSeparate(GLenum a, GLenum b, GLenum c, GLenum d) { (void)a; (void)b; (void)c; (void)d; }
void rglEnable(GLenum c) { (void)c; }

int main(void)
{
	int g, i, bad = 0;

	for (g = 1; g <= 3; g++) {
		init_combiner();
		for (i = 1; i < PROGRAMS; i++) {
			color_combiner_key = i;   /* another combine mode: a program of its own */
			compile_shader();
		}
		printf("  game %d: %d programs and %d shaders in use, ", g, alive('p'), alive('s'));
		if (alive('p') != PROGRAMS) { printf("FAIL not the %d it was to make\n", PROGRAMS); return 1; }
		free_combiners();
		rglUseProgram(0);   /* the frontend draws with its own next */
		printf("%d and %d after it: %s\n", alive('p'), alive('s'), alive('p') + alive('s') ? "FAIL" : "ok");
		if (alive('p') + alive('s')) { bad = 1; memset(obj, 0, sizeof obj); last = 0; }
	}
	return bad;
}
