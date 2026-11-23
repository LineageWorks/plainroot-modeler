#!/usr/bin/env python3
"""Join corrected Modeler samples to a single-window Toolkit and Vulkan trace."""

import argparse
from bisect import bisect_left, bisect_right
import csv
import gzip
from pathlib import Path
import sys
import time


def read_profile(path):
    jobs, completions, feedback = {}, {}, {}
    stages = []
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "rt", encoding="utf-8") as source:
        for line in source:
            if not line.startswith(("plainroot-toolkit-frame event=",
                                    "plainroot-gfx-vulkan-profile event=stage ")):
                continue
            entry = dict(field.split("=", 1) for field in line.split()[1:]
                         if "=" in field)
            event = entry["event"]
            if event == "job-queued" and int(entry["presentation_sequence"]):
                jobs[int(entry["presentation_sequence"])] = entry
            elif event == "render-complete":
                completions[int(entry["presentation_sequence"])] = entry
            elif event == "presentation-received":
                feedback[int(entry["frame_sequence"])] = entry
            elif event == "stage":
                stages.append(entry)
    return jobs, completions, feedback, stages


def presentation_ns(feedback):
    if int(feedback["clock_id"]) != time.CLOCK_MONOTONIC:
        raise ValueError("this trace requires the Linux CLOCK_MONOTONIC presentation clock")
    seconds, nanoseconds = feedback["timestamp"].split(".")
    high, low = map(int, seconds.split(":"))
    return ((high << 32) | low) * 1_000_000_000 + int(nanoseconds)


def output_sequence(feedback):
    high, low = map(int, feedback.get("output_sequence", "0:0").split(":"))
    return (high << 32) | low


def join(samples, profile):
    jobs, completions, feedback, stages = profile
    queue_times = sorted(int(entry["steady_ns"]) for entry in jobs.values())
    stages.sort(key=lambda entry: int(entry["steady_ns"]))
    stage_times = [int(entry["steady_ns"]) for entry in stages]
    previous_presented = None
    previous_output_sequence = 0
    for sample in samples:
        frame = int(sample["frame"])
        action = int(sample["action_ns"])
        queued = int(jobs[frame]["steady_ns"])
        complete = completions[frame]
        frame_feedback = feedback[frame]
        presented = presentation_ns(frame_feedback)
        current_output_sequence = output_sequence(frame_feedback)
        if (frame <= int(sample["frame_watermark"]) or queued < action or
                complete["presented"] != "1" or frame_feedback["outcome"] != "1"):
            raise ValueError(f"frame {frame} does not represent its sampled action")
        latency = (presented - action) / 1e6
        if abs(latency - float(sample["action_to_present_ms"])) > 0.00051:
            raise ValueError(f"frame {frame} has a mismatched presentation timestamp")
        first_job = bisect_left(queue_times, action)
        final_job = bisect_left(queue_times, queued)
        first_stage = bisect_left(stage_times, queued)
        last_stage = bisect_right(stage_times, int(complete["steady_ns"]))
        phases = {entry["stage"]: entry for entry in stages[first_stage:last_stage]}
        present_call = phases["present_call"]
        yield {
            **sample,
            "action_to_first_queue_ms": (queue_times[first_job] - action) / 1e6,
            "action_to_final_queue_ms": (queued - action) / 1e6,
            "intervening_jobs": final_job - first_job,
            "worker_queue_ms": float(complete["worker_queue_ms"]),
            "worker_render_ms": float(complete["render_ms"]),
            "acquire_ms": float(phases["acquire_image"]["elapsed_ms"]),
            "record_ms": float(phases["command_recording"]["elapsed_ms"]),
            "present_call_ms": float(present_call["elapsed_ms"]),
            "post_present_call_ms": (presented - int(present_call["steady_ns"])) / 1e6,
            "output_sequence": current_output_sequence or "",
            "output_intervals_since_previous_sample": (
                current_output_sequence - previous_output_sequence
                if current_output_sequence and previous_output_sequence else ""
            ),
            "action_since_previous_sample_present_ms": (
                (action - previous_presented) / 1e6
                if previous_presented is not None else ""
            ),
            "feedback_after_presentation_ms": (
                (int(frame_feedback["steady_ns"]) - presented) / 1e6
            ),
        }
        previous_presented = presented
        previous_output_sequence = current_output_sequence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("samples", type=Path)
    parser.add_argument("profile", type=Path)
    args = parser.parse_args()
    lines = args.samples.read_text(encoding="utf-8").splitlines()
    if not lines or not lines[-1].startswith("warm_count="):
        parser.error("the sample trace is incomplete")
    try:
        rows = list(join(csv.DictReader(lines[1:-1]), read_profile(args.profile)))
    except (KeyError, ValueError) as error:
        parser.error(f"cannot correlate samples and profile: {error}")
    if not rows:
        parser.error("the sample trace contains no warm samples")
    writer = csv.DictWriter(sys.stdout, fieldnames=rows[0], lineterminator="\n")
    writer.writeheader()
    for row in rows:
        writer.writerow({key: f"{value:.3f}" if isinstance(value, float) else value
                         for key, value in row.items()})


if __name__ == "__main__":
    main()
