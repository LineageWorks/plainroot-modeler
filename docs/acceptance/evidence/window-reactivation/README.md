# Keyboard focus after switching windows

The same installed Modeler executable from `09283c9` ran against both
sets of libraries in separate private Hyprland 0.57.0 sessions. Each session
used the Notes fixture, a 1366×768 monitor, an independent AT-SPI client,
and a second Modeler window as the focus-switch target.

| Library | Baseline | Updated review |
| --- | --- | --- |
| Plainroot UI | 0.34.17, `5af7735` | 0.34.18, `f2a670e5e6dc1f82bed119696627f90f9753de21` |
| Plainroot Toolkit | 0.22.18, `8d993df` | 0.22.19, `919bee126b858252bd05efead699d0baa1661fa8` |

With the baseline, the compositor brought Modeler to the foreground
again while the Name field stayed unfocused. With the update, the field
lost focus when switching away and regained it when switching back. Its
selection survived. The compositor sent Backspace and the field deleted
the selected accented Latin and Hebrew characters. Apply and Undo worked
afterward. The same run repeated the native MCP proposal approval, exact
context-view Undo, and text geometry checks.
[Baseline probe output](before.txt) · [Updated probe output](after.txt) · [MCP client output](mcp.txt)

The UI tests exercised workspace and modal focus at 390×844, 768×1024,
and 1366×768 in LTR and RTL. They checked typing at the restored selection,
a deliberate focus change inside the modal, hidden targets, dismissal,
and a destroyed workspace control. All 22 UI, 12 Toolkit, and seven
Modeler tests passed. The updated Toolkit has the same shared-library
link entries as the baseline and uses Plainroot's existing sd-bus bridge.
[UI tests](ui-tests.txt) · [Toolkit tests](toolkit-tests.txt) · [Modeler tests](modeler-tests.txt)

Follow the modal probe setup and run a second Modeler process in the same
isolated Hyprland debug session. Then run the modal probe with
`--geometry --focus-peer PID`, using the second Modeler's PID for the
additional option. The probe waits for both the compositor's active-window
state and the field's AT-SPI focus state before sending Backspace.
[Modal probe setup](../atspi-modal-text/) · [Probe](../../../../tests/platform_accessibility_modal_probe.py) · [Hyprland dispatchers](https://wiki.hypr.land/0.57.0/configuring/core/dispatchers/)
