# Modeler proposal heading speech

An isolated Wayland rehearsal used the independently installed Modeler
`b5af354` with Desktop `modeler-review-line-navigation` commit
`6a4cad0fbab189b4325e93e0af284435239cc40c`, UI
`4a8b6fe57b4276a7fdfc99ba95b0610fa0b7e9da`, and Toolkit
`b32d93274cae2e3b0e34623eb4c197b3d6500e7e`. The trial used a 1366×768
Hyprland window and the English UI on the reference laptop. The reviewed
UI shared library SHA-256 was
`883ff09a5322822b799d4a2bf5548357404c595e4dec01e053ea7a79c4af57ec`.
[Prior native review and dependency pins](review-text-navigation/)

The previous UI returned offset zero for an empty shaped line. In the Notes
proposal, a native Down key could stay at offset zero or jump back to it
from a later line. The UI change finds the source offset of a blank line
from the surrounding shaped lines and explicit breaks. The regression
test exercises leading, trailing, and successive blank lines, whitespace
and CRLF in both LTR and RTL. All 23 UI, 16 Toolkit, and seven Modeler tests
passed with the reviewed library.

The independent client opened the pending proposal and tabbed to its
read-only paragraph. It sent Down and End through the compositor. The
paragraph kept its original text and the copied fixture matched its
original bytes. The proposal stayed pending during the rehearsal.

Odilia 0.1.4 from `2267d76` ran with the prior private speech harness.
The configuration-only build sent each heading as a separate utterance
to Speech Dispatcher with eSpeak NG. The diagnostic build reached the
same caret positions and sent both headings within a complete paragraph
utterance. The test captured audio in a private PCM sink. A stub input
server kept the reader separate from host input devices.
[Odilia source](https://github.com/odilia-app/odilia/tree/2267d76e52fd0e732663bb5a5faac0812e1ea2b9) · [Private speech setup](odilia/)

| Reader build | Keyboard offsets at the headings | Speech output evidence |
| --- | --- | --- |
| Configuration only | 96, 192 | Separate requests for `Shared rename #1` and `Position in one view`, with 1,319,024 bytes of PCM captured in the session |
| Diagnostic | 96, 192 | Both headings in the paragraph request, with 681,782 bytes of PCM captured in the session |

The refreshed local study copy includes the fixed UI library. The relocated
task 1 and 5 launch checks used the copied fixture and the same staged
library. The study still requires participant observations, including actual
speech or braille output with participants' usual devices and settings.
[Moderator guide](../formative-session.md) · [Participant screen-reader session](../platform-screen-reader-session.md)
