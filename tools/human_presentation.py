"""Completed human jobs, physical writers and cover on the two independently collected seats."""
from bisect import bisect_left, bisect_right
from collections import Counter
from math import cos, dist, isfinite, radians, sin
from statistics import median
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


def cover_state(draw):
    if not draw.alive or not draw.drawn() or not draw.human_state:
        return None
    tick, _, _, flags, _ = draw.human_state
    if not tick:
        return None
    if flags & 4:
        return True
    return False if not flags & 32 else None


def paired_cover(guest, hosts, times, clock):
    if not guest.drawn():
        return None
    timing = clock.host_time(guest.us, guest.segment) if clock else None
    if not timing:
        return None
    center, error, period = timing
    lo, hi = bisect_right(times, center-error)-1, bisect_left(times, center+error)
    if lo < 0 or hi >= len(hosts):
        return None
    bracket = hosts[lo:hi+1]
    if any(d.segment != period or not all(d.binding) for d in bracket):
        return None
    if any(a.gen != b.gen or a.binding != b.binding or b.frame != a.frame+1
           or not 0 < b.us-a.us <= motion.MAX_DRAW_US for a,b in zip(bracket,bracket[1:])):
        return None
    states = {cover_state(d) for d in bracket}
    if states != {True}:
        return None if states != {False} else ("out", bracket)
    return "in", bracket


def local_torso(draw):
    if not draw.drawn() or draw.yaw is None or not isfinite(draw.yaw):
        return None
    observed = draw.presentation or {}
    positions = [observed.get(name) for name in ("pelvisWorld", "neckWorld")]
    if any(p is None or len(p) != 3 or not all(isfinite(x) for x in p) for p in positions):
        return None
    yaw = radians(draw.yaw)
    result = []
    for position in positions:
        x, y, z = (a - b for a, b in zip(position, draw.rig))
        result.append((cos(yaw)*x - sin(yaw)*z, y, sin(yaw)*x + cos(yaw)*z))
    return result


def cover_posture(guest, bracket, center):
    """Compare root-relative joints at the fitted display time inside a stable cover bracket."""
    guest_pose = local_torso(guest)
    hosts = [local_torso(d) for d in bracket]
    if guest_pose is None or any(p is None for p in hosts):
        return None
    if any(dist(a.rig, b.rig) > 1 for a, b in zip(bracket, bracket[1:])):
        return None
    index = bisect_left([d.us for d in bracket], center)
    if index == len(bracket) or center < bracket[0].us:
        return None
    target = hosts[index]
    if bracket[index].us != center:
        a, b = bracket[index-1:index+1]
        t = (center - a.us) / (b.us - a.us)
        target = [tuple(x + t*(y-x) for x, y in zip(before, after))
                  for before, after in zip(hosts[index-1], target)]
    return max(dist(a, b) for a, b in zip(guest_pose, target)), guest_pose[1][1] - target[1][1]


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
        stance, cover_jobs, anchor_reads, signed_stances = Counter(), Counter(), Counter(), Counter()
        posture = []
        posture_reported = False
        for side, draws in streams.items():
            label = "host" if side else "guest"
            for d in draws:
                p = d.presentation or {};a = p.get("animation", {})
                outcome = a.get("outcome", "unavailable") if d.drawn() else "unavailable"
                outcomes[label][outcome] += 1
                ownership[label, d.owner, bool(a.get("fallback"))] += 1
                for reason in a.get("fallbacks",()):fallbacks[label,reason]+=1
                writers[label, p.get("bodyWriter","unavailable"), p.get("visualWriter","unavailable")] += 1
                if p.get("coverAnchorRead"):
                    anchor_reads[f"{label}: {p['coverAnchorRead']}"] += 1
                if not side and p.get("hostStanceSequence"):
                    signed_stances[{1:"protected",2:"free",3:"cover"}.get(p.get("hostStance"),"unknown")] += 1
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
                peer = paired_cover(d, host_rows, times, clock)
                own = cover_state(d)
                if peer is None:
                    stance["host unavailable or transitioning"] += 1
                    continue
                host_state, bracket = peer
                local_state = "unknown" if own is None else "in" if own else "out"
                stance[f"host {host_state}, guest {local_state}"] += 1
                if host_state != "in":
                    continue
                job_label = decision if a.get("sequence") and a.get("peer") and a.get("completed") and outcome=="unavailable" else outcome
                cover_jobs[job_label] += 1
                if "pelvisWorld" in p:
                    posture_reported = True
                    if p["pelvisWorld"] is not None:
                        center = clock.host_time(d.us, d.segment)[0]
                        measured = cover_posture(d, bracket, center)
                        if measured is not None:
                            posture.append(measured)
                if own is not True:
                    continue
                values = {cover_pair(v.presentation, p) for v in bracket}
                cover[values.pop() if len(values)==1 else "unavailable"] += 1
        rows.append(dict(target=key, evaluated=outcomes, pairedSource=joins, cover=cover, root=roots,
                         largestCorrectedDrawnStepM=max_step, fallbacks=[[*v,n] for v,n in sorted(fallbacks.items())],
                         writers=[[*v,n] for v,n in sorted(writers.items())],
                         owners=[[*v,n] for v,n in sorted(ownership.items())]))
        for field, counts in (("coverStance",stance),("hostCoverGuestJobs",cover_jobs),
                              ("coverAnchorReads",anchor_reads),("signedHostStances",signed_stances)):
            if counts:
                rows[-1][field] = counts
        if posture_reported:
            from replication_scorecard import quantile
            errors, heights = zip(*posture) if posture else ([], [])
            rows[-1]["coverPosture"] = dict(draws=len(posture), comparableCoverDraws=sum(cover_jobs.values()),
                maxJointErrorP90M=quantile(errors, .9), guestMinusHostNeckHeightMedianM=median(heights) if heights else None)
    return dict(occurrences=rows, rootCounters={seat:s.get("enemies",{}).get("humanRoot") for seat,s in statuses.items()})
