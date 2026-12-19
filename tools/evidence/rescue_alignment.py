"""Read two rescue-alignment.v1 recordings. The first argument names seat A."""
import argparse
import bisect
import collections
import json
import math
from pathlib import Path
import struct

ROW = struct.Struct("<10Q2I8f32s64s")
ROLES = ("helper", "victim", "infected", "scene")
WRITERS = ("ordinary locator", "partner return", "network cache", "stock cache",
           "post animation", "post hold", "press placement", "press restore",
           "local intro", "signed intro", "approach", "saved action",
           "script locator", "infected stream", "infected frame",
           "stock local setter", "infected override", "native setter")
FIELDS = "utc tick frame scope grab press sequence clip age detail role flags phase".split()


def read(path):
    with Path(path).open("rb") as f:
        raw = f.read(ROW.size)
        if len(raw) != ROW.size:
            raise ValueError("missing header")
        h = ROW.unpack(raw)
        if h[-2].rstrip(b"\0") != b"alignment-v1":
            raise ValueError("invalid or uncommitted header")
        if (h[6]+1)*ROW.size != f.seek(0, 2):
            raise ValueError("incomplete file or pending final drain")
        f.seek(ROW.size)
        groups = collections.defaultdict(list)
        for _ in range(h[6]):
            values = ROW.unpack(f.read(ROW.size))
            r = dict(zip(FIELDS, values))
            r["event"], r["reason"] = [s.rstrip(b"\0").decode() for s in values[-2:]]
            if r["role"] > 3 or not r["utc"] or not r["press"] or not r["grab"]:
                raise ValueError("invalid row identity")
            if r["flags"] & 1:
                pose = values[13:20]
                if not all(map(math.isfinite, pose)) or not .5 < sum(q*q for q in pose[3:]) < 1.5:
                    raise ValueError("invalid pose")
                r["pose"] = pose
            # Clock values stay integer FILETIME ticks until subtraction.
            groups[r["grab"], r["press"], bool(r["flags"] & 2) == bool(r["flags"] & 4)].append(r)
    return groups, {"lost": h[9], "capped": bool(h[11] & 16), "rows": h[6]}


def offset(a, b):
    # Pair the actual transmission, including retransmission age. Each
    # direction bounds UTC skew by causality. Never equate machine uptimes.
    def delays(src, dst):
        sent = {}
        physical = {}
        for r in src:
            if r["event"] == "owner" and r["detail"]:
                physical[r["detail"]] = r["utc"]
            if r["event"] == "send":
                sent.setdefault((r["sequence"], r["detail"], r["age"]), r["utc"])
        for r in dst:
            if r["event"] == "partner receive" and r["detail"] in physical:
                yield r["utc"]-physical[r["detail"]]
            key = r["sequence"], r["detail"], r["age"]
            if r["event"] == "receive" and r["role"] == 3 and key in sent:
                yield r["utc"]-sent[key]
    ab, ba = list(delays(a, b)), list(delays(b, a))
    if ab and ba and min(ab)+min(ba) >= 0:
        return (min(ab)-min(ba))//2, "two-way", (min(ab)+min(ba))/20000
    return 0, "UTC only", None


def relative(pose, origin):
    x, y, z, w = origin[3:]
    yaw = math.atan2(2*(w*y+x*z), 1-2*(x*x+y*y))
    dx, dy, dz = (v-u for v, u in zip(pose[:3], origin))
    c, s = math.cos(yaw), math.sin(yaw)
    return c*dx-s*dz, dy, s*dx+c*dz


def frames(rows):
    by_frame = {}
    for r in rows:
        if r["event"] == "draw" and "pose" in r:
            by_frame.setdefault(r["frame"], {})[r["role"]] = r
    return [d for d in by_frame.values() if len(d) == 3]


def matched(a, b):
    pairs = {}
    for x, y, rev in ((a, b, False), (b, a, True)):
        times = [p[0]["t"] for p in y]
        for f in x:
            at = f[0]["t"]
            i = bisect.bisect_left(times, at)
            if not y:
                continue
            g = min(y[max(0, i-1):i+1], key=lambda v: abs(v[0]["t"]-at))
            if abs(g[0]["t"]-at) <= 400000:
                u, v = (g, f) if rev else (f, g)
                pairs[u[0]["frame"], v[0]["frame"]] = (u, v)
    return sorted(pairs.values(), key=lambda p: max(p[0][0]["t"], p[1][0]["t"]))


def writer(rows, draw):
    # A request is evidence only if it preceded this display and agrees
    # within 5 mm and about 2 degrees. Preserve competing explanations.
    candidates = {}
    commit = None
    for r in reversed(rows):
        if r["t"] > draw["t"]:
            continue
        if draw["t"]-r["t"] > 800000:
            break
        if r["frame"]+2 < draw["frame"]:
            continue
        if r["role"] != draw["role"] or "pose" not in r:
            continue
        if r["reason"] == "refused" or (r["event"] == "signed intro" and r["reason"] != "accepted"):
            continue
        p, q = r["pose"], draw["pose"]
        if math.dist(p[:3], q[:3]) > .005 or abs(sum(x*y for x, y in zip(p[3:], q[3:]))) < .99984:
            continue
        if r["event"] == "rig commit" and commit is None:
            commit = hex(r["detail"])
        if r["event"] in WRITERS:
            candidates.setdefault(r["event"], r["frame"])
    return {"matches": candidates, "rigCaller": commit}


def starts(rows):
    decisions = [r for r in rows if r["event"] in ("signed intro", "local intro")]
    for r in decisions:
        if r["reason"] == "accepted":
            late = (r["event"] == "signed intro" and r["clip"] != r["detail"]) or r != decisions[0]
            return {"state": "late" if late else "applied", "frame": r["frame"]}
    if decisions or any(r["event"] == "start gate" for r in rows):
        return {"state": "never applied" if any(r["event"] == "receive" and r["detail"] == 7 for r in rows) else "unconfirmed"}
    return {"state": "no attempt observed"}


def analyze(a, b, skew):
    for rows, shift in ((a, 0), (b, skew)):
        for r in rows:
            r["t"] = r["utc"]-shift
    press = [r["t"] for r in a+b if r["event"] == "press"]
    if not press:
        press = [r["t"] for r in a+b if not r["flags"] & 8]
    start = min(press) if press else 0
    for group, other in ((a, b), (b, a)):
        samples = {r["detail"]:r["t"] for r in other if r["event"]=="owner"}
        for r in group:
            if r["event"] == "partner receive" and r["detail"] in samples:
                r["sourceAgeMs"] = (r["t"]-samples[r["detail"]])/10000
    result = {"start": [starts(a), starts(b)], "matched": 0, "relative": {}, "world": {}}
    previous = None
    for x, y in matched(frames(a), frames(b)):
        when = max(x[0]["t"], y[0]["t"])
        if when < start:
            previous = x, y
            continue
        result["matched"] += 1
        for metric, distances in (
            ("relative", [math.dist(relative(x[i]["pose"], x[2]["pose"]), relative(y[i]["pose"], y[2]["pose"])) for i in (0, 1)]),
            ("world", [math.dist(x[i]["pose"][:3], y[i]["pose"][:3]) for i in range(3)])):
            for threshold in (10, 20, 40):
                if threshold in result[metric] or max(distances)*100 <= threshold+1e-4:
                    continue
                role = distances.index(max(distances))
                # Consider both seats and the moving infected origin.
                actors = [(k, i) for k in (0, 1) for i in ([role, 2] if metric == "relative" else [role])]
                evidence = {}
                for k, i in actors:
                    r = (x, y)[k][i]
                    if previous and r["pose"] == previous[k][i]["pose"]:
                        continue
                    evidence["AB"[k]+" "+ROLES[i]] = writer((a, b)[k], r)
                names = [key+" "+name for key, value in evidence.items() for name in value["matches"]]
                result[metric][threshold] = dict(ms=round((when-start)/10000, 3), frames=[x[0]["frame"], y[0]["frame"]],
                    skewMs=round((x[0]["t"]-y[0]["t"])/10000, 3), role=ROLES[role], cm=round(100*max(distances), 2),
                    writer=names[0] if len(names)==1 else " / ".join(names) or "unresolved", evidence=evidence)
        previous = x, y
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--json", type=Path)
    p.add_argument("--timeline", type=Path, help="all rows in shared clock order (JSON Lines)")
    p.add_argument("--offset-ms", type=float, help="known B minus A clock offset")
    args = p.parse_args()
    a, ha = read(args.a)
    b, hb = read(args.b)
    common = a.keys() & b.keys()
    results = {"A": ha, "B": hb, "rescues": []}
    print("A", ha, "B", hb)
    timeline = []
    for key in sorted(a.keys() | b.keys()):
        label = f"grab {key[0]} press {key[1]} victim={'host' if key[2] else 'guest'}"
        if key not in common:
            print(label, "unpaired")
            results["rescues"].append(dict(key=key, error="unpaired"))
            continue
        x, y = a[key], b[key]
        if any(len({r["scope"] for r in group}) != 1 for group in (x, y)) or (x[0]["flags"] ^ y[0]["flags"]) & 4 == 0:
            raise ValueError("duplicate encounter or same seat")
        skew, method, bound = offset(x, y)
        if args.offset_ms is not None:
            skew, method, bound = round(args.offset_ms*10000), "supplied", None
        res = analyze(x, y, skew)
        res.update(key=key, offsetMs=skew/10000, clock=method, uncertaintyMs=bound)
        results["rescues"].append(res)
        print(label, method, "paired frames", res["matched"], "starts", *[r["state"] for r in res["start"]])
        for metric in ("relative", "world"):
            for cm in (10, 20, 40):
                hit = res[metric].get(cm)
                print(f"  {metric:8} >{cm} cm", f"A/B {hit['frames']} {hit['ms']:+.2f} ms {hit['role']} {hit['cm']} cm {hit['writer']}" if hit else "not observed")
        if args.timeline:
            for seat, group in zip("AB", (x, y)):
                timeline.extend(dict(r, seat=seat) for r in group)
    if args.timeline:
        with args.timeline.open("w", encoding="utf8") as out:
            for row in sorted(timeline, key=lambda r: r["t"]):
                print(json.dumps(row), file=out)
    if args.json:
        args.json.write_text(json.dumps(results, indent=2)+"\n", encoding="utf8")


if __name__ == "__main__":
    main()
