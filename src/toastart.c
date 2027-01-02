/* SPDX-License-Identifier: GPL-3.0-only */
/* See toastart.h. */
#include "toastart.h"

#include <stddef.h>

#include "toastart_pixels.h"

#define INKS (int)(sizeof PIXEL_PALETTE / sizeof *PIXEL_PALETTE)
#define ROWS(id, n) [TOASTART_##id] = { PIXEL_##n##_W, PIXEL_##n##_H, PIXEL_##n, NULL, INKS }
#define ART(id, n) ROWS(id, COLOR_##n)

/* A drawing's light without its color, in the upper part of the scale, so an
 * outline stays readable and nothing goes black */
static ds_rgb gray_of(ds_rgb c)
{
	const int l = 86 + (c.r * 30 + c.g * 59 + c.b * 11) * 58 / 10000;

	return (ds_rgb){ (unsigned char)l, (unsigned char)l, (unsigned char)(l * 97 / 100) };
}

const toast_art *toastart(toastart_id id, bool gray)
{
	static toast_ink ink[2][sizeof PIXEL_PALETTE / sizeof *PIXEL_PALETTE];
	static toast_art art[2][TOASTART_COUNT] = { {
		ART(HOT, HOT),
		ART(BATTERY_LOW, BATTERY_LOW),
		ART(TROPHY, TROPHY),
		ART(FLOPPY, FLOPPY),
		ART(SPEED, SPEED),
		ART(DISK, DISK),
		ART(LINK, LINK),
		ART(LINK_LOST, LINK_LOST),
		ART(STICK, STICK),
		ART(WIFI_3, WIFI_3),
		ART(HANDHELD, HANDHELD),
		ART(PAD, PAD),
		ART(CASSETTE, CASSETTE),
		ART(TV, TV),
		ART(CAMERA, CAMERA),
		ART(CARD, CARD),
		ART(CABLE, CABLE),
		ART(CHECK, CHECK),
		ART(SD, SD),
		ART(POWER, POWER),
		ART(WIFI_0, WIFI_0),
		ART(HOTSPOT, HOTSPOT),
		ART(NETWORK, NETWORK),
		ART(GLOBE, GLOBE),
		ART(PADLOCK, PADLOCK),
		ART(SSH, SSH),
		ART(CHIP, CHIP),
		ART(FOLDER, FOLDER),
		ART(CLOCK, CLOCK),
		ART(RECORD, RECORD),
		ART(SHARE_SCREEN, SHARE_SCREEN),
		ART(RUMBLE, RUMBLE),
		ART(LIGHTS, LIGHTS),
		ART(TAKE_TURNS, TAKE_TURNS),
		ART(TWO_HANDHELDS, TWO_HANDHELDS),
		ART(TRANSFER, TRANSFER),
		ART(LAPTOP, LAPTOP),
		ART(BATTERY_UNKNOWN, BATTERY_UNKNOWN),
		ART(DOWNLOAD, DOWNLOAD),
		ART(GAMES, GAMES),
		ART(S_OK, S_OK),
		ART(S_NO, S_NO),
		ART(S_WARN, S_WARN),
		ROWS(STOPPED, STORE_STOPPED),
		ROWS(TORN, STORE_TORN),
		ROWS(UPDATE, STORE_UPDATE),
		ROWS(SHUT, STORE_SHUT),
		ROWS(OFFLINE, STORE_OFFLINE),
		ROWS(KEY, THINGS_KEY),
		ROWS(SERVER, THINGS_IMMICH_SERVER),
		ROWS(PHONE, THINGS_PHONE),
		ROWS(TRASH, THINGS_ALBUM_DELETED),
		ROWS(SONGS, PARTS_MP4_SONGS),
		ROWS(LYRICS, PARTS_MP4_LYRICS),
		ROWS(SEARCH, PARTS_MP4_SEARCH),
	} };
	int i;

	if (id <= TOASTART_NONE || id >= TOASTART_COUNT) return NULL;
	if (!ink[0][0].letter) {
		for (i = 0; i < INKS; i++) {
			const long v = PIXEL_PALETTE[i].rgb < 0 ? 0 : PIXEL_PALETTE[i].rgb;
			const ds_rgb c = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v };

			ink[1][i] = (toast_ink){ PIXEL_PALETTE[i].letter, gray_of(c) };
			ink[0][i] = (toast_ink){ PIXEL_PALETTE[i].letter, c };
		}
		for (i = 0; i < TOASTART_COUNT; i++) {
			art[1][i] = art[0][i];
			art[0][i].ink = ink[0];
			art[1][i].ink = ink[1];
		}
	}
	return &art[gray][id];
}
