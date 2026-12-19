"""Decode closed private motion journals and exit receipts. Never opens a running process."""
import argparse
import datetime
import json
import math
from pathlib import Path
import struct

HEADER = "order tick session node sub run handle generation actor rig controller life frame job thread seq stream start kind site detail address mask call".split()
KINDS = ("unknown jobIn jobOut placement readback write written cacheBefore cacheAfter targetIn targetOut reset step "
         "controllerIn controllerOut bound repair groundIn groundOut solverIn solverOut jointIn jointOut ankle checked "
         "operand move refusal retained cacheDestination").split()
BANKS = "latest cache position foot relocation secondRelocation refusals".split()
CACHE = ("none binding generation selection read parent pose rebind regeneration reselect serial changedFrame "
         "reread changedSource finalBinding write busy blockBinding blockRead blockParent blockLocal").split()
SELECTION = ("none unpublished actor generation expired permission alias partnerSeat physicalSeat moved "
             "physicalActor ownership look pending changing health").split()
EXIT = ("magic pid birth helperPid spawn spawnError started startError quitTick quitCode windowEnded wait "
        "waitError secondWait codeRead code codeError hint hintTick age recent eligible save rename error finished "
        "exitTime armed stage").split()


def utc(t):
    if t:
        return (datetime.datetime(1601, 1, 1, tzinfo=datetime.timezone.utc)
                + datetime.timedelta(microseconds=t // 10)).isoformat()


def local_exit(data, r):
    keys = ("messageTick message windowHooks imports heartbeat freeCommitBytes privateBytes workingSetBytes "
            "gameTick scene encounter down outsidePossible channelReady").split()
    r.update(zip(keys, struct.unpack_from("<14Q", data, 2344)))
    r["scene"] = {1: "menu", 2: "loading", 3: "hub", 4: "encounter", 5: "other"}.get(r["scene"])
    r["down"] = {1: False, 2: True}.get(r["down"])
    r["message"] = {16: "WM_CLOSE", 18: "WM_QUIT", 0xf060: "SC_CLOSE"}.get(r["message"])
    r["selfTermination"], r["exceptions"] = [], []
    for i in range(8):
        values = struct.unpack_from("<9Q128s", data, 2456 + i * 200)
        if not values[0]:
            continue
        row = dict(zip("order code thread tick ageMs pc offset".split(), values))
        row["module"] = values[9].decode("utf-16-le", "replace").split("\0", 1)[0] or None
        if not row["module"]:
            row["offset"] = None
        if i < 2:
            row["api"] = ("ExitProcess", "TerminateProcess")[i]
            r["selfTermination"].append(row)
        else:
            row["label"] = "first chance, unconfirmed"
            if row["code"] == 0xc0000005 and values[7] != 2**64 - 1:
                row.update(access={0: "read", 1: "write", 8: "execute"}.get(values[7], "unknown"),
                           address=values[8])
            r["exceptions"].append(row)
    r["selfTermination"].sort(key=lambda x: x["order"])
    # A process handle reports the result, never the identity of an outside caller.
    if not r["finished"] or not r["channelReady"]:
        reason = "observation incomplete"
    elif r["unhandledCode"] or r["eligible"]:
        reason = "Windows fault or crash exit code"
    elif r["messageTick"]:
        reason = "window close or quit observed"
    elif r["selfTermination"]:
        reason = "self-termination without observed close"
    else:
        reason = "no self-termination seen, outside stop possible"
    r["observations"] = reason


def receipt(data):
    r = dict(zip(EXIT, struct.unpack_from("<29Q", data)))
    version4 = (r["magic"], len(data)) == (0x3454495845524e, 4056)
    if version4 or (r["magic"], len(data)) == (0x3354495845524e, 2344):
        r.update(zip(("unhandledCode", "unhandledOffset", "unhandledImage", "eventError"),
                     struct.unpack_from("<4Q", data, 2312)))
    if version4:
        local_exit(data, r)
    if version4 or (r["magic"], len(data)) in ((0x3254495845524e, 2312), (0x3354495845524e, 2344)):
        r.update(zip(("observedTime", "timeRead", "timeError", "secondWaitError"),
                     struct.unpack_from("<4Q", data, 2280)))
    elif (r["magic"], len(data)) != (0x3154495845524e, 2280):
        raise ValueError("wrong exit receipt format")
    r["destination"] = data[232:2280].decode("utf-16-le").split("\0", 1)[0]
    r["birthUTC"], r["observedUTC"] = utc(r["birth"]), utc(r.get("observedTime"))
    for key in ("wait", "secondWait"):
        r[key + "Status"] = ({0: "signalled", 258: "timeout", 0xffffffff: "failed"}.get(r[key], "other")
                             if r["finished"] else "unconfirmed")
    r["exitCode"] = r["code"] if r["codeRead"] == 1 else None
    # Legacy files could substitute the helper clock. Preserve their raw value only.
    timed = r["finished"] and not r["wait"] and not r["secondWait"] and r.get("timeRead") == 1
    r["exitUTC"] = utc(r["exitTime"]) if timed else None
    return r


def frame(raw, offset):
    names, handle, *pose = struct.unpack_from("<QQ16f", raw, offset * 4)
    parent, local = pose[:8], pose[8:]
    # An identity parent gives the exact world transform. A live parent
    # can move outside this record, so never substitute its cached transform.
    world = local if not handle and parent == [0, 0, 0, 0, 0, 0, 0, 1] else None
    return dict(names=names, parent=handle, reference=parent, local=local, world=world)


def unpack(row):
    r = dict(zip(HEADER, struct.unpack_from("<24Q", row)))
    data = row[192:]
    r["kind"] = kind = KINDS[r["kind"]]
    r["bits"] = struct.unpack("<64I", data)
    def add(name, offset, count):
        if r["mask"] & (1 << offset):
            r[name] = struct.unpack_from("<%df" % count, data, 4 * offset)
    def transform(name, offset):
        if r["mask"] & (1 << offset):
            r[name] = frame(data, offset)
    if kind.startswith("cache"):
        transform("source", 0)
        transform("destination", 20)
        r["branch"] = CACHE[r["detail"] & 255]
        r["selection"] = SELECTION[r["detail"] >> 8 & 255]
        r["outcome"] = r["detail"] >> 32
    elif kind in ("placement", "readback"):
        add("request" if kind == "placement" else "expected", 0, 7 if kind == "placement" else 8)
        transform("body", 8)
    elif kind == "write":
        transform("before", 20)
        if r["detail"] == 0:
            transform("request", 0)
        else:
            add("request", 0, [0, 8, 8, 4, 4, 3, 3][r["detail"]])
    elif kind == "written":
        transform("after", 0)
        add("forwarded", 20, 3)
    elif kind in ("targetIn", "targetOut"):
        add("target", 0, 8)
        transform("bound", 8)
        add("reference", 28, 8)
        add("displacement", 36, 4)
    elif kind == "refusal":
        r["source"] = ["world", "target", "extract"][r["detail"] & 255]
        r["reason"] = ["good", "nonfinite", "distance", "rotation"][r["detail"] >> 8]
        add("request", 0, 8)
        add("hold", 8, 8)
        add("velocity", 16, 4)
        add("displacement", 20, 4)
    elif kind == "reset":
        add("velocity", 0, 4)
        add("displacement", 4, 4)
    elif kind == "step":
        add("raw", 0, 8)
        add("returned", 8, 8)
    elif kind in ("retained", "jointIn", "jointOut", "bound", "repair"):
        add("pose", 0, 8)
    elif kind == "groundIn":
        for name, start, size in (("joint", 0, 8), ("otherJoint", 8, 8), ("offset", 16, 8),
                                  ("plane", 24, 4), ("origin", 28, 4), ("contact", 32, 4),
                                  ("previousState", 36, 8), ("priorJoint", 44, 8)):
            add(name, start, size)
    elif kind == "groundOut":
        add("pose", 0, 8)
        add("contact", 8, 4)
        add("origin", 12, 4)
        add("plane", 16, 4)
    elif kind == "solverIn":
        add("bound", 0, 8)
        add("offset", 16, 4)
        for i in range(min(4, r["detail"])):
            add("pose%d" % i, 25 + 8 * i, 8)
            add("weight%d" % i, 57 + i, 1)
    elif kind == "ankle":
        add("product", 0, 4)
        add("lengthSquared", 4, 1)
        add("requestedRotation", 8, 4)
        add("normalized", 12, 4)
        if "lengthSquared" in r:
            r["length"] = math.sqrt(r["lengthSquared"][0])
    elif kind == "operand":
        add("value", 0, 4)
    return r


def journal(data):
    magic, version, capacity, size = struct.unpack_from("<4Q", data)
    if version not in (1, 2) or (magic, capacity, size) != (0x314b494e52504e, 512, 448) or len(data) != 32 + len(BANKS) * (24 + capacity * size):
        raise ValueError("wrong motion journal format")
    rows, windows = {}, {}
    at = 32
    for bank in BANKS:
        if version == 2 and bank == "secondRelocation":
            bank = "recentMoves"
        cursor, trigger, remaining = struct.unpack_from("<3Q", data, at)
        windows[bank] = dict(cursor=cursor, trigger=trigger, remaining=remaining)
        at += 24
        for _ in range(capacity):
            order, = struct.unpack_from("<Q", data, at)
            if order:
                if order not in rows:
                    rows[order] = dict(unpack(data[at:at+size]), windows=[])
                rows[order]["windows"].append(bank)
            at += size
    return dict(windows=windows, rows=[rows[k] for k in sorted(rows)])


def clean(obj):
    if isinstance(obj, float) and not math.isfinite(obj):
        return str(obj)
    if isinstance(obj, (list, tuple)):
        return [clean(x) for x in obj]
    if isinstance(obj, dict):
        return {k: clean(v) for k, v in obj.items()}
    return obj


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("file", type=Path)
    args = p.parse_args()
    reader = receipt if args.file.name.endswith(".exit.bin") else journal
    print(json.dumps(clean(reader(args.file.read_bytes())), allow_nan=False))
