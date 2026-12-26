#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-pmhelper: res/portmaster/pm-install.py against a made-up PortMaster
release served from a folder (file:// addresses, which the installer takes
only with --source, as it does in these checks alone). No network, no device.

Each case starts from an empty Ports folder of its own:

- an install: PortMaster/ and PortMaster.sh in place, the status "done",
  nothing left of the staging folder
- a second run: done at once, nothing fetched
- PortMaster/ whole without its script: only the script put back
- an MD5, a SHA-256 or a size that does not match what is published: an
  error, nothing installed, nothing left behind
- a zip with a member outside PortMaster/: refused before anything is written
- a version.json that makes no sense, and one that is not there
- a PortMaster/ already there without its program keeps its runtimes
- a reinstall over a whole PortMaster/: a fresh copy, its runtimes, themes
  and waiting zips kept, its settings started over, the ports beside it
  untouched; one that fails leaves the old PortMaster/ as it was
- a run cut off mid-swap: the old PortMaster/ put back from the staging folder
- a run while another holds the lock: turned away

And with no network, from PortMaster's own release file in
Roms/Ports/PortMaster-offline, made up here as PortMaster makes them (a
makeself 2.5.0 header, then a gzip'd tar of PortMaster.zip, installer.sh
and, in the full one, runtimes.zip):

- the full installer: PortMaster in place, the runtimes in PortMaster/libs,
  "source card" said, the file on the card kept as it was, and neither the
  header nor installer.sh run
- the plain installer, and PortMaster.zip alone with its .md5 (and with an
  .md5 that does not match: refused)
- the full installer before the plain one when both are there
- a file cut short, a payload with a byte changed (its MD5 says so; with no
  MD5 in its header, gzip's CRC), a file that is no makeself archive, a
  runtime outside PortMaster/libs: an archive error, nothing installed,
  the file left as it was, nothing of the staging folder left
- a reinstall from it over a PortMaster with runtimes: the file's runtime
  replaces the old one of its name, the others stay
- an empty PortMaster-offline folder: the download, as before
- the folder and the files' names are src/pminstall.h's
"""
import ast
import fcntl
import gzip
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile

# python3 -I leaves this folder out of the path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scratch  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
HELPER = os.path.join(HERE, "..", "res", "portmaster", "pm-install.py")
VERSION = "2026.06.23-0015"

fails = 0


def check(cond, what):
    global fails
    if not cond:
        print("  FAIL " + what)
        fails += 1


def make_zip(path, members):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in members.items():
            if name.endswith("/"):
                z.writestr(zipfile.ZipInfo(name), "")
            else:
                z.writestr(name, data)


GOOD = {
    "PortMaster/": "",
    "PortMaster/pugwash": "#!/usr/bin/env python3\nprint('pugwash')\n",
    "PortMaster/PortMaster.sh": "#!/bin/bash\necho PortMaster\n",
    "PortMaster/version": VERSION + "\n",
    "PortMaster/libs/.gitkeep": "",
    "PortMaster/control.txt": "# PortMaster's own\n" * 200,
}


class Release:
    """version.json, the tag's API answer and PortMaster.zip, in a folder"""

    def __init__(self, root, members=GOOD, md5=None, sha=None, size=None, vjson=None):
        self.dir = os.path.join(root, "release")
        os.makedirs(os.path.join(self.dir, "api"), exist_ok=True)
        zpath = os.path.join(self.dir, "PortMaster.zip")
        make_zip(zpath, members)
        data = open(zpath, "rb").read()
        url = "file://" + zpath
        rel = {"version": VERSION, "url": url, "md5": md5 or hashlib.md5(data).hexdigest()}
        with open(os.path.join(self.dir, "version.json"), "w") as f:
            f.write(vjson if vjson is not None else
                    json.dumps({"stable": rel, "beta": rel, "alpha": rel}))
        tag = {"tag_name": VERSION, "assets": [
            {"name": "PortMaster.zip.md5", "size": 33, "digest": "sha256:" + "0" * 64},
            {"name": "PortMaster.zip", "size": size or len(data),
             "digest": "sha256:" + (sha or hashlib.sha256(data).hexdigest())}]}
        with open(os.path.join(self.dir, "api", VERSION), "w") as f:
            json.dump(tag, f)
        self.source = "file://" + os.path.join(self.dir, "version.json")
        self.api = "file://" + os.path.join(self.dir, "api") + "/"


def run(root, rel, ports=None, source=None, reinstall=False):
    ports = ports or os.path.join(root, "Ports")
    os.makedirs(ports, exist_ok=True)
    status = os.path.join(root, "pm", "status")
    p = subprocess.run([sys.executable, "-I", HELPER, "--ports", ports, "--status", status,
                        "--source", source or rel.source, "--api", rel.api] +
                       (["--reinstall"] if reinstall else []),
                       capture_output=True, text=True, timeout=60)
    st = {}
    if os.path.exists(status):
        for line in open(status):
            k, _, v = line.rstrip("\n").partition(" ")
            st[k] = v
    return p.returncode, st, p.stderr


def nothing_installed(ports):
    return (not os.path.exists(os.path.join(ports, "PortMaster")) and
            not os.path.exists(os.path.join(ports, "PortMaster.sh")) and
            not os.path.exists(os.path.join(ports, ".zyperos-portmaster")))


def case(name):
    root = scratch.folder("pmhelper-")
    return root


# ---- PortMaster's release files, made up --------------------------------------

OFFLINE = "PortMaster-offline"
RUNTIME = "mono-6.12.0.122-aarch64.squashfs"
# A runtime's bytes, as a squashfs's are: nothing gzip makes smaller, so a
# byte changed near the file's end lands in it
RUNTIME_BYTES = b"".join(hashlib.sha256(b"%d" % i).digest() for i in range(2048))


def zip_bytes(members):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in members.items():
            z.writestr(name, data)
    return b.getvalue()


def makeself(path, members, md5=True, marker=None):
    """A makeself 2.5.0 archive as PortMaster's do_release.sh makes them:
    the header's lines, skip= of them, then the gzip'd tar of `members`
    (name: bytes, each as ./name). The header would leave `marker` if it
    ever ran."""
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w") as t:
        for name, data in members.items():
            info = tarfile.TarInfo("./" + name)
            info.size = len(data)
            t.addfile(info, io.BytesIO(data))
    payload = gzip.compress(raw.getvalue())
    lines = [
        "#!/bin/sh",
        "# This script was generated using Makeself 2.5.0",
        "touch '%s'" % marker if marker else "true",
        "ORIG_UMASK=`umask`",
        'CRCsum="0000000000"',
        'MD5="%s"' % (hashlib.md5(payload).hexdigest() if md5 else "0" * 32),
        'SHA="%s"' % ("0" * 64),
        'SIGNATURE=""',
        'label="PortMaster Installer"',
        'script="./installer.sh"',
        'targetdir="pm_release"',
        'filesizes="%d"' % len(payload),
        'totalsize="%d"' % len(payload),
        'skip="SKIP"',
        'MS_Check() { offset=`head -n "$skip" "$1" | wc -c`; }',
        "exit 0",
    ]
    lines[13] = 'skip="%d"' % len(lines)
    with open(path, "wb") as f:
        f.write(("\n".join(lines) + "\n").encode() + payload)


def stage_offline(root, name, data):
    d = os.path.join(root, "Ports", OFFLINE)
    os.makedirs(d, exist_ok=True)
    path = os.path.join(d, name)
    with open(path, "wb") as f:
        f.write(data)
    return path


def full(root, name="Install.Full.PortMaster.sh", md5=True, runtimes=None):
    """PortMaster's full installer in the offline folder (PortMaster.zip,
    installer.sh, runtimes.zip; no runtimes.zip with runtimes=False): its
    path. Its header and its installer.sh would each leave root/ran if they
    ever ran."""
    d = os.path.join(root, "Ports", OFFLINE)
    os.makedirs(d, exist_ok=True)
    marker = os.path.join(root, "ran")
    members = {"PortMaster.zip": zip_bytes(GOOD),
               "installer.sh": ("#!/bin/bash\ntouch '%s'\nunzip -o PortMaster.zip\n" % marker).encode()}
    if runtimes is not False:
        members["runtimes.zip"] = zip_bytes(runtimes or {RUNTIME: RUNTIME_BYTES,
                                                          "love_11.5.squashfs": b"love" * 100})
    path = os.path.join(d, name)
    makeself(path, members, md5=md5, marker=marker)
    return path


def sha_of(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def offline_cases():
    """With no network: the source is a version.json that is not there, so a
    run that tried the download would end in a network error"""
    def nowhere(root):
        return "file://" + os.path.join(root, "no-network.json")

    # The full installer
    root = case("full")
    rel = Release(root)
    path = full(root)
    before = sha_of(path)
    rc, st, err = run(root, rel, source=nowhere(root))
    ports = os.path.join(root, "Ports")
    pm = os.path.join(ports, "PortMaster")
    check(rc == 0 and st.get("state") == "done" and st.get("source") == "card" and st.get("version") == VERSION,
          "the full installer on the card installs with no network: rc %s %s %s" % (rc, st, err[-400:]))
    check(os.path.isfile(os.path.join(pm, "pugwash")) and
          open(os.path.join(ports, "PortMaster.sh")).read() == GOOD["PortMaster/PortMaster.sh"],
          "PortMaster and its launcher script in place, from the file")
    check(open(os.path.join(pm, "libs", RUNTIME), "rb").read() == RUNTIME_BYTES and
          os.path.isfile(os.path.join(pm, "libs", "love_11.5.squashfs")),
          "the runtimes land in PortMaster/libs")
    check(os.path.isfile(path) and sha_of(path) == before, "the file on the card is kept as it was")
    check(not os.path.exists(os.path.join(root, "ran")), "neither its header nor installer.sh ran")
    check(not os.path.exists(os.path.join(ports, ".zyperos-portmaster")), "no staging folder left")
    check("the file on the card" in err and "md5 matches" in err, "the log says which path ran, MD5 checked")

    # A reinstall from it over a PortMaster with runtimes: the file's runtime
    # replaces the old one of its name, the others stay
    with open(os.path.join(pm, "libs", RUNTIME), "wb") as f:
        f.write(b"an old runtime")
    with open(os.path.join(pm, "libs", "godot_4.3.squashfs"), "wb") as f:
        f.write(b"another runtime")
    rc, st, err = run(root, rel, source=nowhere(root), reinstall=True)
    check(rc == 0 and st.get("state") == "done" and st.get("kind") == "reinstall" and st.get("source") == "card",
          "a reinstall from the file: %s %s" % (st, err[-300:]))
    check(open(os.path.join(pm, "libs", RUNTIME), "rb").read() == RUNTIME_BYTES,
          "the file's runtime replaces the old one of its name, as PortMaster's unzip -o does")
    check(open(os.path.join(pm, "libs", "godot_4.3.squashfs"), "rb").read() == b"another runtime",
          "and a runtime the file has not stays")
    shutil.rmtree(root)

    # The plain installer, and the full one first when both are there
    root = case("plain")
    rel = Release(root)
    full(root, name="Install.PortMaster.sh", runtimes=False)
    rc, st, err = run(root, rel, source=nowhere(root))
    pm = os.path.join(root, "Ports", "PortMaster")
    check(rc == 0 and st.get("state") == "done" and st.get("source") == "card" and
          os.path.isfile(os.path.join(pm, "pugwash")) and
          not any(n.endswith(".squashfs") for n in os.listdir(os.path.join(pm, "libs"))),
          "the plain installer: PortMaster, no runtimes: %s %s" % (st, err[-300:]))
    shutil.rmtree(pm)
    full(root)
    rc, st, err = run(root, rel, source=nowhere(root))
    check(rc == 0 and os.path.isfile(os.path.join(pm, "libs", RUNTIME)) and "Install.Full.PortMaster.sh" in err,
          "the full installer before the plain one: %s" % err[-300:])
    shutil.rmtree(root)

    # PortMaster.zip alone, with its .md5, and with one that does not match
    for good in (True, False):
        root = case("zip")
        rel = Release(root)
        data = zip_bytes(GOOD)
        path = stage_offline(root, "PortMaster.zip", data)
        md5 = hashlib.md5(data).hexdigest() if good else "0123456789abcdef" * 2
        stage_offline(root, "PortMaster.zip.md5", ("%s  PortMaster.zip\n" % md5).encode())
        rc, st, err = run(root, rel, source=nowhere(root))
        ports = os.path.join(root, "Ports")
        if good:
            check(rc == 0 and st.get("state") == "done" and st.get("source") == "card" and
                  os.path.isfile(os.path.join(ports, "PortMaster", "pugwash")) and os.path.isfile(path),
                  "PortMaster.zip alone, its .md5 matching: installed, the zip kept: %s %s" % (st, err[-300:]))
        else:
            check(rc == 2 and st.get("error") == "archive" and nothing_installed(ports) and os.path.isfile(path),
                  "PortMaster.zip whose .md5 does not match: refused, nothing installed: %s" % st)
        shutil.rmtree(root)

    # Files that are not whole, or not PortMaster's: an archive error, nothing
    # installed, the file as it was, nothing staged left
    def refused(what, make, said):
        root = case(what)
        rel = Release(root)
        path = make(root)
        before = sha_of(path)
        rc, st, err = run(root, rel, source=nowhere(root))
        ports = os.path.join(root, "Ports")
        check(rc == 2 and st.get("state") == "error" and st.get("error") == "archive" and
              st.get("source") == "card" and said in err,
              "%s is an archive error, said as one: %s %s" % (what, st, err[-300:]))
        check(nothing_installed(ports) and os.path.isfile(path) and sha_of(path) == before and
              not os.path.exists(os.path.join(root, "ran")),
              "%s: nothing installed, nothing run, the file left as it was" % what)
        shutil.rmtree(root)

    def cut(root):
        path = full(root)
        with open(path, "r+b") as f:
            f.truncate(os.path.getsize(path) - 1000)
        return path

    def flip(path, at):
        with open(path, "r+b") as f:
            f.seek(at)
            b = f.read(1)
            f.seek(-1, 1)
            f.write(bytes([b[0] ^ 0x55]))
        return path

    def payload_at(path):
        head = open(path, "rb").read(4096)
        return os.path.getsize(path) - int(re.search(rb'^filesizes="(\d+)"', head, re.M).group(1))

    def stamped(root):
        # A byte of gzip's own header (its time stamp), which gzip reads
        # past: only the MD5 can tell
        path = full(root)
        return flip(path, payload_at(path) + 5)

    def damaged(root):
        # A byte of the compressed runtimes, with no MD5 in the header:
        # gzip's CRC tells
        path = full(root, md5=False)
        return flip(path, os.path.getsize(path) - 3000)

    def not_makeself(root):
        return stage_offline(root, "Install.Full.PortMaster.sh", b"#!/bin/sh\necho hello\n" * 40)

    def evil_runtime(root):
        return full(root, runtimes={"../evil.squashfs": b"x", RUNTIME: b"y"})

    refused("a file cut short", cut, "cut short")
    refused("a payload with a byte changed", stamped, "its header says")
    refused("a changed payload with no MD5 in its header", damaged, "CRC check failed")
    refused("a file that is no makeself archive", not_makeself, "not a makeself archive")
    refused("a runtime outside PortMaster/libs", evil_runtime, "outside PortMaster/libs")

    # An empty folder: the download, as before
    root = case("empty")
    rel = Release(root)
    os.makedirs(os.path.join(root, "Ports", OFFLINE))
    rc, st, err = run(root, rel)
    check(rc == 0 and st.get("state") == "done" and "source" not in st and "sha256 and md5 match" in err,
          "an empty PortMaster-offline folder: the download, as before: %s" % st)
    shutil.rmtree(root)

    # The page's names are these (src/pminstall.h)
    header = open(os.path.join(HERE, "..", "src", "pminstall.h")).read()
    d = re.search(r'#define PM_OFFLINE_DIR "([^"]+)"', header)
    f = re.search(r'#define PM_OFFLINE_FILES ((?:\s*"[^"]+",?\s*\\?)+)', header)
    names = tuple(re.findall(r'"([^"]+)"', f.group(1))) if f else ()
    spec = {}
    for line in open(HELPER):
        for key in ("OFFLINE_DIR", "OFFLINE_FILES"):
            if line.startswith(key + " = "):
                spec[key] = ast.literal_eval(line.split(" = ", 1)[1].strip())
    check(d is not None and d.group(1) == spec.get("OFFLINE_DIR") and names == spec.get("OFFLINE_FILES"),
          "src/pminstall.h names the folder and files pm-install.py reads: %s %s" % (d and d.group(1), names))


def main():
    print("check-pmhelper:")

    # An install
    root = case("install")
    rel = Release(root)
    rc, st, err = run(root, rel)
    ports = os.path.join(root, "Ports")
    check(rc == 0 and st.get("state") == "done" and st.get("version") == VERSION,
          "an install ends done, with the version: rc %s %s %s" % (rc, st, err[-300:]))
    check(os.path.isfile(os.path.join(ports, "PortMaster", "pugwash")), "PortMaster/pugwash in place")
    check(open(os.path.join(ports, "PortMaster.sh")).read() == GOOD["PortMaster/PortMaster.sh"],
          "PortMaster.sh at the top of Ports, PortMaster's own")
    check(os.path.isfile(os.path.join(ports, "PortMaster", "PortMaster.sh")),
          "and PortMaster/ keeps its own copy")
    check(not os.path.exists(os.path.join(ports, ".zyperos-portmaster")), "no staging folder left")
    check("sha256 and md5 match" in err, "the SHA-256 and the MD5 were both checked")

    # A second run: done at once, nothing fetched (the release is gone)
    shutil.rmtree(rel.dir)
    rc, st, err = run(root, rel)
    check(rc == 0 and st.get("state") == "done", "a second run is done at once")

    # The script lost, the folder whole: only the script put back
    os.unlink(os.path.join(ports, "PortMaster.sh"))
    rc, st, err = run(root, rel)
    check(rc == 0 and st.get("state") == "done" and
          os.path.isfile(os.path.join(ports, "PortMaster.sh")), "a lost PortMaster.sh is put back")
    shutil.rmtree(root)

    # What was published does not match
    for what, kw in (("an MD5", {"md5": "0" * 32}), ("a SHA-256", {"sha": "1" * 64}),
                     ("a size", {"size": 12345})):
        root = case(what)
        rel = Release(root, **kw)
        rc, st, err = run(root, rel)
        ports = os.path.join(root, "Ports")
        check(rc == 2 and st.get("state") == "error" and st.get("error") == "checksum",
              "%s that does not match is a checksum error: %s %s" % (what, rc, st))
        check(nothing_installed(ports), "%s that does not match installs nothing" % what)
        shutil.rmtree(root)

    # A member outside PortMaster/
    for bad in ("evil.sh", "PortMaster/../evil.sh", "/etc/evil"):
        root = case("member")
        members = dict(GOOD)
        members[bad] = "rm -rf /\n"
        rel = Release(root, members=members)
        rc, st, err = run(root, rel)
        ports = os.path.join(root, "Ports")
        check(rc == 2 and st.get("error") == "unpack", "a member %r is refused: %s %s" % (bad, rc, st))
        check(nothing_installed(ports) and not os.path.exists(os.path.join(root, "evil.sh")),
              "and nothing of it is written (%r)" % bad)
        shutil.rmtree(root)

    # No program in the zip
    root = case("noprog")
    members = {k: v for k, v in GOOD.items() if k != "PortMaster/pugwash"}
    rel = Release(root, members=members)
    rc, st, err = run(root, rel)
    check(rc == 2 and st.get("error") == "unpack" and nothing_installed(os.path.join(root, "Ports")),
          "a zip without PortMaster's program is refused")
    shutil.rmtree(root)

    # A release list that makes no sense, and one that is not there
    for what, vjson, code in (("not JSON", "<html>", "release"),
                              ("no stable", json.dumps({"beta": {}}), "release"),
                              ("an odd md5", json.dumps({"stable": {"version": VERSION,
                               "url": "file:///x/PortMaster.zip", "md5": "nope"}}), "release")):
        root = case(what)
        rel = Release(root, vjson=vjson)
        rc, st, err = run(root, rel)
        check(rc == 2 and st.get("error") == code, "a version.json %s is a %s error: %s" % (what, code, st))
        shutil.rmtree(root)
    root = case("missing")
    rel = Release(root)
    rc, st, err = run(root, rel, source="file://" + os.path.join(root, "nothing.json"))
    check(rc == 2 and st.get("error") == "network", "no version.json is a network error: %s" % st)
    shutil.rmtree(root)

    # A PortMaster/ without its program: its runtimes are kept
    root = case("runtimes")
    rel = Release(root)
    ports = os.path.join(root, "Ports")
    os.makedirs(os.path.join(ports, "PortMaster", "libs"))
    with open(os.path.join(ports, "PortMaster", "libs", "mono-6.12.squashfs"), "w") as f:
        f.write("a runtime")
    with open(os.path.join(ports, "PortMaster", "stale.txt"), "w") as f:
        f.write("old")
    rc, st, err = run(root, rel)
    check(rc == 0 and st.get("state") == "done", "an install over a folder of runtimes: %s" % st)
    check(open(os.path.join(ports, "PortMaster", "libs", "mono-6.12.squashfs")).read() == "a runtime",
          "its runtime kept")
    check(not os.path.exists(os.path.join(ports, "PortMaster", "stale.txt")),
          "and the rest of the old folder gone")
    shutil.rmtree(root)

    # A reinstall over a whole PortMaster/, as a self-update left it: a newer
    # program, its own launcher script, settings, a runtime and its .md5, a
    # downloaded theme, a zip waiting in autoinstall/; and a port beside it
    root = case("reinstall")
    rel = Release(root)
    ports = os.path.join(root, "Ports")
    pm = os.path.join(ports, "PortMaster")

    def put(rel_path, text):
        path = os.path.join(ports, rel_path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write(text)

    put("PortMaster/pugwash", "#!/usr/bin/env python3\nraise SystemExit('broken update')\n")
    put("PortMaster/PortMaster.sh", "#!/bin/bash\necho the update's own\n")
    put("PortMaster/version", "2026.11.12-1059\n")
    put("PortMaster/config/config.json", '{"theme": "Broken", "release_channel": "beta"}')
    put("PortMaster/libs/mono-6.12.squashfs", "a runtime")
    put("PortMaster/libs/mono-6.12.squashfs.md5", "0123 mono-6.12.squashfs")
    put("PortMaster/libs/stray.txt", "not a runtime")
    put("PortMaster/themes/Stardew/theme.json", "{}")
    put("PortMaster/autoinstall/waiting.zip", "a port to install")
    put("PortMaster.sh", "#!/bin/bash\necho the old launcher script\n")
    put("Doukutsu-rs.sh", "#!/bin/bash\necho port\n")
    put("doukutsu-rs/data/save.dat", "a save")
    rc, st, err = run(root, rel, reinstall=True)
    check(rc == 0 and st.get("state") == "done" and st.get("kind") == "reinstall" and
          st.get("version") == VERSION, "a reinstall ends done, said as one: %s %s %s" % (rc, st, err[-300:]))
    check(open(os.path.join(pm, "pugwash")).read() == GOOD["PortMaster/pugwash"],
          "the reinstall puts the release's program in place")
    check(open(os.path.join(ports, "PortMaster.sh")).read() == GOOD["PortMaster/PortMaster.sh"],
          "and the release's launcher script at the top of Ports")
    check(not os.path.exists(os.path.join(pm, "config")), "its settings start over")
    check(open(os.path.join(pm, "libs", "mono-6.12.squashfs")).read() == "a runtime" and
          os.path.isfile(os.path.join(pm, "libs", "mono-6.12.squashfs.md5")),
          "a runtime and its .md5 kept")
    check(not os.path.exists(os.path.join(pm, "libs", "stray.txt")), "what is not a runtime is not")
    check(os.path.isfile(os.path.join(pm, "themes", "Stardew", "theme.json")), "a downloaded theme kept")
    check(os.path.isfile(os.path.join(pm, "autoinstall", "waiting.zip")), "a waiting zip kept")
    check(open(os.path.join(ports, "doukutsu-rs", "data", "save.dat")).read() == "a save" and
          os.path.isfile(os.path.join(ports, "Doukutsu-rs.sh")), "the port and its save untouched")
    check(not os.path.exists(os.path.join(ports, ".zyperos-portmaster")), "no staging folder left")

    # A reinstall that fails leaves the PortMaster on the card as it was
    shutil.rmtree(rel.dir)
    bad = Release(root, md5="0" * 32)
    before = open(os.path.join(pm, "pugwash")).read()
    rc, st, err = run(root, bad, reinstall=True)
    check(rc == 2 and st.get("error") == "checksum" and st.get("kind") == "reinstall",
          "a reinstall that does not match is a checksum error: %s %s" % (rc, st))
    check(open(os.path.join(pm, "pugwash")).read() == before and
          os.path.isfile(os.path.join(pm, "libs", "mono-6.12.squashfs")),
          "and the PortMaster on the card is as it was")
    shutil.rmtree(root)

    # A run cut off mid-swap: the old PortMaster/ is in the staging folder and
    # none in place. The next run puts it back before anything else
    root = case("midswap")
    rel = Release(root)
    ports = os.path.join(root, "Ports")
    old = os.path.join(ports, ".zyperos-portmaster", "old")
    os.makedirs(os.path.join(old, "libs"))
    with open(os.path.join(old, "pugwash"), "w") as f:
        f.write("the old program")
    with open(os.path.join(old, "PortMaster.sh"), "w") as f:
        f.write("#!/bin/bash\n")
    with open(os.path.join(old, "libs", "love_11.5.squashfs"), "w") as f:
        f.write("a runtime")
    shutil.rmtree(rel.dir)
    rc, st, err = run(root, rel)
    check(rc == 0 and st.get("state") == "done" and
          open(os.path.join(ports, "PortMaster", "pugwash")).read() == "the old program" and
          os.path.isfile(os.path.join(ports, "PortMaster", "libs", "love_11.5.squashfs")) and
          not os.path.exists(os.path.join(ports, ".zyperos-portmaster")),
          "a run cut off mid-swap: the old PortMaster put back: %s %s" % (rc, st))
    shutil.rmtree(root)

    # Another run holds the lock
    root = case("lock")
    rel = Release(root)
    os.makedirs(os.path.join(root, "pm"))
    with open(os.path.join(root, "pm", "lock"), "w") as held:
        fcntl.flock(held, fcntl.LOCK_EX)
        rc, st, err = run(root, rel)
    check(rc == 3 and nothing_installed(os.path.join(root, "Ports")), "a second run at once is turned away")
    shutil.rmtree(root)

    offline_cases()

    if fails:
        print("check-pmhelper: %d failure(s)" % fails)
        return 1
    print("check-pmhelper: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
