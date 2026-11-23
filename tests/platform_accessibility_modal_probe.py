#!/usr/bin/env python3
"""Drive proposal review and shared text editing through Modeler's AT-SPI bridge."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import time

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


def check_review(window, transcript, events, geometry):
    workspace, = children(window)
    workspace_id = workspace.get_accessible_id()
    button = activate(window, "Proposals")
    chooser = dialog(window, "Proposals")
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
    activate(review, "Accept proposal")
    wait_for(lambda: "Use Undo in Modeler." in transcript.read_text(), "MCP approval")
    restored, = children(window)
    assert restored.get_accessible_id() == workspace_id
    button.clear_cache_single()
    assert button.get_state_set().contains(Atspi.StateType.FOCUSED)
    wait_for(lambda: any("children-changed:add" in event for event in events)
             and any("children-changed:remove" in event for event in events),
             "active root transition events")
    activate(window, "Undo")
    wait_for(lambda: "GUI undo matches baseline model" in transcript.read_text(),
             "MCP undo")
    print("AT-SPI traversed both proposal dialogs, read both edit scopes, blocked "
          "the background action, approved the proposal, restored focus, and undid it.",
          flush=True)


def check_window_reactivation(name, text, modeler_pid, peer_pid):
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
    hypr_dispatch(f'hl.dsp.send_shortcut({{ mods = "", key = "BackSpace", '
                  f'window = "pid:{modeler_pid}" }})')
    wait_for(lambda: Atspi.Text.get_text(text, 0, -1) == "A🙂",
             "compositor BackSpace edited the restored field")
    print("Wayland window switching restored the Name field and its selection. "
          "Compositor BackSpace edited the selected text.", flush=True)


def check_text_edit(window, events, geometry, modeler_pid, focus_peer):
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
        check_window_reactivation(name, text, modeler_pid, focus_peer)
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
    activate(window, "Undo")
    assert find(window, "Reader", Atspi.Role.TREE_ITEM) is not None
    print("AT-SPI read Unicode offsets, moved the caret and selection, edited the "
          "shared name through Modeler, and undid the edit.", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("modeler_pid", type=int)
    parser.add_argument("mcp_transcript", type=Path)
    parser.add_argument("--geometry", action="store_true")
    parser.add_argument("--focus-peer", type=int,
                        help="second window PID in an isolated Hyprland debug session")
    args = parser.parse_args()
    if args.focus_peer:
        runtime = os.environ.get("PLAINROOT_DEBUG_SESSION_RUNTIME_DIR")
        if not runtime or runtime != os.environ.get("XDG_RUNTIME_DIR"):
            parser.error("--focus-peer requires an isolated Hyprland debug session")
        if args.modeler_pid == args.focus_peer:
            parser.error("--focus-peer requires a different window process")
    Atspi.set_timeout(1200, 3500)
    assert Atspi.init() == 0
    events = []
    listener = Atspi.EventListener.new(lambda event: events.append(event.type))
    signals = ("object:children-changed", "object:text-changed", "object:text-caret-moved")
    try:
        for signal in signals:
            assert listener.register(signal)
        app = wait_for(lambda: find_application(args.modeler_pid), "AT-SPI registration")
        window, = children(app)
        check_review(window, args.mcp_transcript, events, args.geometry)
        check_text_edit(window, events, args.geometry, args.modeler_pid, args.focus_peer)
    finally:
        for signal in signals:
            listener.deregister(signal)
        Atspi.exit()


if __name__ == "__main__":
    main()
