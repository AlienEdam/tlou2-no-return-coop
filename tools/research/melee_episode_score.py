"""Compare signed episodes across one archived two-seat run. Write the observations, including gaps."""
import argparse
from bisect import bisect_right
from collections import defaultdict
import re
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(TOOLS / "evidence"))
import melee_trace as mt
from replication_scorecard import Clocks, frozen, observed_reaction, sid
from session_digest import participant_verdict, retained_actions
from enemy_motion import SharedClock
from read_human_melee_trace import Evidence, assess, pose
from human_pair_placement import role_clips


def poses(point, own):
    rigs = point.get("postPassRigs", {})
    names = ("physical" if own else "partner", "infected")
    return [(rigs.get(name) or {}).get("renderedXYZQuat") for name in names]


def key(point):
    return tuple(point.get(k) for k in ("wireSerial", "move", "phase"))


def compare_landmark(a, b):
    if not a.get("wireSerial") or key(a) != key(b):
        return {}
    result = {}
    for role, x, y in zip(("player", "enemy"), poses(a, True), poses(b, False)):
        if pose(x) and pose(y) and a.get("verdict") == b.get("verdict") == "all three rigs resolved and visible":
            result[role] = mt.metric(x, y)[:2]
    return result


def classify(name, family):
    if name in ("npc-infected-standing-struggle-success-ellie","npc-infected-standing-struggle-success-abby"):
        return "shove"
    for label, tokens in (("shove", ("shove", "push")), ("parry/dodge", ("parry", "dodge")),
                          ("finisher", ("finisher", "execution", "kill")), ("grab", ("grab", "grapple", "struggle")),
                          ("flinch", ("flinch", "recoil", "reaction", "stagger"))):
        if any(token in name for token in tokens):
            return label
    return {1:"strike", 2:"strike", 3:"finisher", 4:"strike", 5:"grab", 6:"rescue"}.get(family, "unclassified")


def onset(clocks, a, b, role):
    # First evaluated clip on each side, requiring the same role and drawn track.
    x, y = (mt.earliest(c, 2, role) for c in (a, b))
    if not x or not y or not x["clip"] or x["clip"] != y["clip"]:
        return None
    readings = {c["trace"].seat: (c["trace"], p["q"]) for c, p in ((a, x), (b, y))}
    value = clocks.compare(a["room"], readings["PC1"], readings["LAN"])
    if value:
        return [value[0] if a["trace"].seat == "PC1" else -value[0], value[1]]


def local_handback(c, role):
    last, free = (mt.earliest(c, flag, role) for flag in (32, 64))
    if last and free and free["render"] == last["render"] + 1 and all(
            last[k] == free[k] for k in ("entity", "generation")):
        return mt.metric(last["rig"], free["rig"])[:2]


def score(folder, names):
    traces = []
    statuses = {}
    for seat in ("PC1", "LAN"):
        status = json.loads((recording_names.recorded(folder / seat / "NoReturnCoop.status.json")).read_bytes())
        statuses[seat] = status
        file = "NoReturnCoop.trace.{}.{}.bin".format(status["processId"], status["processCreationFiletime"])
        trace = mt.Trace(recording_names.recorded(folder / seat / file), seat)
        traces.append(trace)
    clocks = Clocks(traces)
    episodes = {}
    signed = mt.join([stage for t in traces for stage in mt.read_cases(t)])
    for a, b, join in signed:
        c = a or b
        owner = c["trace"].seat if a else ("LAN" if c["trace"].seat == "PC1" else "PC1")
        identity = (*c["room"], c["spawn"], c["occ"], c["host"], c["guest"], c["channel"], owner, c["episode"])
        episode = episodes.setdefault(identity, {"stages": [], "landmarks": {}, "phaseDraws": []})
        name = names.get(c["move"], "")
        attacker = "enemy" if c["role"] == 1 else "player" if c["role"] == 0 else None
        row = dict(wire=c["wire"], phase=c["phase"], move=c["move"], name=name, attacker=attacker,
                   victim={"enemy":"player","player":"enemy"}.get(attacker), type=classify(name,c["family"]),
                   join=join, end=c["ended"], outcomes=b["outcomes"] if b else [])
        for side, stage in (("owner", a), ("observer", b)):
            if stage:
                row[side] = dict(censor=stage["censor"], clips=stage["local"].get("animation begin"),
                                 passedHoldCheck=[frozen([p for p in stage["samples"] if p["role"] == role]) for role in (0,1)],
                                 handback=[local_handback(stage,role) for role in (0,1)])
        if a and b:
            row["geometry"] = [dict(window=r["window"],role=r["actor"],m=r["position_m"],deg=r["yaw_deg"])
                               for r in mt.case_results(a,b,{})[0] if r.get("eligible")]
            role = 0 if attacker == "enemy" else 1 if attacker == "player" else None
            if role is not None:
                x,y = (mt.earliest(stage, 2, role) for stage in (a,b))
                if x and y and x["clip"] and y["clip"]:
                    row["victimClipMatch"] = x["clip"] == y["clip"]
            row["evaluatedDelayMs"] = [onset(clocks,a,b,k) for k in (0,1)]
        episode["stages"].append(row)
    retained = retained_actions(folder)
    for action in retained["actions"]:
        identity = tuple(action[k] for k in ("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId")) + (
            int(action["channel"] == "player"), "PC1" if action["ownerRole"]=="guest" else "LAN", action["episode"])
        e = episodes.setdefault(identity, {"stages": [], "landmarks": {}, "phaseDraws": []})
        a,b = (action["sides"].get(k,{}) for k in ("owner","observer"))
        e["sides"] = {k:{name:s.get(name) for name in ("pc","decision","reason","recordedStarts")}
                      for k,s in action["sides"].items()}
        # Keep only the writer phases the archive digest joined to this signed episode.
        links = {i for side in action["sides"].values() for q in side.get("phases",[]) + [side.get("release",{})]
                 for i in q.get("writerPhases",[])}
        for index in sorted(links):
            writer = retained["writerPhases"][index]
            if writer["owner"] or tuple(writer["room"]) != identity[:4]:
                continue
            for moment in ("entry","firstFull","firstRefusal","release"):
                sample = writer.get(moment) or {}
                cmp = sample.get("comparison") or {}
                if cmp.get("rootM") and cmp.get("yawDeg"):
                    e.setdefault("pairedWriter",[]).append(dict(index=index,seat=writer["pc"],moment=moment,
                        wire=sample.get("signedWire"),player= [cmp["rootM"][0],cmp["yawDeg"][0]],
                        enemy=[cmp["rootM"][1],cmp["yawDeg"][1]],basis=cmp["basis"]))
        for moment in ("first","contact","release","firstFree"):
            e["landmarks"][moment] = compare_landmark(a.get(moment,{}), b.get(moment,{}))
        stages = {key(p):p for p in b.get("phases",[])}
        for p in a.get("phases",[]):
            values = compare_landmark(p,stages.get(key(p),{}))
            if values:
                e["phaseDraws"].append(dict(wire=p["wireSerial"], **values))
    flinches = measurements(folder, statuses, traces, episodes, names, clocks)
    return dict(flinches=flinches, episodes=[dict(identity=k,**v) for k,v in sorted(episodes.items())],
                loss={t.seat:t.loss for t in traces}, fits=list(clocks.fits.values()))


def motion_clocks(folder, statuses, evidence):
    exchanges = defaultdict(lambda: defaultdict(lambda: {True: [], False: []}))
    for seat, s in statuses.items():
        source = (seat, s["processId"], s["processCreationFiletime"])
        path = recording_names.recorded(folder / seat / ("NoReturnCoop.enemy-motion.%s.%s.jsonl" % source[1:]))
        with path.open("rb") as stream:
            for sequence, line in enumerate(stream, 1):
                batch = json.loads(line)
                if batch["batch"] != sequence:
                    raise ValueError("motion journal is discontinuous")
                evidence.batch(batch, source, s["role"] == "host", {}, set())
                for hb, gb, run, enc, sent, at, host, segment in batch["clocks"]:
                    if bool(host) != (s["role"] == "host"):
                        raise ValueError("wrong movement clock seat")
                    exchanges[hb,gb,run,enc][sent][bool(host)].append((at, (*source,segment)))
    return {room:SharedClock(rows) for room,rows in exchanges.items()}


def clock_delta(clock, owner, source_us, copy_us):
    if not clock:
        return None
    guest_us, host_us = (source_us,copy_us) if owner == "PC1" else (copy_us,source_us)
    i = bisect_right(clock.times, guest_us) - 1
    if i < 0:
        return None
    estimate = clock.host_time(guest_us, clock.anchors[i][3])
    if estimate:
        ms = (host_us - estimate[0])/1000
        return [ms if owner == "PC1" else -ms, estimate[1]/1000]


def measurements(folder, statuses, traces, episodes, names, trace_clocks):
    evidence = Evidence()
    clocks = motion_clocks(folder, statuses, evidence)

    def delay(room, owner, source_tick, copy_tick):
        other = "LAN" if owner == "PC1" else "PC1"
        calibrated = [trace_clocks.from_tick(seat,room,tick)
                      for seat,tick in ((owner,source_tick),(other,copy_tick))]
        if all(calibrated):
            us = [q*1e6/tr.freq for tr,q in calibrated]
            result = clock_delta(clocks.get(room),owner,*us)
            if result:
                return [result[0],result[1]+32]
        return None
    fields = ("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId")
    stage_index = defaultdict(set)
    for ident, episode in episodes.items():
        for stage in episode["stages"]:
            stage_index[ident[:4],ident[-2],ident[-1],stage["wire"],stage["move"]].add(ident)
    starts = defaultdict(lambda: defaultdict(set))
    # Build the index from both seats before attributing either seat's draw runs.
    for seat, status in statuses.items():
        for a in status["enemies"]["wholePairedActions"]["actions"]:
            if not a["owner"]:
                continue
            ident = tuple(a[k] for k in fields) + (int(a["channel"]=="player"),seat,a["episode"])
            if ident in episodes:
                for q in a["phases"]:
                    stage_index[ident[:4],seat,ident[-1],q["wireSerial"],q["move"]].add(ident)
    for tr in traces:
        seat = tr.seat
        other = "LAN" if seat == "PC1" else "PC1"
        data = statuses[seat]
        enemies = data["enemies"]
        for action in enemies["wholePairedActions"]["actions"]:
            owner = seat if action["owner"] else other
            ident = tuple(action[k] for k in fields) + (int(action["channel"] == "player"),owner,action["episode"])
            if ident not in episodes:
                continue
            e = episodes[ident]
            side = "owner" if action["owner"] else "observer"
            rows = e.setdefault("statusStages", {})
            for q in action["phases"]:
                sig = str(q["wireSerial"])
                record = rows.setdefault(sig, dict(move=q["move"],phase=q["phase"],name=names.get(q["move"],"")))
                if record["move"] != q["move"] or record["phase"] != q["phase"]:
                    raise ValueError("contradictory stage identity")
                record[side] = {key:q[key] for key in ("tick","decision","decisionTick","reason") if key in q}
                stage_index[ident[:4],owner,ident[-1],q["wireSerial"],q["move"]].add(ident)
            if action.get("firstFree"):
                e.setdefault("_free",{})[side] = participant_verdict(action["firstFree"])
            a,b = [action.get(k) or {} for k in ("release","firstFree")]
            if a and b and key(a) == key(b):
                ar,br = [participant_verdict(i) for i in (a,b)]
                if ar["verdict"] == br["verdict"] == "all three rigs resolved and visible":
                    for role in ("physical" if action["owner"] else "partner","infected"):
                        u,v = [i["sample"][role] for i in (a,b)]
                        if u["generation"]==v["generation"] and u["handle"]==v["handle"] and u["resolvedBody"]==v["resolvedBody"]:
                            frames = v["renderFrame"]-u["renderFrame"]
                            if frames >= 0 and pose(u["renderedXYZQuat"]) and pose(v["renderedXYZQuat"]):
                                e.setdefault("releaseToFree",[]).append(dict(seat=seat, role=role, frames=frames,
                                    delta=mt.metric(u["renderedXYZQuat"],v["renderedXYZQuat"])[:2]))
        roots = enemies.get("guestVictimRoots",{})
        for channel,history in ((1,enemies["playerMeleeHistory"]), (0,roots.get("history",[]))):
            for r in history:
                event = r["event"]
                if channel:
                    own = event.startswith("owner-")
                elif event.startswith(("guest-","host-")):
                    own = event.startswith(("host-owner-","guest-started","guest-transitioned","guest-ended"))
                else:
                    continue
                owner = seat if own else other
                ident = tuple(int(r[k]) for k in fields) + (channel,owner,r["episode"])
                if ident not in episodes:
                    continue
                e = episodes[ident]
                row = {k:r.get(k) for k in ("event","tick","wireSerial","phase","reason")}
                e.setdefault("history",{}).setdefault(seat,[]).append(row)
                # A transition/continuation may share the move; only pair explicit initial starts.
                if event in ("guest-started","host-owner-started","owner-started","guest-copy-started","host-started","copy-started"):
                    starts[ident,int(r["move"]),r["phase"]][own].add(r["tick"])
        for run in data["playerDrawEvidence"]["runs"]:
            if not run.get("visible") or not run["episode"] or not run["wire"]:
                continue
            owner = seat if run["physical"] else other
            choices = stage_index[tr.rooms.get(run["scope"]),owner,run["episode"],run["wire"],run["move"]]
            if len(choices) != 1:
                continue
            e = episodes[next(iter(choices))]
            e.setdefault("visiblePlayerRuns",{}).setdefault(seat,[]).append({k:run.get(k) for k in
                ("generation","firstRender","lastRender","physical","wire","referencePose","partialReferencePose")})
        for r in data.get("partnerBlendInputs",{}).get("holdTrace",[]):
            for ident,e in episodes.items():
                if ident[-2] != other or ident[-1] != r.get("episode"):
                    continue
                if any(run["wire"]==r.get("wire") and not run["physical"] and run["generation"]==r["generation"] and
                       run["firstRender"]<=r["frame"]<=run["lastRender"] for run in e.get("visiblePlayerRuns",{}).get(seat,[])):
                    e.setdefault("heldPlayerFrames",{}).setdefault(seat,[]).append(r["frame"])
    for (ident,move,phase),sides in starts.items():
        if len(sides[True]) == len(sides[False]) == 1:
            a,b = (next(iter(sides[k])) for k in (True,False))
            episodes[ident].setdefault("startHistory",[]).append(dict(move=move,phase=phase,ownerTick=a,observerTick=b,
                delayMs=delay(ident[:4],ident[-2],a,b)))
    for ident,e in episodes.items():
        free = e.pop("_free",{})
        e["landmarks"]["firstFree"] = compare_landmark(free.get("owner",{}),free.get("observer",{}))
        for stage in e.get("statusStages",{}).values():
            a,b = (stage.get(k,{}) for k in ("owner","observer"))
            if a.get("tick") and b.get("decision")=="started" and b.get("decisionTick"):
                stage["signToConfirmationMs"] = delay(ident[:4],ident[-2],a["tick"],b["decisionTick"])


    events = defaultdict(list)
    for (seat,life),rows in evidence.events.items():
        for r in rows:
            events[seat,life,r["call"]].append(r)
    for group in assess(evidence,{},statuses)["classes"].values():
        for result in group["actions"]:
            a,b = result["ownerAction"],result["observerAction"]
            if not b:
                continue
            channel,_,ep,wire,phase,move,*_ = result["matchedStage"]
            ident = (*a["life"],int(channel == 1),a["seat"],ep)
            if ident not in episodes:
                continue
            pair = []
            for act in (a,b):
                rows = events[act["seat"],act["life"],act["call"]]
                clips = role_clips(act, rows)
                returns = [r["us"] for r in rows if r["event"]=="return" and act["generation"] and act["allocation"]
                           and (r["allocation"],r["generation"])==(act["allocation"],act["generation"])]
                pair.append((clips,returns))
            (left,source),(right,copy) = pair
            roles = [next(iter(x)) == next(iter(y)) if len(x)==len(y)==1 else None for x,y in zip(left,right)]
            episodes[ident].setdefault("humanConstructors",[]).append(dict(wire=wire,move=move,phase=phase,
                ownerCall=a["call"],observerCall=b["call"],attackerClipMatch=roles[0],victimClipMatch=roles[1],
                delayMs=clock_delta(clocks.get(ident[:4]),a["seat"],source[0],copy[0])
                if len(source)==len(copy)==1 else None))

    wounds = defaultdict(lambda: defaultdict(list))
    for seat,s in statuses.items():
        for row in s["meleeTrace"]["woundObservations"]["rows"]:
            owner = "LAN" if row["hostOrigin"] else "PC1"
            wounds[tuple(row[k] for k in fields),owner,row["serial"]][seat].append(row)
    causal_hits = defaultdict(set)
    for seat,s in statuses.items():
        if s["role"]!="host":
            continue
        hits = s.get("guestEnemyHits",{})
        for r in hits.get("measuredHitHistory",[]):
            causal_hits[tuple(r[k] for k in fields),"PC1",r["serial"]].add(r.get("attack"))
        for r in hits.get("weaponMeleeHistory",[]):
            causal_hits[tuple(r[k] for k in fields),"PC1" if r["guestSource"] else "LAN",r["serial"]].add("melee")
    flinches = []
    for life,owner,serial in sorted(set(wounds) | set(causal_hits)):
        sides = wounds[life,owner,serial]
        peer = "LAN" if owner=="PC1" else "PC1"
        match = None
        if len(sides[owner])==len(sides[peer])==1:
            match = observed_reaction(sides[owner][0],sides[peer][0])
        flinches.append(dict(life=life,owner=owner,serial=serial,clipMatch=match,
            source=sorted(k for k in causal_hits[life,owner,serial] if k),
            recorded={seat:[{k:r[k] for k in ("clip","state","firstFrame")} for r in rows] for seat,rows in sides.items()}))
    return flinches


def local_symbols():
    names = {}
    for folder in ("src","tests","tools"):
        for path in (TOOLS.parent / folder).rglob("*"):
            if path.suffix in (".hpp",".inl",".cpp",".h",".py",".inc"):
                source = path.read_text(errors="replace")
                for value, name in re.findall(r"0x([0-9a-fA-F]{12,16})(?:ULL)?,?\s*//\s*([a-z][a-z0-9-]+)",source):
                    if int(value,16)==int(sid(name)):
                        names[int(value,16)] = name
                for name in re.findall(r"""["']([a-z][a-z0-9-]{4,120})["']""",source):
                    names[int(sid(name))] = name
    return names


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--symbols", type=Path)
    opts = parser.parse_args()
    symbols = local_symbols()
    if opts.symbols:
        symbols.update({int(k,16):v for k,v in json.loads(opts.symbols.read_bytes()).items()})
    opts.output.write_text(json.dumps(score(opts.folder,symbols), allow_nan=False), encoding="utf-8")
