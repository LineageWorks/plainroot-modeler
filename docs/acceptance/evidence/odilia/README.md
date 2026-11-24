# Local Odilia speech check

The next review build verified native keyboard edits and reproduced speech
with a reader that consumes the edit events.
[Native editing evidence](../native-text-events/)

On 2026-11-24, the installed Modeler release from `c9ee383` ran in a
private Hyprland Wayland session at 1366×768 and `en_US.UTF-8`. UI
`f2a670e5e6dc1f82bed119696627f90f9753de21` was held constant.
Toolkit `919bee126b858252bd05efead699d0baa1661fa8` served as the baseline.
The review build was Toolkit 0.22.20,
`f0d51090034d879d147c1c0b7f9a6d37c7d83ea5`. Both Toolkit builds had
identical direct shared-library dependencies. Plainroot's cache is served
over the existing sd-bus bridge.

The D-Bus probe checked cache references, interface lists, state arrays,
child counts, and each child's sibling index. The workspace, chooser, and
review exposed their current controls. The workspace returned with the
same search and proposal button references. The AT-SPI client also read
the review paragraph, tested mixed-script text operations, restored the
Name field and its selection after switching Wayland windows, and applied
the edit. A separate MCP client confirmed approval and exact Undo. Toolkit
passed 12 tests and Modeler passed seven.

Odilia 0.1.4 came from revision
`2267d76e52fd0e732663bb5a5faac0812e1ea2b9`. It was built in the Rust
1.95.0 dev profile with its original Cargo lockfile. Speech Dispatcher
0.12.1 and eSpeak NG 1.52.0 used a private socket and ALSA file sink.
A test input stub left real input devices alone. The probe drove Modeler
through AT-SPI and sent Backspace through the nested compositor.
[Odilia release source](https://github.com/odilia-app/odilia/tree/2267d76e52fd0e732663bb5a5faac0812e1ea2b9)

| Toolkit and reader run | Result |
| --- | --- |
| 0.22.19 with Odilia's original cache code | Modeler returned empty cache replies. Odilia spoke its welcome message only. |
| 0.22.20 with Odilia's original cache code | Odilia received cache rows and its default debug worker stack overflowed. |
| 0.22.20 with original cache code and a 16 MiB debug worker stack | Odilia spoke the review's Cancel button, restored Proposals button, and the initial Reader entry value. Speech output contained 321,658 bytes of PCM. |
| 0.22.20 with a diagnostic cache key correction and a 16 MiB debug worker stack | Odilia additionally spoke the Proposal combo box. Speech output contained 378,180 bytes of PCM. |

The private reader builds made the system configuration file optional
with `.required(false)` on `config::File::with_name("/etc/odilia/config")`.
The diagnostic build also keyed each bulk row by `item.object.clone()`
in `Cache::prefetch_app` in place of the request key. These are test
settings and changes to the external reader. The 16 MiB trials set
`RUST_MIN_STACK=16777216` and paused briefly between actions to allow
speech. A Qt 6.10.0 reference window returned the legacy bulk signature,
which this Odilia revision rejected.
[Cache protocol](https://gnome.pages.gitlab.gnome.org/at-spi2-core/devel-docs/doc-org.a11y.atspi.Cache.html)

Both completed Odilia runs reread some initial text after the mixed-script
replacement. This Odilia revision registers for caret movement and omits
text-change events. Toolkit 0.22.20 publishes text-change
signals for AT-SPI edits, and the native keyboard Backspace produced the
updated field value through direct queries. The probe read the proposal
body directly. Reading the proposal with the screen reader's own commands,
updated mixed-script speech, braille, and participant completion remain
open. [Reader event registration](https://github.com/odilia-app/odilia/blob/2267d76e52fd0e732663bb5a5faac0812e1ea2b9/odilia/src/main.rs#L218-L223)

Repeat the bulk cache check with the installed review build and the existing
MCP fixture. Enable the bridge with `PLAINROOT_TOOLKIT_ATSPI=1` and run
`tests/platform_accessibility_modal_probe.py PID MCP_TRANSCRIPT --cache --geometry`.
The optional `--focus-peer PID` check requires another window in the
isolated Hyprland session.

[Selected transcripts](speech-and-protocol.txt) · [Participant script](../../platform-screen-reader-session.md)
