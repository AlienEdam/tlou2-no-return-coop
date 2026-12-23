"""Export the complete recorded call operands for the offline stock rescue VM fixture."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names


def export(session, destination):
    data = json.loads((recording_names.recorded(session / "LAN" / "NoReturnCoop.status.json")).read_bytes())
    rows = []
    for ticket in sorted(data["enemies"]["rescueSearchTickets"]["searches"], key=lambda t: t["ticket"]):
        if not ticket["requestedMove"]:
            continue
        (obs,) = ticket["failedConditions"]
        assert obs["rootMatched"] and obs["lane"] == "worker" and ticket["rated"] == 1
        assert obs["move"] == ticket["requestedMove"] and obs["ratingResult"] == obs["scriptResult"] == 0
        calls = obs["operandCalls"]
        rows.append([ticket["ticket"], ticket["press"], obs["move"], *ticket["actors"][1],
                     obs["line"], obs["scriptResult"], len(calls), *obs["predicateArgs"]])
        for call in calls:
            args = call["args"]
            assert len(args) <= 6 and all(type(v) is int for v in [*args, call["returned"]])
            rows.append([call["pc"], len(args), *args, call["returned"]])
    destination.write_text("".join(" ".join(map(str, row)) + "\n" for row in rows), encoding="ascii")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("closed_session", type=Path)
    parser.add_argument("private_output", type=Path)
    args = parser.parse_args()
    export(args.closed_session, args.private_output)
