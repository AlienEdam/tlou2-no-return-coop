"""Read r739's append-only history. Windows are inclusive, overlapping views.

Use exact call/attachment and spawn IDs locally. Packet numbers, clip IDs, moves
and physical-clock proximity are evidence to inspect, never a cross-PC join by
themselves. Feed each PC's file separately. Do not silently accept a torn tail.
"""
import argparse
import bisect
import json
from pathlib import Path

ANCHORS = {"swing", "physical swing", "host admission", "host wound",
           "measured hit", "debit saved", "debit refused", "impact search", "resolve", "coverage"}


def records(path):
    with Path(path).open("rb") as source:
        header = json.loads(next(source))
        if header.get("schema") != 1 or not header.get("frequency"):
            raise ValueError("unknown history")
        seen, selected = set(), []
        last = None
        for line in source:
            if last and last.get("ending"):
                raise ValueError("data after closing checkpoint")
            row = json.loads(line)
            if isinstance(row, dict):
                if row.get("capped") or row.get("lost") or row.get("incomplete"):
                    raise ValueError("history reports a gap")
                last = row
                continue
            order, tick, counter, thread, group, event, reason, fields, values = row
            if type(order) is not int or order < 1 or order in seen:
                raise ValueError(f"invalid or duplicate history order {order}")
            seen.add(order)
            keys = fields.split()
            if len(keys) != len(values) or len(keys) != len(set(keys)):
                raise ValueError(f"bad field list for {event} at {order}")
            if group in ("sound", "action"):
                selected.append(dict(order=order, tick=tick, qpc=counter, thread=thread,
                                     group=group, event=event, reason=reason, data=dict(zip(keys, values))))
        if not last or last.get("ending") != 1 or last.get("lost") != 0:
            raise ValueError("no closing checkpoint, only a partial session")
        through = last.get("through")
        if type(through) is not int or len(seen) != through or max(seen, default=0) != through:
            raise ValueError("history orders do not cover the closing checkpoint")
    # Check every group before exposing even the first filtered sound window.
    yield from selected


def windows(rows, before=500, after=750):
    """Keep all traffic in both directions, even if its cue or move is zero."""
    timed = sorted(rows, key=lambda r: (r["tick"], r["order"]))
    times = [r["tick"] for r in timed]
    calls = {}
    for row in timed:
        value = row["data"].get("call")
        if value:
            calls.setdefault(value, []).append(row)
    for anchor in timed:
        name, data = anchor["event"], anchor["data"]
        if name not in ANCHORS or (name == "swing" and data["end"]):
            continue
        t = anchor["tick"]
        first = bisect.bisect_left(times, t-before)
        end = bisect.bisect_right(times, t+after)
        items = {r["order"]: r for r in timed[first:end]}
        # A matching call can be outside the time window, including when
        # playback was suspended. Chase explicit IDs, never the nearest cue.
        todo = list(items.values())
        while todo:
            row = todo.pop()
            for field in ("spawn", "attachment"):
                for linked in calls.get(row["data"].get(field), ()):
                    if linked["order"] not in items:
                        items[linked["order"]] = linked
                        todo.append(linked)
        yield {"anchor": anchor["order"], "event": name, "data": data,
               "tick": t, "rows": [items[k] for k in sorted(items)]}


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("file", type=Path)
    cli.add_argument("--before", type=int, default=500)
    cli.add_argument("--after", type=int, default=750)
    cli.add_argument("--order", type=int, help="expand one anchor including its full evidence")
    args = cli.parse_args()
    if min(args.before, args.after) < 0:
        cli.error("window bounds must be non-negative milliseconds")
    for window in windows(records(args.file), args.before, args.after):
        if args.order is None:
            window["rows"] = [r["order"] for r in window["rows"]]
        elif args.order != window["anchor"]:
            continue
        print(json.dumps(window, separators=(",", ":")))
