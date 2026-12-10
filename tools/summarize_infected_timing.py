"""Summarize ordinary guest host-motion timing and foot displacement from a closed render journal."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path


def percentile(values,p):
    return sorted(values)[min(int(p*len(values)),len(values)-1)] if values else None


def summarize(path):
    seen=set();skew=[];delay=[];steps=[];feet=defaultdict(list);readable=Counter()
    stalls=moving=unknown=0;totals=Counter();last={};modes=set()
    for line in path.open(encoding="utf8"):
        batch=json.loads(line)
        for root in batch.get("hostRootDraws",()):
            timing=root.get("timing")
            if not timing:continue
            index=root["draw"];draw=batch["draws"][index];actor=batch["actors"][draw[0]]
            life=tuple(actor[:10]);key=(life,draw[1])
            if key in seen:continue
            seen.add(key);modes.add(timing["mode"])
            for field in ("blendsStarted","blendsFinished","blendsCutShort","largeCorrections","missingHandbackRig"):
                n=timing[field];before=last.get((life,field),0)
                totals[field]+=n-before if n>=before else n
                last[life,field]=n
            if timing["handbackStepM"] is not None:steps.append(100*timing["handbackStepM"])
            if timing["stallWindowFrame"]:
                moving+=1;stalls+=timing["stalled"]
            if root["owner"]!="ordinary" or not all(draw[3:6]) or timing["bodyCaptureUs"] is None:continue
            difference=timing["bodyMinusAnimationUs"]
            if difference is None:unknown+=1
            else:skew.append(abs(difference)*.001)
            delay.append(timing["displayDelayUs"]*.001)
            for i,travel in enumerate(timing["inferredPlantedTravelM"]):
                readable[actor[9]]+=timing["footWorld"][i] is not None
                if travel is not None:feet[actor[9]].append(travel*100)
    if not seen:raise ValueError("Journal contains no hostRootDraws with timing evidence")
    return dict(modes=sorted(modes),comparedDraws=len(skew),missingAnimationDraws=unknown,
        bodyAnimationAbsMsP90=percentile(skew,.9),displayDelayMsP50=percentile(delay,.5),
        handbacks=len(steps),handbackStepCmP50=percentile(steps,.5),handbackStepCmP90=percentile(steps,.9),
        movingFrames=moving,stalledFrames=stalls,stallPercent=100*stalls/moving if moving else None,
        blendCounters=dict(totals),footJoints={k:dict(readable=readable[k],inferredPlanted=len(feet[k]),
            travelCmP50=percentile(feet[k],.5),travelCmP90=percentile(feet[k],.9)) for k in readable})


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("guest_journal",type=Path)
    print(json.dumps(summarize(parser.parse_args().guest_journal),indent=2))
