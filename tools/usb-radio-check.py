#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the USB card's storage and the Linux supplicant client without hardware."""
import ctypes
import fcntl
import json
from pathlib import Path
import runpy
import signal
import socket
import subprocess
import sys
import tempfile
import time

from scratch import programs

programs()                     # those it starts end with it


def check_word(root):
    """What the service leaves for the launcher (src/btjob.h) of a start and a stop"""
    if not sys.platform.startswith("linux"):
        print("skipped: the service's word for the launcher, not on Linux")
        return
    service = runpy.run_path("plastron/buildroot/package/usbrole/src/bluetooth")
    g, said = service["main"].__globals__, []
    g.update(RUN=root / "word", WORD=root / "word.lock")

    def look(fail):
        def body(*_):
            text = g["WORD"].read_text()
            with g["WORD"].open() as other:
                try:
                    fcntl.flock(other, fcntl.LOCK_SH | fcntl.LOCK_NB)
                except BlockingIOError:
                    said.append(text)
            if fail:
                raise RuntimeError("no adapter")
        return body

    g.update(start=look(False), stop=look(False), store=look(False), BONDS=root)
    g["os"].environ["USERDATA_PATH"] = str(root)
    for action in ("boot", "start", "stop"):
        service["main"](action)
        word, at = said.pop().split()
        assert word == ("stop" if action == "stop" else "start") and int(at) >= 0 and not said
    # Keeping a pairing is no turn
    before = g["WORD"].read_text()
    service["main"]("store")
    assert not said and g["WORD"].read_text() == before
    g["start"] = look(True)
    try:
        service["main"]("start")
    except RuntimeError:
        assert g["WORD"].read_text() == "failed\n"
    else:
        raise AssertionError("a start that failed said nothing")
    print("ok: a start, a stop and a start that failed, as the launcher reads them")


def check_bonds(root):
    service = runpy.run_path("plastron/buildroot/package/usbrole/src/bluetooth")
    store, restore = service["store"], service["restore"]
    bonds = root / "bluetooth"
    store.__globals__["BONDS"] = bonds
    card = root / "bluetooth.json"
    restore(card)
    peer = "30:31:32:33:34:35"
    first = bonds / "10:11:12:13:14:15"
    second = bonds / "20:21:22:23:24:25"
    for adapter, section in ((first, b"[LinkKey]"), (second, b"[LongTermKey]")):
        (adapter / peer).mkdir(parents=True)
        (adapter / peer / "info").write_bytes(section)
        (adapter / "cache").mkdir()
        (adapter / "cache" / peer).write_bytes(b"seen only")
    (second / peer / "ccc").write_bytes(bytes(range(256)))
    store(card)
    restore(card)
    assert (first / peer / "info").read_bytes() == b"[LinkKey]"
    assert (second / peer / "info").read_bytes() == b"[LongTermKey]"
    assert (second / peer / "ccc").read_bytes() == bytes(range(256))
    assert not (first / "cache").exists()

    # Only the UUID list survives on the card. At the next boot BlueZ
    # needs to browse SDP before opening the headset's AVRCP session.
    info = first / peer / "info"
    audio = (b"Services=0000110B-0000-1000-8000-00805F9B34FB;"
             b"0000110c-0000-1000-8000-00805f9b34fb;\n")
    general = b"[General]\nName=Buds\nTrusted=true\n"
    link = b"[LinkKey]\nKey=example\n"
    pad = b"Services=00001124-0000-1000-8000-00805f9b34fb;\n"
    # Preserve unrelated sections byte for byte, including the same key.
    tail = link + b"[Other]\n" + audio
    info.write_bytes(general + audio + tail)
    other = second / peer / "info"
    other.write_bytes(general + pad + link)
    store(card)
    original = card.read_bytes()
    restore(card)
    assert info.read_bytes() == general + tail
    assert other.read_bytes() == general + pad + link
    assert card.read_bytes() == original and not (first / "cache").exists()
    # A dual-mode device may be bonded only over LE.
    le = general + audio + b"[LongTermKey]\nKey=example\n"
    other.write_bytes(le)
    store(card)
    restore(card)
    assert info.read_bytes() == general + tail and other.read_bytes() == le
    print("ok: restored classic audio needs SDP, keys, trust, HID and LE bonds retained")

    (first / peer / "info").unlink()
    store(card)
    restore(card)
    assert not (first / peer).exists() and (second / peer / "info").is_file()
    for invalid in ({"../info": "YQ=="}, {f"{second.name}/{peer}/info": "!"}):
        card.write_text(json.dumps(invalid))
        try:
            service["saved"](card)
        except ValueError:
            pass
        else:
            raise AssertionError("invalid pairing data accepted")
        assert (second / peer / "info").is_file() and not (root / "info").exists()
    # Damaged in any way, it is set aside and Bluetooth starts without pairings
    for damaged in (json.dumps(invalid), "{", "[]", '{"a": 1}', "\xff"):
        card.write_text(damaged, encoding="latin-1")
        restore(card)
        assert not card.exists() and not list(bonds.iterdir())
        assert (root / "bluetooth.json.bad").read_text(encoding="latin-1") == damaged
    restore(card)
    assert not list(bonds.iterdir())
    print("ok: separate USB controller bonds, forget, cache exclusion, invalid and replaced card")


def check_wifi(root):
    # Run the production ATTACH/SCAN state machine against a private datagram
    # socket. Only wpa_cli's commands and the radio's replies are simulated.
    cli = root / "wpa_cli"
    cli.write_text(r'''#!/bin/sh
cd "$2" || exit 1
shift 4
echo "$*" >> calls
case "$1" in
    scan_results) printf 'bssid / frequency / signal level / flags / ssid\n00:01:02:03:04:05\t5240\t-39\t[WPA2]\tLab\n00:01:02:03:04:06\t2437\t-57\t[WPA2]\tLab\n' ;;
    ping) echo PONG ;;
    list_networks) [ -e missing ] || printf '7\tLab\tany\t[CURRENT]\n' ;;
    get_capability)
        printf ' 1 = 2412 MHz\n 6 = 2437 MHz\n'
        if [ ! -e single ]; then printf ' 36 = 5180 MHz\n 48 = 5240 MHz\n 1 = 5955 MHz\n'; fi ;;
    get_network) if [ "$3" = key_mgmt ]; then echo WPA-PSK; else cat freq; fi ;;
    status) printf 'id=7\nssid=Lab\nfreq=%s\nwpa_state=COMPLETED\nip_address=192.0.2.1\n' "$(cat associated)" ;;
    select_network) if [ -e reject ]; then echo FAIL; else echo OK; fi ;;
    save_config) if [ -e readonly ]; then echo FAIL; else echo OK; fi ;;
    *) echo OK ;;
esac
''')
    cli.chmod(0o700)
    driver = root / "driver.c"
    driver.write_text('''#include "wifi.h"
#include <time.h>
static long ms;
void radio_advance_ms(int delta) { ms += delta; }
int __wrap_clock_gettime(clockid_t clock, struct timespec *ts) {
    ts->tv_sec = ms / 1000;
    ts->tv_nsec = ms % 1000 * 1000000;
    return 0;
}
unsigned __wrap_sleep(unsigned secs) { radio_advance_ms(secs * 1000); return 0; }
int join_lab(int band, int heard) {
    wifi_net net = { .ssid="Lab", .bands=heard, .secured=true, .known=true };
    return wifi_join_network(&net, NULL, band);
}
int read_lab(void) {
    wifi_net net;
    return wifi_scan_take(&net, 1) == 1 && net.known && net.mhz == 5240 && net.only == WIFI_5 &&
           net.bands == (WIFI_24 | WIFI_5);
}
''')
    lib = root / "radio.so"
    subprocess.run(["cc", "-shared", "-fPIC", "-std=gnu11", "-D_GNU_SOURCE", "-Isrc",
                    f'-DWPA_CLI="{cli}"', f'-DWPA_SOCK="{root}"',
                    "-Wl,--wrap=clock_gettime", "-Wl,--wrap=sleep",
                    "src/wifi.c", "src/wifinow.c", "src/spawnread.c", "src/spawn.c", driver, "-o", lib], check=True)
    client = ctypes.CDLL(str(lib))
    (root / "freq").write_text("5180 5240\n")
    client.wifi_scan_start.restype = ctypes.c_bool
    client.wifi_dual_band.restype = ctypes.c_bool
    calls = root / "calls"

    def polled():
        """The scan's end: its questions are programs, looked at and never waited for"""
        for _ in range(2000):
            if state := client.wifi_scan_poll():
                return state
            time.sleep(0.005)
        raise AssertionError("the scan's questions have no end")

    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as server:
        server.bind(str(root / "wlan0"))
        server.settimeout(2)
        for reply, event, expect in (
            (b"OK\n", b"SCAN-RESULTS", 1),
            (b"FAIL-BUSY\n", b"SCAN-RESULTS", 1),
            (b"OK\n", b"SCAN-FAILED ret=-1", -1),
            (b"OK\n", b"TERMINATING", -1),
            (b"OK\n", None, -1),
        ):
            calls.write_text("")
            assert client.wifi_scan_start()
            msg, addr = server.recvfrom(256)
            assert msg == b"ATTACH"
            server.sendto(b"OK\n", addr)
            assert client.wifi_scan_poll() == 0
            assert server.recvfrom(256) == (b"SCAN", addr)
            server.sendto(reply, addr)
            server.sendto(b"<3>CTRL-EVENT-SCAN-STARTED", addr)
            assert client.wifi_scan_poll() == 0 and not calls.read_text()
            # Measured on an associated G350 RTL8821CU. No wall-clock sleep.
            client.radio_advance_ms(11630)
            assert client.wifi_scan_poll() == 0 and not calls.read_text()
            # The driver was busy and the supplicant scans again by itself
            server.sendto(b"<3>CTRL-EVENT-SCAN-FAILED ret=-16 retry=1", addr)
            assert client.wifi_scan_poll() == 0 and not calls.read_text()
            if event:
                server.sendto(b"<3>CTRL-EVENT-" + event, addr)
            else:
                client.radio_advance_ms(30000)
            assert polled() == expect
            assert server.recvfrom(256) == (b"DETACH", addr)
            assert client.read_lab() == (expect == 1)
            asked = calls.read_text().split("\n")
            assert ("get_network 7 freq_list" in asked) == (expect == 1)
        # A page left in the middle of the questions: the next scan has its own
        assert client.wifi_scan_start()
        msg, addr = server.recvfrom(256)
        server.sendto(b"OK\n", addr)
        client.wifi_scan_poll()
        server.recvfrom(256)
        server.sendto(b"OK\n", addr)
        server.sendto(b"<3>CTRL-EVENT-SCAN-RESULTS ", addr)
        while client.wifi_scan_poll() == 0 and "scan_results" not in calls.read_text():
            time.sleep(0.005)
        client.wifi_scan_cancel()
        assert server.recvfrom(256) == (b"DETACH", addr) and client.wifi_scan_poll() == -1
        assert client.wifi_scan_start()
        msg, addr = server.recvfrom(256)
        assert msg == b"ATTACH"
        server.sendto(b"OK\n", addr)
        client.wifi_scan_poll()
        assert server.recvfrom(256) == (b"SCAN", addr)
        server.sendto(b"OK\n", addr)
        server.sendto(b"<3>CTRL-EVENT-SCAN-RESULTS ", addr)
        assert polled() == 1 and client.read_lab()
    auto, low, high = 0, 1, 2
    both = low | high
    assert client.wifi_dual_band()
    (root / "single").touch()
    assert not client.wifi_dual_band()
    assert not client.join_lab(high, both)
    (root / "single").unlink()
    calls.write_text("")
    assert not client.join_lab(low, high) and not calls.read_text()
    (root / "freq").write_text("FAIL\n")
    (root / "associated").write_text("5240\n")
    calls.write_text("")
    assert client.join_lab(high, both)
    assert "set_network 7 freq_list 5180 5240\n" in calls.read_text()
    assert "save_config" in calls.read_text()
    (root / "freq").write_text("5180 5240\n")
    calls.write_text("")
    assert not client.join_lab(low, both)  # still on 5 GHz
    assert "save_config" not in calls.read_text()
    assert "set_network 7 freq_list 5180 5240\n" in calls.read_text()
    (root / "associated").write_text("2437\n")
    calls.write_text("")
    assert client.join_lab(low, both)
    assert "set_network 7 freq_list 2412 2437\n" in calls.read_text()
    assert "reassociate" in calls.read_text() and "save_config" in calls.read_text()
    (root / "freq").write_text("2412 2437\n")
    calls.write_text("")
    assert client.join_lab(auto, both)
    assert "set_network 7 freq_list 0\n" in calls.read_text()
    # A full or read-only card: joined all the same, and nothing taken back
    (root / "readonly").touch()
    (root / "freq").write_text("5180 5240\n")
    calls.write_text("")
    assert client.join_lab(auto, both)
    assert "save_config" in calls.read_text() and "remove_network" not in calls.read_text()
    assert "set_network 7 freq_list 5180 5240\n" not in calls.read_text()
    (root / "readonly").unlink()
    (root / "freq").write_text("2412 2437\n")
    (root / "reject").touch()
    calls.write_text("")
    assert not client.join_lab(auto, both)
    assert "set_network 7 freq_list 2412 2437\n" in calls.read_text()
    assert "save_config" not in calls.read_text()
    (root / "missing").touch()
    calls.write_text("")
    assert not client.join_lab(auto, both) and "add_network" not in calls.read_text()
    print("ok: 11.63 s scan, timeout, busy, unplug, 2.4 GHz, 5 GHz, Auto, rollback and missing credential")


def check_audio(root):
    # Run the launcher's real controller, bond, playback and card code.
    # Capture only the commands that would leave this process.
    probe = root / "resume.c"
    probe.write_text(r'''#include "bt.c"
#include <assert.h>
static int calls, late;
static const char *peer = "40:41:42:43:44:45";
long spawn_child(char *const argv[]) {
    assert(!strcmp(argv[0], BLUETOOTHCTL) && !strcmp(argv[1], "connect"));
    assert(!strcmp(argv[2], peer) && !argv[3]);
    calls++;
    return 2147483647; /* outside the Linux PID range */
}
bool spawn_ended(long pid, int *status) {
    *status = 1; /* headset unavailable */
    return true;
}
int spawn_capture(char *const argv[], char *out, size_t cap, int timeout) {
    bool info = false;
    for (int i = 0; argv[i]; i++) if (!strcmp(argv[i], "info")) info = true;
    snprintf(out, cap, "Connected: %s\nPaired: no\n", late && info && !--late ? "yes" : "no");
    return 0;
}
static void write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    assert(f && fputs(text, f) >= 0 && !fclose(f));
}
int main(int argc, char **argv) {
    if (argc == 2) { /* a launcher's start: did it ask for a connect? */
        assert(!setenv("USERDATA_PATH", ".", 1) && !setenv("ZYPEROS_USB_BT", "1", 1));
        bt_usb_follow("");
        return calls == atoi(argv[1]) ? 0 : 1;
    }
    const char *a = "10:11:12:13:14:15", *b = "20:21:22:23:24:25";
    const char *sink = "bt_40_41_42_43_44_45";
    char path[512], mac[BT_MAC_MAX];
    assert(!setenv("USERDATA_PATH", ".", 1) && !setenv("ZYPEROS_USB_BT", "1", 1));
    assert(audio_path(a, path, sizeof path) && !strchr(path, ':'));
    bt_usb_follow("");
    write_text(USB_CONTROLLER, a);
    bt_usb_follow(""); /* no last sink yet */
    bt_usb_follow("bt_40_41_42_43_44_45_extra");
    assert(!calls && access(path, F_OK) != 0);
    bt_usb_follow(sink);
    assert(audio_read(path, mac) && !strcmp(mac, peer));
    bt_usb_follow("");
    write_text(USB_CONTROLLER, b);
    bt_usb_follow(""); /* same peer has a bond on both */
    assert(!calls);
    write_text(USB_CONTROLLER, a);
    bt_usb_follow("");
    bt_usb_follow("");
    bt_usb_follow("");
    assert(calls == 1);
    bt_usb_follow(sink);
    assert(bt_disconnect(peer));
    bt_usb_follow(sink); /* late removal of the old PCM */
    assert(!unlink(USB_CONTROLLER));
    bt_usb_follow("");
    write_text(USB_CONTROLLER, a);
    bt_usb_follow("");
    assert(calls == 1 && access(path, F_OK) != 0);
    bt_usb_follow(sink);
    assert(bt_forget(peer) && access(path, F_OK) != 0);
    /* BlueZ says so a moment after bluetoothctl's connect came back */
    late = 3;
    assert(bt_connect(peer) == BT_OK && !late);
    write_text(path, "40:41:42:43:44:45x");
    assert(!unlink(USB_CONTROLLER));
    bt_usb_follow("");
    write_text(USB_CONTROLLER, a);
    bt_usb_follow("");
    write_text(path, peer);
    write_text("bonds/10:11:12:13:14:15/40:41:42:43:44:45/info", "[General]\nTrusted=false\n[LinkKey]\n");
    assert(!unlink(USB_CONTROLLER));
    bt_usb_follow("");
    write_text(USB_CONTROLLER, a);
    bt_usb_follow("");
    assert(calls == 1);
    return 0;
}
''')
    exe = root / "resume"
    for adapter in ("10:11:12:13:14:15", "20:21:22:23:24:25"):
        peer = root / "bonds" / adapter / "40:41:42:43:44:45"
        peer.mkdir(parents=True)
        (peer / "info").write_text("[General]\nTrusted=true\n[LinkKey]\n")
    subprocess.run(["cc", "-std=gnu11", "-D_GNU_SOURCE", "-Isrc", "-ffunction-sections",
                    '-DUSB_CONTROLLER="controller"', '-DBONDS="bonds"', "-fdata-sections",
                    "-Wl,--gc-sections", probe, "src/atomic.c", "src/i18n.c", "src/i18n_tables.c", "-o", exe], check=True)
    subprocess.run([exe], cwd=root, check=True)
    # The launcher ends for a port and starts again: the same controller has
    # not arrived twice. Plugged in again, it has.
    adapter, peer = "10:11:12:13:14:15", "40:41:42:43:44:45"
    (root / "bonds" / adapter / peer / "info").write_text("[General]\nTrusted=true\n[LinkKey]\n")
    (root / ("bt-audio-" + adapter.replace(":", "_"))).write_text(peer)
    for asked in ("1", "0", "0"):
        if asked == "1":
            (root / "controller.new").write_text(adapter)
            (root / "controller.new").replace(root / "controller")
        subprocess.run([exe, asked], cwd=root, check=True)
    (root / "controller.new").write_text(adapter)
    (root / "controller.new").replace(root / "controller")
    subprocess.run([exe, "1"], cwd=root, check=True)
    print("ok: USB audio selection, one connect, adapter swap, disconnect, forget and trust")


def check_built_in(root):
    # The Brick's and the Smart Pro S's path through the same bt_pair: a
    # bluetoothctl stopped at its deadline after BlueZ did the work leaves
    # the headset paired, and nothing is removed.
    probe = root / "builtin.c"
    probe.write_text(r'''#include "bt.c"
#include <assert.h>
static int removed;
int spawn_capture(char *const argv[], char *out, size_t cap, int timeout) {
    for (int i = 0; argv[i]; i++) if (!strcmp(argv[i], "remove")) removed++;
    snprintf(out, cap, "Paired: %s\nConnected: no\n", removed ? "no" : "yes");
    for (int i = 0; argv[i]; i++) if (!strcmp(argv[i], "info")) return 0;
    return -1;
}
int main(void) {
    assert(!unsetenv("ZYPEROS_USB_BT"));
    assert(bt_pair("40:41:42:43:44:45") == BT_OK && !removed);
    assert(bt_forget("40:41:42:43:44:45") && removed == 1);
    unlink("/tmp/zyperos_btpass"); /* launch.sh's request, no one's here */
    return 0;
}
''')
    peer = root / "built-in" / "10:11:12:13:14:15" / "40:41:42:43:44:45"
    peer.mkdir(parents=True)
    (peer / "info").write_text("[General]\nTrusted=true\n[LinkKey]\n")
    exe = root / "builtin"
    subprocess.run(["cc", "-std=gnu11", "-D_GNU_SOURCE", "-Isrc", "-ffunction-sections",
                    '-DBONDS="built-in"', "-fdata-sections", "-Wl,--gc-sections", probe,
                    "src/atomic.c", "src/i18n.c", "src/i18n_tables.c", "-o", exe], check=True)
    subprocess.run([exe], cwd=root, check=True)
    print("ok: built-in Bluetooth keeps a pairing whose bluetoothctl was stopped")


def check_trust(root):
    # BlueZ writes Trusted=true in an idle callback, after the D-Bus reply.
    # Test the production reader with real directory notifications and no
    # sleep between attaching the watch and committing the changes.
    probe = root / "trust.c"
    probe.write_text('''#include "bt.c"
int main(int argc, char **argv) {
    int fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    if (argc != 2 || fd < 0 || inotify_add_watch(fd, argv[1], IN_MOVED_TO | IN_DELETE_SELF) < 0)
        return 2;
    puts("watching");
    fflush(stdout);
    return trusted_on_disk(fd, ".", argv[1]) ? 0 : 1;
}
''')
    exe = root / "trust"
    subprocess.run(["cc", "-std=gnu11", "-D_GNU_SOURCE", "-Isrc", "-ffunction-sections",
                    "-fdata-sections", "-Wl,--gc-sections", probe, "-o", exe], check=True)
    peer = root / "10:11:12:13:14:15"
    peer.mkdir()
    for key in ("LinkKey", "LongTermKey"):
        (peer / "info").write_text(f"[General]\nTrusted=false\n[{key}]\n")
        with subprocess.Popen([exe, peer.name], cwd=root, stdout=subprocess.PIPE) as child:
            assert child.stdout.readline() == b"watching\n"
            (peer / "tmp").write_text("unrelated")
            (peer / "tmp").replace(peer / "ccc")
            (peer / "tmp").write_text(f"[General]\nTrusted=true\n[{key}]\n")
            (peer / "tmp").replace(peer / "info")
            assert child.wait(timeout=10) == 0
    print("ok: classic and LE trust committed by BlueZ, unrelated service updates ignored")


def check_stack(root):
    """The stack's stop, and On over what is left of one"""
    service = runpy.run_path("plastron/buildroot/package/usbrole/src/bluetooth")
    g, run = service["stop"].__globals__, root / "run"
    run.mkdir()
    g.update(RUN=run, END_S=0.3)

    def up(name, script):
        (root / name).write_text("#!/bin/sh\n" + script)
        (root / name).chmod(0o755)
        child = subprocess.Popen([root / name], start_new_session=True, stdout=subprocess.PIPE)
        assert child.stdout.readline() == b"up\n"
        stamp = Path(f"/proc/{child.pid}/stat").read_text().split()[21]
        (run / (name + ".pid")).write_text(f"{child.pid} {stamp}")
        return child

    stays = "trap '' TERM; echo up; while :; do sleep 1; done\n"
    child = up("usb-bt", stays)
    service["stop"]()
    assert child.wait(timeout=5) == -signal.SIGKILL and not list(run.glob("*.pid"))

    class Fresh(Exception):
        pass

    def fresh(card):
        raise Fresh

    g["restore"] = fresh
    names = service["SERVICES"]
    keep = "echo up; while :; do sleep 1; done\n"
    for left, controller, interactive, again in (
            (names[1:], False, True, True), (names[1:], False, False, True),
            (names, False, True, True), (names, True, True, False), (names, False, False, False)):
        children = [up(name, keep) for name in left]
        if controller:
            (run / "controller").write_text("10:11:12:13:14:15")
        try:
            service["start"](root / "none.json", interactive)
        except Fresh:
            assert again and not list(run.glob("*.pid"))
        else:
            assert not again and all(child.poll() is None for child in children)
            service["stop"]()
        for child in children:
            child.wait(timeout=5)
    print("ok: a program that will not end is killed, and On replaces a stack that is not whole or not ready")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch:
        check_bonds(Path(scratch))
        check_word(Path(scratch))
        if sys.platform.startswith("linux"):
            check_stack(Path(scratch))
            check_trust(Path(scratch))
            check_audio(Path(scratch))
            check_built_in(Path(scratch))
            check_wifi(Path(scratch))
        else:
            print("skipped: the stack, the trust, the sound, the built-in radio and the Wi-Fi, not on Linux")
