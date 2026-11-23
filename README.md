# Plainroot Modeler

Plainroot Modeler is a software and systems modeling application in the optional
[Plainroot Dev Tools workspace](https://github.com/LineageWorks/plainroot-devtools).

The first milestone saves and reopens C4 context and container views. Model
elements and relationships keep their identity across views. Each view owns
its layout. Future notation profiles carry their own validation, and the
modeler owns document edits proposed through MCP. See the
[agentic applications roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-agentic-apps-roadmap.md).

## Configure

Make `plainroot-toolkit`, `plainroot-core`, and Jansson available through
`pkg-config`, then configure and run the document tests.

```sh
meson setup build
meson test -C build --print-errorlogs
```

The document core uses a versioned JSON format, atomic local saves, and a
bounded undo/redo history. `fixtures/notes.model.json` is the reference C4
model for shared identity and independent view layout. The tests exercise
round trips, rejected edits, schema migration, exact undo/redo, and save
failure handling. The Toolkit workspace and canvas are the next milestone.

## License

GNU General Public License version 3 or later. See [LICENSE](LICENSE).
