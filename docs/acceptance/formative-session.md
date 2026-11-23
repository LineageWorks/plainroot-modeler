# C4 Modeler formative study

Recruit three people familiar with C4 and three occasional diagram readers.
Include at least two keyboard-first participants. Use each participant’s usual
input device and text settings. Assign anonymous participant IDs.

Start each task with a fresh copy of [the Notes model](../../fixtures/notes.model.json).
For task 5, open a Modeler window with the MCP adapter enabled and queue the
proposal before handing over the window. The [SDK probe](../../tests/mcp_sdk_probe.py)
can queue the rename and move for this task. Keep approval pending.

## Participant tasks

Read the goals in this table without naming controls or shortcuts. Record
assistance before pointing out a control.

| Task | Goal to read | Evidence to check |
| --- | --- | --- |
| Read the architecture | Show who uses the service. Then find where a note is stored. | The participant identifies Reader from the context and Note storage from the container view. |
| Connect elements | Show that the Reader can get a list of saved notes from the Notes application. Label the connection and find it again. | A directed relationship connects Reader to Notes application, has a verb label, and is visible in the container view. |
| Change name and placement | Rename the Reader to Subscriber. Move the Subscriber only in the context view. | The shared name changes in both views. The container-view placement stays at its original coordinates. |
| Remove, delete, and recover | Remove the Reader from one view, then restore it. Explain what deleting it from the model will change, do so, and recover the model. | The local removal preserves the Reader in the model and other view. Before confirming model-wide deletion, the participant identifies the Reader, Manages notes, and Edits notes as the deleted items. The two views remain and lose the Reader placements and their attached routes. Undo restores all of those items. |
| Review a stale suggestion | Look at the queued suggestion, close the review, make a manual edit, then return to the suggestion. Explain the status and how to proceed. | The suggestion displays as stale. The participant knows to ask for a fresh proposal against the current revision. The manual edit remains intact. |

## Observation record

Use one row per participant and task. Mark a task independent when the
participant reaches the expected document state and can explain the scope
without moderator help.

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
testing separately, with the screen reader and accessibility bridge versions,
the controls announced, and any unreachable action.
