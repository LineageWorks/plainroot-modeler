#!/usr/bin/env python3
"""Audit private A01 timed identities offline, using an independent CRTC stream."""

import argparse
from collections import defaultdict
import copy
import json
from pathlib import Path


PLAN = json.loads(Path(__file__).with_name("plan.json").read_text())
BOUNDS = PLAN["bounds"]
JOB = ("target", "generation", "refresh", "command_revision", "job",
       "worker_sequence", "presentation_sequence")


class Rejected(ValueError):
    pass


def require(condition, reason):
    if not condition:
        raise Rejected(reason)


def fields(row, names):
    values = tuple(row.get(name) for name in names)
    require(all(type(value) is int and 0 <= value < 2**64 for value in values),
            f"invalid identity in {row.get('kind')}: {names}")
    return values


def timestamp(row):
    high, low, ns = fields(row, ("timestamp_seconds_high", "timestamp_seconds_low", "timestamp_nanoseconds"))
    require(high < 2**32 and low < 2**32 and ns < 10**9, "feedback timestamp field out of range")
    return ((high << 32) | low) * 10**9 + ns


def decode(raw):
    require(len(raw) <= BOUNDS["bytes"] and raw.endswith(b"\n"), "oversized or truncated trace")
    try:
        return [json.loads(line) for line in raw.splitlines()]
    except (ValueError, UnicodeError) as exc:
        raise Rejected("invalid trace serialization") from exc


def audit(events, drm, crtc, run, runtime=False):
    require(isinstance(events, list) and 2 <= len(events) <= BOUNDS["records"], "client record bound")
    require(len(json.dumps(events, separators=(",", ":"))) <= BOUNDS["bytes"], "client byte bound")
    require(all(isinstance(row, dict) and row.get("run") == run for row in events), "foreign run")
    workload = PLAN["workload"]
    require(events[0]["kind"] == "timed_start" and
            (events[0].get("warmups"), events[0].get("measured"), events[0].get("phases"))
            == (workload["warmups"], workload["measure"], len(workload["phases"])), "different workload")
    require(events[-1]["kind"] == "timed_end" and events[-1].get("complete") is True,
            "missing complete run terminator")

    independent = {}
    previous = (0, 0)
    for row in drm:
        sequence, instant = fields(row, ("sequence", "mono_ns"))
        require(row.get("run") == run and row.get("clock_id") == 1 and row.get("crtc") == crtc,
                "wrong independent CRTC or clock")
        require(sequence > previous[0] and instant > previous[1], "nonmonotonic independent DRM")
        independent[sequence] = instant
        previous = (sequence, instant)

    scopes, jobs, frames = {}, {}, {}
    active_scope, geometry = None, None
    actions, scores = {}, {}
    retries = {}
    worker_threads = {}
    sequences = {}
    epochs = {}
    vulkan_count = 0
    for position, row in enumerate(events[1:-1], 1):
        kind = row.get("kind")
        if kind == "geometry":
            target = fields(row, ("target", "generation"))
            require(all(target) and all(row.get(k) == v for k, v in zip(
                ("width", "height", "scale"), workload["viewport"])), "wrong physical client geometry")
            require(geometry is None or geometry == target, "foreign target or generation")
            geometry = target
        elif kind == "timed_action":
            target = fields(row, ("target", "generation"))
            action, state = fields(row, ("action", "state_revision"))
            require(active_scope is None and geometry is not None and target == geometry, "action geometry")
            last = actions.get(action - 1, {}).get("state_revision", 0)
            require(action == len(actions) + 1 and type(row.get("visual_change")) is bool
                    and state >= last and (row["visual_change"] or state == last)
                    and (not row["visual_change"] or state > 0), "duplicate, stale or invalid action ID")
            actions[action] = dict(row, position=position)
        elif kind == "refresh_begin":
            scope = fields(row, ("target", "generation", "refresh"))
            require(active_scope is None and scope not in scopes and all(scope), "overlapping or duplicate refresh")
            require(scope[2] > sequences.get(("refresh", scope[:2]), 0), "stale refresh")
            sequences["refresh", scope[:2]] = scope[2]
            active_scope = scope
            scopes[scope] = {"start": position, "state": None}
        elif kind == "canvas_state":
            state, = fields(row, ("state_revision",))
            require(active_scope is not None, "canvas state without a refresh")
            scope = scopes[active_scope]
            require(scope["state"] in (None, state), "competing state inside refresh")
            require(geometry is None or active_scope[:2] == geometry, "canvas on foreign target")
            scope["state"] = state
            if "center_x" in row:
                values = row["center_x"], row.get("center_y"), row.get("scale")
                require(all(isinstance(x, (int, float)) and abs(x) < float("inf") for x in values),
                        "invalid camera")
                require(scope.get("camera", values) == values, "conflicting camera in refresh")
                scope["camera"] = values
        elif kind == "refresh_end":
            scope = fields(row, ("target", "generation", "refresh"))
            revision, = fields(row, ("command_revision",))
            require(scope == active_scope and revision and type(row.get("changed")) is bool, "refresh pairing")
            scopes[scope].update(end=position, revision=revision, changed=row["changed"])
            active_scope = None
        elif kind == "queue":
            key = fields(row, JOB)
            scope = scopes.get(key[:3], {})
            require(scope.get("revision") == key[3] and scope.get("end", position) < position
                    and type(row.get("accepted")) is bool and all(key), "queue snapshot mismatch")
            if not row["accepted"]:
                continue
            frame = key[0], key[-1]
            by_target = key[:2]
            for label, value in zip(("job", "worker", "presentation"), key[-3:]):
                require(value > sequences.get((label, by_target), 0), "stale or duplicate accepted job/frame")
                sequences[label, by_target] = value
            require(key not in jobs and frame not in frames, "duplicate presentation identity")
            jobs[key] = {"start": position, "events": [], "key": key}
            frames[frame] = jobs[key]
        elif kind in ("worker", "vulkan"):
            key = fields(row, JOB)
            thread, = fields(row, ("thread",))
            require(key in jobs and thread, "worker or Vulkan outside accepted job")
            job = jobs[key]
            if kind == "worker":
                if row.get("phase") == "begin":
                    require("worker" not in job and thread not in worker_threads, "overlapping worker")
                    worker_threads[thread] = key
                    job["worker"] = thread
                else:
                    require(row.get("phase") == "end" and worker_threads.get(thread) == key
                            and row.get("success") is True, "missing or failed worker completion")
                    del worker_threads[thread]
                    job["end"] = position
            else:
                require(worker_threads.get(thread) == key, "Vulkan outside exact worker scope")
                vulkan_count += 1
                require(vulkan_count <= BOUNDS["vulkan"], "Vulkan trace bound")
                job["events"].append(row)
        elif kind == "feedback":
            target, presentation, frame = fields(row, ("target", "presentation_sequence", "frame_sequence"))
            job = frames.get((target, presentation), {})
            require(frame == presentation and job.get("end", position) < position and
                    "feedback" not in job, "duplicate, orphan or out-of-order feedback")
            require(row.get("outcome") in ("presented", "discarded"), "invalid feedback outcome")
            job["feedback"] = (position, row)
        elif kind == "timed_retry":
            target = fields(row, ("target", "generation"))
            frame, action, state = fields(row, ("presentation_sequence", "action", "state_revision"))
            job = frames.get((target[0], frame), {})
            before, feedback = job.get("feedback", (position, {}))
            require(target == geometry and job.get("key", ())[:2] == target and
                    feedback.get("outcome") == "discarded" and before < position and
                    action in actions and actions[action]["state_revision"] == state and
                    scopes[job["key"][:3]]["state"] == state and action not in retries,
                    "orphan or mismatched retry")
            retries[action] = (position, job)
        elif kind == "timed_scored_frame":
            target = fields(row, ("target", "generation"))
            action, frame = fields(row, ("action", "frame_sequence"))
            job = frames.get((target[0], frame), {})
            require(target == geometry and action in actions and action not in scores and
                    job.get("feedback", (position, {}))[0] < position, "scored frame is not independently observed")
            scores[action] = frame
        else:
            raise Rejected(f"unknown or overflow record {kind}")

    require(geometry is not None and not worker_threads and active_scope is None and
            events[-1].get("actions") == len(actions), "incomplete trace or unknown viewport")
    last_drm = (0, 0)
    observations = sorted((job["feedback"] for job in jobs.values()
                          if job["key"][:2] == geometry and "feedback" in job),
                          key=lambda item: item[0])
    for _, observation in observations:
        if observation["outcome"] != "presented":
            continue
        sequence, = fields(observation, ("output_sequence",))
        instant = timestamp(observation)
        require(observation.get("clock_id") == "MONOTONIC" and observation.get("clock_id_value") == 1,
                "wrong feedback clock")
        require(sequence > last_drm[0] and instant > last_drm[1] and sequence in independent and
                0 <= independent[sequence] - instant <= 1000, "DRM identity or signed clock delta")
        last_drm = sequence, instant
    for job in jobs.values():
        key = job["key"]
        require("end" in job, "missing worker completion")
        events_for_job = job["events"]
        phases = [item["phase"] for item in events_for_job]
        scope = scopes[key[:3]]
        if phases == ["submit", "acquire", "submit", "present"]:
            initial = key[4] == 1 and scope["state"] == 0
            unrelated = key[:2] != geometry and scope["state"] is None
            pre = events_for_job[0]
            require((initial or unrelated) and
                    fields(pre, ("swapchain_epoch", "swapchain_handle", "image", "acquire_semaphore",
                                 "wait_semaphore", "signal_semaphore", "result")) == (0,) * 7,
                    "unexpected measured pre-acquire submit")
            require(pre.get("queue") == events_for_job[2].get("queue") and pre.get("queue"),
                    "pre-acquire queue mismatch")
            events_for_job = events_for_job[1:]
            phases = phases[1:]
        require(phases == ["acquire", "submit", "present"], "wrong Vulkan phase order or multiplicity")
        acquire, submit, present = events_for_job
        swap = fields(acquire, ("swapchain_epoch", "swapchain_handle", "image"))
        require(swap[0] and swap[1] and all(
            fields(record, ("swapchain_epoch", "swapchain_handle", "image")) == swap and record.get("result") == 0
            for record in events_for_job), "Vulkan epoch, image or result mismatch")
        require(epochs.setdefault(swap[0], swap[1]) == swap[1] and len(epochs) <= BOUNDS["epochs"],
                "epoch reassignment or bound")
        start, = fields(acquire, ("acquire_semaphore",))
        end, = fields(submit, ("signal_semaphore",))
        require(start and end and start != end and submit.get("queue") and
                submit.get("queue") == present.get("queue") and
                submit.get("acquire_semaphore") == start and submit.get("wait_semaphore") == start and
                present.get("wait_semaphore") == end, "semaphore or queue identity mismatch")

    jobs_by_state = defaultdict(list)
    for job in jobs.values():
        scope = scopes[job["key"][:3]]
        if job["key"][:2] == geometry and scope["state"]:
            jobs_by_state[scope["state"]].append(job)
    belonging = defaultdict(list)
    for action, row in actions.items():
        if row["visual_change"]:
            belonging[row["state_revision"]].append(action)
    outcomes = {}
    verified_retries = set()
    for action, row in actions.items():
        state = row["state_revision"]
        if not row["visual_change"]:
            outcomes[str(action)] = ["no_visual_change", None]
            continue
        matching = [job for job in jobs_by_state[state] if scopes[job["key"][:3]]["start"] >
                    actions[belonging[state][-1]]["position"]]
        require(len(matching) == len(jobs_by_state[state]), "state observed before its last action")
        final_action = actions[belonging[state][-1]]
        if all(key in final_action for key in ("center_x", "center_y", "scale")):
            camera = tuple(final_action[key] for key in ("center_x", "center_y", "scale"))
            require(all(scopes[job["key"][:3]].get("camera") == camera for job in matching),
                    "render-visible camera does not match the action state")
        retry = retries.get(action)
        if retry:
            require(len(matching) == 2 and retry[1] is matching[0] and
                    matching[1]["start"] > retry[0] and matching[0]["key"][3] == matching[1]["key"][3]
                    and matching[1].get("feedback", (None, {}))[1].get("outcome") == "presented",
                    "missing exact retry frame")
            outcomes[str(action)] = ["presented_after_retry", matching[1]["key"][-1]]
            verified_retries.add(action)
        elif matching:
            require(len(matching) == 1 and matching[0].get("feedback", (None, {}))[1].get("outcome") == "presented",
                    "competing, unconfirmed or unretired frames")
            require(scopes[matching[0]["key"][:3]]["changed"], "presentation of unchanged state without retry")
            outcomes[str(action)] = ["coalesced" if len(belonging[state]) > 1 else "presented",
                                     matching[0]["key"][-1]]
        else:
            observed = any(scope["state"] == state for scope in scopes.values())
            if any(other > state for other in belonging) and not observed:
                outcomes[str(action)] = ["superseded", None]
            else:
                outcomes[str(action)] = ["unresolved", None]
    require(verified_retries == set(retries), "unassigned retry")
    for job in (job for group in jobs_by_state.values() for job in group):
        require(scopes[job["key"][:3]]["state"] in belonging, "unattributed changed command")
    require(all(outcomes[str(action)][1] == frame for action, frame in scores.items()),
            "scorer selected a frame outside the proven chain")
    if runtime:
        require(len(actions) == workload["warmups"] + workload["measure"] and set(scores) == set(actions),
                "partial timed outcome or unknown score")
        routes = [actions[index].get("route") for index in range(workload["warmups"] + 1, len(actions) + 1)]
        require(all(routes.count(route) == count for route, count in {
            "zoom": workload["zoom"], "pan-key": workload["keyboard_pan"], "pan-scroll": workload["scroll_pan"]
        }.items()), "measured action matrix changed")
    return outcomes


def expect_controls():
    positive = PLAN["positive"]
    original = positive["events"]
    independent = positive["drm"]
    crtc, run = positive["crtc"], positive["run"]
    actual = audit(original, independent, crtc, run)
    require(actual == PLAN["expected"], f"positive differs from independent plan: {actual}")

    def index(rows, kind, **matches):
        return next(i for i, row in enumerate(rows) if row["kind"] == kind and
                    all(row.get(k) == v for k, v in matches.items()))

    def fault(name):
        events, drm = copy.deepcopy(original), copy.deepcopy(independent)
        if name == "multiple-presents-frame44":
            i = index(events, "vulkan", phase="present", target=1, presentation_sequence=2)
            events.insert(i, copy.deepcopy(events[i]))
        elif name == "overlapping-refresh-67":
            i = index(events, "refresh_begin", target=1, refresh=2)
            events.insert(i + 1, dict(events[i], refresh=67))
        elif name == "conflicting-state-70":
            i = index(events, "canvas_state", state_revision=1)
            events.insert(i + 1, dict(events[i], state_revision=70))
        elif name == "duplicate-action":
            i = index(events, "timed_action", action=1)
            events.insert(i, copy.deepcopy(events[i]))
        elif name == "stale-refresh":
            events[index(events, "refresh_begin", target=1, refresh=3)]["refresh"] = 1
        elif name == "foreign-target":
            events[index(events, "timed_action", action=2)]["target"] = 99
        elif name == "semaphore":
            events[index(events, "vulkan", phase="present", target=1, presentation_sequence=2)]["wait_semaphore"] = 99
        elif name == "wrong-clock":
            events[index(events, "feedback", target=1, presentation_sequence=2)]["clock_id_value"] = 0
        elif name == "wrong-crtc":
            drm[1]["crtc"] += 1
        elif name == "clock-delta":
            drm[1]["mono_ns"] += 1001
        elif name == "geometry":
            events[index(events, "geometry")]["width"] = 1366
        elif name == "false-success":
            events[index(events, "feedback", target=1, presentation_sequence=4)]["outcome"] = "presented"
        elif name == "orphan-retry":
            events[index(events, "timed_retry")]["presentation_sequence"] = 42
        elif name == "overflow":
            events = [events[0], *([events[1]] * BOUNDS["records"]), events[-1]]
        elif name == "truncation":
            return decode(json.dumps(events[0]).encode())
        elif name == "missing-frame":
            del events[index(events, "feedback", target=1, presentation_sequence=2)]
        elif name == "foreign-run":
            events[index(events, "timed_action", action=1)]["run"] = "other"
        elif name == "duplicate-drm":
            drm.insert(1, copy.deepcopy(drm[1]))
        elif name == "duplicate-presentation":
            i = index(events, "feedback", target=1, presentation_sequence=2)
            events.insert(i, copy.deepcopy(events[i]))
        elif name == "unexpected-measured-pre-acquire":
            i = index(events, "vulkan", phase="acquire", target=1, presentation_sequence=2)
            zero = ("swapchain_epoch", "swapchain_handle", "image", "acquire_semaphore", "wait_semaphore",
                    "signal_semaphore", "result")
            events.insert(i, dict(events[i], **dict.fromkeys(zero, 0), phase="submit", queue=71))
        elif name == "missing-retry-intent":
            del events[index(events, "timed_retry")]
        else:
            raise RuntimeError(f"unimplemented negative control {name}")
        return audit(events, drm, crtc, run)

    rejected = {}
    for name in PLAN["negative_expected_reject"]:
        try:
            fault(name)
        except Rejected as exc:
            rejected[name] = str(exc)
        else:
            raise Rejected(f"accepted independent negative: {name}")
    return {"positive": actual, "negative_rejections": rejected}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--trace", type=Path)
    parser.add_argument("--drm", type=Path)
    parser.add_argument("--crtc", type=int)
    parser.add_argument("--run")
    options = parser.parse_args()
    if options.self_test:
        disposition = expect_controls()
    elif options.trace and options.drm and options.crtc and options.run:
        with options.trace.open("rb") as client, options.drm.open("rb") as drm:
            disposition = audit(decode(client.read(BOUNDS["bytes"] + 1)),
                                decode(drm.read(BOUNDS["bytes"] + 1)),
                                options.crtc, options.run, runtime=True)
    else:
        parser.error("use --self-test or pass saved --trace, --drm, --crtc and --run")
    print(json.dumps(disposition, indent=2, sort_keys=True))


if __name__ == "__main__":
    try:
        main()
    except Rejected as exc:
        raise SystemExit(f"timed attribution rejected: {exc}")
