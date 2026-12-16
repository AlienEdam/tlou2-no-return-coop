# SPDX-License-Identifier: GPL-3.0-only
"""Join two NoReturnStandalone.enemy-motion logs for one play. No game access."""
import argparse
from bisect import bisect_right
from collections import defaultdict
from functools import lru_cache
import json
from pathlib import Path
import struct

from enemy_motion import SharedClock

ROLES = ("attacker", "victim")
ROOM = ("hostBoot", "guestBoot", "run", "encounter")
LIFE = ROOM + ("victimSeat", "spawner", "occurrence", "hostId", "guestId")
KEY = LIFE + ("action", "stage", "move")
REQUESTS = {"kill-player", "kill-player-no-anim", "die", "die-no-anim", "melee-killed",
            "primary-zero-request", "primary-readback", "vulnerability-request", "saved-vulnerability-fact"}


def resolver(path):
    """Optional local SID database. Validate every decoded name against its ID."""
    if not path:
        return lambda _: None
    buf = path.read_bytes()
    count, = struct.unpack_from("<Q", buf)
    if not 0 < count < (len(buf) - 8) // 16:
        raise ValueError("invalid symbol table")

    @lru_cache(maxsize=4096)
    def lookup(value):
        lo, hi = 0, count
        while lo < hi:
            mid = (lo + hi) // 2
            key, pos = struct.unpack_from("<QQ", buf, 8 + 16 * mid)
            if key == value:
                if not 8 + 16 * count <= pos < len(buf):
                    return None
                end = buf.find(b"\0", pos, pos + 4096)
                if end < 0:
                    return None
                result = 0xcbf29ce484222325
                for b in buf[pos:end]:
                    result = ((result ^ b) * 0x100000001b3) & 0xffffffffffffffff
                return buf[pos:end].decode() if result == value else None
            if key < value:
                lo = mid + 1
            else:
                hi = mid
        return None
    return lookup


def read(path, host, exchanges):
    rows, losses, masks = [], [], set()
    batch = last = 0
    with path.open("rb") as stream:
        for line in stream:
            if not line.endswith(b"\n"):
                losses.append({"partialTail": True})
                break
            data = json.loads(line)
            if data["batch"] != batch + 1:
                raise ValueError("missing or duplicate motion batch")
            batch += 1
            for *room, sent, at, side, segment in data["clocks"]:
                if bool(side) != host:
                    raise ValueError("clock on wrong side")
                exchanges[tuple(room)][sent][host].append((at, segment))
            trace = data.get("pairedKills")
            if not trace or trace["version"] != 1:
                raise ValueError("missing or unsupported paired kill trace")
            masks.add(trace["hooks"])
            if trace["busy"] or trace["full"]:
                losses.append(dict(batch=batch, busy=trace["busy"], full=trace["full"]))
            for row in trace["rows"]:
                if row["seq"] <= last:
                    raise ValueError("out-of-order trace")
                if row["seq"] != last + 1:
                    losses.append({"sequenceGapBefore": row["seq"]})
                if row["hostBoot"] and bool(row["host"]) != host:
                    raise ValueError("event on wrong side")
                rows.append(row)
                last = row["seq"]
    return rows, dict(batches=batch, losses=losses, hookMasks=sorted(masks))


def key(row):
    # This is a local identity. Only LIFE and signed IDs cross machines.
    identity = ("id", "slot", "body", "generation", "pool", "owner", "instance",
                "allocation", "controller", "clip", "track", "sampler")
    return (tuple(row[k] for k in KEY) + (row["scope"], row["segment"], row.get("interval"),
                                         row.get("visual")) +
            tuple(row[role].get(k) for role in ROLES for k in identity))


def intervals(rows):
    """Map an event to only the uninterrupted playback containing that event."""
    current, assigned = {}, {}
    last = 0
    for row in rows:
        if row["seq"] != last + 1:
            current.clear()
        last = row["seq"]
        seat = row["victimSeat"]
        kind = row["event"]
        if not row["move"] or kind in ("signed", "signed-end"):
            continue
        state = current.get(seat)
        if kind in ("start", "sample", "attacker-tail"):
            roles = ("attacker",) if kind == "attacker-tail" else ROLES
            if not row.get("interval") or not all(
                    row[role].get(k) for role in ROLES
                    for k in ("id", "body", "generation", "slot", "owner", "pool")):
                current.pop(seat, None)
                continue
            if (kind == "start" or not state or state["key"] != key(row)
                    or row["sampleUs"] < state["time"]
                    or any(row[r]["phase"] < state["phases"][r] for r in roles)):
                state = current[seat] = dict(key=key(row), ends={}, signals=[])
            state["time"] = row["sampleUs"]
            state["phases"] = {r: row[r]["phase"] for r in ROLES}
            for role in roles:
                p = row[role]
                if (p["clip"] and p["phase"] == 1 and p.get("track") and p.get("sampler")
                        and ((p["instance"] and p["allocation"]) or row.get("visual"))):
                    state["ends"].setdefault(role, row["sampleUs"])
        if state and state["key"] == key(row):
            assigned[row["seq"]] = state
            if kind in ("die", "die-no-anim", "melee-killed", "kill-player", "kill-player-no-anim"):
                state["signals"].append(dict(event=kind, seq=row["seq"]))
            if kind == "primary-readback" and row["value"] == 0 and row.get("request"):
                state["signals"].append(dict(event="primary HP observed zero", seq=row["seq"]))
            if kind in ("attacker-exit", "visual-end", "lost", "gap"):
                current.pop(seat, None)
        elif kind in REQUESTS and state:
            current.pop(seat, None)
    return assigned


def peer_time(clock, host, us, segment):
    if not clock or len(clock.anchors) < 2:
        return None
    axis = 1 if host else 0
    times = [r[axis] for r in clock.anchors]
    i = bisect_right(times, us)
    if i == len(times) and us == times[-1]:
        i -= 1
    if not 0 < i < len(times):
        return None
    a, b = clock.anchors[i-1:i+1]
    if a[3:] != b[3:] or a[3+int(host)] != segment or b[axis] <= a[axis]:
        return None
    if not host:
        return clock.host_time(us, a[3])
    scale = (b[0]-a[0]) / (b[1]-a[1])
    guest = a[0] + (us-a[1]) * scale
    check = clock.host_time(guest, a[3])
    if check and abs(check[0]-us) < .01:
        return guest, check[1] * scale, a[3]
    return None


def frames(rows):
    # Collapse publications before applying the time window. An early root
    # cannot substitute for the final publication just outside that window.
    final = {}
    for row in rows:
        if row["event"] != "draw" or not row["frame"] or not row["move"]:
            continue
        for role in ROLES:
            if row["subject"] == row[role]["body"]:
                final[(key(row), role, row["frame"])] = row
    result = defaultdict(list)
    for row in final.values():
        result[tuple(row[k] for k in LIFE)].append(row)
    return result


def peer(row, clock, other):
    if not all(row[k] for k in ("hostId", "guestId", "spawner", "move", "segment")):
        return {"unknown": "no mapped pair"}
    converted = peer_time(clock, row["host"], row["us"], row["segment"])
    if converted is None:
        return {"unknown": "no clock bracket"}
    at, err, segment = converted
    out = {"peerUs": round(at), "clockErrorUs": round(err)}
    nearby = [r for r in other.get(tuple(row[k] for k in LIFE), ())
              if r["segment"] == segment and abs(r["us"]-at) + err <= 50000]
    def same_stage(r):
        if r["move"] != row["move"]:
            return False
        if r["action"] and row["action"]:
            return r["action"] == row["action"] and r["stage"] == row["stage"]
        return r["registered"] and row["registered"]
    draws = [r for r in nearby if same_stage(r)]
    if len({key(r) for r in draws}) > 1:
        return dict(out, unknown="ambiguous controller or stage")
    for role in ROLES:
        candidates = [r for r in draws if r["subject"] == r[role]["body"] and r[role]["generation"]]
        if not candidates:
            out[role] = None
            continue
        if len({(r[role]["id"], r[role]["generation"], r[role]["body"]) for r in candidates}) != 1:
            out[role] = {"unknown": "ambiguous generation"}
            continue
        draw = min(candidates, key=lambda r: (abs(r["us"]-at), -r["seq"]))
        out[role] = dict(frame=draw["frame"], offsetUs=round(draw["us"]-at), root=draw["root"],
                         sampleFrame=draw["sampleFrame"], sampleAgeUs=draw["us"]-draw["sampleUs"],
                         playing=draw["playing"], signed=bool(draw["action"] and row["action"]), **draw[role])
    return out


def analyze(host_path, guest_path, symbols=None):
    exchanges = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    h, hi = read(host_path, True, exchanges)
    g, gi = read(guest_path, False, exchanges)
    clocks = {k: SharedClock(v) for k, v in exchanges.items()}
    lookup = resolver(symbols)
    result = dict(host=hi, guest=gi, events=[])
    for rows, other, machine in ((h, frames(g), "host"), (g, frames(h), "guest")):
        assigned = intervals(rows)
        for r in rows:
            if r["event"] in ("sample", "draw", "attacker-tail"):
                continue
            event = dict(r, machine=machine, moveName=lookup(r["move"]), enemyMoveName=lookup(r["enemyMove"]))
            state = assigned.get(r["seq"], {})
            if r["event"] == "struggle-result":
                event["result"] = {4: "escape", 5: "terminal move"}.get(r["extra"], "unknown")
                event["valueName"] = lookup(r["value"]) if r["value"] else None
                event["stockSignals"] = state.get("signals", [])
            if r["event"] in ("successor", "attacker-exit", "visual-end"):
                event["valueName"], event["extraName"] = lookup(r["value"]), lookup(r["extra"])
            event["otherScreen"] = peer(r, clocks.get(tuple(r[k] for k in ROOM)), other)
            for role in ROLES:
                p = r[role]
                end = state.get("ends", {}).get(role)
                event[role] = dict(p, clipName=lookup(p["clip"]), controllerName=lookup(p["controller"]),
                                   observedEndMinusEventMs=None if not end else (end-r["us"])/1000)
            if r["event"] in REQUESTS:
                event["sampleAgeUs"] = None if not r["sampleUs"] else r["us"]-r["sampleUs"]
            result["events"].append(event)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    parser.add_argument("--symbols", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    args.output.write_text(json.dumps(analyze(args.host, args.guest, args.symbols),
                                      allow_nan=False, indent=2) + "\n", encoding="utf8")
