# Direct presentation of the Modeler canvas

The installed Modeler probe built from `b3a7dea` ran against the native
Desktop review `139e30d`, with a scratch patch to Gfx Vulkan
`94b8172051fb4be0e06575c8983d196c2f9cc0dc`. The medium comparison
used the same 100-node fixture, probe, Toolkit, shaders, and renderer
build in both arms. The physical Dell Vostro 5590 used Intel UHD CML GT2, Mesa Vulkan
26.0.4, and Hyprland `ab61418` on eDP-1 at 1920×1080, 59.977 Hz,
1× scale, and VRR off. The measured surfaces were 1910×922.
[Native build](../native-integration/) · [Monitor](monitor.json) · [Build and fixture hashes](build-sha256.txt)

## Matched acceptance workload

The diagnostic uses the normal Modeler canvas commands, damage tracking,
text atlas, and Toolkit presentation feedback. It draws into four
GBM-backed DMA-BUF color attachments and waits for the draw fence before
a direct Wayland commit. It reuses each buffer after the compositor's
`wl_buffer.release`. The FIFO control leaves the diagnostic disabled.
A private preload adapter captures the underlying Wayland handles of the
Vulkan surface for the experiment.

Five rounds interleaved the two medium cases in alternating order,
followed by the large direct case. Each trial warmed up for 30 actions
and recorded the next 300 pan and zoom presentations, with profiling
disabled. The direct arm in these trials used the compositor-advertised
Intel X-tiled modifier.

| Case | Cold open (ms) | Warm private memory (KiB) | Warm p50 (ms) | Warm p95 (ms) | Medium runs at or below 33.3 ms p95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| FIFO, 100 nodes and 150 edges | 151.499–162.570 | 106,676–106,820 | 33.002–33.055 | 33.276–33.336 | 2 of 5 |
| Direct X-tiled, 100 nodes and 150 edges | 170.905–185.103 | 126,488–126,776 | 16.649–16.672 | 16.759–16.950 | 5 of 5 |
| Direct X-tiled, 1,000 nodes and 1,500 edges | 268.767–282.033 | 149,928–152,844 | 33.506–33.538 | 33.621–50.172 | Characterization |

The full medium Modeler workload met the numerical target under the
experimental presenter. It used about 19–20 MiB more warm private
memory and took longer to open on the reference host. The ordinary
installed configuration remains the release gate. Production modifier
selection, packaging, and failure fallback remain open.
[Per-run summaries](runs.csv) · [Raw samples](samples/)

## Draw and handoff timing

Four separate profiles matched each of 1,200 sampled actions to a
frame queued after the action and confirmed by presentation feedback.
The refresh counts use the 299 adjacent presentations in each trace.
The direct renderer uses a separate wait budget for draw completion.
An initial smoke reused the 2 ms swapchain acquire timeout and stopped
on its first draw fence. The recorded candidate allowed that fence to
complete normally.

| Case | Median render worker time (ms) | Median after handoff (ms) | One-refresh gaps out of 299 | p95 (ms) |
| --- | ---: | ---: | ---: | ---: |
| FIFO | 3.292 | 28.106 | 0 | 33.259 |
| Direct linear | 10.971 | 20.331 | 13 | 33.213 |
| Direct Intel Y-tiled | 6.172 | 9.044 | 275 | 33.092 |
| Direct Intel X-tiled | 6.045 | 9.067 | 279 | 33.008 |

The direct worker time includes the draw-fence wait. The after-handoff
interval starts at the return of the present operation on the client.
The linear buffer made most frames miss the next refresh despite
avoiding driver FIFO. Both tiled formats reduced the worker interval
and put most actions on the next refresh. The FIFO trace contained 661
FIFO waits and 329 commit timestamps. The direct X-tiled trace used the
four-buffer pool without those requests.
[Joined trace summaries](profiled.csv) · [Timing and protocol traces](traces/)

## Runtime checks

The installed app rendered the same context fixture with both paths in
cropped captures of the foreground 1910×922 Modeler window. The
captures show the same canvas contents and 95.8% of their RGB pixels
matched exactly. In a separate nested session the direct app rendered
at 1366×768, survived resizing to 768×1024, and rendered back at 1366×768
with a new buffer pool at each size. The nested FIFO capture was blank,
so the comparisons use the physical output.
[FIFO capture](fifo-context.png) · [Direct X-tiled capture](direct-context.png)

With the direct presenter enabled, the portal-free workflow saved and
reopened both C4 views. The external MCP SDK verified proposal approval
and one GUI Undo. The live candidate process had no audited GNOME
libraries in its mappings. The staged Gfx build passed 44 tests and
Modeler passed seven with the diagnostic disabled. This qualifies the
test path locally. Participant usability and screen-reader sessions
remain open. [Runtime transcript](runtime.txt)

## Reproduce

Apply the patch to a separate Gfx Vulkan checkout at `94b8172`. Build
and install the patched library against the verified native prefix.
Build the adapter with Vulkan, GBM, libdrm, and the Wayland client and
protocol development files. This launcher is for the experiment.

```sh
evidence="$PWD/docs/acceptance/evidence/modeler-direct-presentation"
gzip -cd "$evidence/renderer-diagnostic.patch.gz" | git -C "$gfx_src" apply
export PKG_CONFIG_PATH="$native_prefix/lib/pkgconfig"
export LD_LIBRARY_PATH="$native_prefix/lib"
meson setup "$gfx_build" "$gfx_src" --prefix "$gfx_prefix" --libdir lib --buildtype release
meson compile -C "$gfx_build"
meson install -C "$gfx_build" --no-rebuild
scratch=$(mktemp -d)
cp "$evidence/adapter.cpp" "$scratch/"
cd "$scratch"
protocol="$(pkg-config --variable=pkgdatadir wayland-protocols)/stable/linux-dmabuf/linux-dmabuf-v1.xml"
wayland-scanner client-header "$protocol" linux-dmabuf-v1-client.h
wayland-scanner private-code "$protocol" linux-dmabuf-v1.c
cc -std=c17 -fPIC -Wall -Wextra -Werror -c linux-dmabuf-v1.c $(pkg-config --cflags wayland-client)
c++ -std=c++23 -O2 -fPIC -shared -Wall -Wextra -Wpedantic -Werror -I"$gfx_src/src" \
  adapter.cpp linux-dmabuf-v1.o -o direct-presentation.so \
  $(pkg-config --cflags --libs wayland-client gbm libdrm vulkan) -ldl
export LD_LIBRARY_PATH="$gfx_prefix/lib:$native_prefix/lib"
export PLAINROOT_GFX_VULKAN_SHADER_DIR="$gfx_prefix/share/plainroot-gfx-vulkan/shaders"
timeout 45 "$modeler_build/modeler-presentation-probe" "$modeler_build/scale-100.model.json"
timeout 45 env LD_PRELOAD="$PWD/direct-presentation.so" \
  PLAINROOT_DIAGNOSTIC_DIRECT_PRESENTATION=1 PLAINROOT_DIAGNOSTIC_DIRECT_MODIFIER=intel-x \
  "$modeler_build/modeler-presentation-probe" "$modeler_build/scale-100.model.json"
```

Select the Intel ICD for the reference run. For the diagnostic traces
enable `WAYLAND_DEBUG=client`, `PLAINROOT_PROFILE_RENDER=1`, and
`PLAINROOT_PROFILE_RENDER_STAGES=1`. Capture stderr separately and
join it to stdout with `tests/presentation_phases.py` from the Modeler
checkout.
