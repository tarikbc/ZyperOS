/* SPDX-License-Identifier: GPL-3.0-only */
/* The cores that play a clip as its game was played, each by the sum of the
 * file that was measured.
 *
 * A clip is a state a second and the buttons between them, run again by the
 * core. A core whose states leave something out, or that goes by a clock of
 * its own, plays another game from them, and no core says which it is. So each
 * was measured: tools/clipcore.c plays a game, makes a clip and compares each
 * picture (sh mk/clipcores-check.sh CORE GAME [BIOS], which ends with the row
 * for here). `true`: at most one picture in a hundred was one that the game did
 * not show within four pictures of its place; the worst here has one in
 * 126, and the cores that are `false` have one in 26 and more.
 *
 * X in a rewind makes no clip in a core that is `false` or is not here at all:
 * one nobody measured, a new build of one, one added by hand. Nintendo DS's has
 * no row: the second picture after each state is one the game did not show. `make
 * check-clipcores` is red while a core that ships is not the file in its row. */
#ifndef DIATOM_CLIPCORES_H
#define DIATOM_CLIPCORES_H

#include <stdbool.h>

static const struct { const char *core, *sum; bool plays; } CLIP_CORES[] = {
	{ "a5200",                       "7998a4b8c9592efd29502da9f9739e4cbcc58e3ffd6ca2495ca46fe78f630c11", true },
	{ "bluemsx",                     "cb6a7d33d93a23e4089f5cf3d44406b6e45dadc2d0ba429fa7157012d2ac301b", true },
	{ "fake08",                      "8b869f85618d2a77fa6f534e802afee92c05afe545ae36351acea7c43b6f40e0", true },
	{ "fbneo",                       "f3140935e6c5396675b542b3396a9d107f5453d22df658f067ac1866f94e7616", true }, /* the Neo Geo (tools/clipcore-neogeo.py) and an older board */
	{ "fceumm",                      "94203b0be9c3a28acb32f2086415a01f20ab0e3b035a8fce5f079e64048d7123", true },
	{ "gambatte",                    "4dc98b2b5cb1c918bf323c9b4e30501e3834eb410da5e0ea2b9e12643c401e50", true }, /* a picture early or late where the game turns the screen off */
	{ "gearcoleco",                  "4028827a2c9160fbbc5589badc3e4a1acd95dbe60b61a9802a410072b23b5699", true },
	{ "genesis_plus_gx",             "ea6023c4f9050f92ba5c7f007449a9bf8e4d470d6b8631a6ce5034cca7ba89c7", true },
	{ "genesis_plus_gx_beehive",     "9fae038c59d9848866f8ecda2031cb28b8a8b2dd8028aa1700e1c9c02e4355bf", true },
	{ "gpsp",                        "35a4971dd3c9685eae2018b688371dc343674b9a4597a87fc60bd92017d9fbea", true },
	{ "handy",                       "3efb38b73e44b561d89f4877e9ac86a1fe99bcb23a1ad0843204d2dd254d892e", true },
	{ "mame2003_plus",               "81c74e5f1497ba2380706112675c122f8d909272bb99540e0752fe8e2e86a269", true },
	{ "mednafen_ngp",                "b8fb0ae8ce8ae7677c6898d7e5adb484de6d1ebe014ea34e6183db552420327b", true },
	{ "mednafen_pce_fast",           "861204b008dfadc76109cce72c26b275ba584657473dddf19fe646e562cd8d0e", true },
	{ "mednafen_supergrafx",         "be2bbc6cb991d87739e0cbe3005621b5a96cea6d206060f0baf7173bb14d0d70", true },
	{ "mednafen_supergrafx_beehive", "fe5e86f404dc09995ff62cdc3e44dbb7586f601e6ade774ee07d1835016fbb38", true },
	{ "mednafen_vb",                 "2c9234c534126af7d35a276773339079c335a8cf8f67df176e0d46442d4f550a", true },
	{ "mednafen_wswan",              "700b6eb5678a3283db9818cf22c68783d0d7f1607142b1d069c366eab81dfbaa", true },
	{ "mgba",                        "677b84899abc31e675314d92aa97177426b20dcdcb64737361b27d04239875df", true },
	{ "opera",                       "6d849ed4e515663601a4518f1dbe66a9af9cb82f9e8d7a7bcf73042d8e0947f2", true },
	{ "pcsx_rearmed",                "1c41c080e3528da428546967c94cc268ef4895eb1951d3bc4c0ee50951a66793", true }, /* eleven in 1392 of one game, none in the other five */
	{ "picodrive",                   "d0956ac7138ba4f8e5e849d4bd8c544f27108c17a03ea4944e56cc04a9c8028e", true },
	{ "pokemini",                    "38b87e0912697ce6c2a1fde11c2c12ef2d807e2e26c462f4c64098fe236efa98", true },
	{ "prosystem",                   "284a5c1390d47c00967bed8c8b83a14a04234508fff69ffac906d532f7db8a51", true },
	{ "snes9x",                      "a7a6434d1de91d01725b320f992dac49a1501169ff7dbe6cae56177bb9efeaa4", true },
	{ "snes9x2010",                  "bdd5af86a9f7cc6191a929e2eb70625fc710aa918239f57dfd3dcd52857c1c55", true },
	{ "snes9x_beehive",              "899c9e0146005e87ad99e395606c065fa939608e4b2d66cf3b3207380713f6a4", true },
	{ "stella2014",                  "b237ddd54c534558552ff5951be46964a4b5fa9f32df87888e180757cb96a2d0", true },
	{ "gw",                          "56bc41f0e49565ed84d35e7a92949bffa075b4ab6be0f0dc84118ab4fd16b815", false }, /* it has no states, so no rewind either */
	{ "prboom",                      "0d552bca1d1d41ffaeb8e2cd8de078f9f69fb22d9a69328df6907956fc6eb419", false }, /* not one picture of its clip was the game's */
	{ "vecx",                        "cc8dfcab7c79929414f46a2f067729f42d7fbe88ed079c4bf95dfedbedf3b0fa", false }, /* lines missing where a second begins */
};

#endif
