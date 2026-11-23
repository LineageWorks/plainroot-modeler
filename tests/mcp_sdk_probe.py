#!/usr/bin/env python3
"""MCP Python SDK 1.25.0 acceptance probe for a fresh Notes example window.

Run with the Modeler binary and its private socket. Accept the queued proposal,
wait for the accepted result, then use Undo in the window.
Pass a third argument with a marker path to verify the canvas preview. Create
the marker after opening the preview and wait for its verification before
accepting the proposal.
Use --queue-only to leave the proposal pending for the formative study.
"""

import argparse
import asyncio
import json
import os
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def check(binary, sock, preview_marker, queue_only):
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

            first = await call("modeler_read", {"viewId": 8})
            other = await call("modeler_read", {"viewId": 9})
            args = {"requestId": "sdk-1", "documentId": first["documentId"],
                "baseRevision": first["revision"], "summary": "Rename the reader in both views and move the context placement.",
                "edits": [{"kind": "rename", "elementId": 1, "name": "Subscriber"},
                          {"kind": "move", "viewId": 8, "elementId": 1, "position": [110, 120]}]}
            pending = await call("modeler_propose", args)
            assert pending["status"] == "pending", pending
            assert await call("modeler_read", {"viewId": 8}) == first
            assert await call("modeler_read", {"viewId": 9}) == other
            if queue_only:
                print("Queued proposal sdk-1. Both views are unchanged and "
                      "the proposal is pending.", flush=True)
                return
            print("Pending and unchanged. Accept the proposal in Modeler.", flush=True)
            if preview_marker:
                marker = Path(preview_marker)
                for _ in range(240):
                    if marker.exists():
                        break
                    await asyncio.sleep(0.25)
                else:
                    raise TimeoutError("waiting for the Wayland preview")
                assert await call("modeler_read", {"viewId": 8}) == first
                assert await call("modeler_read", {"viewId": 9}) == other
                assert (await call("modeler_proposal_status",
                                   {"requestId": "sdk-1"}))["status"] == "pending"
                print("Canvas preview leaves both views and revision unchanged.", flush=True)
            for _ in range(280):
                decision = await call("modeler_proposal_status", {"requestId": "sdk-1"})
                if decision["status"] != "pending":
                    break
                await asyncio.sleep(0.5)
            assert decision["status"] == "accepted", decision
            result = await call("modeler_read", {"viewId": 8})
            after_other = await call("modeler_read", {"viewId": 9})
            reader = next(item for item in result["elements"] if item["id"] == 1)
            other_reader = next(item for item in after_other["elements"] if item["id"] == 1)
            assert reader["name"] == other_reader["name"] == "Subscriber"
            assert reader["position"] == [110, 120]
            assert other_reader["position"] == other["elements"][0]["position"] == [28, 160]
            assert (await call("modeler_propose", args))["retry"]
            print(json.dumps({"accepted": decision, "context": reader, "container": other_reader}), flush=True)
            print("Use Undo in Modeler.", flush=True)
            for _ in range(180):
                after_undo = await call("modeler_read", {"viewId": 8})
                if after_undo["revision"] > decision["acceptedRevision"]:
                    before_revision = first.pop("revision")
                    after_undo.pop("revision")
                    assert after_undo == first
                    print("GUI undo matches baseline model at revision", before_revision, flush=True)
                    return
                await asyncio.sleep(0.5)
            raise TimeoutError("waiting for GUI Undo")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("socket")
    parser.add_argument("preview_marker", nargs="?")
    parser.add_argument("--queue-only", action="store_true")
    args = parser.parse_args()
    if args.queue_only and args.preview_marker:
        parser.error("--queue-only cannot be combined with a preview marker")
    asyncio.run(check(args.binary, args.socket, args.preview_marker,
                      args.queue_only))


if __name__ == "__main__":
    main()
