# R36S PSP follow-up, 29 December 2026

## Decision

Keep the combined build as the test candidate for normal lazy caching.
Keep the current release core and settings for rc.2.
The two test builds with the fastest median times finished within 0.01 ms of each other on this generated scene.
The measurements give no reliable speed advantage over DavPSP. They do show a 38.3% reduction in frame time from stock.

## Comparison

The previous trial means the exact v7 core measured again in this comparison.
All four trial builds used the graphics thread, ARM64 sort JIT and texture correction.
The ARM64 change compares each lane pair once. The Vulkan change stops a state search when it finds the viewport and scissor.

| Build | Lazy caching on | Lazy caching off | 95th percentile with caching on |
| --- | ---: | ---: | ---: |
| ZyperOS stock | 13.802 | 15.973 | 14.489 |
| Previous trial | 8.608 | 9.250 | 9.350 |
| Previous trial plus ARM64 change | 8.526 | 9.274 | 9.374 |
| Previous trial plus Vulkan change | 8.525 | 9.354 | 9.274 |
| Previous trial plus both changes | **8.511** | 9.342 | 9.310 |
| DavPSP libretro | 8.520 | **9.119** | **9.234** |

Values are in milliseconds per frame. Lower values mean less time.
The first two columns give the median of the run averages. The last column gives the median of the run percentiles.
The stock control ran at the start and end of each setting. Each of the other five builds ran five times per setting.
Each build took every position once in the five groups. Each run timed 120 guest frames after warmup.
The host included the final GPU wait in the average. The call percentiles use the 114th smallest of 120 individual call times.

With normal lazy caching, the combined build took 8.451 to 8.578 ms per frame. DavPSP took 8.429 to 8.656 ms.
The combined build had the lower time in two of the five groups.
Its median was 0.11% lower than DavPSP. Its 95th percentile was 0.076 ms higher.
With lazy caching off, the combined build took 2.44% longer than DavPSP. DavPSP had the lower time in all five groups.
The added texture reuse path recorded no hits with normal lazy caching. With caching off, it recorded 31,652 hits per run.
The counters do not measure the number of early Vulkan search exits.

## Checks and limits

All 54 runs completed on the same R36S boot. Each run used the installed Vulkan loader and Mali-G31 MC1 driver.
All 6,480 timed calls produced images. All 162 additional samples and brightness grids matched the stock result.
The CPU checksums agreed at guest frames 60 and 120. The three separate stereo tone checks passed.
The tone checks did not send sound to the speaker. The core timings exclude the Diatom speaker feature.
The test used a generated scene with 240 rectangles and 8,192 vector sorts per frame, no frame skipping and no command buffering.
CPU entry frequencies varied between 1,008 and 1,296 MHz.
A real game can use different instructions, graphics lists, display buffering and audio.
The comparison does not establish game performance against the standalone DavPSP application.
The [first comparison](RESULTS.md) used a different boot and run order. Its numbers remain separate.

The [build instructions](README.md) describe the three variants.
The first incremental Vulkan build reused an ARM64 object. It did not enter any accepted test.
Each accepted build started from the same original trial cache and recompiled both affected objects.
The Linux checks covered all 54 cases, 36 additional cases, eight vector inputs and two texture write scenarios.
Each trial matched the stock results. DavPSP retained the old picture in one separate Linux texture test.

| Input | SHA-256 |
| --- | --- |
| ARM64 only, added to previous trial | `0bad74ef6706ff8fcc092ec865b57025195ccf2132453432a01934479ce64de3` |
| Vulkan only, added to previous trial | `693292b63101f8bb8226b2571b6423503344b760ddde6d6b9637a00bac6b0ed4` |
| Combined candidate | `6cdb75f2fc5944e4f19404304cc68775467755bb6f0f5fa3fed101c5bcde0c6f` |
