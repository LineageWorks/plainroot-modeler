# Camera repaint verification

The 2026-11-24 release build used an independent Modeler checkout and
installed dependencies under a temporary prefix. Meson linked its layout
reuse check against UI 0.34.15. A separate build against staged UI 0.34.14
selected the existing redraw path. Both Modeler builds passed their seven
tests. UI 0.34.15 passed all 21 of its tests, including the new checks for
deferred key input, a geometry edit inside a repaint callback, and resize.

| Input | Revision |
| --- | --- |
| Modeler application and probe | `c30e5f0c66d313a6479e8ccd99e77be859d9d3a2` |
| UI 0.34.15, review branch `modeler-layout-reuse` | `5d3ae6545cb0ae975210d0d8c11dfcb66c04499e` |
| Baseline desktop dependency pins | `8280cefb5fc5e3b7a8754609eb8cb0f2e9690809` |
| Toolkit 0.22.15 | `11728f2e758301002cf26d9b7dab2b05655fb5ef` |
| Render 0.16.2 | `62d25a2c2cddaaffbd23e5a2e89f312d3ec91581` |
| Gfx Vulkan 0.5.1 | `94b8172051fb4be0e06575c8983d196c2f9cc0dc` |
| Medium fixture SHA-256 | `1aab76f34972a12f7ef399e02fda3d3508d19b5930b639dea789d1eb3cfe4b03` |
| Large fixture SHA-256 | `e3af4689edd900337617b56fbb61ea4dce0e987cc5c22588f6ed57b45b2cc053` |

Install the baseline dependencies into one staged prefix, then install the
UI review revision into that prefix. Configure a fresh Modeler release
build with the staged `PKG_CONFIG_PATH` and `LD_LIBRARY_PATH`. Meson should
report `Plainroot UI layout reuse … links: YES`. The measured loader
resolved the staged UI shared library, which had SHA-256
`04b36f722d5c4a10193e4f661ece0e2dec8c9ce9b7d965eef6c13b7b35641d9d`.

The local Dell Vostro 5590 used Intel UHD CML GT2 with the Intel Vulkan ICD
and default FIFO. Hyprland 0.57.0 at `ab6141897` reported 59.977 Hz at
1920×1080, 1× scale, and VRR off on eDP-1. The probe used the English
Noto Sans configuration. Each run started a new process and used the
normal renderer with profiling disabled. After 30 warm-up actions, each
process recorded 75 keyboard pans, 75 wheel pans, and 150 direct zooms.

```sh
export PLAINROOT_GFX_VULKAN_SHADER_DIR="$STAGED_PREFIX/share/plainroot-gfx-vulkan/shaders"
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/intel_icd.x86_64.json
timeout 120 build/modeler-presentation-probe build/scale-100.model.json --canvas-input
timeout 120 build/modeler-presentation-probe build/scale-1000.model.json --canvas-input
```

[Run summary](summary.csv) · [Run order](run-order.txt) · [Monitor](monitor.json)

The additional medium run enabled Toolkit and Vulkan profiling. Its frame
join verified all 300 actions against their later queued jobs.
[Action breakdown](medium-profile-actions.csv) · [Frame join](medium-profile.phases.csv) · [Render trace](medium-profile.log.gz)

The installed application used the MCP Python SDK 1.25.0 in a private
1366×768 Wayland session. The client checked that the canvas preview kept
the proposal pending and both views unchanged. A click at the native
approval control shared the rename across views and moved only the
context placement. A click on Undo restored the baseline model.
[SDK transcript](mcp-sdk.txt) · [Preview](mcp-preview.png) · [Accepted](mcp-accepted.png) · [Undone](mcp-undone.png)

[UI tests](ui-review-tests.txt) · [Modeler tests, review UI](modeler-review-tests.txt) · [Modeler tests, earlier UI](repaint-fallback-tests.txt) · [Installed localization](installed-help.txt)
