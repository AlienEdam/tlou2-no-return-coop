"""Read the two closed human-melee journals against their original drawn-rig scorecard."""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict
from math import acos, degrees, dist, isfinite, sqrt
from pathlib import Path
import tempfile

from human_melee_actions import launches, save
from human_melee_motion import measure

CLASSES = ("P1 attacks human", "human attacks P1", "P2 attacks human", "human attacks P2")
DROPS = ("action capacity", "writer capacity", "contended", "watch capacity", "frame capacity", "binding lost")
ACTION, WRITER, ENTRY = 1, 2, 4
MAX_US = (1 << 64) - 1
POSITION_M, ANGLE_DEG = .15, 8.


def identity(row):
    player = 1 if bool(row["host"]) == (row["seat"] == 0) else 2
    return CLASSES[2 * (player - 1) + row["playerRole"]]


def pose(value):
    return (isinstance(value, (list, tuple)) and len(value) == 7 and all(isfinite(x) for x in value)
            and abs(sum(x*x for x in value[3:]) - 1) < .02)


def product(a, b):
    x, y, z, w = a
    i, j, k, r = b
    return (w*i+x*r+y*k-z*j, w*j+y*r+z*i-x*k, w*k+z*r+x*j-y*i, w*r-x*i-y*j-z*k)


def unit(q):
    n = sqrt(sum(v*v for v in q))
    return tuple(v/n for v in q)


def relative(anchor, point):
    x, y, z, w = unit(anchor[3:])
    inverse = (-x, -y, -z, w)
    delta = tuple(a-b for a, b in zip(point[:3], anchor[:3]))
    xyz = product(product(inverse, (*delta, 0)), (x,y,z,w))[:3]
    return (*xyz, *product(inverse, unit(point[3:])))


def close(a, b):
    if not pose(a) or not pose(b):
        return False
    dot = abs(sum(x*y for x, y in zip(unit(a[3:]), unit(b[3:]))))
    return dist(a[:3], b[:3]) <= POSITION_M and degrees(2*acos(min(1., dot))) <= ANGLE_DEG


def store_key(c):
    return (tuple(c["binding"]), tuple(c["segment"]), c["generation"], c["beginUs"], c["endUs"],
            c["firstFrame"], c["lastFrame"], c["matrix"], c["site"], c["callerRva"], c["submittedInWorld"],
            *(tuple(c[k]) if c[k] is not None else None for k in ("before", "after", "submitted", "otherAtEntry")))


class Evidence:
    def __init__(self):
        self.events = defaultdict(list)
        self.drops = defaultdict(Counter)
        self.losses = defaultdict(list)
        self.batches = Counter()
        self.steps, self.corpses = [], []

    def losses_for(self, seat, mask, life, first, last, call=0, action_class=None):
        # Calls are local to one launch. Without a call, compare that seat's clock.
        for loss in self.losses[seat]:
            if not loss["scope"] & mask or (loss["life"] and loss["life"] != life):
                continue
            if mask == ACTION and action_class is not None and loss["actionClass"] not in (-1,action_class):
                continue
            if mask == ACTION and loss["call"] and call:
                if loss["call"] <= call <= loss["lastCall"] and (loss["call"] == loss["lastCall"] or
                        loss["firstUs"] <= last and first <= loss["lastUs"]):
                    yield loss
            elif loss["firstUs"] <= last and first <= loss["lastUs"]:
                yield loss

    def read_losses(self, ext, seat):
        counts = ext["drops"]
        if len(counts) != len(DROPS) or any(type(n) is not int or n < 0 for n in counts):
            raise ValueError("invalid human loss counts")
        if ext["v"] == 1:
            # The original schema gives no loss timestamp. Its records can predate the drain.
            rows = [[i, ACTION | WRITER, 0, MAX_US, None, 0, -1, n] for i,n in enumerate(counts) if n]
        elif ext["v"] == 2:
            rows = ext["losses"]
        else:
            raise ValueError("unknown human trace schema")
        counted = [0] * len(DROPS)
        for row in rows:
            if len(row) not in (8,9):
                raise ValueError("invalid human loss fields")
            cause, scope, first, last, life, call, cls, count = row[:8]
            last_call = row[8] if len(row)==9 else call
            if (any(type(v) is not int for v in (cause,scope,first,last,call,last_call,cls,count)) or not 0 <= cause < len(DROPS) or scope not in (ACTION, WRITER, ACTION|WRITER, ACTION|ENTRY, ACTION|WRITER|ENTRY)
                    or not 0 <= first <= last <= MAX_US or not -1 <= cls < len(CLASSES) or count <= 0 or not 0 <= call <= last_call <= MAX_US or (not call and last_call)):
                raise ValueError("invalid scoped human loss")
            if life is not None and (len(life)!=8 or any(type(v) is not int or v<0 for v in life) or not all(life[:5]+life[6:])):
                raise ValueError("invalid loss life")
            counted[cause] += count
            self.losses[seat].append(dict(cause=DROPS[cause], scope=scope, firstUs=first, lastUs=last,
                                          life=tuple(life) if life else None, call=call, lastCall=last_call, actionClass=cls, count=count))
        if counted != counts:
            raise ValueError("loss ledger differs from the recorder counters")
        self.drops[seat].update(dict(zip(DROPS, counts)))

    def batch(self, batch, source, host, writers, lives):
        ext = batch.get("humanMeleeTrace")
        if ext is None:
            return
        seat = source[0]
        self.read_losses(ext, seat)
        self.batches[seat] += 1
        for row in ext["events"]:
            life = tuple(row["life"])
            if (len(life) != 8 or not all(life[:5]+life[6:]) or bool(row["host"]) != host or
                    row["seat"] not in (0,1) or row["playerRole"] not in (0,1) or row["us"] <= 0):
                raise ValueError("invalid human trace life, seat or timestamp")
            # Preserve out-of-scorecard actions. They cannot establish measured separation.
            self.events[seat, life].append(row)
        for s in ext["stores"]:
            life, body, handle, gen, rig, model, seg, first, last, lo, hi, site, caller, matrix, world, a, b, submitted, other, *origin = s
            key = tuple(life)
            if key not in lives:
                continue
            c = dict(binding=(body,handle,rig,model), generation=gen, segment=(*source,seg), firstFrame=first,
                     lastFrame=last, beginUs=lo, endUs=hi, site=site, callerRva=caller, matrix=bool(matrix),
                     submittedInWorld=bool(world), before=a, after=b, submitted=submitted, otherAtEntry=other,
                     navigationResult=None)
            c["origin"] = origin[0] if origin else "unknown"
            c["reserved"] = True
            writers[key].append(c)

    @staticmethod
    def distinct_stores(calls):
        regular=[c for c in calls if not c.get("reserved")]
        remaining=defaultdict(list)
        for row in regular:remaining[store_key(row)].append(row)
        for c in calls:
            if c.get("reserved"):
                key=store_key(c)
                if remaining[key]:remaining[key].pop().update(origin=c["origin"],protected=True)
                else:
                    c["protected"]=True
                    regular.append(c)
        return regular

    def motion(self, seat, life, local, peer, fit, steps, corpses):
        for s in steps:
            self.steps.append(dict(seat=seat, life=life, **s))
        landmarks=[dict(kind=e["event"],frame=e["frame"],us=e["us"],position=e["locator"][:3],call=e["call"])
                   for e in self.events.get((seat,life),()) if e["event"] in ("lastLive","firstDead","deadStep") and e["locator"]]
        self.corpses.append(dict(seat=seat, life=life, nativeLandmarks=landmarks, **corpses))
        for e in self.events.get((seat, life), ()):
            if not e["call"] or e["event"] not in ("entry","contact","release") or not fit:
                continue
            role = e["roles"][1-e["playerRole"]]
            i = bisect_left(local.times, e["us"])
            nearest = local.rows[max(0,i-1):i+1]
            if not nearest or not all(d.gen == role[3] and d.binding[:2] == (role[0],role[2]) for d in nearest):
                continue
            segment = nearest[0].segment
            if any(d.segment != segment for d in nearest):
                continue
            space = local.at(e["us"],0,segment)
            remote_time = fit.host_time(e["us"],segment)
            other = peer.at(*remote_time) if remote_time else None
            if space and other:
                e["drawnGapM"] = dist(space[0],other[0])


def roles_at(row):
    return [dict(body=r[0], entity=r[1], handle=r[2], generation=r[3], controller=r[4], allocation=r[5],
                 allocationGeneration=r[6], move=r[7], clip=r[8], ordered=bool(r[9]), resource=r[10], pose=r[11],rig=r[12],model=r[13])
            for r in row["roles"]]


def summarize(seat, events):
    entries = [e for e in events if e["event"] == "entry"]
    first = (entries or sorted(events,key=lambda e:e["us"]))[0]
    returns = [e for e in events if e["event"] == "return"]
    result = (returns or [first])[0]
    life = tuple(first["life"])
    player = first["playerRole"]
    roles = roles_at(result)
    issues = []
    if len(entries) != 1 or len(returns) != 1:
        issues.append("missing or ambiguous selected entry/stock return")
    alloc, gen = result["allocation"], result["generation"]
    if not alloc or not gen:
        issues.append("stock returned no verified allocation")
    valid_bindings = [(r["body"],r["entity"],r["handle"],r["generation"],r["rig"],r["model"]) for r in roles]
    if any(not all(b) for b in valid_bindings) or valid_bindings[0][0] == valid_bindings[1][0]:
        issues.append("invalid ordered bodies")
    if roles[1-player]["entity"] != life[6 if first["host"] else 7]:
        issues.append("human entity differs from this life")
    def bound(e):
        return [(r[0],r[1],r[2],r[3],r[12],r[13]) for r in e["roles"]] == valid_bindings
    def fully_bound(e):
        return (bound(e) and e["allocation"]==alloc and e["generation"]==gen and alloc and gen
                and all(r[4] and r[5:8]==[alloc,gen,first["move"]] and r[8] and r[9] for r in e["roles"]))
    if not fully_bound(result):
        # Only a witnessed joint binding after this exact return can complete a deferred role.
        ends = [e["us"] for e in events if e["event"] in ("release","ended") and e["us"]>=result["us"]]
        later = [e for e in events if e["event"]=="bound" and result["us"]<=e["us"]<=min(ends,default=MAX_US)
                 and fully_bound(e)]
        if later:
            roles=roles_at(min(later,key=lambda e:e["us"]))
    if any(not bound(e) or identity(e)!=identity(first) or e["move"]!=first["move"] for e in events):
        issues.append("roles, generation or move changed within call")
    expected_host=bool(first["host"]) if first["seat"]==0 else not bool(first["host"])
    wires = {(e["wireChannel"],expected_host,*e["wire"]) for e in events if e["event"] == ("signed" if first["seat"]==0 else "return") and
             e.get("wireChannel") in (1,2,3) and bool(e["issuerHost"])==expected_host and
             e["allocation"] == alloc and e["generation"] == gen and e["wire"][0] and e["wire"][1] and e["wire"][3]==first["move"]}
    # A physical allocation can publish a coarse move and several signed phases.
    # Each observer constructor can return for exactly one incoming stage.
    stage_keys = sorted(wires)
    selector=next((e["reason"] for e in events if e["event"]=="selector"),result.get("reason"))
    if not stage_keys or (first["seat"]==1 and len(stage_keys)!=1):
        issues.append(selector or "no unique signed stage")
    start_issues=list(issues)
    offsets, reference = [], None
    for i, r in enumerate(roles):
        if (not r["ordered"] or r["allocation"] != alloc or r["allocationGeneration"] != gen or
                not r["controller"] or r["move"] != first["move"] or not r["clip"]):
            start_issues.append(f"role {i} lacks matching controller, allocation or clip")
            issues.append(start_issues[-1])
        layers = [e for e in events if e["event"]=="clip" and bound(e) and e["actor"]==r["body"] and
                  e["allocation"]==alloc and e["generation"]==gen and e["clip"]==r["clip"] and
                  (e["roles"][i][5:10]==[alloc,gen,r["move"],r["clip"],1] or
                   (len(w:=e.get("beginWitness",[]))==6 and w[0]==i and all(w[1:5]) and w[4]!=0xffffffff and
                    (e["roles"][i][10]!=2 or w[5]) and
                    r["ordered"] and r["allocation"]==alloc and r["allocationGeneration"]==gen)) and
                  e["reason"]=="stock animation begin returned"]
        if not layers:
            start_issues.append(f"role {i} stock animation begin unobserved")
            issues.append(start_issues[-1])
        r["resource"] = max((e["roles"][i][10] for e in layers),default=0)
        if r["resource"] != 2:
            issues.append(f"role {i} " + ("stock lookup failed for body" if r["resource"]==1 else "resource unobserved"))
        channels = [e for e in events if e["event"]=="alignment" and bound(e) and e["actor"]==r["entity"] and
                    e["clip"]==r["clip"] and e["phase"]==0 and e["roles"][i][5:10]==[alloc,gen,r["move"],r["clip"],1]
                    and pose(e["locator"]) and pose(e["reference"])]
        draws = [e for e in events if e["event"]=="firstDraw" and bound(e) and e["actor"]==r["body"] and
                 e["allocation"]==alloc and e["generation"]==gen and e["reason"]!="draw rotation unavailable" and pose(e["locator"])]
        if not channels or not draws:
            issues.append(f"role {i} lacks authored alignment or first completed draw")
            offsets.append(None)
            continue
        anchor, target = channels[0]["reference"], channels[0]["locator"]
        # The original descriptor reference and both stock channel inputs must agree.
        if not close(first.get("reference"),anchor) or (reference is not None and not close(reference,anchor)):
            issues.append("the two stock roles do not share the selected reference")
        reference = anchor
        if any(not close(e["locator"],target) or not close(e["reference"],anchor) for e in channels):
            issues.append(f"role {i} has ambiguous channel results")
        if not close(target, first["roles"][i][11]) or not close(target,draws[0]["locator"]):
            issues.append(f"role {i} entry or drawn pose misses the authored frame")
        offsets.append(relative(anchor,target))
    phases=("entry","contact","release")
    event_poses={name:[[r[11] for r in e["roles"]] for e in events if e["event"]==name] for name in phases}
    spacing={name:[dist(a[:3],b[:3]) if pose(a) and pose(b) else None for a,b in rows] for name,rows in event_poses.items()}
    gaps = {name:[e.get("drawnGapM") for e in events if e["event"]==name] for name in phases}
    issued=[dict(channel=e["wireChannel"],issuerHost=bool(e["issuerHost"]),stage=e["wire"]) for e in events if e["event"]=="signed" and e["wire"][1]]
    endings = [dict(us=e["us"], reason=e["reason"]) for e in events if e["event"]=="ended"]
    closed = bool(endings or any((e["event"]=="release" and all(r[5]!=alloc for r in e["roles"])) or
                                 (e["event"]=="return" and not e["allocation"]) for e in events))
    return dict(endings=endings, closed=closed, seat=seat, physical=first["seat"]==0, host=bool(first["host"]), actionClass=identity(first),
                call=first["call"], life=life, move=first["move"], route=first["route"], roles=roles, stageKeys=stage_keys,
                allocation=alloc, generation=gen, reference=reference, offsets=offsets, issues=issues, startIssues=start_issues, gapsM=gaps,
                fromUs=first["us"], untilUs=max((e["us"] for e in events if e["event"] not in ("lastLive","firstDead","deadStep")),default=first["us"]), selector=None if issued else selector or None, issuedStages=issued, localPairM=spacing, eventPoses=event_poses, playerRole=player)


def assess(data, totals, statuses):
    actions = []
    for (seat,_), rows in data.events.items():
        calls = defaultdict(list)
        for e in rows:
            if e["call"]:
                calls[e["call"]].append(e)
        actions.extend(summarize(seat,events) for events in calls.values())
    observed = {(a["seat"],a["call"]) for a in actions}
    for a in actions:
        losses = list(data.losses_for(a["seat"], ACTION, a["life"], a["fromUs"], a["untilUs"] if a["closed"] else MAX_US, a["call"], CLASSES.index(a["actionClass"])))
        a["losses"] = losses
        if losses:
            reason = "action evidence lost: " + ", ".join(sorted({loss["cause"] for loss in losses}))
            a["startIssues"].append(reason)
            a["issues"].append(reason)
    summaries = {}
    for cls, name in enumerate(CLASSES):
        cases = [a for a in actions if a["actionClass"]==name]
        physical = [a for a in cases if a["physical"]]
        observers = [a for a in cases if not a["physical"]]
        results, matched = [], set()
        role = "host" if "P1" in name else "guest"
        owner = next(s for s,status in statuses.items() if status["role"]==role)
        for a in physical:
            candidates = [o for o in observers if o["seat"]!=a["seat"] and o["life"]==a["life"]
                          and len(o["stageKeys"])==1 and o["stageKeys"][0] in a["stageKeys"]]
            b = candidates[0] if len(candidates)==1 else None
            if b is not None and sum(p["life"]==a["life"] and b["stageKeys"][0] in p["stageKeys"] for p in physical)!=1:
                b = None
            reasons = list(a["issues"])
            start_reasons=list(a["startIssues"])
            if a["seat"]!=owner:
                start_reasons.append("unexpected physical owner");reasons.append(start_reasons[-1])
            if b is None:
                start_reasons.append("no unique observer return for the full signed stage and life")
                reasons.append(start_reasons[-1])
            else:
                matched.add((b["seat"],b["call"]))
                reasons += b["issues"]
                start_reasons += b["startIssues"]
                for i,(x,y) in enumerate(zip(a["roles"],b["roles"])):
                    if (x["move"],x["clip"])!=(y["move"],y["clip"]):
                        start_reasons.append(f"role {i} differs across seats")
                        reasons.append(start_reasons[-1])
                    if not close(a["offsets"][i],b["offsets"][i]):
                        reasons.append(f"role {i} authored offsets disagree")
                if not close(a["reference"],b["reference"]):
                    reasons.append("owner and observer reference frames disagree")
            landmark_gap={}
            if b is not None:
                for phase,rows in a["eventPoses"].items():
                    other=b["eventPoses"][phase]
                    if len(rows)==len(other)==1:
                        i=1-a["playerRole"];x,y=rows[0][i],other[0][i]
                        landmark_gap[phase]=dist(x[:3],y[:3]) if pose(x) and pose(y) else None
            results.append(dict(ownerAction=a, observerAction=b, matchedStage=b["stageKeys"][0] if b else None, sameStageHumanM=landmark_gap, decision="would-refuse" if reasons else "would-place",
                                reasons=list(dict.fromkeys(reasons)), startRefusals=list(dict.fromkeys(start_reasons))))
        extra = [b for b in observers if (b["seat"],b["call"]) not in matched]
        missing = [loss for seat, losses in data.losses.items() for loss in losses
                   if loss["scope"] & ENTRY and loss["actionClass"] == cls and (loss["lastCall"]!=loss["call"] or (seat,loss["call"]) not in observed)]
        complete = bool(results) and not extra and not missing and all(not r["startRefusals"] for r in results)
        summaries[name]=dict(owner=owner, selections=len(cases), physicalActions=len(physical), observingSelections=len(observers),
                             complete=complete, actions=results, unmatchedObserver=extra, lostSelections=missing)
    guest, = [s for s,status in statuses.items() if status["role"]=="guest"]
    debit = 0.
    steps = [dict(s) for s in data.steps]
    for step in steps:
        losses = list(data.losses_for(step["seat"], WRITER, step["life"], step["previousUs"], step["us"]))
        if losses:
            if step["proved"] and step["seat"]==guest:
                debit += step["overMs"]
            step.update(proved=False, ordered=False, writer="uncovered: " + ", ".join(sorted({loss["cause"] for loss in losses})))
        tagged = [a for a in actions if a["seat"]==step["seat"] and a["life"]==step["life"] and a["move"]==step["move"]
                  and a["fromUs"]<=step["us"]<=a["untilUs"] and
                  any(r["body"]==step["binding"][0] and r["generation"]==step["generation"] for r in a["roles"])]
        step["class"] = tagged[0]["actionClass"] if len(tagged)==1 else "unassigned"
        step["call"] = tagged[0]["call"] if len(tagged)==1 else None
    denom=totals.get("meleeOver2Ms",0)
    proven=totals.get("strictMs",0)+totals.get("additionalOrderedMs",0)
    proven=max(0.,proven-debit)
    coverage=proven/denom if denom else None
    both_seats=all(data.batches[s] for s in statuses)
    passed=bool(both_seats and coverage is not None and coverage>=.8 and any(c["complete"] for c in summaries.values()))
    return dict(gate="PASS" if passed else "FAIL", provedWriterMs=proven, over2Ms=denom, coverage=coverage,
                traceBatches=dict(data.batches), drops=dict(data.drops), classes=summaries, writerSteps=steps, corpses=data.corpses, lossIntervals=dict(data.losses), writerLossMs=debit)


def display(result):
    pct=result["coverage"]
    print(f"r365 gate {result['gate']} | proved writer {result['provedWriterMs']:.3f}/{result['over2Ms']:.3f} ms | "
          + (f"{pct:.1%}" if pct is not None else "coverage unavailable"))
    print("Trace batches",result["traceBatches"],"drops",dict(result["drops"]))
    if result["writerLossMs"]:
        print(f"Writer evidence losses left {result['writerLossMs']:.3f} measured ms uncovered.")
    if not result["traceBatches"]:
        print("Selected launches predate the trace or had it disabled. Per-class native evidence is unavailable.")
    for name,c in result["classes"].items():
        print(f"{name}: physical owner {c['owner']}; {c['physicalActions']} physical, {c['observingSelections']} observer; complete={c['complete']}")
        def row(a):
            bodies = " / ".join(f"{i}: body {r['body']} entity {r['entity']} generation {r['generation']} "
                               f"move {r['move']} clip {r['clip']} resource {('unknown','failed','drawable')[r['resource']]}"
                               for i,r in enumerate(a["roles"]))
            print(f"  {a['seat']} #{a['call']} {a['route']} {bodies}; stock allocation {a['allocation']}:{a['generation']}; "
                  f"clock-matched human gap m {a['gapsM']}; local player/human spacing m {a['localPairM']}; "
                  f"issued {a['issuedStages']}; selector {a['selector']}")
            for ending in a["endings"]:
                print(f"    Stock ending at {ending['us']} us: {ending['reason']}")
        for case in c["actions"]:
            row(case["ownerAction"])
            if case["observerAction"]: row(case["observerAction"])
            print(" ",case["decision"],", ".join(case["reasons"]),"matched stage",case["matchedStage"],
                  "same-stage human separation m",case["sameStageHumanM"])
        for b in c["unmatchedObserver"]:
            row(b)
            print("  would-refuse: unmatched observing-seat selection")
        for loss in c["lostSelections"]:
            print("  missing selection",loss)
    for step in result["writerSteps"]:
        print(f"{step['class']} {step['seat']} {step['life']} frame {step['frame']} gap {step['separationM']:.3f} m "
              f"over {step['overMs']:.3f} ms {step['writer']} proved={step['proved']}")
    for c in result["corpses"]:
        print(f"{c['seat']} {c['life']} corpse: last both live {c.get('lastBothAlive')}, first both dead {c.get('firstBothDead')}, "
              f"later steps {c.get('laterLocalStepsOver1m',[])}; native landmarks {c['nativeLandmarks']}")


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ("archive","score","scratch"):p.add_argument("--"+arg,required=True,type=Path)
    p.add_argument("--out",type=Path)
    opts=p.parse_args()
    statuses,baseline=launches(opts.archive,opts.score)
    evidence=Evidence()
    with tempfile.TemporaryDirectory(dir=opts.scratch) as folder:
        measured=measure(opts.archive,statuses,baseline,Path(folder),evidence)
    result=assess(evidence,measured["guestTotals"],statuses)
    result["motionSHA256"]=measured["inputs"]
    if opts.out: save(opts.out,result)
    display(result)


if __name__=="__main__":
    main()
