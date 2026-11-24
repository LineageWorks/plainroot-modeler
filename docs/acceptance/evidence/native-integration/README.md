# Native Modeler integration

Local Desktop review `139e30d38234b038ccd25281f36b1eb1ddafbd5f` stages
the native dependencies on Desktop `e7d5a5a`. Toolkit `0ae45e4` and UI
`3aa339a` preserve Lua tabs, view switchers, disclosures, and selection
groups from that baseline. The UI traversal exposes the disclosure
header action when the body is collapsed. A regression test checks the
child order in both states. Toolkit used `-Dtray=false`, Settings Client
`54ffbed` used `-Dglib_event_context=false`, and HarfBuzz 13.1.0 used its native
configuration. The review commits are on local
`modeler-native-integration` branches.
[Native library build details](../native-dependencies/)

The UI build reproduced an intermittent visual paragraph worker startup
failure. The worker previously started in the member initializer list
before the stop flag was initialized. UI `3aa339a` starts the thread in the
constructor body after all of its state is initialized. The existing
cancellation test passed 99 of 100 runs before the fix and 100 of 100 after
the fix, using four parallel processes in each sweep.

## Independent installation and runtime

Modeler `b3a7deaf58833f536176c7a0bec705d385840543` was configured, built,
tested, and installed from a fresh local clone against the installed
release library prefix. UI passed 23 tests, Toolkit passed 16 with tray
disabled, and Modeler passed seven. The Toolkit portal test used a private
Unix session bus. The linked dependency closure and the live application
maps showed no GTK, GDK, GLib, GIO, GObject, GModule, libadwaita, ATK, or
AT-SPI client library. [Linked library names](linked-libraries.txt)

All 15 combinations of window size and shipped language passed the native
File-menu probe. It checked the ordered actions, AT-SPI child and
expansion events, Escape focus restoration, and opening a local file. A
separate portal-free session saved the model with both C4 views and
reopened a modified model. Python MCP SDK 1.25.0 sent a shared rename and
a view-local move. The installed app approved the proposal and one GUI
Undo restored both views exactly. The AT-SPI provider tests used a private
sd-bus peer. Participant screen-reader and braille use remains open.
[Runtime results](runtime.txt)

Both workflows also passed with an isolated Fontconfig file limited to
Noto Sans, Noto Sans Arabic, and Noto Sans Hebrew. The probe confirmed the
Fontconfig override in each live Modeler process. This exercises the
standalone app with an explicit set of fonts and a private session bus.
[Isolated font list](noto-font-faces.tsv)

## Physical display and direct buffer controls

The Dell Vostro 5590 ran Hyprland
`ab6141897d57e609e24c571a762c30c963e0885a` with Intel UHD CML GT2,
the Intel Mesa 26.0.4 Vulkan driver, and the built-in 1920×1080 eDP-1 panel
at 59.977 Hz and 1× scale with VRR off. The windows measured 1910×922.
The Modeler probe used the Toolkit English sans-serif font list headed
by Noto Sans Regular. [Monitor](monitor.json) · [Resolved font list](font-faces.tsv)

Five rounds each ran the standard 100-placement Modeler probe, both
direct buffer controls in alternating order, and the standard
1,000-placement Modeler probe. Each run recorded 300 presentations after
30 warm-up actions, with profiling and present-mode overrides disabled.

| Fixture or control | Cold open range (ms) | Warm private memory (KiB) | p50 range (ms) | p95 range (ms) | Runs at or below 33.3 ms p95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Modeler, 100 nodes and 150 edges | 153.477–158.591 | 104,784–105,208 | 33.020–33.118 | 33.320–33.649 | 0 of 5 |
| Modeler, 1,000 nodes and 1,500 edges | 234.161–266.641 | 129,548–132,472 | 33.509–50.002 | 50.140–50.320 | Characterization |
| Direct shared memory | 43.118–60.624 | — | 16.627–16.670 | 16.739–31.990 | 5 of 5 |
| Direct Intel DMA-BUF | 52.268–65.725 | — | 16.420–16.657 | 16.675–32.547 | 5 of 5 |

The small Wayland control alternates prefilled buffers of the same size
and colors. Its DMA-BUF arm allocates linear XRGB8888 buffers through GBM
on the Intel render node and imports them into Wayland. The protocol
smoke run verified the import and completed 300 measured presentations.
Between 228 and 299 of the 300 updates in each unprofiled DMA-BUF run
were visible on the next refresh. This shows what direct presentation
can achieve with a ready GPU-backed buffer. A follow-up exercised a
fresh GPU draw and fence before each direct handoff.
[Fresh Vulkan control](../fresh-vulkan/)
The later Toolkit presenter completed the reference timing gate.
[Native direct presentation](../native-direct-presentation/)
[Per-run results](physical.csv) · [Samples](samples/) · [DMA-BUF protocol trace](dmabuf-wayland.log.gz) · [Probe and fixture hashes](probe-sha256.txt)

### Reproduce the direct buffer controls

Use the installed Plainroot Wayland library, Wayland client headers and
protocols, GBM, and the Intel render node. The patch extends the existing
shared-memory control in a scratch directory.

```sh
evidence="$PWD/docs/acceptance/evidence"
scratch=$(mktemp -d)
cp "$evidence/presentation-cadence/shm-control.c" "$scratch/"
git -C "$scratch" apply --unidiff-zero "$evidence/native-integration/dmabuf-control.patch"
cd "$scratch"
protocol="$(pkg-config --variable=pkgdatadir wayland-protocols)/stable/linux-dmabuf/linux-dmabuf-v1.xml"
wayland-scanner client-header "$protocol" linux-dmabuf-v1-client.h
wayland-scanner private-code "$protocol" linux-dmabuf-v1.c
cc -std=c17 -O2 -Wall -Wextra -Werror -I. \
  -o presentation-control shm-control.c linux-dmabuf-v1.c \
  $(pkg-config --cflags --libs plainroot-wayland wayland-client gbm)
timeout 55 ./presentation-control
timeout 55 ./presentation-control --dmabuf /dev/dri/by-path/pci-0000:00:02.0-render
```
