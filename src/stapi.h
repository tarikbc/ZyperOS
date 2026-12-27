/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_STAPI_H
#define ZYPEROS_STAPI_H

/* Syncthing's REST API on this handheld (https://docs.syncthing.net/dev/
 * rest.html): one HTTP/1.0 request at a time to 127.0.0.1, with the API key
 * the launcher gave it (X-API-Key), answered and closed. Syncthing's own
 * web page is on the same address, which nothing but this handheld reaches.
 * A request never waits long: Syncthing answers on the loopback in
 * milliseconds; STAPI_WAIT_MS bounds a process that stopped answering. The
 * one that waits is the events' (stapi_wait), on a thread of its own.
 *
 * POSIX sockets only, no SDL: tools/sync-e2e.py runs it against a stand-in. */

#include <stdbool.h>
#include <stddef.h>

#define STAPI_WAIT_MS 2000

typedef struct {
	int port;            /* the GUI's, on 127.0.0.1 */
	char key[48];        /* the API key */
} stapi;

/* `method` `path` with `body` (JSON, or NULL), its answer's status into
 * `status` (-1 when nothing answered) and its body, NUL-ended, as a buffer
 * the caller frees (NULL with none) */
char *stapi_req(const stapi *s, const char *method, const char *path, const char *body, int *status);

/* A GET Syncthing answers only once it has something to say: its events,
 * asked with timeout=N (seconds), answered as the first one comes or with
 * none after N. `wait_ms` is how long its answer may be waited for, past
 * N; the request is the one asked so, and never holds anything but its own
 * thread. */
char *stapi_wait(const stapi *s, const char *path, int wait_ms, int *status);

/* A path a request may carry: printable, no space, no control byte, no
 * fragment (#), starting with "/rest/". stapi_req refuses any other. */
bool stapi_path_ok(const char *path);

/* `in` as a query's or a path's part: every byte but letters, digits and
 * - _ . ~ percent-encoded (%26 for &), so a game's or a device's name never
 * changes the request; false when it does not fit */
bool stapi_enc(const char *in, char *out, size_t n);

/* The same, for an answer that is only its status: 200 OK and the like true */
bool stapi_do(const stapi *s, const char *method, const char *path, const char *body);

/* The same with no body, its answer waited for only until `stop` says so
 * (asked before each look, 10 ms apart, from the thread that waits): for a
 * request that Syncthing goes on with whether its answer is read or not.
 * True for one sent and given up; false for one that never went. */
bool stapi_do_until(const stapi *s, const char *method, const char *path, bool (*stop)(void));

#endif
