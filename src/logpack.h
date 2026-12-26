/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LOGPACK_H
#define ZYPEROS_LOGPACK_H

#include <stdbool.h>
#include <stddef.h>

/* The logs, packed to send to whoever is helping: every boot's zyperos.log,
 * usb.log (the USB port's last plugs, src/usblog.h), wifi.log and
 * wifi.log.1 (the Wi-Fi supplicant's joins and drops, on the Pixel 2),
 * syncthing.log (Sync's engine's own, src/syncd.c, its end),
 * board-tests.log (Board Tests' results, src/boardtest.h, its end),
 * card-check.txt (what the card check after a dirty power-off found, from
 * plastron's datapart), second-card-check.txt (the same for the second
 * card, from plastron's cardslot), crash-*.txt (a panic's or a reset's report, from
 * plastron's crashlog), an about.txt the caller writes, the ports' own logs
 * (LOGPACK_PORT_LOGS below), gzipped into one tar by the device's own tar.
 * Over The Hare's Download logs button, Developer Tools' Logs page and
 * MENU > Help > Report a Bug (src/report_screen.c) are its callers.
 *
 * MASKED ON THE WAY OUT, never on the card. A log names the Wi-Fi network,
 * the headset, and the RetroAchievements and ScreenScraper accounts - nothing
 * secret, nothing a stranger needs either. The caller hands over the names it
 * knows (every saved network, every paired headset, both account names) and
 * each is cut to its first and last character, "ReinFi" to "R...i". Bluetooth
 * addresses are found by their shape instead, since a log can name a device
 * nobody paired, and keep only their last byte. So are the serial numbers in
 * the kernel's lines, the chip's own and a USB device's. The files on the card are
 * copied, not touched: they are what the device's owner reads. In
 * board-tests.log, what a test's script printed (the lines set in two spaces)
 * is masked as the system log's lines are too (logpack_syslog), IPv6
 * addresses with them.
 *
 * No SDL, so tools/logpack-check.c can hand it a folder and look. */

/* `word` as it is shown: first and last character around "...", or "***"
 * for one too short to keep two characters of. */
void logpack_mask_word(const char *word, char *out, size_t n);

/* One line, masked in place: each of the `n` secrets wherever it appears, and
 * every Bluetooth address, AA:BB:CC:DD:EE:FF or AA_BB_CC_DD_EE_FF as BlueZ's
 * object paths write them. A secret shorter than three characters is left
 * alone - masking every "TV" in a log would hide more than it protects.
 * And a serial number in a kernel line, the chip's ("cpuinfo: Serial : ")
 * and a USB device's ("SerialNumber: "), by where it stands.
 * And the name in a Wi-Fi supplicant line (`SSID 'name'`, `SSID='name'`,
 * `ssid="name"`), whatever it is, by where it stands: a forgotten network is
 * no longer a saved one, and the supplicant escapes some characters.
 * `cap` is the buffer's size; a line that would outgrow it is cut. */
#define LOGPACK_SECRETS_MAX 288   /* the most names a caller hands over, every one used */
void logpack_mask_line(char *line, size_t cap, const char *const *secrets, int n);
/* One line of Syncthing's log (syncthing.log), masked in place after
 * logpack_mask_line: it names the devices it knows and the ones that offered
 * themselves, by ID and name, and the addresses it reached them at. Names
 * come in the secrets (the caller adds Sync's devices'); IDs and addresses
 * by their shape, since an offer names a device nobody added: every whole
 * device ID (eight groups of seven base32 characters joined by dashes) and
 * every short one a key that names a device gives (device=ABCDEFG) or that
 * follows the word (Device ABCDEFG), cut as
 * logpack_mask_word cuts a name; every IPv4 address "x.x.x.x" and every
 * IPv6 one, with its zone, "x:x". Its words, versions, folders and errors
 * stay: they are why it is in the pack. */
void logpack_mask_syncthing(char *line, size_t cap);

/* The system log as logread prints it (`raw`), cut down to what a pack is
 * for and masked, into `out` (always NUL-terminated): only the lines of
 * bluetoothd, bluealsa and btplayer, by their syslog tag, so nothing else
 * that runs on the handheld goes out; in those, every line masked as
 * logpack_mask_line does, then every IPv4 address ("x.x.x.x"), every quoted
 * word ('...' or "...") and whatever follows a Name or Alias (a device
 * BlueZ saw names itself, paired or not), each cut as logpack_mask_word
 * cuts it. Returns how many lines were kept. Never written to the card:
 * logpack_build puts it straight into the pack. */
int logpack_syslog(const char *raw, char *out, size_t cap,
                   const char *const *secrets, int n);

/* The most of each wifi.log a pack takes: its last 256 KB, from a whole line.
 * The same of syncthing.log and board-tests.log */
#define LOGPACK_WIFI_TAIL (256L * 1024)

/* The system's own logs outside the logs folder, each packed under its own
 * name where it exists, its last LOGPACK_WIFI_TAIL: the Smart Pro's
 * controllers' reader (tools/sppad.c, started by plastron's init.d/brick
 * with its log in /tmp), whose lines say each half's state and its sticks'
 * raw readings. A list, so tools/logpack-check.c can point it elsewhere. */
#define LOGPACK_SYSTEM_LOGS 4
extern const char *logpack_system_logs[LOGPACK_SYSTEM_LOGS];

/* The ports' own logs. A PortMaster port's script writes everything its
 * start prints to log.txt in its folder, fresh at each start
 * (`> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1`), and
 * PortMaster's launcher its own beside its program (PM_LOG, src/pminstall.h):
 * the library, runtime or screen size a port that does not start lacked.
 * zyperos.log has what a port prints too, but among everything else, cut to
 * 2 MB a boot and only for the ten boots it keeps; log.txt is the port's
 * last start alone, from however long ago, and the file a port's helpers
 * ask for (the Binding of Isaac port's had to be read over SSH, 2026-12-03).
 *
 * Each into the pack as ports/<its folder>/log.txt, masked as the rest, its
 * last LOGPACK_WIFI_TAIL from a whole line, with the time it was written:
 * PortMaster's whenever it is there, and the LOGPACK_PORT_LOGS written last
 * of the ports'. Ten, as zyperos.log keeps ten boots: a player tries a few
 * ports before sending a report, and the one that failed is among the last
 * they ran, not among the hundreds a full card holds. At most 2.8 MB before
 * gzip, against 20 MB for the ten boots' own logs (src/logcap.h). Each
 * port's folder is looked at (two stats), and no log read but the eleven
 * that go in, so a card with 300 ports makes no big pack and no slow button.
 *
 * Only a folder of the Ports folder that is a folder, and a log that is a
 * file: a link to either, or anything else, is passed over, so nothing
 * outside the Ports folder goes out. */
#define LOGPACK_PORT_LOGS 10

/* The logs a port's first-time setup writes beside its log.txt, which its
 * log.txt does not hold: the step that failed is only there. A texture
 * repack writes repack.log (TMNT: Shredder's Revenge) or textures.log (Scott
 * Pilgrim EX), SuperXYX asset_install.log, and the GameMaker ports' patcher
 * patchlog.txt (Shovel Knight Pocket Dungeon, Dokimon). On an error a patch
 * script moves its log to another name, so patchlog.txt is gone just when it
 * is asked for: patchlog_error.txt in 60 ports (Hotline Sanzu), patcherr.txt
 * in 22 and patch_error.txt in 18, over PortMaster's two repositories
 * (2026-12-24). A failed setup says only "Fatal error performing first time
 * setup" on screen and in log.txt (2026-12-17, a Brick after an update: no
 * log of the step was left), or that it worked (Hotline Sanzu, a runtime it
 * needs not on the card). Each goes in as log.txt does, only where it is a
 * file in the folder of a port whose log.txt went in, its last
 * LOGPACK_SETUP_TAIL: a port has one or two of them, and at most 11 ports x
 * 7 x 64 KB more before gzip. */
#define LOGPACK_SETUP_LOGS \
	"repack.log", "textures.log", "asset_install.log", "patchlog.txt", \
	"patchlog_error.txt", "patch_error.txt", "patcherr.txt"
#define LOGPACK_SETUP_TAIL (64L * 1024)

/* The record a first start and a System Update's keep on the card's boot
 * partition (plastron's /usr/sbin/setuplog): the memory's type and rate, the
 * card and its bus, the supplies, and each kernel line as the copy ran. In
 * the pack masked as the rest, without the empty lines that fill it up to
 * its size, and one line in about.txt that says it is there, or why it is
 * not: a pack without it is still a pack. The most of it read is
 * LOGPACK_SETUP_MAX, twice what setuplog makes it (SIZE). */
#define LOGPACK_SETUP "zyperos-setup.txt"
#define LOGPACK_SETUP_MAX ((size_t)512 * 1024)
typedef struct {
	char  *text;      /* its text, not masked yet; NULL without one */
	size_t len;
	char   say[80];   /* about.txt's word on it */
} logpack_setup;

/* The record from `boot`, the folder the boot partition is at, "" when it
 * could not be had. Read apart from the pack, so the partition is let go
 * before the pack is made (src/device/bootread.h). Then logpack_setup_free. */
void logpack_setup_read(const char *boot, logpack_setup *out);
void logpack_setup_free(logpack_setup *s);

/* Pack `logs_dir`'s zyperos.log files and `about` into `out` (a .tar.gz), with
 * everything inside one folder named `folder`, and `syslog` (logread's text,
 * NULL for none) as system.log, through logpack_syslog, when a line of it is
 * kept, System Update's log from `update_dir` (the card's .userdata/<device>/
 * update; NULL for none): its log and log.1 as update.log and update.log.1,
 * the ports' logs from `ports_dir` (the Ports shelf's folder, NULL or one
 * that is not there for none), and the setup record, `setup` (NULL
 * on a handheld that keeps none). The staging happens under /tmp and is removed
 * again. False with a reason in `err` when it could not. Any thread, one
 * pack at a time: a second waits for the first (MENU > Help > Report a
 * Bug packs on a thread of its own). */
bool logpack_build(const char *logs_dir, const char *update_dir, const char *ports_dir, const logpack_setup *setup,
                   const char *about, const char *syslog, const char *const *secrets, int n,
                   const char *folder, const char *out, char *err, size_t en);

#endif
