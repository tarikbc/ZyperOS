# R36S PSP benchmark, 29 December 2026

The experimental build took **8.571 ms per frame** with normal R36S lazy caching.
The stock core took 13.827 ms. DavPSP libretro took 8.502 ms.
The experiment cut frame time by 38.0% against stock. It took 0.8% longer than DavPSP on this scene.

## Measurements

Each cell gives the mean time per guest frame in milliseconds. Lower values mean less work time.
Each variant ran twice per setting. The test reversed the order for the second run.

| Build or switch | Lazy caching on | Lazy caching off |
| --- | ---: | ---: |
| Stock ZyperOS | 13.827 | 16.079 |
| Experimental build with all switches off | 13.990 | 16.046 |
| ARM64 quad sort JIT only | 9.574 | 12.336 |
| Vulkan graphics thread only | 12.826 | 13.073 |
| Texture reuse only | 13.846 | 14.696 |
| All three core changes | 8.571 | 9.387 |
| DavPSP libretro | 8.502 | 9.121 |

With lazy caching on, the JIT cut frame time by 30.8% against stock. The graphics thread alone cut it by 7.2%.
The new texture path recorded zero hits with lazy caching on. With it off, reuse cut frame time by 8.6% against stock.
That path reduced full texture checks from 31,918 to 266 per run. It recorded 31,652 hits.
With lazy caching off, the combined changes took 41.6% less time than stock and 2.9% more time than DavPSP.

| Normal lazy caching | First run | Second run | Median of the two 95th percentiles |
| --- | ---: | ---: | ---: |
| Stock | 13.786 | 13.867 | 14.539 |
| Combined | 8.602 | 8.539 | 9.336 |
| DavPSP libretro | 8.478 | 8.525 | 9.096 |

The 95th percentile uses the 114th smallest call time of 120. The full timing includes the final GPU wait.
The timing sample excludes startup and picture reads. Each timed run starts after ten guest frames.
The test ran 28 cases, with 3,360 timed frames and 84 additional picture checks.
All three pictures and brightness grids in every case matched the stock results for that setting.
All runs produced the expected CPU checksums at guest frames 60 and 120.
The R36S RGB checksum was `6a19cbd1`. The software Vulkan driver on Linux produced a different checksum.

## Audio and saved data

The R36S ran the speaker algorithm separately on generated stereo tones. No sound went to the speaker.
The estimates were 221.608, 440.120 and 880.127 Hz for inputs of 220, 440 and 880 Hz.
The Linux and desktop checks covered buffer bounds and simulated late frames.
The desktop test extended the speaker output on late turns. It kept the input count and game clock unchanged.
It did not extend on-time output. A listening test with live audio remains necessary.
The core timings above exclude this speaker feature.

On Linux, the two ZyperOS cores read each other's generated game saves and resumed saved states.
Those checks used OpenGL ES. They do not establish handheld save compatibility with Vulkan threading.

## Reproduction limits

See [the build and test instructions](README.md).
The R36S used the installed Mali-G31 MC1 Vulkan driver and a private rendering process.
The test used the same generated program, JIT, native resolution and no frame skipping for all three cores.
It set graphics command buffering to `No buffer` for this comparison. It did not run the normal display and audio pipeline.
The test used the libretro build of DavPSP. Its standalone SDL application uses a different audio path.
CPU frequency samples at run entry varied between 1,008 and 1,296 MHz. The test did not lock frequency.
Two runs on one sort-heavy scene cannot establish parity across games or predict a percentage increase in displayed FPS.

| Verified input | SHA-256 |
| --- | --- |
| Stock | `14ed18b4089f3b1829b3958a93ff8d03166c5c985f75bbad96c80e9a8759c83c` |
| Experimental | `208f7ad930880b73cb58fef1d95e7589876d69d73c3b96368e0eae121c5dee0b` |
| DavPSP libretro | `c7fa9a8ca038ceaf4929be4a3c0bd696424144f7002dc5f1403382bb9fe93d08` |
| Generated PSP program | `8071d1a3909667ea2c16116d6519e1c8379f97695de2fc2ccbc765bb1a198739` |

## Recommendation for rc.2

Keep the stock core, Vulkan, JIT and normal lazy caching. Keep the existing frame pacing and renderer selection fixes.
Leave all four experiments off by default.
The JIT has the strongest evidence for a separate review. Check more instruction mixes before changing a release build.
Check list stalls, interrupts, state loads and shutdown on the threaded path before wider use.
Keep the texture rewrite checks. The first trial and the fork retained an old picture in one Linux test.
The corrected trial matched stock when the guest changed a texture between two graphics lists without a cache notification.
