#!/usr/bin/env python3
"""Exercise Modeler's tree and actions from an independent AT-SPI client."""

import argparse
import json
import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib


def children(node):
    node.clear_cache_single()
    return [
        child for index in range(node.get_child_count())
        if (child := node.get_child_at_index(index)) is not None
    ]


def find(node, name, role=None):
    pending = children(node)
    while pending:
        child = pending.pop()
        if child.get_name() == name and (role is None or child.get_role() == role):
            return child
        pending.extend(children(child))
    return None


def find_application(pid):
    for candidate in children(Atspi.get_desktop(0)):
        if candidate.get_process_id() == pid:
            return candidate
    return None


def check(pid, received):
    until = time.monotonic() + 5
    while (root := find_application(pid)) is None and time.monotonic() < until:
        time.sleep(0.1)
    assert root is not None, "Modeler is absent from the AT-SPI registry"
    window, = children(root)
    assert window.get_role() == Atspi.Role.FRAME
    print(json.dumps({
        "window": window.get_name(),
        "application": root.get_name(),
        "toolkit": root.get_toolkit_name(),
    }), flush=True)

    field = find(window, "Search model")
    assert field is not None and field.get_role() == Atspi.Role.ENTRY
    component = field.get_component_iface()
    rectangle = component.get_extents(Atspi.CoordType.WINDOW)
    assert rectangle.width > 0 and rectangle.height > 0
    field_id = field.get_accessible_id()
    assert field_id and find(window, "Search model").get_accessible_id() == field_id

    assert component.grab_focus()
    field.clear_cache_single()
    assert field.get_state_set().contains(Atspi.StateType.FOCUSED)
    context = GLib.MainContext.default()
    until = time.monotonic() + 3
    while not any(source == "Search model" and value == 1
                  for _, source, value in received):
        assert time.monotonic() < until, received
        while context.iteration(False):
            pass
        time.sleep(0.02)
    print(json.dumps({
        "entry": field.get_name(),
        "id": field_id,
        "window_bounds": [rectangle.x, rectangle.y, rectangle.width, rectangle.height],
        "focus_listener": received,
    }), flush=True)

    toggle = find(window, "Model & Views", Atspi.Role.PUSH_BUTTON)
    assert toggle is not None
    actions = toggle.get_action_iface()
    assert actions.get_n_actions() == 1 and actions.get_action_name(0) == "click"
    assert actions.do_action(0)
    assert find(window, "Search model") is None
    assert actions.do_action(0)
    visible_again = find(window, "Search model")
    assert visible_again is not None and visible_again.get_accessible_id() == field_id
    print("AT-SPI action hides and restores the navigator with stable child identity.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("modeler_pid", type=int)
    args = parser.parse_args()
    if args.modeler_pid <= 0:
        parser.error("provide the positive Modeler process ID")
    Atspi.set_timeout(1200, 3500)
    assert Atspi.init() == 0
    received = []

    def receive(event):
        received.append((event.type, event.source.get_name(), event.detail1))

    signal = "object:state-changed:focused"
    listener = Atspi.EventListener.new(receive)
    assert listener.register(signal)
    try:
        check(args.modeler_pid, received)
    finally:
        listener.deregister(signal)
        Atspi.exit()


if __name__ == "__main__":
    main()
