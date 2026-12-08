"""Compare the native return from a guest death with the host in a closed paired session."""
import argparse
import json
from pathlib import Path

from holdout_stability import crash, load_launch

FAILURE = ("failed banner", "run failed")
RETURN = ("hideout entry", "statistics page")


def observations(status, encounter):
    matches = []
    for row in status.get("encounterOutcome", {}).get("encounters", []):
        first = {name: value["first"] for name, value in row["events"].items()}
        if first.get("encounter", {}).get("liveSequence") == encounter:
            matches.append((row, first))
    if len(matches) != 1:
        return None
    row, first = matches[0]
    ticks = {name: point["tick"] for name, point in first.items()
             if name in FAILURE + RETURN and point.get("liveSequence") == encounter
             and point.get("scene") == (3 if name in FAILURE else 2)}
    return dict(map=row["map"], journalEncounter=row["sequence"], ticks=ticks,
                playerAtFailure=first.get("run failed", {}).get("physical"))


def compare(session, host_seat, host_pid, guest_seat, guest_pid, encounter):
    host, hs = load_launch(session / host_seat, host_pid)
    guest, gs = load_launch(session / guest_seat, guest_pid)
    result = dict(outcome="unmeasured", encounter=encounter)
    if hs["role"] != "host" or gs["role"] != "guest" or (host.plugin, host.image) != (guest.plugin, guest.image):
        return dict(result, reason="seat roles or binary identities differ")

    def rooms(trace, role):
        return {room for scope, room in trace.rooms.items() if trace.room_roles[scope] == role and room[3] == encounter}

    host_rooms, guest_rooms = rooms(host, 1), rooms(guest, 2)
    if len(host_rooms) != 1 or host_rooms != guest_rooms:
        return dict(result, reason="a unique shared boot pair, run and encounter is required")
    result["room"], = host_rooms
    reference, observed = observations(hs, encounter), observations(gs, encounter)
    result.update(host=reference, guest=observed, guestLaunchCrash=crash(session / guest_seat, guest),
                  guestLifetimePremiseCount=gs.get("remoteMeleeCamera", {}).get("failedRunPartnerSetsSkipped"))
    if not reference or not observed or not reference["map"] or reference["map"] != observed["map"]:
        return dict(result, reason="missing, ambiguous or different native encounter map")
    physical = observed["playerAtFailure"] or {}
    if physical.get("life") != "dead" or physical.get("hp") != 0 or not physical.get("generation"):
        return dict(result, reason="guest physical death at the run failure was not observed")
    expected, actual = reference["ticks"], observed["ticks"]
    if any(name not in expected for name in FAILURE + RETURN) or min(expected[n] for n in RETURN) < max(expected[n] for n in FAILURE):
        return dict(result, reason="host did not supply the post-failure hideout and statistics reference")
    missing = [name for name in FAILURE + RETURN if name not in actual]
    if missing:
        # A WER belongs to a launch. Its saved stack is needed to attribute it to a particular encounter.
        return dict(result, missingGuestEvents=missing, reason="guest native transition is incomplete")
    if min(actual[n] for n in RETURN) < max(actual[n] for n in FAILURE):
        return dict(result, outcome="different", reason="guest return observations preceded the failure")
    if result["guestLaunchCrash"]:
        return dict(result, returnMilestonesMatched=True, reason="guest returned; the launch WER needs encounter attribution")
    return dict(result, outcome="matched", reason="both seats reached the hideout and statistics after the failure")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path)
    parser.add_argument("--host-pid", required=True, type=int)
    parser.add_argument("--guest-pid", required=True, type=int)
    parser.add_argument("--host-seat", default="LAN")
    parser.add_argument("--guest-seat", default="PC1")
    parser.add_argument("--encounter", required=True, type=int)
    args = parser.parse_args()
    print(json.dumps(compare(args.session, args.host_seat, args.host_pid, args.guest_seat, args.guest_pid,
                             args.encounter), indent=2))
