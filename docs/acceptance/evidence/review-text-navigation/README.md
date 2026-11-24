# Native proposal text navigation

The read-only proposal paragraph already accepted Tab and moved its
caret with the arrow keys. On the previous review build, the independent
AT-SPI client observed the new caret offset through a query and timed out
waiting for the corresponding event. The updated UI and Toolkit expose
paragraph focus, caret, and selection, and publish those events over the
existing sd-bus bridge. The paragraph exposes a read-only Text interface.
The installed app's dependency closure remains free of GNOME toolkit and
AT-SPI client libraries. [Baseline and candidate transcript](runtime.txt)

| Repository | Verified revision |
| --- | --- |
| Desktop `modeler-review-text-navigation` | `97e05a0d2f4936f5d8ced0399861860b206451fd` |
| Plainroot UI | `bb83faef62d31ace39d45afb9cec3340d56cdaa0` |
| Plainroot Toolkit | `b32d93274cae2e3b0e34623eb4c197b3d6500e7e` |
| Modeler executable | `b5af354884aba019cb02f3f68dbaeed7c691ac1c` |

Gfx Vulkan and the other dependencies use the previous native presentation
review pins. The same independently installed Modeler executable ran with
the updated UI and Toolkit libraries. The UI suite passed 23 tests,
Toolkit passed 16, and Modeler passed seven. Toolkit used `-Dtray=false`.
[Previous build and install](../native-direct-presentation/) · [Executable and library hashes](sha256.txt)

## Proposal and editing checks

The private Hyprland sessions used window-backed outputs at 390×844,
768×1024, and 1366×768. At each size the independent client verified
Tab into the review, a new caret offset from Right Arrow, a selection
event from Shift+Right Arrow, direct `GrabFocus`, and AT-SPI caret
positioning and line queries on the shared rename and view-local move.
The app continued to render through the native DMA-BUF presenter.

The MCP Python SDK 1.25.0 also verified the stale request, fresh request,
deliberate approval, and exact Undo to the manual revision at each size.
The copies on disk matched their starting bytes. A separate 1366×768 run
verified modal focus and bulk cache restoration, then covered native
Unicode edits and window switching in the Name field.
[Selected test and SDK results](runtime.txt)

## Reference timing

The recheck used the named Dell Vostro 5590 and its built-in eDP-1 60 Hz
panel, the previous release timing probe and fixtures, and the installed
UI and Toolkit revisions above. Each run recorded 300 presentations after
30 warm-up actions at 1910×922 logical pixels. All ten runs used native
direct presentation. [Host and original probe hashes](../native-direct-presentation/) · [Monitor](monitor.json)

| Fixture | Cold open (ms) | Warm private memory (KiB) | p50 (ms) | p95 (ms) |
| --- | ---: | ---: | ---: | ---: |
| 100 nodes and 150 edges | 188.294–412.740 | 121,200–126,932 | 16.707–16.948 | 16.949–16.984 |
| 1,000 nodes and 1,500 edges | 282.827–726.569 | 147,728–151,192 | 33.652–66.966 | 50.318–116.981 |

All five medium trials met the 33.3 ms p95 target. The fourth large trial
had 33 samples above 100 ms, grouped between sample indices 54 and 91.
The large fixture is a characterization run, and its supported size limit
remains open. [Run summary](timing.csv) · [Per-action samples](samples/)

## Repeat the navigation check

Repeat the navigation check with the proposal SDK and the arguments
described in the [stale-recovery setup](../stale-proposal-recovery/).
Run inside an isolated Hyprland debug session with an active output.

```sh
python tests/platform_accessibility_modal_probe.py "$modeler_pid" "$transcript" \
  --review-text-navigation --geometry --stale-recovery "$marker"
```

The protocol checks exercise the events a screen reader can consume.
The participant's own assistive-technology output, braille and the
six-person formative study remain open.
[Participant screen-reader session](../../platform-screen-reader-session.md) · [Formative study](../../formative-session.md)
