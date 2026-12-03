# First C4 draft acceptance

The optional Plainroot Dev Tools application was tested on 2026-11-23 and
2026-11-24.
This report records local verification and the remaining participant checks.
[Modeler study](../../../../plainroot-desktop/plainroot-docs/plainroot-modeler-study.md#roadmap-and-acceptance-gates)

## Results

| Gate | Result | Evidence |
| --- | --- | --- |
| Document and C4 rules | Pass | Native JSON tests cover shared identity, an isolated placement change, round trips, ten canonical no-op saves, exact deletion undo and redo, malformed data, schema versions, and a failed replacement. |
| Readable canvas | Pass locally | Geometry tests use 50%, 100%, and 200% zoom, check node, stroke, label and bend picks, and keep camera round-trip error below 0.5 logical pixel. The [visual fixture](../../fixtures/canvas-acceptance.model.json) includes two parallel edges, a return edge, a boundary, duplicate names, and mixed-script labels. |
| Manual editor | Pass locally | Toolkit event tests exercise actual Tab, tree and menu keys, and click targets in LTR and RTL at 390×844, 768×1024, and 1366×768. They cover creating and connecting, editing shared names, click-only placement, keyboard nudges, reveal, removal, scoped deletion and undo, resizing with a field in progress, modal focus restoration, and navigation from a validation problem. At 390×844 the installed app also accepted pointer clicks for both relationship endpoints, Save, and finding the new relationship. A private Wayland session verified Ctrl+Z and Ctrl+Shift+Z after a mixed-script rename. [Compact pointer evidence](evidence/formative-pointer-connection.txt) · [Keyboard history evidence](evidence/native-text-events/history-shortcuts.txt) |
| MCP review | Pass locally | Proposal tests cover no mutation before approval, reject, stale revisions, identical retries, conflicting request IDs, missing IDs, invalid mixed batches, and exact undo. The external SDK and native accessibility client also verified stale recovery and deliberate approval of a fresh request at all three reference sizes. See [Stale proposal recovery](evidence/stale-proposal-recovery/). |
| Scale and installation | Installation verified. Timing target demonstrated with the alternate Hyprland scheduler | Both fixtures preserve edits, pick stable IDs, and undo exactly. The installed app uses Toolkit's native Wayland presenter. At 1910×922, the medium fixture met 33.3 ms p95 in ten of ten alternate-scheduler runs. The separate default-scheduler sweep met it in two of five. The large fixture measured 50.206–83.634 ms p95 across both full sweeps and remains a characterization fixture. [Physical scheduler trials](evidence/physical-scheduler/) · [Earlier frame timing](evidence/direct-refresh-cadence/) · [Install and fallback evidence](evidence/native-direct-presentation/). |
| Six-person formative study | Open | The installed-app rehearsal exercised all five tasks and the saved-model checker. Timing, scope predictions, and independent completion require observations from six participants. [Participant and moderation sheet](formative-session.md) · [Rehearsal](evidence/formative-moderator-rehearsal.txt). |
| Platform screen reader | Native events and local speech verified | An independent AT-SPI client navigated the read-only proposal text and verified mixed-script edits. Keyboard navigation through the proposal's blank lines produced separate speech requests for both headings in Odilia. The [participant screen-reader session](platform-screen-reader-session.md) remains open. [Native text navigation](evidence/review-text-navigation/) · [Proposal speech](evidence/proposal-heading-speech.md). |

The German, Russian, Arabic, and Hebrew catalogs passed `msgfmt --check` and
comparison against the extracted English messages. The installed binary
returned localized help in all four locales. The screenshots and raw
presentation traces are in [evidence](evidence/).

## Platform accessibility

The earlier Toolkit build exported zero Modeler windows in all eight
samples. GTK Demo exported its frame in every sample in the same isolated
Wayland session.
[Earlier probe transcript](evidence/platform-accessibility.txt)

Toolkit review revision `0a5a965` adds Plainroot's own AT-SPI D-Bus
adapter over its existing `libsystemd` dependency. With the bridge
enabled, both Modeler and the control window registered in all eight
samples. A separate client traversed the Modeler tree, read the Search
model entry's role and window-relative bounds, received its focus event,
and hid and restored the navigator through its native action. The
search entry kept its ID after restoration.

A private sd-bus test peer also accepted Modeler's registration and
queried the application and window. The Toolkit shared-library
dependency list for the registration build matched the earlier release.
[Review evidence](evidence/atspi-review/) · [Plainroot accessibility roadmap](../../../../plainroot-desktop/plainroot-docs/plainroot-accessibility-roadmap.md#4-platform-assistive-technology-bridge)

### Modal and text coverage

UI `18f6e30` and Toolkit `c62d7cd` exported Modeler's active modal
subtree and Unicode text operations over the same sd-bus transport.
The independent client opened the proposal chooser and review, read
the shared rename and view-local position change, rejected a background
action while the modal was open, then approved the proposal and restored
focus to the Proposals button. The external MCP client verified that
both views reflected the rename, only the context placement moved, and
Undo restored the baseline.

The same client edited a shared name through the Model properties form.
It verified Unicode character offsets, word lookup, caret movement,
selection, insertion, deletion, and the edit events before applying
and undoing the change. UI tests verified that protected text is excluded
and that a modal blocks edits in the workspace.
[Modal and text evidence](evidence/atspi-modal-text/)

UI `5af7735` and Toolkit `8d993df` added rendered character and range bounds
and point lookup. The independent client checked the proposal review
paragraph and all four characters in a mixed-script field, including
parent-relative coordinates and a point outside the field. UI tests
also cover bidirectional text, ellipsis, and viewport clipping. The
Toolkit link entries stayed the same. A screen-reader session and
absolute screen coordinates remain open.
[Text geometry evidence](evidence/atspi-geometry/)

UI `f2a670e` and Toolkit `919bee1` restored the keyboard target on Wayland
window reactivation. The independent client reproduced the loss on the
previous build and verified that Modeler's Name field and its mixed-script
selection returned on the updated build. Backspace sent by the compositor
edited that selection.
[Window reactivation evidence](evidence/window-reactivation/)

Toolkit `f0d5109` populated the AT-SPI bulk cache. A D-Bus client verified
the exact parent and child indices in the workspace, chooser, and review,
including the return to stable workspace controls. Odilia received the same
cache and produced focus announcements through Speech Dispatcher and
eSpeak NG in a private session. The speech trace records stale edited text
and covers focus announcements. The protocol probe read the review body.
[Local speech evidence](evidence/odilia/)

UI `251ccdc` and Toolkit `e5f8cc4` publish native text, caret, and
selection changes. An independent client verified the change payloads
after compositor shortcuts. The diagnostic Odilia build consumed
those events and spoke the typed text on subsequent caret movement.
[Native editing evidence](evidence/native-text-events/)

The accessibility changes were integrated with the current Desktop UI,
Lua, and file chooser lines on a local platform review branch. Modeler
and Designer built from fresh local checkouts against its staged
libraries. Modeler's native editing, MCP recovery, and private sd-bus
registry checks passed with the integrated build.
[Platform review revisions and tests](evidence/platform-review/)

To repeat the registration check in an isolated desktop session, run the
installed Modeler with the Toolkit review library. Use `gtk4-demo` as the
control and Python with PyGObject and the AT-SPI introspection bindings
for the probes. Start the probes after both windows appear.

```sh
PLAINROOT_TOOLKIT_ATSPI=1 plainroot-modeler & modeler_pid=$!
GTK_A11Y=atspi gtk4-demo & control_pid=$!
python tests/platform_accessibility_probe.py "$modeler_pid" "$control_pid"
python tests/platform_accessibility_tree_probe.py "$modeler_pid"
```

For the registration probe, exit status 0 means both windows were
reported by AT-SPI, 1 means the control was reported and Modeler was
absent, and 2 means the check was inconclusive.
[AT-SPI client API](https://gnome.pages.gitlab.gnome.org/at-spi2-core/libatspi/func.get_desktop.html)

## Navigation follow-up

Workspace event tests cover opening the only view that contains an absent
element using the keyboard and finding an absent relationship by click at
390×844. The item stays selected and receives a canvas reveal. Returning to a
previous view restores its pan and zoom after resize. The model revision and
canonical document bytes stay the same through view navigation.
After model-wide deletion, pointer and keyboard tests verify focus moves to
the next surviving sibling. At 390×844, deleting the last child opens the
navigator with focus on the parent, and undo restores the original bytes.

**In this view** limits the shared navigator search to placed elements and
visible relationships. Search matches names, types, verbs, and relationship
endpoints. Clear the filter to return to the model hierarchy and list of
diagrams. Search opens a matching item's ancestors and restores the previous
expansion when cleared.

Enter or a click on a filtered result reveals it on the diagram. At 390×844
the navigator closes and focus moves to the canvas. At larger widths focus
stays in the tree. Workspace tests cover these interactions, the empty-search
state, and cross-view filtering in LTR and RTL layouts. The context fixture shows
two elements and one relationship in scope. The container fixture shows three
elements and two relationships. Both scale fixtures retain paging in the
filtered results. Search, scope, and reveal preserve the document revision
and canonical bytes.

All seven tests passed in the workspace and the independent release checkout.
The installed Wayland build opened the filter by click at each reference
size. The Arabic and German captures also show a selected relationship
revealed on the canvas. All four catalogs passed gettext validation.
[Arabic filter](evidence/view-filter-ar-390x844.png) · [Arabic reveal](evidence/view-filter-reveal-ar-390x844.png) · [Hebrew filter](evidence/view-filter-he-768x1024.png) · [German reveal](evidence/view-filter-de-1366x768.png)

## Document bar

The header shows the bundled example, the untitled model, or the current
file name alongside the save state. **Save** is available next to **File**.
The workspace actions keep Undo and Redo together. Transient events remain
in the status area so an error or proposal notification leaves the save
state visible.

Workspace tests cover a long mixed-script filename at all three reference
sizes in LTR and RTL. They verify dirty transitions through undo and redo,
the fallback save-as form, a failed write, direct Save, New, and reopening
the saved file. Direct Save is checked by reading the edited model from disk.

In the installed Wayland app, a click-only move changed Reader’s context
position from (52, 110) to approximately (11.12, 274.96). The header showed
unsaved changes until **Save** was clicked. Reading the file from disk
confirmed that only the context placement changed. The container placement
stayed at (28, 160).
[Arabic example](evidence/document-bar-ar-390x844.png) · [Hebrew filename](evidence/document-bar-he-768x1024.png) · [German dirty state](evidence/document-bar-dirty-de-1366x768.png) · [German saved state](evidence/document-bar-saved-de-1366x768.png)

### Compact header prototype

The document controls and the workspace toolbar share one surface. **File**,
**Save**, **Add**, **Model & Views**, and **Inspector** stay available at all
three reference sizes. At 390×844, **More actions** also holds **Undo** and
**Redo**. **Fit** and **Zoom** stay with the canvas. The app remembers the
single-pane choice separately from the two independently selectable wide panes.

The workspace event suite verified compact keyboard undo through **More**,
focus recovery on resize, pane restoration, and the existing save conflict
and proposal review workflows in both directions. An AT-SPI probe against
the native build checked one toolbar row and **Escape** focus recovery in
English and Arabic at 390×844, Hebrew and Russian at 768×1024, and German
at 1366×768. Each session opened the same long mixed-script filename.
[Arabic phone](evidence/header-prototype/ar-390x844.png) · [Hebrew tablet](evidence/header-prototype/he-768x1024.png) · [German laptop](evidence/header-prototype/de-1366x768.png)

### Installed Toolkit AppBar

Modeler uses the Toolkit 0.25 desktop AppBar for the filename, save state, and
workspace toolbar. The Modeler mark appears at wide sizes. Its source PNG is
also installed as the application icon. When the header needs more room, the
toolbar moves below the document controls on the same surface. The filename
keeps its complete accessible name and offers an overflow tooltip.

The staged binary, Toolkit, UI, application icon, and locale catalogs were
checked in private Labwc Wayland sessions. An AT-SPI probe covered English,
German, Russian, Arabic, and Hebrew at 390×844, 768×1024, and 1366×768.
Each profile used the same mixed-script filename. Light and high-contrast
profiles used 24-unit text. Dark profiles used 16-unit text. The probe checked
the six direct controls, toolbar geometry, RTL placement, and keyboard focus
after opening and dismissing **File** and **More actions**. A tablet-to-phone
resize closed **More actions** and returned focus to its trigger.
[Installed matrix](evidence/shared-appbar/installed-matrix.csv) · [Arabic phone](evidence/shared-appbar/ar-high-390x844.png) · [Hebrew tablet](evidence/shared-appbar/he-dark-768x1024.png) · [German laptop](evidence/shared-appbar/de-light-1366x768.png)

In every language, an external write caused a conflict while an edited draft
was open. **Save as** used the path-entry sheet in the private session and
wrote the draft to a new file. The original file kept the external bytes.
An AT-SPI listener received the localized polite unsaved-change announcement
after the first edit in all five languages.
The workspace event suite checks pane state, zoom, selection, command focus,
and the save-conflict workflow in both directions. The Toolkit suite also
covers portal lifecycle and Lua chrome compatibility.
[AT-SPI announcements](evidence/shared-appbar/announcements.txt)

## MCP move preview

**Preview on canvas** opens the affected view and shows the proposed
destination with a dashed outline. If the proposal contains several moves,
choose a placement to inspect. **Proposals** returns directly to the
review and restores the view camera. With the canvas focused, Escape exits
the preview.

The test suite checks that preview preserves the document bytes, revision,
and undo history. A manual nudge clears the preview and leaves the
proposal stale. The stale review shows the current revision for a new
request. One approval and one undo of the mixed rename-and-move proposal
restore the baseline.

In the installed Wayland app, the MCP Python SDK 1.25.0 checked both views
before and after approval. After undo, it matched the context view to its
baseline. The probe can take a third argument with a marker path to check
the pending revision while the preview is visible.
[Proposal review](evidence/move-preview-review.png) · [Canvas preview](evidence/move-preview-canvas.png) · [SDK transcript](evidence/move-preview-sdk.txt)

### Stale proposal recovery

The installed app exposed the stale status, recovery instructions, and
current revision to the independent AT-SPI client at all three reference
sizes. The MCP SDK checked both views after the manual rename, during
stale review, after fresh submission, after approval, and after Undo.
The read-only review uses **Close**, which the installed app exposed in
German, Russian, Arabic, and Hebrew during native dialog checks.
[Native workflow and transcripts](evidence/stale-proposal-recovery/)

## Canvas appearance

Diagram labels follow the Toolkit font size. A text-size change rebuilds
label bounds and route anchors with the same model and camera. Fit and zoom
controls and the legend wrap at reduced widths. A visible perimeter marks
keyboard focus. When the accent fails the canvas contrast threshold,
selected connectors, captions, and outlines use a stronger theme role.

The table reports contrast from emitted commands for the selected connector
against the canvas and boundary, the focus outline against the canvas,
and the selected caption against its label surface. The connector column
uses the lower of the two ratios. [W3C non-text contrast guidance](https://www.w3.org/WAI/WCAG22/Understanding/non-text-contrast.html)

| Toolkit preset | Selected connector | Focus outline | Selected caption |
| --- | ---: | ---: | ---: |
| Light | 7.03:1 | 7.03:1 | 6.72:1 |
| Dark | 6.97:1 | 7.64:1 | 5.10:1 |
| High contrast | 21.00:1 | 21.00:1 | 11.71:1 |

Before the change, the high-contrast accent gave the selected connector
2.97:1 and its caption 1.66:1.

The automated appearance test applies a 24-unit font in both directions at
the three reference sizes. It checks that diagram text geometry grows and
the appearance changes leave the document bytes and revision intact. All
seven tests passed in the independent release checkout.

The Wayland captures use the mixed-script fixture with the Toolkit preset
and font size applied by a temporary test launcher. The high-contrast
preset still displays low-contrast blue labels on some shared controls.
[Light in German at 390×844](evidence/theme-light-de-390x844.png) · [Dark in Hebrew at 768×1024](evidence/theme-dark-he-768x1024.png) · [High contrast in Arabic at 1366×768](evidence/theme-high-contrast-ar-1366x768.png)

Five medium-fixture runs on the named 60 Hz reference measured 16.27–16.41 ms
p95 over 300 actions per run. [Appearance timing traces](evidence/appearance-timing/)

## Diagram scope and legend

The diagram header shows the C4 level and scoped system below the user’s
view title. The legend follows the rendered scene. Its labeled swatches
share the canvas colors and distinguish software system cards from grouping
boundaries. The directed arrow entry appears when the view has a route.
[C4 notation guidance](https://c4model.com/diagrams/notation)

Workspace tests verify adding an external system, removing the last node or
route of each kind, hiding the legend in an empty view, and restoring it on
undo. All five entries fit at the three reference sizes in both layout
directions. They also fit at 390×844 with a 24-unit font.

The installed captures use the container view in the mixed-script fixture,
titled *Storage path*, with *Identity service* added as an external system at
(230, −98). The five legend entries wrap at 390×844. Dense canvas text is
small at Fit on that window size. All seven tests passed in the workspace
and independent release checkout. All four catalogs passed gettext checks.
[Arabic at 390×844](evidence/c4-legend-ar-390x844.png) · [Hebrew at 768×1024](evidence/c4-legend-he-768x1024.png) · [German at 1366×768](evidence/c4-legend-de-1366x768.png)

## Workspace pane sizing

When both side panes are open in the wide layout, drag either divider or
focus it with Tab and use the arrow keys. **Reset pane sizes** restores
both default widths. The divider positions are remembered for the open
session when the workspace switches to tablet or phone layout. Each side
pane has its own scroll area.

Toolkit event tests cover divider drag, keyboard adjustment, mirrored
layout, minimum canvas size, navigation focus after resize, and reset.
Resizing keeps the diagram's center and leaves the model revision unchanged.
The two scale fixtures page forward and back at narrow sizes with wrapping
page controls. All seven tests passed against the installed Plainroot
libraries.

In the installed German Wayland app, keyboard resizing exposed the full
navigator titles and widened the inspector. The reset restored both
original widths. The Arabic phone layout showed one pane and the Hebrew
tablet layout showed the canvas and navigator.
[Wide resized](evidence/panes-de-1366x768.png) · [Wide reset](evidence/panes-de-reset-1366x768.png) · [Tablet](evidence/panes-he-768x1024.png) · [Phone](evidence/panes-ar-390x844.png)

At the default pane sizes, five runs of 300 actions per fixture on the
named 60 Hz reference measured 16.19–32.47 ms p95 for the medium model.
All five met the 33.3 ms target. The large model measured 49.38–49.42 ms
p95 in three runs and 65.72–65.83 ms in two. Its p50 stayed within
49.17–49.19 ms across the sweep. The timing difference is unresolved.
[Pane layout timing traces](evidence/pane-layout-timing/)

## Model navigator actions

The navigator exposes a Rename action on model items and view titles.
On a focused row, F2 enters action mode and Enter opens Rename. The pencil
opens the same form by click. A successful rename returns focus to the row
when the search filter still includes it. Renaming another view keeps the
active diagram in place.

Relationship rows retain their verb and expose the named source and target
as semantic descriptions. The inspector displays both endpoint names and
IDs as text. The tests use both layout directions and cover keyboard and
pointer activation, shared name changes, navigation focus, and undo.
[Arabic relationship rename at 390×844](evidence/navigator-ar-390x844.png) · [Hebrew endpoints at 768×1024](evidence/navigator-he-768x1024.png) · [German element rename at 1366×768](evidence/navigator-de-1366x768.png)

The independent release checkout passed all seven tests and gettext
validation. Five additional medium-fixture runs on the named 60 Hz
reference measured 16.21–16.36 ms p95 across 300 actions per run.
[Navigator timing traces](evidence/navigator-timing/)

## Model-wide deletion confirmation

The confirmation names the target and its affected elements, relationships,
and views. It distinguishes diagrams that will disappear from diagrams that
will lose placements or routes. Each section shows its exact total and up to
six names. The document uses the same cascade calculation for the preview
and the confirmed edit. A changed revision requires reopening the summary.

Document tests cover Reader, software system, and relationship cascades.
Workspace event tests check the semantic text, keyboard scrolling of a long
report, cancel and focus restoration, stale confirmation, and exact undo.
All seven tests passed in the workspace and the independent release checkout.
The installed Wayland captures show the three different deletion scopes.
[Reader in Arabic at 390×844](evidence/delete-ar-390x844.png) · [Relationship in Hebrew at 768×1024](evidence/delete-he-768x1024.png) · [System in German at 1366×768](evidence/delete-de-1366x768.png)

## Shared property scope

**Edit properties** and the navigator's **Rename** action show which views
use the item. Each entry includes the view ID so duplicate titles remain
distinguishable. A system edit includes container views owned by that
system. A relationship edit lists its routed views. The dialog states when
the shared item has no views. A changed document revision requires reopening
the dialog before applying the edit.

The workspace event tests verify the scope text, input focus, cancel and
focus restoration, and a 26-view list that scrolls by keyboard at 390×844.
They also simulate a placement change while the dialog is open and confirm
that applying the stale edit preserves the intervening document state. The
proposal test covers the same model rule for a system rename.

All seven tests passed in the workspace and the independent release checkout.
The installed Wayland app displayed the scope below the fields at all three
reference sizes. All four catalogs passed gettext validation and were installed.
[Reader in Arabic at 390×844](evidence/shared-properties-ar-390x844.png) · [System in Hebrew at 768×1024](evidence/shared-rename-he-768x1024.png) · [Relationship in German at 1366×768](evidence/shared-properties-de-1366x768.png)

## C4 authoring warnings

**Problems** lists missing element descriptions, container technologies, and
technologies on relationships between containers as authoring warnings.
Warnings allow editing and saving. Rejected edits retain their own explanation
and reveal action. From either route into the warning list, **Edit field**
focuses the exact Description or Technology field. Each row names the item
and includes its stable ID to distinguish duplicate names.
[C4 notation guidance](https://c4model.com/diagrams/notation)

Document tests verify that the three warnings survive a native JSON round
trip. Workspace tests exercise keyboard and pointer correction at all three
reference sizes in LTR and RTL. Applying each correction removes its warning
and restores the canonical Notes fixture. The tests also navigate 25 warnings
in both paging directions. Keyboard selection scrolls its row into view, and
navigation preserves the model.

All seven tests passed against workspace and installed libraries. The
installed Wayland app saved the incomplete fixture with all three fields
blank. The captures show a tooltip exposing the full row on narrow layouts,
the selected relationship’s Technology field, and the German warning list
after saving. All four catalogs passed gettext validation.
[Arabic warning tooltip](evidence/authoring-warnings-ar-390x844.png) · [Hebrew field focus](evidence/authoring-warning-field-he-768x1024.png) · [German warning list](evidence/authoring-warnings-de-1366x768.png)

## Manual relationship routing

Select a relationship visible in the active view and choose **Edit route**
in the inspector. Add or move a bend with X and Y fields, remove an existing
bend, or set horizontal and vertical label offsets. A new bend is appended
before the target. Its suggested position comes from the visible connector
and is rounded to two decimal places. Each change is one undo step.

Toolkit event tests at 390×844, 768×1024, and 1366×768 exercise the route
controls in both layout directions. They reject an out-of-range coordinate
without a document change, preserve the shared relationship and its route
in a second view, verify native JSON round trips, and check undo and redo.

The independent release checkout passed all seven tests against installed
Plainroot libraries. All four catalogs passed gettext validation. Native
Wayland screenshots show the bend handle after a click-only edit in Arabic,
the signed offset in Hebrew, and the bend form in German.
[Arabic at 390×844](evidence/route-ar-390x844.png) · [Hebrew at 768×1024](evidence/route-he-768x1024.png) · [German at 1366×768](evidence/route-de-1366x768.png)

## Installed screenshots

- Compact Arabic context view at 390×844 with the title, localized legend,
  node labels, and explicit arrow endpoints. [Arabic context](evidence/context-ar-390x844.png)
- Tablet canvas with the navigator at 768×1024 after Fit. [Tablet container view](evidence/container-en-768x1024.png)
- Wide canvas with both panes at 1366×768. The fixture shows duplicate display
  names, Arabic and Hebrew text, a return edge, and two parallel edges.
  [Wide container view](evidence/container-en-1366x768.png)
- The installed MCP review and approval through the local Python SDK 1.25.0.
  [Review dialog](evidence/mcp-review.png) · [Accepted state](evidence/mcp-accepted.png) · [Undone context](evidence/context-en-1366x768.png) · [SDK transcript](evidence/mcp-sdk-1.25.0.txt)

When a relationship label would cover one of its endpoint cards, the canvas
chooses the nearest clear position and uses it for painting and hit testing.
The preferred offset stays in the document. The MCP accepted-state screenshot
was recaptured with this behavior using app revision `d718649`. Below 40%
zoom, the canvas shows the map geometry and suppresses label paint and
label-specific picks.
[Acceptance trial notes](evidence/trial-notes.txt)

## Presentation measurements

The tables through the scope and legend recheck use the original probe.
Those trials may credit a pan or zoom with a frame that was already queued.
The corrected results below govern the current action-to-present check.

The named reference is a Dell Vostro 5590 with an Intel Core i7-10510U,
approximately 16 GB RAM, and Intel UHD CML GT2 using Mesa 26.0.4. The probe
ran on the local Hyprland 0.57.0 Wayland output at scale 1. The compositor
reported a refresh interval of 16.673 ms. The probe requested a 1366×768
window and capped content width at 1366 logical pixels. The compositor’s
configured window dimensions are recorded in each trace. The default Latin
face was Noto Sans and the Arabic and Hebrew resolver returned DejaVu Sans.

The independent app checkout was built at
`aefb4a8df4e83c19c82bdf70e3ce6de2d07e029e` using Meson release optimization
against these Plainroot library revisions.

| Library | Revision |
| --- | --- |
| Toolkit | `11728f2` |
| UI | `704ab1e` |
| Render | `62d25a2` |
| Core | `4bc2104` |
| I18n | `86c1674` |
| Wayland | `e05e057` |
| Gfx Vulkan | `94b8172` |
| Settings client | `1bc8558` |
| State | `bd470f0` |

Each run opened the fixture in a new process, discarded 30 warm-up actions
from the percentiles, and measured 150 pans and 150 zooms. The probe uses
the compositor’s clock for the action timestamp and Wayland presentation
feedback for the end timestamp. It resubmits a discarded frame without
restarting the action timer. Cold-open time is process start through receipt
of the first presentation reply. The OS page cache was left in its ordinary
state. Private memory uses private mappings from `/proc/self/smaps_rollup`.
Percentiles use the nearest rank.

| Fixture | Cold open | Warm private memory | Warm p50 | Warm p95 | Compositor discards |
| --- | ---: | ---: | ---: | ---: | ---: |
| 100 nodes and 150 edges | 169.5–182.6 ms | 92.8–93.0 MiB | 16.124–16.135 ms | 16.4–32.2 ms | 14 |
| 1,000 nodes and 1,500 edges | 302.9–473.4 ms | 132.1–132.6 MiB | 65.998–66.025 ms | 66.1–82.7 ms | 0 |

All five medium trials met the 33.3 ms p95 target. The large fixture passed
the pick and save checks at its measured presentation rate. Large-fixture
performance is characterized here for a future support decision. The CSV
summary includes separate pan and zoom results and the per-trial private
memory before warm-up. [Presentation summary](evidence/presentation-summary.csv)

## Follow-up on endpoint labels and input

Release revision `b810551` passed all seven tests against the same installed
libraries. Both scale fixtures retained their pick and persistence behavior.
[Installed test output](evidence/recheck/installed-tests.txt)

The five medium presentation rechecks measured 16.4, 16.3, 32.8, 80.8, and
32.8 ms p95. Four met the 33.3 ms target. In the slow trial, median latency
fell from about 81 ms in the first 30 samples to about 33 ms in the final 30.
All large rechecks were between 82.646 and 82.733 ms p95. The original passing
baseline and the slower recheck are both included.
[Follow-up presentation traces](evidence/recheck/) · [Follow-up summary](evidence/recheck/presentation-summary.csv)

Two interleaved 300-action comparisons used the original release as the
control. The current build measured 16.307 and 16.326 ms p95. The control
measured 16.391 and 32.627 ms. All four repeats met the target and the
cause of the slow trial remains unresolved.
[Paired run revisions and order](evidence/recheck/paired-revisions.txt) ·
[Control traces](evidence/recheck/paired-control-1.csv) · [Current build traces](evidence/recheck/paired-candidate-1.csv)

## Relationship rendering comparison

Revision `3da3534` uses the installed renderer's polyline path for automatic
routes and arrowheads. Manually bent routes retain round joins on their
shafts. The same scene provides endpoints, hit testing, and label placement.
All seven tests passed against the same installed libraries. The installed
Wayland build displayed the boundary, parallel edges, return edge, manually
bent route, duplicate names, and mixed-script labels in the visual fixture.
[Before](evidence/route-rendering/previous-container.png) · [After](evidence/route-rendering/candidate-container.png)

On the same 60 Hz reference, five runs per build and fixture alternated
order. Each run recorded 300 actions. The compositor configured the window
at 1910×922, with application content width capped at 1366 logical pixels.

| Fixture | Control p95 | Updated p95 | Updated warm private memory |
| --- | ---: | ---: | ---: |
| 100 nodes and 150 edges | 16.36–32.15 ms | 16.22–33.05 ms | 91.8–92.0 MiB |
| 1,000 nodes and 1,500 edges | 82.70–82.88 ms | 49.40–49.48 ms | 115.7–117.5 MiB |

Both builds met the medium threshold in all five runs. The earlier 80.8 ms
trial remains unexplained. The large fixture p95 fell by about 40% in this
comparison. The large fixture remains a characterization of this machine.
The archive includes cold-open times, action-specific percentiles, and
every sample in run order.
[Summary](evidence/route-rendering/summary.csv) · [Environment and revisions](evidence/route-rendering/environment.txt) · [Raw traces](evidence/route-rendering/)

## Scope and legend scale recheck

Release `1b18128` ran five fresh processes per fixture on the same local
59.977 Hz output. Each trial measured 300 warm actions. The medium fixture
met the 33.3 ms p95 target in four runs and measured 49.34 ms in the fifth.
Both fixtures continued to pass picking, round-trip persistence, and undo
in the independent release build.

| Fixture | Cold open | Warm private memory | Warm p50 | Warm p95 |
| --- | ---: | ---: | ---: | ---: |
| 100 nodes and 150 edges | 201.3–614.8 ms | 94.3–94.4 MiB | 16.02–32.77 ms | 16.20–49.34 ms |
| 1,000 nodes and 1,500 edges | 426.6–471.8 ms | 119.8–120.1 MiB | 49.26–49.36 ms | 49.51–163.43 ms |

Three interleaved medium comparisons used pre-legend release `f5acffb` as
the control. The new build measured 16.24, 16.23, and 49.02 ms p95. The
control measured 16.23, 16.23, and 65.28 ms. Both missed the target once in
this comparison. The cause of the intermittent presentation delays remains
unresolved.
[Environment and revisions](evidence/legend-timing/environment.txt) · [Summary](evidence/legend-timing/summary.csv) · [Raw traces and run order](evidence/legend-timing/)

## Corrected frame association

The original probe chose the next advancing presentation sequence after an
action. In the traced medium diagnostic, 298 of 300 selected frames had
been queued before the action. This also occurred in all 300 samples of
the traced large diagnostic. The corrected probe records Toolkit’s latest
frame request before changing the camera and accepts later sequences. It
keeps the action timestamp on a discard and records both the timestamp
and frame sequence watermark for every sample.
[Toolkit frame request API](../../../../plainroot-desktop/plainroot-toolkit/include/plainroot/toolkit/toolkit.h) · [Profile traces](evidence/presentation-phases/)

Two diagnostic runs enabled Toolkit and Vulkan profiling. The frame join
matched all 600 samples to jobs queued after their action and checked the
presentation timestamps against the probe’s reported intervals. Command
revisions advanced on every measured action in both fixtures. The table
reports medians for each phase. Time after the Vulkan present call includes
GPU completion and presentation scheduling.

| Fixture | Action to first queued job | Vulkan command recording | Vulkan present call to presented | Action to presented p95 |
| --- | ---: | ---: | ---: | ---: |
| Medium | 8.70 ms | 0.72 ms | 23.30 ms | 49.02 ms |
| Large | 11.92 ms | 37.35 ms | 30.53 ms | 82.94 ms |

The medium diagnostic had 35 samples over 33.3 ms. Their median action to
first queued job was 14.85 ms, and their median time after the present call
was 31.19 ms. The corresponding medians for the other 265 samples were
8.54 ms and 22.90 ms. Toolkit logged full UI layout during redraw. The
per-frame join separates that pre-queue interval from Vulkan recording and
later presentation.

The corrected sweep opened five fresh release processes per fixture with
profiling disabled. Every trial produced 300 samples. All five medium
trials missed the 33.3 ms p95 target.

| Fixture | Cold open | Warm private memory | Warm p50 | Warm p95 |
| --- | ---: | ---: | ---: | ---: |
| 100 nodes and 150 edges | 236.6–292.0 ms | 94.1–94.4 MiB | 32.73–32.91 ms | 49.16–79.51 ms |
| 1,000 nodes and 1,500 edges | 329.9–1,522.2 ms | 117.2–118.7 MiB | 82.72–99.43 ms | 99.42–215.79 ms |

[Corrected sweep summary](evidence/presentation-phases/summary.csv) · [Environment and revisions](evidence/presentation-phases/environment.txt) · [Pre-fix and corrected traces](evidence/presentation-phases/)

Reproduce the phase join from the Modeler checkout. The analyzer supports
plain and gzip-compressed profile logs.

```sh
PLAINROOT_PROFILE_RENDER=1 PLAINROOT_PROFILE_RENDER_STAGES=1 \
  build/modeler-presentation-probe build/scale-100.model.json > samples.csv 2> profile.log
python tests/presentation_phases.py samples.csv profile.log > phases.csv
```

## Layout reuse experiment

Toolkit runs UI layout before emitting commands for an explicit redraw. To
measure the cost of that pass, an isolated build of UI `704ab1e` reused
layout when the context reported it current and the viewport rectangle
matched the previous one. The release Modeler and its other libraries used
the same binaries in both groups. The 59.977 Hz reference output ran five
interleaved medium trials per group with profiling disabled and 300 measured
pan and zoom actions per trial.

| UI build | Warm p50 | Warm p95 | Runs at or below 33.3 ms p95 |
| --- | ---: | ---: | ---: |
| Staged control | 32.76–32.87 ms | 48.64–64.94 ms | 0 of 5 |
| Isolated layout reuse | 32.10–32.79 ms | 32.98–48.81 ms | 4 of 5 |

In the separately profiled pair, all 600 samples matched frames queued
after the measured action. Median time from action to the first queued
job fell from 7.20 ms to 0.60 ms. Median Vulkan command recording took
0.57 ms in the control and 0.60 ms in the prototype. The prototype's
median time from the Vulkan present call to presentation was 30.96 ms.

The 21 UI tests and seven Modeler tests passed with the prototype loaded.
A focused deferred-keyboard regression still failed. A callback hid the
first button and deferred redraw. The second button's top edge stayed at
42 logical pixels on the later layout call with the prototype. The
control moved it to zero. The UI's deferred input path restores the flag
the prototype used to decide that layout was current.

The camera benchmark requests redraw directly. Modeler's real canvas key
and scroll handlers use the existing custom-input result that also
invalidates layout. The prototype stays out of the installed build.
[Results, profile logs, and reproduction](evidence/layout-reuse/)

### Canvas input follow-up

A second prototype clears the cached viewport on geometry invalidation.
The deferred-keyboard check then passed, as did all 21 UI tests. A
separate profiled pair used the new input diagnostic and matched all 600
samples to jobs queued after their actions.

| Action | Staged UI median action to queue | Guarded cache median action to queue | Guarded cache action to present p95 |
| --- | ---: | ---: | ---: |
| Keyboard pan | 8.74 ms | 10.40 ms | 49.38 ms |
| Wheel pan | 9.02 ms | 10.01 ms | 49.35 ms |
| Direct zoom | 8.72 ms | 0.79 ms | 32.86 ms |

Both input handlers still returned a result that invalidated layout.
The guarded cache test shows that fixing deferred
invalidation alone leaves normal canvas panning above the target on this
reference. The entire profiled diagnostic measured 49.21 ms p95 with
staged UI and 49.32 ms p95 with the guarded cache. The standard release
build passed all seven Modeler tests.
[Action breakdown](evidence/layout-reuse/input-action-summary.csv) · [Deferred-keyboard check](evidence/layout-reuse/deferred-layout-guarded.txt)

## Camera repaint verification

The Modeler build opts into layout reuse when Meson can link the UI API.
Canvas arrow panning and scrolling request repaint. Widget edits and new
viewport bounds still invalidate or replace the cached layout. Arrow
nudges that move a selected element keep the normal edit path.

UI review revision `5d3ae65` passed all 21 UI tests, including the new
geometry checks. The independent Modeler build at `c30e5f0` passed all
seven tests against the installed review dependencies. The Modeler build
against the earlier UI 0.34.14 also passed all seven tests.

The unprofiled acceptance sweep ran five new processes per fixture, each
with 300 measured actions. The 59.977 Hz named reference met the 33.3 ms
p95 target in all five medium trials. The large fixture reached 197.66 ms
p95 in one trial and remains a characterization fixture.

| Fixture | Cold open | Warm private memory | Warm p50 | Warm p95 |
| --- | ---: | ---: | ---: | ---: |
| 100 nodes and 150 edges | 203.2–545.0 ms | 102.5–102.8 MiB | 32.69–32.74 ms | 33.008–33.034 ms |
| 1,000 nodes and 1,500 edges | 297.9–370.8 ms | 126.3–127.6 MiB | 66.05–66.17 ms | 82.65–197.66 ms |

In the separate medium profile, all 300 actions matched jobs queued after
input. Median action-to-queue time was 0.70 ms for keyboard pans, 0.69 ms
for wheel pans, and 0.64 ms for direct zoom. The installed app also passed
the external MCP preview, approval, and undo check in a private Wayland
session and returned localized help in all four target locales.

The qualified dependency set is the staged desktop baseline with UI
`5d3ae65` from the `modeler-layout-reuse` review branch. Performance on
the earlier pinned UI is represented by the corrected control sweep.
[Exact build inputs and timing traces](evidence/camera-repaint/)

### Combined accessibility review build

A clean release build against UI `5af7735` and Toolkit `8d993df` passed all
seven Modeler tests, installed localization checks, and the native MCP
and AT-SPI workflow. One medium run on the named physical display
measured 33.017 ms p95. Focus was lost during one of the interrupted
runs. The five-run sweep in the separate nested session completed for
both fixtures. Its medium p95 ranged from 16.848 to 33.425 ms.
[Combined build and presentation evidence](evidence/combined-review/)

### Physical display with window focus recovery

The updated probe completed five medium runs across a mixed-size sweep
and a six-run medium comparison. Every current medium run exceeded
33.3 ms p95. The earlier qualified build also exceeded it in all three
comparison runs. One current large run completed and the following
large run stalled after one warm sample. The installed-dependency
Modeler suite passed all seven tests.
[Physical sweep and comparison](evidence/physical-focus-sweep/)

### Presentation cadence diagnostics

Both FIFO builds spent about 30 ms after the Vulkan present call at the
median. Mailbox and a moving-marker canvas still exceeded 33.3 ms p95.
A separate fence trace measured 26.359 ms median from draw completion
to presentation. The matching Wayland shared-memory control measured
about 31.97 ms p95 at the same surface size, with most updates completing
in one refresh interval. The protocol trace separates the client's
surface commit from delivery of presentation feedback.
[Presentation cadence evidence](evidence/presentation-cadence/)

### Mesa and Wayland commit timing

Mesa's process-local timestamp diagnostic reduced the median to about
17 ms in four of five unprofiled Vulkan runs. All five still exceeded
33.3 ms p95. A shared-memory control reproduced the two-refresh cadence
when it added commit timestamps to FIFO. Untimed FIFO with a second commit
kept a one-refresh median.
[Commit timing evidence](evidence/mesa-commit-timing/)

### Buffer synchronization and damage controls

The review build measured 33.537–44.730 ms p95 in five medium trials
with standard Vulkan FIFO. Disabling Mesa's commit timestamps lowered
the median, and one of five trials met the p95 target. Changing to
implicit buffer synchronization as well left all five trials above
the target. A renderer prototype sent the affected canvas rectangle
to Wayland and measured 33.659 ms p95 against 33.647 ms for full damage.
The standard renderer completed all five physical large-fixture runs at
50.344–66.594 ms p95.
[Physical measurements and reproduction](evidence/wayland-presentation-controls/)

### Prepared canvas geometry

The smaller per-frame paint workload reduced the median large-fixture UI
emission time from 1.364 ms to 1.307 ms in the headless English fixture.
Five standard medium trials still measured 33.442–33.680 ms p95 on the
reference display. The 33.3 ms gate remains open.
[Canvas comparison and acceptance trials](evidence/canvas-paint/)

### GNOME dependency audit

A standalone Modeler release build against the local native review libraries
passed the link and live process dependency audits. Toolkit's native event
loop handles the portal, Settings Client, and Plainroot AT-SPI provider.
The installed Modeler saved and reopened a model using its local path dialog
on a private bus with no portal activation. Toolkit's default tray-enabled
configuration also passed its tests. Five medium presentation trials ran
at 33.395–33.610 ms p95, leaving the 33.3 ms target open. The large fixture
ran at 50.278–50.317 ms p95.
[Dependency paths and native build results](evidence/native-dependencies/)

### File menu accessibility

The installed standalone build exposed Modeler's File commands through
AT-SPI in all five shipped languages at all three reference sizes. Escape
restored focus to File, and activating Open model over AT-SPI loaded the
selected file through the local path dialog. This was a protocol-level
test of the native provider. The participant checks remain open.
[File menu verification](evidence/native-file-menu.md)

### Present modes and GPU readiness

Mailbox and immediate presentation gave a median near one refresh interval.
All five unprofiled runs in each mode exceeded the 33.3 ms p95 target.
Waiting for GPU completion before handing off the buffer left both FIFO
trials above the target and reduced one-refresh updates in the immediate
trace. The physical presentation gate remains open.
[Paired runs and GPU timing](evidence/present-ready/)

### Updated native platform review

The current Desktop review combines native settings, portal polling, and
the AT-SPI bridge with the latest pinned Lua controls. The independent
Modeler install repeated the 15 localized File-menu checks and the
portal-free save, reopen, and MCP workflows. Five standard medium
runs remained above 33.3 ms p95. The direct Wayland control with
prefilled Intel DMA-BUF buffers measured 16.675–32.547 ms p95.
[Updated native integration and direct buffer results](evidence/native-integration/)

### Fresh Vulkan buffer control

A matched Vulkan control cleared the whole surface and drew a moving
rectangle on every frame. Direct Wayland DMA-BUF handoff measured
16.727–16.865 ms p95 across five trials. The driver-managed FIFO path
measured 33.299–33.421 ms p95. This extends the prefilled-buffer result
to fresh GPU draws. The Modeler canvas workload remains the qualification.
[Fresh-render comparison](evidence/fresh-vulkan/)

### Actual Modeler canvas with direct presentation

The X-tiled direct presentation experiment reached 16.759–16.950 ms
p95 across five physical runs with the full medium Modeler fixture.
It preserved the rendered context and the portal-free save, reopen,
and MCP workflow in local checks. The scratch renderer requires an
experimental adapter. Release qualification and participant checks
remain open. [Full canvas evidence](evidence/modeler-direct-presentation/)

## Reproduce

Build with installed Plainroot libraries available through `pkg-config` and
their shared libraries available to the dynamic loader. For staged installs,
add the graphics shader directory to `PLAINROOT_GFX_VULKAN_SHADER_DIR`.

```sh
meson setup build --buildtype=release --prefix "$PWD/staged-app"
meson compile -C build
meson test -C build --print-errorlogs
meson install -C build --no-rebuild
staged-app/bin/plainroot-modeler
timeout 120 build/modeler-presentation-probe build/scale-100.model.json
timeout 120 build/modeler-presentation-probe build/scale-1000.model.json
```

Append `--canvas-input` for a diagnostic that alternates focused canvas arrow
events and wheel dispatch for pan. The probe verifies that each input
moves the camera and labels the samples `pan-key` or `pan-scroll`. This
mode uses the normal canvas input handlers and keeps the direct zoom
actions. It measures from in-process dispatch to presentation.
Meson generates both benchmark fixtures during the default build.

Run the presentation probe on a compositor output that supplies Wayland
presentation feedback. The isolated headless output used for screenshots
did not provide usable presentation feedback on this setup. The performance
figures use the local 60 Hz output and the Intel Vulkan ICD.
