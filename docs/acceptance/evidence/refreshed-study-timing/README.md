# Refreshed Modeler study timing

This series used the libraries in the local study copy with Desktop review
`6a4cad0`, UI `4a8b6fe`, Toolkit `b32d932`, and Gfx Vulkan `439994e`.
The installed application remained Modeler `b5af354`. The same timing
probe and deterministic medium and large fixtures were used on the Dell
Vostro 5590 reference laptop. [Study build](../proposal-heading-speech.md) · [Probe and fixtures](../native-direct-presentation/build-sha256.txt)

The built-in 1920×1080 eDP-1 panel ran at 59.977 Hz and 1× scale with VRR
off. The compositor measured the toplevel width at 1910 logical pixels.
The run summaries preserve the configured height at first presentation.
Each complete run included 30 warm-up actions and 300 measured pan or
zoom actions. The qualification runs used the native DMA-BUF presenter
with rendering instrumentation disabled. [Monitor](monitor.json)

The first medium attempt timed out after 55 seconds with 279 warm samples.
Its first presentation took 47.714 seconds. With the panel verified active,
a separate instrumented run completed, confirmed DMA-BUF presentation,
and logged a 1910×922 to 1910×923 reconfigure. A medium retry at 1910×922
then completed at 32.194 ms p95. The following large attempt timed out
after 80 seconds with 167 warm samples. The archive retains each attempt.
[Sample data](samples/)

## Five-run series

A process-scoped session idle inhibitor stayed in effect for the full
series. All ten runs completed at 1910×955 logical pixels.

| Fixture | Cold open (ms) | Warm private memory (KiB) | p50 (ms) | p95 (ms) |
| --- | ---: | ---: | ---: | ---: |
| 100 nodes and 150 edges | 172.017–183.055 | 106,568–126,892 | 16.664–16.700 | 33.057–33.382 |
| 1,000 nodes and 1,500 edges | 261.719–650.602 | 126,296–152,052 | 33.534–66.958 | 50.198–83.627 |

Two of the five medium runs met the 33.3 ms p95 target. The other three
measured 33.302, 33.366, and 33.382 ms. The large fixture remains a
characterization run. [Per-run timing](timing.csv) · [Build hashes](sha256.txt)

## Paired medium check

The earlier platform review `97e05a0` with UI `bb83fae` and the refreshed
review used the same probe, fixture, monitor, 1910×955 canvas extent, and
idle inhibitor. The order alternated across the three pairs. The earlier
build measured 32.689–33.492 ms p95 and met the target twice. The refreshed
build measured 32.666–32.713 ms p95 and met the target in all three pairs.
The paired runs show variability around the target across both builds.
The refreshed build's five-run timing gate remains open.
[Paired measurements](comparison.csv) · [Earlier five-run record](../review-text-navigation/#reference-timing)
