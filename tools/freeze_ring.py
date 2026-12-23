"""Read a closed Standalone freeze journal using its versioned SEH site catalogue."""
import argparse
import csv
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names
import struct

OPS = ("between-callbacks", "vm-callback", "signed-collect", "signed-service", "signed-stage",
       "controller-readback", "reach", "native-submit", "post-submit-readback")
KEYS = ("tick", "threadId", "encounter", "callbackId", "serviceId", "invocationId", "frameSerial",
        "symbol", "spawner", "occurrence", "episode", "phase", "wire", "operation", "entry", "open")
EXCEPTION_KEYS = ("tick", "threadId", "site", "code", "moduleBase", "faultRva", "faultAddress")
PREFIX_WORDS = 268+1+512*17+1+2048*8+2
GROUP_KEYS = ("tick", "threadId", "frameTick", "call", "event", "callerRva", "actor", "seat", "stack",
              "group", "slot", "count", "reading", "activeCalls", "component", "generation")
GROUP_EVENTS = ("enable-before", "enable-after", "disable-before", "disable-after", "retail-assertion",
                "partner-enable-skipped", "partner-disable-skipped")
GROUP_READINGS = ("unreadable", "absent", "present", "changed-slot")
PROCESS_KEYS = ("tick","threadId","frameTick","encounter","operation","event","body","handle","generation",
                "detail","compactEntered","compactExited","inCompactionOnThisThread")
PROCESS_EVENTS = ("spawn-enter","spawn-return","spawn-fault","retire-enter","retire-return","retire-fault",
                  "lifetime-forgotten","ragdoll-enter","ragdoll-return","ragdoll-fault","blow-enter","blow-return","blow-fault")

def decode(path, catalog=None):
    data=Path(path).read_bytes()
    words=memoryview(data).cast("Q")
    # Optional tail after the historical velocity and worker-fit journals.
    origin_size = 2 + 8*24
    velocity_size = PREFIX_WORDS+9+256*17+2+128*14+7+256*43
    origin = None
    if len(words)-origin_size in (velocity_size, velocity_size+4+512*21+64*21):
        tail = words[-origin_size:]
        if tail[0] != 0x314e47524f505247:
            raise ValueError("Invalid ground probe origin journal")
        origin = {"observed": tail[1], "capacity": 8, "rows": []}
        def vector(fields):
            values = [struct.unpack("<f",struct.pack("<I",value))[0] for value in fields]
            return [value if math.isfinite(value) else None for value in values]
        for i in range(min(8,tail[1])):
            row = tail[2+i*24:2+(i+1)*24]
            if row[0] != i+1:
                continue
            path = ("unmatched","component","fallback")[row[6]]
            origin["rows"].append(dict(tick=row[1],thread=row[2],body=row[3],handle=row[4],
                generation=row[5],source=path,position=vector(row[7:10]) if row[6] else None,
                componentRotation=vector(row[10:14]) if row[6]==1 else None,
                velocity=vector(row[14:17]),direction=vector(row[17:20]),start=vector(row[20:23]),
                seconds=vector(row[23:24])[0],operandBits=list(row[7:24])))
        words = words[:-origin_size]
    group_end = PREFIX_WORDS+9+256*17
    process_end = group_end+2+128*14
    fit_size = 4 + 512*21 + 64*21
    fit_offset = len(words) - fit_size
    fit = fit_offset in (process_end, process_end+7+256*43) and words[fit_offset]==0x314d56544946524e
    prefix_end = fit_offset if fit else len(words)
    velocity = prefix_end==process_end+7+256*43 and words[process_end]==0x31564c4556524e
    process = (prefix_end==process_end or velocity) and words[group_end]==0x31534f52504c524e
    extended = (len(words)==group_end or process) and words[PREFIX_WORDS]==0x315052475443414e
    if (len(words)!=PREFIX_WORDS and not extended) or tuple(words[:2])!=(0x31474e495246524e,1):
        raise ValueError("Invalid Standalone freeze ring header or size")
    def ring(offset,count,keys):
        total=words[offset]; rows=[]; size=1+len(keys)
        for serial in range(max(1,total-count+1),total+1):
            pos=offset+1+(serial-1)%count*size
            if words[pos]!=serial*2:continue
            rows.append(dict(serial=serial,**dict(zip(keys,words[pos+1:pos+size]))))
        return dict(reserved=total,retained=len(rows),capacity=count,rows=rows)
    events=ring(268,512,KEYS)
    for e in events["rows"]:
        e["operation"]=OPS[e["operation"]];e["open"]=OPS[e["open"]];e["entry"]=bool(e["entry"])
    exceptions=ring(268+1+512*17,2048,EXCEPTION_KEYS)
    with Path(catalog or Path(__file__).with_name("freeze-sites.tsv")).open(encoding="utf-8") as src:
        sites={int(r["site"]):r for r in csv.DictReader(src,delimiter="\t")}
    for e in exceptions["rows"]:
        base=e["moduleBase"]
        e["module"]="process image" if base and base==words[PREFIX_WORDS-2] else recording_names.companion(Path(path).name, "NoReturnCoop.asi") if base and base==words[PREFIX_WORDS-1] else None
        e["faultOrigin"]=("inside engine call" if e["module"]=="process image" else
                          "own guarded read" if e["site"] in (9,26,87) else "other or unknown")
        site=sites.get(e["site"])
        if site:e.update(source=site["file"],parentLine=int(site["r205Line"]))
    result=dict(pid=words[2],processCreationFiletime=words[3],encounter=words[4],gameFrameTick=words[6],
                gameTid=words[9],networkTid=words[10],statusTid=words[11],renderTids=[n for n in words[12:268] if n],
                events=events,exceptions=exceptions)
    if extended:
        group=ring(PREFIX_WORDS+8,256,GROUP_KEYS)
        group.update(zip(("calls","overlappingActorCalls","retailAssertions","partnerEnableSkipped",
                          "partnerDisableSkipped","physicalEnableForwarded","physicalDisableForwarded"),
                         words[PREFIX_WORDS+1:PREFIX_WORDS+8]))
        for row in group["rows"]:
            row["event"]=GROUP_EVENTS[row["event"]]
            row["seat"]=("unknown","physical","partner")[row["seat"]]
            row["reading"]=GROUP_READINGS[row["reading"]]
            if row["reading"]!="present":
                row["count"]=None
            elif row["count"]>=1<<63:
                row["count"]-=1<<64
            if row["slot"]==(1<<64)-1:
                row["slot"]=None
        result["actionGroups"]=group
    if process:
        activity=ring(group_end+1,128,PROCESS_KEYS)
        for row in activity["rows"]:
            row["event"]=PROCESS_EVENTS[row["event"]]
            row["inCompactionOnThisThread"]=bool(row["inCompactionOnThisThread"])
        result["processActivity"]=activity
    if velocity:
        scalars = ("qpc","tick","frame","threadId","event","invocation","parent","siteRva","callerModule",
                   "caller","network","mode","reason","packet","age","hostBoot","guestBoot","run","encounter",
                   "handle","generation","body","interval","fields","overlap")
        vectors = ("previous","requested","readback","velocity","rayStart")
        keys = scalars+tuple(f"{v}{n}" for v in vectors for n in range(3))+("squared","limit")
        events = ("birth","retired","root-submit","root-readback","commit-before","commit-after",
                  "writer-before","writer-after","probe","guard")
        velocity_rows = ring(process_end+6,256,keys)
        def floating(raw):
            value = struct.unpack("<f",struct.pack("<I",raw & 0xffffffff))[0]
            return value if math.isfinite(value) else None
        for row in velocity_rows["rows"]:
            row["event"] = events[row["event"]]
            row["siteModule"] = "retail" if row["siteRva"] else None
            if row["event"] in ("writer-before","writer-after"):
                row["writer"] = {0x1d36386:"controller reset",0x1d379f4:"velocity assignment",
                                 0x1d37a3e:"adjusted velocity",0x1d37a55:"direct adjustment"}.get(row["siteRva"],"unknown")
            if row["event"]=="guard":
                row["guardReason"] = {1:"nonfinite",2:"overspeed"}.get(row["reason"],"unknown")
            module = row["callerModule"]
            if module > 2:
                row["callerModuleBase"] = module
                row["callerModule"] = "mapped image"
            else:
                row["callerModule"] = ("unresolved","retail","plugin")[module]
            if module:
                row["callerRva"] = row["caller"]
            fields = row["fields"]
            for index,v in enumerate(vectors):
                raw = [row.pop(f"{v}{n}") for n in range(3)]
                if fields & (1<<index):
                    row[v] = [floating(x) for x in raw]
                    row[v+"Bits"] = raw
            for v in ("interval","squared","limit"):
                raw = row.pop(v)
                if v=="limit" or fields & (32 if v=="interval" else 16):
                    row[v],row[v+"Bits"] = floating(raw),raw
        velocity_rows.update(zip(("latchedSerial","consumedSerial","missing","overlap","rolled"),
                                 words[process_end+1:process_end+6]))
        result["partnerVelocity"] = velocity_rows
    if fit:
        keys = ("fitSerial","event","tick","thread","fiber","search","params","wire","episode","phase",
                "job","counter","move","predicate","vmContext","actorA","generationA","actorB","generationB","answer")
        entries = ring(fit_offset+1,512,keys)
        opened = []
        for i in range(64):
            at = fit_offset+2+512*21+i*21
            tag = words[at]
            if tag and not tag & 1 and words[at+1] == tag//2:
                opened.append(dict(zip(keys, words[at+1:at+21])))
        entries.update(outstanding=opened, total=words[-2], overflow=words[-1])
        result["workerFit"] = entries
    if origin is not None:
        result["groundProbeOrigins"] = origin
    return result

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("journal",type=Path)
    print(json.dumps(decode(parser.parse_args().journal),indent=2))
