#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""pm-install: puts the official PortMaster on the card, for the Ports shelf.

    python3 -I pm-install.py --ports /mnt/SDCARD/Roms/Ports [--reinstall]

The launcher (src/main.c, pm_install_screen) starts it when PortMaster is not
on the card and the player asks for it, and draws what it writes to the
status file (src/pminstall.h reads it). Nothing is drawn here.

--reinstall puts a fresh copy over a PortMaster that is on the card: Reinstall
PortMaster, on its details page and on the page that says it did not start.
The same steps as an install; what is kept of the old folder is below (4).

What it does, as PortMaster's own Install.PortMaster.sh does on a system it
does not know (tools/installer.sh in PortsMaster/PortMaster-GUI), with the
download added:

1. Reads version.json from PortMaster's latest GitHub release: the stable
   release's version, PortMaster.zip's address and its MD5. Stable, as
   PortMaster's installers and ROCKNIX ship; PortMaster then updates itself
   on the channel that release names.
2. Asks GitHub's API for that release's PortMaster.zip: its size and the
   SHA-256 GitHub keeps for it. When the API does not answer (it allows 60
   requests an hour from one address), the MD5 alone is checked.
3. Downloads it over HTTPS, checked against the system's root certificates,
   into a folder of its own under Roms/Ports, and checks the size, the
   SHA-256 and the MD5. A download that matches none of what was published is
   thrown away, never unpacked.
4. Unpacks it there, beside the Ports, and only then moves PortMaster/ into
   place: a cut-off install never leaves half a PortMaster where the shelf
   would run it. A PortMaster/ already there (a copied folder of runtimes, or
   the one a reinstall replaces) keeps what is the player's rather than
   PortMaster's: its runtimes, libs/*.squashfs, as PortMaster's own installer
   keeps them, the themes it downloaded, and the zips waiting in its
   autoinstall/. Its settings, config/, start over: a setting or a cached
   list that stops PortMaster starting is what a reinstall is for. The ports
   themselves, their scripts and folders beside PortMaster/ with their saves
   in them, are never touched.
5. Puts PortMaster.sh at the top of Roms/Ports, where the Ports shelf lists
   it, as the generic installer does (it copies; PortMaster/ keeps its own).

PortMaster's control.txt and its per-system files for ZyperOS are not
written here: launch.sh copies them in before every port, PortMaster's own
window among them, because PortMaster's updates write their own.

With no network: from a file on the card. A handheld with no Wi-Fi (many
have none, or no adapter) gets PortMaster from one of PortMaster's own
release files in Roms/Ports/PortMaster-offline (OFFLINE_DIR), put there by
ZyperOS Installer's "PortMaster for use without Wi-Fi" or by hand over File
Transfer. When that folder holds one, it is used instead of the download,
network or not, and the status says so (source card):

- Install.Full.PortMaster.sh: PortMaster and the runtimes most ports need,
  for aarch64. Install.PortMaster.sh: PortMaster alone. Both are makeself
  archives: a shell header whose skip= line says how many of its lines come
  before the payload, filesizes= the payload's size, MD5= its MD5; then a
  gzip'd tar of PortMaster.zip, installer.sh and, in the full one,
  runtimes.zip. The header is read as data, never run (makeself's own
  MS_Check finds the payload the same way); a file whose size is not the
  header's plus the payload's is cut short or not PortMaster's, and is
  refused before anything is written. One pass over the payload checks its
  MD5 (and gzip's own CRC) while PortMaster.zip and runtimes.zip are taken
  out of it into the staging folder. installer.sh is never run: on a system
  it does not know it unzips PortMaster.zip over the Ports folder with its
  own control.txt, where ZyperOS's goes.
- PortMaster.zip: the zip alone, checked against PortMaster.zip.md5 when
  that is beside it.

PortMaster.zip is then tested whole (every member's CRC) and unpacked as a
download is (4, 5 above), and runtimes.zip is unpacked into PortMaster/libs,
as PortMaster's own installer.sh does it (its members are the runtimes'
.squashfs files; their CRCs are checked as they are written). The file on
the card is kept: it is the player's, and Reinstall PortMaster uses it
again with no network. Deleting the folder makes Install download again.

The status file, a "key value" line each, replaced whole as it changes:

    state checking|reading|downloading|verifying|unpacking|done|error
    kind reinstall               a --reinstall run (an install says none)
    source card                  installing from the file on the card
    version 2026.06.23-0015      the release, once known
    total N                      bytes: the download, the file on the card
                                 being read, or what unpacks
    done N                       of them so far
    error network|download|checksum|space|unpack|release|archive|internal
                                 archive: the file on the card is cut short,
                                 damaged or not PortMaster's
    need N                       with error space: the bytes it needed free
    time T                       unix seconds

Exit status: 0 installed (or already there), 2 failed (the status file says
why), 3 another copy is running.
"""
import argparse
import contextlib
import fcntl
import gzip
import hashlib
import io
import json
import os
import re
import shutil
import signal
import ssl
import sys
import tarfile
import time
import urllib.error
import urllib.request
import zipfile
import zlib

SOURCE = "https://github.com/PortsMaster/PortMaster-GUI/releases/latest/download/version.json"
API = "https://api.github.com/repos/PortsMaster/PortMaster-GUI/releases/tags/"
# Where a stable release's zip may come from: PortMaster's own releases. A
# version.json naming anywhere else is not followed (unless --source was
# given, for the checks).
RELEASES = "https://github.com/PortsMaster/PortMaster-GUI/releases/download/"
ZIP_NAME = "PortMaster.zip"
CACERT = "/etc/ssl/certs/ca-certificates.crt"
STAGE = ".zyperos-portmaster"       # under Roms/Ports: dot folders are no port
# Room on the card beyond the zip and what it unpacks to: PortMaster unpacks
# its own pylibs.zip (11 MB, about 30 once out) the first time it runs.
MARGIN = 64 << 20
TIMEOUT = 30                        # seconds without a byte: the network is gone
AGENT = "ZyperOS-PortMaster-installer"
# The file on the card, for no network: the folder under Roms/Ports, and
# PortMaster's own release files it may hold, by their own names, the first
# there used. src/pminstall.h has the same (PM_OFFLINE_DIR,
# PM_OFFLINE_FILES), for the page; check-pmhelper holds the two together.
# A folder of the Ports shelf's is never looked into for ports
# (src/library.c), and File Transfer reaches it (Roms).
OFFLINE_DIR = "PortMaster-offline"
OFFLINE_FILES = ("Install.Full.PortMaster.sh", "Install.PortMaster.sh", "PortMaster.zip")
RUNTIMES = "runtimes.zip"
# makeself's header is about 28 KB (2.5.0); its fields are in the first lines
HEADER_MAX = 256 << 10
NO_MD5 = "0" * 32                   # makeself's word for "not computed"
NO_SHA = "0" * 64

status = {}
status_path = None
last_write = 0.0


def log(msg):
    print("pm-install: " + msg, file=sys.stderr, flush=True)


def write_status(force=False, **kv):
    """The status file, replaced whole, at most five times a second unless
    the state changes: the launcher reads it four times a second."""
    global last_write
    status.update(kv)
    status["time"] = int(time.time())
    now = time.monotonic()
    if not force and now - last_write < 0.2:
        return
    last_write = now
    tmp = status_path + ".tmp"
    with open(tmp, "w") as f:
        for k in ("state", "kind", "source", "version", "total", "done", "error", "need", "time"):
            if k in status:
                f.write("%s %s\n" % (k, status[k]))
    os.replace(tmp, status_path)


def state(name, **kv):
    for k in ("total", "done", "error", "need"):
        status.pop(k, None)
    write_status(force=True, state=name, **kv)


class Failed(Exception):
    def __init__(self, code, detail, need=None):
        super().__init__(detail)
        self.code, self.need = code, need


class Opener:
    """HTTPS only, against the system's root certificates, redirects
    included (GitHub's downloads redirect to its object store). --source
    lets a check serve plain http or file:// instead."""

    def __init__(self, cacert, testing):
        if testing:
            ctx = ssl.create_default_context()
        elif os.path.exists(cacert):
            ctx = ssl.create_default_context(cafile=cacert)
        else:
            ctx = ssl.create_default_context()
        self.testing = testing
        parent = self

        class Redirect(urllib.request.HTTPRedirectHandler):
            def redirect_request(self, req, fp, code, msg, headers, newurl):
                if not parent.testing and not newurl.startswith("https://"):
                    raise Failed("download", "redirected off HTTPS: " + newurl)
                return super().redirect_request(req, fp, code, msg, headers, newurl)

        self.opener = urllib.request.build_opener(
            urllib.request.HTTPSHandler(context=ctx), Redirect)

    def open(self, url, accept=None):
        if not self.testing and not url.startswith("https://"):
            raise Failed("release", "not HTTPS: " + url)
        req = urllib.request.Request(url, headers={"User-Agent": AGENT})
        if accept:
            req.add_header("Accept", accept)
        return self.opener.open(req, timeout=TIMEOUT)

    def json(self, url, accept=None, code="network"):
        try:
            with self.open(url, accept) as r:
                return json.loads(r.read(1 << 20).decode("utf-8"))
        except Failed:
            raise
        except (urllib.error.URLError, OSError) as e:
            raise Failed(code, "%s: %s" % (url, e))
        except ValueError as e:
            raise Failed("release", "%s: not JSON: %s" % (url, e))


def release_info(op, source, api, channel, testing):
    """The release to install: version, zip address, MD5, and the size and
    SHA-256 when GitHub's API tells them."""
    data = op.json(source)
    rel = data.get(channel) if isinstance(data, dict) else None
    if not isinstance(rel, dict):
        raise Failed("release", "version.json has no %s release" % channel)
    version, url, md5 = rel.get("version"), rel.get("url"), rel.get("md5")
    if not (isinstance(version, str) and isinstance(url, str) and isinstance(md5, str)):
        raise Failed("release", "version.json's %s release lacks a version, url or md5" % channel)
    version, md5 = version.strip(), md5.strip().lower()
    if not version or len(version) > 31 or any(c.isspace() for c in version):
        raise Failed("release", "an odd version: %r" % version)
    if len(md5) != 32 or any(c not in "0123456789abcdef" for c in md5):
        raise Failed("release", "an odd md5: %r" % md5)
    if not testing and not (url.startswith(RELEASES) and url.endswith("/" + ZIP_NAME)):
        raise Failed("release", "the zip is not PortMaster's own: " + url)
    info = {"version": version, "url": url, "md5": md5, "size": None, "sha256": None}
    if api:
        try:
            tag = op.json(api + urllib.request.quote(version), "application/vnd.github+json")
            for a in tag.get("assets", []) if isinstance(tag, dict) else []:
                if a.get("name") != ZIP_NAME:
                    continue
                if isinstance(a.get("size"), int) and a["size"] > 0:
                    info["size"] = a["size"]
                d = a.get("digest")
                if isinstance(d, str) and d.startswith("sha256:") and len(d) == 71:
                    info["sha256"] = d[7:].lower()
        except Failed as e:
            log("GitHub's API did not answer (%s): the MD5 alone is checked" % e)
    log("PortMaster %s, %s, md5 %s, sha256 %s, %s bytes" %
        (version, url, md5, info["sha256"] or "unknown", info["size"] or "unknown"))
    return info


def free_bytes(path):
    return shutil.disk_usage(path).free


def download(op, info, dest):
    """The zip, into `dest`, with the size, SHA-256 and MD5 checked."""
    md5, sha = hashlib.md5(), hashlib.sha256()
    got = 0
    try:
        with op.open(info["url"]) as r, open(dest, "wb") as f:
            length = r.headers.get("Content-Length")
            length = int(length) if length and length.isdigit() else None
            total = info["size"] or length
            if info["size"] and length and length != info["size"]:
                raise Failed("checksum", "the server sends %d bytes, the release has %d" %
                             (length, info["size"]))
            if total:
                need = total + MARGIN
                if free_bytes(os.path.dirname(dest)) < need:
                    raise Failed("space", "not room for the download", need)
            state("downloading", version=info["version"], total=total or 0, done=0)
            while True:
                chunk = r.read(64 << 10)
                if not chunk:
                    break
                f.write(chunk)
                md5.update(chunk)
                sha.update(chunk)
                got += len(chunk)
                if total and got > total:
                    raise Failed("checksum", "more than the %d bytes published" % total)
                write_status(done=got)
            f.flush()
            os.fsync(f.fileno())
    except Failed:
        raise
    except (urllib.error.URLError, OSError) as e:
        raise Failed("download", "%s after %d bytes: %s" % (info["url"], got, e))
    write_status(force=True, done=got)
    state("verifying", version=info["version"])
    want = info["size"] or length
    if want and got != want:
        raise Failed("download", "%d of %d bytes" % (got, want))
    if info["sha256"] and sha.hexdigest() != info["sha256"]:
        raise Failed("checksum", "sha256 %s, published %s" % (sha.hexdigest(), info["sha256"]))
    if md5.hexdigest() != info["md5"]:
        raise Failed("checksum", "md5 %s, published %s" % (md5.hexdigest(), info["md5"]))
    log("downloaded %d bytes, %s" % (got, "sha256 and md5 match" if info["sha256"] else "md5 matches"))


def safe_member(name):
    """A zip member's path as parts under PortMaster/, or None when it would
    land anywhere else (absolute, .., or outside PortMaster/)."""
    if "\\" in name or name.startswith("/") or "\0" in name:
        return None
    parts = [p for p in name.split("/") if p]
    if not parts or parts[0] != "PortMaster" or any(p in (".", "..") for p in parts):
        return None
    return parts


def safe_runtime(name):
    """A runtimes.zip member's path as parts under PortMaster/libs, or None
    when it would land anywhere else (absolute, ..)."""
    if "\\" in name or name.startswith("/") or "\0" in name:
        return None
    parts = [p for p in name.split("/") if p]
    if not parts or any(p in (".", "..") for p in parts):
        return None
    return parts


def unzip_into(z, members, where, done):
    """Each member into the folder `where(member)` names, its CRC checked
    as zipfile reads it to its end; `done` the bytes so far, returned with
    these added"""
    for m in members:
        path = where(m)
        if m.is_dir():
            os.makedirs(path, exist_ok=True)
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        try:
            with z.open(m) as src, open(path, "wb") as dst:
                while True:
                    chunk = src.read(256 << 10)
                    if not chunk:
                        break
                    dst.write(chunk)
                    done += len(chunk)
                    write_status(done=done)
        except (zipfile.BadZipFile, OSError, RuntimeError) as e:
            raise Failed("unpack", "%s: %s" % (m.filename, e))
    return done


def unpack(zpath, into, version, runtimes=None):
    """PortMaster.zip into `into`/PortMaster, every member checked first;
    and runtimes.zip, when there is one, into its libs/ (PortMaster's own
    installer.sh unzips it there), one bar for both."""
    try:
        z = zipfile.ZipFile(zpath)
    except (zipfile.BadZipFile, OSError) as e:
        raise Failed("unpack", "not a zip: %s" % e)
    with z:
        members = z.infolist()
        for m in members:
            if safe_member(m.filename) is None:
                raise Failed("unpack", "a member outside PortMaster/: %r" % m.filename)
        if not any(m.filename == "PortMaster/pugwash" for m in members):
            raise Failed("unpack", "no PortMaster/pugwash in the zip")
        rz, rmembers = None, []
        if runtimes:
            try:
                rz = zipfile.ZipFile(runtimes)
            except (zipfile.BadZipFile, OSError) as e:
                raise Failed("archive", "runtimes.zip is not a zip: %s" % e)
            rmembers = rz.infolist()
            for m in rmembers:
                if safe_runtime(m.filename) is None:
                    rz.close()
                    raise Failed("archive", "a runtime outside PortMaster/libs: %r" % m.filename)
        try:
            total = sum(m.file_size for m in members) + sum(m.file_size for m in rmembers)
            need = total + MARGIN
            if free_bytes(into) < need:
                raise Failed("space", "not room to unpack %d bytes" % total, need)
            state("unpacking", version=version, total=total, done=0)
            done = unzip_into(z, members, lambda m: os.path.join(into, *safe_member(m.filename)), 0)
            if rz:
                libs = os.path.join(into, "PortMaster", "libs")
                done = unzip_into(rz, rmembers, lambda m: os.path.join(libs, *safe_runtime(m.filename)), done)
        finally:
            if rz:
                rz.close()
        write_status(force=True, done=done)
    files = sum(1 for m in members + rmembers if not m.is_dir())
    log("unpacked %d files, %d bytes%s" % (files, total, ", runtimes in libs/" if rz else ""))


def remove_tree(path):
    if os.path.isdir(path) and not os.path.islink(path):
        shutil.rmtree(path, ignore_errors=True)
    elif os.path.lexists(path):
        with contextlib.suppress(OSError):
            os.unlink(path)


# What a PortMaster/ already on the card keeps through an install over it:
# the player's, not PortMaster's (step 4 above). Each a folder under
# PortMaster/ and which of its entries go across: runtimes, by name, as
# PortMaster's own installer keeps them (with the .md5 beside one, which
# harbourmaster checks it against), every theme, every waiting zip.
KEEP = (
    ("libs", lambda n: n.lower().endswith((".squashfs", ".squashfs.md5"))),
    ("themes", lambda n: True),
    ("autoinstall", lambda n: n.lower().endswith((".zip", ".squashfs"))),
)


def keep_old(old, live):
    """Moves what KEEP names from the PortMaster/ that was on the card, now
    `old`, into the one put in its place; an entry the new one has already
    stays the new's. False when something could not be moved."""
    ok = True
    for sub, wanted in KEEP:
        src, dst = os.path.join(old, sub), os.path.join(live, sub)
        if not os.path.isdir(src) or os.path.islink(src):
            continue
        for n in os.listdir(src):
            if not wanted(n) or os.path.lexists(os.path.join(dst, n)):
                continue
            try:
                os.makedirs(dst, exist_ok=True)
                os.replace(os.path.join(src, n), os.path.join(dst, n))
                log("kept %s/%s" % (sub, n))
            except OSError as e:
                log("could not keep %s/%s: %s" % (sub, n, e))
                ok = False
    return ok


def put_in_place(ports, stage):
    """The unpacked PortMaster/ where the shelf finds it, keeping what is the
    player's of a PortMaster/ that was there, and PortMaster.sh beside it.

    The old folder is moved aside whole first, and back again if the new one
    cannot take its place: a reinstall that fails leaves the PortMaster that
    was there. What it keeps goes across once the new one is in, and a
    folder something of the player's could not leave is kept beside the
    Ports, never deleted."""
    new = os.path.join(stage, "unpack", "PortMaster")
    live = os.path.join(ports, "PortMaster")
    old = os.path.join(stage, "old")
    had = os.path.isdir(live)
    try:
        if had:
            remove_tree(old)
            os.replace(live, old)
        try:
            os.replace(new, live)
        except OSError:
            if had:
                os.replace(old, live)
            raise
    except OSError as e:
        raise Failed("unpack", "putting PortMaster in place: %s" % e)
    if had and not keep_old(old, live):
        spare = os.path.join(ports, "%s-old-%d" % (STAGE, int(time.time())))
        with contextlib.suppress(OSError):
            os.replace(old, spare)
            log("the old PortMaster folder is kept as " + spare)
    try:
        launcher(ports)
    except OSError as e:
        raise Failed("unpack", "PortMaster.sh: %s" % e)
    remove_tree(old)


def launcher(ports):
    """PortMaster.sh at the top of Roms/Ports, written whole then renamed."""
    src = os.path.join(ports, "PortMaster", "PortMaster.sh")
    dst = os.path.join(ports, "PortMaster.sh")
    shutil.copyfile(src, dst + ".tmp")
    os.replace(dst + ".tmp", dst)
    with contextlib.suppress(OSError):
        os.chmod(dst, 0o755)


def installed(ports):
    return os.path.isfile(os.path.join(ports, "PortMaster", "pugwash"))


def version_of(ports):
    with contextlib.suppress(OSError):
        with open(os.path.join(ports, "PortMaster", "version")) as f:
            return f.read(64).strip() or "unknown"
    return "unknown"


# ---- the file on the card ---------------------------------------------------


def offline_file(ports):
    """The PortMaster release file in Roms/Ports/PortMaster-offline, the
    first of OFFLINE_FILES there; None when there is none"""
    for name in OFFLINE_FILES:
        path = os.path.join(ports, OFFLINE_DIR, name)
        if os.path.isfile(path):
            return path
    return None


def makeself_parts(path):
    """A makeself archive's payload as its header states it: where it
    starts, and each part's size, MD5 and SHA-256 (None where the header
    says it computed none). The header is read as text, never run; the
    payload starts after its first skip= lines, as makeself's MS_Check
    finds it. A file of another size than header and payload together is
    refused here, before anything is written."""
    name = os.path.basename(path)
    try:
        size = os.path.getsize(path)
        with open(path, "rb") as f:
            head = f.read(HEADER_MAX)
    except OSError as e:
        raise Failed("archive", "%s: %s" % (name, e))
    if not head.startswith(b"#!"):
        raise Failed("archive", "%s is not a makeself archive: no #! line" % name)

    def field(key, text):
        m = re.search(rb'^' + key + rb'="([^"\n]*)"', text, re.M)
        return m.group(1).decode("ascii", "replace").split() if m else None

    skip = field(b"skip", head)
    if not skip or len(skip) != 1 or not skip[0].isdigit():
        raise Failed("archive", "%s is not a makeself archive: no skip= line" % name)
    offset = 0
    for _ in range(int(skip[0])):
        nl = head.find(b"\n", offset)
        if nl < 0:
            raise Failed("archive", "%s: its header is not %s lines" % (name, skip[0]))
        offset = nl + 1
    head = head[:offset]
    sizes = field(b"filesizes", head)
    if not sizes or not all(s.isdigit() for s in sizes):
        raise Failed("archive", "%s: its header has no filesizes= line" % name)
    sizes = [int(s) for s in sizes]
    want = offset + sum(sizes)
    if size != want:
        raise Failed("archive", "%s is %d bytes, its header says %d%s" %
                     (name, size, want, ": cut short" if size < want else ""))

    def sums(key, none, n):
        """Each part's sum, None where the header has none (all zeros)"""
        got = [s.lower() for s in field(key, head) or []]
        out = []
        for i in range(n):
            s = got[i] if i < len(got) else none
            if s == none:
                out.append(None)
            elif len(s) != len(none) or any(c not in "0123456789abcdef" for c in s):
                raise Failed("archive", "%s: its header's %s is not one" % (name, key.decode()))
            else:
                out.append(s)
        return out

    md5s = sums(b"MD5", NO_MD5, len(sizes))
    shas = sums(b"SHA", NO_SHA, len(sizes))
    return offset, list(zip(sizes, md5s, shas))


class Part(io.RawIOBase):
    """`size` bytes of an open file from where it is, hashed as they are
    read, the bar moved by each read; ends there"""

    def __init__(self, f, size, hashes, moved):
        super().__init__()
        self.f, self.left, self.hashes, self.moved = f, size, hashes, moved

    def readable(self):
        return True

    def readinto(self, b):
        n = min(len(b), self.left)
        if n <= 0:
            return 0
        data = self.f.read(n)
        if not data:
            raise Failed("archive", "the file ended %d bytes early" % self.left)
        b[:len(data)] = data
        self.left -= len(data)
        for h in self.hashes:
            h.update(data)
        self.moved(len(data))
        return len(data)


def take(tar, m, dest):
    """A tar member, a file, into `dest`: reading it is the archive's
    (a cut-off or damaged payload), writing it the card's"""
    need = m.size + MARGIN
    if free_bytes(os.path.dirname(dest)) < need:
        raise Failed("space", "not room for %s, %d bytes" % (os.path.basename(dest), m.size), need)
    src = tar.extractfile(m)
    try:
        with open(dest, "wb") as dst:
            while True:
                try:
                    chunk = src.read(256 << 10)
                except (OSError, EOFError, zlib.error, tarfile.TarError) as e:
                    raise Failed("archive", "%s: %s" % (m.name, e))
                if not chunk:
                    break
                dst.write(chunk)
            dst.flush()
            os.fsync(dst.fileno())
    except OSError as e:
        raise Failed("unpack", "%s: %s" % (dest, e))
    if os.path.getsize(dest) != m.size:
        raise Failed("archive", "%s: %d of %d bytes" % (m.name, os.path.getsize(dest), m.size))


def from_archive(path, stage):
    """PortMaster.zip and runtimes.zip out of a makeself archive into
    `stage`, in one pass over its payload that checks the payload's MD5
    (and SHA-256 when its header has one) and gzip's own CRC on the way.
    Returns the two paths, runtimes None when it has none."""
    offset, parts = makeself_parts(path)
    total = sum(size for size, _, _ in parts)
    state("reading", total=total, done=0)
    got = {}
    done = [0]

    def moved(n):
        done[0] += n
        write_status(done=done[0])

    with open(path, "rb") as f:
        f.seek(offset)
        for i, (size, md5, sha) in enumerate(parts):
            hashes = [hashlib.md5() if md5 else None, hashlib.sha256() if sha else None]
            raw = io.BufferedReader(Part(f, size, [h for h in hashes if h], moved), 256 << 10)
            try:
                if raw.peek(2)[:2] != b"\x1f\x8b":
                    raise Failed("archive", "part %d of %s is not gzip, as PortMaster's are" %
                                 (i + 1, os.path.basename(path)))
                gz = gzip.GzipFile(fileobj=raw, mode="rb")
                with tarfile.open(fileobj=gz, mode="r|") as tar:
                    for m in tar:
                        name = m.name[2:] if m.name.startswith("./") else m.name
                        if name in (ZIP_NAME, RUNTIMES) and m.isreg() and name not in got:
                            take(tar, m, os.path.join(stage, name))
                            got[name] = os.path.join(stage, name)
                # The rest of the part: tar's padding, then gzip's end, whose
                # CRC and length GzipFile checks; then the part's last bytes,
                # for its sums
                while gz.read(1 << 20):
                    pass
                while raw.read(1 << 20):
                    pass
            except Failed:
                raise
            except (OSError, EOFError, zlib.error, tarfile.TarError) as e:
                raise Failed("archive", "%s, part %d: %s" % (os.path.basename(path), i + 1, e))
            if md5 and hashes[0].hexdigest() != md5:
                raise Failed("archive", "md5 %s, its header says %s" % (hashes[0].hexdigest(), md5))
            if sha and hashes[1].hexdigest() != sha:
                raise Failed("archive", "sha256 %s, its header says %s" % (hashes[1].hexdigest(), sha))
    write_status(force=True, done=done[0])
    if ZIP_NAME not in got:
        raise Failed("archive", "no PortMaster.zip in %s" % os.path.basename(path))
    log("read %s: %d bytes, %s; %s" % (os.path.basename(path), total,
        "md5 matches" if all(m for _, m, _ in parts) else "gzip's CRC holds",
        ", ".join(sorted(got))))
    return got[ZIP_NAME], got.get(RUNTIMES)


def zip_md5_beside(zpath):
    """The MD5 in the PortMaster.zip.md5 beside a zip ("<md5>" or
    "<md5>  PortMaster.zip"), None without one"""
    try:
        with open(zpath + ".md5", "rb") as f:
            text = f.read(256).decode("ascii", "replace").split()
    except OSError:
        return None
    md5 = text[0].lower() if text else ""
    if len(md5) != 32 or any(c not in "0123456789abcdef" for c in md5):
        raise Failed("archive", "%s.md5 holds no MD5" % os.path.basename(zpath))
    return md5


def version_in(zpath):
    """PortMaster/version in the zip, the release; None when it has none"""
    try:
        with zipfile.ZipFile(zpath) as z:
            v = z.read("PortMaster/version")[:64].decode("ascii", "replace").strip()
    except (KeyError, zipfile.BadZipFile, OSError, RuntimeError):
        return None
    return v if v and len(v) <= 31 and not any(c.isspace() for c in v) else None


def from_card(path, stage):
    """PortMaster from the file on the card: its zip (and runtimes.zip),
    checked whole, and its version. The file itself is never changed."""
    runtimes = None
    if os.path.basename(path) == ZIP_NAME:
        zpath = path
        state("verifying")
        want = zip_md5_beside(path)
        if want:
            h = hashlib.md5()
            try:
                with open(path, "rb") as f:
                    for chunk in iter(lambda: f.read(1 << 20), b""):
                        h.update(chunk)
            except OSError as e:
                raise Failed("archive", "%s: %s" % (path, e))
            if h.hexdigest() != want:
                raise Failed("archive", "md5 %s, PortMaster.zip.md5 says %s" % (h.hexdigest(), want))
    else:
        zpath, runtimes = from_archive(path, stage)
        state("verifying")
    # Every member's CRC, before a byte of it is unpacked
    try:
        with zipfile.ZipFile(zpath) as z:
            bad = z.testzip()
    except (zipfile.BadZipFile, OSError, RuntimeError) as e:
        raise Failed("archive", "PortMaster.zip: %s" % e)
    if bad:
        raise Failed("archive", "PortMaster.zip: %s does not match its CRC" % bad)
    version = version_in(zpath)
    if version:
        write_status(force=True, version=version)
    log("PortMaster %s from %s, PortMaster.zip tested whole" % (version or "(no version)", path))
    return zpath, runtimes, version


def run(args):
    ports = args.ports
    testing = args.source is not None
    if not os.path.isdir(ports):
        raise Failed("unpack", "no Ports folder at " + ports)
    stage = os.path.join(ports, STAGE)
    # A run cut off between moving the PortMaster that was there aside and
    # putting the new one in its place: the old one back, runtimes and all
    old, live = os.path.join(stage, "old"), os.path.join(ports, "PortMaster")
    if os.path.isdir(old) and not os.path.lexists(live):
        with contextlib.suppress(OSError):
            os.replace(old, live)
            log("put back the PortMaster a cut-off run had moved aside")
    # Whatever a cut-off run left: its download, its half-unpacked folder
    remove_tree(stage)
    if args.reinstall:
        status["kind"] = "reinstall"
    elif installed(ports):
        # The folder is whole (a card that has PortMaster/ and lost the
        # script, or a second press): only the script is put back
        if not os.path.isfile(os.path.join(ports, "PortMaster.sh")):
            try:
                launcher(ports)
            except OSError as e:
                raise Failed("unpack", "PortMaster.sh: %s" % e)
            log("PortMaster was on the card; PortMaster.sh put back")
        state("done", version=version_of(ports))
        return
    card = offline_file(ports)
    if card:
        # The file on the card, with no download, network or not
        status["source"] = "card"
        state("checking")
        log("installing from %s, the file on the card: no download" % card)
        os.makedirs(os.path.join(stage, "unpack"), exist_ok=True)
        zpath, runtimes, version = from_card(card, stage)
        unpack(zpath, os.path.join(stage, "unpack"), version, runtimes)
        # What was taken out of the file into the staging folder; never
        # the file itself
        for p in (zpath, runtimes):
            if p and os.path.dirname(p) == stage:
                with contextlib.suppress(OSError):
                    os.unlink(p)
        put_in_place(ports, stage)
        remove_tree(stage)
        log("PortMaster %s installed in %s from the file on the card, which stays" %
            (version or "(no version)", ports))
        state("done", **({"version": version} if version else {}))
        return
    state("checking")
    op = Opener(args.cacert, testing)
    info = release_info(op, args.source or SOURCE, args.api if testing else API,
                        args.channel, testing)
    os.makedirs(os.path.join(stage, "unpack"), exist_ok=True)
    zpath = os.path.join(stage, ZIP_NAME)
    download(op, info, zpath)
    unpack(zpath, os.path.join(stage, "unpack"), info["version"])
    with contextlib.suppress(OSError):
        os.unlink(zpath)
    put_in_place(ports, stage)
    remove_tree(stage)
    log("PortMaster %s installed in %s" % (info["version"], ports))
    state("done", version=info["version"])


def main():
    global status_path
    ap = argparse.ArgumentParser(description="Install the official PortMaster.")
    ap.add_argument("--ports", required=True, help="the Ports folder, Roms/Ports")
    ap.add_argument("--status", default="/tmp/zyperos-pm/status")
    ap.add_argument("--cacert", default=CACERT)
    ap.add_argument("--channel", default="stable", choices=("stable", "beta", "alpha"))
    # A fresh copy over the PortMaster on the card (Reinstall PortMaster)
    ap.add_argument("--reinstall", action="store_true")
    # For the checks (tools/pminstall-run.sh): a version.json and a tag API
    # served from elsewhere, plain http and file:// allowed, any zip address
    ap.add_argument("--source", default=None)
    ap.add_argument("--api", default="")
    args = ap.parse_args()

    status_path = args.status
    os.makedirs(os.path.dirname(status_path) or ".", exist_ok=True)
    lock = open(os.path.join(os.path.dirname(status_path) or ".", "lock"), "w")
    # The page asks whether a run holds this lock (a shared lock taken and
    # let go at once, four times a second): two seconds are room for that
    # moment, and still a quick no to a second run
    for _ in range(40):
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            break
        except OSError:
            time.sleep(0.05)
    else:
        log("another install is running")
        return 3
    # The launcher may be gone (a game, a port) and come back; a TERM from
    # launch.sh at power-off ends the run, and the next one starts clean
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(2))
    try:
        run(args)
        return 0
    except Failed as e:
        log("failed (%s): %s" % (e.code, e))
        kv = {"error": e.code}
        if e.need:
            kv["need"] = e.need
        version = status.get("version")
        state("error", **({"version": version} if version else {}), **kv)
        remove_tree(os.path.join(args.ports, STAGE))
        return 2
    except Exception as e:      # noqa: BLE001 - said in the status, not a trace on screen
        log("failed: %r" % e)
        state("error", error="internal")
        remove_tree(os.path.join(args.ports, STAGE))
        return 2


if __name__ == "__main__":
    sys.exit(main())
