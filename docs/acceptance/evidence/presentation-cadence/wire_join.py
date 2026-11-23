"""Compare one window's presentation requests, commits and feedback events."""

from collections import defaultdict
import csv
import gzip
import io
from pathlib import Path
import re
import sys

from presentation_phases import presentation_ns, read_profile


REQUEST = re.compile(
    r"^\[\s*(\d+\.\d+)\] \{Default Queue\} +-> wp_presentation#\d+"
    r"\.feedback\(wl_surface#(\d+), new id wp_presentation_feedback#(\d+)\)"
)
COMMIT = re.compile(
    r"^\[\s*(\d+\.\d+)\] \{[^}]+\} +-> wl_surface#(\d+)\.commit\(\)"
)
RESULT = re.compile(
    r"^\[\s*(\d+\.\d+)\] \{Default Queue\} wp_presentation_feedback#(\d+)"
    r"\.(presented|discarded)\(([^)]*)\)"
)


def completed_commits(path):
    requests = {}
    pending = defaultdict(list)
    presented = {}
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "rt", encoding="utf-8") as file:
        for line in file:
            if match := REQUEST.match(line):
                time_ms, surface, feedback = match.groups()
                assert feedback not in requests
                requests[feedback] = (float(time_ms), None)
                pending[surface].append(feedback)
            elif match := COMMIT.match(line):
                time_ms, surface = match.groups()
                for feedback in pending.pop(surface, []):
                    requested, _ = requests[feedback]
                    requests[feedback] = (requested, float(time_ms))
            elif match := RESULT.match(line):
                time_ms, feedback, outcome, arguments = match.groups()
                requested, committed = requests.pop(feedback)
                assert committed is not None
                if outcome == "presented":
                    high, low, ns, _, _, _, _ = map(int, arguments.split(", "))
                    timestamp = ((high << 32) | low) * 1_000_000_000 + ns
                    assert timestamp not in presented
                    presented[timestamp] = (
                        committed - requested, float(time_ms) - committed
                    )
    return presented


def series(sample_path, log_path, vulkan):
    lines = sample_path.read_text(encoding="utf-8").splitlines()
    assert lines[-1].startswith("warm_count=300 ")
    samples = list(csv.DictReader(io.StringIO("\n".join(lines[1:-1]))))
    assert len(samples) == 300
    wire = completed_commits(log_path)
    toolkit_feedback = read_profile(log_path)[2] if vulkan else None
    for row in samples:
        if vulkan:
            timestamp = presentation_ns(toolkit_feedback[int(row["frame"])])
        else:
            timestamp = int(row["presented_ns"])
        before_commit, after_commit = wire[timestamp]
        yield (
            row["sample"], row["action_to_present_ms"],
            f"{before_commit:.3f}", f"{after_commit:.3f}",
        )


def main():
    samples, log = map(Path, sys.argv[1:])
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow((
        "sample", "action_to_present_ms", "feedback_request_to_commit_ms",
        "commit_to_feedback_dispatch_ms",
    ))
    writer.writerows(series(samples, log, samples.name.startswith("vulkan")))


if __name__ == "__main__":
    main()
