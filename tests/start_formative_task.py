#!/usr/bin/env python3
"""Open a fresh Notes model for one moderated study task."""

import argparse
from importlib.metadata import PackageNotFoundError, version
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


STUDY_SDK_VERSION = "1.25.0"
TESTS_DIR = Path(__file__).resolve().parent


def require_study_sdk():
    try:
        if version("mcp") == STUDY_SDK_VERSION:
            return
    except PackageNotFoundError:
        pass
    raise RuntimeError(
        f"Task 5 needs MCP Python SDK {STUDY_SDK_VERSION}. "
        "Run this launcher with the Python environment that supplies it."
    )


def run_proposal_task(modeler, model):
    socket = model.with_name("modeler.sock")
    process = subprocess.Popen([modeler, "--agent-socket", socket, model])
    try:
        deadline = time.monotonic() + 30
        while not socket.is_socket():
            if process.poll() is not None:
                raise RuntimeError("Modeler exited before its proposal socket was ready.")
            if time.monotonic() >= deadline:
                raise RuntimeError("Timed out waiting for Modeler's proposal socket.")
            time.sleep(0.1)
        subprocess.run(
            [sys.executable, TESTS_DIR / "mcp_sdk_probe.py", modeler, socket, "--queue-only"],
            check=True,
        )
        return process.wait()
    finally:
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("task", type=int, choices=range(1, 6))
    parser.add_argument("--modeler", default="plainroot-modeler", help="installed Modeler executable")
    args = parser.parse_args()

    try:
        if args.task == 5:
            require_study_sdk()
        modeler = shutil.which(args.modeler)
        if not modeler:
            raise RuntimeError(f"Cannot find an executable Modeler at {args.modeler}.")
        runtime_dir = os.environ.get("XDG_RUNTIME_DIR")
        if not runtime_dir:
            raise RuntimeError("Run the study in a local desktop session with XDG_RUNTIME_DIR.")

        session = Path(tempfile.mkdtemp(prefix=f"modeler-task-{args.task}.", dir=runtime_dir))
        model = session / "notes.model.json"
        shutil.copyfile(TESTS_DIR.parent / "fixtures" / model.name, model)
        print(f"Working copy: {model}", flush=True)
        if args.task == 5:
            return run_proposal_task(modeler, model)
        os.execv(modeler, [modeler, model])
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
