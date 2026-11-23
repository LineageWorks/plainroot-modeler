# Where the physical presentation time is spent

These diagnostics used the Dell Vostro 5590, Intel UHD CML GT2, Intel Vulkan
driver, and the 59.977 Hz eDP-1 display used for the physical sweep. The
Modeler executable and the installed current and earlier library revisions
match that sweep. All Modeler runs used the 100-node fixture, 30 warm-up
actions, and 300 measured actions. Toolkit and Vulkan profiling were on.
[Display](monitor.json) · [Fixture hashes](fixture-sha256.txt) · [Build revisions and unprofiled runs](../physical-focus-sweep/)

## Vulkan profiles

Every sample matched a frame queued after the action and an advancing
command revision. Most updates appeared two output refresh intervals
apart. One reported interval was 16.673 ms. Two intervals total about
33.346 ms, close to the 33.3 ms target. Some actions began just before
the compositor's timestamp for the preceding presentation. The frame join
retains the signed difference and the number of output intervals.

| Build or control | Median action to queue | Median command recording | Median after Vulkan present call | Action-to-present p95 |
| --- | ---: | ---: | ---: | ---: |
| Current FIFO | 0.850 ms | 1.011 ms | 29.941 ms | 33.630 ms |
| Earlier FIFO | 0.594 ms | 0.629 ms | 31.259 ms | 33.638 ms |
| Current mailbox | 0.807 ms | 0.781 ms | 30.441 ms | 33.556 ms |
| Full diagram before marker control, FIFO | 0.672 ms | 0.761 ms | 30.398 ms | 33.648 ms |
| Moving marker, FIFO | 0.371 ms | 0.422 ms | 30.300 ms | 50.242 ms |
| Full diagram after marker control, FIFO | 0.717 ms | 0.732 ms | 31.241 ms | 33.656 ms |

The Vulkan renderer reported the requested mode and three swapchain images
in each run. Mailbox lowered the number of misses in its diagnostic
but still exceeded the target at p95. The marker control drew a colored
rectangle whose position tracked pan and zoom. It kept the same Modeler
workspace, input handlers, viewport, and presentation probe. The faster
command recording still left a roughly 30 ms interval after the present
call.
[Probe output and render traces](profile/) · [Temporary marker patch](marker.patch)

## Wayland shared-memory control

At the same 1910×922 surface size, two shared-memory runs measured
31.965 and 31.969 ms p95. The control submitted a new prefilled buffer
after each presentation using Plainroot Wayland. Of 300 measured
updates per run, 239 and 240 appeared after one refresh interval.
[Shared-memory samples](shared-memory/) · [Control source](shm-control.c)

In one additional pair with client protocol logging enabled, all 600
sample timestamps matched a request, the next commit for that surface,
and its feedback event. The wl_surface.commit timing is the client's
protocol log entry. The elapsed interval to feedback includes delivery
and dispatch by the client.

| Buffer path | Median feedback request to commit | Median commit to feedback dispatch | Action-to-present p95 |
| --- | ---: | ---: | ---: |
| Modeler Vulkan FIFO | 3.055 ms | 29.149 ms | 33.378 ms |
| Wayland shared memory | 0.029 ms | 16.645 ms | 31.922 ms |

The Vulkan protocol trace records DRM sync object acquire and release
points. The measurements locate most of the delay after the client
commits its Vulkan buffer. The two buffer paths also differ in rendering,
buffer import, and synchronization.
[Protocol logs and joins](wayland/)

## Vulkan draw fence

An isolated Gfx Vulkan build from `94b8172051fb4be0e06575c8983d196c2f9cc0dc`
waited for the draw fence after a successful Vulkan present call and logged
when the wait completed. Each of the 300 samples matched a draw fence that
became ready before its reported presentation. The action-to-fence interval
was 6.613 ms median and 9.822 ms p95. The interval from the completed draw
fence to presentation was 26.359 ms median and 28.935 ms p95. The probe
measured 33.428 ms end to end at p95.

The draw-fence and protocol traces place the remaining delay after draw
completion and surface submission. They leave buffer handoff, compositor
scheduling, and scanout combined. The physical Modeler target remains open.
[Draw fence trace](profile/draw-fence.log.gz) · [Diagnostic patch](draw-fence.patch) · [Refresh intervals](refresh-summary.csv)

## Reproduce the timing analysis

Rebuild the Modeler probe from the recorded revision and stage the
libraries from the physical sweep. The marker patch is applied in a
separate checkout. Set `PLAINROOT_MODELER_PROBE_MARKER=1` to draw the
marker and leave it unset for the surrounding full-diagram runs.
The draw-fence patch is applied to the recorded Gfx Vulkan revision in
its own checkout and enabled with `PLAINROOT_PROFILE_RENDER_DRAW_FENCE=1`.
Set `PLAINROOT_PROFILE_RENDER_PRESENT_MODE=mailbox` for the mailbox
diagnostic. Confirm the actual mode in the render trace.

Use the following commands from the Modeler checkout to read the archived
traces or build the shared-memory control against the staged Wayland library.

```sh
evidence=docs/acceptance/evidence/presentation-cadence
python3 tests/presentation_phases.py "$evidence/profile/current-fifo.csv" "$evidence/profile/current-fifo.log.gz"
PYTHONPATH=tests python3 "$evidence/wire_join.py" "$evidence/wayland/vulkan.csv" "$evidence/wayland/vulkan.log.gz"
cc -std=c17 -O2 "$evidence/shm-control.c" -o shm-control $(pkg-config --cflags --libs plainroot-wayland wayland-client)
```

For a new capture, enable `PLAINROOT_PROFILE_RENDER=1` and
`PLAINROOT_PROFILE_RENDER_STAGES=1`. Use `--canvas-input` and redirect
the probe's stdout and stderr separately. Set `WAYLAND_DEBUG=client` to
include the client's protocol events for the commit-to-feedback analysis.
