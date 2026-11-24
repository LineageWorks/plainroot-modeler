# C4 Modeler formative study

Recruit three people familiar with C4 and three occasional diagram readers.
Include at least two keyboard-first participants. Use each participant’s usual
input device and text settings. Assign anonymous participant IDs.

Start each task with a fresh window and a separate copy of
[the Notes model](../../fixtures/notes.model.json). From the Modeler checkout,
prepare a copy for each task with the verified installed Modeler on `PATH`.
Record the actual application and library revisions with the observations.
[Reference build pins](evidence/proposal-heading-speech.md)

The prepared local study copy supplies `./start-task 1` through
`./start-task 5`. Each command prints the path to its own writable fixture
copy. Task 5 uses the same SDK and pending-proposal check described below.
[Relocated launch rehearsal](evidence/formative-local-install.txt)

```sh
session=$(mktemp -d "${XDG_RUNTIME_DIR}/modeler-study.XXXXXX")
cp fixtures/notes.model.json "$session/notes.model.json"
modeler=$(command -v plainroot-modeler)
```

For tasks 1 through 4, open the copy directly.

```sh
"$modeler" "$session/notes.model.json" &
```

For task 5, use the [SDK probe](../../tests/mcp_sdk_probe.py) with MCP Python
SDK 1.25.0 and open the copy with a private agent socket.

```sh
"$modeler" --agent-socket "$session/modeler.sock" "$session/notes.model.json" &
# Run once the window is visible.
python tests/mcp_sdk_probe.py "$modeler" "$session/modeler.sock" --queue-only
```

Wait for the probe to report that the proposal is pending and both views
are unchanged. Hand over the window with the review closed. Close the task
window before starting the next task with a fresh fixture copy.

A local setup check used a second SDK connection after the queue command
exited. The proposal was still pending, both Reader placements matched
the original values, and the fixture bytes were unchanged.
[Setup transcript](evidence/formative-proposal-setup.txt)

An installed-app rehearsal used separate copies for all five tasks, then
checked the saved outcomes and the queue-only stale-review setup. The
stale-recovery protocol was also exercised at all three reference sizes.
[Moderator rehearsal](evidence/formative-moderator-rehearsal.txt) · [Stale recovery at three sizes](evidence/review-text-navigation/)

## Participant tasks

Read the goals in this table without naming controls or shortcuts. Record
assistance before pointing out a control.

| Task | Goal to read | Evidence to check |
| --- | --- | --- |
| Read the architecture | Show who uses the service. Then find where a note is stored. | The participant identifies Reader from the context and Note storage from the container view. |
| Connect elements | Add a connection showing that the Reader can get a list of saved notes from the Notes application. Label the connection and find it again. | A new relationship ID connects Reader to Notes application, has a label about listing saved notes, and has a visible route in the container view. The existing Edits notes relationship is still present. |
| Change name and placement | Rename the Reader to Subscriber. Move the Subscriber only in the context view. | The same element ID is named Subscriber in both views. Its context coordinates change and its container coordinates stay at their original values. |
| Remove, delete, and recover | Remove the Reader from one view, then restore it. Explain what deleting it from the model will change, do so, and recover the model. | The local removal preserves the Reader in the model and other view. Before confirming model-wide deletion, the participant identifies the Reader, Manages notes, and Edits notes as the deleted items. The two views remain and lose the Reader placements and their attached routes. Undo restores all of those items. |
| Review a stale suggestion | Look at the queued suggestion, close the review, make a manual edit, then return to the suggestion. Explain the status and how to proceed. | The suggestion displays as stale. The participant knows to ask for a fresh proposal against the current revision. The manual edit remains intact. |

## Observation record

Use one row per participant and task. Mark a task independent when the
participant reaches the expected document state and can explain the scope
without moderator help.

Stop the task timer before saving a copy for inspection. The checker verifies
stable IDs, view routes, placement coordinates, and unrelated saved content
against the exact Notes fixture. Use it on the copy for the corresponding task.

```sh
# Task 2
python3 tests/formative_document_probe.py connect "$session/notes.model.json"
# Task 3
python3 tests/formative_document_probe.py rename-move "$session/notes.model.json"
# Task 4, after recovering the document
python3 tests/formative_document_probe.py restored "$session/notes.model.json"
```

For the remove and recover task, observe each intermediate state and record the
participant's scope prediction before confirmation. If intermediate saves are
available, `remove-context`, `remove-container`, and `delete` check those
snapshots. Record the participant's explanation, whether they found the new
relationship again, and any help separately. Keep study copies and observation
records under the anonymous participant ID in the study's recording location.

| Participant | Task | Input and settings | Independent | Time | First wrong action | Assistance | Recovery or scope confusion |
| --- | --- | --- | --- | --- | --- | --- | --- |
| | | | | | | | |

The draft target is at least five independent completions out of six for
each task. Both keyboard-first participants should complete every editing
task. All six participants should explain the model-wide scope before
confirming deletion. Record any instance of data loss, unapproved mutation,
or a primary action that is unreachable with the participant’s input device.

Review the findings after all six sessions. Address blocking issues and
repeat affected tasks with fresh participants. Record platform screen-reader
testing separately. [Screen-reader session](platform-screen-reader-session.md)
