/* SPDX-License-Identifier: GPL-3.0-only */
/* zyperos-update: System Update for the card's ZyperOS folder. See
 * docs/updates.md for the design; this header is the program's own pieces.
 *
 * The program runs beside the launcher, never inside it: a download can take
 * minutes and must go on while the player leaves the screen, and everything
 * that touches the network and the signature lives here, where it can be run
 * and tested on its own (tools/update-check.sh, over SSH on the device).
 *
 * What it trusts: the public keys in the system image (/etc/zyperos/
 * update-keys) and nothing else. The release list (the manifest) is signed
 * with Ed25519; every file it names is checked by SHA-256 against it, after
 * download and again after it is on the card. The installed folder's file
 * index (ZyperOS/.files) and the staging journal only save work; a lie in
 * either is caught by the final check. */
#ifndef ZYPEROS_UPDATE_H
#define ZYPEROS_UPDATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UP_FORMAT        2     /* the newest list this reads (1 or 2) */
#define UP_SHA_HEX       64
#define UP_MAX_MANIFEST  (8u << 20)
#define UP_MAX_FILES     20000
#define UP_MAX_PATH      400

/* A file of the new folder. method 'g' is one gzip member in the pack, 'r'
 * the bytes as they are. size and sha are the file's own, decoded. */
typedef struct {
	char sha[UP_SHA_HEX + 1];
	uint64_t size, offset, stored;
	char method;
	char *path;
} up_file;

/* A closed file a system links to and never carries (the Brick's GPU and
 * Wi-Fi files, ZyperOS's spec section 7): its name on the card, in closed/
 * on the boot partition (its sum's first 16 digits, a dash and a name of its
 * own, so other bytes are another name), its size and sum, and where it is
 * published. Only a system's list names them, from format 2 on. At most
 * 64 MiB each: the largest is the Smart Pro S's GPU library, ARM's
 * libmali.so.0.32.0, 47 MiB (plastron's board/smartpros/closed-files.txt);
 * it is downloaded into a file as it comes, never held in memory. */
#define UP_CLOSED_MAX   (64u << 20)
#define UP_MAX_CLOSED   64
typedef struct {
	char sha[UP_SHA_HEX + 1];
	uint64_t size;
	char name[128];
	char url[512];
} up_closed;

typedef struct {
	int format;             /* the first line's: 1, or 2 with closed lines */
	char kind[16];          /* "folder" (the card's ZyperOS) or "system" */
	char device[32], version[32], min_system[32];
	char pack[160];
	uint64_t pack_size;
	char pack_sha[UP_SHA_HEX + 1];
	up_file *files;
	int nfiles;
	char **dirs;            /* empty folders to make, relative like paths */
	int ndirs;
	up_closed *closed;      /* the system's closed files, by name */
	int nclosed;
	uint64_t total;         /* every file's size added up */
	char keyid[17];
	unsigned char sig[64];
	char *text;             /* the whole manifest as read */
	size_t text_len;
	size_t body_len;        /* the signed part: up to and including "end" */
} up_manifest;

/* Parse a manifest. On failure, err says why, in words for the log. */
bool up_manifest_parse(const char *text, size_t len, up_manifest *m, char *err, size_t errn);
/* The signature, against <keys_dir>/<keyid>.pem. */
bool up_manifest_verify(const up_manifest *m, const char *keys_dir, char *err, size_t errn);
void up_manifest_free(up_manifest *m);
/* A closed file's name on the card: its sum's first 16 digits, a dash, and
 * 1 to 100 of A-Z a-z 0-9 . _ + - (never "/", never a dot file) */
bool up_closed_name_ok(const char *name, const char *sha);
/* A relative path the manifest may name: no "..", no absolute path, no
 * backslash or control characters, no empty part. */
bool up_path_ok(const char *p);
/* The reserved top-level names in a ZyperOS folder, never in a manifest:
 * .files, .update, .ready, .trial, .staged. */
bool up_path_reserved(const char *p);
/* 0.10.0 > 0.9.2; 0.2.0-beta.1 < 0.2.0; 1.1.1-rc.10 > 1.1.1-rc.9 (a
 * suffix's parts compared as semver's are: numbers as numbers). Returns
 * <0, 0, >0. */
int up_version_cmp(const char *a, const char *b);

/* The update channel's pick (update/channel.c, docs/updates.md "Channels"):
 * from GitHub's release list (its JSON), the newest release candidate and
 * the newest stable release that carry `asset` (this device's list), by
 * tag; "" for none. Drafts, test cards (test/v...), kits and anything not
 * tagged v<a.b.c> or v<a.b.c>-rc.<n> are passed by. */
typedef struct {
	char rc[64], stable[64];
	int releases;           /* how many the list had */
} up_pick;
bool up_releases_pick(const char *json, size_t len, const char *asset, up_pick *out, char *err, size_t errn);
/* 1 a stable release's tag (v1.1.0), 2 a release candidate's (v1.1.1-rc.3),
 * 0 anything else */
int up_tag_kind(const char *tag);
/* The key id of a raw Ed25519 public key: the first 8 bytes of its SHA-256,
 * in hex. Used for the manifest's sign line and the key's file name. */
bool up_key_id(const char *pem_path, char out[17]);

/* SHA-256 of a whole file, in hex. With drop, the file's pages are dropped
 * from the cache first, so the bytes come off the card and not from memory. */
bool up_sha256_file(const char *path, char out[UP_SHA_HEX + 1], bool drop);
void up_sha256_hex(const unsigned char d[32], char out[UP_SHA_HEX + 1]);

/* The status file the launcher reads. */
typedef struct {
	const char *path;
	char state[24];
	char installed[32], version[32];
	uint64_t download, done, total;
	uint64_t size;          /* the new folder, every file */
	char kind[16];          /* "system" for a system update, else empty */
	char slot[4], other[32];/* the slot that runs, the other slot's version */
	char rb_folder[8];      /* Roll Back to the other slot's system, what becomes
	                         * of the ZyperOS folder: "back" (ZyperOS.prev, that
	                         * system's own, goes back with it), "stays" (this
	                         * one runs on it) or "refused" (no Roll Back) */
	int files_done, files_total;
	uint64_t need;          /* state space: the free room it needs, its margin in */
	char channel[8];        /* "test" on the Test channel, else empty */
	char source[8];         /* "drive": the folder ZyperOS Installer put on
	                         * the card over Flash Drive, else empty */
	char message[160];
	char not_installed[8];  /* state error that is not a download's: "failed"
	                         * once every file came, "test" for a test build
	                         * the Stable channel refuses. The screen's line */
} up_status;
void up_status_write(up_status *s);

/* The two system slots (update/slots.c, docs/updates.md layer 2) */
typedef struct { char slot[4], trial[8], try_[8], fell[4], a[32], b[32]; } up_bootstate;
bool up_slots_init(void);              /* true on a card with slots, booted by them */
char up_slot_running(void);            /* 'a' or 'b'; 0 when not booted by slots */
char up_slot_other(void);
bool up_slot_trial(void);              /* this start is a trial (zyperos.trial=1) */
bool up_slot_once(void);               /* this slot for one time (zyperos.once=1) */
const char *up_slot_part(char slot);   /* its root partition */
bool up_slot_size(char slot, uint64_t *out);  /* how many bytes it holds */
const char *up_boot_open(char *err, size_t errn);  /* the boot partition, mounted */
bool up_boot_fast_lz4(void);            /* U-Boot unpacks an LZ4 kernel at speed */
void up_boot_close(void);
bool up_bootstate_read(const char *dir, up_bootstate *b);
/* src/safemove.h's answers: SAFEMOVE_DONE (0), _NOT or _UNSYNCED */
int up_bootstate_write(const char *dir, const up_bootstate *b);
bool up_bootstate_overwrite(const char *dir, const up_bootstate *b);
/* `left`, the temporary of `name` in `dir` that a cut rename may have left,
 * out of the way before it is written: removed, or kept aside when it shares
 * `name`'s data. 0: `left` is free. -1: it is not to be written */
int up_clear_new(const char *dir, const char *left, const char *name);
const char *up_bootstate_version(const up_bootstate *b, char slot);
void up_bootstate_set_version(up_bootstate *b, char slot, const char *v);
bool up_slot_write(const char *src, const char *dev, uint64_t size, const char *sha,
                   void (*tick)(uint64_t done, uint64_t total), char *err, size_t errn);
#endif
