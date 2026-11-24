# Native direct Wayland presentation

The local Desktop `modeler-direct-presentation-review` branch pins these
release-build inputs. The ordinary Modeler launcher sets the Toolkit toplevel
preference. Gfx validates the Vulkan device, compositor format and modifier,
and Wayland buffer import before enabling direct presentation. The ordinary
FIFO path is the fallback on unsupported configurations.

| Repository | Tested revision |
| --- | --- |
| Plainroot Modeler | `b5af354884aba019cb02f3f68dbaeed7c691ac1c` |
| Plainroot Desktop review | `77ee1228354233c00ae2886d28882388dd8cc3fa` |
| Plainroot UI 0.34.21 | `3aa339a705b50bed6b7402a9763c1af51192a4ee` |
| Plainroot Toolkit 0.22.23 | `1f0f4cefb04f318328892fef123276bd717691e8` |
| Plainroot Gfx Vulkan 0.5.2 | `439994ed5b1476b482ce6ccd6a302ea0478483b0` |

The other Desktop pins and native dependencies match the
[native integration build](../native-integration/). Gfx used
`-Dwayland_dmabuf=enabled`, Toolkit used `-Dtray=false`, Settings Client used
`-Dglib_event_context=false`, and HarfBuzz used its native configuration.
The independently cloned Modeler was configured against the installed
prefix, and the built app was installed separately. Its changed build inputs
were checked byte for byte against the source commit. Gfx passed 44 tests,
Toolkit passed 16, and Modeler passed seven. Modeler also passed all seven
with the previous Toolkit, where the new API link probe reported `NO`.
[Probe, fixtures and library hashes](build-sha256.txt)

## Physical display

The Dell Vostro 5590 used Intel UHD CML GT2, the Mesa 26.0.4 Intel Vulkan
driver, Hyprland `ab6141897d57e609e24c571a762c30c963e0885a`, and its eDP-1
1920×1080 panel at 59.977 Hz, 1× scale and VRR off. The app surface measured
1910×922. Toolkit's English sans-serif list starts with Noto Sans Regular.
[Monitor](monitor.json) · [Resolved font list](../native-integration/font-faces.tsv)

Five rounds ran the 100-node, 150-edge fixture through the default launcher
preference and through the probe's `--fifo` control. The same five rounds
also measured the default path with the 1,000-node, 1,500-edge fixture. Each
run measured 300 pan and zoom presentations after 30 warm-up actions. The
qualification runs had profiling and driver overrides disabled.

| Fixture and presentation | Cold open (ms) | Warm private memory (KiB) | p50 (ms) | p95 (ms) | Runs at or below 33.3 ms p95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Medium, native direct | 178.458–371.017 | 120,972–126,640 | 16.679–16.970 | 16.935–16.987 | 5 of 5 |
| Medium, FIFO control | 152.452–291.723 | 101,292–107,072 | 33.077–33.607 | 33.328–33.644 | 0 of 5 |
| Large, native direct | 258.892–459.930 | 145,052–151,828 | 33.506–66.955 | 49.883–66.991 | Characterization |

Four medium native runs each recorded one discarded presentation. The
probe kept the original action timestamp when it measured the replacement.
The direct buffer pool increased warm private memory by about 19 MiB per
paired medium run. The large fixture establishes a local baseline.
[Per-run results](runs.csv) · [Raw unprofiled samples](samples/)

Separate traced runs selected Intel X-tiled XRGB8888 buffers with four images
in the direct pool. A build with `-Dwayland_dmabuf=disabled` exercised the
same Toolkit and default Modeler preference and completed all 300 samples
via FIFO. The `--fifo` control also completed 300 samples via FIFO.
[Joined trace summary](profiled.csv) · [Timing and protocol traces](traces/)

## Installed runtime

The installed app rendered the notes fixture on the physical display with
both the direct path and the build-time FIFO fallback. The cropped captures
matched at 1,759,671 of 1,761,020 RGB pixels (99.92%).
[Direct capture](direct-context.png) · [FIFO fallback capture](fallback-context.png)

The nested Hyprland compositor's window-backed `WAYLAND-1` output provided
visible frames at 1× and 2× scale and after returning to 1×. Modeler moved
from a 1366×768 logical window to 683×384 and back. Both backends rendered
the compact workspace with the context nodes, relationship labels, and legend
at 2×. The complete 2× captures matched at 1,049,080 of 1,049,088 RGB pixels.
All differences were confined to the compositor's startup-warning underline.
The same test confirmed restoration of the 1× workspace for both backends.
The earlier headless-output run recorded frame submission at 768×1024 logical
and 1536×2048 physical. Its screencopy showed the compositor background.
[Direct 2× capture](direct-scale2-context.png) · [FIFO 2× capture](fallback-scale2-context.png) · [Comparison and commands](scale-transition.txt)

All 15 combinations of three window sizes and five shipped languages passed
the native File-menu probe. An independent D-Bus client checked menu order,
child events, Escape focus restoration and Open. A session without a file
chooser portal used Modeler's native path form to save both C4 views and
reopen an edited local copy. An external MCP SDK verified a shared rename and
view-local move after approval, and one GUI Undo restored both views exactly.
All of these app processes selected direct presentation. They used an isolated
Fontconfig file limited to Noto Sans, Noto Sans Arabic, and Noto Sans Hebrew.
The installed library dependency audit and the live native workflow showed no
GNOME toolkit or AT-SPI client libraries. The formative study and participant
screen-reader and braille checks remain open.
[Runtime transcript](runtime.txt) · [Linked libraries](linked-libraries.txt)

An independent AT-SPI client repeated proposal review and mixed-script text
editing against these exact installed libraries. It verified bulk cache scope
and stable IDs, review text bounds, modal focus restoration, Unicode offset and
selection events from compositor keys, and focus recovery after switching
windows. The external MCP SDK verified both the accepted move and rename and
their exact Undo. [Native accessibility transcript](accessible-editing.txt)

## Repeat the timing probe

Build a local installed prefix from the Desktop pins above. Configure
Modeler in a separate checkout with `PKG_CONFIG_PATH` and `LD_LIBRARY_PATH`
pointing at that prefix and select the Intel ICD for the named reference
host. Use the same installed shaders on all three paths.

```sh
timeout 55 "$modeler_build/modeler-presentation-probe" "$modeler_build/scale-100.model.json"
timeout 55 "$modeler_build/modeler-presentation-probe" "$modeler_build/scale-100.model.json" --fifo
timeout 55 "$modeler_build/modeler-presentation-probe" "$modeler_build/scale-1000.model.json"
```

The probe reports `direct_presenter=1` after a direct frame and `0` on the
FIFO path. For diagnostic runs, set `WAYLAND_DEBUG=client`,
`PLAINROOT_PROFILE_RENDER=1`, and `PLAINROOT_PROFILE_RENDER_STAGES=1`.
Capture stdout and stderr separately and join them with
`tests/presentation_phases.py` from the Modeler checkout.
