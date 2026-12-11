/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BRICKPRO_MEASURES_H
#define ZYPEROS_BRICKPRO_MEASURES_H

/* The TrimUI Brick Pro's measures, in millimetres from the body's middle (x
 * right, z up; a depth from the middle of its thickness, the front
 * negative): the one place its drawing (brickpro_model.c) and its art
 * (src/tourdevice.c, SLAB_BRICKPRO) read them from. Each says where it
 * comes from; the GUESSED block at the end is what no picture showed well
 * enough, and an owner with calipers replaces a number there and says so
 * beside it.
 *
 * Sheet: TrimUI's dimension picture, 86 x 130 x 22 mm (3.39 x 5.12 x 0.87
 * in), its screen 3.95 in at 1024 x 768.
 * Views: TrimUI's six straight views of the same body in one picture
 * (front, back, both sides, top and bottom), drawn at one scale: the front
 * is 480 x 723 px for the sheet's 86 x 130 mm, 5.57 px a mm both ways, so
 * every view is measured at that scale. (Its back label names the TG4070,
 * the Brick Pro U, which has the same body; ZyperOS runs on the TG4040.) */

/* ---- Sheet ------------------------------------------------------------ */
#define BRICKPRO_BODY_W     86.0f
#define BRICKPRO_BODY_H    130.0f
/* To the grip's back (the views give 23.1 at their scale, the ribs on the
 * back with it) */
#define BRICKPRO_DEPTH      22.0f

/* ---- Views: the front ------------------------------------------------- */
/* The black glass, 84.0 x 65.9, its top 0.8 under the top edge */
#define BRICKPRO_GLASS_W    84.0f
#define BRICKPRO_GLASS_H    65.9f
#define BRICKPRO_GLASS_Z    31.2f
/* The d-pad: its half span, its arms 7.8 wide */
#define BRICKPRO_DPAD_X    -25.7f
#define BRICKPRO_DPAD_Z    -17.3f
#define BRICKPRO_DPAD_R     10.3f
#define BRICKPRO_DPAD_ARM    3.9f
/* A B X Y, each 7.9 across, 7.45 from their middle (25.8, -17.0) */
#define BRICKPRO_ABXY_X     25.8f
#define BRICKPRO_ABXY_Z    -17.0f
#define BRICKPRO_ABXY_D      7.45f
#define BRICKPRO_ABXY_R      3.95f
/* F1 and F2, the two lit pills over the face, 7.1 long, 2.0 of them lit */
#define BRICKPRO_PILL_X      6.05f
#define BRICKPRO_PILL_Z     -8.3f
#define BRICKPRO_PILL_R      3.55f
#define BRICKPRO_PILL_H      2.0f
/* The sticks, either side, their caps 13.6 across at the widest */
#define BRICKPRO_STICK_X    17.9f
#define BRICKPRO_STICK_Z   -39.9f
/* MENU, SELECT and START along the bottom, 5.1 across, 9.95 apart */
#define BRICKPRO_BOTTOM_DX   9.95f
#define BRICKPRO_BOTTOM_Z  -56.75f
#define BRICKPRO_BOTTOM_R    2.55f
/* The speakers' dot grilles, two rows of six either side, 8.3 wide */
#define BRICKPRO_GRILLE_X   28.15f
#define BRICKPRO_GRILLE_Z  -56.1f
/* The corners: the bottom's about 7 round, the top's a rounded edge */
#define BRICKPRO_CORNER_BOT  7.0f
#define BRICKPRO_CORNER_TOP  1.0f

/* ---- Views: the sides ------------------------------------------------- */
/* The thin part, from the front */
#define BRICKPRO_THIN       12.0f
/* Each side key 5.1 wide across the side, its middle 6.3 behind the front */
#define BRICKPRO_SIDE_W      5.1f
#define BRICKPRO_SIDE_IN     6.3f
/* Left: VOL+ and VOL-, 10.1 long, and HOME, 9.0 long, "HOME" on it */
#define BRICKPRO_VOLUP_Z    46.85f
#define BRICKPRO_VOLDN_Z    34.55f
#define BRICKPRO_VOL_R       5.05f
#define BRICKPRO_HOME_Z     13.1f
#define BRICKPRO_HOME_R      4.5f
/* Right: the slide switch's slot, 10.0 long, and POWER under it, round,
 * 5.9 across */
#define BRICKPRO_SWITCH_Z   42.0f
#define BRICKPRO_SWITCH_L   10.0f
#define BRICKPRO_POWER_Z    25.05f
#define BRICKPRO_POWER_R     2.95f
/* The grip's top (the ledge on the back), and the shoulders' tops, the
 * back view's faces and the sides' blocks */
#define BRICKPRO_LEDGE_Z     5.3f
#define BRICKPRO_SHOULDER_Z 15.3f

/* ---- Views: the top and the back -------------------------------------- */
/* The shoulders' middles and half widths: L1 and R1 19.0 wide outside,
 * from the body's edges; L2 and R2 9.7, beside the USB-C housing */
#define BRICKPRO_L1_X       33.5f
#define BRICKPRO_L1_R        9.5f
#define BRICKPRO_L2_X       18.6f
#define BRICKPRO_L2_R        4.85f
/* The USB-C housing between L2 and R2, 26.8 wide, its port 8.0 x 2.4 */
#define BRICKPRO_USB_W      26.8f
#define BRICKPRO_PORT_W      8.0f
#define BRICKPRO_PORT_H      2.4f
/* The light bar along the top edge, in front of the housing */
#define BRICKPRO_BAR_W      45.6f
/* The grip's ribs across its back, from 7.5 under the ledge's middle,
 * 2.48 apart */
#define BRICKPRO_RIB_Z      -7.5f
#define BRICKPRO_RIB_GAP     2.48f
#define BRICKPRO_RIB_N      15

/* ---- GUESSED ---------------------------------------------------------- */
/* Not measured: the lit screen (the profile's 80.3 x 60.2, from the 3.95 in
 * diagonal at 4:3), centred in the glass as the Brick's is; the sticks'
 * light rings and caps (the views show a thin light rim round each cap,
 * which a straight view cannot size well); how far under the ledge the
 * shoulders' blocks start, the ledge itself; the ribs' width */
#define BRICKPRO_SCREEN_W   80.3f
#define BRICKPRO_SCREEN_H   60.2f
#define BRICKPRO_STICK_WELL  7.3f
#define BRICKPRO_STICK_RING  0.7f
#define BRICKPRO_STICK_CAP   5.6f
#define BRICKPRO_KEY_LOW     5.3f
#define BRICKPRO_RIB_W      80.0f

#endif
