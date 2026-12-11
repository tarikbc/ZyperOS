/* SPDX-License-Identifier: GPL-3.0-only */
/* Each handheld's own place on its USB cable's network (src/cableid.h), on
 * this computer:
 *
 *   - one serial always gives the same address, computer's address, MACs
 *     and name, whatever spaces or line end come with it, and the test
 *     serial gives the ones the shots and the docs show;
 *   - two serials give two blocks, two pairs of MACs and two names, also
 *     sixteen that differ only in the last digit (one batch's units);
 *   - every block is a /30 in 10.42.2.0 to 10.42.255.255, the handheld at
 *     its first address and the computer at its second, never 10.42.0.x
 *     (the old fixed address, NetworkManager's shared network) nor
 *     10.42.1.x (the hotspot's, src/captive.h); MACs locally administered,
 *     01 the handheld's and 02 the computer's;
 *   - the name is the device's id and four hex digits of the hash, and
 *     nothing made carries the serial: all of it comes from SHA-256 (FIPS
 *     180-4's vectors) of CABLEID_SALT and the serial, its bytes each used
 *     once, and none of the serial's own digits are in it;
 *   - the other end of a /30, and udhcpd's file for it;
 *   - with no serial, one random value made, kept on the card and in /run,
 *     the same at every ask after, two processes at once keeping one, and a
 *     card that could not take it given it the next time;
 *   - the built-in Wi-Fi's MAC address (cableid_wlan_mac, the TrimUI
 *     handhelds' XR829's): one serial always one address, two serials two
 *     (sixteen of one batch sixteen, and sixteen last two bytes, which end
 *     the Link Cable host's name), unicast and locally administered, from
 *     SHA-256 of its own prefix and the serial, so neither the serial nor
 *     the cable's values are in it;
 *   - and the boot helper (tools/cableid.c), which plastron's gadget
 *     scripts and the TrimUI handhelds' Wi-Fi script run, saying what the
 *     launcher's code says.
 *
 *   build-native/cableid-check BUILD_NATIVE_DIR */
#include "../src/cableid.h"
#include "../src/device/handhelds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures, checks;

#define CHECK(c, ...) do { \
	checks++; \
	if (!(c)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} \
} while (0)

static bool same(const cable_id *a, const cable_id *b)
{
	return !strcmp(a->addr, b->addr) && !strcmp(a->peer, b->peer) && !strcmp(a->dev_mac, b->dev_mac) &&
	       !strcmp(a->host_mac, b->host_mac) && !strcmp(a->name, b->name);
}

/* One block's rules: a /30 in 10.42.2-255, the handheld first, the computer
 * second; the MACs; the name's form */
static bool well_formed(const char *device, const cable_id *c)
{
	unsigned a, b, t, l, pa, pb, pt, pl, m[6], h[6];
	char tail[8];

	if (sscanf(c->addr, "%u.%u.%u.%u", &a, &b, &t, &l) != 4 ||
	    sscanf(c->peer, "%u.%u.%u.%u", &pa, &pb, &pt, &pl) != 4)
		return false;
	if (a != 10 || b != 42 || t < 2 || t > 255 || l % 4 != 1 || l > 253) return false;
	if (pa != a || pb != b || pt != t || pl != l + 1) return false;
	if (sscanf(c->dev_mac, "%2x:%2x:%2x:%2x:%2x:%2x", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 6 ||
	    sscanf(c->host_mac, "%2x:%2x:%2x:%2x:%2x:%2x", &h[0], &h[1], &h[2], &h[3], &h[4], &h[5]) != 6)
		return false;
	if (m[0] != 0x02 || h[0] != 0x02 || m[5] != 0x01 || h[5] != 0x02) return false;
	if (memcmp(m + 1, h + 1, 4 * sizeof m[0])) return false;
	if (strlen(c->dev_mac) != 17 || strlen(c->host_mac) != 17) return false;
	if (strncmp(c->name, device, strlen(device)) || c->name[strlen(device)] != '-') return false;
	snprintf(tail, sizeof tail, "%s", c->name + strlen(device) + 1);
	if (strlen(tail) != 4 || strspn(tail, "0123456789abcdef") != 4) return false;
	return true;
}

static void scheme(void)
{
	/* Every handheld in config/handhelds: a name is its id and the block */
#define ZY_NAME(id) #id,
	static const char *const devices[] = { ZY_HANDHELDS(ZY_NAME) };
#undef ZY_NAME
	cable_id a, b;
	char serial[32];
	int i, j, k;

	/* The test serial: the shots', desk mode's and the docs' handheld */
	CHECK(cableid_make("pixel2", CABLEID_TEST_SERIAL, &a), "the test serial makes nothing");
	CHECK(!strcmp(a.addr, "10.42.99.45") && !strcmp(a.peer, "10.42.99.46"),
	      "the test serial's block moved: %s and %s (the checks and the docs say 10.42.99.45)", a.addr, a.peer);
	CHECK(!strcmp(a.dev_mac, "02:e5:65:03:35:01") && !strcmp(a.host_mac, "02:e5:65:03:35:02"),
	      "the test serial's MACs moved: %s and %s", a.dev_mac, a.host_mac);
	CHECK(!strcmp(a.name, "pixel2-4f2a"), "the test serial's name is %s, not pixel2-4f2a", a.name);
	/* Another unit's, in the form U-Boot's serial# has on the RK3326 (the
	 * OTP's CPU id, sixteen hex digits) */
	CHECK(cableid_make("pixel2", "5a17e2c04d9b3f61", &b) && !strcmp(b.addr, "10.42.68.77") &&
	      !strcmp(b.name, "pixel2-90d9"), "the second serial gives %s %s", b.addr, b.name);

	/* The same serial, the same everything, its line end and spaces aside */
	for (i = 0; i < (int)(sizeof devices / sizeof devices[0]); i++) {
		static const char *const forms[] = { "5a17e2c04d9b3f61", "5a17e2c04d9b3f61\n", "  5a17e2c04d9b3f61 \n",
		                                     "5a17e2c04d9b3f61\r\n" };

		for (j = 0; j < 4; j++) {
			CHECK(cableid_make(devices[i], forms[0], &a) && cableid_make(devices[i], forms[j], &b) && same(&a, &b),
			      "%s: \"%s\" and its form %d differ", devices[i], forms[0], j);
		}
		CHECK(well_formed(devices[i], &a), "%s: %s %s %s %s %s is no block of the scheme", devices[i], a.addr,
		      a.peer, a.dev_mac, a.host_mac, a.name);
	}
	/* The model is in the name only: one unit is one block whatever it runs */
	CHECK(cableid_make("pixel2", "5a17e2c04d9b3f61", &a) && cableid_make("r36s", "5a17e2c04d9b3f61", &b) &&
	      !strcmp(a.addr, b.addr) && !strcmp(a.dev_mac, b.dev_mac) && strcmp(a.name, b.name),
	      "the device's id changed the block or left the name");

	/* Two serials, two of each: the second and the test one, and sixteen
	 * of one batch that differ in the last digit alone */
	CHECK(cableid_make("pixel2", "5a17e2c04d9b3f61", &a) && cableid_make("pixel2", CABLEID_TEST_SERIAL, &b) &&
	      strcmp(a.addr, b.addr) && strcmp(a.peer, b.peer) && strcmp(a.dev_mac, b.dev_mac) &&
	      strcmp(a.host_mac, b.host_mac) && strcmp(a.name, b.name),
	      "two serials gave a shared address, MAC or name");
	{
		cable_id batch[16];

		for (i = 0; i < 16; i++) {
			snprintf(serial, sizeof serial, "5a17e2c04d9b3f6%x", i);
			CHECK(cableid_make("pixel2", serial, &batch[i]) && well_formed("pixel2", &batch[i]), "%s", serial);
		}
		for (i = 0; i < 16; i++)
			for (j = i + 1; j < 16; j++) {
				CHECK(strcmp(batch[i].addr, batch[j].addr), "serials ...%x and ...%x share %s", i, j, batch[i].addr);
				CHECK(strcmp(batch[i].dev_mac, batch[j].dev_mac), "serials ...%x and ...%x share %s", i, j,
				      batch[i].dev_mac);
				CHECK(strcmp(batch[i].name, batch[j].name), "serials ...%x and ...%x share %s", i, j, batch[i].name);
			}
	}
	/* Many serials: every block well formed, and spread over the range
	 * (each third octet and each block of a /24 met) */
	{
		static unsigned char third[256], block[64];
		int met_t = 0, met_b = 0;

		for (k = 0; k < 200000; k++) {
			unsigned t, l;

			snprintf(serial, sizeof serial, "%016llx", (unsigned long long)k * 0x9e3779b97f4a7c15ull);
			if (!cableid_make(devices[k % 4], serial, &a) || !well_formed(devices[k % 4], &a)) {
				CHECK(false, "%s %s: %s %s %s", devices[k % 4], serial, a.addr, a.dev_mac, a.name);
				break;
			}
			sscanf(a.addr, "10.42.%u.%u", &t, &l);
			third[t] = 1;
			block[l / 4] = 1;
		}
		for (k = 0; k < 256; k++) met_t += third[k];
		for (k = 0; k < 64; k++) met_b += block[k];
		CHECK(met_t == 254 && !third[0] && !third[1], "%d third octets met (254 wanted, never 0 or 1)", met_t);
		CHECK(met_b == 64, "%d of a /24's 64 blocks met", met_b);
	}

	/* Any serial: one that is no hex, and a short one */
	CHECK(cableid_make("brick", "unit-x", &a) && well_formed("brick", &a), "a serial of words: %s", a.name);
	CHECK(cableid_make("smartpro", "abc", &a) && well_formed("smartpro", &a), "a short serial: %s", a.name);

	/* What is no device or no serial makes nothing, and says so */
	CHECK(!cableid_make("", "5a17e2c04d9b3f61", &a) && !a.addr[0], "an empty device id");
	CHECK(!cableid_make("Pixel2", "5a17e2c04d9b3f61", &a), "an upper case device id");
	CHECK(!cableid_make("pixel-2", "5a17e2c04d9b3f61", &a), "a dash in a device id");
	CHECK(!cableid_make("a23456789abcdef01", "5a17e2c04d9b3f61", &a), "a device id past 16");
	CHECK(cableid_make("a23456789abcdef0", "5a17e2c04d9b3f61", &a) && strlen(a.name) == 21, "a 16 letter id");
	CHECK(!cableid_make("pixel2", "", &a) && !cableid_make("pixel2", " \n", &a) && !cableid_make("pixel2", NULL, &a),
	      "an empty serial");
}

/* SHA-256 itself (FIPS 180-4's examples, and every way the last block
 * falls), then what cableid_make takes from it: the block from its first
 * eight bytes, the MACs from the next four, the name from the two after,
 * of CABLEID_SALT and the serial, never of the serial alone, and none of
 * the serial's own digits in what it makes */
static void hashed(void)
{
	static const struct { const char *text; int n; const char *hex; } v[] = {
		{ "", 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" },
		{ "abc", 0, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" },
		{ "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 0,
		  "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" },
		{ "a", 55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318" },
		{ "a", 56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a" },
		{ "a", 63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34" },
		{ "a", 64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb" },
		{ "a", 119, "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb" },
		{ "a", 120, "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c" },
		{ "a", 1000, "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3" },
	};
	static const char *const serials[] = { CABLEID_TEST_SERIAL, "5a17e2c04d9b3f61", "0000000012AB4F2A", "unit-x" };
	char text[1001], hex[65], want[64], msg[160];
	uint8_t d[32], bare[32];
	cable_id c;
	size_t i, k;

	for (i = 0; i < sizeof v / sizeof v[0]; i++) {
		size_t n = v[i].n ? (size_t)v[i].n : strlen(v[i].text);

		if (v[i].n) memset(text, v[i].text[0], n);
		else memcpy(text, v[i].text, n);
		cableid_sha256(text, n, d);
		for (k = 0; k < 32; k++) snprintf(hex + 2 * k, 3, "%02x", d[k]);
		CHECK(!strcmp(hex, v[i].hex), "SHA-256 of %zu bytes of \"%.8s\": %s, not %s", n, v[i].text, hex, v[i].hex);
	}
	for (i = 0; i < sizeof serials / sizeof serials[0]; i++) {
		unsigned long long h = 0;
		char tail[5];

		snprintf(msg, sizeof msg, "%s%s", CABLEID_SALT, serials[i]);
		cableid_sha256(msg, strlen(msg), d);
		cableid_sha256(serials[i], strlen(serials[i]), bare);
		CHECK(cableid_make("brick", serials[i], &c), "%s makes nothing", serials[i]);
		for (k = 0; k < 8; k++) h = h << 8 | d[k];
		snprintf(want, sizeof want, "10.42.%u.%u", (unsigned)(2 + h % 16256u / 64u), (unsigned)(h % 16256u % 64u * 4u + 1u));
		CHECK(!strcmp(c.addr, want), "%s: the block is %s, not the hash's %s", serials[i], c.addr, want);
		snprintf(want, sizeof want, "02:%02x:%02x:%02x:%02x:01", d[8], d[9], d[10], d[11]);
		CHECK(!strcmp(c.dev_mac, want), "%s: the MAC is %s, not the hash's %s", serials[i], c.dev_mac, want);
		snprintf(want, sizeof want, "brick-%02x%02x", d[12], d[13]);
		CHECK(!strcmp(c.name, want), "%s: the name is %s, not the hash's %s", serials[i], c.name, want);
		snprintf(want, sizeof want, "02:%02x:%02x:%02x:%02x:01", bare[8], bare[9], bare[10], bare[11]);
		CHECK(strcmp(c.dev_mac, want), "%s: the MAC is the serial's own hash, with no prefix", serials[i]);
		/* The serial's last four digits, which the Link Cable shows, are
		 * not the name's */
		if (strlen(serials[i]) >= 4) {
			for (k = 0; k < 4; k++) {
				char ch = serials[i][strlen(serials[i]) - 4 + k];

				tail[k] = (char)(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
			}
			tail[4] = '\0';
			CHECK(!strstr(c.name, tail), "%s: the name %s has the serial's last four", serials[i], c.name);
		}
	}
}

/* A MAC address as the XR829's driver takes it (macaddr=): six bytes in
 * lower case hex, unicast and locally administered */
static bool wlan_ok(const char *mac)
{
	unsigned m[6];
	int k;

	if (strlen(mac) != 17 || sscanf(mac, "%2x:%2x:%2x:%2x:%2x:%2x", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 6)
		return false;
	for (k = 0; k < 17; k++)
		if (k % 3 == 2 ? mac[k] != ':' : !strchr("0123456789abcdef", mac[k])) return false;
	return (m[0] & 0x03u) == 0x02u;
}

/* The built-in Wi-Fi's own address (cableid_wlan_mac): every TrimUI had the
 * one address the kernel's all-ones serial gave, and two of them could not
 * link. Now one serial, one address; two serials, two; its last two bytes,
 * which end the Link Cable host's name, apart for one batch's units */
static void wlan(void)
{
	static const char *const serials[] = { CABLEID_TEST_SERIAL, "5a17e2c04d9b3f61", "0000000012AB4F2A", "unit-x" };
	char a[18], b[18], batch[16][18], msg[160], want[18], small[17];
	uint8_t d[32];
	cable_id c;
	size_t i, j;

	/* The test serial's, pinned: what tools/cableid's comment shows */
	CHECK(cableid_wlan_mac(CABLEID_TEST_SERIAL, a, sizeof a) && !strcmp(a, "ba:c0:c5:75:fb:9c"),
	      "the test serial's Wi-Fi address moved: %s", a);
	/* U-Boot's serial# on the TrimUI handhelds, as on every sunxi: the
	 * SID's first word and a CRC-32 of the other three, sixteen hex digits */
	CHECK(cableid_wlan_mac("5a17e2c04d9b3f61", b, sizeof b) && !strcmp(b, "da:5d:15:d9:49:63"),
	      "the second serial's Wi-Fi address: %s", b);
	CHECK(strcmp(a, b), "two serials, one Wi-Fi address: %s", a);

	/* The same serial, the same address, its line end and spaces aside */
	CHECK(cableid_wlan_mac("5a17e2c04d9b3f61\n", a, sizeof a) && !strcmp(a, b), "a line end moved it: %s", a);
	CHECK(cableid_wlan_mac("  5a17e2c04d9b3f61 \r\n", a, sizeof a) && !strcmp(a, b), "spaces moved it: %s", a);

	/* Sixteen units of one batch, serials apart in the last digit alone:
	 * sixteen addresses, and sixteen last two bytes (the host's name) */
	for (i = 0; i < 16; i++) {
		char serial[32];

		snprintf(serial, sizeof serial, "5a17e2c04d9b3f6%zx", i);
		CHECK(cableid_wlan_mac(serial, batch[i], sizeof batch[i]) && wlan_ok(batch[i]), "%s: %s", serial, batch[i]);
	}
	for (i = 0; i < 16; i++)
		for (j = i + 1; j < 16; j++) {
			CHECK(strcmp(batch[i], batch[j]), "serials ...%zx and ...%zx share %s", i, j, batch[i]);
			CHECK(strcmp(batch[i] + 12, batch[j] + 12), "serials ...%zx and ...%zx: one host name's end, %s",
			      i, j, batch[i] + 12);
		}

	/* Every address the form the driver takes, and its bytes the hash's:
	 * of CABLEID_WLAN_SALT and the serial, not the cable's prefix, not the
	 * serial alone, so it is none of the cable's MACs */
	for (i = 0; i < sizeof serials / sizeof serials[0]; i++) {
		CHECK(cableid_wlan_mac(serials[i], a, sizeof a) && wlan_ok(a), "%s: %s is no address", serials[i], a);
		snprintf(msg, sizeof msg, "%s%s", CABLEID_WLAN_SALT, serials[i]);
		cableid_sha256(msg, strlen(msg), d);
		snprintf(want, sizeof want, "%02x:%02x:%02x:%02x:%02x:%02x", (d[0] & 0xfcu) | 0x02u, d[1], d[2], d[3],
		         d[4], d[5]);
		CHECK(!strcmp(a, want), "%s: %s, not the hash's %s", serials[i], a, want);
		CHECK(cableid_make("brick", serials[i], &c) && strncmp(a + 3, c.dev_mac + 3, 11) &&
		      strncmp(a + 3, c.host_mac + 3, 11), "%s: the Wi-Fi address %s is the cable's %s", serials[i], a,
		      c.dev_mac);
		cableid_sha256(serials[i], strlen(serials[i]), d);
		snprintf(want, sizeof want, "%02x:%02x:%02x:%02x:%02x:%02x", (d[0] & 0xfcu) | 0x02u, d[1], d[2], d[3],
		         d[4], d[5]);
		CHECK(strcmp(a, want), "%s: the Wi-Fi address is the serial's own hash, with no prefix", serials[i]);
	}

	/* No serial, or no room, makes none */
	CHECK(!cableid_wlan_mac("", a, sizeof a) && !a[0], "an empty serial gave %s", a);
	CHECK(!cableid_wlan_mac(" \n", a, sizeof a) && !cableid_wlan_mac(NULL, a, sizeof a), "a blank serial");
	CHECK(!cableid_wlan_mac(CABLEID_TEST_SERIAL, small, sizeof small) && !small[0], "a cut address was made");
}

static void other_end(void)
{
	char out[16], own[16], peer[16];

	CHECK(cableid_other_end("10.42.99.45", CABLEID_MASK, out, sizeof out) && !strcmp(out, "10.42.99.46"),
	      "the handheld's other end: %s", out);
	CHECK(cableid_other_end("10.42.99.46", CABLEID_MASK, out, sizeof out) && !strcmp(out, "10.42.99.45"),
	      "the computer's other end: %s", out);
	CHECK(!cableid_other_end("10.42.99.44", CABLEID_MASK, out, sizeof out) && !out[0], "a block's own address");
	CHECK(!cableid_other_end("10.42.99.47", CABLEID_MASK, out, sizeof out), "a block's broadcast");
	CHECK(!cableid_other_end("10.42.99.45", "255.255.255.0", out, sizeof out), "a /24 has no one other end");
	CHECK(!cableid_other_end("nonsense", CABLEID_MASK, out, sizeof out), "no address");
	/* The loopback is on a /8 everywhere: no other end there */
	CHECK(!cableid_if_peer("lo", own, sizeof own, peer, sizeof peer) &&
	      !cableid_if_peer("lo0", own, sizeof own, peer, sizeof peer) && !peer[0],
	      "the loopback read as a cable's network");
	CHECK(!cableid_if_peer("no-such-if", own, sizeof own, peer, sizeof peer), "an interface that is not there");
}

static void dhcpd_file(void)
{
	cable_id c;
	char conf[600], small[40];
	size_t n;

	cableid_make("pixel2", CABLEID_TEST_SERIAL, &c);
	n = cableid_udhcpd_conf(&c, CABLEID_UDHCPD_LEASES, conf, sizeof conf);
	CHECK(n > 0 && n == strlen(conf), "udhcpd's file not made");
	CHECK(strstr(conf, "\ninterface usb0\n") && strstr(conf, "\nstart 10.42.99.46\n") &&
	      strstr(conf, "\nend 10.42.99.46\n") && strstr(conf, "\nmax_leases 1\n") &&
	      strstr(conf, "\noption subnet 255.255.255.252\n") &&
	      strstr(conf, "\nlease_file " CABLEID_UDHCPD_LEASES "\n"),
	      "udhcpd's file does not give the computer the one address beside the handheld's:\n%s", conf);
	CHECK(!strstr(conf, "\noption router") && !strstr(conf, "\noption dns"), "udhcpd's file gives a route or DNS");
	CHECK(cableid_udhcpd_conf(&c, CABLEID_UDHCPD_LEASES, small, sizeof small) == 0, "a cut file was made");
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f) {
		fputs(text, f);
		fclose(f);
	}
}

static bool read_back(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");
	bool ok;

	if (n) out[0] = '\0';
	if (!f) return false;
	ok = fgets(out, (int)n, f) != NULL;
	fclose(f);
	out[strcspn(out, "\n")] = '\0';
	return ok;
}

static bool hex16(const char *s)
{
	return strlen(s) == 16 && strspn(s, "0123456789abcdef") == 16;
}

static void made_values(const char *tmp)
{
	char dt[300], card[300], run[300], got[32], again[32], kept[32];
	const char *keeps[2];
	int round;

	snprintf(dt, sizeof dt, "%s/serial-number", tmp);
	/* The card is there; its .userdata and the device's folder may not be
	 * yet on a new card */
	snprintf(card, sizeof card, "%s/card", tmp);
	mkdir(card, 0755);
	snprintf(card, sizeof card, "%s/card/.userdata/pixel2/" CABLEID_KEEP_NAME, tmp);
	snprintf(run, sizeof run, "%s/run-cable-id", tmp);
	keeps[0] = card;
	keeps[1] = run;

	/* The serial when the device tree has one: nothing kept */
	put(dt, "5a17e2c04d9b3f61");
	CHECK(cableid_serial(dt, keeps, 2, got, sizeof got) && !strcmp(got, "5a17e2c04d9b3f61"), "the serial: %s", got);
	CHECK(access(card, F_OK) != 0 && access(run, F_OK) != 0, "a serial kept a made value");
	/* A serial of zeros, as some boot loaders write, is none */
	put(dt, "0000000000000000\n");
	CHECK(cableid_serial(dt, keeps, 2, got, sizeof got) && hex16(got) && strcmp(got, "0000000000000000"),
	      "zeros taken for a serial: %s", got);
	CHECK(read_back(card, kept, sizeof kept) && !strcmp(kept, got), "not kept on the card: %s", kept);
	CHECK(read_back(run, kept, sizeof kept) && !strcmp(kept, got), "not kept in /run: %s", kept);
	CHECK(cableid_serial(dt, keeps, 2, again, sizeof again) && !strcmp(again, got), "a second ask: %s", again);
	unlink(dt);
	CHECK(cableid_serial(dt, keeps, 2, again, sizeof again) && !strcmp(again, got), "no device tree: %s", again);

	/* The card could not take it at boot: /run's, and the card given it */
	unlink(card);
	CHECK(cableid_serial(dt, keeps, 2, again, sizeof again) && !strcmp(again, got), "/run's not taken: %s", again);
	CHECK(read_back(card, kept, sizeof kept) && !strcmp(kept, got), "the card not given /run's: %s", kept);

	/* Something else in the card's file: never replaced, never taken */
	put(card, "not a value\n");
	unlink(run);
	CHECK(cableid_serial(dt, keeps, 2, got, sizeof got) && hex16(got), "garbage on the card: %s", got);
	CHECK(read_back(card, kept, sizeof kept) && !strcmp(kept, "not a value"), "the card's file replaced");
	CHECK(cableid_serial(dt, keeps, 2, again, sizeof again) && !strcmp(again, got), "garbage: two values");
	unlink(card);
	unlink(run);

	/* Two at once (the boot helper and the launcher, say): one value */
	for (round = 0; round < 25; round++) {
		int fds[2][2], k;
		pid_t pid[2];
		char a[32] = "", b[32] = "";

		unlink(card);
		unlink(run);
		for (k = 0; k < 2; k++) {
			if (pipe(fds[k]) != 0) return;
			if ((pid[k] = fork()) == 0) {
				char v[32] = "";

				close(fds[k][0]);
				if (cableid_serial(dt, keeps, 2, v, sizeof v) && write(fds[k][1], v, strlen(v)) < 0) { }
				_exit(0);
			}
			close(fds[k][1]);
		}
		for (k = 0; k < 2; k++) {
			char *into = k ? b : a;
			ssize_t r = read(fds[k][0], into, 31);

			into[r > 0 ? r : 0] = '\0';
			close(fds[k][0]);
			waitpid(pid[k], NULL, 0);
		}
		read_back(card, kept, sizeof kept);
		if (!hex16(a) || strcmp(a, b) || strcmp(a, kept)) {
			CHECK(false, "two at once, round %d: %s and %s, the card %s", round, a, b, kept);
			break;
		}
	}
	checks++;
}

/* The boot helper, as S40usbgadget and the Brick's usbgadget run it, says
 * what the launcher's plat_cable_id says, and writes udhcpd's file */
static void boot_helper(const char *bin, const char *tmp)
{
	char cmd[1200], line[160], dt[300], conf[300], text[600], want[600];
	char addr[160] = "", peer[160] = "", pfx[160] = "", dmac[160] = "", hmac[160] = "", name[160] = "";
	char wmac[160] = "", wwant[18] = "";
	cable_id c;
	FILE *p;
	int status;

	snprintf(dt, sizeof dt, "%s/helper-serial", tmp);
	snprintf(conf, sizeof conf, "%s/udhcpd-cable.conf", tmp);
	put(dt, CABLEID_TEST_SERIAL "\n");
	snprintf(cmd, sizeof cmd, "CABLEID_DT='%s' '%s/cableid' r36s '%s/card/.userdata/r36s' '%s'", dt, bin, tmp, conf);
	p = popen(cmd, "r");
	CHECK(p != NULL, "%s did not run", cmd);
	if (!p) return;
	while (fgets(line, sizeof line, p)) {
		line[strcspn(line, "\n")] = '\0';
		if (!strncmp(line, "CABLE_ADDR=", 11)) snprintf(addr, sizeof addr, "%s", line + 11);
		else if (!strncmp(line, "CABLE_PEER=", 11)) snprintf(peer, sizeof peer, "%s", line + 11);
		else if (!strncmp(line, "CABLE_PREFIX=", 13)) snprintf(pfx, sizeof pfx, "%s", line + 13);
		else if (!strncmp(line, "CABLE_DEV_MAC=", 14)) snprintf(dmac, sizeof dmac, "%s", line + 14);
		else if (!strncmp(line, "CABLE_HOST_MAC=", 15)) snprintf(hmac, sizeof hmac, "%s", line + 15);
		else if (!strncmp(line, "CABLE_NAME=", 11)) snprintf(name, sizeof name, "%s", line + 11);
		else if (!strncmp(line, "WLAN_MAC=", 9)) snprintf(wmac, sizeof wmac, "%s", line + 9);
		else CHECK(false, "the boot helper said \"%s\", no assignment the scripts know", line);
	}
	status = pclose(p);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0, "the boot helper failed (%d)", status);
	cableid_make("r36s", CABLEID_TEST_SERIAL, &c);
	CHECK(!strcmp(addr, c.addr) && !strcmp(peer, c.peer) && !strcmp(pfx, CABLEID_PREFIX) &&
	      !strcmp(dmac, c.dev_mac) && !strcmp(hmac, c.host_mac) && !strcmp(name, c.name),
	      "the boot helper's %s %s /%s %s %s %s is not the launcher's %s %s %s %s %s", addr, peer, pfx, dmac, hmac,
	      name, c.addr, c.peer, c.dev_mac, c.host_mac, c.name);
	cableid_wlan_mac(CABLEID_TEST_SERIAL, wwant, sizeof wwant);
	CHECK(wwant[0] && !strcmp(wmac, wwant), "the boot helper's Wi-Fi address '%s' is not cableid_wlan_mac's %s", wmac,
	      wwant);
	cableid_udhcpd_conf(&c, CABLEID_UDHCPD_LEASES, want, sizeof want);
	{
		FILE *f = fopen(conf, "r");
		size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;

		if (f) fclose(f);
		text[n] = '\0';
	}
	CHECK(!strcmp(text, want), "the boot helper's udhcpd file:\n%s\nis not the launcher's:\n%s", text, want);
	/* A usage error says nothing for eval */
	snprintf(cmd, sizeof cmd, "'%s/cableid' r36s 2>/dev/null", bin);
	p = popen(cmd, "r");
	CHECK(p && !fgets(line, sizeof line, p), "a usage error printed something for eval");
	if (p) {
		status = pclose(p);
		CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 2, "a usage error's exit: %d", status);
	}
}

int main(int argc, char **argv)
{
	char tmp[] = "/tmp/cableid-check.XXXXXX";
	char cmd[300];

	if (argc != 2) {
		fprintf(stderr, "usage: %s BUILD_NATIVE_DIR\n", argv[0]);
		return 2;
	}
	if (!mkdtemp(tmp)) {
		perror("mkdtemp");
		return 1;
	}
	scheme();
	hashed();
	wlan();
	other_end();
	dhcpd_file();
	made_values(tmp);
	boot_helper(argv[1], tmp);
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", tmp);
	if (system(cmd) != 0) { }
	if (failures) {
		fprintf(stderr, "check-cableid: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("check-cableid: %d checks passed (each handheld its own cable address, MACs and name, and Wi-Fi address)\n",
	       checks);
	return 0;
}
