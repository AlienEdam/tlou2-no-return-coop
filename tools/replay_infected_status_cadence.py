"""Replay a recorded infected hold and the effect of servicing a latest-only sender.

The guest jump and host draw times are recorded. The status checkpoint schedule
and availability of one fresh command per host draw are explicit model inputs.
"""
import argparse
import bisect
import json
import pathlib
import subprocess


def batches(path):
    with path.open(encoding="utf-8-sig") as source:
        for line in source:
            yield json.loads(line)


def guest_window(path, frame, kind, occurrence):
    rows = {}
    for batch in batches(path):
        for record in batch.get("infectedRenderDraws", []):
            draw = batch["draws"][record["draw"]]
            actor = batch["actors"][draw[0]]
            if (frame - 120 <= draw[1] <= frame and
                    (actor[9], actor[5]) == (kind, occurrence)):
                rows[draw[1]] = (actor, draw, record)
    actor, draw, current = rows[frame]
    previous_actor, _, previous = rows[frame - 1]
    assert actor == previous_actor and current["drawn"] and previous["drawn"]
    first = frame - 1
    while first - 1 in rows:
        other, _, record = rows[first - 1]
        if other != actor or record["clock"] != previous["clock"]:
            break
        first -= 1
    return actor, draw, current, previous, draw[2] - rows[first][1][2]


def host_draws(path, guest_actor):
    ticks = []
    for batch in batches(path):
        for draw in batch["draws"]:
            actor = batch["actors"][draw[0]]
            # Boots, room, spawner, occurrence and authoritative host identity.
            if actor[:7] == guest_actor[:7]:
                ticks.append(draw[2])
    return sorted(set(ticks))


def project_stamp(stamp, at):
    wrap = 1 << 32
    return stamp + round((at - stamp) / wrap) * wrap


def replay(exe, folder, start, end, native, step, label):
    # A status field can take longer than the scheduler's 15 ms threshold.
    # C is a potential fresh source, N an ordinary pass, S a safe field boundary.
    events = [(t, "C") for t in [start, *native, end]]
    events.extend([(start, "N"), (end, "N")])
    events.extend((t, "S") for t in range(start + step, end, step))
    events.sort()
    tape = folder / f"{label}.in"
    output = folder / f"{label}.out"
    tape.write_text("".join(f"{t} {event}\n" for t, event in events))
    subprocess.run([exe, "infected-status-cadence", tape, output], check=True)
    rows = [list(map(int, line.split())) for line in output.read_text().splitlines()]
    result = {}
    for column, name in [(1, "unsliced"), (2, "serviced")]:
        values = [row[column] for row in rows]
        advances = [b-a for a, b in zip(values, values[1:]) if b > a]
        result[name] = {"max_source_advance_us": max(advances),
                        "advances_over_100ms": sum(d > 100000 for d in advances)}
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("guest", "host", "exe", "output"):
        parser.add_argument(name, type=pathlib.Path)
    parser.add_argument("--frame", type=int, required=True)
    parser.add_argument("--kind", required=True)
    parser.add_argument("--occurrence", type=int, required=True)
    args = parser.parse_args()
    actor, draw, current, previous, held = guest_window(
        args.guest, args.frame, args.kind, args.occurrence)
    old, new = previous["drawn"], current["drawn"]
    assert new[0] == old[0] + 1, "this replay requires adjacent transmitted lists"
    host = host_draws(args.host, actor)
    assert host, "no matching host life"
    start = project_stamp(old[1], host[len(host)//2])
    end = start + ((new[1] - old[1]) % (1 << 32))
    assert host[0] <= start < end <= host[-1]
    inside = host[bisect.bisect_right(host, start):bisect.bisect_left(host, end)]
    args.output.mkdir(parents=True, exist_ok=True)
    observed = {"frame": draw[1], "actor": [actor[9], actor[5], actor[8]],
                "sequence": [old[0], new[0]], "shown_advance_us": current["clock"]-previous["clock"],
                "source_advance_us": current["sourceClock"]-previous["sourceClock"],
                "source_capture_interval_us": end-start, "held_until_advance_us": held,
                "host_draws_between": len(inside)}
    models = {}
    for label, opportunities, step in [
            ("short_fields", inside, 7000), ("long_fields", inside, 27000),
            ("one_blocking_field", inside, end-start), ("no_new_publication", [], 7000)]:
        models[label] = replay(args.exe, args.output, start, end, opportunities, step, label)
    assert models["short_fields"]["serviced"]["max_source_advance_us"] < end-start
    for control in ("one_blocking_field", "no_new_publication"):
        assert models[control]["serviced"] == models[control]["unsliced"]
    result = {"observed": observed, "conditional_sender_replay": models}
    (args.output/"result.json").write_text(json.dumps(result, indent=2))
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
