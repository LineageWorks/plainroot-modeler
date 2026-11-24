#!/usr/bin/env python3
"""Drive proposal review and shared text editing through Modeler's AT-SPI bridge."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import time

from gi.repository import Gio

from platform_accessibility_tree_probe import Atspi, GLib, children, find, find_application


def wait_for(check, label):
    context = GLib.MainContext.default()
    end = time.monotonic() + 5
    while time.monotonic() < end:
        while context.iteration(False):
            pass
        if result := check():
            return result
        time.sleep(0.02)
    raise AssertionError(label)


def activate(node, name, role=Atspi.Role.PUSH_BUTTON):
    target = find(node, name, role)
    assert target is not None, name
    assert target.get_action_iface().do_action(0), name
    return target


def dialog(window, title):
    active, = children(window)
    assert active.get_role() == Atspi.Role.DIALOG
    assert active.get_name() == title
    active.clear_cache_single()
    assert active.get_state_set().contains(Atspi.StateType.MODAL)
    return active


class BulkCache:
    def __init__(self, pid):
        session = Gio.bus_get_sync(Gio.BusType.SESSION)
        address, = session.call_sync(
            "org.a11y.Bus", "/org/a11y/bus", "org.a11y.Bus", "GetAddress",
            None, GLib.VariantType.new("(s)"), Gio.DBusCallFlags.NONE, 1500,
        ).unpack()
        self.bus = Gio.DBusConnection.new_for_address_sync(
            address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT
            | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None,
        )
        names, = self.call("org.freedesktop.DBus", "/org/freedesktop/DBus",
                           "org.freedesktop.DBus", "ListNames", None, "(as)")
        self.sender, = (
            name for name in names if name.startswith(":")
            and self.call("org.freedesktop.DBus", "/org/freedesktop/DBus",
                          "org.freedesktop.DBus", "GetConnectionUnixProcessID",
                          GLib.Variant("(s)", (name,)), "(u)") == (pid,)
        )

    def call(self, sender, path, interface, method, arguments, response):
        return self.bus.call_sync(
            sender, path, interface, method, arguments, GLib.VariantType.new(response),
            Gio.DBusCallFlags.NONE, 1500,
        ).unpack()

    def check(self, expected_scope, expected_controls, hidden_controls=()):
        rows, = self.call(self.sender, "/org/a11y/atspi/cache", "org.a11y.atspi.Cache",
                          "GetItems", None, "(a((so)(so)(so)iiassusau))")
        app_ref = (self.sender, "/org/a11y/atspi/accessible/root")
        objects = {tuple(row[0]): row for row in rows}
        assert len(objects) == len(rows) and app_ref in objects
        child_indices = {reference: [] for reference in objects}
        for reference, app, parent, index, _, interfaces, _, _, _, states in rows:
            assert reference[0] == self.sender and tuple(app) == app_ref
            assert "org.a11y.atspi.Accessible" in interfaces and len(states) == 2
            if tuple(reference) != app_ref:
                child_indices[tuple(parent)].append(index)
        for reference, row in objects.items():
            assert sorted(child_indices[reference]) == list(range(row[4])), row
        dialogs = [row[6] for row in rows if row[7] == Atspi.Role.DIALOG]
        assert dialogs == ([] if expected_scope is None else [expected_scope]), dialogs
        names = {row[6] for row in rows}
        assert set(expected_controls) <= names, names
        assert not set(hidden_controls) & names, names
        return {row[6]: tuple(row[0]) for row in rows if row[6] in expected_controls}


def paragraph(node):
    pending = children(node)
    while pending:
        child = pending.pop()
        if child.get_role() == Atspi.Role.PARAGRAPH:
            return child
        pending.extend(children(child))
    raise AssertionError("review explanation has no paragraph")


def character_box(text, offset, coordinates=Atspi.CoordType.WINDOW):
    rect = text.get_character_extents(offset, coordinates)
    assert rect.width > 0 and rect.height > 0, offset
    assert text.get_offset_at_point(
        rect.x + rect.width // 2, rect.y + rect.height // 2, coordinates
    ) == offset
    return rect


def open_review(window):
    activate(window, "Proposals")
    activate(dialog(window, "Proposals"), "Review")
    return dialog(window, "Review proposal")


def stale_record(transcript):
    for line in transcript.read_text().splitlines():
        if line.startswith('{"stale":') and line.endswith("}"):
            return json.loads(line)
    return None


def model_row(window, name):
    row = find(window, name, Atspi.Role.TREE_ITEM)
    if row is None:
        activate(window, "Model & Views")
        row = find(window, name, Atspi.Role.TREE_ITEM)
    assert row is not None, name
    return row


def check_stale_recovery(window, review, transcript, marker):
    activate(review, "Cancel")
    assert model_row(window, "Reader").get_action_iface().do_action(0)
    if find(window, "Edit properties", Atspi.Role.PUSH_BUTTON) is None:
        activate(window, "Inspector")
    activate(window, "Edit properties")
    properties = dialog(window, "Model properties")
    name = find(properties, "Name", Atspi.Role.ENTRY)
    assert name is not None
    assert name.get_editable_text_iface().set_text_contents("Manual reader")
    activate(properties, "Apply")
    model_row(window, "Manual reader")

    stale = open_review(window)
    record = wait_for(lambda: stale_record(transcript), "MCP stale status")
    assert record["stale"]["status"] == "stale"
    summary = Atspi.Text.get_text(paragraph(stale).get_text_iface(), 0, -1)
    assert summary.startswith("Stale\n"), summary
    assert "Ask the agent to submit a new proposal for the current revision." in summary
    assert f'Current revision {record["currentRevision"]}' in summary.splitlines()
    for action in ("Accept proposal", "Reject proposal", "Preview on canvas"):
        assert find(stale, action, Atspi.Role.PUSH_BUTTON) is None
    close = find(stale, "Close", Atspi.Role.PUSH_BUTTON)
    assert close is not None
    close.clear_cache_single()
    assert close.get_state_set().contains(Atspi.StateType.FOCUSED)
    assert close.get_action_iface().do_action(0)
    model_row(window, "Manual reader")
    print(f'AT-SPI read the stale status and revision {record["currentRevision"]}. '
          "Close preserved the manual edit.", flush=True)

    marker.touch(exist_ok=False)
    wait_for(lambda: "Fresh proposal is pending" in transcript.read_text(),
             "MCP fresh proposal")
    fresh = open_review(window)
    summary = Atspi.Text.get_text(paragraph(fresh).get_text_iface(), 0, -1)
    assert "Manual reader → Subscriber" in summary
    assert "Position in one view" in summary
    return fresh


def compositor_key(pid, key, modifiers=""):
    action = (f'hl.dsp.send_shortcut({{ mods = "{modifiers}", key = "{key}", '
              f'window = "pid:{pid}" }})')
    result = subprocess.check_output(["hyprctl", "dispatch", action], text=True,
                                     timeout=3)
    assert result.strip() == "ok", result


def check_review_navigation(review, body, text, modeler_pid, events):
    def focused():
        body.clear_cache_single()
        return body.get_state_set().contains(Atspi.StateType.FOCUSED)

    for _ in range(8):
        if focused():
            break
        compositor_key(modeler_pid, "Tab")
        GLib.usleep(50000)
    assert focused(), "Tab reaches the read-only review paragraph"
    compositor_key(modeler_pid, "Home")
    wait_for(lambda: text.get_caret_offset() == 0, "caret returned to review start")
    events.clear()
    compositor_key(modeler_pid, "Right")
    wait_for(lambda: text.get_caret_offset() == 1, "review caret moved by keyboard")
    wait_for(lambda: ("object:text-caret-moved", 1) in events,
             "read-only review emits its new caret offset")
    events.clear()
    compositor_key(modeler_pid, "Right", "SHIFT")
    wait_for(lambda: ("object:text-selection-changed", 0) in events,
             "keyboard selection emits an event from read-only review")
    selected = Atspi.Text.get_selection(text, 0)
    assert (selected.start_offset, selected.end_offset) == (1, 2)
    summary = Atspi.Text.get_text(text, 0, -1)
    for heading in ("Shared rename", "Position in one view"):
        offset = summary.index(heading)
        assert text.set_caret_offset(offset)
        assert text.get_caret_offset() == offset and text.get_n_selections() == 0
        line = text.get_string_at_offset(offset, Atspi.TextGranularity.LINE)
        assert line.content.startswith(heading)
    states = body.get_state_set()
    assert not states.contains(Atspi.StateType.EDITABLE)
    for state in (Atspi.StateType.FOCUSABLE, Atspi.StateType.READ_ONLY,
                  Atspi.StateType.SELECTABLE_TEXT):
        assert states.contains(state), state
    assert Atspi.Text.get_text(text, 0, -1) == summary
    cancel = find(review, "Cancel", Atspi.Role.PUSH_BUTTON)
    assert cancel is not None and cancel.get_component_iface().grab_focus()
    wait_for(lambda: not focused(), "focus moved to Cancel")
    assert body.get_component_iface().grab_focus()
    wait_for(focused, "assistive technology can focus the review paragraph")
    print("AT-SPI navigated the read-only review via Tab, caret and selection "
          "events, direct focus, and caret positioning on both edit scopes.", flush=True)


def check_review(window, transcript, events, geometry, cache, stale_marker,
                 review_navigation=None):
    workspace, = children(window)
    workspace_id = workspace.get_accessible_id()
    if cache:
        workspace_objects = cache.check(None, ("Search model", "Proposals"))
    button = activate(window, "Proposals")
    chooser = dialog(window, "Proposals")
    if cache:
        cache.check("Proposals", ("Review",), ("Search model",))
    try:
        background_action = button.get_action_iface().do_action(0)
    except GLib.Error:
        background_action = False
    assert not background_action
    activate(chooser, "Review")
    review = dialog(window, "Review proposal")
    body = paragraph(review)
    summary = Atspi.Text.get_text(body.get_text_iface(), 0, -1)
    assert "Shared rename" in summary and "Position in one view" in summary
    assert "Subscriber" in summary
    assert body.get_editable_text_iface() is None
    if cache:
        cache.check("Review proposal", ("Accept proposal",), ("Search model", "Review"))
    if geometry:
        text = body.get_text_iface()
        first = next(index for index, character in enumerate(summary) if not character.isspace())
        first_box = character_box(text, first)
        line_end = summary.find("\n", first)
        end = len(summary) if line_end == -1 else line_end
        line = text.get_range_extents(first, end, Atspi.CoordType.WINDOW)
        assert line.width > first_box.width and line.height >= first_box.height
        print("AT-SPI round-tripped a visible character and range in the review paragraph.",
              flush=True)
    if review_navigation:
        modeler_pid, navigation_events = review_navigation
        check_review_navigation(review, body, body.get_text_iface(), modeler_pid,
                                navigation_events)
    if stale_marker:
        review = check_stale_recovery(window, review, transcript, stale_marker)
    activate(review, "Accept proposal")
    wait_for(lambda: "Use Undo in Modeler." in transcript.read_text(), "MCP approval")
    restored, = children(window)
    assert restored.get_accessible_id() == workspace_id
    if cache:
        assert cache.check(None, ("Search model", "Proposals"),
                           ("Accept proposal",)) == workspace_objects
        print("AT-SPI bulk cache reports the active scope, consistent child indices, "
              "and restored workspace object identities.", flush=True)
    button.clear_cache_single()
    assert button.get_state_set().contains(Atspi.StateType.FOCUSED)
    wait_for(lambda: any("children-changed:add" in event for event in events)
             and any("children-changed:remove" in event for event in events),
             "active root transition events")
    activate(window, "Undo")
    wait_for(lambda: "GUI undo matches baseline model" in transcript.read_text(),
             "MCP undo")
    if stale_marker:
        model_row(window, "Manual reader")
        print("AT-SPI approved the fresh proposal and Undo restored the manual name.",
              flush=True)
    else:
        print("AT-SPI traversed both proposal dialogs, read both edit scopes, blocked "
              "the background action, approved the proposal, restored focus, and undid it.",
              flush=True)


def check_window_reactivation(name, text, modeler_pid, peer_pid, native_events):
    def hypr_dispatch(action):
        result = subprocess.check_output(["hyprctl", "dispatch", action], text=True,
                                         timeout=3)
        assert result.strip() == "ok", result

    def active_pid():
        result = subprocess.check_output(["hyprctl", "-j", "activewindow"], text=True,
                                         timeout=3)
        return json.loads(result).get("pid")

    def focused():
        name.clear_cache_single()
        return name.get_state_set().contains(Atspi.StateType.FOCUSED)

    assert focused()
    hypr_dispatch(f'hl.dsp.focus({{ window = "pid:{peer_pid}" }})')
    wait_for(lambda: active_pid() == peer_pid, "compositor switched to the peer")
    wait_for(lambda: not focused(), "focus left the Name field")
    hypr_dispatch(f'hl.dsp.focus({{ window = "pid:{modeler_pid}" }})')
    wait_for(lambda: active_pid() == modeler_pid, "compositor returned to Modeler")
    wait_for(focused, "focus returned to the Name field")
    selection = Atspi.Text.get_selection(text, 0)
    assert (selection.start_offset, selection.end_offset) == (1, 3)
    if native_events is not None:
        native_events.clear()
    compositor_key(modeler_pid, "BackSpace")
    wait_for(lambda: Atspi.Text.get_text(text, 0, -1) == "A🙂",
             "compositor BackSpace edited the restored field")
    print("Wayland window switching restored the Name field and its selection. "
          "Compositor BackSpace edited the selected text.", flush=True)
    if native_events is None:
        return

    def received(kind, offset=None):
        return any(event[0] == kind and (offset is None or event[1] == offset)
                   for event in native_events)

    wait_for(lambda: ("object:text-changed:delete", 1, 2, "éא") in native_events
             and received("object:text-caret-moved", 1)
             and received("object:text-selection-changed"),
             "native deletion reports Unicode offset, length, and text")
    native_events.clear()
    compositor_key(modeler_pid, "Left")
    wait_for(lambda: received("object:text-caret-moved", 0),
             "native caret navigation emits its new offset")
    assert not received("object:text-changed:delete")
    native_events.clear()
    compositor_key(modeler_pid, "Right", "SHIFT")
    wait_for(lambda: received("object:text-caret-moved", 1)
             and received("object:text-selection-changed"),
             "native selection navigation emits caret and selection events")
    selection = Atspi.Text.get_selection(text, 0)
    assert (selection.start_offset, selection.end_offset) == (0, 1)
    native_events.clear()
    compositor_key(modeler_pid, "x")
    wait_for(lambda: ("object:text-changed:delete", 0, 1, "A") in native_events
             and ("object:text-changed:insert", 0, 1, "x") in native_events,
             "native typing reports the replaced and inserted characters")
    assert Atspi.Text.get_text(text, 0, -1) == "x🙂"
    print("AT-SPI received native deletion of two Unicode characters and "
          "separate caret and selection movement from compositor keys. Typing "
          "reported the replaced and inserted characters.", flush=True)


def check_text_edit(window, events, geometry, modeler_pid, focus_peer, native_events):
    activate(window, "Reader", Atspi.Role.TREE_ITEM)
    activate(window, "Edit properties")
    properties = dialog(window, "Model properties")
    name = find(properties, "Name", Atspi.Role.ENTRY)
    assert name is not None
    assert name.get_component_iface().grab_focus()
    text = name.get_text_iface()
    edit = name.get_editable_text_iface()
    assert Atspi.Text.get_text(text, 0, -1) == "Reader"
    assert edit.set_text_contents("Aéא🙂")
    assert text.get_character_count() == 4
    assert Atspi.Text.get_text(text, 1, 3) == "éא"
    assert text.get_character_at_offset(3) == ord("🙂")
    if geometry:
        boxes = [character_box(text, index) for index in range(4)]
        parent_box = character_box(text, 2, Atspi.CoordType.PARENT)
        parent = name.get_parent().get_component_iface().get_extents(Atspi.CoordType.WINDOW)
        assert abs(parent_box.x + parent.x - boxes[2].x) <= 1
        assert abs(parent_box.y + parent.y - boxes[2].y) <= 1
        assert text.get_offset_at_point(-1, -1, Atspi.CoordType.WINDOW) == -1
        print("AT-SPI round-tripped all four mixed-script characters in window coordinates "
              "and checked the parent-coordinate form.", flush=True)
    word = text.get_string_at_offset(1, Atspi.TextGranularity.WORD)
    assert word.start_offset <= 1 < word.end_offset
    assert "é" in word.content
    assert text.add_selection(1, 3)
    selection = Atspi.Text.get_selection(text, 0)
    assert (selection.start_offset, selection.end_offset) == (1, 3)
    if focus_peer:
        check_window_reactivation(name, text, modeler_pid, focus_peer, native_events)
        assert edit.set_text_contents("Aéא🙂")
    assert text.set_caret_offset(2) and text.get_caret_offset() == 2
    assert edit.delete_text(1, 2)
    assert edit.insert_text(1, "é", len("é".encode()))
    assert Atspi.Text.get_text(text, 0, -1) == "Aéא🙂"
    wait_for(lambda: any("text-changed:insert" in event for event in events)
             and any("text-caret-moved" in event for event in events),
             "text and caret events")
    activate(properties, "Apply")
    assert find(window, "Aéא🙂", Atspi.Role.TREE_ITEM) is not None
    if native_events is not None:
        for modifiers, expected in (("CTRL", "Reader"), ("CTRL SHIFT", "Aéא🙂"),
                                    ("CTRL", "Reader")):
            compositor_key(modeler_pid, "z", modifiers)
            wait_for(lambda: find(window, expected, Atspi.Role.TREE_ITEM),
                     f"history shortcut restoring {expected}")
        print("Compositor Ctrl+Z, Ctrl+Shift+Z, and Ctrl+Z undid, redid, and "
              "restored the original name.", flush=True)
    else:
        activate(window, "Undo")
        assert find(window, "Reader", Atspi.Role.TREE_ITEM) is not None
    print("AT-SPI read Unicode offsets, moved the caret and selection, edited the "
          "shared name through Modeler, and undid the edit.", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("modeler_pid", type=int)
    parser.add_argument("mcp_transcript", type=Path)
    parser.add_argument("--geometry", action="store_true")
    parser.add_argument("--cache", action="store_true",
                        help="verify bulk cache transitions on Toolkit 0.22.20 or later")
    parser.add_argument("--focus-peer", type=int,
                        help="second window PID in an isolated Hyprland debug session")
    parser.add_argument("--native-text-events", action="store_true",
                        help="verify compositor-driven text, selection, and history shortcuts")
    parser.add_argument("--review-text-navigation", action="store_true",
                        help="verify keyboard caret and selection in read-only proposal text")
    parser.add_argument("--stale-recovery", type=Path, metavar="MARKER",
                        help="exercise stale review and fresh submission with the SDK probe")
    args = parser.parse_args()
    if args.stale_recovery and args.focus_peer:
        parser.error("--stale-recovery uses the proposal review workflow without a focus peer")
    if args.native_text_events and not args.focus_peer:
        parser.error("--native-text-events requires --focus-peer")
    if args.focus_peer or args.review_text_navigation:
        runtime = os.environ.get("PLAINROOT_DEBUG_SESSION_RUNTIME_DIR")
        if not runtime or runtime != os.environ.get("XDG_RUNTIME_DIR"):
            parser.error("compositor key checks require an isolated Hyprland debug session")
        if args.modeler_pid == args.focus_peer:
            parser.error("--focus-peer requires a different window process")
    Atspi.set_timeout(1200, 3500)
    assert Atspi.init() == 0
    events = []
    native_events = [] if args.native_text_events else None
    review_events = [] if args.review_text_navigation else None

    def receive(event):
        events.append(event.type)
        if native_events is not None and event.type.startswith("object:text-"):
            native_events.append((event.type, event.detail1, event.detail2, event.any_data))
        if review_events is not None and event.type.startswith("object:text-"):
            review_events.append((event.type, event.detail1))

    listener = Atspi.EventListener.new(receive)
    signals = ["object:children-changed", "object:text-changed", "object:text-caret-moved"]
    if args.native_text_events or args.review_text_navigation:
        signals.append("object:text-selection-changed")
    try:
        for signal in signals:
            assert listener.register(signal)
        app = wait_for(lambda: find_application(args.modeler_pid), "AT-SPI registration")
        window, = children(app)
        cache = BulkCache(args.modeler_pid) if args.cache else None
        check_review(window, args.mcp_transcript, events, args.geometry, cache,
                     args.stale_recovery, (args.modeler_pid, review_events)
                     if review_events is not None else None)
        if not args.stale_recovery:
            check_text_edit(window, events, args.geometry, args.modeler_pid, args.focus_peer,
                            native_events)
    finally:
        for signal in signals:
            listener.deregister(signal)
        Atspi.exit()


if __name__ == "__main__":
    main()
