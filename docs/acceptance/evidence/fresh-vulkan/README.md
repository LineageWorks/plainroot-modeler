# Fresh Vulkan buffers on the reference display

The existing Modeler qualification remains at 33.320–33.649 ms p95 for
the 100-node fixture. This comparison uses the same installed Plainroot
Wayland library at `e05e057` and physical Dell Vostro 5590 reference
session. Hyprland `ab61418` used the Intel UHD CML GT2 and Mesa 26.0.4
with eDP-1 at 1920×1080, 59.977 Hz, 1× scale, and VRR off. All control
surfaces measured 1910×922. [Modeler qualification](../native-integration/) · [Monitor](monitor.json)

## Comparison

Both Vulkan arms render a full-surface clear and one moving colored
rectangle into a fresh image on every action. Both wait for a draw fence
before handoff. The FIFO arm presents the driver-managed swapchain with
`vkQueuePresentKHR`. The direct arm draws into a linear XRGB8888 GBM
buffer imported as a Vulkan color attachment, releases ownership to the
foreign queue family before the fence wait, and commits the Wayland
buffer after the fence completes. It waits for `wl_buffer.release`
before writing that buffer again. Readback checked the background and
moving marker in the first eight direct submissions, including buffer
reuse. An additional control used prefilled GBM buffers.
[Vulkan modifier import](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_image_drm_format_modifier.html) · [Foreign queue family](https://docs.vulkan.org/refpages/latest/refpages/source/VK_QUEUE_FAMILY_FOREIGN_EXT.html)

Five rounds interleaved the three arms in forward and reverse order.
Every process completed 30 warm-up actions and 300 measured actions
with profiling and presentation overrides disabled. The control
dispatches each action after feedback from the preceding presentation.

| Arm | Warm action-to-present p95 (ms) | Action to ready p95 (ms) | Median after handoff (ms) | One-refresh results per run |
| --- | ---: | ---: | ---: | ---: |
| Fresh Vulkan, driver FIFO | 33.299–33.421 | 1.685–1.722 | 31.285–31.336 | 0 of 300 |
| Fresh Vulkan, direct DMA-BUF | 16.727–16.865 | 6.249–6.281 | 10.493–10.536 | 298–300 of 300 |
| Prefilled direct DMA-BUF | 16.664–16.849 | — | 16.382–16.506 | 299 of 300 |

Handoff means the return of `vkQueuePresentKHR` or
`wl_surface_commit` on the client. The Wayland traces associate every
one of the 600 profiled samples with its commit and resulting presentation.
FIFO emitted 661 waits and 330 commit timestamps. The direct path issued
zero of either and imported four single-plane linear buffers. The driver
chose a multi-plane modifier for its swapchain. Both paths used the same
draw commands and produced XRGB8888 Wayland buffers. Both Vulkan arms
also completed 300 actions under UndefinedBehaviorSanitizer.
[Unprofiled results](runs.csv) · [Profiled results](profiled.csv) · [Wayland traces](traces/) · [Raw samples](samples/)

The timing advantage survived a fresh Vulkan draw and a completed fence
on this host. It applies to the control's clear and moving rectangle.
The Modeler gate still requires its normal canvas workload with the
100-node fixture. A candidate needs to preserve the rendered model and
handle buffer release, resize, and fallback while running the existing
qualification.

## Reproduce

Build against installed Plainroot Wayland, Wayland client and protocol
development files, GBM, and Vulkan. The two patches extend the same
base control used for the prefilled buffer comparison.

```sh
evidence="$PWD/docs/acceptance/evidence"
scratch=$(mktemp -d)
cp "$evidence/presentation-cadence/shm-control.c" "$scratch/"
cp "$evidence/fresh-vulkan/vulkan-buffer.c" "$evidence/fresh-vulkan/vulkan-buffer.h" "$scratch/"
git -C "$scratch" apply --unidiff-zero \
  "$evidence/native-integration/dmabuf-control.patch" \
  "$evidence/fresh-vulkan/fresh-draw-control.patch"
cd "$scratch"
protocol="$(pkg-config --variable=pkgdatadir wayland-protocols)/stable/linux-dmabuf/linux-dmabuf-v1.xml"
wayland-scanner client-header "$protocol" linux-dmabuf-v1-client.h
wayland-scanner private-code "$protocol" linux-dmabuf-v1.c
cc -std=c17 -O2 -Wall -Wextra -Werror -I. \
  -o presentation-control shm-control.c vulkan-buffer.c linux-dmabuf-v1.c \
  $(pkg-config --cflags --libs plainroot-wayland wayland-client gbm vulkan)
node=/dev/dri/by-path/pci-0000:00:02.0-render
timeout 45 ./presentation-control --vulkan-fifo "$node"
timeout 45 ./presentation-control --vulkan-dmabuf "$node"
timeout 45 ./presentation-control --dmabuf "$node"
```

Run on the physical Wayland session with the Intel ICD selected. Capture
stdout as CSV. Set `WAYLAND_DEBUG=client` and capture stderr for a
separate protocol run. [Compiled control hash](control-sha256.txt)
