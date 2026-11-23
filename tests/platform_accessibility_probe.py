#!/usr/bin/env python3
"""Check whether a running Modeler window is registered with AT-SPI."""

import argparse
import json
import os
import sys
import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib


def registered_windows(desktop, processes):
    desktop.clear_cache_single()
    windows = {pid: [] for pid in processes}
    for index in range(desktop.get_child_count()):
        application = desktop.get_child_at_index(index)
        if application is None:
            continue
        pid = application.get_process_id()
        if pid not in windows:
            continue
        application.clear_cache_single()
        for child_index in range(application.get_child_count()):
            window = application.get_child_at_index(child_index)
            if window is not None:
                windows[pid].append(
                    {"name": window.get_name(), "role": window.get_role_name()}
                )
    return windows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("modeler_pid", type=int)
    parser.add_argument("control_pid", type=int, help="PID of an accessible app")
    args = parser.parse_args()
    processes = (args.modeler_pid, args.control_pid)
    if min(processes) <= 0 or len(set(processes)) != 2:
        parser.error("provide two distinct positive process IDs")

    Atspi.set_timeout(1000, 3000)
    if Atspi.init() != 0:
        print("Inconclusive: AT-SPI initialization failed.", file=sys.stderr)
        return 2
    try:
        desktop = Atspi.get_desktop(0)
        if desktop is None:
            print("Inconclusive: AT-SPI has no desktop.", file=sys.stderr)
            return 2
        for sample in range(1, 9):
            for pid in processes:
                os.kill(pid, 0)
            windows = registered_windows(desktop, processes)
            print(
                json.dumps({
                    "sample": sample,
                    "modeler_windows": windows[args.modeler_pid],
                    "control_windows": windows[args.control_pid],
                }),
                flush=True,
            )
            if sample < 8:
                time.sleep(0.5)
        if not windows[args.control_pid]:
            print("Inconclusive: the accessible control window is missing.")
            return 2
        if not windows[args.modeler_pid]:
            print("Modeler exposed zero AT-SPI windows.")
            return 1
        print("Modeler exposed an AT-SPI window.")
        return 0
    except (OSError, GLib.Error) as error:
        print(f"Inconclusive: {error}", file=sys.stderr)
        return 2
    finally:
        Atspi.exit()


if __name__ == "__main__":
    sys.exit(main())
