# Installed Modeler with the accessibility review libraries

An independent checkout built and installed Modeler in release mode. Meson
detected layout reuse, and the loader resolved both review libraries in the
staged prefix.

| Input | Revision |
| --- | --- |
| Modeler 0.1.0 | `09283c9b98f6605b770fbec3ab5d91ede41c2c23` |
| UI 0.34.17 | `5af773507e88baf3c4880afaf03e74a8f00a8d46` |
| Toolkit 0.22.18 | `8d993df2c9edea3ae0d81a4e7ae0db0db4600ab6` |
| Other Desktop libraries | Pins at `8280cefb5fc5e3b7a8754609eb8cb0f2e9690809` |

All seven Modeler tests passed. The installed launcher and sample matched
their sources. All four catalogs passed `msgfmt --check` and `msgcmp` against
the extracted source messages, matched the installed catalogs, and appeared
in the installed command's localized help. The installed executable ran
the native MCP approval and Undo workflow with an independent AT-SPI
client, which also verified focus, mixed-script editing, and text geometry.
[Meson checks](configuration.txt) · [Tests](installed-tests.txt) · [Localization](installed-locales.txt) · [MCP](mcp.txt) · [AT-SPI](platform.txt) · [Modeler link entries](modeler-needed.txt)

## Physical display

On eDP-1 at 59.977 Hz, one complete medium run measured 33.017 ms p95
and one complete large run measured 66.451 ms p95. Three further medium
runs ended early when a pan did not move the canvas. During the third
attempt, a compositor observer recorded that the window lost focus
42.5 ms before the final recorded action, which was a zoom. The next
keyboard pan failed. The earlier five-run physical-display qualification
still applies to its recorded dependency set.
[Physical display traces](reference/) · [Earlier qualification](../camera-repaint/)

## Nested Wayland characterization

The nested Hyprland session used the Dell Vostro 5590, Intel UHD CML GT2,
Intel Vulkan ICD, and the English Noto Sans configuration. The compositor
reported 60 Hz at 1× scale with VRR disabled. The probe rendered a
1366×768 window and its feedback reported a zero refresh interval.
The accessibility bridge and render profiling were disabled during the
timing runs. The two fixtures have the same hashes as the physical run.

All five runs for each fixture completed with 30 warm-up actions and
300 samples per run. Each sample was matched to a later presented frame.
Each run includes 75 keyboard pans, 75 wheel pans, and 150 zooms.

| Fixture | Cold open | Warm private memory | Warm p50 | Warm p95 |
| --- | ---: | ---: | ---: | ---: |
| 100 nodes and 150 edges | 183.9–280.1 ms | 93.0–103.2 MiB | 16.536–32.801 ms | 16.848–33.425 ms |
| 1,000 nodes and 1,500 edges | 255.7–440.4 ms | 115.4–121.1 MiB | 33.265–49.856 ms | 50.189–129.811 ms |

The first nested medium run had one discarded frame and measured 33.425
ms p95. The remaining four measured 16.848–17.326 ms p95. This nested
session has its own frame timing and window geometry. A five-run
qualification of the combined dependencies on the named physical
display remains incomplete.
[Summary](nested/summary.csv) · [Monitor](nested/monitor.json) · [Run order](nested/run-order.txt) · [Raw runs](nested/) · [Fixture hashes](fixture-sha256.txt)
