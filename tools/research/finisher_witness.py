"""Resolve finisher landmark, body and writer evidence without retaining whole mappings."""
import argparse
import json
import math
import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from melee_trace import HEADER, MAGIC, RINGS, V2_RINGS, TAPS, checksum, label, pose
from archive_rows import rows
from finisher_archive import digest, key


def trace_window(path, low, high, episode, scope):
    events, first_parts, samples = [], {}, []
    spans, tap_counts = [], Counter()
    with path.open("rb") as f:
        h = f.read(HEADER)
        magic, ver, size, pid, birth, freq, base = struct.unpack_from("<QII4Q", h)
        assert magic == MAGIC and size == HEADER and ver in (1,2)
        for lane, (capacity,width) in enumerate(V2_RINGS if ver==2 else RINGS):
            owner, total, used, dropped, _, _ = struct.unpack_from("<6Q",h,320+48*lane)
            start = f.tell()
            first_q, last_q = None, None
            for index in range(used if lane<=8 else 0):
                raw = f.read(width)
                seq, crc, kind, flags, tick = struct.unpack_from("<QIHHQ",raw)
                if not seq or not tick or crc != checksum(raw[12:]):
                    continue
                us = tick*1000000//freq
                first_q = us if first_q is None else min(us,first_q)
                last_q = us if last_q is None else max(us,last_q)
                v = struct.unpack_from("<"+"Q"*((width-24)//8),raw,24)
                if lane == 8:
                    if kind != 13 or v[1] != 2:
                        continue
                    if flags==0 and v[2]==scope and v[4]==episode:
                        first_parts[v[0]] = v
                    elif flags==1 and v[0] in first_parts:
                        a=first_parts.pop(v[0])
                        samples.append({"wire":a[3],"frame":a[13],"role":a[14],"generation":a[16],
                                        "writer":"no bystander write" if a[18]==checksum(b"no bystander write") else label(a[18]),
                                        "reason":a[19],"tick":a[20],"pose":pose(v[6:10]),
                                        "destination":pose(v[10:14]) if v[5] else None,"clip":v[3]})
                elif v[1]==scope and low<=us<=high:
                    tap = TAPS[kind-128] if 128<=kind<128+len(TAPS) else None
                    if tap:
                        tap_counts[tap]+=1
                    if tap or kind in (2,4,6,8,9,11,18,19,20,22):
                        events.append(dict(us=us,frame=v[0]&0xffffffff,kind=kind,tap=tap,flags=flags,
                                           call=v[2],parent=v[3],v=v[4:]))
            if lane in (0,1,8):
                spans.append(dict(lane=lane,used=used,dropped=dropped,firstUs=first_q,lastUs=last_q))
            f.seek(start+capacity*width)
    return dict(pid=pid,sha256=digest(path),enabledMask=hex(struct.unpack_from("<Q",h,184)[0]),
                rings=spans,taps=tap_counts,events=events,poses=samples)


def snapshot(sample):
    result={"tick":sample.get("tick"),"roles":sample.get("nativePairedRoles")}
    for role in ("infected","physical","partner"):
        a=sample.get(role) or {}
        result[role]={k:a.get(k) for k in ("generation","resolvedBody","handle","model","rig","renderFrame","objectVisible","bodyXYZQuat","renderedXYZQuat")}
    return result


def session(root, seat, ep, uid, generation, low_frame, high_frame):
    mid=root/seat
    path=recording_names.recorded(mid/"NoReturnCoop.status.json")
    arrays=("enemies.renderedStageReceipts.*","enemies.wholePairedActions.actions.*",
            "enemies.signedStageDecisions.*","enemies.lethalStageTiming.*","enemies.playerMeleeHistory.*",
            "enemyDeathDraws.rows.*","infectedLethalBlows.terminalFinishers.rows.*","playerDrawEvidence.runs.*",
            "bystanderPairFrames.rows.*","bystanderPairFrames.phaseEvidence.phases.*")
    result={"statusSha256":digest(path),"seat":seat,"episode":ep,"generation":generation,"actors":[],"stages":[],
            "bystander":[],"drawRuns":[],"health":[],"deathDraws":[],"samples":[],"draws":[]}
    matches = [a for _, a in rows(path, [arrays[1]]) if a.get("channel") == "player"
               and a.get("episode") == ep and int(a["hostId"]) == uid
               and (a.get("release",{}).get("sample",{}).get("infected") or {}).get("generation") == generation]
    if len(matches) != 1:
        raise ValueError(f"ambiguous or missing signed action: {len(matches)}")
    action = matches[0]
    identity, scope = key(action), action["scope"]
    wires = {a["wireSerial"] for a in action["phases"]} | {action["release"]["wireSerial"]}
    first_tick = action["first"]["tick"]
    last_tick = max(action["release"]["tick"], action.get("decisionTick", 0))
    stage_keys = set()
    for _, row in rows(path, [arrays[8]]):
        if str(row.get("hostId")) == str(uid) and row.get("playerWire") in wires and first_tick-200 <= row["tick"] <= last_tick+200:
            stage_keys.add(row["action"])
    for _, row in rows(path, [arrays[9]]):
        if str(row.get("hostId")) != str(uid) or row.get("scope") != scope:
            continue
        point = row.get("entry") or {}
        rigs = point.get("postRigs") or []
        if (len(rigs)==2 and (rigs[1] or {}).get("generation")==generation
                and first_tick <= point.get("tick",0) <= last_tick and point.get("writer")=="native owner"):
            stage_keys.add(row["action"])
    result.update(identity=identity, scope=scope, actions=sorted(stage_keys), signedWires=sorted(wires))
    for name,row in rows(path,arrays):
        actor_match=str(row.get("hostId"))==str(uid)
        same=actor_match and row.get("episode")==ep and all(int(row.get(k, v)) == v for k,v in zip(("hostBoot","guestBoot","run","encounter","hostId","guestId","episode"),identity))
        if same and name==arrays[1] and row["channel"]=="player":
            scope=row["scope"]
            for tag in ("first","contact","release","phases"):
                for event in row.get("phases",[]) if tag=="phases" else [row.get(tag)]:
                    if event and event.get("sample"):
                        result["samples"].append(dict(tag=tag,wire=event["wireSerial"],**snapshot(event["sample"])))
        elif same and name==arrays[0] and row["channel"]=="player":
            for tag,s in row.items():
                if isinstance(s,dict) and "infected" in s:
                    result["samples"].append(dict(tag=tag,wire=row["wireSerial"],**snapshot(s)))
        elif same and name in arrays[2:5]:
            result["stages"].append(row)
        elif actor_match and (same or row.get("generation")==generation) and name in arrays[5:7]:
            result["health" if name==arrays[6] else "deathDraws"].append(row)
        elif name==arrays[7] and row.get("episode")==ep and row.get("scope")==scope:
            result["drawRuns"].append(row)
        elif name==arrays[8] and actor_match and row.get("action") in stage_keys and first_tick-200 <= row["tick"] <= last_tick+200:
            result["bystander"].append(row)
        elif name==arrays[9] and actor_match and row.get("action") in stage_keys:
            for moment in ("entry","firstFull","lastHeld","lastBeforeEnd","firstRefusal","release"):
                point = row.get(moment)
                if isinstance(point,dict) and first_tick-200 <= point["tick"] <= last_tick+200:
                    result.setdefault("writerLandmarks",[]).append(dict(action=row["action"], stage=row["stage"], moment=moment, point=point))
    assert scope is not None
    motion = next(mid.glob("*enemy-motion*.jsonl"))
    result["motionSha256"]=digest(motion)
    with motion.open("rb") as f:
        for line in f:
            b=json.loads(line);actors=b["actors"];labels=b["labels"]
            for d in b["draws"]:
                i,frame,us,alive,vis,rig,nav,writer,rt,owner,age,body,wire,stock,before,nf,caller=d
                if not low_frame<=frame<=high_frame or actors[i][8]!=generation or uid!=actors[i][6]:
                    continue
                result["draws"].append(dict(frame=frame,us=us,alive=alive,visible=vis,rig=rig,body=body,
                                             beforeJob=before,writer=labels[writer],owner=labels[owner],caller=caller))
    draws=result["draws"]
    if draws:
        result["binary"]=trace_window(next(mid.glob("*trace*.bin")),draws[0]["us"]-18000,draws[-1]["us"]+18000,ep,scope)
    return result


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("root",type=Path)
    ap.add_argument("side");ap.add_argument("episode",type=int);ap.add_argument("host_id",type=int)
    ap.add_argument("generation",type=int);ap.add_argument("first",type=int);ap.add_argument("last",type=int)
    ap.add_argument("output",type=Path);a=ap.parse_args()
    out=session(a.root,a.side,a.episode,a.host_id,a.generation,a.first,a.last)
    a.output.write_text(json.dumps(out,separators=(",",":")),encoding="utf8")
    print("draws",len(out["draws"]),"binary taps",out.get("binary",{}).get("taps"),"poses",len(out.get("binary",{}).get("poses",[])))
