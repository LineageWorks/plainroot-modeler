# Modeler text geometry over AT-SPI

The private Hyprland session used installed Modeler `c30e5f0`, Plainroot UI
0.34.17 at `5af773507e88baf3c4880afaf03e74a8f00a8d46` on
`modeler-accessibility`, and Toolkit 0.22.18 at
`8d993df2c9edea3ae0d81a4e7ae0db0db4600ab6` on `modeler-atspi`.
The remaining staged libraries came from the camera repaint baseline
at desktop `8280cefb`. The application enabled
`PLAINROOT_TOOLKIT_ATSPI=1`.

An independent AT-SPI client round-tripped a visible character and checked
range bounds in the MCP review paragraph. In the Model properties field,
it round-tripped four characters spanning accented Latin, Hebrew, and a
supplementary-plane character, compared parent-relative and window-relative
coordinates, and checked that a point outside the field has no offset.
The same session repeated approval, focus restoration, text editing, and
undo. The MCP SDK independently verified the shared name, the context-only
move, and the restored baseline after undo.
[Platform transcript](platform.txt) · [MCP transcript](mcp.txt)

All 22 UI tests, 12 Toolkit tests, and seven Modeler tests passed. The UI
geometry test compares bounds with the rendered glyph position and covers
bidirectional text, ellipsized text, multiline editing, and clipped and
scaled scrolling. Toolkit's shared-library link entries matched the
preceding modal and text build. Plainroot implements the bridge over
sd-bus. The independent probe uses the AT-SPI client bindings only during
testing.
[UI tests](ui-tests.txt) · [Toolkit tests](toolkit-tests.txt) · [Modeler tests](modeler-tests.txt) · [Toolkit dependencies](toolkit-needed.txt)

Follow the [modal probe setup](../atspi-modal-text/) and append `--geometry`
when running the probe with these revisions. Wayland window and parent
coordinates are available. Absolute screen coordinates and an actual
screen-reader session remain open.
[Integration probe](../../../../tests/platform_accessibility_modal_probe.py) · [AT-SPI text interface](https://github.com/GNOME/at-spi2-core/blob/main/xml/Text.xml)
