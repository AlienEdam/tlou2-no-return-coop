"""Compare closed two-PC native Holdout outcomes, freeze stacks, signed peer traffic and WER."""
import argparse
import json
import mmap
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names
import struct

from melee_trace import Trace

OUTCOMES = ("encounter", "encounter complete", "encounter score", "post flow complete", "hideout entry")
WORKER_STACK = (0x126cb3f, 0x126ef6f, 0x126da19, 0x12354a0)


def load_launch(folder, pid):
    trace_path, = recording_names.recordings(folder, f"NoReturnCoop.trace.{pid}.*.bin")
    trace = Trace(trace_path, folder.name)
    for path in (recording_names.recorded(folder/f"NoReturnCoop.status.{pid}.{trace.birth}.json"), recording_names.recorded(folder/"NoReturnCoop.status.json")):
        if path.exists():
            status = json.loads(path.read_bytes())
            if (status["processId"], status["processCreationFiletime"]) == (pid, trace.birth):
                return trace, status
    raise ValueError(f"No status for the archived launch {pid}/{trace.birth}")


def crash(folder, trace):
    path = folder/"CrashDumps"/f"tlou-ii.exe.{trace.pid}.dmp"
    if not path.exists():
        return None
    with path.open("rb") as file, mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ) as dump:
        if dump[:4] != b"MDMP":
            raise ValueError("Invalid WER minidump")
        count, directory = struct.unpack_from("<II", dump, 8)
        streams = {kind: offset for kind, _, offset in
                   (struct.unpack_from("<III", dump, directory+12*i) for i in range(count))}
        _, flags, pid, started = struct.unpack_from("<4I", dump, streams[15])
        if flags & 3 != 3 or pid != trace.pid or started != trace.birth//10000000-11644473600:
            raise ValueError("WER PID or creation time differs from trace")
        thread, _, code = struct.unpack_from("<III", dump, streams[6])
        fault, = struct.unpack_from("<Q", dump, streams[6]+24)
        module_count, = struct.unpack_from("<I", dump, streams[4])
        for i in range(module_count):
            at = streams[4]+4+108*i
            image, size, _, _, name_at = struct.unpack_from("<QIIII", dump, at)
            if image <= fault < image+size:
                length, = struct.unpack_from("<I", dump, name_at)
                name = dump[name_at+4:name_at+4+length].decode("utf-16-le").replace("\\","/").split("/")[-1]
                return dict(thread=thread, code=hex(code), module=name, rva=hex(fault-image))
        return dict(thread=thread, code=hex(code), module=None, rva=None)


def native_events(status, encounter):
    events = {e["sequence"]: e for e in status.get("encounterOutcome", {}).get("encounters", [])}
    row = events.get(encounter)
    if row is None:
        return None
    return dict(map=row["map"], ticks={name:row["events"][name]["first"]["tick"] for name in OUTCOMES
                                      if name in row["events"]})


def reported_group_stops(path):
    """Recover a live retail reporter's nested exception from a captured worker stack."""
    if not path.is_file():
        return None
    found = []
    with path.open("rb") as file, mmap.mmap(file.fileno(),0,access=mmap.ACCESS_READ) as dump:
        count, directory = struct.unpack_from("<II",dump,8)
        streams = {kind:offset for kind,_,offset in
                   (struct.unpack_from("<III",dump,directory+12*i) for i in range(count))}
        base, = struct.unpack_from("<Q",dump,streams[4]+4)
        stop = base+0x15be9ea
        record = struct.pack("<IIQQ",0x80000003,0,0,stop)
        threads, = struct.unpack_from("<I",dump,streams[3])
        for n in range(threads):
            entry = streams[3]+4+n*48
            tid, = struct.unpack_from("<I",dump,entry)
            bottom,size,offset = struct.unpack_from("<QII",dump,entry+24)
            stack = dump[offset:offset+size]
            if record not in stack or b"m_stack[depth].m_pushCount > 0" not in stack:
                continue
            at = stack.find(struct.pack("<Q",stop))
            while at>=0:
                ctx = at-248  # AMD64 CONTEXT.Rip
                if ctx>=0:
                    flags, = struct.unpack_from("<I",stack,ctx+48)
                    regs = struct.unpack_from("<17Q",stack,ctx+120)
                    if flags&0x100003==0x100003 and regs[13]==base+0x8e04dc8 and regs[15]==2:
                        sp = regs[4]-bottom
                        row = dict(tid=tid,code="0x80000003",rva="0x15be9ea",group=regs[15],slot=regs[7])
                        if 0<=sp<=size-0x60 and struct.unpack_from("<Q",stack,sp+0x58)[0]==base+0xae902d:
                            row["actor"], = struct.unpack_from("<Q",stack,sp+0x38)
                            row["component"], = struct.unpack_from("<Q",stack,sp+0x50)
                        found.append(row)
                        break
                at = stack.find(struct.pack("<Q",stop),at+1)
    return found


def incident(folder, host, peer, receipt):
    start, end = receipt["gameFrameTick"], receipt["detectedTick"]
    samples = []
    for path in sorted(recording_names.recordings(folder, f"NoReturnCoop.freeze.{host.pid}.{host.birth}.{start}.*.json")):
        sample = json.loads(path.read_bytes())
        workers = [t for t in sample["threads"] if t["name"].startswith("NdJobWorkerThread ") and
                   t["name"].removeprefix("NdJobWorkerThread ").isdigit()]
        def retail(t):
            return tuple(f["rva"] for f in t["frames"] if f["module"].lower()=="tlou-ii.exe")
        samples.append(dict(tick=sample["sampleTick"], frameTick=sample["gameFrameTick"], workers=len(workers),
                            ordinaryTimedWait=sum(retail(t)[:4]==WORKER_STACK for t in workers),
                            otherWorkers=[dict(tid=t["tid"], frames=[(f["module"],hex(f["rva"])) for f in t["frames"]])
                                          for t in workers if retail(t)[:4]!=WORKER_STACK],
                            gameLoopPollTids=[t["tid"] for t in sample["threads"] if 0x2b1bc0 in retail(t)],
                            reportedGroupStops=reported_group_stops(path.with_suffix(".dmp"))))
    signed = {r.v[0]: r for r in peer.control if r.kind==1 and r.flags&255==1}
    accepted = [r for r in host.control if r.kind==2 and r.flags&255==1 and
                start<=r.v[1]<=end and r.v[2]&0xffffffff==3]
    matched = [(r,signed[r.v[0]]) for r in accepted if r.v[0] in signed and signed[r.v[0]].v[2]==r.v[2]]
    seq = [r.v[0] for r,_ in matched]
    qpc = [r.q for _,r in matched]
    frozen = len(samples)>=2 and len({s["tick"] for s in samples})>=2 and all(
        s["frameTick"]==start and s["ordinaryTimedWait"] and s["gameLoopPollTids"]
        for s in samples)
    return dict(encounter=hex(receipt["marker"]["encounter"]), frame=receipt["marker"]["frameSerial"],
                frameTick=start, detectedTick=end, samples=samples, acceptedGuestStates=len({r.v[0] for r in accepted}),
                firstAccepted=min((r.v[0] for r in accepted),default=None), lastAccepted=max((r.v[0] for r in accepted),default=None),
                matchedGuestStates=len(set(seq)),
                firstSequence=min(seq,default=None), lastSequence=max(seq,default=None),
                peerIntervalSeconds=(max(qpc)-min(qpc))/peer.freq if qpc else None,
                assessment="host frame stalled while peer state advanced" if frozen and len(set(seq))>=2 else
                           "host frame stalled with authenticated peer traffic" if frozen and accepted else
                           "host frame stalled" if frozen else "unmeasured")


def compare(session, host_pid, guest_pid, encounter, host_seat="LAN", guest_seat="PC1"):
    host_folder, guest_folder = session/host_seat, session/guest_seat
    host, hs = load_launch(host_folder,host_pid)
    peer, gs = load_launch(guest_folder,guest_pid)
    if hs["role"]!="host" or gs["role"]!="guest" or (host.plugin,host.image)!=(peer.plugin,peer.image):
        raise ValueError("Expected opposite seats on the same binary pair")
    host_rooms = {room for k,room in host.rooms.items() if host.room_roles[k]==1}
    guest_rooms = {room for k,room in peer.rooms.items() if peer.room_roles[k]==2}
    if not host_rooms.intersection(guest_rooms):
        raise ValueError("No matching signed room in both trace headers or retained edges")
    incidents = []
    for path in sorted(recording_names.recordings(host_folder, f"NoReturnCoop.hang.{host_pid}.*.json")):
        rec = json.loads(path.read_bytes())
        if rec["marker"]["encounterSequence"]==encounter and rec["dumpState"]!="receipt-only":
            incidents.append(incident(host_folder,host,peer,rec))
    physical = {seat:native_events(status,encounter) for seat,status in ((host_seat,hs),(guest_seat,gs))}
    rows = list(physical.values())
    completed = all(rows) and rows[0]["map"]==rows[1]["map"] and all(
        all(k in row["ticks"] for k in OUTCOMES) and list(row["ticks"].values())==sorted(row["ticks"].values())
        for row in rows)
    return dict(hostPid=host.pid,guestPid=peer.pid,encounter=encounter,pluginSha256=host.plugin,
                incidents=incidents,guestWer=crash(guest_folder,peer),nativeEvents=physical,
                pairedCompletion="observed" if completed else "unmeasured")


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("session",type=Path)
    cli.add_argument("host_pid",type=int)
    cli.add_argument("guest_pid",type=int)
    cli.add_argument("encounter",type=int)
    cli.add_argument("--host-seat",default="LAN")
    cli.add_argument("--guest-seat",default="PC1")
    a=cli.parse_args()
    print(json.dumps(compare(a.session,a.host_pid,a.guest_pid,a.encounter,a.host_seat,a.guest_seat),indent=2))
