/* SPDX-License-Identifier: GPL-3.0-only */
/* Private Network's parts that need no handheld (src/meshrule.h,
 * src/meshline.h), on this computer:
 *
 *   - when its program runs: no program, signed out, off, a game, no
 *     network, a Wi-Fi with the private network's own addresses, under 5%
 *     off the charger (4% waits, 5% runs), Getting hot, in that order;
 *   - the row's words for each, and the status bar's mark;
 *   - a status line read, and one that is cut, of another shape or too long;
 *   - a token as a copy brings it, and what is none;
 *   - which hosts the private network carries;
 *   - its interface, up through a lost Wi-Fi and a game, is no way to the
 *     internet, and is the one its program makes;
 *   - the log line of a File Transfer connection, and on Linux its numbers.
 *
 *   build-native/mesh-check */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "../src/i18n.h"
#include "../src/meshline.h"
#include "../src/meshrule.h"
#include "../src/meshseal.h"
#include "../src/meshspeed.h"
#include "../src/net.h"

static int fails;

#define OK(c, ...) do { if (!(c)) { fails++; printf("  FAIL %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

#define IP(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

static const mesh_facts GOOD = { .engine = true, .signed_in = true, .on = true, .network = true,
                                 .battery = 80, .lan_ip = IP(192, 168, 1, 42) };

static void runs(void)
{
	mesh_facts f = GOOD;

	OK(meshrule_run(&f) == MR_RUN, "a signed-in handheld on Wi-Fi does not run");
	/* each in turn on top of the ones after it: the order */
	f.hot = true;            OK(meshrule_run(&f) == MR_WAIT_HEAT, "hot");
	f.battery = 4;           OK(meshrule_run(&f) == MR_WAIT_BATTERY, "4%%");
	f.lan_ip = IP(100, 64, 0, 1); OK(meshrule_run(&f) == MR_CLASH, "clash");
	f.network = false;       OK(meshrule_run(&f) == MR_NO_NETWORK, "no network");
	f.in_game = true;        OK(meshrule_run(&f) == MR_GAME, "game");
	f.on = false;            OK(meshrule_run(&f) == MR_OFF, "off");
	f.signed_in = false;     OK(meshrule_run(&f) == MR_SIGNED_OUT, "signed out");
	f.engine = false;        OK(meshrule_run(&f) == MR_NO_ENGINE, "no engine");

	f = GOOD; f.battery = 5;                     OK(meshrule_run(&f) == MR_RUN, "5%% runs");
	f = GOOD; f.battery = 4; f.charging = true;  OK(meshrule_run(&f) == MR_RUN, "4%% on the charger runs");
	f = GOOD; f.battery = -1;                    OK(meshrule_run(&f) == MR_RUN, "an unknown battery runs");
}

/* The private network's interface stays up while its program is stopped */
static void online(void)
{
	struct sockaddr_in v4 = { .sin_family = AF_INET };
	struct sockaddr_in6 v6 = { .sin6_family = AF_INET6 };
	struct ifaddrs wlan = { .ifa_name = (char *)"wlan0", .ifa_flags = IFF_UP, .ifa_addr = (struct sockaddr *)&v4 };
	struct ifaddrs mesh = { .ifa_name = (char *)MESH_IF, .ifa_flags = IFF_UP, .ifa_addr = (struct sockaddr *)&v4 };
	struct ifaddrs lo = { .ifa_next = &mesh, .ifa_name = (char *)"lo", .ifa_flags = IFF_UP | IFF_LOOPBACK,
	                      .ifa_addr = (struct sockaddr *)&v4 };
	char text[8192] = "";
	FILE *f = fopen("meshnet/tunnel.rs", "r");

	OK(!net_way_up(NULL), "no interface");
	OK(!net_way_up(&lo), "the private network alone is no way out");
	mesh.ifa_next = &wlan;
	OK(net_way_up(&lo), "Wi-Fi beside the private network");
	wlan.ifa_addr = (struct sockaddr *)&v6;
	OK(!net_way_up(&lo), "Wi-Fi with no address yet");
	wlan.ifa_addr = NULL;
	OK(!net_way_up(&lo), "Wi-Fi with none at all");
	wlan.ifa_addr = (struct sockaddr *)&v4;
	wlan.ifa_flags = 0;
	OK(!net_way_up(&lo), "Wi-Fi that is down");

	if (f) {
		text[fread(text, 1, sizeof text - 1, f)] = '\0';
		fclose(f);
	}
	OK(strstr(text, "const NAME: &str = \"" MESH_IF "\";"), "meshnet/tunnel.rs makes another interface than " MESH_IF);
}

static void clashes(void)
{
	static const struct { uint32_t ip; bool clash; } T[] = {
		{ IP(100, 63, 255, 255), false }, { IP(100, 64, 0, 0), true }, { IP(100, 100, 1, 2), true },
		{ IP(100, 127, 255, 254), true }, { IP(100, 128, 0, 0), false }, { IP(10, 0, 0, 5), false }, { 0, false },
	};
	mesh_facts f = GOOD;

	for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
		f.lan_ip = T[i].ip;
		OK((meshrule_run(&f) == MR_CLASH) == T[i].clash, "%08x", T[i].ip);
	}
}

/* The status bar's mark: connected, on but not connected, and what waits for
 * the player; nothing where the bar says it already (no network), in a game,
 * off and signed out */
static void marks(void)
{
	static const struct { mesh_run r; mesh_state s; mesh_mark want; } M[] = {
		{ MR_NO_ENGINE, MS_UP, MM_NONE },    { MR_SIGNED_OUT, MS_NEED_TOKEN, MM_NONE },
		{ MR_OFF, MS_UP, MM_NONE },          { MR_NO_NETWORK, MS_UP, MM_NONE },
		{ MR_GAME, MS_UP, MM_NONE },         { MR_CLASH, MS_UP, MM_LOST },
		{ MR_WAIT_BATTERY, MS_UP, MM_WAIT }, { MR_WAIT_HEAT, MS_UP, MM_WAIT },
		{ MR_RUN, MS_JOINING, MM_WAIT },     { MR_RUN, MS_UP, MM_UP },
		{ MR_RUN, MS_NEED_TOKEN, MM_LOST },  { MR_RUN, MS_KNOWN_ONLY, MM_LOST },
		{ MR_RUN, MS_FAILED, MM_LOST },
	};
	mesh_status s = { 0 };
	size_t i;

	for (i = 0; i < sizeof M / sizeof M[0]; i++) {
		s.state = M[i].s;
		OK(meshrule_mark(M[i].r, &s) == M[i].want, "run %d state %d: mark %d", M[i].r, M[i].s, meshrule_mark(M[i].r, &s));
	}
}

static void words(void)
{
	static const struct { mesh_run r; mesh_state s; const char *want; } W[] = {
		{ MR_SIGNED_OUT, MS_NEED_TOKEN, "Sign in" },     { MR_OFF, MS_UP, "Off" },
		{ MR_NO_NETWORK, MS_UP, "Needs Wi-Fi" },         { MR_CLASH, MS_UP, "Needs another Wi-Fi" },
		{ MR_WAIT_BATTERY, MS_UP, "Battery low" },       { MR_WAIT_HEAT, MS_UP, "Cooling down" },
		{ MR_RUN, MS_NEED_TOKEN, "Sign in" },            { MR_RUN, MS_JOINING, "Connecting..." },
		{ MR_RUN, MS_UP, "Connected" },                  { MR_RUN, MS_KNOWN_ONLY, "Sign in again" },
		{ MR_RUN, MS_FAILED, "Could not connect" },      { MR_GAME, MS_UP, "Connecting..." },
	};
	mesh_status s = { 0 };
	char got[64];

	for (size_t i = 0; i < sizeof W / sizeof W[0]; i++) {
		s.state = W[i].s;
		meshrule_value(W[i].r, &s, got, sizeof got);
		OK(!strcmp(got, W[i].want), "%d/%d says \"%s\", not \"%s\"", W[i].r, W[i].s, got, W[i].want);
	}
}

#define UP "{\"state\":\"up\",\"why\":\"\",\"self\":{\"name\":\"pixel-2\",\"addr\":\"100.101.7.42\"},\"devices\":["
#define PC "{\"name\":\"den-pc\",\"addr\":\"100.88.14.3\",\"os\":\"macos\",\"online\":true,\"seen\":1797990000}"

static void lines(void)
{
	mesh_status s, was;
	static char big[MESH_DEVICES * 160 + 4096];
	size_t len;

	memset(&s, 0x5a, sizeof s);
	OK(meshline_read(UP PC "]}", &s), "a status");
	OK(s.state == MS_UP && s.why == MW_NONE && s.ndev == 1, "state %d why %d n %d", s.state, s.why, s.ndev);
	OK(!strcmp(s.name, "pixel-2") && !strcmp(s.addr, "100.101.7.42"), "self %s %s", s.name, s.addr);
	OK(!strcmp(s.dev[0].name, "den-pc") && !strcmp(s.dev[0].addr, "100.88.14.3") && !strcmp(s.dev[0].os, "macos") &&
	   s.dev[0].online && s.dev[0].seen == 1797990000, "the device");

	/* cut anywhere, or of another shape: the last one stays */
	was = s;
	for (len = 0; len < strlen(UP PC "]}"); len++) {
		char *cut = strndup(UP PC "]}", len);

		OK(!meshline_read(cut, &s) && !memcmp(&s, &was, sizeof s), "cut at %zu taken", len);
		free(cut);
	}
	static const char *const BAD[] = { "", "nonsense", "[]", "{}", "{\"state\":\"dancing\",\"why\":\"\"}", "{\"state\":7}",
	                                   "{\"state\":\"up\",\"why\":\"\",\"self\":[],\"devices\":{}}" };
	for (size_t i = 0; i < sizeof BAD / sizeof BAD[0]; i++)
		OK(!meshline_read(BAD[i], &s) && !memcmp(&s, &was, sizeof s), "\"%s\" taken", BAD[i]);

	static const struct { const char *state, *why; mesh_state s; mesh_why w; } WORDS[] = {
		{ "need_token", "token", MS_NEED_TOKEN, MW_TOKEN }, { "need_token", "removed", MS_NEED_TOKEN, MW_REMOVED },
		{ "joining", "offline", MS_JOINING, MW_OFFLINE },   { "known_only", "token", MS_KNOWN_ONLY, MW_TOKEN },
		{ "failed", "service", MS_FAILED, MW_SERVICE },     { "failed", "tunnel", MS_FAILED, MW_TUNNEL },
		{ "failed", "full", MS_FAILED, MW_FULL },           { "failed", "new-word", MS_FAILED, MW_SERVICE },
	};
	for (size_t i = 0; i < sizeof WORDS / sizeof WORDS[0]; i++) {
		snprintf(big, sizeof big, "{\"state\":\"%s\",\"why\":\"%s\",\"self\":{\"name\":\"\",\"addr\":\"\"},\"devices\":[]}",
		         WORDS[i].state, WORDS[i].why);
		OK(meshline_read(big, &s) && s.state == WORDS[i].s && s.why == WORDS[i].w && !s.ndev, "%s/%s", WORDS[i].state, WORDS[i].why);
	}

	/* more devices than the page keeps, and a name cut between letters */
	strcpy(big, UP);
	for (int i = 0; i < MESH_DEVICES + 6; i++) strcat(big, i ? "," PC : PC);
	strcat(big, "]}");
	OK(meshline_read(big, &s) && s.ndev == MESH_DEVICES, "%d devices kept", s.ndev);
	strcpy(big, UP "{\"name\":\"");
	for (int i = 0; i < 100; i++) strcat(big, "\xc3\xa9");
	strcat(big, "\",\"addr\":\"100.88.14.3\",\"os\":\"linux\",\"online\":false,\"seen\":0}]}");
	OK(meshline_read(big, &s), "a long name");
	len = strlen(s.dev[0].name);
	OK(len > 50 && len < sizeof s.dev[0].name && len % 2 == 0, "cut to %zu bytes", len);
	for (size_t i = 0; i < len; i += 2) OK(!memcmp(s.dev[0].name + i, "\xc3\xa9", 2), "a letter cut at %zu", i);
}

static void tokens(void)
{
	static const char T[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
	char in[256], out[MESH_TOKEN_LEN + 1];

	OK(meshrule_token(T, out, sizeof out) && !strcmp(out, T), "as it is");
	snprintf(in, sizeof in, "  \t%s\r\n", T);
	OK(meshrule_token(in, out, sizeof out) && !strcmp(out, T), "spaces and a line end round it");
	snprintf(in, sizeof in, "%.32s\n %s", T, T + 32);
	OK(meshrule_token(in, out, sizeof out) && !strcmp(out, T), "broken over two lines");
	snprintf(in, sizeof in, "%s", T);
	for (char *p = in; *p; p++) if (*p >= 'a') *p -= 32;
	OK(meshrule_token(in, out, sizeof out) && !strcmp(out, T), "capitals");

	snprintf(in, sizeof in, "%.63s", T);   OK(!meshrule_token(in, out, sizeof out) && !out[0], "63");
	snprintf(in, sizeof in, "%s0", T);     OK(!meshrule_token(in, out, sizeof out) && !out[0], "65");
	snprintf(in, sizeof in, "%.63sg", T);  OK(!meshrule_token(in, out, sizeof out) && !out[0], "a g");
	OK(!meshrule_token("", out, sizeof out) && !out[0], "nothing");
	OK(!meshrule_token("https://my.nordaccount.com/", out, sizeof out) && !out[0], "a link");
	OK(!meshrule_token(T, out, MESH_TOKEN_LEN) && !out[0], "no room");
}

static void carries(void)
{
	mesh_status s;

	OK(meshline_read(UP PC "]}", &s), "a status");
	OK(meshrule_carries(&s, true, "100.88.14.3"), "a device's address");
	/* The system's name server knows none of these names: another machine
	 * could answer to one */
	OK(!meshrule_carries(&s, true, "den-pc") && !meshrule_carries(&s, true, "den-pc.nord"), "a device's name");
	OK(!meshrule_carries(&s, true, "192.168.1.4"), "a home's address");
	OK(!meshrule_carries(&s, true, "100.99.0.1"), "an address of no device");
	OK(!meshrule_carries(&s, true, "100.88.14.30") && !meshrule_carries(&s, true, "100.88.14"), "one that only begins as a device's");
	OK(!meshrule_carries(&s, true, "") && !meshrule_carries(&s, true, NULL), "nothing");
	OK(!meshrule_carries(&s, false, "100.88.14.3"), "carried while down");
	s.dev[0].name[0] = s.dev[0].addr[0] = '\0';
	OK(!meshrule_carries(&s, true, ""), "a device with no address");
	s.state = MS_KNOWN_ONLY;
	snprintf(s.dev[0].addr, sizeof s.dev[0].addr, "100.88.14.3");
	OK(meshrule_carries(&s, true, "100.88.14.3"), "a known device after the sign-in ended");
	s.state = MS_JOINING;
	OK(!meshrule_carries(&s, true, "100.88.14.3"), "carried while joining");
}

/* The page's focus when the list changes under it: 0 is this handheld, and the
 * rest are the devices in the list's order */
static void stays(void)
{
	static mesh_status was, now;
	static const char *const ADDR[] = { "100.64.0.2", "100.64.0.3", "100.64.0.4" };

	for (was.ndev = 0; was.ndev < 3; was.ndev++)
		snprintf(was.dev[was.ndev].addr, sizeof was.dev[0].addr, "%s", ADDR[was.ndev]);
	OK(meshrule_stay(&was, &was, 0) == 0 && meshrule_stay(&was, &was, 2) == 2, "moved with nothing new");

	now = was;   /* one came in before it */
	memmove(&now.dev[1], &now.dev[0], 3 * sizeof now.dev[0]);
	snprintf(now.dev[0].addr, sizeof now.dev[0].addr, "100.64.0.9");
	now.ndev = 4;
	OK(meshrule_stay(&was, &now, 2) == 3, "not on its device: %d", meshrule_stay(&was, &now, 2));
	OK(meshrule_stay(&was, &now, 0) == 0, "not on this handheld");

	now = was;   /* one before it went */
	memmove(&now.dev[0], &now.dev[1], 2 * sizeof now.dev[0]);
	now.ndev = 2;
	OK(meshrule_stay(&was, &now, 3) == 2, "not on its device: %d", meshrule_stay(&was, &now, 3));
	/* itself went: the one now in its place, or the last */
	OK(meshrule_stay(&was, &now, 1) == 1, "its place: %d", meshrule_stay(&was, &now, 1));
	now = was;
	now.ndev = 2;
	OK(meshrule_stay(&was, &now, 3) == 2, "the last: %d", meshrule_stay(&was, &now, 3));

	now = was;   /* the same ones in another order, and another name */
	now.dev[0] = was.dev[2];
	now.dev[2] = was.dev[0];
	snprintf(now.dev[2].name, sizeof now.dev[2].name, "new-name");
	OK(meshrule_stay(&was, &now, 1) == 3, "not on its device: %d", meshrule_stay(&was, &now, 1));

	now.ndev = 0;
	OK(meshrule_stay(&was, &now, 3) == 0, "no devices: this handheld");
	now.ndev = 1;   /* two with no address are not one device */
	was.dev[1].addr[0] = now.dev[0].addr[0] = '\0';
	OK(meshrule_stay(&was, &now, 2) == 1, "no address");
}

/* A token from the code's own page, sealed with the code's key (src/meshseal.h):
 * the line below is Python's hmac's, so both ends are held to one other */
static void seals(void)
{
	static const char KEY[] = "Ab3_-xyzAb3_-xyzAb3_-0", TOKEN[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
	static const char SEALED[] = "1.00112233445566778899aabbccddeeff.29a8268189de04f6316f482c1c27911561fd157832e56a7a193370c01d36e4fb2ca48f41f5acb9796bda335ad10732e0e4ce8064ac6c726900939e5bd3bbd28c.2ef557c8ebefc76e46542fe3491829f80aa7d32bf1cd5039ff2fa9e4edf09774";
	char out[128], bad[sizeof SEALED];
	size_t i, opened = 0;

	OK(meshseal_is(SEALED) && !meshseal_is(TOKEN) && !meshseal_is(""), "what is sealed");
	OK(meshseal_open(KEY, SEALED, out, sizeof out) && !strcmp(out, TOKEN), "a sealed token: %s", out);
	OK(!meshseal_open("Ab3_-xyzAb3_-xyzAb3_-1", SEALED, out, sizeof out) && !out[0], "another code's key opened it");
	for (i = 0; i < strlen(SEALED); i++) {
		memcpy(bad, SEALED, sizeof bad);
		bad[i] = bad[i] == '4' ? '5' : '4';
		opened += meshseal_open(KEY, bad, out, sizeof out);
		memcpy(bad, SEALED, sizeof bad);
		bad[i] = '\0';
		opened += meshseal_open(KEY, bad, out, sizeof out);
	}
	OK(opened == 0, "%zu changed or cut ones opened", opened);
	OK(!meshseal_open(KEY, SEALED, out, 16), "one longer than its room");
	OK(!meshseal_open("", SEALED, out, sizeof out) && !meshseal_open(KEY, TOKEN, out, sizeof out), "no key, or no seal");
}

/* What a page posts, and what the handheld does with it */
static void pastes(void)
{
	static const char KEY[] = "Ab3_-xyzAb3_-xyzAb3_-0", OTHER[] = "Ab3_-xyzAb3_-xyzAb3_-1";
	static const char TOKEN[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
	static const char SEALED[] = "1.00112233445566778899aabbccddeeff.29a8268189de04f6316f482c1c27911561fd157832e56a7a193370c01d36e4fb2ca48f41f5acb9796bda335ad10732e0e4ce8064ac6c726900939e5bd3bbd28c.2ef557c8ebefc76e46542fe3491829f80aa7d32bf1cd5039ff2fa9e4edf09774";
	static const char HELLO[] = "1.ffeeddccbbaa99887766554433221100.9cddd8ebce.19811f50a92333d2e8640b6ce48cb70d7dc461be696202c4631f48d7022ffa3c";
	char out[MESH_TOKEN_LEN + 1];
	bool only = false;

	OK(meshseal_take(KEY, &only, TOKEN, out, sizeof out) == MT_TOKEN && !strcmp(out, TOKEN) && !only, "a typed address's token");
	OK(meshseal_take(KEY, &only, "hello", out, sizeof out) == MT_BAD && !out[0], "what is no token");
	OK(meshseal_take(OTHER, &only, SEALED, out, sizeof out) == MT_OLD && !out[0] && !only, "another code's page");
	OK(meshseal_take(KEY, &only, SEALED, out, sizeof out) == MT_TOKEN && !strcmp(out, TOKEN) && only, "a sealed one");
	only = false;
	OK(meshseal_take(KEY, &only, HELLO, out, sizeof out) == MT_HELLO && !out[0] && only, "the scanned page's hello");
	OK(meshseal_take(KEY, &only, TOKEN, out, sizeof out) == MT_OLD && !out[0], "an open one after the code was scanned");
	OK(meshseal_take(KEY, &only, SEALED, out, sizeof out) == MT_TOKEN, "the scanned page's own after it");
}

/* Where a sign-in goes from its wait */
static void turns(void)
{
	mesh_status s = { .state = MS_JOINING };

	OK(meshrule_turn(true, MR_RUN, &s) == MN_WAIT, "joining");
	s.state = MS_UP;
	OK(meshrule_turn(true, MR_RUN, &s) == MN_UP, "up");
	OK(meshrule_turn(true, MR_NO_NETWORK, &s) == MN_WAIT, "up by the last word of a network that is gone");
	/* The token ended before, and the new one is refused: the devices known
	 * stay, and the page says it */
	s.state = MS_KNOWN_ONLY; s.why = MW_TOKEN;
	OK(meshrule_turn(true, MR_RUN, &s) == MN_REFUSED, "a new token refused while known devices connect");
	s.state = MS_FAILED; s.why = MW_FULL;
	OK(meshrule_turn(true, MR_RUN, &s) == MN_FAILED, "failed");
	OK(meshrule_turn(false, MR_SIGNED_OUT, &s) == MN_ENDED, "signed out by it");
}

static void speed(void)
{
	meshspeed s = { .out = 353280, .in = 2048, .open_ms = 9400, .busy_ms = 3400, .rtt_us = 182400,
	                .least_us = 90600, .again = 12, .packets = 271, .packet = 1368 };
	char l[256];

	meshspeed_line(&s, true, l, sizeof l);
	OK(!strcmp(l, "mesh: File Transfer by the private network: 345 KB out in 3.4 s, 2 KB in, open 9.4 s, "
	              "round trip 182 ms (least 90), 12 of 271 packets sent again, 1368 bytes each"), "%s", l);
	meshspeed_line(&s, false, l, sizeof l);
	OK(strstr(l, "by the local network: 345 KB out"), "%s", l);
	/* a kernel that does not say how long it was busy, or the shortest trip */
	s.busy_ms = s.least_us = 0;
	meshspeed_line(&s, true, l, sizeof l);
	OK(strstr(l, "345 KB out, 2 KB in") && strstr(l, "round trip 182 ms, 12 of"), "%s", l);
	s.out = MESHSPEED_MIN - 1, s.in = 0;
	meshspeed_line(&s, true, l, sizeof l);
	OK(!l[0], "a small one is said: %s", l);
	s.in = MESHSPEED_MIN;
	meshspeed_line(&s, true, l, sizeof l);
	OK(l[0], "a file from the phone is not said");
}

/* On Linux, the kernel's own numbers for a connection made here */
static void speed_read(void)
{
#ifdef __linux__
	struct sockaddr_in at = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	socklen_t al = sizeof at;
	int l = socket(AF_INET, SOCK_STREAM, 0), c = socket(AF_INET, SOCK_STREAM, 0), s, i;
	static char buf[40000];
	size_t got = 0;
	meshspeed m = { 0 };

	OK(!bind(l, (struct sockaddr *)&at, sizeof at) && !listen(l, 1) && !getsockname(l, (struct sockaddr *)&at, &al) &&
	   !connect(c, (struct sockaddr *)&at, sizeof at), "no loopback");
	s = accept(l, NULL, NULL);
	OK(send(s, buf, sizeof buf, 0) == sizeof buf, "sent");
	while (got < sizeof buf && (i = (int)recv(c, buf, sizeof buf, 0)) > 0) got += (size_t)i;
	OK(meshspeed_read(s, &m), "no numbers");
	OK(m.out >= sizeof buf && m.out < sizeof buf + 2 && m.rtt_us && m.packet > 500 && m.packets, "out %llu rtt %u packet %u packets %u",
	   m.out, m.rtt_us, m.packet, m.packets);
	OK(meshspeed_read(c, &m) && m.in == sizeof buf, "in %llu", m.in);
	close(s), close(c), close(l);
#else
	printf("  skipped: the numbers of a real connection, they are Linux's (TCP_INFO)\n");
#endif
	{
		meshspeed none;

		OK(!meshspeed_read(-1, &none), "numbers for no socket");
	}
}

int main(void)
{
	pastes();
	turns();
	seals();
	runs();
	clashes();
	online();
	words();
	marks();
	lines();
	tokens();
	carries();
	stays();
	speed();
	speed_read();
	if (fails) {
		printf("mesh-check: %d failed\n", fails);
		return 1;
	}
	puts("ok: when Private Network runs, its words, its status lines, tokens, sealed ones, what it carries, the focus on its device, and how fast");
	return 0;
}
