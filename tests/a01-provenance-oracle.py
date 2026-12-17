#!/usr/bin/env python3
"""Fixed-ID A01 action-to-frame provenance oracle.

The event order is the trace writer's single append order. Timestamps are
deliberately ignored for attribution. The oracle is frozen before adding any
instrumentation and is also usable on newline-delimited JSON observations.
"""

from __future__ import annotations

import json
import pathlib
import sys


class TraceError(Exception):
    pass


def event(seq: int, kind: str, **fields: object) -> dict[str, object]:
    return {"seq": seq, "kind": kind, **fields}


def key(e: dict[str, object]) -> tuple[object, ...]:
    return (e.get("run"), e.get("target"), e.get("generation"),
            e.get("job"), e.get("worker_sequence"))


def analyze(events: list[dict[str, object]]) -> dict[str, str]:
    if any(e.get("kind") == "overflow" for e in events):
        raise TraceError("bounded observation buffer overflow")
    sequences = [e.get("seq") for e in events]
    if any(not isinstance(n, int) for n in sequences) or sequences != sorted(sequences):
        raise TraceError("trace order is missing or non-monotonic")
    if len(set(sequences)) != len(sequences):
        raise TraceError("duplicate trace order identity")

    actions: dict[tuple[object, object], dict[str, object]] = {}
    dispositions: dict[tuple[object, object], str] = {}
    for e in events:
        if e.get("kind") != "action":
            continue
        action_key = (e.get("run"), e.get("action"))
        if None in action_key or action_key in actions:
            raise TraceError("duplicate or incomplete action identity")
        if not isinstance(e.get("state_revision"), int):
            raise TraceError("action has no render-state identity")
        actions[action_key] = e
        if e.get("visual_change") is False:
            dispositions[action_key] = "no_visual_change"

    refreshes: dict[object, dict[str, object]] = {}
    last_revision: dict[tuple[object, object], int] = {}
    for e in events:
        if e.get("kind") != "refresh":
            continue
        refresh_id = e.get("refresh")
        if refresh_id is None or refresh_id in refreshes:
            raise TraceError("duplicate or missing refresh identity")
        refreshes[refresh_id] = e
        state_revision = e.get("state_revision")
        generation_key = (e.get("target"), e.get("generation"))
        command_revision = e.get("command_revision")
        if not isinstance(command_revision, int):
            raise TraceError("refresh has no command revision")
        previous = last_revision.get(generation_key, 1)
        if e.get("changed"):
            if command_revision <= previous:
                raise TraceError("changed refresh did not advance command revision")
            last_revision[generation_key] = command_revision
        elif command_revision != previous:
            raise TraceError("unchanged refresh invented a command revision")
        if state_revision is None:
            continue
        if not isinstance(state_revision, int):
            raise TraceError("invalid canvas state revision")
        for action_key, action in actions.items():
            if action_key[0] != e.get("run") or action_key in dispositions:
                continue
            revision = action["state_revision"]
            if revision < state_revision:
                dispositions[action_key] = "superseded"
            elif revision == state_revision and not e.get("changed"):
                dispositions[action_key] = "no_visual_change"

    queues: dict[tuple[object, ...], dict[str, object]] = {}
    queue_by_presentation: dict[tuple[object, object, object], list[dict[str, object]]] = {}
    for e in events:
        if e.get("kind") != "queue":
            continue
        refresh = refreshes.get(e.get("refresh"))
        if refresh is None:
            raise TraceError("queue references an unknown refresh")
        if (e.get("target"), e.get("generation"), e.get("command_revision"),
                e.get("state_revision")) != (
                refresh.get("target"), refresh.get("generation"),
                refresh.get("command_revision"), refresh.get("state_revision")):
            if e.get("accepted"):
                raise TraceError("accepted queue did not snapshot its refresh identity")
            for action_key, action in actions.items():
                if action.get("state_revision") == refresh.get("state_revision"):
                    dispositions.setdefault(action_key, "stale_generation")
            continue
        queue_key = key(e)
        if None in queue_key or queue_key in queues:
            raise TraceError("duplicate or incomplete worker-job identity")
        if not e.get("accepted"):
            for action_key, action in actions.items():
                if action.get("run") == e.get("run") and action.get("state_revision") == e.get("state_revision"):
                    dispositions.setdefault(action_key, "enqueue_rejected")
            continue
        queues[queue_key] = e
        presentation_key = (e.get("target"), e.get("generation"), e.get("presentation_sequence"))
        queue_by_presentation.setdefault(presentation_key, []).append(e)

    workers: set[tuple[object, ...]] = set()
    vulkan: dict[tuple[object, ...], list[dict[str, object]]] = {}
    for e in events:
        if e.get("kind") == "worker":
            queue_key = key(e)
            if queue_key not in queues or queue_key in workers:
                raise TraceError("worker scope is duplicate or not an accepted job")
            workers.add(queue_key)
        elif e.get("kind") == "vulkan":
            queue_key = key(e)
            if queue_key not in queues:
                raise TraceError("Vulkan observation has no exact worker job scope")
            vulkan.setdefault(queue_key, []).append(e)

    feedback_by_queue: dict[tuple[object, ...], dict[str, object]] = {}
    for e in events:
        if e.get("kind") != "feedback":
            continue
        lookup = (e.get("target"), e.get("generation"), e.get("presentation_sequence"))
        matching = queue_by_presentation.get(lookup, [])
        if len(matching) != 1:
            continue
        q = matching[0]
        queue_key = key(q)
        if queue_key in feedback_by_queue:
            raise TraceError("duplicate feedback for a presentation request")
        feedback_by_queue[queue_key] = e

    for refresh_id, refresh in refreshes.items():
        state_revision = refresh.get("state_revision")
        if state_revision is None or not refresh.get("changed"):
            continue
        included = [action_key for action_key, action in actions.items()
                    if action.get("run") == refresh.get("run")
                    and action.get("state_revision") == state_revision
                    and action.get("visual_change") is not False]
        if not included:
            continue
        q_candidates = [e for e in queues.values() if e.get("refresh") == refresh_id]
        for action_key in included:
            if dispositions.get(action_key) == "no_visual_change":
                continue
            if len(q_candidates) != 1:
                dispositions.setdefault(action_key, "unresolved")
                continue
            q = q_candidates[0]
            queue_key = key(q)
            vk = vulkan.get(queue_key, [])
            phases = {e.get("phase") for e in vk}
            valid_vk = (queue_key in workers and
                        {"acquire", "submit", "present"}.issubset(phases) and
                        len({e.get("swapchain_epoch") for e in vk if e.get("phase") in {"acquire", "submit", "present"}}) == 1 and
                        len({e.get("image") for e in vk if e.get("phase") in {"acquire", "submit", "present"}}) == 1)
            feedback = feedback_by_queue.get(queue_key)
            if not valid_vk:
                dispositions.setdefault(action_key, "unresolved_vulkan_identity")
            elif feedback is None:
                dispositions.setdefault(action_key, "unresolved_feedback")
            elif feedback.get("outcome") == "discarded":
                dispositions.setdefault(action_key, "discarded")
            elif (feedback.get("outcome") == "presented" and
                  feedback.get("clock_id") == "MONOTONIC" and
                  feedback.get("output_sequence") is not None):
                dispositions[action_key] = "attributed_job_" + str(q.get("job"))
            else:
                dispositions.setdefault(action_key, "unresolved_feedback_identity")

    for action_key in actions:
        dispositions.setdefault(action_key, "unresolved")
    return {f"{run}:{action}": disposition
            for (run, action), disposition in sorted(dispositions.items(), key=lambda p: str(p[0]))}


def chain(seq: int, *, run: str, action: int, state: int, refresh: int,
          command: int, target: int = 7, generation: int = 3,
          job: int = 100, worker_sequence: int = 100,
          presentation: int = 500, image: int = 2, epoch: int = 1,
          action_changed: bool = True, accepted: bool = True,
          outcome: str = "presented", clock: str = "MONOTONIC",
          output_sequence: int | None = 40) -> list[dict[str, object]]:
    result = [event(seq, "action", run=run, action=action,
                    state_revision=state, visual_change=action_changed),
              event(seq + 1, "refresh", run=run, refresh=refresh,
                    target=target, generation=generation,
                    state_revision=state, command_revision=command,
                    changed=True),
              event(seq + 2, "queue", run=run, target=target,
                    generation=generation, refresh=refresh,
                    state_revision=state, command_revision=command,
                    job=job, worker_sequence=worker_sequence,
                    presentation_sequence=presentation, accepted=accepted)]
    if accepted:
        job_fields = dict(run=run, target=target, generation=generation,
                          job=job, worker_sequence=worker_sequence)
        result.append(event(seq + 3, "worker", **job_fields))
        for offset, phase in enumerate(("acquire", "submit", "present"), 4):
            result.append(event(seq + offset, "vulkan", **job_fields,
                                phase=phase, swapchain_epoch=epoch,
                                image=image))
        result.append(event(seq + 7, "feedback", run=run, target=target,
                           generation=generation,
                           presentation_sequence=presentation,
                           frame_sequence=presentation, outcome=outcome,
                           clock_id=clock,
                           output_sequence=output_sequence))
    return result


def self_test() -> None:
    # Historical sample 12: same action interval, two presents; only job 101
    # has the accepted refresh identity. No timestamp is used to choose it.
    sample12 = chain(1, run="r12", action=12, state=12, refresh=31,
                     command=20, job=101, worker_sequence=101,
                     presentation=700)
    sample12 += [event(9, "refresh", run="r12", refresh=32, target=7,
                       generation=3, state_revision=None,
                       command_revision=20, changed=False),
                 event(10, "queue", run="r12", target=7, generation=3,
                       refresh=32, state_revision=None, command_revision=20,
                       job=102, worker_sequence=102,
                       presentation_sequence=701, accepted=True),
                 event(11, "worker", run="r12", target=7, generation=3,
                       job=102, worker_sequence=102)]
    assert analyze(sample12)["r12:12"] == "attributed_job_101"

    # Historical frames 67/70: distinct refresh IDs and revisions decide the
    # result even though timing measurements may overlap.
    two_refreshes = chain(1, run="r67-70", action=67, state=67,
                          refresh=67, command=67, job=167,
                          worker_sequence=167, presentation=667)
    two_refreshes += chain(10, run="r67-70", action=70, state=70,
                           refresh=70, command=70, job=170,
                           worker_sequence=170, presentation=670)
    assert analyze(two_refreshes) == {
        "r67-70:67": "attributed_job_167",
        "r67-70:70": "attributed_job_170"}

    # Two action IDs can intentionally share one emitted state snapshot.
    coalesced = [event(1, "action", run="coal", action=1,
                       state_revision=9, visual_change=True),
                 event(2, "action", run="coal", action=2,
                       state_revision=9, visual_change=True)]
    coalesced += chain(3, run="coal", action=999, state=9, refresh=9,
                       command=9, job=209, worker_sequence=209,
                       presentation=709)[1:]
    coalesced = [e for e in coalesced if not (e["kind"] == "action" and e.get("action") == 999)]
    assert analyze(coalesced) == {
        "coal:1": "attributed_job_209", "coal:2": "attributed_job_209"}

    noop = [event(1, "action", run="noop", action=1,
                  state_revision=1, visual_change=False)]
    assert analyze(noop)["noop:1"] == "no_visual_change"

    superseded = [event(1, "action", run="sup", action=1,
                        state_revision=1, visual_change=True),
                  event(2, "action", run="sup", action=2,
                        state_revision=2, visual_change=True)]
    superseded += chain(3, run="sup", action=2, state=2, refresh=2,
                        command=2, job=202, worker_sequence=202,
                        presentation=702)[1:]
    assert analyze(superseded) == {
        "sup:1": "superseded", "sup:2": "attributed_job_202"}

    # A reused swapchain handle is safe when the explicit epoch changes.
    epochs = chain(1, run="epoch", action=1, state=1, refresh=1,
                   command=2, job=301, worker_sequence=301,
                   presentation=801, epoch=1, image=0)
    epochs += chain(10, run="epoch", action=2, state=2, refresh=2,
                    command=3, job=302, worker_sequence=302,
                    presentation=802, epoch=2, image=0)
    assert analyze(epochs) == {
        "epoch:1": "attributed_job_301", "epoch:2": "attributed_job_302"}

    rejected = chain(1, run="reject", action=1, state=1,
                     refresh=1, command=2, accepted=False)
    assert analyze(rejected)["reject:1"] == "enqueue_rejected"

    discarded = chain(1, run="discard", action=1, state=1,
                      refresh=1, command=2, outcome="discarded")
    assert analyze(discarded)["discard:1"] == "discarded"

    modal = [event(1, "action", run="modal", action=1,
                   state_revision=1, visual_change=True),
             event(2, "refresh", run="modal", refresh=1, target=7,
                   generation=3, state_revision=None,
                   command_revision=2, changed=True)]
    assert analyze(modal)["modal:1"] == "unresolved"

    clock_drift = chain(1, run="clock", action=1, state=1,
                        refresh=1, command=2, clock="REALTIME")
    assert analyze(clock_drift)["clock:1"] == "unresolved_feedback_identity"

    duplicate = [event(1, "action", run="dup", action=1,
                       state_revision=1, visual_change=True),
                 event(2, "action", run="dup", action=1,
                       state_revision=2, visual_change=True)]
    try:
        analyze(duplicate)
    except TraceError:
        pass
    else:
        raise AssertionError("duplicate fixed action identity was accepted")

    overflow = [event(1, "overflow", count=4097)]
    try:
        analyze(overflow)
    except TraceError:
        pass
    else:
        raise AssertionError("observation overflow was accepted")

    print("A01 fixed-ID provenance oracle: 12 vectors passed")


def main() -> int:
    if len(sys.argv) == 2 and sys.argv[1] == "--self-test":
        self_test()
        return 0
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} TRACE.jsonl | --self-test", file=sys.stderr)
        return 2
    path = pathlib.Path(sys.argv[1])
    events = [json.loads(line) for line in path.read_text().splitlines() if line]
    print(json.dumps(analyze(events), indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (TraceError, KeyError, TypeError, ValueError) as error:
        print(f"A01 provenance rejected: {error}", file=sys.stderr)
        raise SystemExit(1)
