# Mesa's Wayland commit timing on the reference display

The Intel Vulkan driver reported Mesa 26.0.4. Hyprland 0.57.0 was built
from `ab6141897d57e609e24c571a762c30c963e0885a`. The physical eDP-1 display
ran at 59.977 Hz with 1× scale and VRR off. The same Modeler probe
(`c9ee383`), fixture, and review libraries as the physical sweep were used.
Modeler runs measured 300 warm actions after 30 warm-up actions.
The seven installed-dependency Modeler tests passed.
[Driver](driver.txt) · [Monitor](unprofiled/monitor.json) · [Build inputs and fixture](../physical-focus-sweep/) · [Tests](modeler-tests.txt)

## Vulkan FIFO comparison

Mesa's `MESA_VK_WSI_DEBUG=nowlts` diagnostic disables its Wayland timestamp
requests. In the profiled comparison, Vulkan remained in FIFO with three
swapchain images. The default client emitted 329 commit timestamps and 661
FIFO waits. The diagnostic emitted zero timestamps and 332 FIFO waits.
Mesa's timestamped path adds a second surface commit with a FIFO wait.
[Traces](vulkan-trace/) · [Mesa 26.0.4 source archive](https://archive.mesa3d.org/mesa-26.0.4.tar.xz) · [Archive SHA-256](mesa-source-sha256.txt)

The profiled median fell from 33.050 to 16.941 ms. The p95 changed from
33.401 to 33.392 ms. Without profiling, five interleaved runs per setting
produced the following ranges.

| FIFO setting | Median range | p95 range | Runs at or below 33.3 ms p95 |
| --- | ---: | ---: | ---: |
| Default | 32.045–33.439 ms | 33.073–33.655 ms | 1 of 5 |
| Mesa timestamp diagnostic | 16.681–31.773 ms | 33.393–33.437 ms | 0 of 5 |

Four of the five diagnostic runs had a median below 17 ms. The timing
diagnostic is process-local. Modeler's physical-display gate remains open.
[Unprofiled traces and order](unprofiled/) · [Per-run summary](summary.csv)

## Shared-memory controls

The same 1910×922 shared-memory client exercised the FIFO and commit timing
protocols directly. After the first presentation, the timestamped controls
requested the previous presentation time plus one refresh interval, less
the stated lead. The extra commit carries a FIFO wait with no new buffer.
All seven arms recorded 300 updates. Protocol traces retain the request and
commit order.

| Shared-memory case | Median | p95 |
| --- | ---: | ---: |
| Direct | 16.580 ms | 31.930 ms |
| FIFO | 16.596 ms | 31.938 ms |
| FIFO with extra commit | 16.600 ms | 31.907 ms |
| FIFO with 0.5 ms timestamp lead | 33.201 ms | 33.569 ms |
| FIFO with timestamp and extra commit | 33.135 ms | 33.434 ms |
| FIFO with timestamp and extra commit, repeat | 33.601 ms | 33.654 ms |
| FIFO with timestamp and extra commit, 3 ms lead | 33.211 ms | 33.615 ms |

The timestamp request reproduced the two-refresh cadence through shared
memory. The FIFO barrier and extra commit alone preserved the one-refresh
median. A 3 ms lead still produced a two-refresh median. This narrows the
difference to the use of commit timing on this reference session. The
Vulkan diagnostic continued to have a two-refresh tail with timestamps
disabled.
[Initial controls](shared-memory/) · [Split controls](split/) · [Commit timing protocol](https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/commit-timing/commit-timing-v1.xml)

Three additional runs varied the timestamp lead with FIFO and the extra
commit enabled.

| Timestamp lead | Median | p95 | One-refresh updates |
| --- | ---: | ---: | ---: |
| 8 ms | 33.096 ms | 33.464 ms | 13 of 300 |
| 12 ms | 16.665 ms | 33.410 ms | 235 of 300 |
| 17 ms | 16.626 ms | 31.945 ms | 240 of 300 |

The 17 ms lead placed the requested time about 0.327 ms before the
previous presentation timestamp at this refresh rate. Hyprland's
installed source locks a pending surface state with a future timestamp.
It can release that state through an event-loop timer or when an output
presentation reports that the target is due by the upcoming flip. The
traces show the effect of the requested time. The compositor's actual
unlock path for an individual frame remains unmeasured.
[Lead controls](lead/) · [Hyprland implementation](https://github.com/hyprwm/Hyprland/blob/ab6141897d57e609e24c571a762c30c963e0885a/src/protocols/CommitTiming.cpp#L18-L87)

## Reproduce

Use the fixture and installed libraries from the physical sweep. Run the
probe with `--canvas-input` and capture stdout for each setting. For the
protocol comparison enable `PLAINROOT_PROFILE_RENDER=1`,
`PLAINROOT_PROFILE_RENDER_STAGES=1`, and `WAYLAND_DEBUG=client` and capture
stderr separately. The archived profile traces can be joined with
`tests/presentation_phases.py`.

From the Modeler checkout, build the shared-memory control against the
staged Wayland library and protocol data.

```sh
evidence="$PWD/docs/acceptance/evidence"
scratch=$(mktemp -d)
cp "$evidence/presentation-cadence/shm-control.c" "$scratch/"
git -C "$scratch" apply --unidiff-zero "$evidence/mesa-commit-timing/shm-timing.patch"
protocols=$(pkg-config --variable=pkgdatadir wayland-protocols)
for name in fifo commit-timing; do
  wayland-scanner client-header "$protocols/staging/$name/$name-v1.xml" "$scratch/$name-v1-client.h"
  wayland-scanner private-code "$protocols/staging/$name/$name-v1.xml" "$scratch/$name-v1.c"
done
cc -std=c17 -O2 -I "$scratch" "$scratch/shm-control.c" "$scratch/fifo-v1.c" "$scratch/commit-timing-v1.c" \
  -o "$scratch/shm-timing" $(pkg-config --cflags --libs plainroot-wayland wayland-client)
```

No argument selects direct commits. The comparison uses `--fifo`,
`--fifo-dummy`, `--fifo-timestamp`, `--fifo-timed`, and
`--fifo-timed-early` for the remaining cases.
For the lead comparison, set `PLAINROOT_SHM_TIMING_LEAD_MS` to 8, 12, or
17 and run the control with `--fifo-timed`.
