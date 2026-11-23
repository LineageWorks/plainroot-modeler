# AT-SPI review verification

The private Wayland session ran installed Modeler `c30e5f0` with UI
`5d3ae65` and Toolkit `0a5a965fca077e5e370217d31ce0e69c6d41740c`
from the `modeler-atspi` review branch. The underlying staged libraries
were the same as the camera repaint review. The Toolkit opt-in was
`PLAINROOT_TOOLKIT_ATSPI=1`.

The reference AT-SPI 2.58.0 client detected both the Modeler and GTK 4.22.4
windows in eight samples. The separate tree probe listened for focus
events, checked Modeler's entry bounds, and queried the navigator tree
after each action. The bridge handled the action through the ordinary
Plainroot UI accessibility action and redraw path.
[Window registration](registration.txt) · [Tree, focus, and action results](tree.txt) · [Probe source](../../../../tests/platform_accessibility_tree_probe.py)

The provider-independence check ran a separate private session with a
small Plainroot test peer compiled against `libsystemd`. The peer
owned `org.a11y.atspi.Registry` on that private bus and accepted the
`Socket.Embed` request. Modeler used `AT_SPI_BUS_ADDRESS` to connect directly.
`busctl` then queried the exported application role and window child
count. The peer covers the registration handshake in this test.
[Test peer source](registry-test-peer.c) · [Wire transcript](independent-provider.txt) · [Socket protocol](https://github.com/GNOME/at-spi2-core/blob/main/xml/Socket.xml)

The baseline and review Toolkit builds had identical `DT_NEEDED`
entries. All twelve Toolkit tests and all seven Modeler tests passed.
[Toolkit dependency list](toolkit-needed.txt) · [Toolkit tests](toolkit-tests.txt) · [Modeler tests](modeler-tests.txt)

This evidence covers the tested AT-SPI wire behavior and native actions.
The open screen-reader check requires traversal of review modals,
screen-reader text navigation, and a session with a real screen reader.
