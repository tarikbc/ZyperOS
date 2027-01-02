/* SPDX-License-Identifier: MPL-2.0 */
/* Reuse the normal test core's pads, microphone, two-screen geometry
 * and audio. Check the session boundary with a local packet socket, which is
 * this test's with DIATOM_RADIO_TEST_DIR, the folder for the core's own files.
 * Without it there is ZyperNet's program on the other end, and the core says
 * nothing on its radio (tools/zypernet/ds-desk.py). */
#define retro_init radio_stub_init
#define retro_deinit radio_stub_deinit
#define retro_get_system_info radio_stub_info
#define retro_load_game radio_stub_load
#define retro_unload_game radio_stub_unload
#include "stubcore.c"
#undef retro_init
#undef retro_deinit
#undef retro_get_system_info
#undef retro_load_game
#undef retro_unload_game

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>

static int link_socket = -1;
static bool initialized;

void retro_init(void)
{
	radio_stub_init();
	initialized = true;
}

void retro_deinit(void)
{
	if (link_socket >= 0) close(link_socket);
	link_socket = -1;
	initialized = false;
	radio_stub_deinit();
}

void retro_get_system_info(struct retro_system_info *info)
{
	radio_stub_info(info);
	info->library_name = "DSperate ZyperNet";
	info->valid_extensions = "nds";
	info->need_fullpath = true;
}

bool retro_zypernet_radio(int fd, unsigned seat)
{
	int type;
	socklen_t len = sizeof type;
	unsigned char marker = (unsigned char)seat;
	if (!initialized || seat > 1 || link_socket != -1 ||
	    getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &len) || type != SOCK_SEQPACKET ||
	    !(fcntl(fd, F_GETFD) & FD_CLOEXEC) || !(fcntl(fd, F_GETFL) & O_NONBLOCK) ||
	    (getenv("DIATOM_RADIO_TEST_DIR") && send(fd, &marker, 1, MSG_NOSIGNAL) != 1)) return false;
	link_socket = fd;
	return true;
}

bool retro_zypernet_radio_alive(void)
{
	struct pollfd p = { link_socket, 0, 0 };
	return link_socket >= 0 && !poll(&p, 1, 0);
}

/* The test says when the other player's DS stands still, with one byte: 1, 0.
 * With ZyperNet's program on the other end, by a file that is there so long */
uint64_t retro_zypernet_radio_held(void)
{
	static unsigned char held;
	const char *stands = getenv("STUBCORE_RADIO_STANDS");
	if (stands) return access(stands, F_OK) ? 0 : 1000000;
	recv(link_socket, &held, 1, MSG_DONTWAIT);
	return held ? 1000000 : 0;
}

bool retro_zypernet_radio_rest(unsigned us)
{
	usleep(us);
	return false;
}

bool retro_load_game(const struct retro_game_info *game)
{
	const char *save, *system, *want = getenv("DIATOM_RADIO_TEST_DIR");
	if (!game || !game->path || game->data || game->size || !retro_zypernet_radio_alive() ||
	    !env(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &save) ||
	    !env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system) ||
	    (want && (strcmp(save, want) || strcmp(system, want)))) return false;
	return radio_stub_load(game);
}

/* The real core's one line about the match, said as it goes */
void retro_unload_game(void)
{
	struct retro_log_callback log = { 0 };
	if (env(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &log) && log.log) log.log(RETRO_LOG_INFO, "zypernet: DS: the match\n");
	radio_stub_unload();
}
