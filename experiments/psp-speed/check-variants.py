#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compare each isolated variant to the same prepared trial, without building or running a core."""
import argparse
import hashlib
import importlib.util
from pathlib import Path
import shutil
import tempfile

HERE = Path(__file__).resolve().parent
JIT = "Core/MIPS/ARM64/Arm64CompVFPU.cpp"
VK = "Common/GPU/Vulkan/VulkanRenderManager.cpp"
CACHE = "GPU/Common/TextureCacheCommon.h"
BATCH = "GPU/GPUCommon.cpp"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(trial):
    if (trial / "mode").read_text().strip() != "trial":
        raise ValueError("Expected a prepared trial")
    source = trial / "src"
    files = (JIT, VK, CACHE, BATCH)
    if "BeginTextureBatch" not in (source / BATCH).read_text():
        raise ValueError("The trial lacks the texture batch correction")
    spec = importlib.util.spec_from_file_location("prepare", HERE / "prepare.py")
    prep = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(prep)
    variants = {"trial": set(), "sort-pairs": {JIT}, "vk-resume": {VK}, "paired": {JIT, VK}}
    results = {}
    for mode, expected in variants.items():
        with tempfile.TemporaryDirectory(prefix="psp-variant-") as tmp:
            dest = Path(tmp)
            for name in files:
                (dest / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source / name, dest / name)
            prep.apply_variant(dest, mode)
            changed = {name for name in files if sha(dest / name) != sha(source / name)}
            if changed != expected:
                raise ValueError(f"{mode} changed {sorted(changed)}, expected {sorted(expected)}")
            results[mode] = {name: sha(dest / name) for name in files}
            print(mode, sorted(changed))
    for mode, name in (("sort-pairs", JIT), ("vk-resume", VK)):
        if results[mode][name] != results["paired"][name]:
            raise ValueError(f"{mode} differs from the combined change")
    print("The individual variants reproduce the two combined changes.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trial", type=Path)
    check(parser.parse_args().trial.resolve())
