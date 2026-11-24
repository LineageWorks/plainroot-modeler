# Present modes and GPU readiness

The installed native Modeler review used Desktop `6d5db2b`, Toolkit
`0cd97cc`, UI `7026f1f`, and the independent Modeler executable built
from `aa54181`. These trials used the default pan and zoom sequence on
the 100-placement fixture. Each row in the run record covers 30 warm-up
actions and 300 measured presentations. [Platform review](../native-file-menu.md) · [Run record](runs.csv)

The Dell Vostro 5590 used its physical eDP-1 output at 1920×1080 and
59.977 Hz, with 1× scale and VRR off. Its Intel Mesa driver was 26.0.4.
Hyprland reported `general:allow_tearing=false` and
`render:new_render_scheduling=false`. Mode overrides applied to the
test processes.

## Present mode trials

The first native FIFO and immediate runs verified the actual Wayland
paths. The FIFO trace showed barriers and commit timestamps. The immediate
trace had zero FIFO barriers and emitted an asynchronous presentation hint
at each swapchain configuration. In unprofiled runs, FIFO measured
33.573 ms p95 and immediate measured 33.413 ms p95.

The final series ran five unprofiled trials per mode with the original
installed renderer. It interleaved mailbox and immediate in both orders.

| Mode | Median range (ms) | p95 range (ms) | Runs meeting 33.3 ms p95 |
| --- | ---: | ---: | ---: |
| Mailbox | 16.699–16.849 | 33.407–33.436 | 0 of 5 |
| Immediate | 16.683–16.772 | 33.381–33.433 | 0 of 5 |

## Draw-fence trials

A scratch build of Gfx Vulkan `94b8172051fb4be0e06575c8983d196c2f9cc0dc`
conditionally waited for the draw fence before `vkQueuePresentKHR`. The
matched controls used the same renderer with the wait disabled. Its 42
ordinary tests passed. The two Wayland smoke tests passed on the physical
session with the wait enabled. [Diagnostic patch](pre-present-fence.patch)

The traces join each measured action to its queued frame, draw stages,
present call, and presentation feedback. The refresh counts cover the
299 gaps between the measured presentations.

| Profiled mode | Median action to queue (ms) | Median fence wait (ms) | Median after present call (ms) | One-refresh gaps | p95 (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| FIFO, present after submit | 0.820 | — | 30.315 | 0 | 33.014 |
| FIFO, present after draw fence | 0.807 | 2.987 | 28.129 | 0 | 33.637 |
| Immediate, present after submit | 1.036 | — | 13.613 | 229 | 33.424 |
| Immediate, present after draw fence | 1.311 | 2.679 | 14.183 | 155 | 33.360 |

The fence was ready by 9.635 ms p95 from action in FIFO and by 11.915 ms
p95 in immediate mode. All 300 sampled fence waits succeeded in each
profiled arm. Both unprofiled FIFO trials with the wait
exceeded 33.3 ms p95 at 33.441–33.458 ms. Their controls also exceeded it
at 33.423–33.454 ms. Both immediate arms produced two unprofiled passes
each in the scratch build. The final native sweep above exceeded the
target in all five immediate runs.

These results leave the medium physical gate open. The ready buffer still
spent most of its FIFO latency after the present call. That interval
combines the driver handoff, compositor scheduling, and scanout.

## Reproduce

Use the installed native review and its independently built Modeler
presentation probe. Run the probe with `scale-100.model.json`. Leave
`MESA_VK_WSI_PRESENT_MODE` unset for standard FIFO, then set it to `mailbox`
or `immediate` for the process-local modes. Use `git apply --unidiff-zero`
with the diagnostic patch in a separate Gfx Vulkan checkout for the fence
comparison. Enable it with
`PLAINROOT_DIAGNOSTIC_PRESENT_READY=1`. To trace a run, also set
`PLAINROOT_PROFILE_RENDER=1`, `PLAINROOT_PROFILE_RENDER_STAGES=1`, and
`WAYLAND_DEBUG=client`. The probe and fixture hashes for this series were
`3a613480d65202f864d380ed2cb3808028cffcd1bb14bccfa4f61a2bf5c5cd99`
and `1aab76f34972a12f7ef399e02fda3d3508d19b5930b639dea789d1eb3cfe4b03`.
