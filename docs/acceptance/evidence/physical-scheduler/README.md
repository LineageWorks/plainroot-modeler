# Dell physical scheduler comparison

The refreshed GNOME-free study package ran on the Dell Vostro 5590's
1920×1080 eDP-1 panel at 59.977 Hz, scale 1, and VRR off. The app
opened at 1910×922 logical pixels. This used the same Modeler probe
and fixtures, Intel Vulkan driver, and Desktop `6a4cad0` libraries
as the earlier physical comparison.
[Build hashes](../refreshed-study-timing/sha256.txt) · [Monitor state](monitor.json) · [Earlier physical comparison](../original-direct-comparison/)

## Five paired medium trials

The installed Hyprland revision was
`ab6141897d57e609e24c571a762c30c963e0885a`. The experiment changed
`render:new_render_scheduling` through the compositor's runtime
control socket. It held variable frame scheduling on, asynchronous
output commits off, and direct scanout off. Five pairs alternated
default/alternate and alternate/default ordering. Each run used a
new Modeler process, 30 warm-up and 300 measured actions, and the
native DMA-BUF path with profiling disabled.
[Earlier nested scheduler trace](../hyprland-scheduling/) · [Option snapshots](options.json)

| Scheduler | Cold open (ms) | Warm private memory (KiB) | p50 (ms) | p95 (ms) | Runs within 33.3 ms p95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Default | 166.095–377.120 | 99,240–99,760 | 16.937–16.978 | 16.950–33.271 | 5 of 5 |
| Alternate | 206.510–374.792 | 99,300–99,896 | 16.884–16.930 | 16.897–16.944 | 5 of 5 |

All 1,495 consecutive measured gaps with the alternate scheduler were
one interval. With the default scheduler, 1,403 were one interval,
90 were two intervals, and two were longer. Gaps are rounded to the
nearest reported refresh period using timestamps reconstructed from
the probe's action timestamps and latencies. The first pair showed
the largest p95 difference. Both schedulers met the target in the
other four pairs with p95 near one interval.
[Per-run measurements](runs.csv) · [Per-action samples](samples/)

The experiment restored the original effective scheduler value
(`false`) after each alternate run and at exit. The final compositor
snapshot reports the restored value as explicitly set in this session.

## Separate medium and large sweeps

Two further sweeps each alternated a medium run and a large run for
five rounds. The first sweep held the original scheduler value. The
second held the alternate scheduler on through all five rounds and
then restored the original value. Both used the same uninstrumented
probe and a process-scoped idle inhibitor. The monitor snapshots
matched before all launches. The separate sweeps exercise each
scheduler across both workloads.

| Scheduler and fixture | Cold open (ms) | Warm private memory (KiB) | p50 (ms) | p95 (ms) | Medium target |
| --- | ---: | ---: | ---: | ---: | ---: |
| Default, 100 nodes and 150 edges | 179.530–387.579 | 99,356–99,560 | 16.776–33.058 | 16.951–33.396 | 2 of 5 |
| Alternate, 100 nodes and 150 edges | 172.286–446.966 | 98,548–99,908 | 16.728–16.916 | 16.901–33.092 | 5 of 5 |
| Default, 1,000 nodes and 1,500 edges | 264.239–662.093 | 123,336–124,924 | 33.555–66.962 | 50.206–83.634 | Characterization |
| Alternate, 1,000 nodes and 1,500 edges | 277.458–660.891 | 122,748–126,168 | 33.559–66.903 | 50.258–83.575 | Characterization |

The medium fixture met the reference target for all ten runs with
the alternate scheduler across the paired and separate sweeps.
The default scheduler met it in seven of ten, and earlier runs also
varied. The large fixture retained multi-interval latency under both
schedulers. The full sweeps ran in sequence, so their timing difference
can include changes in session conditions as well as scheduler behavior.
The final runtime value was `false`.
