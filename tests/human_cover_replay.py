"""Verify the ordinary human cover replays using the archived case tapes."""
import argparse
from collections import Counter
from pathlib import Path
import subprocess
import sys


def verify(executable, tape, output, previous=False):
    with output.with_suffix(".log").open("wb") as log:
        subprocess.run([str(executable), "human-receiver-move", str(tape), str(output)],
                       stdout=log, stderr=subprocess.STDOUT, check=True)
    results = Counter()
    with tape.open() as requests, output.open() as replies:
        for request, reply in zip(requests, replies, strict=True):
            number, sequence, mode, *_ = map(int, request.split())
            index, read_mode, peer, read_sequence = map(int, reply.split())
            if (number, mode) != (index, read_mode):
                raise AssertionError(f"Incorrect case or move mode at case {number}")
            # Stable body, changed control, retained control, and ordinary AI handoff.
            expected = mode in ({0} if previous else {0, 1, 2, 9})
            if (peer, read_sequence) != (int(expected), sequence if expected else 0):
                raise AssertionError(f"Case {number}, mode {mode} submitted sequence {read_sequence}")
            results[mode, bool(peer)] += 1
    if not results:
        raise AssertionError(f"No cases in {tape}")
    return sum(results.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("evidence", type=Path, help="directory containing relocation.input and handoff.input")
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--control", type=Path, help="previous production code compiled with the relocation fixture")
    args = parser.parse_args()
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "release"))
    from guarded_build import idle_job
    job = idle_job()
    for tag, binary, tape, previous in (
        ("control", args.control, "relocation", True),
        ("receiver", args.candidate, "relocation", False),
        ("handoff", args.candidate, "handoff", False),
    ):
        if binary:
            count = verify(binary.resolve(), args.evidence / (tape + ".input"),
                           args.evidence / ("verified-" + tag + ".out"), previous)
            print(f"PASS {count} human {tag} submissions and ownership checks")
    return job


if __name__ == "__main__":
    main()
