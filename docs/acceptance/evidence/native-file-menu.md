# Native File menu accessibility

The native review pins UI `7026f1fe67ccea105329ff31c6bbe04f40b62ff1`
(0.34.21) and Toolkit `0cd97cc0807ca243025f8d7555ee35a5ae6b45fc` in local
Desktop review `6d5db2bd2961b68a50f350635110a6d21cdbe5de`. The previously
installed Modeler binary came from independent checkout
`aa541815d2f41938be279ee95da41d2726742f95`. It resolved the updated release
libraries from the native prefix. Toolkit used `-Dtray=false`. Settings
Client and HarfBuzz used the same GLib-free configurations as the
[standalone native release build](native-dependencies/).

The UI traversal exposes detached menus under their trigger while open.
It uses the same relationship when validating semantic actions, including
actions in submenus. Unanchored menus appear under the active accessibility
root. Toolkit publishes `ChildrenChanged` and `StateChanged` signals for
the popup and its trigger. The adaptive overlay test covers nested action
dispatch, focus restoration, and the unanchored case in LTR and RTL. All 23
UI tests, 16 native Toolkit tests, and seven Modeler tests passed.

## Installed Modeler workflow

A nested Wayland session used a private bus with no portal or accessibility
service activation. A Plainroot test peer provided the AT-SPI registry via
sd-bus. Each trial opened File using AT-SPI, checked the menu's parent and
ordered child indices in the bulk cache, pressed Escape using the isolated
Wayland keyboard client, and checked that the File trigger regained focus.
The same menu and item IDs returned after reopening. Activating **Open
model** through AT-SPI entered the built-in local path dialog and opened
the fixture. All four commands appeared in the order New model, Open model,
Save, Save as, using the active locale.

| Logical window | English | German | Russian | Arabic | Hebrew |
| --- | --- | --- | --- | --- | --- |
| 390×844 | Pass | Pass | Pass | Pass | Pass |
| 768×1024 | Pass | Pass | Pass | Pass | Pass |
| 1366×768 | Pass | Pass | Pass | Pass | Pass |

The D-Bus monitor recorded add, remove, add, and remove for the same popup
under File, with expanded states 1, 0, 1, and 0. Focus notification and the
trigger's focused state confirmed restoration after Escape. Live process
maps omitted GTK, GDK, GLib, GIO, GObject, GModule, libadwaita, ATK, and the
AT-SPI client library in every trial.

## Local File menu speech

The refreshed study package verified the same four focus stops through
Wayland keyboard input in private sessions. Odilia 0.1.4 spoke the four
menu items. At Escape it received the restored File focus event
and resolved it to the application root in its cache, so the trigger was
silent. The diagnostic reader build keyed cache entries by their object
references and spoke File after Escape. Both runs retained the same
Modeler program and libraries.
[Focus and speech record](native-file-menu-speech.txt)

Participant screen-reader or braille use and the six-person usability
study remain open. The latest physical presentation results are in the
[native build acceptance record](native-dependencies/#physical-presentation-on-the-native-build).
