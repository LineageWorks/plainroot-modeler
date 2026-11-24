# Native keyboard accessibility events

The installed Modeler `c9ee383` ran at 1366×768 in a private Hyprland
Wayland session with `en_US.UTF-8` on 2026-11-24. The review build used
Plainroot UI 0.34.19 (`251ccdc3577a72ae5dbef409ce27d7f5e84be503`) and
Toolkit 0.22.21 (`e5f8cc43c43dc61f62b376c561644d437c355832`). UI passed
22 tests, Toolkit passed 12, and the previously installed Modeler passed
its seven tests with the review libraries. Each library's direct
shared-library dependencies matched those of the previous review build.

The independent client populated the Name field with `Aéא🙂`, selected
character offsets 1–3, then switched to a second Wayland window and
back. Compositor Backspace removed `éא`. With Toolkit 0.22.20
(`f0d5109`), direct text queries returned `A🙂` and the event assertion
timed out. The same assertion passed with Toolkit 0.22.21.

| Compositor key | Verified AT-SPI event or field state |
| --- | --- |
| Backspace | Deleted `éא` at character offset 1 with length 2. The caret moved to 1 and the selection cleared. |
| Left | The caret moved to character offset 0. |
| Shift+Right | The caret moved to 1 and the selection extended over character offsets 0–1. |
| x | Deleted `A` at character offset 0 with length 1 and inserted `x` at the same offset. The field contained `x🙂`. |

The window test also verified the bulk cache scopes, review explanation,
MCP approval and exact undo, and direct AT-SPI edit methods.
[AT-SPI event protocol](https://gnome.pages.gitlab.gnome.org/at-spi2-core/devel-docs/doc-org.a11y.atspi.Event.Object.html)

Both reader runs used Odilia 0.1.4 at
`2267d76e52fd0e732663bb5a5faac0812e1ea2b9`, a 16 MiB debug worker
stack, and the existing private speech and test-input setup. The run
with the original event handling still spoke text from the initial
`Reader` value. The diagnostic reader registered for `TextChanged`,
applied the changes to its cache before handling subsequent caret
events, and used Unicode character indices for cached text edits. It
also used the cache-key correction from the previous experiment. Under
the same compositor workflow, it sent `Aéא🙂` and the newly typed
`x` for speech when the caret moved. The diagnostic reader only ran
in the private test session.
[Reader and speech setup](../odilia/)

Repeat the independent probe with the installed review build, the MCP
fixture, `PLAINROOT_TOOLKIT_ATSPI=1`, and a second window process in the
private Wayland session.

```sh
python tests/platform_accessibility_modal_probe.py PID MCP_TRANSCRIPT \
  --cache --geometry --native-text-events --focus-peer PEER_PID
```

The protocol check read the proposal contents. Reading the proposal via
the user's usual screen-reader commands, braille, and participant
completion remain open.
[Selected transcripts](native-events-and-speech.txt) · [Participant script](../../platform-screen-reader-session.md)
