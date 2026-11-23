#!/usr/bin/env python3
"""Drive proposal review and shared text editing through Modeler's AT-SPI bridge."""

import argparse
from pathlib import Path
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


def check_review(window, transcript, events):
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


def check_text_edit(window, events):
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
    word = text.get_string_at_offset(1, Atspi.TextGranularity.WORD)
    assert word.start_offset <= 1 < word.end_offset
    assert "é" in word.content
    assert text.add_selection(1, 3)
    selection = Atspi.Text.get_selection(text, 0)
    assert (selection.start_offset, selection.end_offset) == (1, 3)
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
    args = parser.parse_args()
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
        check_review(window, args.mcp_transcript, events)
        check_text_edit(window, events)
    finally:
        for signal in signals:
            listener.deregister(signal)
        Atspi.exit()


if __name__ == "__main__":
    main()
