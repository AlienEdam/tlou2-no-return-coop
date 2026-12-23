"""Audit selected human-room archives using received wires, native decisions and clock-paired visible rigs."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import replication_scorecard as sc
import human_replication as human

SUPERSEDED = "newer signed stage confirmed by native readback"


def measure(folder):
    statuses, traces, _, issues, seats = sc.load_archive(folder, True)
    if issues:
        raise ValueError(issues)
    manifest = json.loads((folder / "manifest.json").read_bytes())["machines"]
    inputs = {}
    for seat, s in statuses.items():
        for path in (recording_names.recorded(folder / seat / "NoReturnCoop.status.json"),
                     recording_names.recorded(folder / seat / f"NoReturnCoop.enemy-motion.{s['processId']}.{s['processCreationFiletime']}.jsonl")):
            with path.open("rb") as stream:
                h = hashlib.sha256()
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    h.update(block)
            expected = {f["sha256"] for f in manifest[seat]["files"] if f["path"] == path.name}
            if expected != {h.hexdigest()}:
                raise ValueError(path)
            inputs[f"{seat}/{path.name}"] = h.hexdigest()
    h = statuses["LAN"]["enemies"]
    assert statuses["LAN"]["role"] == "host" and statuses["PC1"]["role"] == "guest"
    incoming = [x for x in h["playerStageTransport"] if x["event"] == "received"]
    receipts = {(x["episode"], x["wireSerial"]): x for x in incoming}
    def key(r):
        return (r["episode"], r["wireSerial"], int(r["move"]), int(r["hostId"]), int(r["guestId"]))
    decisions = {key(r): r for r in h["signedStageDecisions"]}
    trace = next(t for t in traces if t.path.parent.name == "LAN")
    cases = {(c["episode"], c["wire"], c["move"], c["host"], c["guest"]): c
             for c in sc.mt.read_cases(trace) if c["channel"] == 1 and not c["owner"]}
    marker = sc.mt.checksum(SUPERSEDED.encode())
    def superseded(s):
        return s == SUPERSEDED or s == f"unmapped outcome 0x{marker:x}"
    ordering = []
    for r in h["playerMeleeHistory"]:
        if r.get("reason") != "out of order":
            continue
        ep, wire = r["episode"], r["wireSerial"]
        d = decisions.get(key(r), {})
        c = cases.get(key(r), {})
        rx = receipts.get((ep, wire), {})
        later = [q for q in h["playerMeleeHistory"] if q["episode"] == ep and q.get("wireSerial",0) > wire
                 and q["tick"] <= r["tick"] and q["event"] in {"copy-already-playing","copy-phase-started-as-root","copy-started","copy-transitioned"}]
        established = d.get("reason") == SUPERSEDED or any(superseded(x[2]) for x in c.get("outcomes", []))
        ordering.append(dict(episode=ep, phase=r["phase"], wire=wire, rx=rx.get("tick"), decisionTick=r["tick"],
                             end=rx.get("ended"), confirmedSuperseded=established, laterPlayed=[x["wireSerial"] for x in later],
                             nativeOutcomes=[x[1:3] for x in c.get("outcomes", [])][-2:]))
    root_owners = {}
    ai = {}
    for seat, status in statuses.items():
        path = next((folder / seat).glob(f"*enemy-motion.{status['processId']}.*.jsonl"))
        events = []
        with path.open(encoding="utf-8") as stream:
            for line in stream:
                batch = json.loads(line)
                events.extend(batch.get("humanMeleeTrace", {}).get("events", []))
                if seat == "PC1":
                    for row in batch.get("hostRootDraws", []):
                        actor, frame, us = batch["draws"][row["draw"]][:3]
                        life = tuple(batch["actors"][actor][:8])
                        root_owners[life,frame,us] = row["owner"]
        rows = []
        for row in status["enemies"]["guestVictimRoots"]["history"]:
            if row.get("reason") != "human attacker controller left the signed allocation":
                continue
            life = [row[k] for k in ("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId")]
            matches = [e for e in events if e["event"] == "signed" and e["wireChannel"] == 2 and e["life"] == life
                       and e["wire"][0] == row["episode"] and e["wire"][2] == row["phase"] and e["move"] == int(row["move"])
                       and bool(e["issuerHost"]) == (seat == "LAN") and e["allocation"] and e["playerRole"] == 1 and e["seat"] == 0]
            first = min(matches, key=lambda e:e["us"], default=None)
            native = [e for e in events if first and e["call"] == first["call"] and e["life"] == life and e["event"] == "ended"
                      and e["allocation"] == first["allocation"] and e["generation"] == first["generation"]]
            rows.append(dict(episode=row["episode"],phase=row["phase"],move=row["move"],localMove=row.get("localMove"),
                             call=first["call"] if first else None, route=first["route"] if first else None,
                             nativeEnd=native[0]["reason"] if native else None))
        ai[seat] = rows
    cap = sc.death_outcomes.read_motion(folder,seats,statuses)
    refs = human.motion
    behaviors = {int(sc.sid(k)):v for k,v in (("npc-patrol","idle or patrol"),("npc-search-move-to","alert or search"),
                  ("npc-search-move-to-post","alert or search"),("npc-shoot","shooting"))}
    groups = defaultdict(list)
    for life,kinds in cap.kinds.items():
        if kinds - {"untyped"} != {"human"} or not all(life[6:]) or any(len(cap.sources[life[:4]][seat]) != 1 for seat in (True,False)):
            continue
        clock = refs.SharedClock(cap.clocks[life[:4]])
        host, guest = [human.Reference(refs.latest(cap.draws[life][seat])) for seat in (True, False)]
        previous = None
        for d in guest.rows:
            state = human.state(d, previous, guest, behaviors)
            previous = d
            fit = clock.host_time(d.us, d.segment)
            match = host.at(*fit) if fit and guest.visible(d) else None
            if not match:
                continue
            yaw = host.facing(fit[0])
            delta = (math.dist(d.rig,match[0]), None if yaw is None or d.yaw is None else abs(human.angle(d.yaw-yaw)))
            for label in ("all",state):
                groups[label].append(delta)
            if state in {"combat moving","combat stationary","melee","shooting","hit reaction","in cover"}:
                groups["fight states"].append(delta)
            if state in {"idle or patrol","alert or search"}:
                groups["outside fight states"].append(delta)
            if state == "melee":
                groups["melee root "+root_owners.get((life,d.frame,d.us),"unreported")].append(delta)
    def summary(values):
        return dict(draws=len(values),over2M=sum(x[0]>2 for x in values),positionM=[sc.quantile([x[0] for x in values],p) for p in (.5,.9)],
                    yawDeg=[sc.quantile([x[1] for x in values if x[1] is not None],p) for p in (.5,.9)])
    wires = [x["wireSerial"] for x in incoming]
    pc = statuses["PC1"]
    return dict(inputs=inputs,orders=ordering,received=len(wires),first=wires[:1],last=wires[-1:],
                nonIncreasing=sum(y<=x for x,y in zip(wires,wires[1:])),missing=sum(max(0,y-x-1) for x,y in zip(wires,wires[1:])),
                ownerEnds=ai,root={k:summary(v) for k,v in groups.items()},
                grip=dict(partnerRuns=sum(not r["physical"] for r in pc["playerDrawEvidence"]["runs"]),
                          blendSamples=len(pc["partnerBlendInputs"]["samples"]),equipment=pc["equipment"],
                          inventory=pc["ownedWeaponInventory"],movementReceived=pc["movementStateFramesReceived"]))

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive",type=Path)
    parser.add_argument("output",type=Path)
    args = parser.parse_args()
    args.output.write_text(json.dumps(measure(args.archive),indent=2)+"\n",encoding="utf-8")
