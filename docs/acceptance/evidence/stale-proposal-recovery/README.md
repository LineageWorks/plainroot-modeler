# Stale proposal recovery

The installed Modeler release at
`b388a8d5fc55274504f10d3ade3a7c11f93c881f` was exercised in a private
Hyprland Wayland session on 2026-11-24. It used UI 0.34.19
(`251ccdc`) and Toolkit 0.22.21 (`e5f8cc4`). The MCP Python SDK
1.25.0 negotiated protocol `2025-11-25`. The independent AT-SPI
client drove a new Modeler process on a fresh copy of the Notes model
at 390×844, 768×1024, and 1366×768.

1. The client read the pending review of `sdk-1` at revision 2, dismissed
   it, and changed the Reader's name to **Manual reader** through the
   native properties form.
2. The SDK found `sdk-1` stale after the one-revision manual change.
   Both views matched the expected manual edit. The identical old
   submission returned the same stale decision as a retry.
3. The AT-SPI client read the stale status, instructions to ask for a new
   proposal, and current revision 3. It verified that the review
   offered **Close** without Accept, Reject, or Preview actions.
4. The SDK submitted `sdk-2` against revision 3. Both views matched the
   manual state while the proposal was pending. The review showed
   **Manual reader → Subscriber** and the change to one placement.
5. One native approval advanced to revision 4. Both views matched the
   expected shared rename, and only the context placement moved.
   One Undo advanced to revision 5 and restored both full view
   snapshots to the manual state. The old proposal remained stale.

All three runs completed, and all fixture copies on disk matched their
initial bytes. The 1366×768 run additionally checked text geometry and
AT-SPI cache scopes. The seven Meson tests passed with the staged review
libraries.
[Native and SDK transcripts](native-and-sdk.txt) · [Test and catalog checks](tests-and-catalogs.txt)

The installed dialogs also exposed the translated stale explanation and
their focused dismissal action. German and Russian were checked at
768×1024. Arabic and Hebrew were checked at 390×844.

| Locale | Dismissal |
| --- | --- |
| German | Schließen |
| Russian | Закрыть |
| Arabic | إغلاق |
| Hebrew | סגירה |

The independent protocol checks exercised the dialogs and model state.
Participant comprehension, use with participants' own screen readers,
and the six-person study remain open.
[Study script](../../formative-session.md) · [Screen-reader script](../../platform-screen-reader-session.md)

To repeat the stale-recovery check, start the installed app on a fresh copy
of the Notes fixture with `PLAINROOT_TOOLKIT_ATSPI=1` and an agent socket.
Use the same new marker path in both clients.

```sh
python tests/mcp_sdk_probe.py "$modeler" "$socket" --stale-recovery "$marker" > "$transcript" &
sdk_pid=$!
# Run the accessibility probe after the SDK reports the pending proposal.
python tests/platform_accessibility_modal_probe.py "$modeler_pid" "$transcript" \
  --stale-recovery "$marker"
wait "$sdk_pid"
```
