# Direct presentation cadence on the reference display

The medium fixture was retested with the libraries in Desktop review
`6a4cad0` and Modeler `b5af354`. The Dell Vostro 5590 used the physical eDP-1
panel at 1920×1080, 59.977 Hz and 1× scale, with VRR off. Hyprland reported
`ab6141897d57e609e24c571a762c30c963e0885a`. A process-scoped idle inhibitor
was held during each series. All Modeler runs opened at 1910×922 logical
pixels and finished with native DMA-BUF presentation. The traces also
record a resize to 1910×923. [Build hashes and earlier runs](../refreshed-study-timing/) · [Monitor](monitor.json)

## Standard repeat

Five unprofiled runs each captured 300 pan or zoom actions after 30 warm-up
actions. Cold open measured 171.708–190.662 ms and warm private memory
measured 98,592–99,768 KiB. Median latency ranged from 16.693 to 32.867 ms.
The p95 range was 32.890–33.409 ms, with two of five runs at or below
33.3 ms. That repeats the earlier two-of-five result at 1910×955.
[Per-run results](runs.csv) · [Per-action samples](samples/)

## Frame timing

The existing joiner matched each action to its Toolkit queue event,
renderer handoff, and Wayland presentation feedback. The table below
shows medians for adjacent presentations. The handoff interval starts
when the present call returns and ends at the compositor-reported
presentation timestamp.

| Trace | Refresh gap | Samples | Action to queue (ms) | Render worker (ms) | After handoff (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Earlier natural dispatch | 1 | 225 | 1.269 | 5.887 | 9.465 |
| Earlier natural dispatch | 2 | 74 | 0.466 | 3.573 | 29.285 |
| New natural dispatch | 1 | 267 | 0.890 | 3.788 | 12.133 |
| New natural dispatch | 2 | 31 | 1.005 | 7.437 | 24.016 |

The earlier two-refresh group reached handoff sooner on the client.
The new two-refresh group spent more time in the worker and after handoff.
The largest median interval change in both captures followed handoff.
The native Wayland wire traces issued zero FIFO barrier or commit-timestamp
requests. [All refresh-gap groups](frame-gaps.csv)

The phase sweep used the existing eight-position diagnostic scheduler.
Its overall p95 was 26.984 ms unprofiled and 33.211 ms with tracing.
One traced sample measured 1,587.913 ms over a 96-refresh gap. The
phase sweep results are separate from the standard five-run series.
[Dispatch offsets by phase](phase-bins.csv)

## Independent buffer control

The earlier control binary used the same Plainroot Wayland library and two
buffer paths. One cycles prefilled DMA-BUF buffers. The other draws and
waits for its fence before each commit. Both controls opened at 1910×922.
[Control source and output format](../fresh-vulkan/) · [Control hash](control.sha256)

| Control | Captured actions | Two-refresh actions | Median action to commit (ms) | Median after commit (ms) |
| --- | ---: | ---: | ---: | ---: |
| Prefilled DMA-BUF, timed out at 55 s | 117 | 61 | 0.010 | 31.662 |
| Fresh Vulkan DMA-BUF, complete | 300 | 288 | 5.650 | 27.191 |

The fresh control measured 33.597 ms p95. Both controls reproduced the
two-refresh interval independently of Modeler's UI and canvas rendering.
That narrows the next timing investigation to what happens between
Wayland commit and presentation on the installed display stack. The
specific cause of the longer interval and the refreshed five-run gate
remain open. [Control measurements](controls.csv)

The follow-up tested the installed Hyprland renderer and alternate
scheduler in a private Wayland-backed session. It found a small paired
timing difference while the physical output's commit and flip path
remained unobserved. [Nested scheduler comparison](../hyprland-scheduling/)

A five-pair physical comparison retested the original native build
that had passed all five trials and the refreshed study build. Both
showed two-interval cadence in the majority of updates and missed the
target in every matched run. [Original and refreshed comparison](../original-direct-comparison/)
