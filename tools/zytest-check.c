/* SPDX-License-Identifier: GPL-3.0-only */
/* The reader of a signed test file (boardtest/zytest.c): what it takes, what
 * it refuses and with which words, which handheld a file fits, and its
 * signature and script sum, with a key made for the run and thrown away.
 * A script from such a file runs as root, so damaged, cut and changed files
 * are read too, each in a buffer of its own size for the sanitizers.
 *
 *     make check-board-test
 *     build-native/zytest-check parse FILE         (a header alone)
 *     build-native/zytest-check verify FILE KEYS   (a whole signed file) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <openssl/evp.h>
#include <openssl/pem.h>

#include "../boardtest/zytest.h"
#include "../update/update.h"

static int fails;
static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

#define SCRIPT "#!/bin/sh\necho hi\n"
#define SIGLEN 88

static const char *const HEAD =
	"zyperos-script 1\n"
	"kind test\n"
	"item 220\n"
	"id 220-lights-1\n"
	"name Which Light Is Which\n"
	"says It turns 5 lights on, one at a time, and asks what you see.\n"
	"handheld r36s\n"
	"board R36S clone: R36 Ultra\n"
	"version 1.1.3 1.2.0\n"
	"ends 2027-01-20\n"
	"limit 300\n"
	"script %s %zu\n"
	"end 12\n";

static EVP_PKEY *key;
static char keyid[17], good[4096];
static size_t goodlen;

static void sha_hex(const void *d, size_t n, char out[65])
{
	unsigned char md[32];
	EVP_Digest(d, n, md, NULL, EVP_sha256(), NULL);
	up_sha256_hex(md, out);
}

/* The whole file: the header as update-key.sh signs one, then the script */
static void make_good(void)
{
	char sha[65], b64[100];
	unsigned char sig[64];
	size_t n = sizeof sig, body;
	EVP_MD_CTX *ctx = EVP_MD_CTX_new();

	sha_hex(SCRIPT, strlen(SCRIPT), sha);
	body = (size_t)snprintf(good, sizeof good, HEAD, sha, strlen(SCRIPT));
	if (EVP_DigestSignInit(ctx, NULL, NULL, NULL, key) != 1 ||
	    EVP_DigestSign(ctx, sig, &n, (unsigned char *)good, body) != 1) exit(2);
	EVP_MD_CTX_free(ctx);
	EVP_EncodeBlock((unsigned char *)b64, sig, 64);
	goodlen = body + (size_t)snprintf(good + body, sizeof good - body, "sign %s %s\n%s", keyid, b64, SCRIPT);
}

static void make_key(const char *dir)
{
	unsigned char raw[32];
	size_t n = sizeof raw;
	char hex[65], path[600];
	FILE *f;

	key = EVP_PKEY_Q_keygen(NULL, NULL, "ED25519");
	if (!key || EVP_PKEY_get_raw_public_key(key, raw, &n) != 1) exit(2);
	sha_hex(raw, n, hex);
	memcpy(keyid, hex, 16);
	snprintf(path, sizeof path, "%s/%s.pem", dir, keyid);
	if (!(f = fopen(path, "w")) || PEM_write_PUBKEY(f, key) != 1) exit(2);
	fclose(f);
}

/* In a buffer of exactly its size, so a read past the end is caught */
static bool parse_n(const char *d, size_t n, zt_header *h, char *err)
{
	char *c = malloc(n ? n : 1);
	bool ok;
	memcpy(c, d, n);
	err[0] = 0;
	ok = zt_parse(c, n, h, err, 200);
	free(c);
	return ok;
}

/* GOOD with the first `from` as `to`; returns the length */
static size_t edit(char *out, size_t cap, const char *from, const char *to)
{
	const char *at = strstr(good, from);
	if (!at) { printf("  FAIL the check's own edit: %s\n", from); exit(2); }
	return (size_t)snprintf(out, cap, "%.*s%s%s", (int)(at - good), good, to, at + strlen(from));
}

static void refused_n(const char *d, size_t n, const char *names, const char *what)
{
	zt_header h;
	char err[200];
	bool ok = parse_n(d, n, &h, err);
	bool good_words = !strncmp(err, "test: ", 6) && strstr(err, names);
	ck(!ok && good_words, what);
	if (ok || !good_words) printf("       got: %s\n", ok ? "(accepted)" : err);
}

static void refused(const char *from, const char *to, const char *names, const char *what)
{
	static char b[40000];
	refused_n(b, edit(b, sizeof b, from, to), names, what);
}

static void taken(const char *from, const char *to, const char *what)
{
	char b[8192], err[200];
	zt_header h;
	size_t n = edit(b, sizeof b, from, to);
	bool ok = parse_n(b, n, &h, err);
	ck(ok, what);
	if (!ok) printf("       got: %s\n", err);
}

static zt_fit fit(const zt_header *h, const char *handheld, const char *board, const char *version, int today)
{
	zt_here here = { handheld, board, version, today };
	return zt_fits(h, &here);
}

#define ULTRA "R36S clone: R36 Ultra 2024"

static void check_header(void)
{
	zt_header h;
	char err[200], sha[65];
	bool ok = parse_n(good, goodlen, &h, err);

	ck(ok, "a good file is read");
	if (!ok) printf("       got: %s\n", err);
	ck(h.kind == ZT_TEST && h.item == 220 && h.limit == 300 && h.ends == 20270120 && h.nboard == 1,
	   "its kind, item, limit, end date and one board");
	ck(!strcmp(h.id, "220-lights-1") && !strcmp(h.name, "Which Light Is Which") &&
	   !strcmp(h.says, "It turns 5 lights on, one at a time, and asks what you see.") && h.nhandheld == 1 &&
	   !strcmp(h.handheld[0], "r36s") && !strcmp(h.board[0], "R36S clone: R36 Ultra") &&
	   !strcmp(h.vmin, "1.1.3") && !strcmp(h.vmax, "1.2.0"), "its words, handheld, board and versions");
	sha_hex(SCRIPT, strlen(SCRIPT), sha);
	ck(!strcmp(h.sha, sha) && h.size == strlen(SCRIPT) && !strcmp(h.keyid, keyid), "its sum, size and key id");
	ck(h.header_len == goodlen - strlen(SCRIPT) && h.body_len == (size_t)(strstr(good, "sign ") - good),
	   "where the signed part ends and the script starts");

	refused("zyperos-script 1", "zyperos-update 1", "line 1", "another first line is refused");
	refused("zyperos-script 1", "zyperos-script 2", "line 1", "another format is refused");
	refused("limit 300\n", "limit 300\nsandbox yes\n", "line 12", "an unknown keyword is refused");
	refused("item 220\n", "item 220\nitem 220\n", "line 4", "item twice is refused");
	refused("handheld r36s\n", "", "handheld", "no handheld is refused");
	refused("limit 300", "limit 901", "line 11", "limit 901 is refused");
	refused("limit 300", "limit 0", "line 11", "limit 0 is refused");
	refused("ends 2027-01-20", "ends 2027-02-30", "line 10", "30 February is refused");
	refused("end 12", "end 11", "line 13", "a wrong line count is refused");
	refused("id 220-lights-1", "id ../x", "line 4", "an id with a path in it is refused");
	refused("kind test\n", "kind test\r\n", "line 2", "a CR is refused");
	refused("Which Light", "Which\tLight", "line 5", "a tab in the name is refused");
	{
		char b[8192];
		size_t n = goodlen;
		memcpy(b, good, n);
		*strstr(b, "Light Is") = 0;
		refused_n(b, n, "line 5", "a NUL is refused");
	}
	{
		static char big[20000];
		memset(big, 0, sizeof big);
		strcpy(big, "limit 300\n");
		while (strlen(big) < ZT_HEADER_MAX) strcat(big, "changes one-more-setting-of-many-to-fill-the-header on\n");
		refused("limit 300\n", big, "16 KB", "a header over 16 KB is refused");
		memset(big, 'a', sizeof big - 1);
		refused_n(big, sizeof big - 1, "16 KB", "16 KB with no line's end is refused");
	}
	{
		char sz[32];
		snprintf(sz, sizeof sz, " %zu\nend", strlen(SCRIPT));
		refused(sz, " 262145\nend", "line 12", "a script of 262145 bytes is refused");
		refused(sz, " 0\nend", "line 12", "an empty script is refused");
		taken(sz, " 262144\nend", "a script of 256 KB is taken");
	}
	{
		/* With the count right, so the line itself is what is refused */
		char b[4096];
		size_t n = edit(b, sizeof b, "limit 300\n", "limit 300\nchanges light-rest blue\n");
		memcpy(strstr(b, "end 12\n"), "end 13\n", 7);
		refused_n(b, n, "line 12", "changes in a test is refused");
		n = edit(b, sizeof b, "limit 300\n", "limit 300\nat-start\n");
		memcpy(strstr(b, "end 12\n"), "end 13\n", 7);
		refused_n(b, n, "line 12", "at-start in a test is refused");
	}

	refused_n("", 0, "line 1", "an empty file is refused");
	refused("item 220", "item 0", "line 3", "item 0 is refused");
	refused("item 220", "item 100000", "line 3", "item 100000 is refused");
	refused("item 220", "item +22", "line 3", "a sign before a number is refused");
	refused("item 220", "item 0220", "line 3", "a leading zero is refused");
	refused("item 220", "item 99999999999999999999", "line 3", "a number too long is refused");
	refused("item 220", "item  220", "line 3", "two spaces are refused");
	refused("item 220", "item 220 ", "line 3", "a space at the end is refused");
	refused("kind test", "kind tool", "line 2", "another kind is refused");
	refused("kind test\n", "", "kind", "no kind is refused");
	refused("item 220\n", "", "item", "no item is refused");
	refused("id 220-lights-1\n", "", "id", "no id is refused");
	refused("name Which Light Is Which\n", "", "name", "no name is refused");
	refused("says It turns 5 lights on, one at a time, and asks what you see.\n", "", "says", "no says is refused");
	refused("version 1.1.3 1.2.0\n", "", "version", "no version is refused");
	refused("ends 2027-01-20\n", "", "ends", "no end date is refused");
	refused("limit 300\n", "", "limit", "no limit is refused");
	refused("kind test\n", "kind test\n\n", "line 3", "an empty line is refused");
	refused("220-lights-1", "a234567890a234567890a234567890a234567890b", "line 4", "an id of 41 is refused");
	refused("Which Light Is Which", "a234567890a234567890a234567890a234567890b", "line 5", "a name of 41 bytes is refused");
	taken("Which Light Is Which", "Que Luz \xc3\xa9 Qual", "a name in UTF-8 is taken");
	refused("Which Light", "Which \xff Light", "line 5", "a byte that is no UTF-8 is refused");
	refused("Which Light", "Which \xc0\xaf Light", "line 5", "an overlong form is refused");
	refused("Which Light", "Which \xed\xa0\x80 Light", "line 5", "a surrogate is refused");
	refused("Which Light", "Which \xc2\x9b Light", "line 5", "a C1 control is refused");
	refused("Which Light", "Which \x1b[2J Light", "line 5", "an escape is refused");
	refused("handheld r36s", "handheld ../r36s", "line 7", "a handheld with a path in it is refused");
	refused("handheld r36s", "handheld a234567890b23456", "line 7", "a handheld of 16 is refused");
	{
		char many[2000] = "";
		int i;
		for (i = 0; i <= ZT_LIST_MAX; i++) strcat(many, "handheld r36s\n");
		refused("handheld r36s\n", many, "line 23", "a 17th handheld is refused");
		many[0] = 0;
		for (i = 0; i <= ZT_LIST_MAX; i++) strcat(many, "board x\n");
		refused("board R36S clone: R36 Ultra\n", many, "line 24", "a 17th board is refused");
	}
	refused("version 1.1.3 1.2.0", "version 1.1.3", "line 9", "one version alone is refused");
	refused("version 1.1.3 1.2.0", "version 1.2.0 1.1.3", "line 9", "a last version before the first is refused");
	refused("version 1.1.3 1.2.0", "version 1.1.3 1.2-5", "line 9", "a version of two numbers is refused");
	refused("version 1.1.3 1.2.0", "version 1 1.2.0", "line 9", "a version of one number is refused");
	refused("version 1.1.3 1.2.0", "version 1.1.3 x", "line 9", "a version that is no number is refused");
	refused("version 1.1.3 1.2.0", "version -1 1.2.0", "line 9", "a negative version is refused");
	refused("2027-01-20", "2027-1-20", "line 10", "a date in another shape is refused");
	refused("2027-01-20", "2027-13-01", "line 10", "month 13 is refused");
	refused("2027-01-20", "2100-02-29", "line 10", "29 February 2100 is refused");
	taken("2027-01-20", "2028-02-29", "29 February 2028 is taken");
	taken("limit 300", "limit 900", "limit 900 is taken");
	{
		char b[4096];
		size_t n = edit(b, sizeof b, " ", " ");
		char *s = strstr(b, "\nscript ") + 8;
		*s = 'A';
		refused_n(b, n, "line 12", "a sum in capitals is refused");
		n = edit(b, sizeof b, " ", " ");
		b[strstr(b, "sign ") - b + 5] = 'G';
		refused_n(b, n, "line 14", "a key id that is no hex is refused");
		refused_n(good, h.body_len, "sign", "no sign line is refused");
		refused_n(good, h.header_len - 1, "line 14", "a sign line cut short is refused");
		refused("sign ", "limit 300\nsign ", "line 14", "a line between end and sign is refused");
		refused("==\n#!", "== x\n#!", "line 14", "a word after the signature is refused");
	}

	/* A fix is read (and then not run): its own two lines, in any place */
	{
		char b[4096], err2[200];
		zt_header f;
		size_t n = edit(b, sizeof b, "kind test\n", "changes light-rest blue\nchanges other on\nat-start\nkind fix\n");
		char *e = strstr(b, "end 12\n");
		memcpy(e, "end 15\n", 7);
		ck(parse_n(b, n, &f, err2) && f.kind == ZT_FIX && fit(&f, "r36s", ULTRA, "1.1.3", 20261222) == ZT_IS_FIX,
		   "a fix is read and is ZT_IS_FIX");
		ck(fit(&f, "pixel2", ULTRA, "1.1.3", 20261222) == ZT_OTHER_HANDHELD, "a fix for another handheld says that");
	}
	refused("kind test\n", "kind fix\nat-start\nat-start\n", "line 4", "at-start twice is refused");
	refused("kind test\n", "kind fix\nat-start yes\n", "line 3", "at-start with a value is refused");
	refused("kind test\n", "kind fix\nchanges light-rest\n", "line 3", "changes with no value is refused");

	ck(fit(&h, "r36s", ULTRA, "1.1.3", 20261222) == ZT_FITS, "fits its handheld, board and version");
	ck(fit(&h, "pixel2", ULTRA, "1.1.3", 20261222) == ZT_OTHER_HANDHELD, "another handheld");
	ck(fit(&h, "r36s", "R36S clone: K36", "1.1.3", 20261222) == ZT_OTHER_HANDHELD, "another board");
	ck(fit(&h, "r36s", ULTRA, "1.1.2", 20261222) == ZT_OLD_ZYPEROS, "an older ZyperOS");
	ck(fit(&h, "r36s", ULTRA, "1.1.3-rc.1", 20261222) == ZT_OLD_ZYPEROS, "a candidate of the first version is older");
	ck(fit(&h, "r36s", ULTRA, "1.2.0", 20261222) == ZT_FITS, "the last version fits");
	{
		/* From 0.0.0, which a version of nothing would compare equal to */
		zt_header z = h;
		strcpy(z.vmin, "0.0.0");
		ck(fit(&z, "r36s", ULTRA, NULL, 20261222) == ZT_OLD_ZYPEROS &&
		   fit(&z, "r36s", ULTRA, "", 20261222) == ZT_OLD_ZYPEROS, "a version not known is older than any");
	}
	ck(fit(&h, "r36s", ULTRA, "1.2.1", 20261222) == ZT_NEW_ZYPEROS, "a newer ZyperOS");
	ck(fit(&h, "r36s", ULTRA, "1.1.3", 20270120) == ZT_FITS, "the end date itself fits");
	ck(fit(&h, "r36s", ULTRA, "1.1.3", 20270121) == ZT_ENDED, "the day after it has ended");
	ck(fit(&h, "r36s", ULTRA, "1.1.3", 0) == ZT_FITS, "a clock not known ends nothing");
	{
		char b[4096], err2[200];
		zt_header a;
		size_t n = edit(b, sizeof b, "board R36S clone: R36 Ultra\n", "");
		memcpy(strstr(b, "end 12\n"), "end 11\n", 7);
		ck(parse_n(b, n, &a, err2) && a.nboard == 0 && fit(&a, "r36s", "R36S clone: K36", "1.1.3", 0) == ZT_FITS,
		   "no board line fits every board of its handheld");
	}
}

static void check_apart(void)
{
	static const char list[] =
		"zyperos-update 1\ndevice pixel2\nversion 0.2.0\npack a.zpk 4 "
		"0000000000000000000000000000000000000000000000000000000000000000\n"
		"file 0000000000000000000000000000000000000000000000000000000000000000 4 0 4 r a\nend 1\n";
	char l[1024], err[200];
	up_manifest m;
	zt_header h;
	const char *sign = strstr(good, "sign ");
	size_t n = (size_t)snprintf(l, sizeof l, "%s%.*s\n", list, (int)(6 + 16 + SIGLEN), sign);

	ck(up_manifest_parse(l, n, &m, err, sizeof err), "the update list of this check is one");
	up_manifest_free(&m);
	ck(!up_manifest_parse(good, (size_t)(strstr(good, "#!") - good), &m, err, sizeof err), "a test file is no update list");
	up_manifest_free(&m);
	ck(!parse_n(l, n, &h, err) && strstr(err, "line 1"), "an update list is no test file");
}

static void check_signed(const char *keys, const char *tmp)
{
	zt_header h, x;
	char err[200] = "", b[4096], path[600];
	FILE *f;

	if (!zt_parse(good, goodlen, &h, err, sizeof err)) { ck(false, "a good file for the signature"); return; }
	ck(zt_verify(good, &h, keys, err, sizeof err), "its signature holds");
	memcpy(b, good, goodlen);
	b[strstr(b, "Which") - b] = 'w';
	ck(!zt_verify(b, &h, keys, err, sizeof err) && !strcmp(err, "test: the signature does not match"),
	   "a changed header is refused");
	ck(!zt_verify(good, &h, tmp, err, sizeof err) && !strncmp(err, "test: signed with key ", 22),
	   "a key this system does not have is refused");

	ck(zt_script_ok(good, goodlen, &h), "its script is the one");
	memcpy(b, good, goodlen);
	b[goodlen - 2] ^= 1;
	ck(!zt_script_ok(b, goodlen, &h), "a changed script is refused");
	ck(!zt_script_ok(good, goodlen - 1, &h), "a script cut short is refused");
	memcpy(b, good, goodlen);
	b[goodlen] = '\n';
	ck(!zt_script_ok(b, goodlen + 1, &h), "a byte after the script is refused");
	ck(!zt_script_ok(good, h.header_len - 1, &h), "a file that ends in its header is refused");
	ck(!zt_parse("x\n", 2, &x, err, sizeof err) && !zt_script_ok(good, 0, &x) &&
	   !zt_verify(good, &x, keys, err, sizeof err), "a header that was not read passes nothing");

	/* The key id names a file: nothing but 16 hex digits makes one. A good
	 * key beside the folder shows that it is not opened */
	snprintf(path, sizeof path, "%s/outside.pem", tmp);
	if (!(f = fopen(path, "w")) || PEM_write_PUBKEY(f, key) != 1) exit(2);
	fclose(f);
	ck(!up_verify(good, h.body_len, h.sig, "../outside", keys, err, sizeof err) && strstr(err, "key id"),
	   "up_verify opens nothing for a key id with a path in it");
	{
		static const char *const bad[] = { "", "0123456789abcde", "0123456789abcdef0", "0123456789ABCDEF" };
		size_t i;
		bool all = true;
		for (i = 0; i < sizeof bad / sizeof *bad; i++)
			all &= !up_verify(good, h.body_len, h.sig, bad[i], keys, err, sizeof err) && strstr(err, "key id") != NULL;
		ck(all, "nor for a short, long or capital one");
	}
	ck(!up_verify(b, 4, h.sig, keyid, keys, err, sizeof err) && !strcmp(err, "the signature does not match"),
	   "up_verify's words name no file");
	{
		up_manifest m;
		memset(&m, 0, sizeof m);
		m.text = good;
		m.body_len = 4;
		memcpy(m.keyid, keyid, 17);
		ck(!up_manifest_verify(&m, keys, err, sizeof err) && !strcmp(err, "manifest: the signature does not match"),
		   "the update list's words are as before");
	}
	unlink(path);
}

/* Every cut of a good file, and every byte of its header changed: none may
 * crash the reader, and none may pass as the signed file */
static void check_damaged(const char *keys)
{
	static const unsigned char vals[] = { 0, '\t', '\n', '\r', ' ', '-', '.', '/', '0', '9', 'a', 'z', '=', 0x7f, 0x80, 0xc2, 0xe2, 0xf4, 0xff };
	zt_header h, g;
	char err[200], b[4096];
	size_t i, k, n;
	bool cut = true, changed = true;

	if (!zt_parse(good, goodlen, &g, err, sizeof err)) { ck(false, "a good file to damage"); return; }
	for (n = 0; n < goodlen; n++) {
		char *c = malloc(n ? n : 1);
		memcpy(c, good, n);
		if (zt_parse(c, n, &h, err, sizeof err))
			cut &= n >= g.header_len && !zt_script_ok(c, n, &h);
		else cut &= n < g.header_len;
		free(c);
	}
	ck(cut, "cut at any byte: the header is refused, or the script is");
	for (i = 0; i < g.header_len; i++)
		for (k = 0; k < sizeof vals; k++) {
			if ((unsigned char)good[i] == vals[k]) continue;
			memcpy(b, good, goodlen);
			b[i] = (char)vals[k];
			if (parse_n(b, goodlen, &h, err) && zt_verify(b, &h, keys, err, sizeof err)) {
				/* Only an unsigned byte can be read as before: the
				 * sign line's, where base64 has more than one spelling */
				changed &= i >= g.body_len && !memcmp(h.sig, g.sig, 64) && !strcmp(h.keyid, g.keyid);
			}
		}
	ck(changed, "a changed byte of the signed part never passes");
}

/* tools/board-test.sh and its check: the file at path as the handheld reads
 * it, its header only (keys NULL), or also its signature by a key in keys and
 * its script */
static int read_file(const char *path, const char *keys)
{
	static char data[ZT_HEADER_MAX + ZT_SCRIPT_MAX + 1];
	zt_header h;
	char err[200];
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) { printf("test: %s cannot be read\n", path); return 1; }
	n = fread(data, 1, sizeof data, f);
	fclose(f);
	if (!zt_parse(data, n, &h, err, sizeof err) || (keys && !zt_verify(data, &h, keys, err, sizeof err))) {
		puts(err);
		return 1;
	}
	if (keys && !zt_script_ok(data, n, &h)) {
		puts("test: the script is not the one the header names");
		return 1;
	}
	puts("zytest: ok");
	return 0;
}

int main(int argc, char **argv)
{
	char tmp[] = "/tmp/zytest.XXXXXX", keys[64], path[600];

	if (argc == 3 && !strcmp(argv[1], "parse")) return read_file(argv[2], NULL);
	if (argc == 4 && !strcmp(argv[1], "verify")) return read_file(argv[2], argv[3]);
	if (argc != 1) return 2;
	printf("check-board-test:\n");
	if (!mkdtemp(tmp)) return 2;
	snprintf(keys, sizeof keys, "%s/keys", tmp);
	if (mkdir(keys, 0700)) return 2;
	make_key(keys);
	make_good();
	check_header();
	check_apart();
	check_signed(keys, tmp);
	check_damaged(keys);
	snprintf(path, sizeof path, "%s/%s.pem", keys, keyid);
	unlink(path);
	rmdir(keys);
	rmdir(tmp);
	EVP_PKEY_free(key);
	if (fails) printf("check-board-test: %d failed\n", fails);
	return fails != 0;
}
