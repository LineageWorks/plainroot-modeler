#!/usr/bin/env python3
"""MCP Python SDK 1.25.0 acceptance probe for a fresh Notes example window.

Run with the Modeler binary and its private socket. Accept the queued proposal,
wait for the accepted result, then use Undo in the window.
Pass a third argument with a marker path to verify the canvas preview. Create
the marker after opening the preview and wait for its verification before
accepting the proposal.
Use --queue-only to leave the proposal pending for the formative study.
Use --stale-recovery MARKER with the platform accessibility probe to edit
the model, inspect the stale review, and approve a fresh proposal.
"""

import argparse
import asyncio
from copy import deepcopy
import json
import os
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def wait_for_marker(path, action):
    for _ in range(240):
        if path.exists():
            return
        await asyncio.sleep(0.25)
    raise TimeoutError(f"waiting for {action}")


async def read_views(call):
    return [await call("modeler_read", {"viewId": view}) for view in (8, 9)]


async def recover_stale(call, request, initial_views, marker):
    for _ in range(120):
        stale = await call("modeler_proposal_status", {"requestId": request["requestId"]})
        if stale["status"] != "pending":
            break
        await asyncio.sleep(0.25)
    assert stale["status"] == "stale", stale
    assert stale["baseRevision"] == request["baseRevision"]
    assert stale["acceptedRevision"] == 0
    manual_views = await read_views(call)
    revision = request["baseRevision"] + 1
    expected = deepcopy(initial_views)
    for view in expected:
        view["revision"] = revision
        reader = next(item for item in view["elements"] if item["id"] == 1)
        reader["name"] = "Manual reader"
    assert manual_views == expected, manual_views
    assert await call("modeler_propose", request) == dict(stale, retry=True)
    print(json.dumps({"stale": stale, "currentRevision": revision}), flush=True)
    await wait_for_marker(marker, "the stale Wayland review")
    assert await read_views(call) == manual_views

    fresh = dict(request, requestId="sdk-2", baseRevision=revision)
    pending = await call("modeler_propose", fresh)
    assert pending["status"] == "pending" and pending["baseRevision"] == revision, pending
    assert await read_views(call) == manual_views
    print("Fresh proposal is pending at the manual revision.", flush=True)
    return fresh, manual_views


async def check(binary, sock, preview_marker, queue_only, stale_marker):
    loader_env = {}
    if "LD_LIBRARY_PATH" in os.environ:
        loader_env["LD_LIBRARY_PATH"] = os.environ["LD_LIBRARY_PATH"]
    parameters = StdioServerParameters(command=binary, args=["--mcp-stdio", sock], env=loader_env)
    async with stdio_client(parameters) as streams:
        async with ClientSession(*streams) as session:
            hello = await session.initialize()
            print("Negotiated", hello.protocolVersion, flush=True)
            tools = await session.list_tools()
            assert {tool.name for tool in tools.tools} == {
                "modeler_read", "modeler_propose", "modeler_proposal_status"
            }
            async def call(tool, args):
                response = await session.call_tool(tool, args)
                assert not response.isError, response.content
                assert response.structuredContent is not None
                return response.structuredContent

            first, other = await read_views(call)
            args = {"requestId": "sdk-1", "documentId": first["documentId"],
                "baseRevision": first["revision"], "summary": "Rename the reader in both views and move the context placement.",
                "edits": [{"kind": "rename", "elementId": 1, "name": "Subscriber"},
                          {"kind": "move", "viewId": 8, "elementId": 1, "position": [110, 120]}]}
            pending = await call("modeler_propose", args)
            assert pending["status"] == "pending", pending
            assert await read_views(call) == [first, other]
            if queue_only:
                print("Queued proposal sdk-1. Both views are unchanged and "
                      "the proposal is pending.", flush=True)
                return
            if stale_marker:
                print("Pending and unchanged. Make the manual edit in Modeler.", flush=True)
                args, (first, other) = await recover_stale(
                    call, args, [first, other], stale_marker)
            else:
                print("Pending and unchanged. Accept the proposal in Modeler.", flush=True)
            if preview_marker:
                await wait_for_marker(preview_marker, "the Wayland preview")
                assert await read_views(call) == [first, other]
                assert (await call("modeler_proposal_status",
                                   {"requestId": "sdk-1"}))["status"] == "pending"
                print("Canvas preview leaves both views and revision unchanged.", flush=True)
            for _ in range(280):
                decision = await call("modeler_proposal_status", {"requestId": args["requestId"]})
                if decision["status"] != "pending":
                    break
                await asyncio.sleep(0.5)
            assert decision["status"] == "accepted", decision
            assert decision["baseRevision"] == first["revision"]
            assert decision["acceptedRevision"] == first["revision"] + 1
            expected = deepcopy([first, other])
            for view in expected:
                view["revision"] = decision["acceptedRevision"]
                next(item for item in view["elements"] if item["id"] == 1)["name"] = "Subscriber"
            next(item for item in expected[0]["elements"] if item["id"] == 1)["position"] = [110, 120]
            result, after_other = await read_views(call)
            assert [result, after_other] == expected
            reader = next(item for item in result["elements"] if item["id"] == 1)
            other_reader = next(item for item in after_other["elements"] if item["id"] == 1)
            assert (await call("modeler_propose", args))["retry"]
            print(json.dumps({"accepted": decision, "context": reader, "container": other_reader}), flush=True)
            print("Use Undo in Modeler.", flush=True)
            for _ in range(180):
                after_undo = await call("modeler_read", {"viewId": 8})
                if after_undo["revision"] > decision["acceptedRevision"]:
                    after_other_undo = await call("modeler_read", {"viewId": 9})
                    revision = after_undo["revision"]
                    assert revision == decision["acceptedRevision"] + 1
                    assert after_undo == dict(first, revision=revision)
                    assert after_other_undo == dict(other, revision=revision)
                    if stale_marker:
                        stale = await call("modeler_proposal_status", {"requestId": "sdk-1"})
                        assert stale["status"] == "stale" and stale["acceptedRevision"] == 0
                    print("GUI undo matches baseline model at revision",
                          first["revision"], "in both views", flush=True)
                    return
                await asyncio.sleep(0.5)
            raise TimeoutError("waiting for GUI Undo")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("socket")
    parser.add_argument("preview_marker", nargs="?", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--queue-only", action="store_true")
    mode.add_argument("--stale-recovery", type=Path, metavar="MARKER")
    args = parser.parse_args()
    if args.preview_marker and (args.queue_only or args.stale_recovery):
        parser.error("the preview marker requires the approval workflow")
    if args.stale_recovery and args.stale_recovery.exists():
        parser.error("the stale review marker must be a new path")
    asyncio.run(check(args.binary, args.socket, args.preview_marker,
                      args.queue_only, args.stale_recovery))


if __name__ == "__main__":
    main()
