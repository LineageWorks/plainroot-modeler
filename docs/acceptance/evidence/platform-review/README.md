# Modeler platform review

The local `modeler-platform-review` branches integrate the accessibility
changes with the Desktop pins for keyboard scrolling, native tabs,
GDBus file chooser requests, and Lua layout composition. The Desktop
review commit pins UI and Toolkit only. Modeler is built independently
from the Dev Tools workspace.
[Exact source revisions](source-revisions.txt)

Meson built the staged Plainroot libraries in release mode, with Toolkit's
Lua, Canvas Lua, graph view, graph demo, and Showcase enabled. Fresh local
Git checkouts of Modeler and Designer then configured against those
installed packages. The new `just modeler --help` entry point found the
same build when invoked from outside the Dev Tools checkout.
[Package versions](package-versions.txt) · [Test results](tests.txt)

The existing Desktop build reproduced the stale graph-view assertions.
The test had been checking for the old line path commands and rejection
of polar charts. The updated test verifies all 300 connected polyline
points, the exact surviving point runs around two invalid samples, and
the filled polar sector with its border and selection outline. The
graph rendering implementation is the one already in the Desktop pins.

The installed Modeler passed the independent AT-SPI native editing and
focus checks, the external SDK and stale-recovery workflow at all three
reference sizes, and direct registration on a private sd-bus registry.
That registry received 104 cached objects. The installed Modeler resolved
its Plainroot libraries from the stage. The runtime dependency audit found
no GTK, ATK, or AT-SPI client library. The provider check used the
existing Plainroot sd-bus test peer.
[Native transcripts](native.txt) · [Toolkit direct dependencies](toolkit-needed.txt) · [Test peer](../atspi-review/registry-test-peer.c)

## Physical presentation

Five unprofiled medium runs used the standard driver on the named
59.977 Hz eDP-1 display. Each measured 300 actions after the 30-action
warm-up. The median ranged from 33.079 to 33.132 ms and p95 ranged from
33.422 to 33.598 ms. All five exceeded the 33.3 ms target. The subsequent
Lua composition update produced the same native UI and Toolkit binaries.
[Per-run summary and raw samples](medium/) · [Monitor](medium/monitor.json)

The participant screen-reader session and six-person study remain open.
[Screen-reader session](../../platform-screen-reader-session.md) · [Study](../../formative-session.md)
