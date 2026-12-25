/* SPDX-License-Identifier: GPL-3.0-only */
/* How fast File Transfer was over the private network (meshspeed.h). */
#include "meshspeed.h"

#include <stdio.h>
#include <string.h>

#ifdef __linux__
/* The kernel's own header: the C library's tcp_info ends before the bytes */
#include <linux/tcp.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

bool meshspeed_read(int fd, meshspeed *s)
{
	memset(s, 0, sizeof *s);
#ifdef __linux__
	{
		struct tcp_info t;
		socklen_t n = sizeof t;

		/* An older kernel fills less of it: the rest stays 0 */
		memset(&t, 0, sizeof t);
		if (fd < 0 || getsockopt(fd, IPPROTO_TCP, TCP_INFO, &t, &n)) return false;
		s->out = t.tcpi_bytes_acked;
		s->in = t.tcpi_bytes_received;
		s->busy_ms = (unsigned)(t.tcpi_busy_time / 1000);
		s->rtt_us = t.tcpi_rtt;
		s->least_us = t.tcpi_min_rtt == ~0u ? 0 : t.tcpi_min_rtt;
		s->again = t.tcpi_total_retrans;
		s->packets = t.tcpi_segs_out;
		s->packet = t.tcpi_snd_mss;
		return true;
	}
#else
	(void)fd;
	return false;
#endif
}

void meshspeed_line(const meshspeed *s, bool mesh, char *out, size_t n)
{
	char busy[24] = "", least[24] = "";

	out[0] = '\0';
	if (s->out < MESHSPEED_MIN && s->in < MESHSPEED_MIN) return;
	if (s->busy_ms) snprintf(busy, sizeof busy, " in %u.%u s", s->busy_ms / 1000, s->busy_ms % 1000 / 100);
	if (s->least_us) snprintf(least, sizeof least, " (least %u)", s->least_us / 1000);
	snprintf(out, n, "mesh: File Transfer by the %s: %llu KB out%s, %llu KB in, open %u.%u s, "
	         "round trip %u ms%s, %u of %u packets sent again, %u bytes each",
	         mesh ? "private network" : "local network", s->out / 1024, busy, s->in / 1024,
	         s->open_ms / 1000, s->open_ms % 1000 / 100, s->rtt_us / 1000, least,
	         s->again, s->packets, s->packet);
}
