# Modeler screen-reader session

Use a desktop screen reader with the participant's usual speech or braille
settings. Verify that the reader reports keyboard focus and editable text in
an application it already supports on the same desktop session.

Use the independent Modeler install and the Plainroot UI and Toolkit revisions
pinned in the proposal speech review. Start Modeler with
`PLAINROOT_TOOLKIT_ATSPI=1`, and follow the formative setup to open a copy
of the Notes model with a pending proposal. Leave the desktop screen reader
running before Modeler opens. Start with the English UI so the control names
below match the application. Record the screen reader and its version, the
compositor, the Modeler, UI, and Toolkit revisions, and the locale.
[Review pins](evidence/proposal-heading-speech.md) · [Fixture and proposal setup](formative-session.md)

```sh
PLAINROOT_TOOLKIT_ATSPI=1 python3 tests/start_formative_task.py 5
```

Before the model tasks, open **File**, read its commands, and press Escape.
Record the command names the reader reports and where focus lands after
dismissal. The native provider checks already verified order and focus
restoration through AT-SPI. A local Odilia rehearsal recorded speech for
all four commands and isolated a reader cache issue on focus restoration.
Record the actual reader output with the participant's setup.
[Local File menu speech](evidence/native-file-menu-speech.txt)

| Task | What to check in speech or braille | Result to verify |
| --- | --- | --- |
| Find Reader and Note storage | Move from the toolbar to the model tree, find Reader in the context, then switch to the container view and find Note storage. Record the view, tree item, selection, and changes in focus as announced. | The participant can identify both model elements and the view containing each. |
| Rename Reader | Open **Edit properties**, identify the name field and its value, and edit it to **Subscriber**. Read the updated field with the reader's character or word commands. Switch to another window and back, then verify that the reader reports the field again. Apply the change, check both views, then Undo before the next task. | Both views show the edited name. Undo restores the name and both original placements. |
| Review an agent proposal | Reset to a new model and queue the proposal again. Open **Proposals**, enter the review, and use the reader's text navigation to explain both edit scopes. Accept the proposal, check where focus lands, and use Undo. | The shared name changes in both views. Only the context placement moves. Focus returns to **Proposals**, and Undo restores the original model. |
| Review a stale proposal | Reset and queue the proposal again. Close the review, change the model manually, and reopen the proposal. Read its status and say how to obtain another proposal. | The participant identifies the proposal as stale and asks for a new one. The manual edit remains intact. |

Use keyboard controls and the reader's usual navigation commands. Record
the actual speech or braille output and any action that requires assistance.
Repeat the rename and review in one of the right-to-left locales if the
reader and its speech or braille settings support that language.

| Task and locale | Output and focus | Independent completion | Missing or unreachable control |
| --- | --- | --- | --- |
| | | | |

Protocol and local speech transcripts are available for comparison.
[Installed-build protocol transcript](evidence/native-direct-presentation/accessible-editing.txt) · [Native editing speech transcript](evidence/native-text-events/) · [Stale review protocol transcript](evidence/stale-proposal-recovery/)
[Read-only review focus and caret transcript](evidence/review-text-navigation/runtime.txt)
