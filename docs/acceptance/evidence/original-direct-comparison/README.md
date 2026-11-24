# Original and refreshed native presentation on the Dell

The original native direct build previously met the 33.3 ms p95 target
in all five medium trials. This comparison ran those original installed
libraries and the refreshed study package on the same physical panel
in alternating order. The Dell Vostro 5590 used Hyprland
`ab6141897d57e609e24c571a762c30c963e0885a` and the built-in eDP-1
panel at 1920×1080, 59.977 Hz, scale 1, and VRR off. All runs opened at
1910×922 logical pixels, used native DMA-BUF presentation, and captured
300 actions after 30 warm-up actions. The matched pair series used a
process-scoped idle inhibitor and kept renderer profiling disabled.
[Monitor](monitor.json) · [Initial five-run record](../native-direct-presentation/) · [Refreshed study](../refreshed-study-timing/)

| Package | Desktop | UI | Toolkit |
| --- | --- | --- | --- |
| Original | `77ee122` | `3aa339a` | `1f0f4ce` |
| Refreshed | `6a4cad0` | `4a8b6fe` | `b32d932` |

Git changes between the Desktop pins are confined to UI and Toolkit.
The Toolkit changes cover AT-SPI text. The UI changes cover rich text
and accessibility input. Both packages loaded identical Gfx and
Wayland binaries and shaders. The same independently built probe
and the same generated fixture were used in the two arms.
[Binary and fixture hashes](hashes.txt)

| Series | p50 range (ms) | p95 range (ms) | Runs at or below 33.3 ms | One interval | Two intervals | Three or more |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Original, initial acceptance | 16.679–16.970 | 16.935–16.987 | 5 of 5 | 1,484 | 11 | 0 |
| Original, matched repeat | 33.078–33.140 | 33.326–33.353 | 0 of 5 | 261 | 1,234 | 0 |
| Refreshed, matched repeat | 33.077–33.100 | 33.322–33.357 | 0 of 5 | 336 | 1,158 | 1 |

The interval counts use the 299 gaps between consecutive sampled
presentations in each run. Each presentation timestamp is reconstructed
from the action's monotonic timestamp and the latency rounded to the
nearest microsecond in the probe output. Each gap is rounded to the
nearest reported refresh period. The matched runs reproduced the
two-interval cadence with both builds. The earlier one-interval
result therefore also depends on conditions beyond the accessibility
changes. The follow-up reproduced the timing target with the alternate
scheduler and found continued variability with the default scheduler.
[Per-run summary](runs.csv) · [Matched samples](samples/) · [Physical scheduler follow-up](../physical-scheduler/)

The signed dispatch offset in the summary subtracts the compositor's
previous presentation timestamp from the next measured action timestamp.
The original initial series had per-run median offsets from −0.297 ms
to effectively zero. The matched repeat had offsets from 0.106 to
0.175 ms across both builds. The offsets describe the phase of the probe
relative to the reported timestamp. They cannot distinguish driver
timestamp behavior from scheduling and feedback delivery.

## Instrumented follow-up

Two further launches enabled Toolkit and Gfx stage profiling. All 600
actions joined to render jobs queued after the action. Both builds
selected four X-tiled DMA-BUF images and reported Wayland feedback flags
`0x7` for successful presentations. The original build measured
33.219 ms p95 and the refreshed build measured 33.304 ms p95 in the
individual profiled runs.

The original profiled run recovered one-interval cadence for 259 of the
299 gaps. The refreshed trace recorded 45. In both traces the largest
median increase between one- and two-interval frames occurred after
the present call. That interval includes compositor and display work.
The traces leave the physical compositor submission and flip boundary
unresolved. The five matched unprofiled pairs above are the acceptance
measurements.
[Stage medians](stages.csv) · [Original frame join](samples/trace-original-joined.csv.gz) · [Refreshed frame join](samples/trace-refreshed-joined.csv.gz)
