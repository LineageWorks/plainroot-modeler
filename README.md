# Plainroot Modeler

Plainroot Modeler is a software and systems modeling application in the optional
[Plainroot Dev Tools workspace](https://github.com/LineageWorks/plainroot-devtools).

The first milestone saves and reopens C4 context and container views. Model
elements and relationships keep their identity across views. Each view owns
its layout. Future notation profiles carry their own validation, and the
modeler owns document edits proposed through MCP. See the
[agentic applications roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-agentic-apps-roadmap.md).

## Configure

Make the Plainroot Toolkit, UI, Render, Core, and I18n libraries and Jansson
available through `pkg-config`. Configure, test, and open the bundled fixture.

```sh
meson setup build
meson test -C build --print-errorlogs
./build/plainroot-modeler fixtures/notes.model.json
```

The document core uses a versioned JSON format, atomic local saves, and a
bounded undo/redo history. `fixtures/notes.model.json` is the reference C4
model for shared identity and independent view layout. The tests exercise
round trips, rejected edits, schema migration, exact undo/redo, and save
failure handling. The native workspace displays both C4 views, with a
shared model tree and a canvas that supports fit, zoom, panning, and selection.
The installed launcher opens the bundled example. Use **Add** to create
elements, relationships, and views. The inspector groups edits by scope.
**Model properties** applies to the shared model and **This view** controls
placement and visibility. **File → Save as** saves an editable copy of the
example. Model-wide deletion asks for confirmation and can be undone.

Use Tab to reach the toolbar, tree, canvas, and inspector. The tree and menus
support arrow keys and Enter. Ctrl+1 and Ctrl+2 toggle the navigator and
inspector, and Ctrl+0 fits the current view. Ctrl+Z and Ctrl+Shift+Z undo and
redo. Proposal review is in development.

## License

GNU General Public License version 3 or later. See [LICENSE](LICENSE).
