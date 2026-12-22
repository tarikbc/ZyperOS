/* SPDX-License-Identifier: GPL-3.0-only */
/* Signatures and sums: an Ed25519 signature against a key of the system's,
 * and SHA-256. Apart from the release list, so that another program can check
 * what it is handed against the same keys without the list's reader. */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <openssl/evp.h>
#include <openssl/pem.h>

#include "update.h"

/* The words go to the log and to the status the player reads; the caller says
 * which file they are about */
static bool fail(char *err, size_t n, const char *fmt, const char *a)
{
	if (err && n) {
		char what[160];
		snprintf(what, sizeof what, fmt, a ? a : "");
		snprintf(err, n, "%s", what);
	}
	return false;
}

bool up_b64_sig(const char *in, unsigned char out[64])
{
	unsigned char buf[96];
	size_t n = strlen(in);
	int got;

	/* 64 bytes are 88 characters with two '=' of padding; EVP_DecodeBlock
	 * counts the padding as two zero bytes, which are dropped here */
	if (n != 88 || in[86] != '=' || in[87] != '=') return false;
	got = EVP_DecodeBlock(buf, (const unsigned char *)in, (int)n);
	if (got != 66) return false;
	memcpy(out, buf, 64);
	return true;
}

void up_sha256_hex(const unsigned char d[32], char out[UP_SHA_HEX + 1])
{
	static const char hx[] = "0123456789abcdef";
	int i;
	for (i = 0; i < 32; i++) {
		out[2 * i] = hx[d[i] >> 4];
		out[2 * i + 1] = hx[d[i] & 15];
	}
	out[UP_SHA_HEX] = 0;
}

static EVP_PKEY *read_key(const char *path)
{
	FILE *f = fopen(path, "r");
	EVP_PKEY *k;
	if (!f) return NULL;
	k = PEM_read_PUBKEY(f, NULL, NULL, NULL);
	fclose(f);
	if (k && EVP_PKEY_id(k) != EVP_PKEY_ED25519) { EVP_PKEY_free(k); k = NULL; }
	return k;
}

static bool key_id_of(EVP_PKEY *k, char out[17])
{
	unsigned char raw[32], d[32];
	size_t n = sizeof raw;
	unsigned int dn = 0;
	char hex[UP_SHA_HEX + 1];

	if (EVP_PKEY_get_raw_public_key(k, raw, &n) != 1 || n != 32) return false;
	if (EVP_Digest(raw, 32, d, &dn, EVP_sha256(), NULL) != 1) return false;
	up_sha256_hex(d, hex);
	memcpy(out, hex, 16);
	out[16] = 0;
	return true;
}

bool up_key_id(const char *pem_path, char out[17])
{
	EVP_PKEY *k = read_key(pem_path);
	bool ok = k && key_id_of(k, out);
	EVP_PKEY_free(k);
	return ok;
}

bool up_verify(const void *text, size_t len, const unsigned char sig[64], const char *keyid,
               const char *keys_dir, char *err, size_t errn)
{
	char path[512], id[17];
	EVP_PKEY *k;
	EVP_MD_CTX *ctx;
	bool ok;

	/* The key id is the file's own words and names a file here: nothing
	 * but a key id's 16 hex digits gets into the path */
	if (strspn(keyid, "0123456789abcdef") != 16 || keyid[16])
		return fail(err, errn, "the key id is not 16 hex digits", NULL);
	snprintf(path, sizeof path, "%s/%s.pem", keys_dir, keyid);
	k = read_key(path);
	if (!k) return fail(err, errn, "signed with key %s, which this system does not have", keyid);
	/* The file's name is only where to look: the key inside must be the one
	 * the signature line names */
	if (!key_id_of(k, id) || strcmp(id, keyid)) {
		EVP_PKEY_free(k);
		return fail(err, errn, "key file %s holds another key", keyid);
	}
	ctx = EVP_MD_CTX_new();
	ok = ctx && EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, k) == 1 &&
	     EVP_DigestVerify(ctx, sig, 64, text, len) == 1;
	EVP_MD_CTX_free(ctx);
	EVP_PKEY_free(k);
	if (!ok) return fail(err, errn, "the signature does not match", NULL);
	return true;
}

bool up_sha256_file(const char *path, char out[UP_SHA_HEX + 1], bool drop)
{
	unsigned char buf[1 << 16], d[32];
	unsigned int dn = 0;
	EVP_MD_CTX *ctx;
	ssize_t r;
	int fd = open(path, O_RDONLY);
	bool ok = false;

	if (fd < 0) return false;
#ifdef POSIX_FADV_DONTNEED
	if (drop) posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
#else
	(void)drop;
#endif
	ctx = EVP_MD_CTX_new();
	if (ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1) {
		while ((r = read(fd, buf, sizeof buf)) > 0)
			if (EVP_DigestUpdate(ctx, buf, (size_t)r) != 1) break;
		if (r == 0 && EVP_DigestFinal_ex(ctx, d, &dn) == 1) {
			up_sha256_hex(d, out);
			ok = true;
		}
	}
	EVP_MD_CTX_free(ctx);
	close(fd);
	return ok;
}
