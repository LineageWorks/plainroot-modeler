# Plainroot Modeler

Plainroot Modeler is a software and systems modeling application in the optional
[Plainroot Dev Tools workspace](https://github.com/LineageWorks/plainroot-devtools).

The first milestone saves and reopens C4 context and container views. Model
elements and relationships keep their identity across views. Each view owns
its layout. Flowcharts are available as a separate native profile with their
own validation. Modeler owns document edits proposed through MCP. See the
[agentic applications roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-agentic-apps-roadmap.md).

## Configure

Make the Plainroot Toolkit, UI, Render, Core, and I18n libraries and Jansson
available through `pkg-config`. Configure, test, and open the bundled fixture.

```sh
meson setup build
meson test -C build --print-errorlogs
./build/plainroot-modeler
```

For a build without GNOME libraries, configure Toolkit with `-Dtray=false`,
Settings Client with `-Dglib_event_context=false`, and HarfBuzz with
`-Dglib=disabled` and `-Dgobject=disabled`. Use that installed library prefix
when configuring and launching Modeler. Open and Save As use the desktop's
file picker when available, with a built-in local path dialog as a fallback.
[Verified build and dependency audit](docs/acceptance/evidence/native-dependencies/)

Modeler prefers direct presentation when the installed Toolkit exposes it.
The Toolkit uses its ordinary swapchain when the GPU or compositor lacks
a compatible direct buffer format.

The document core uses a versioned JSON format, atomic local saves, and a
bounded undo/redo history. `fixtures/notes.model.json` is the reference C4
model for shared identity and independent view layout. The tests exercise
round trips, rejected edits, schema migration, exact undo/redo, and save
failure handling. The native workspace displays both C4 views, with a
shared model tree and a canvas that supports fit, zoom, panning, and selection.
Launching without a model path opens the bundled example. The document bar shows
the file name and save state, with **File** and **Save** alongside. Use
**Add** to create elements, relationships, and views. The inspector groups
edits by scope.
**Model properties** applies to the shared model and **This view** controls
placement and visibility. **File → Save as** saves an editable copy of the
example. If a file changes on disk while it is open, **Save** keeps your draft
open. Use **Save as** to save the draft to a separate file. Model-wide deletion
asks for confirmation and can be undone.

Use Tab to reach the toolbar, tree, canvas, and inspector. The tree and menus
support arrow keys and Enter. Ctrl+1 and Ctrl+2 toggle the navigator and
inspector. F6 and Shift+F6 cycle focus through the visible workspace
regions, and Ctrl+0 fits the current view. With an element selected on the
canvas, arrow keys nudge it. **Move here** supports click-only placement, and
**Set position** accepts exact coordinates. Ctrl+Z and Ctrl+Shift+Z undo and
redo.

## Author a flowchart

Choose **File → New flowchart**. The **Add** menu offers **Start**,
**Process step**, **Decision**, **End**, and **Transition**. Choose a source
and target for each transition. A decision has two branches with distinct
labels. **More actions → Problems** helps you find decisions that still need
branches. You can save an unfinished draft and continue editing it later.

Use the same navigator, placement controls, undo history, and **Save as**
workflow as C4. A transition may loop back or reconnect to an earlier step.
A start only has outgoing transitions and an end only has incoming ones.
Open the [request-review example](fixtures/decision.flowchart.model.json) for
a saved flowchart with both branches. Flowcharts use the native
`profile: "flowchart"` identifier and profile version 1.

## Connect an MCP client

Start the window with a new socket path in a private directory, then configure
your client's stdio command with the same socket path.

```sh
session="$(mktemp -d "${XDG_RUNTIME_DIR}/modeler.XXXXXX")"
plainroot-modeler --agent-socket "$session/modeler.sock" &
plainroot-modeler --mcp-stdio "$session/modeler.sock"
```

The MCP tools read a bounded page of the open document, propose a shared
rename or a move in one view, and query the proposal's decision. Review the
before and after values in **Proposals**. Only review in the window can apply
a proposal. A manual edit advances the revision and makes older pending
proposals stale. Identical request IDs and contents return the recorded
outcome for the lifetime of the running Modeler window. The queue holds up
to 128 outcomes and resets on restart.

The adapter uses [MCP 2025-11-25 over stdio](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports).
It opens a same-user Unix socket only when `--agent-socket` is supplied.

## Draft acceptance

With a Toolkit build that includes the AT-SPI bridge, launch Modeler with
`PLAINROOT_TOOLKIT_ATSPI=1` to expose its native accessibility tree.
[Review build and verification](docs/acceptance/evidence/review-text-navigation/)

See the [first C4 draft acceptance report](docs/acceptance/README.md) for
test coverage, presentation measurements, and the remaining participant
and platform accessibility checks.

## License

GNU General Public License version 3 or later. See [LICENSE](LICENSE).
