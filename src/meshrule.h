/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MESHRULE_H
#define ZYPEROS_MESHRULE_H

/* Private Network (MENU > Connections): when its program may run, and what
 * its row says about it (DESIGN.md's Private Network).
 *
 * The program carries the player's own devices over a network interface of
 * its own, mesh0. As Sync's engine it runs only on the home: a game stops it
 * (SIGSTOP) and it goes on as the game ends. It waits, stopped, off the
 * charger under MESHRULE_MIN_BATTERY, while Getting hot shows and with no
 * network, and never runs on a Wi-Fi whose own addresses are the ones every
 * such network uses (100.64.0.0/10: some phones' tethering and some hotels):
 * two networks with one range, and an address could be a device of either.
 *
 * No SDL and no system calls: tools/mesh-check.c holds it. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "meshline.h"

#define MESHRULE_MIN_BATTERY 5

/* The interface both programs make (tools/mesh-check.c). It is up from a
 * sign-in until the program ends, stopped ones too: that it is there says
 * nothing about a network. */
#define MESH_IF "mesh0"

typedef enum {
	MR_NO_ENGINE,    /* this image has no such program: no row at all */
	MR_SIGNED_OUT,   /* nothing runs and nothing is on the card */
	MR_OFF,          /* signed in, turned off on its page */
	MR_GAME,         /* a game runs: stopped, no CPU */
	MR_NO_NETWORK,
	MR_CLASH,        /* the Wi-Fi has the private network's own addresses */
	MR_WAIT_BATTERY,
	MR_WAIT_HEAT,
	MR_RUN
} mesh_run;

typedef struct {
	bool engine, signed_in, on, network, in_game, charging, hot;
	int battery;      /* percent, -1 for not known */
	uint32_t lan_ip;  /* the Wi-Fi's address here, host order, 0 none */
	bool starting;    /* the launcher's start is not over: the program, which
	                   * reads the card, is not started yet (src/meshd.h) */
} mesh_facts;

/* What the program may do with these facts, in the order of the states */
mesh_run meshrule_run(const mesh_facts *f);
/* As a log line says it: never a name or an address */
const char *meshrule_run_name(mesh_run r);

/* The row's value: the state, never "On" */
void meshrule_value(mesh_run r, const mesh_status *s, char *out, size_t n);

/* The status bar's mark beside the Wi-Fi's (DESIGN.md 11.12). Nothing where
 * the Wi-Fi's own says it, in a game, off and signed out; lost is what the
 * player has to do something about. */
typedef enum { MM_NONE, MM_WAIT, MM_LOST, MM_UP } mesh_mark;
mesh_mark meshrule_mark(mesh_run r, const mesh_status *s);

/* A Nord access token as the player pasted or typed it, with the spaces and
 * line ends a copy brings: 64 of 0-9 and a-f, in small letters, into out.
 * Anything else is false, and out is empty. */
#define MESH_TOKEN_LEN 64
bool meshrule_token(const char *text, char *out, size_t n);

/* Where a sign-in that waits goes on: the engine's own facts, never the
 * page's. known_only is a wait's end too: the token before had ended, the
 * devices known by then connect, and the service refused the new one. */
typedef enum { MN_WAIT, MN_UP, MN_REFUSED, MN_FAILED, MN_ENDED } mesh_turn;
mesh_turn meshrule_turn(bool signed_in, mesh_run run, const mesh_status *s);

/* Whether what is sent to host goes over the private network, and so
 * encrypted to that device alone: host is the address of one of the player's
 * devices, and the network is up. Another address of the range is not
 * enough, a home's own address (192.168.1.4) can be another house's, and a
 * device's name goes to the system's name server, which knows none of them
 * and may answer with another machine: none of those is ever carried. */
bool meshrule_carries(const mesh_status *s, bool up, const char *host);

/* Where the page's focus goes when the devices were `was` and are `now`: with
 * the device it is on, which its address names. 0 is this handheld, the first
 * device is 1. With that device gone, the one now in its place. */
int meshrule_stay(const mesh_status *was, const mesh_status *now, int sel);

#endif
