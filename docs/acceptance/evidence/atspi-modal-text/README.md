# Modal and text interoperability

The private Wayland session used installed Modeler `c30e5f0`, Plainroot UI
0.34.16 at `18f6e300ab3dc36b1b6c1554a06f76f6c1ea8c87` on
`modeler-accessibility`, and Toolkit 0.22.17 at
`c62d7cd5724e8151be0b35f35b9f4a1541940021` on `modeler-atspi`.
The other staged dependencies were the same as the camera repaint review.
The native application enabled `PLAINROOT_TOOLKIT_ATSPI=1`.

An AT-SPI 2.58.0 client traversed the active proposal chooser and review
dialog, checked their modal state, read the review, and attempted an
action on the hidden workspace. It accepted the proposal through the
native control and checked focus restoration. The MCP Python SDK 1.25.0
independently checked revision, both view scopes, and exact context-view
data after Undo.
[Platform transcript](modal-and-text.txt) · [MCP transcript](mcp.txt)

The client then edited a model name in the properties dialog. The test
covered an accented Latin character, Hebrew, and a supplementary-plane
character. It checked character-count and range conversions, word lookup,
caret and selection operations, edits and notifications, and undo through
the native application.
[Integration probe](../../../../tests/platform_accessibility_modal_probe.py) · [Text wire interface](https://github.com/GNOME/at-spi2-core/blob/main/xml/Text.xml)

To reproduce, start Modeler with a private `--agent-socket` and the
review libraries in a private Wayland session. Start the MCP SDK probe,
redirect its output to a file, and wait for the pending proposal line.
Then run the modal probe with the Modeler PID and that transcript path.
Use an English locale and the bundled Notes example.

The only additional Toolkit link entry is `libicuuc` for Unicode
boundaries. Plainroot's own sd-bus test peer also verified registration
and window enumeration with these revisions.
[Toolkit dependencies](toolkit-needed.txt) · [Private peer output](independent-provider.txt)

All 21 UI tests, 12 Toolkit tests, and seven Modeler tests passed. An
initial UI run timed out on the async text-area worker test during the
parallel builds. The full rerun and three further isolated runs of that
test passed.
[UI tests](ui-tests.txt) · [Toolkit tests](toolkit-tests.txt) · [Modeler tests](modeler-tests.txt)
