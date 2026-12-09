"""Completed human jobs, physical writers and cover on the two independently collected seats."""
from bisect import bisect_left
from collections import Counter
from math import dist
import enemy_motion as motion

OUTCOMES = ("matching", "different", "native-owned", "unresolved required layer", "unavailable")


def reference_layers(guest, host):
    if not host or not guest.get("completed") or not host.get("completed"):
        return "unavailable"
    a, b = guest.get("layers", []), host.get("layers", [])
    if not a or not b or any(l.get("phase") is None for l in [*a, *b]):
        return "unavailable"
    if len(a) != len(b):
        return "different"
    for first, second in zip(a, b):
        if (first["clip"] != second["clip"] or abs(first["phase"]-second["phase"]) > .10
                or abs(first["weight"]-second["weight"]) > .001):
            return "different"
    return "matching"


def cover_pair(host, guest):
    if not host or not guest:
        return "unavailable"
    left, right = host.get("coverEntity"), guest.get("coverEntity")
    if bool(left) != bool(right):
        return "unavailable"
    if left and right and left != right:
        return "different attached entities"
    a, b = host.get("anchorPosition"), guest.get("anchorPosition")
    if a is None or b is None:
        return "unavailable"
    qa, qb = host.get("anchorFacing"), guest.get("anchorFacing")
    if qa is None or qb is None:
        return "unavailable"
    dot = abs(sum(x*y for x, y in zip(qa, qb)))
    return "matching anchor and facing" if dist(a,b) <= .15 and dot >= .99144 else "different anchor or facing"


def score(cap, keys, statuses):
    rows = []
    for key in sorted(keys):
        streams = {side: motion.latest(cap.draws[key][side]) for side in (True, False)}
        if not any(d.presentation for stream in streams.values() for d in stream):
            rows.append(dict(target=key, historicalEvidence="final clip unknown", comparableDraws=0))
            continue
        host_rows = sorted(streams[True], key=lambda d: d.us)
        times = [d.us for d in host_rows]
        sources = {}
        # The capture stamp is authored by the host. A guest packet carrying the
        # same stamp can identify a host draw even when publication followed it.
        for d in host_rows:
            a = (d.presentation or {}).get("animation", {})
            if a.get("completed") and a.get("captureUs") and d.drawn():
                sources.setdefault(a["captureUs"], []).append((d, a))
        clock = motion.SharedClock(cap.clocks[key[:4]]) if all(len(cap.sources[key[:4]][s]) == 1 for s in (True,False)) else None
        outcomes = {label: Counter({name:0 for name in OUTCOMES}) for label in ("host","guest")}
        joins, cover, writers, ownership = Counter(), Counter(), Counter(), Counter()
        roots = Counter(); fallbacks = Counter(); max_step = None
        for side, draws in streams.items():
            label = "host" if side else "guest"
            for d in draws:
                p = d.presentation or {};a = p.get("animation", {})
                outcome = a.get("outcome", "unavailable") if d.drawn() else "unavailable"
                outcomes[label][outcome] += 1
                ownership[label, d.owner, bool(a.get("fallback"))] += 1
                for reason in a.get("fallbacks",()):fallbacks[label,reason]+=1
                writers[label, p.get("bodyWriter","unavailable"), p.get("visualWriter","unavailable")] += 1
                if side or not p:
                    continue
                if p.get("setterMatched") or p.get("matrixMatched") or p.get("drawMatched"):
                    for flag in ("setterMatched","matrixMatched","drawMatched"):
                        roots[flag] += int(bool(p.get(flag)))
                    roots["allThree"] += int(all(p.get(n) for n in ("setterMatched","matrixMatched","drawMatched")))
                    if p.get("drawnStep") is not None:
                        max_step = max(p["drawnStep"],max_step or 0)
                if a.get("sequence") and a.get("peer") and a.get("completed"):
                    def published(stamp, sequence):
                        return [entry for _,entry in sources.get(stamp, []) if entry.get("sequence") in (0,sequence)]
                    matches = published(a.get("captureUs"),a["sequence"])
                    if a.get("afterSequence"):
                        newer = published(a.get("afterCaptureUs"),a["afterSequence"])
                        alpha = a.get("alpha",0)
                        if alpha == 1:
                            matches = newer
                        elif 0 < alpha < 1:
                            # Native snapshot blend fills slot 0 with newer and slot 1 with older.
                            matches = [dict(completed=True,layers=[
                                *(dict(layer,weight=layer["weight"]*alpha) for layer in n["layers"]),
                                *(dict(layer,weight=layer["weight"]*(1-alpha)) for layer in o["layers"])])
                                for n in newer for o in matches if n["layers"] and o["layers"]]
                    results = {reference_layers(a, entry) for entry in matches}
                    decision = results.pop() if len(results)==1 else "unavailable"
                    joins[decision] += 1
                    if outcome=="unavailable" and decision!="unavailable":
                        outcomes[label][outcome]-=1;outcomes[label][decision]+=1
                if not d.human_state or not (d.human_state[3]&4):
                    continue
                fit = clock.host_time(d.us,d.segment) if clock else None
                if not fit:
                    cover["unavailable"] += 1;continue
                t,e,segment = fit
                lo=bisect_left(times,t-e);hi=bisect_left(times,t+e)
                if lo==len(times) or times[lo]>t-e:lo-=1
                if not 0<=lo<=hi<len(times):
                    cover["unavailable"]+=1;continue
                bracket=host_rows[lo:hi+1]
                if (any(v.segment!=segment or not v.drawn() or not v.human_state or not v.human_state[3]&4 for v in bracket)
                    or any(b.frame!=a.frame+1 or b.gen!=a.gen or b.binding!=a.binding or b.us-a.us>motion.MAX_DRAW_US for a,b in zip(bracket,bracket[1:]))):
                    cover["unavailable"]+=1;continue
                values={cover_pair(v.presentation,p) for v in bracket}
                cover[values.pop() if len(values)==1 else "unavailable"]+=1
        rows.append(dict(target=key, evaluated=outcomes, pairedSource=joins, cover=cover, root=roots,
                         largestCorrectedDrawnStepM=max_step, fallbacks=[[*v,n] for v,n in sorted(fallbacks.items())],
                         writers=[[*v,n] for v,n in sorted(writers.items())],
                         owners=[[*v,n] for v,n in sorted(ownership.items())]))
    return dict(occurrences=rows, rootCounters={seat:s.get("enemies",{}).get("humanRoot") for seat,s in statuses.items()})
