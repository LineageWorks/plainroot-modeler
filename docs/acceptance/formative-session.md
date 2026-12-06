# C4 Modeler formative study

The study is in early preparation. This guide describes the planned sessions.
The recorded rehearsal verified the setup and task checks. Participant
observations are pending.

Recruit three people familiar with C4 and three occasional diagram readers.
Include at least two keyboard-first participants. Use each participant’s usual
input device and text settings. Assign anonymous participant IDs.

Start each task with a fresh window and a separate copy of
[the Notes model](../../fixtures/notes.model.json). Use the verified
independent Modeler install and record its application and library
revisions with the observations.
[Reference build pins](evidence/proposal-heading-speech.md)

The [moderator launcher](../../tests/start_formative_task.py) opens a
fresh Notes copy. Run it with the task number and the installed Modeler
on `PATH`, or pass `--modeler` with the path to the verified executable
or its staged launch wrapper. The command prints the writable copy's
path. Use that path when checking a saved task outcome.

```sh
python3 tests/start_formative_task.py 1
```

For task 5, use a Python environment that supplies MCP Python SDK 1.25.0.
The launcher checks the SDK before opening the window. It starts Modeler
with a private agent socket and runs the [SDK probe](../../tests/mcp_sdk_probe.py)
to queue the proposal. Wait for confirmation that the proposal is pending
and both views are unchanged. Hand over the window with the review closed.

```sh
python3 tests/start_formative_task.py 5
```

The prepared local study copy exposes the launcher as `./start-task`
with arguments 1–5. Close the task window before starting the next task.
[Current launcher rehearsal](evidence/formative-launcher.txt) · [Relocated install rehearsal](evidence/formative-local-install.txt)

A local setup check used a second SDK connection after the queue command
exited. The proposal was still pending, both Reader placements matched
the original values, and the fixture bytes were unchanged.
[Setup transcript](evidence/formative-proposal-setup.txt)

An installed-app rehearsal used separate copies for all five tasks, then
checked the saved outcomes and the queue-only stale-review setup. The
compact app also created, saved, and found the task 2 relationship using
Wayland pointer clicks for navigation and both dropdown selections. The
stale-recovery protocol was exercised at all three reference sizes.
[Moderator rehearsal](evidence/formative-moderator-rehearsal.txt) · [Compact pointer rehearsal](evidence/formative-pointer-connection.txt) · [Stale recovery at three sizes](evidence/review-text-navigation/)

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
Set `model` to the working copy path printed by the launcher.

```sh
# Task 2
python3 tests/formative_document_probe.py connect "$model"
# Task 3
python3 tests/formative_document_probe.py rename-move "$model"
# Task 4, after recovering the document
python3 tests/formative_document_probe.py restored "$model"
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
