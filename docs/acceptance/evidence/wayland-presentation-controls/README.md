# Wayland presentation controls

The Modeler probe at `c9ee38337446b41168d82ec31e007e702a106718` ran on
the Dell Vostro 5590 with Intel UHD CML GT2 and Mesa 26.0.4. Hyprland
`ab6141897d57e609e24c571a762c30c963e0885a` drove the physical
1920×1080 eDP-1 display at 59.977 Hz and 1× scale with VRR off on
2026-11-24.

The release library staging used Plainroot UI 0.34.19 at `251ccdc` and
Toolkit 0.22.21 at `e5f8cc4`. The remaining Desktop dependencies came
from the pins at `8280cef`. The optional AT-SPI bridge was off. Each
completed trial ran 30 warm-up actions and measured the next 300 actions
with the same probe and fixture as the previous sweep.
[Display](monitor.json) · [Fixture and probe hashes](fixture-and-probe-sha256.txt) · [Review library hashes](review-libraries-sha256.txt)

## FIFO and buffer synchronization

The process-local registry filter withheld selected Wayland globals
from Mesa. Hiding `wp_linux_drm_syncobj_manager_v1` selected the
driver's implicit synchronization path. Hiding `wp_fifo_manager_v1`
selected Mesa's older frame-callback FIFO implementation. The normal
FIFO arm used the same filter with an empty list. Mesa's
`MESA_VK_WSI_DEBUG=nowlts` disabled timestamp requests while retaining
FIFO barriers. Wayland traces verified the selected paths.
[Filter source](filter-globals.c) · [Mesa 26.0.4 source](https://archive.mesa3d.org/mesa-26.0.4.tar.xz)

| Profiled mode | Swapchain images | One-refresh updates | Median | p95 |
| --- | ---: | ---: | ---: | ---: |
| Standard FIFO | 3 | 0 | 33.039 ms | 33.348 ms |
| FIFO, implicit sync | 3 | 0 | 33.036 ms | 33.482 ms |
| Frame-callback FIFO | 4 | 190 | 16.614 ms | 33.327 ms |
| Frame-callback FIFO, implicit sync | 4 | 167 | 16.644 ms | 33.334 ms |
| FIFO without timestamps | 3 | 196 | 16.652 ms | 33.331 ms |
| FIFO without timestamps, implicit sync | 3 | 235 | 16.927 ms | 33.275 ms |

Each profiled count covers the 299 gaps between the 300 recorded
presentations. Every sample matched its submitted frame. The
frame-callback path changed both the throttling protocol and Mesa's image
count. The three-image arms isolated the timing and synchronization
settings at a constant image count.
[Protocol operation counts](profile-summary.csv) · [Profiled action samples](profiles/)

| Setting, five interleaved unprofiled trials each | Median range | p95 range | Trials at or below 33.3 ms p95 |
| --- | ---: | ---: | ---: |
| Standard FIFO | 33.110–33.598 ms | 33.537–44.730 ms | 0 of 5 |
| FIFO without timestamps | 16.762–29.158 ms | 32.888–33.602 ms | 1 of 5 |
| FIFO without timestamps, implicit sync | 16.682–16.935 ms | 33.413–33.601 ms | 0 of 5 |

Work on the separate damage prototype overlapped the later interleaved
trials. The profiled comparison ran before that build. The unprofiled
series tests whether the one passing implicit-sync profile repeats. All
five repeats exceeded the target. The physical medium target remains open.
[Unprofiled samples and run order](interleaved/)

Five additional standard FIFO runs measured 33.466–33.532 ms p95 after
the temporary renderer build completed. The command initially intended
for the large series still selected the 100-node fixture. These runs
are reported as a repeat of the medium control.
[Repeated medium samples](repeated-medium/) · [Per-run summary](summary.csv)

## Incremental presentation

The driver advertised `VK_KHR_incremental_present`. A temporary Gfx
Vulkan build from `94b8172051fb4be0e06575c8983d196c2f9cc0dc` enabled
it for one profile. The renderer passed the conservative dirty rectangle
of the acquired image to `VkPresentRegionsKHR`. The control used the
same build with the extension disabled.
[Driver capabilities](driver-capabilities.txt) · [Vulkan damage region](https://docs.vulkan.org/refpages/latest/refpages/source/VkPresentRegionKHR.html) · [Temporary patch](incremental-present.patch)

Wayland recorded a 1122×806 rectangle for 328 of 332 damage requests.
The remaining four bounded the initial and resized surfaces. The
control sent full damage on all 332 requests. The p95 was 33.647 ms with
full damage and 33.659 ms with incremental damage. These measurements
use the diagnostic renderer build. Its 41 ordinary tests passed and its
two Wayland smoke tests passed with incremental presentation enabled.
[Damage profile samples](damage-profile/) · [Test results](tests.txt)

## Large fixture on the physical display

The corrected command verified 1,000 placements, 1,500 relationships,
and one additional system element for the boundary. Five runs completed
with the standard renderer, with the registry filter and profiling
disabled. Each completed 300 warm actions.

| Metric | Range across five runs |
| --- | ---: |
| Cold open to first usable paint | 233.629–291.545 ms |
| Warm private memory | 117.961–126.293 MiB |
| Warm p50 | 49.898–49.992 ms |
| Warm p95 | 50.344–66.594 ms |

The large fixture is characterized at this display setting. The
33.3 ms p95 target applies to the medium fixture. Both scale fixture
workspace tests passed with the standard renderer and review libraries.
[Large fixture samples and count](large/) · [Installed Modeler tests](tests.txt)

## Reproduce

Build the filter in a scratch directory with the Wayland client
development headers. Set `build` to the independently built Modeler
probe's directory and stage the recorded Plainroot libraries. Run the
probe on the reference display with `--canvas-input`.

```sh
cc -std=c17 -O2 -Wall -Wextra -Werror -fPIC -shared filter-globals.c \
  -o filter-globals.so $(pkg-config --cflags --libs wayland-client) -ldl
env LD_PRELOAD="$PWD/filter-globals.so" \
  PLAINROOT_DIAGNOSTIC_HIDE_WL_GLOBALS=wp_linux_drm_syncobj_manager_v1 \
  MESA_VK_WSI_DEBUG=nowlts \
  "$build/modeler-presentation-probe" "$build/scale-100.model.json" --canvas-input
```

Use an empty filter list for the matched control or
`wp_fifo_manager_v1` for the frame-callback control. Separate multiple
global names with commas. Set `WAYLAND_DEBUG=client`,
`PLAINROOT_PROFILE_RENDER=1`, and `PLAINROOT_PROFILE_RENDER_STAGES=1`
to capture a profile. Build and stage the Gfx Vulkan patch in a separate
checkout using `git apply --unidiff-zero`, then set
`PLAINROOT_DIAGNOSTIC_INCREMENTAL_PRESENT=1` for the incremental damage
profile. Run the same probe with `scale-1000.model.json` in place of the
medium fixture for the large sweep, with the diagnostic environment
variables unset.
