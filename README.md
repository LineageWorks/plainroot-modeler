# Plainroot Modeler

Plainroot Modeler is a software and systems modeling application in the optional
[Plainroot Dev Tools workspace](https://github.com/LineageWorks/plainroot-devtools).

The first milestone saves and reopens C4 context and container views. Model
elements and relationships keep their identity across views. Each view owns
its layout. Native profiles also cover flowcharts, entity relationship
diagrams, UML class diagrams, BPMN processes, and SysML requirements.
Modeler owns document edits proposed through MCP. See the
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

## Author an entity relationship diagram

Choose **File → New ERD** and add entities with **Add → Entity**. Select an
entity and use **Inspector → Edit properties → Edit columns** to add typed
columns and mark their primary or foreign key roles. To link a foreign key,
choose the referenced entity and enter its primary-key column name. You can
leave a foreign key unassigned while drafting. Modeler rejects missing or
non-primary target columns. Clear or update dependent references before
removing a referenced primary key.

Use **Add → Relationship** to choose the cardinality at each end. The canvas
shows crow's-foot markers for zero or one, exactly one, zero or many, and one
or many. Entity relationships and column references are edited separately.
The native profile is `erd`, version 1.
[Customer orders example](fixtures/orders.erd.model.json) · [Crow's-foot notation](https://support.microsoft.com/en-us/visio/create-a-diagram-with-crow-s-foot-database-notation)

## Author a UML class diagram

Choose **File → New UML class diagram** and add classes with **Add → Class**.
Use **Inspector → Edit properties → Edit members** to add attributes and
operations with visibility, types, and operation parameters. The canvas shows
attributes and operations in separate compartments.

**Add → Association** supports plain associations, aggregations, and
compositions. Use the whole as the source for aggregation or composition.
Each end supports optional multiplicity. **Add → Generalization** connects
a subclass to its superclass and rejects inheritance cycles. The native
profile is `uml-class`, version 1, and implements this subset of UML 2.5.1
class notation.
[Library checkouts example](fixtures/library.uml-class.model.json) · [OMG UML 2.5.1](https://www.omg.org/spec/UML/2.5.1/)

## Author a BPMN process

Choose **File → New BPMN process**. Add start and end events, tasks, and
exclusive gateways, then connect them with **Add → Sequence flow**. A
gateway can split into several alternatives or merge incoming paths.
Enter conditions as text on the outgoing flows. A gateway can have one
**Default sequence flow**, shown with a slash at its origin.

Modeler rejects flows entering a start event or leaving an end event. It also
rejects duplicate conditions at a gateway and reports missing conditions in
**More actions → Problems**. The native profile is `bpmn`, version 1, and
covers a single process using a subset of BPMN 2.0.2. Conditions are
documentation for the diagram.
[Request review example](fixtures/review.bpmn.model.json) · [OMG BPMN 2.0.2](https://www.omg.org/spec/BPMN/2.0.2/)

## Author a SysML requirements model

Choose **File → New SysML model**. Add a **Part** and a **Requirement**.
Give the requirement a name and write its statement in **Requirement text**.
Use **Add → Satisfy** to connect the part to the requirement it is intended
to meet. Use **Problems** to find requirements that still need text.

The native profile is `sysml`, version 1. It models parts, requirements, and
satisfaction traceability using a subset of SysML 2.0. A Satisfy link records
the design claim that a part meets a requirement.
[Offline draft requirements example](fixtures/offline-drafts.sysml.model.json) · [OMG SysML 2.0](https://www.omg.org/spec/SysML/2.0/)

## Try the profiles with a project model

Each library or consumer can keep a native `*.model.json` with the source
it describes. Start with one real system boundary, workflow, data model, or
requirement. Save and reopen the file, then change a name or connection and
undo the change. To report friction, include the profile, the task you tried,
and the smallest model that demonstrates the issue.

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
