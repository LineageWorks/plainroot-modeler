# Physical presentation measurements after keyboard focus recovery

The reference was the Dell Vostro 5590 with Intel UHD CML GT2, the Intel
Vulkan driver, and Hyprland 0.57.0. The eDP-1 monitor was 1920×1080 at
59.977 Hz and 1× scale with VRR off. Render profiling and the optional
AT-SPI bridge were disabled during timing. Meson detected layout reuse
in the fresh release build, and the seven installed-dependency Modeler
tests passed.
[Meson configuration](configuration.txt) · [Tests](modeler-tests.txt) · [Monitor](current/monitor.json)

| Input | Revision |
| --- | --- |
| Modeler and updated presentation probe | `c9ee38337446b41168d82ec31e007e702a106718` |
| Current UI 0.34.18 | `f2a670e5e6dc1f82bed119696627f90f9753de21` |
| Current Toolkit 0.22.19 | `919bee126b858252bd05efead699d0baa1661fa8` |
| Earlier UI 0.34.15, control | `5d3ae6545cb0ae975210d0d8c11dfcb66c04499e` |
| Earlier Toolkit 0.22.15, control | `11728f2e758301002cf26d9b7dab2b05655fb5ef` |
| Other Desktop dependencies | Pins at `8280cefb5fc5e3b7a8754609eb8cb0f2e9690809` |

## Initial sweep

The original probe from Modeler `09283c9` ran against the current
libraries. Four runs stopped at a pan that did not move the canvas,
and one complete medium run measured 33.682 ms p95. The compositor
reported several focus changes during the attempts.
[Original probe attempts](before/)

## Updated probe

The updated probe restores its canvas as the target of synthetic keyboard
input before starting an action's timer. It reports each focus request,
including the initial one. It sends the same 75 keyboard pans and 75
wheel pans through the UI handlers and performs the same 150 direct
zooms per completed run. Each action must produce a new presented frame.
The separate Wayland window-switch test verifies focus and typing on the
installed application. [Window reactivation evidence](../window-reactivation/)

Two medium runs measured 33.623–33.678 ms p95, above the proposed 33.3 ms
target. One large run measured 66.753 ms p95 and included a 46.1-second
gap before presentation. The second large run recorded one warm
sample and made no further progress after a compositor focus switch.
This series is incomplete.
[Updated probe traces](current/) · [Fixture hashes](current/fixture-sha256.txt)

## Comparison with the earlier qualified build

A second series alternated the earlier and current libraries over six
medium runs on the same display. Every run used the same executable
and fixture, with 30 warm-up actions and 300 recorded actions. The earlier
build measured 33.686–49.253 ms p95. The current build measured
33.640–49.814 ms p95. The last run of each build requested canvas focus
only at startup and still exceeded the target. The earlier five-run
qualification remains the result for its original session. The current
physical-display gate remains open.
[Comparison traces](control/) · [Run order](control/run-order.txt) · [All completed and partial results](summary.csv) · [Earlier qualification](../camera-repaint/)
