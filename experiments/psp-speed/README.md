# PSP speed experiments

These changes apply only to separate test builds. The normal build, core list, defaults and update packages stay unchanged.

The [first R36S test](RESULTS.md) separates the four experiments.
The [follow-up](PAIRED-RESULTS.md) compares the two extra changes in different run orders.
The measurements use a generated scene. The core hashes identify the exact builds.
The speaker patch here uses the audio interface on main. The R36S tone check used the same overlap calculation in a separate program.

## What changes

| Switch in `ZY_PSP_TEST` | Path | What to measure |
| --- | --- | --- |
| `G` | A Vulkan worker processes PSP graphics lists. The CPU waits at synchronization points. | Frame time, list order, stalls and picture differences |
| `J` | The ARM64 JIT compiles four VFPU quad sorts without prefixes. Other cases use the interpreter. | Compiled sorts and the guest checksum |
| `T` | Repeated texture bindings can reuse a full hash inside one graphics list. A new list, a resume or a memory notification cancels reuse. | Full checks, hits, invalidations and stale pixels |
| `A` | Diatom extends a late PSP speaker block with a short stereo overlap. It checks the queue and limits the extension to 25%. | Output frames, pitch and the game clock |

Use a new process for each setting. For example, `ZY_PSP_TEST=GJT` selects all three core changes. `B` selects none.
The audio test needs the experimental Diatom build. The core benchmark does not exercise the speaker.
The additional variants use the same corrected texture cache as the trial.

| Build mode | Additional change |
| --- | --- |
| `sort-pairs` | The ARM64 JIT compares each pair once. Both lane selections use the same condition. |
| `vk-resume` | The Vulkan state search ends when it finds both the viewport and the scissor. |
| `paired` | Both changes above |

## Reproduce the comparison

Use a local PPSSPP v1.20.4 checkout with the submodules from the normal build.
Use a local DavPSP checkout at the revision below.
Choose a new output directory outside any Git worktree.
The scripts need Python 3, Git, tar, Docker, a native C compiler, Clang with MIPS support and LLVM LLD.
The audio test uses the Diatom desktop build dependencies.
Use the local ARM64 images `zyperos-cmake-cores` and `zyperos-ubuntu-ci:e1f89d9ab0ee`.
The scripts neither pull images nor install binaries.

Run these commands from this directory. Set `PPSSPP`, `DAVPSP` and `WORK` to absolute paths first.
Set `CLANG` and `LLD` if the default tools lack MIPS support.

```sh
python3 -I prepare.py "$PPSSPP" "$WORK/stock" --mode stock
python3 -I prepare.py "$PPSSPP" "$WORK/trial" --mode trial
python3 -I prepare.py "$PPSSPP" "$WORK/reference" --mode reference --reference "$DAVPSP"
for mode in stock trial reference; do bash build.sh "$WORK/$mode"; done
bash test-linux.sh "$WORK/trial" "$WORK/stock/out/stock.so" "$WORK/trial/out/trial.so" "$WORK/reference/out/reference.so"
bash test-audio.sh "$WORK/trial"
```

Use the commands below to build and check each extra variant separately.
The source check confirms that each single change matches its counterpart in the combined build.

```sh
python3 -IB check-variants.py "$WORK/trial"
for mode in sort-pairs vk-resume paired; do
  python3 -I prepare.py "$PPSSPP" "$WORK/$mode" --mode "$mode"
  bash build.sh "$WORK/$mode"
  bash test-linux.sh "$WORK/$mode" "$WORK/stock/out/stock.so" "$WORK/$mode/out/$mode.so" "$WORK/reference/out/reference.so"
done
```
The stock build checks the release SHA-256. The reference build omits HTTPS and uses the original DavPSP libretro entry point.

## Limits of the measurements

The guest draws 240 textured rectangles and runs 8,192 vector sorts per frame.
The test times 120 frames after warmup. It reads three pictures after timing.
The checker verifies guest results, pictures, timings and feature counters in both run orders.
Linux uses the lavapipe software Vulkan driver. It cannot predict handheld speed.
The default workload never sends a cache notification. With lazy caching on, it triggers no extra reuse.
Run the same command with `REWRITE=1` to change texture data between two lists and notify the GPU.
Use `REWRITE=2` to omit the notification. With lazy caching off, stock shows the new pixels and the original fork keeps the old ones.
The trial must match stock in both tests. The checker records the fork difference separately.
These tests do not cover all games or concurrent writes inside a running list.
A normal game, the standalone DavPSP SDL frontend, sound output and real save data need separate checks.
Do not enable these changes in a release from this test alone.

## Sources

- PPSSPP `fa50bb1976065c4f8b1b47af227d367fe9771555` with the 20 existing ZyperOS patches for stock and trial.
- djparentx/DavPSP `ebc43fda4b8d73fa973c65f6cc4e7cf2af9a9372`. The core patch adapts its worker, VFPU sorts and texture reuse. See the GPL notices in the patch.
- The Diatom speaker code uses an independent overlap calculation. The libretro audio path bypasses the standalone SoundTouch resampler.
- The guest uses the ZyperOS PSP test framework. No commercial game or player file forms part of this test.
