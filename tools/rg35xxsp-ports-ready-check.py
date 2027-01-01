#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Check the SP's runtime gate, not the ABI of a synthetic fixture."""
import importlib.util
import hashlib
import pathlib
import re
import subprocess
import tempfile

repo = pathlib.Path(__file__).resolve().parents[1]
device = (repo / "sd/rg35xxsp/device.sh").read_text()
func = re.search(r"^rg35xxsp_ports_ready\(\) \(\n.*?^\)$", device, re.M | re.S)
assert func, "the SP's gate was not found"
spec = importlib.util.spec_from_file_location("stage", repo / "plastron/buildroot/board/rg35xxsp/check-ports-stage.py")
stage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stage)
names = sorted((*stage.ADAPTER, "portkeys", "openbor/OpenBOR"))
with tempfile.TemporaryDirectory(prefix="rg35xxsp-ports-ready-") as work:
    work = pathlib.Path(work)
    root, payload = work / "root", work / "payload"
    for name in ("bin/bash", "usr/bin/python3"):
        f = root / name
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text("fixture, not an executable ELF\n")
        f.chmod(0o755)
    for n in names:
        f = payload / n
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(f"fixture {n}\n")
        f.chmod(0o755)
    receipt = root / stage.MARKER.lstrip("/")
    receipt.parent.mkdir(parents=True)
    good = "".join(f"{hashlib.sha256((payload / n).read_bytes()).hexdigest()}  {n}\n" for n in names)
    # The same version on the card says nothing about its booted root.
    (payload / "VERSION").write_text("1.1.2\n")
    save = work / "Saves/sentinel"
    save.parent.mkdir()
    save.write_text("unchanged")
    def check(label, want, compat="anbernic,rg35xx-sp"):
        result = subprocess.run(["sh", "-c", func.group() + '\nrg35xxsp_ports_ready "$@"', "check", compat,
                                 str(root), str(payload)], capture_output=True)
        assert (result.returncode == 0) == want, (label, result.returncode, result.stderr)
        print("ok", label)
    check("old/unsealed root with same-version card refused", False)
    receipt.write_text(good)
    check("complete sealed fixture with same-version card", True)
    check("rg35xx-plus accepted on sealed fixture", True, "anbernic,rg35xx-plus")
    check("different board refused", False, "anbernic,rg35xx-h")
    receipt.write_text(good.splitlines()[0] + "\n")
    check("truncated manifest refused", False)
    receipt.write_text(good)
    pm = payload / "portmaster/pm-fix.py"
    original = pm.read_bytes()
    pm.write_text("changed\n")
    check("changed payload refused", False)
    pm.write_bytes(original)
    pm.unlink()
    check("incomplete payload with valid root refused", False)
    pm.write_bytes(original)
    portkeys = payload / "portkeys"
    portkeys.chmod(0o644)
    check("nonexecutable helper refused", False)
    portkeys.chmod(0o755)
    check("restored sealed fixture", True)
    assert save.read_text() == "unchanged"
print("rg35xxsp ports gate: 8 synthetic checks passed")
