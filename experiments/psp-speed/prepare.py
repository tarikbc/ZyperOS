#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Prepare separate, offline Cortex-A35 experiments. Never replace a release core."""
from pathlib import Path
import argparse
import hashlib
import os
import re
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PIN = "fa50bb1976065c4f8b1b47af227d367fe9771555"
REFERENCE = "ebc43fda4b8d73fa973c65f6cc4e7cf2af9a9372"


def git(repo, *args):
    return subprocess.check_output(["git", "--no-optional-locks", "-C", str(repo), *args])


def snapshot(repo, revision, path, *paths):
    path.mkdir(parents=True, exist_ok=True)
    with subprocess.Popen(["git", "-C", str(repo), "archive", revision, *paths],
                          stdout=subprocess.PIPE) as archive:
        subprocess.run(["tar", "-xf", "-", "-C", str(path)], stdin=archive.stdout, check=True)
        if archive.wait():
            raise RuntimeError(f"git archive failed for {revision}")


# Keep the two measurements independent. Both use the corrected trial
# as their base. The legacy paired mode still applies the complete patch.
VARIANTS = {
    "trial": (),
    "sort-pairs": ("Core/MIPS/ARM64/Arm64CompVFPU.cpp",),
    "vk-resume": ("Common/GPU/Vulkan/VulkanRenderManager.cpp",),
    "paired": ("Core/MIPS/ARM64/Arm64CompVFPU.cpp", "Common/GPU/Vulkan/VulkanRenderManager.cpp"),
}


def apply_variant(tree, mode):
    paths = VARIANTS[mode]
    if paths:
        git(tree, "apply", "--whitespace=error-all", *("--include=" + path for path in paths),
            str(HERE / "paired.patch"))


def prepare(args):
    out = args.output.resolve()
    if any((folder / ".git").exists() for folder in out.parents):
        raise ValueError("Use an output directory outside all Git worktrees")
    out.mkdir(parents=True, exist_ok=False)
    os.environ["GIT_CEILING_DIRECTORIES"] = str(out)
    os.environ["GIT_ALLOW_PROTOCOL"] = "file"
    os.environ["GIT_NO_LAZY_FETCH"] = "1"
    tree = out / "src"
    build = (ROOT / "mk/build-ppsspp.sh").read_text()
    if f"PIN={PIN}" not in build:
        raise ValueError("The PPSSPP pin changed. Review the patches before another comparison.")
    source = args.source.resolve()
    if git(source, "rev-parse", "HEAD").decode().strip() != PIN:
        raise ValueError(f"Expected a local PPSSPP source tree at {PIN}")
    snapshot(source, PIN, tree)
    modules = git(source, "submodule", "status", "--recursive").decode().splitlines()
    available = set()
    for line in modules:
        marker, (revision, name, *_) = line[0], line[1:].split()
        if marker == "-":
            continue
        if marker != " ":
            raise ValueError(f"Wrong revision for {name}")
        snapshot(source / name, revision, tree / name)
        available.add(name)
    needed = set(re.search("SUBMODULES='([^']+)'", build)[1].split())
    if needed - available:
        raise ValueError(f"Missing modules: {sorted(needed - available)}")
    if args.mode == "reference":
        if not args.reference:
            raise ValueError("Give --reference a local checkout of the pinned DavPSP revision.")
        # Replace the whole source with the reference, retaining the identical submodules.
        expected = git(source, "ls-tree", "-r", PIN).decode().splitlines()
        actual = git(args.reference, "ls-tree", "-r", REFERENCE).decode().splitlines()
        if [l for l in expected if l.startswith("160000 ")] != [l for l in actual if l.startswith("160000 ")]:
            raise ValueError("The submodule pins differ")
        if set(l.split("\t", 1)[1] for l in expected) - set(l.split("\t", 1)[1] for l in actual):
            raise ValueError("The reference no longer contains all baseline paths")
        # Some reference checkouts only contain the changed objects. Use
        # Git object bytes, including the original CRLF in two solution files.
        baseline = set(expected)
        for entry in actual:
            meta, filename = entry.split("\t")
            mode, kind, oid = meta.split()
            dest = tree / filename
            if kind != "blob" or mode == "120000":
                continue
            if entry in baseline and dest.is_file():
                data = dest.read_bytes()
                header = f"blob {len(data)}\0".encode()
                if hashlib.sha1(header + data).hexdigest() == oid:
                    continue
            if mode != "100644" or dest.is_symlink() or tree not in dest.resolve().parents:
                raise ValueError(f"Unexpected overlay entry: {filename}")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(git(source if entry in baseline else args.reference, "cat-file", "blob", oid))
    else:
        patches = re.findall(r'git -C "\$SRC" apply "\$ROOT/(mk/patches/ppsspp-[^"]+.patch)"', build)
        if len(patches) != 20:
            raise ValueError("Review the new base patch set")
        for name in patches:
            git(tree, "apply", str(ROOT / name))
        if args.mode != "stock":
            git(tree, "apply", str(HERE / "core.patch"))
            git(tree, "apply", str(HERE / "batch.patch"))
            apply_variant(tree, args.mode)
    snapshot(ROOT, "HEAD", out / "front", "src", "diatom", "tools/scratch.py",
             "plastron/buildroot/package/splash/src/drmcard.h")
    if args.mode in VARIANTS:
        git(out / "front", "apply", str(HERE / "audio.patch"))
    (out / "mode").write_text(args.mode + "\n")
    (out / "modules").write_text("\n".join(modules) + "\n")
    for name in ["audio.patch", "core.patch", "batch.patch", "paired.patch"]:
        print(name, hashlib.sha256((HERE / name).read_bytes()).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--mode", choices=["stock", *VARIANTS, "reference"], required=True)
    parser.add_argument("--reference", type=Path)
    for name in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_COMMON_DIR"):
        os.environ.pop(name, None)
    prepare(parser.parse_args())
