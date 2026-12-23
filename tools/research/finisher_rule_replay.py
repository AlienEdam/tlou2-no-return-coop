"""Replay signed owner/copy endings, prior-role holds and measured per-role anchor composition."""
import argparse
import json
import math
from collections import Counter, defaultdict
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

from archive_rows import rows
from finisher_archive import brief_yaw, delta, digest

AGE_MS = 150
RANGE_M, ANGLE_DEG = 0.30, 15
PHASES = "bystanderPairFrames.phaseEvidence.phases.*"


def multiply(a,b):
    x,y,z,w=a; X,Y,Z,W=b
    return [w*X+x*W+y*Z-z*Y, w*Y-x*Z+y*W+z*X, w*Z+x*Y-y*X+z*W, w*W-x*X-y*Y-z*Z]


def unit(q):
    size=math.sqrt(sum(t*t for t in q))
    if size<1e-6:
        raise ValueError("missing rotation")
    return [t/size for t in q]


def conjugate(q):
    return [-q[0],-q[1],-q[2],q[3]]


def rotate(q,v):
    return multiply(multiply(q,[*v,0]),conjugate(q))[:3]


def carry_role(earlier, later, role):
    rotation=multiply(unit(later[3:]),conjugate(unit(earlier[3:])))
    offset=rotate(rotation,[a-b for a,b in zip(role[:3],earlier[:3])])
    return [*[a+b for a,b in zip(later[:3],offset)], *multiply(rotation,unit(role[3:]))]


def error(a,b):
    if not a or not b:
        return None
    m,deg=math.dist(a[:3],b[:3]),delta(brief_yaw(a),brief_yaw(b))
    return dict(m=m,deg=deg,passed=m<=RANGE_M and deg<=ANGLE_DEG)


def compact(c):
    ret={}
    for seat in ("owner","copy"):
        s=c[seat]
        ret[seat]=dict(side=s["side"],file=str(Path(s["source"])/s["side"]/s["file"]),
                       release=s["release"],last=s["phases"][-1])
    ret.update(identity=c["identity"],observer=c["observer"],terminal=c["terminalHealthTicket"],
               actual=c["placement"],anyStart=c["anyStarted"],
               protected=any("physical player" in str(d.get("reason","")) for d in c["decisions"]),
               flip=c["flip"],playerError=error(c["owner"]["release"]["p"],c["copy"]["release"]["p"]),
               victimError=error(c["owner"]["release"]["i"],c["copy"]["release"]["i"]))
    return ret


def points(cases):
    by_file=defaultdict(lambda:defaultdict(list))
    hits=defaultdict(dict)
    for ordinal,c in enumerate(cases):
        for seat in ("owner","copy"):
            side=c[seat]
            if not Path(side["file"]).name.startswith(recording_names.names("NoReturnCoop.status")):
                continue
            by_file[side["file"]][int(c["identity"]["hostId"])].append((ordinal,seat))
    for file, targets in by_file.items():
        for _,record in rows(Path(file),[PHASES]):
            match=targets.get(int(record["hostId"]),[])
            if not match:
                continue
            for moment in ("entry","firstFull","lastBeforeEnd","lastHeld","release","firstRefusal"):
                v=record.get(moment)
                if not isinstance(v,dict) or not v.get("reference") or not v.get("tick"):
                    continue
                for ordinal,seat in match:
                    c=cases[ordinal]
                    side=c[seat]
                    end=side["release"]
                    t=end["tick"]
                    if (not t or not 0<=t-v["tick"]<=AGE_MS or int(record["guestId"])!=int(c["identity"]["guestId"])
                            or int(side["last"]["move"]) not in v.get("moves",[])):
                        continue
                    # The input is available only after its later post-pass measurement.
                    rigs=v.get("postRigs") or [None,None]
                    actual=[(a or {}).get("xyzQuat") for a in rigs]
                    generations=[(a or {}).get("generation") for a in rigs]
                    same_ids=generations==[end["pGeneration"],end["iGeneration"]]
                    post=max([(a or {}).get("postTick",0) for a in rigs]+[v["tick"]])
                    clip=v.get("clips") or []
                    key=(record["action"],record["stage"],v["signedWire"])
                    if seat=="owner":
                        if v.get("writer")!="native owner" or not same_ids or not all(actual):
                            continue
                    elif v.get("anchorEvidence")!="received owner anchor":
                        continue
                    point=dict(key=key,tick=v["tick"],post=post,ref=v["reference"],roles=actual,
                               frame=[(a or {}).get("renderFrame") for a in rigs],clips=clip,
                               phase=v.get("referencePhase",-1),slots=v.get("ownerTrackSlots"),
                               proof=v.get("ownerRoleProof"),writer=v.get("writer"),reason=v.get("reason"))
                    hits[ordinal,seat][key]=point
    return hits


def score(case,owner,copy):
    o,c=case["owner"],case["copy"]; end=o["release"]; prior=o["last"]["draw"]
    r=dict(identity=case["identity"],observer=case["observer"],terminal=case["terminal"],
           observedFlip=case["flip"],observedPlayer=case["playerError"],observedVictim=case["victimError"],
           protected=case["protected"],anyStart=case["anyStart"],placement=case["actual"])
    pt=prior["tick"];t=end["tick"]
    if pt and t and 0<t-pt<=AGE_MS and prior["wire"]!=end["wire"]:
        for role in ("p","i"):
            if (prior[role+"Generation"] and prior[role+"Generation"]==end[role+"Generation"]
                    and prior[role+"Frame"] and end[role+"Frame"] and prior[role+"Frame"]<end[role+"Frame"]):
                r["held"+role.upper()]=error(prior[role],end[role])
    valid=[p for p in owner.values() if p["slots"]==["authored","authored"] and p["proof"]=="ordered controllers"
           and len(p["clips"])==2 and all(p["clips"]) and p["phase"] is not None and p["phase"]>=0]
    r["ownerProof"]=bool(valid)
    r["anyMatchingReference"]=any(p["key"] in copy and copy[p["key"]]["clips"]==p["clips"]
                                  and error(copy[p["key"]]["ref"],p["ref"])["passed"] for p in valid)
    pairs=[]
    for b in valid:
        k=b["key"]
        for a in valid:
            if (a["key"][:2]!=k[:2] or a["key"][2]>=k[2] or a["post"]>=t
                    or any(not f or not last or f>=last for f,last in zip(a["frame"],[end["pFrame"],end["iFrame"]]))
                    or not a["tick"]<b["tick"]<=t or a["clips"]!=b["clips"] or a["phase"]>b["phase"]):
                continue
            pairs.append((b["tick"],a["tick"],a,b))
    r["twoDistinctOwnerFrames"]=bool(pairs)
    # Prefer packets also witnessed by the receiver. Seat clocks are never subtracted.
    delivered=[pair for pair in pairs if pair[3]["key"] in copy and copy[pair[3]["key"]]["clips"]==pair[3]["clips"]
               and error(copy[pair[3]["key"]]["ref"],pair[3]["ref"])["passed"]]
    r["receiverReference"]=bool(delivered)
    if pairs:
        _,_,a,b=max(delivered or pairs,key=lambda pair:pair[:2])
        r["priorWire"],r["anchorWire"],r["sourceAgeMs"]=a["key"][2],b["key"][2],t-a["post"]
        r["phaseChange"]=b["phase"]-a["phase"]
        for role,root in zip(("p","i"),a["roles"]):
            predicted=carry_role(a["ref"],b["ref"],root)
            r["projected"+role.upper()]=error(predicted,end[role])
        if delivered:
            r["receiverWriter"]=copy[b["key"]]["writer"]
    r["disposition"]=("preserve physical fight" if r["protected"] else
                      "hold stream, missing proven role pair or received reference" if not delivered else
                      "reject pair geometry" if not all(r["projected"+s]["passed"] for s in ("P","I")) else
                      "geometry candidate, needs two verified observer draws")
    return r


def frozen_landmarks(path):
    result=[]
    for _,row in rows(path,["rows.*"]):
        if row["family"]!="finisher or execution":
            continue
        for item in row.get("landmarks",[]):
            result.append(dict(archetype=row["archetype"],target=item["target"],issuer=item["issuer"],
                               episode=item["episode"],wire=item["wire"],role=item["role"],window=item["window"],
                               measured=error(item.get("ownerPose"),item.get("observerPose"))))
    return dict(path=str(path),sha256=digest(path),landmarks=result,recordedStartCounts=None)


def main(cohort,out,frozen=None):
    cases=[compact(r) for _,r in rows(cohort,["rows.*"])]
    observations=points(cases)
    results=[score(c,observations[i,"owner"],observations[i,"copy"]) for i,c in enumerate(cases)]
    stats={}
    for seat in ("LAN","PC1","all"):
        bucket=[r for r in results if seat=="all" or r["observer"]==seat]
        s=dict(cases=len(bucket),reportedTerminal=sum(r["terminal"] for r in bucket),
               observedFlips=sum(r["observedFlip"] for r in bucket),dispositions=dict(Counter(r["disposition"] for r in bucket)))
        for name in ("ownerProof","anyMatchingReference","twoDistinctOwnerFrames","receiverReference","protected"):
            s[name]=sum(r[name] for r in bucket)
        for name in ("heldP","heldI","projectedP","projectedI","observedPlayer","observedVictim"):
            valid=[r[name] for r in bucket if r.get(name)]
            s[name]=[sum(x["passed"] for x in valid),len(valid)]
        stats[seat]=s
    missing=[r for _,r in rows(cohort,["exclusions.*"])]
    data=dict(thresholds=[RANGE_M,ANGLE_DEG,AGE_MS],stats=stats,results=results,unscored=missing)
    if frozen:
        data["frozenHost"]=frozen_landmarks(frozen)
    out.write_text(json.dumps(data,separators=(",",":"),allow_nan=False),encoding="utf8")
    print(json.dumps(stats))
    for r in results:
        if r["twoDistinctOwnerFrames"]:print(r["identity"]["episode"],r["observer"],r["disposition"],r.get("projectedP"),r.get("projectedI"))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("cohort",type=Path);p.add_argument("out",type=Path)
    p.add_argument("--frozen-host",type=Path)
    a=p.parse_args();main(a.cohort,a.out,a.frozen_host)
