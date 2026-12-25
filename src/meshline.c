/* SPDX-License-Identifier: GPL-3.0-only */
/* A private network's status line (src/meshline.h) */
#include <string.h>

#include "meshline.h"
#include "rajson.h"

/* Whether the whole line is there: every bracket closed, the last one at its
 * end. The scanner reads what it finds, and half a status is none. */
static bool whole(const char *s)
{
	int depth = 0;
	bool str = false;

	for (; *s; s++) {
		if (str) {
			if (*s == '\\' && s[1]) s++;
			else if (*s == '"') str = false;
		} else if (*s == '"') {
			str = true;
		} else if (*s == '{' || *s == '[') {
			depth++;
		} else if (*s == '}' || *s == ']') {
			if (--depth == 0) return !s[1 + strspn(s + 1, " \r\n")];
			if (depth < 0) return false;
		}
	}
	return false;
}

/* A string that fits is whole; one cut to fit ends between two letters */
static bool text(jsv obj, const char *name, char *out, size_t n)
{
	jsv v;
	size_t len, i;

	if (!js_member(obj, name, &v) || !js_str(v, out, n)) return false;
	len = strlen(out);
	for (i = len; i && ((unsigned char)out[i - 1] & 0xC0) == 0x80; i--) { }
	if (i) {
		unsigned char c = (unsigned char)out[i - 1];
		size_t want = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;

		if (len - (i - 1) < want) out[i - 1] = '\0';
	}
	return true;
}

static int word(const char *s, const char *const *words, int n)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(s, words[i])) return i;
	return -1;
}

bool meshline_read(const char *line, mesh_status *out)
{
	/* In the enums' order; the words are meshnet/proto.rs's */
	static const char *const STATE[] = { "need_token", "joining", "up", "known_only", "failed" };
	static const char *const WHY[] = { "", "token", "offline", "service", "tunnel", "full", "removed" };
	mesh_status s;
	char w[32];
	jsv root, self, devices, it = { 0 }, d;
	int i;

	if (!whole(line)) return false;
	memset(&s, 0, sizeof s);
	root = js_root(line, strlen(line));
	if (!text(root, "state", w, sizeof w) || (i = word(w, STATE, 5)) < 0) return false;
	s.state = (mesh_state)i;
	if (!text(root, "why", w, sizeof w)) return false;
	i = word(w, WHY, 7);
	s.why = i < 0 ? MW_SERVICE : (mesh_why)i;
	if (!js_member(root, "self", &self) || !text(self, "name", s.name, sizeof s.name) ||
	    !text(self, "addr", s.addr, sizeof s.addr) || !js_member(root, "devices", &devices))
		return false;
	while (s.ndev < MESH_DEVICES && js_next(devices, &it, &d)) {
		mesh_device *dev = &s.dev[s.ndev];
		jsv v;

		if (!text(d, "name", dev->name, sizeof dev->name) || !text(d, "addr", dev->addr, sizeof dev->addr) ||
		    !text(d, "os", dev->os, sizeof dev->os))
			return false;
		dev->online = js_member(d, "online", &v) && js_is_true(v);
		dev->seen = js_member(d, "seen", &v) ? js_int(v) : 0;
		s.ndev++;
	}
	*out = s;
	return true;
}
