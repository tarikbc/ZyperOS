/* SPDX-License-Identifier: GPL-3.0-only */
/* Two isolated libretro processes. Let each radio run one frame at a
 * time. Only emulated wireless packets travel on the link. Check the
 * receiving ARM7's own memory before and after both players change keys.
 * check ROM interpreter|jit [associate]
 * check ROM interpreter|jit PARENT FOLDER FOLDER: address.s, with the seat of
 * the wireless parent and each seat's system folder, whose last twelve
 * characters are the address in its firmware. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include "libretro.h"

extern bool retro_zypernet_radio(int, unsigned);
extern bool retro_zypernet_radio_alive(void);

static unsigned seat, tick, pictures, polls, samples;
static bool interp, associate;
static unsigned parent;
static const char *folder[2];   /* address.s */
static unsigned ticks = 24;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "DS seat %u tick %u line %d: %s\n", seat, tick, __LINE__, #x); exit(1); } } while (0)

static bool env(unsigned cmd, void *data)
{
	CHECK(cmd != RETRO_ENVIRONMENT_SHUTDOWN);
	if (cmd == RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY && folder[seat]) {
		*(const char **)data = folder[seat];
		return true;
	}
	if (cmd == RETRO_ENVIRONMENT_GET_VARIABLE) {
		struct retro_variable *v = data;
		if (!strcmp(v->key, "dsperate_jit")) {
			v->value = interp ? "disabled" : "enabled";
			return true;
		}
	}
	return cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT || cmd == RETRO_ENVIRONMENT_SET_VARIABLES ||
	       cmd == RETRO_ENVIRONMENT_SET_MEMORY_MAPS;
}

static void pad_poll(void) { polls++; }
static unsigned key(void) { return 1 + ((seat ^ parent) ^ (!associate && tick >= 12)); }
static int16_t button(unsigned port, unsigned device, unsigned index, unsigned id)
{
	return !port && device == RETRO_DEVICE_JOYPAD && !index &&
	       id == (key() == 1 ? RETRO_DEVICE_ID_JOYPAD_A : RETRO_DEVICE_ID_JOYPAD_B);
}
static size_t audio(const int16_t *p, size_t n)
{
	CHECK(p && n <= 4096);
	samples += (unsigned)n;
	return n;
}
static void video(const void *p, unsigned w, unsigned h, size_t pitch)
{
	CHECK(w == 256 && h == 384 && pitch == 1024);
	if (p) pictures++;   /* NULL: this frame still waits for the other console */
}

static void address(unsigned of, uint8_t mac[6])
{
	const char *hex = folder[of] + strlen(folder[of]) - 12;
	for (int i = 0; i < 6; i++) CHECK(sscanf(hex + 2 * i, "%2hhx", &mac[i]) == 1);
}

/* Each game finds the address that its firmware has. A game that looks for
 * others knows the one that holds it by that one's own address. The holder
 * has another one for whoever joins if both firmwares have the same. */
static void addresses(const uint8_t *ram, const uint8_t *save)
{
	uint8_t own[6], other[6], seen[6];

	address(seat, own);
	address(!seat, other);
	memcpy(seen, other, 6);
	if (seat == parent && !memcmp(own, other, 6)) memcpy(seen + 3, "\x5a\x4e\x01", 3);
	printf("DS seat %u, which %s: %02x%02x%02x sees %02x%02x%02x, save %u\n", seat, seat == parent ? "holds the game" : "joins",
	       ram[0x13], ram[0x14], ram[0x15], ram[0x1b], ram[0x1c], ram[0x1d], ram[0x26]);
	CHECK(!memcmp(ram + 0x10, own, 6));
	CHECK(!memcmp(ram + 0x18, seen, 6));
	CHECK(!memcmp(ram + 0x20, seat == parent ? seen : own, 6));
	CHECK(ram[0x26] == 1 + seat && !memcmp(save, own, 6));
	CHECK(((const uint32_t *)ram)[1] > 40);
}

static void console(int link, int control, const char *rom)
{
	struct retro_game_info game = { .path = rom };
	struct retro_system_info info;
	char c;

	retro_set_environment(env);
	retro_set_input_poll(pad_poll);
	retro_set_input_state(button);
	retro_set_video_refresh(video);
	retro_set_audio_sample_batch(audio);
	retro_init();
	retro_get_system_info(&info);
	CHECK(!strcmp(info.library_name, "DSperate ZyperNet") && info.need_fullpath);
	CHECK(!retro_load_game(&game));
	CHECK(!retro_zypernet_radio(control, seat) && !retro_zypernet_radio(link, 16));
	CHECK(retro_zypernet_radio(link, seat) && retro_zypernet_radio_alive());
	CHECK(retro_load_game(&game));
	CHECK(!retro_serialize_size() && retro_get_memory_size(RETRO_MEMORY_SAVE_RAM) == (folder[seat] ? 8192 : 0));
	/* Seat 1 comes with the save that it made alone, and seat 0 with none */
	if (folder[seat] && seat) address(seat, retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
	CHECK(retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM) >= 0x10000c);
	unsigned count = 0;
	/* The guest of a match runs on its own until the host is gone. It says
	 * when its radio listens, and the host's first frame comes after that. */
	const bool guest = associate && seat;
	for (tick = 0; guest ? retro_zypernet_radio_alive() : tick < ticks; tick++) {
		if (!guest) CHECK(read(control, &c, 1) == 1);
		while (pictures == tick) retro_run();
		CHECK(polls > tick && pictures == tick + 1);
		const uint32_t *p = (const uint32_t *)retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) + 0x40000;
		if (!associate) CHECK(p[2] == key());
		if (!associate && (tick == 10 || tick == 22)) {
			CHECK(p[1] > count && p[0] == 3 - key());
			count = p[1];
		}
		/* A parent at the guest's seat still sends when the host is gone, so
		 * its first forty commands are the ones with an answer each. */
		if (folder[seat] && seat == parent && p[1] <= 40) CHECK(!p[2]);
		if (!guest || tick == 3) CHECK(write(control, "y", 1) == 1);
	}
	if (associate) {
		/* The parent counted successful replies and missed slots. The other
		 * console counted received CMD and ACK frames. */
		const uint32_t *p = (const uint32_t *)retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) + 0x40000;
		count = p[1];
		printf("DS seat %u: %u %s, %u %s\n", seat, count, seat != parent ? "commands" : "successful replies",
		       p[2], seat != parent ? "acknowledgements" : "missed slots");
		CHECK(p[1] > 0 && (seat != parent ? p[2] > 0 : seat || !p[2]));
		if (folder[seat]) addresses((const uint8_t *)p, retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
	}
	CHECK(samples && count && read(control, &c, 1) == 1);
	if (seat) CHECK(!retro_zypernet_radio_alive());
	retro_unload_game();
	CHECK(fcntl(link, F_GETFD) < 0 && !retro_zypernet_radio_alive());
	retro_deinit();
	if (!associate) printf("DS seat %u received %u wireless frames by tick 23\n", seat, count);
}

int main(int argc, char **argv)
{
	int link[2], ctl[2][2];
	pid_t pid[2];
	char c;

	CHECK(argc == 3 || argc == 4 || argc == 6);
	associate = argc > 3;
	if (argc == 6) {
		parent = (unsigned)atoi(argv[3]);
		folder[0] = argv[4];
		folder[1] = argv[5];
		ticks = 60;
	}
	interp = !strcmp(argv[2], "interpreter");
	CHECK(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, link));
	for (seat = 0; seat < 2; seat++) {
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, ctl[seat]));
		pid[seat] = fork();
		CHECK(pid[seat] >= 0);
		if (!pid[seat]) {
			close(link[1 - seat]);
			close(ctl[seat][0]);
			if (seat) close(ctl[0][0]);
			console(link[seat], ctl[seat][1], argv[1]);
			return 0;
		}
		close(ctl[seat][1]);
	}
	close(link[0]);
	close(link[1]);
	if (associate) CHECK(read(ctl[1][0], &c, 1) == 1 && c == 'y');
	for (tick = 0; tick < ticks; tick++) {
		for (seat = 0; seat < (associate ? 1 : 2); seat++) {
			CHECK(write(ctl[seat][0], "x", 1) == 1);
			CHECK(read(ctl[seat][0], &c, 1) == 1 && c == 'y');
		}
	}
	for (seat = 0; seat < 2; seat++) {
		int status;
		CHECK(write(ctl[seat][0], "x", 1) == 1);
		CHECK(waitpid(pid[seat], &status, 0) == pid[seat] && WIFEXITED(status) && WEXITSTATUS(status) == 0);
		close(ctl[seat][0]);
	}
	return 0;
}
