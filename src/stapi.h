/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_STAPI_H
#define ZYPEROS_STAPI_H

/* Syncthing's REST API on this handheld (https://docs.syncthing.net/dev/
 * rest.html): one HTTP/1.0 request at a time to 127.0.0.1, with the API key
 * the launcher gave it (X-API-Key), answered and closed. Syncthing's own
 * web page is on the same address, which nothing but this handheld reaches.
 * A request never waits long: Syncthing answers on the loopback in
 * milliseconds, and nothing asked here holds (the events are asked with
 * timeout=0); STAPI_WAIT_MS bounds a process that stopped answering.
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

/* A path a request may carry: printable, no space, no control byte, no
 * fragment (#), starting with "/rest/". stapi_req refuses any other. */
bool stapi_path_ok(const char *path);

/* `in` as a query's or a path's part: every byte but letters, digits and
 * - _ . ~ percent-encoded (%26 for &), so a game's or a device's name never
 * changes the request; false when it does not fit */
bool stapi_enc(const char *in, char *out, size_t n);

/* The same, for an answer that is only its status: 200 OK and the like true */
bool stapi_do(const stapi *s, const char *method, const char *path, const char *body);

#endif
