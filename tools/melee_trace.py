"""Compare the two closed-game melee trace mappings collected by session_digest.py."""
import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import csv
from dataclasses import dataclass
from hashlib import sha256
import json
import math
from pathlib import Path
import re
import struct
import sys

MAGIC = 0x3135323254524D4E
VERSION = 1
HEADER = 800
CASE_ROWS = 512
CASE_WIDTH = 96
TAPS = ["Intent","ScriptFind","AiFind","AutoFind","AttackFind","ReactionFind","ManualFind","PrepareRows","Commit","ScriptCommit","AiCommit","AutoCommit","AnimBegin","ControllerStart","ControllerEnd","Dispatch","Eligible","Radius","TakeHit","Reaction","Damage","InfectedResponse","BaseResponse","Predict","Health","SetHealth","PlayerHit","Mash","ResetPlayer","Removal","World","Locator","Nav","ChannelLocator","Animate","Duration","Phase","StopClip","Place","BoundWorld","ObjectLocator","NativeStart"]
CTRL = ("", "send", "accepted", "rejected", "duplicate", "reset request", "reset applied",
        "scope", "socket error", "movement/second", "worker/second", "lease retry",
        "option read", "send bracket", "receive bracket", "ack bracket", "timeout", "paired", "encounter end")
REJECT = ("", "header/size", "sender/scene/flags", "hub", "authentication", "sequence",
          "fx context", "held item", "unexpected held data", "replica readiness", "partner readiness",
          "clock scene", "character/mode/body", "", "", "endpoint/inactive")
FAMILIES = {1:"knife-hit", 2:"knife-chain", 3:"finisher", 4:"infected-swing", 5:"grab-escape", 6:"rescue"}
WINDOWS = {1:"entry", 2:"first evaluated layer", 4:"full weight", 8:"contact", 16:"removal",
           32:"release", 64:"first ordinary draw", 128:"following draw"}
FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.trace\.(\d+)\.(\d+)\.bin$", re.I)
RINGS = [(4096,96)]*8+[(8192,192),(4096,48)]
V2_RINGS = [(16384,96),(6144,96)]+[(0,96)]*6+[(8192,192),(22528,48)]
TAPMASK = (1<<len(TAPS))-1
NATIVE = ["selection","commit","animation begin","evaluated draw","placement","hand-back"]
WRITERS = ["native owner","P1-AI","authored-pair","P2-stream","no new runner write","native signed",
           "final P2 runner stream","owner native ordinary evaluation","ordinary frame object locator",
           "world pose","navigation step","recent navigation","stock navigation","native navigation",
           "ordinary frame root","copy body pass","ordinary native","stock","waiting for ordinary writer","npc-teleport-to","npc teleport","respawn"]

def checksum(data):
    h = 2166136261
    for byte in data:
        h = ((h ^ byte)*16777619) & 0xffffffff
    return h

LABELS = {checksum(s.encode()):s for s in WRITERS}
def label(code):
    return LABELS.get(code, f"writer 0x{code:08x}" if code else "unobserved")

OUTCOME_LABELS = {checksum(s.encode()): s for s in (
    "native attacker tail", "attacker tail handback", "observed player attacker layer",
    'A',
    'B',
    'C',
    'awaiting bystander lease release',
    'awaiting readable controllers',
    'clear for guarded native root',
    'coalesced',
    'copy-phase-expired-unplayed',
    'encounter changed',
    'expired',
    'infected controller unreadable',
    'infected native action still active',
    'local infected has no matching native strike',
    'native',
    'native target has no confirmed physical performer',
    'original stage deadline expired',
    'participant identity unavailable or shared',
    'partner native action still active',
    'peer death preceded the queued finisher',
    "physical player performing in a stage actor's action",
    'played',
    'preserved',
    'refused',
    'signed action already playing',
    'signed phase order or actor identity changed',
    'signed solo lineage or ordered predecessor differs',
    'solo END could not release exact attacker',
    'solo END has no matching signed stage',
    'solo predecessor or physical conflict',
    'stage changed before guarded submission',
    'started',
    'target binding unavailable before script playback',
    'unconfirmed',
    'verified partner fight ready for stock transition',
    'verified signed predecessor',
    'waited',
    'waiting for exact signed native readback',
)}

def outcome_label(code):
    return OUTCOME_LABELS.get(code, f"unmapped outcome 0x{code:08x}" if code else "unobserved")

def selected_facing(edge):
    rig, frame = floats(edge.v[4])
    return dict(ordered_role=edge.flags, actor_id=edge.v[0], handle=edge.v[1], generation=edge.v[2],
                definition_clip=edge.v[3] or "", rig_yaw_deg=rig if math.isfinite(rig) else "",
                descriptor_input_yaw_deg=frame if math.isfinite(frame) else "")


def floats(word):
    return struct.unpack("<2f",struct.pack("<Q",word))

def pose(words):
    p = [v for word in words for v in floats(word)][:7]
    if len(p)!=7 or not all(map(math.isfinite,p)): return None
    norm = sum(x*x for x in p[3:])
    return p if .94 <= norm <= 1.06 else None

def put_csv(path, rows, fields=None):
    path.parent.mkdir(parents=True,exist_ok=True)
    fields = list(fields or dict.fromkeys(k for row in rows for k in row)) or ["result"]
    with path.open("w", encoding="utf-8",newline="") as stream:
        w=csv.DictWriter(stream,fieldnames=fields,extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)

@dataclass
class Row:
    lane:int
    seq:int
    kind:int
    flags:int
    q:int
    frame:int
    scope:int
    call:int
    parent:int
    v:tuple

class Trace:
    def __init__(self,path,seat,manifest_hash=None):
        self.path,self.seat=path,seat
        data=path.read_bytes()
        self.digest=sha256(data).hexdigest()
        if manifest_hash and manifest_hash!=self.digest: raise ValueError("collector SHA-256 mismatch")
        if len(data)<HEADER: raise ValueError("incomplete header")
        magic,version,size,self.pid,self.birth,self.freq,self.base=struct.unpack_from("<QII4Q",data)
        self.version=version
        rings=RINGS if version==1 else V2_RINGS
        case_rows=CASE_ROWS if version==1 else 1024
        if magic!=MAGIC or version not in (1,2) or size!=HEADER:raise ValueError(f"unsupported header {magic:x}/{version}/{size}")
        if not self.freq or len(data)!=size+sum(n*w for n,w in rings)+case_rows*CASE_WIDTH+8:raise ValueError("invalid frequency or mapping length")
        match=FILE.fullmatch(path.name)
        if match and (int(match[1]),int(match[2]))!=(self.pid,self.birth):raise ValueError("process identity differs from filename")
        self.plugin,self.image=(data[a:a+64].decode("ascii") for a in (48,112))
        if not all(re.fullmatch("[0-9a-f]{64}",h) for h in (self.plugin,self.image)):raise ValueError("invalid binary hash in header")
        self.verified,self.enabled,self.requested,self.role,hb,gb,run,enc,scope,self.ends,self.clean=struct.unpack_from("<11Q",data,176)
        if self.enabled&~(self.requested&self.verified) or (self.enabled|self.requested|self.verified)&~TAPMASK:
            raise ValueError("inconsistent tap masks")
        self.excess,self.limited,self.mail_lost,self.queued,self.drained,self.native,self.bystander=struct.unpack_from("<7Q",data,264)
        self.rings=[];self.loss=[];self.edges=[];self.control=[];self.poses=[];self.rooms={}
        self.room_roles={}
        if scope and hb and gb and run and enc:self.rooms[scope]=(hb,gb,run,enc);self.room_roles[scope]=self.role
        offset=size
        for lane,(capacity,width) in enumerate(rings):
            owner,write,high,drops,first,last=struct.unpack_from("<6Q",data,320+48*lane)
            self.rings.append((owner,write,high,drops))
            if high!=min(write,capacity) or (write and not owner) or drops<max(0,write-capacity):
                self.loss.append(f"ring {lane} counters inconsistent with published slots")
            if version==2 and write>capacity:
                self.loss.append(f"ring {lane} capacity exhausted, rejected {first}..{last}")
            if version==1 and write>capacity:
                self.loss.append(f"ring {lane} overwritten 1..{write-capacity}")
                if (first,last)!=(1,write-capacity):self.loss.append(f"ring {lane} lost interval header disagrees")
            skipped=drops-max(0,write-capacity)
            if skipped>0:self.loss.append(f"ring {lane} {skipped} admissions dropped")
            start_serial=max(1,write-capacity+1) if version==1 else 1
            end_serial=write if version==1 else min(capacity,write)
            for serial in range(start_serial,end_serial+1):
                start=offset+((serial-1)%capacity)*width;raw=data[start:start+width]
                seq,check,kind,flags,tick=struct.unpack_from("<QIHHQ",raw)
                if seq!=serial or checksum(raw[12:])!=check or not tick:
                    self.loss.append(f"ring {lane} invalid/uncommitted slot {serial}");continue
                vals=struct.unpack_from("<"+"Q"*((width-24)//8),raw,24)
                if lane<8:
                    rec=Row(lane,seq,kind,flags,tick,*vals[:4],vals[4:])
                    rec.thread=(rec.frame>>32) if version==2 else owner
                    if version==2:rec.frame&=0xffffffff
                    self.edges.append(rec)
                    if kind==1 and rec.scope and all(rec.v[:4]):
                        room=rec.v[:4]
                        if rec.scope in self.rooms and self.rooms[rec.scope]!=room:raise ValueError("ambiguous local scope")
                        self.rooms[rec.scope]=room;self.room_roles[rec.scope]=flags
                    if 512<kind<512+len(CTRL):
                        self.control.append(Row(lane,seq,kind-512,flags,tick,rec.frame,rec.scope,0,0,rec.v[:3]))
                elif lane==8:self.poses.append(Row(lane,seq,kind,flags,tick,0,0,0,0,vals))
                else:self.control.append(Row(lane,seq,kind,flags,tick,0,0,0,0,vals))
            offset+=capacity*width
        self.gap_windows=[]
        for lane in range(9):
            ordered=sorted((r for r in (self.edges if lane<8 else self.poses) if r.lane==lane),key=lambda r:r.seq)
            if ordered and (ordered[0].seq>1 or (self.rings[lane][1] and not ordered[0].q)):
                self.gap_windows.append((0,ordered[0].q))
            for left,right in zip(ordered,ordered[1:]):
                if right.seq!=left.seq+1:self.gap_windows.append((left.q,right.q))
            if ordered and ordered[-1].seq!=self.rings[lane][1]:self.gap_windows.append((ordered[-1].q,float("inf")))
            if not ordered and self.rings[lane][1]:self.gap_windows.append((0,float("inf")))
        self.ledger={};self.uncounted=struct.unpack_from("<Q",data,offset+case_rows*CASE_WIDTH)[0]
        for i in range(case_rows):
            token,scope,host,guest,ep,ch,stages,poses,first_lane,first_seq,last_lane,last_seq=struct.unpack_from("<12Q",data,offset+i*CASE_WIDTH)
            if not token:continue
            if token!=2 or first_lane>=10 or last_lane>=10 or ch>1 or not all((scope,ep,first_seq,last_seq)):
                self.loss.append(f"invalid or partially committed case counter {i}");continue
            key=(scope,host,guest,ep,ch)
            if key in self.ledger:self.loss.append(f"duplicate published case counter {i}")
            self.ledger[key]=(stages,poses,first_lane,first_seq,last_lane,last_seq)
        if self.uncounted:self.loss.append(f"{self.uncounted} unadmitted case counters")
        if self.excess:self.loss.append(f"{self.excess} unassigned producer observations")
        if self.limited:self.loss.append(f"{self.limited} capped frames")
        if self.mail_lost or self.drained!=self.queued:self.loss.append(f"pose mailbox lost {self.mail_lost}, undrained {self.queued-self.drained}")
        self.edges.sort(key=lambda r:(r.q,r.lane,r.seq))
        self.control.sort(key=lambda r:(r.q,r.lane,r.seq))
        self.samples=self.snapshots()
        self.clock_anchors=sorted((r.q,r.v[0]) if r.kind==17 else (r.q,r.v[4]) for r in self.edges if (r.kind==17 and r.v[0]) or (r.kind==1 and r.v[4]))
        observed=Counter((r.scope,r.v[3],r.v[4],r.v[1],r.flags&1) for r in self.edges if r.kind==2)
        snapshots=Counter((p["scope"],p["host"],p["guest"],p["episode"],p["channel"]) for p in self.samples if p["episode"])
        self.censored={}
        for key,(n,p,fl,fs,ll,ls) in self.ledger.items():
            if observed[key]!=n or snapshots[key]!=p or (version==1 and any(self.rings[l][1]-rings[l][0]>=s for l,s in ((fl,fs),(ll,ls)))):
                self.censored[key]="published case counts exceed intact stage or pose evidence"
        # A capped producer cannot identify every omitted call. Conservatively exclude geometry for that process.
        self.incomplete=bool(self.uncounted or any("counters inconsistent" in e or "case counter" in e for e in self.loss))
        for key,why in self.censored.items():self.loss.append(f"case {key} | {why}")
        by_body=defaultdict(list)
        for p in self.samples:by_body[p["scope"],p["channel"],p["wire"],p["entity"],p["generation"]].append(p)
        for records in by_body.values():
            origins=[p["render"] for p in records if p["mask"]&64]
            for p in records:
                if p["mask"]&128 and len(origins)==1 and p["render"]-origins[0] in (1,2):
                    p["ordinary_index"]=p["render"]-origins[0]

    @property
    def identity(self):return (self.seat,self.pid,self.birth)

    def snapshots(self):
        samples=[]
        for i,a in enumerate(self.poses):
            if a.flags!=0:
                if i==0 or self.poses[i-1].flags!=0:self.loss.append(f"pose orphan continuation at {a.seq}")
                continue
            b=self.poses[i+1] if i+1<len(self.poses) else None
            if not b or (a.kind,b.kind,b.flags,b.seq,b.v[0],a.v[1],b.v[1],b.q)!=(13,13,1,a.seq+1,a.v[0],2,2,a.q):
                self.loss.append(f"pose incomplete snapshot {a.v[0]} at {a.seq}");continue
            _,_,scope,wire,episode,move,spawn,host,guest,occ,ch,ticket,stage,render,role,entity,gen,mask,writer,reason,uptime=a.v
            if role>1 or not render or not gen or not entity or not self.rooms.get(scope):continue
            rig=pose(b.v[6:10])
            if not rig: self.loss.append(f"pose invalid rig at {a.seq}");continue
            phase,weight=floats(b.v[4])
            samples.append(dict(scope=scope,room=self.rooms[scope],channel=ch,wire=wire,episode=episode,move=move,spawn=spawn,
                host=host,guest=guest,occ=occ,ticket=ticket,stage=stage,render=render,role=role,entity=entity,generation=gen,
                mask=mask,pair_wire=b.v[14],writer=label(writer),reason=reason,clip=b.v[3],phase=phase if b.v[3] and phase>=0 else None,
                weight=weight if b.v[3] and weight>=0 else None,body=b.v[2],q=a.q,uptime=uptime,rig=rig,
                destination=pose(b.v[10:14]) if b.v[5] else None))
        return samples

def controls(traces):
    brackets=defaultdict(lambda:defaultdict(list));timeline=[]
    for t in traces:
        room=();interval=0
        for r in t.control:
            a,b,c=r.v;kind=r.kind
            if kind==17:interval+=1;room=()
            if kind==7:room=(a,b,c&0xffffffff,c>>32)
            room_for_event=t.rooms.get(r.scope,room) if r.scope else room
            text=CTRL[kind] if 0<kind<len(CTRL) else f"control {kind}"
            detail=""
            if kind in (1,2):detail={1:"state",2:"Leave",3:"LeaveAck"}.get(r.flags&255,"unknown")
            elif kind in (3,4):detail=REJECT[r.flags&255] if (r.flags&255)<len(REJECT) else "unknown"
            elif kind==8:detail=f"socket result {a}, code {b}, context {c}"
            elif kind in (5,6):detail=f"reason/flags {r.flags}, SeenAt or request {a}, time {b}, failure {c}"
            elif kind==16:detail=f"SeenAt {a}, threshold {b} ms, now {c} ms"
            elif kind==10:detail=f"longest loop {1000*a/t.freq:.3f} ms, {b} loops, SeenAt {c}"
            elif kind==9:detail=f"{'commands' if r.flags else 'states'} sent {a}, received {b}"
            elif kind==12:detail=f"option read {1e6*a/t.freq:.2f} us"
            send_bytes=(b&0xffffffff) if kind==1 else None
            if send_bytes==0xffffffff:send_bytes=-1
            send_error=(b>>32) if kind==1 else None
            if kind==8:detail=f"WSA {a}, datagram bytes {b}, operation {r.flags}"
            timeline.append(dict(send_bytes=send_bytes,socket_error=send_error,peer=t.seat,pid=t.pid,birth=t.birth,interval=interval,room=room_for_event,qpc=r.q,
                seconds=r.q/t.freq,event=text,flags=r.flags,a=a,b=b,c=c,detail=detail))
            if kind in (13,14,15) and room_for_event and all(room_for_event[:2]):
                key=(room_for_event,r.flags,a,c)
                brackets[key][kind].append((t.identity,interval,r.q/t.freq))
            if kind==6:room=()
    groups=defaultdict(list);ambiguous=0
    for key,events in brackets.items():
        if any(len(events[k])!=1 for k in (13,14,15)):ambiguous+=1;continue
        (sender,si,beg),(receiver,ri,rx),(acker,ai,end)=(events[k][0] for k in (13,14,15))
        if sender!=acker or si!=ai or sender[0]==receiver[0] or end<beg:ambiguous+=1;continue
        group=(tuple(key[0][:2]),(sender,si),(receiver,ri))
        if sender[0]=="PC1":sample=(rx,(beg+end)/2,(end-beg)/2)
        else:sample=((beg+end)/2,rx,(end-beg)/2);group=(group[0],group[2],group[1])
        groups[group].append(sample)
    return timeline,groups,ambiguous

def fit_clock(samples):
    """LAN QPC seconds to PC1 QPC seconds. Each matched triple supplies an RTT interval."""
    if len(samples)<2:return None
    x0=min(p[0] for p in samples)
    data=[(x-x0,y,max(.000001,u)) for x,y,u in samples]
    weights=[1/u**2 for x,y,u in data];sw=sum(weights)
    mx=sum(w*p[0] for w,p in zip(weights,data))/sw;my=sum(w*p[1] for w,p in zip(weights,data))/sw
    variance=sum(w*(p[0]-mx)**2 for w,p in zip(weights,data))
    if variance<=1e-12:return None
    slope=sum(w*(p[0]-mx)*(p[1]-my) for w,p in zip(weights,data))/variance
    if not math.isfinite(slope) or slope<=0:return None
    intercept=my-slope*mx
    uncertainty=max(abs(y-(intercept+slope*x))+u*max(1,slope) for x,y,u in data)
    return dict(count=len(samples),slope=slope,origin=x0,intercept=intercept,uncertainty=uncertainty,
                low=x0,high=max(x for x,_,_ in samples))

def ypr(p):
    x,y,z,w=p[3:]
    return math.degrees(math.atan2(2*(w*y+x*z),1-2*(x*x+y*y)))

def read_cases(t):
    tags={r.call:r for r in t.edges if r.kind==2}
    groups=defaultdict(list)
    decisions=defaultdict(list)
    tickets=defaultdict(set);routes={};entered={};exits={};links=defaultdict(set);parents={}
    calls_by_action=defaultdict(set);allocations={};anchors=defaultdict(set);roles={}
    for r in t.edges:
        if r.kind in (3,4,6,7,8,9,12,17,20):groups[r.call].append(r)
        if r.kind==10 and r.flags&8:
            token,player,infected,_,host=r.v
            for ch,wire in ((1,player),(0,infected)):
                if wire:tickets[r.scope,ch,wire,host,bool(r.flags&2) if t.version==2 else None].add(token)
        if t.version==2 and r.kind==12 and r.call and r.parent:
            channel=0 if r.flags==0x100 else 1
            decisions[r.scope,channel,r.call,r.parent,r.v[0],r.v[1]].append((r.flags,outcome_label(r.v[2]),outcome_label(r.v[3]),r.v[4]))
        if r.kind==5:routes[r.scope,r.v[0],r.v[2],r.v[3]]=r.flags&1
        if 128<=r.kind<128+len(TAPS):
            entered[r.call]=r;parents[r.call]=r.parent
            if r.parent:links[r.parent].add(r.call)
        if 256<=r.kind<256+len(TAPS):exits[r.call]=r
        if r.kind==6 and r.flags in (0,1) and r.v[2] and r.v[3]:
            roles[r.scope,r.v[2],r.v[3]]=r.flags&1
        if r.kind==20 and r.flags<30 and r.v[0] and r.v[1]:
            calls_by_action[r.scope,r.v[0],r.v[1]].add(r.call)
            if r.flags==4:allocations[r.call]=r.v[:4]
    for call,r in tags.items():
        if r.parent:anchors[call].add(r.parent)
    by_wire={(r.scope,r.flags&1,r.v[0],r.v[1]):r.call for r in tags.values() if t.version==1 or not (r.flags&2)}
    allocation_wires=defaultdict(set)
    for record in t.edges:
        if record.kind==6 and record.flags==15:
            allocation_wires[record.scope,record.v[2],record.v[3]].add((record.v[4],record.v[0],record.v[1]))
    for r in t.edges:
        if r.kind==4 and r.call in entered and entered[r.call].kind==128+TAPS.index("NativeStart"):
            tag=by_wire.get((r.scope,1,r.v[0],r.v[1]))
            if tag:anchors[tag].add(r.call)
        if r.kind==6 and r.flags==15: # Explicit signed stage/accepted allocation, produced at gameplay readback.
            tag=by_wire.get((r.scope,r.v[4],r.v[0],r.v[1]))
            allocation=(r.scope,r.v[2],r.v[3])
            if tag and len(allocation_wires[allocation])==1:anchors[tag].update(calls_by_action[allocation])
    stages=[];role_by_episode={}
    for call,r in sorted(tags.items(),key=lambda x:x[1].q):
        room=t.rooms.get(r.scope)
        order=next((x for x in groups[call] if x.kind==4),None)
        if not room or not order:
            if t.version==2:
                missing="room" if not room else "stage order"
                gap=f"missing {missing} for scope {r.scope}, channel {r.flags&1}, owner {bool(r.flags&2)}, episode {r.v[1]}, wire {r.v[0]}"
                if gap not in t.loss:t.loss.append(gap)
            continue
        wire,ep,spawn,host,guest=r.v
        move,previous,root,packed,family=order.v;index,occ=packed&0xffffffff,packed>>32
        flags=r.flags;ch=flags&1; owner=bool(flags&2)
        pair=next((x for x in groups[call] if x.kind==3),None)
        issuer=t.room_roles[r.scope] if owner else 3-t.room_roles[r.scope]
        ek=(r.scope,ch,ep,spawn,occ,host,guest,issuer)
        role=pair.flags if pair else role_by_episode.get(ek)
        if pair:role_by_episode[ek]=role
        if role is None and flags&8:role=1 # The signed infected channel identifies its attacker.
        local_tickets=tickets[r.scope,ch,wire,host,owner if t.version==2 else None]
        tokens=local_tickets-{0}
        route=routes.get((r.scope,wire,host,guest)) if (not owner or t.version==1) else None
        if role==1 and ch:route=1
        local_outcomes=decisions.get((r.scope,ch,wire,ep,host,guest),[]) if not owner else []
        case=dict(outcomes=local_outcomes,trace=t,room=room,scope=r.scope,channel=ch,wire=wire,episode=ep,spawn=spawn,occ=occ,host=host,guest=guest,
                  move=move,previous=previous,root=root,phase=index,role=role,owner=owner,issuer=issuer,ended=bool(flags&4),
                  ticket_state="allocated" if tokens else "no allocation" if 0 in local_tickets else "no ticket observed",
                  ticket=tuple(sorted(tokens)),route=route,family=family,q=r.q,call=call,pair=pair,calls=[],local={},samples=[])
        # Calls belong to a witnessed stage or its exact local allocation/generation. A shared timestamp conveys no ownership.
        seeds=set(anchors[call]);members=set()
        for seed in seeds:
            seen=set();cur=seed
            while cur and cur not in seen and cur in entered:
                seen.add(cur);members.add(cur);cur=parents.get(cur,0)
            for ancestor in tuple(seen):
                if ancestor in allocations:
                    a,g,*_=allocations[ancestor]
                    if len(allocation_wires[r.scope,a,g])==1:members.update(calls_by_action[r.scope,a,g])
            stack=[seed]
            while stack:
                node=stack.pop()
                for child in links[node]:
                    if child not in members:members.add(child);stack.append(child)
            # A physical Find completes before the sibling commit under the same witnessed intent.
            for parent in seen:
                for sibling in links[parent]:
                    if sibling in entered and TAPS[entered[sibling].kind-128].endswith("Find"):members.add(sibling)
        for cid in sorted(members,key=lambda c:entered[c].q if c in entered else 0):
            if cid not in entered:continue
            ent=entered[cid];end=exits.get(cid);tap=TAPS[ent.kind-128];details=groups[cid]
            if ent.scope!=r.scope:continue
            case["calls"].append((ent,end,details))
            chosen=next((v for v in details if v.kind==7 and v.flags==1),None)
            if tap.endswith("Find") and end and (chosen or end.v[0]==0):
                case["local"]["selection"]=(bool(end.v[0]),chosen.v[0] if chosen else 0)
            if tap=="Commit" and end and (chosen or end.v[0]==0):
                ordered=None
                if chosen:
                    gens=(chosen.v[4]&0xffffffff,chosen.v[4]>>32)
                    ids=tuple(roles.get((r.scope,s,g)) if s else "empty" for s,g in zip(chosen.v[2:4],gens))
                    if None not in ids:ordered=ids
                case["local"]["commit"]=(bool(end.v[0]),chosen.v[0] if chosen else 0,ordered)
            if tap=="AnimBegin":
                clips=[v.v[0] for v in details if v.kind==9 and v.v[0]]
                if clips:case["local"].setdefault("animation begin",[]).append((ent.flags&15,clips[0]))
        case["samples"]=[p for p in t.samples if p["room"]==room and p["channel"]==ch and p["wire"]==wire
            and (p["spawn"],p["host"],p["guest"],p["occ"])==(spawn,host,guest,occ)
            and (p["episode"]==ep or (not p["episode"] and p["ticket"] in tokens)) and (not p["ticket"] or p["ticket"] in tokens)]
        key=(r.scope,host,guest,ep,ch)
        relevant=[r.q]+[p["q"] for p in case["samples"]]+[ent.q for ent,end,details in case["calls"]]
        window=(min(relevant),max(relevant))
        gap=any(lo<=window[1] and hi>=window[0] for lo,hi in t.gap_windows)
        case["censor"]=t.censored.get(key) or ("case publication or capture incomplete" if key not in t.ledger or t.incomplete or gap else "")
        # Held-victim observation and actual release must share the local allocation, generation and scoped victim.
        allocations_for_wire={(x.v[2],x.v[3]) for x in t.edges if x.kind==6 and x.flags==15 and x.scope==r.scope
                              and x.v[:2]==(wire,ep) and x.v[4]==ch}
        held={(x.call,x.parent) for x in t.edges if x.kind==20 and x.flags==30 and x.scope==r.scope
              and x.v[:2]==(host,guest) and (x.call,x.parent) in allocations_for_wire}
        case["rescue"]=[x for x in t.edges if x.kind==20 and x.flags==31 and x.scope==r.scope
                        and x.v[:2]==(host,guest) and (x.call,x.parent) in held]
        case["grab_held"]=bool(held)
        stages.append(case)
    return stages

def identity(c):
    # All addresses, per-process allocation counters and local scope numbers stay on their own PC.
    if c["trace"].version==2:
        return (c["room"],c["channel"],c["spawn"],c["occ"],c["host"],c["guest"],c["issuer"],
                c["episode"],c["root"],c["phase"],c["previous"],c["wire"],c["ended"],c["move"])
    return (c["room"],c["channel"],c["spawn"],c["occ"],c["host"],c["guest"],c["role"],c["episode"],c["root"],c["phase"],c["previous"],c["wire"],c["ended"],c["ticket"])

def join(stages):
    out=[];sets=defaultdict(list)
    for c in stages:sets[identity(c)].append(c)
    for key,rows in sets.items():
        owners=[c for c in rows if c["owner"]];observers=[c for c in rows if not c["owner"]]
        if (len(owners)==len(observers)==1 and
                (owners[0]["trace"].version==2 or (key[6] is not None and len(key[-1])<=1 and
                 (key[-1] or observers[0]["route"]==0 or not key[1]))) and
                owners[0]["trace"].seat!=observers[0]["trace"].seat and
                owners[0]["trace"].plugin==observers[0]["trace"].plugin and owners[0]["trace"].image==observers[0]["trace"].image):
            out.append((owners[0],observers[0],"matched"))
        else:
            reason="missing peer or signed role/ticket" if len(rows)==1 or key[6] is None else "ambiguous identity or incompatible binaries"
            out.extend((c,None,reason) if c["owner"] else (None,c,reason) for c in rows)
    return out

def metric(a,b):
    position=math.dist(a[:3],b[:3]);yaw=abs((ypr(a)-ypr(b)+180)%360-180)
    return position,yaw,position<=.30 and yaw<=15

def relative(player,infected):
    v=[b-a for a,b in zip(player[:3],infected[:3])]
    facing=math.radians(ypr(player));side=v[0]*math.cos(facing)-v[2]*math.sin(facing)
    return v,side

def earliest(case,flag,role):
    if not case:return None
    items=[p for p in case["samples"] if p["role"]==role and p["mask"]&flag]
    return min(items,key=lambda p:(p["render"],p["q"])) if items else None

def clock_text(x):
    return "" if x is None else f"{x:.3f}"

def case_results(owner,observer,wounds):
    differences={};covered=set();rows=[]
    for boundary in NATIVE[:3]:
        a,b=owner["local"].get(boundary),observer["local"].get(boundary)
        if a is None or b is None:continue
        if boundary=="animation begin":
            def canonical(values,c):
                # Physical/copy come from opposite seats for the same player. Infected has its own subject.
                return tuple((("infected" if role==3 else "player"),clip) for role,clip in values)
            a,b=canonical(a,owner),canonical(b,observer)
        if boundary=="commit" and (a[-1] is None or b[-1] is None):
            if a[:2]!=b[:2]:differences[boundary]="constructor acceptance or move differs"
            continue
        covered.add(boundary)
        if a!=b:differences[boundary]=f"{a} / {b}"
    local_tickets=owner["trace"].version==observer["trace"].version==2
    for flag,name in WINDOWS.items():
        pair_data=[[],[]]
        for role in (0,1):
            a,b=earliest(owner,flag,role),earliest(observer,flag,role)
            if flag==4 and b and b["pair_wire"] and not a:
                candidates=[p for p in owner["samples"] if p["role"]==role and p["pair_wire"]==b["pair_wire"] and (local_tickets or p["ticket"]==b["ticket"]) and p["phase"] is not None]
                if len(candidates)==1:a=candidates[0]
            row=dict(window=name,actor=("player","infected")[role],eligible=0)
            if a:row.update(owner_qpc=a["q"],owner_weight=a["weight"],owner_pair_wire=a["pair_wire"],owner_destination=a["destination"],owner_rig=a["rig"],owner_render=a["render"],owner_clip=a["clip"] or "",owner_writer=a["writer"],owner_phase=a["phase"],owner_generation=a["generation"])
            if b:row.update(observer_qpc=b["q"],observer_weight=b["weight"],observer_pair_wire=b["pair_wire"],observer_destination=b["destination"],observer_rig=b["rig"],observer_render=b["render"],observer_clip=b["clip"] or "",observer_writer=b["writer"],observer_phase=b["phase"],observer_generation=b["generation"])
            if a and b:
                for dest,p in zip(pair_data,(a,b)):dest.append(p)
                boundary="hand-back" if flag in (32,64,128) else "placement"
                phase_match=(a["phase"] is not None and b["phase"] is not None and abs(a["phase"]-b["phase"])<1e-5) or (flag in (1,8,16,32,64,128) and a["phase"] is None and b["phase"] is None and a["stage"]==b["stage"])
                phase_match=phase_match or bool(a["pair_wire"] and a["pair_wire"]==b["pair_wire"] and (local_tickets or (a["ticket"] and a["ticket"]==b["ticket"])))
                if owner["censor"] or observer["censor"]:
                    row["coverage"]=owner["censor"] or observer["censor"]
                elif not phase_match:
                    row["coverage"]="different evaluated phases"
                elif flag==128 and (not a.get("ordinary_index") or a.get("ordinary_index")!=b.get("ordinary_index")):
                    row["coverage"]="following draw index unavailable"
                else:
                    distance,yaw,passed=metric(a["rig"],b["rig"])
                    row.update(eligible=1,position_m=round(distance,5),yaw_deg=round(yaw,4),passed=int(passed))
                    row["coverage"]="matched signed boundary"
                    if owner["trace"].limited or observer["trace"].limited:
                        row["budget_note"]="sampling stopped in at least one frame on this process; earlier optional samples may be missing"
                    covered.add(boundary)
                    if not passed:differences.setdefault(boundary,f"{name}, {row['actor']}, {distance:.3f} m / {yaw:.2f} deg")
                if flag==2 and a["clip"] and b["clip"] and a["phase"] is not None and b["phase"] is not None:
                    covered.add("evaluated draw")
                    if a["clip"]!=b["clip"]:differences["evaluated draw"]=f"{row['actor']} clip {a['clip']:x} / {b['clip']:x}"
                if flag==2 and b["q"]>=observer["q"]:
                    row["receipt_to_evaluated_ms"]=round(1000*(b["q"]-observer["q"])/observer["trace"].freq,4)
            else:row["coverage"]="owner and/or observer post-pass missing"
            rows.append(row)
        if all(len(p)==2 and p[0]["render"]==p[1]["render"] for p in pair_data) and all(x["eligible"] for x in rows[-2:]):
            ov,os=relative(*(p["rig"] for p in pair_data[0]));gv,gs=relative(*(p["rig"] for p in pair_data[1]))
            rows[-1].update(owner_lateral_m=round(os,5),observer_lateral_m=round(gs,5),pair_vector_error_m=round(math.dist(ov,gv),5))
            if os*gs<0:differences.setdefault("hand-back" if flag>=32 else "placement",f"{name} is on the opposite lateral side")
    for role in (0,1):
        for index in (1,2):
            later=[[p for p in c["samples"] if p["role"]==role and p.get("ordinary_index")==index] for c in (owner,observer)]
            if not all(len(p)==1 for p in later):continue
            a,b=(p[0] for p in later)
            rows.append(dict(window=f"ordinary +{index}",actor=("player","infected")[role],owner_render=a["render"],observer_render=b["render"],
                             owner_writer=a["writer"],observer_writer=b["writer"],owner_rig=a["rig"],observer_rig=b["rig"]))
    for c in (owner,observer):
        for role in (0,1):
            samples=sorted((p for p in c["samples"] if p["role"]==role and p["mask"]&192),key=lambda p:p["render"])
            for a,b in zip(samples,samples[1:]):
                if b["render"]!=a["render"]+1 or b["generation"]!=a["generation"]:continue
                step=math.dist(a["rig"][:3],b["rig"][:3])
                if step>1:
                    rows.append(dict(window="ordinary step",actor=("player","infected")[role],peer=c["trace"].seat,
                        from_frame=a["render"],to_frame=b["render"],step_m=round(step,5),from_writer=a["writer"],to_writer=b["writer"],
                        coverage="teleport" if "teleport" in (a["writer"]+" "+b["writer"]).lower() else "over 1 m"))
    dif=next((b for b in NATIVE if b in differences),None)
    missing=[b for b in NATIVE if b not in covered]
    if owner["censor"] or observer["censor"]:
        return rows,"undetermined",owner["censor"] or observer["censor"],NATIVE
    return rows,dif or ("all six measured and matched" if not missing else "undetermined"),differences.get(dif,""),missing

def wound_records(traces):
    wounds=defaultdict(lambda:dict(source=[],host=[],bindings=[],impact=[],health_payload=[]))
    for t in traces:
        for r in t.edges:
            if r.kind not in (11,22) or not r.call or r.scope not in t.rooms:continue
            k=(*t.rooms[r.scope],r.v[0],r.v[1],r.call)
            if r.kind==11:wounds[k]["bindings"].append((r.v[2],r.v[3],r.v[4],r.flags,t.seat))
            elif r.flags in (4,5):
                x,y=floats(r.v[2]);z,dx=floats(r.v[3]);dy,dz=floats(r.v[4])
                wounds[k]["impact"].append((t.seat,"received" if r.flags==5 else "published",(x,y,z),(dx,dy,dz)))
            elif r.flags in (6,7):
                wounds[k]["health_payload"].append((t.seat,r.flags,*floats(r.v[2]),r.v[3],r.v[4]))
            elif r.flags==0:wounds[k]["source"].append((t.identity,r.q,*floats(r.v[2])))
            elif r.flags==1 and t.room_roles.get(r.scope)==1:wounds[k]["host"].append((t.identity,r.q,*floats(r.v[2])))
    return wounds

def manifest_hashes(folder):
    path=folder/"manifest.json"
    if not path.is_file():return {}
    manifest=json.loads(path.read_bytes());out={}
    for seat,pc in manifest.get("machines",{}).items():
        for record in pc.get("files",[]):
            if not isinstance(record,dict):
                continue
            name=Path(record.get("path", ""))
            if record.get("kind")=="meleeTrace" or (not record.get("kind") and FILE.fullmatch(name.name)):
                out["LAN" if seat in ("PC2","PC3") else seat,name.as_posix()]=record["sha256"]
    return out

def analyze(folder):
    traces=[];errors=[];hashes=manifest_hashes(folder);seen=set()
    manifest_path=folder/"manifest.json"
    archive=json.loads(manifest_path.read_bytes()) if manifest_path.is_file() else {}
    reference=None
    if archive.get("revision")=="r225":
        package=Path(__file__).resolve().parents[2]/"features/standalone-no-return-20261204-r225/package/MANIFEST.json"
        if package.is_file():reference=json.loads(package.read_bytes())
    for seat in ("PC1","LAN"):
        found=False
        directory=folder/seat
        if seat=="LAN" and not directory.is_dir():
            peers=[folder/name for name in ("PC2","PC3") if (folder/name).is_dir()]
            if len(peers)>1:raise ValueError("ambiguous peer folders")
            if peers:directory=peers[0]
        for f in sorted(directory.rglob("*.bin")):
            if not FILE.fullmatch(f.name):continue
            found=True
            try:
                member=(seat,f.relative_to(directory).as_posix());seen.add(member)
                if archive and member not in hashes:raise ValueError("trace absent from collector manifest")
                parsed=Trace(f,seat,hashes.get(member))
                if reference and (parsed.plugin,parsed.image)!=(reference["pluginSha256"],reference["gameSha256"]):
                    raise ValueError("binary hashes differ from the r225 release manifest")
                traces.append(parsed)
            except (OSError,ValueError,UnicodeError,struct.error) as err:errors.append(f"{seat}/{f.name} | {err}")
        if not found:errors.append(f"{seat} | no melee trace collected")
    errors.extend(f"{seat}/{name} | missing collector-listed trace" for seat,name in sorted(hashes.keys()-seen))
    timeline,brackets,ambiguous=controls(traces)
    fits={k:fit_clock(samples) for k,samples in brackets.items()}
    for row in timeline:
        row["pc1_seconds"]="";row["uncertainty_ms"]=""
        if row["peer"]=="PC1":row["pc1_seconds"]=row["seconds"]
        else:
            for k,fit in fits.items():
                if not fit or not row["room"] or tuple(row["room"][:2])!=k[0]:continue
                if k[2]!=((row["peer"],row["pid"],row["birth"]),row["interval"]):continue
                if fit["low"]<=row["seconds"]<=fit["high"]:
                    row["pc1_seconds"]=fit["intercept"]+fit["slope"]*(row["seconds"]-fit["origin"])
                    row["uncertainty_ms"]=round(1000*fit["uncertainty"],4)
    put_csv(folder/"trace-control.csv",timeline)
    raw=[]
    event_names=["","room","signed stage","signed performers","order","route","binding","descriptor","inputs","layer","ticket","wound binding",
                 "decision","geometry","ordinary","detail","count","timebase","writer","reference","actor life","pose window","source wound","selected facing"]
    for t in traces:
        for e in t.edges:
            if e.kind>=512:continue
            name=(TAPS[e.kind-128]+" enter" if 128<=e.kind<128+len(TAPS) else TAPS[e.kind-256]+" exit" if 256<=e.kind<256+len(TAPS)
                  else event_names[e.kind] if 0<e.kind<len(event_names) else str(e.kind))
            idx=bisect_right(t.clock_anchors,(e.q,float("inf")))-1
            anchor=t.clock_anchors[idx] if idx>=0 else None
            approx_ms=anchor[1]+(e.q-anchor[0])*1000/t.freq if anchor else ""
            raw.append(dict(peer=t.seat,pid=t.pid,birth=t.birth,qpc=e.q,estimated_local_uptime_ms=approx_ms,frame=e.frame,thread=getattr(e,"thread",t.rings[e.lane][0]),ring=e.lane,
                            sequence=e.seq,local_scope=e.scope,call=e.call,parent=e.parent,event=name,flags=e.flags,values=json.dumps(e.v)))
            if e.kind==23:
                raw[-1].update(selected_facing(e))
    put_csv(folder/"trace-edges.csv",raw)
    stages=[c for t in traces for c in read_cases(t)];pairs=join(stages);wounds=wound_records(traces)
    chain=defaultdict(set)
    for c in stages:
        if c["channel"] and c["family"]==1:chain[(c["room"],c["episode"],c["host"],c["guest"],c["issuer"])].add(c["phase"])
    files=defaultdict(list);calls=[];counts=defaultdict(Counter);divs=[];case_refs=defaultdict(set)
    for a,b,state in pairs:
        c=a or b;family=c["family"]
        if family==5 and any(x and x["rescue"] for x in (a,b)):family=6
        if family==1 and len(chain[c["room"],c["episode"],c["host"],c["guest"],c["issuer"]])>=3:family=2
        family=FAMILIES.get(family,"unclassified");mode={0:"native",1:"bystander"}.get(b["route"] if b else None,"unresolved")
        section=counts[mode,family];section["stages"]+=1
        key=(mode,family,"-".join(f"{n:x}" for n in (*c["room"],c["spawn"],c["occ"],c["host"],c["guest"],c["channel"],c["issuer"],c["episode"])))
        base=dict(mode=mode,family=family,episode=c["episode"],phase=c["phase"],predecessor=c["previous"],wire=c["wire"],
                  move=hex(c["move"]),host_actor=c["host"],guest_actor=c["guest"],ordered_player_role=c["role"],issuer=c["issuer"],ticket=c["ticket"],join=state,
                  owner_tickets=a["ticket"] if a else "",observer_tickets=b["ticket"] if b else "",
                  observer_ticket_state=b["ticket_state"] if b else "missing peer",
                  observer_outcomes=b["outcomes"] if b and b["outcomes"] else "no receiver decision recorded" if b else "missing peer")
        if a and b:
            metrics,div,detail,missing=case_results(a,b,wounds);section["joined"]+=1
            scored=[r for r in metrics if r.get("window") in ("entry","full weight","contact","release","first ordinary draw")]
            section["eligible"]+=sum(r.get("eligible",0) for r in scored)
            section["pass"]+=sum(r.get("passed",0) for r in scored)
            section["missing"]+=sum(r.get("eligible")==0 for r in scored)
            for peer in (a,b):
                for rel in peer["rescue"]:
                    metrics.append(dict(window="rescue release",peer=peer["trace"].seat,release_local_action=hex(rel.call),
                        release_generation=rel.parent,damage_issued=int(bool(rel.v[2])),before=rel.v[3],after=rel.v[4],
                        coverage="external death of this identified holder with physical victim in the same native action"))
        else:metrics=[{}];div,detail,missing="undetermined",state,NATIVE
        divs.append((mode,family,c["episode"],c["wire"],div,detail,", ".join(missing)))
        for row in metrics:files[key].append(dict(base,**row,first_observed_divergence=div,evidence=detail,unmeasured=" / ".join(missing)))
        case_refs[(c["room"],c["host"],c["guest"],c["episode"],c["channel"],c["wire"])].add(key)
        for case in (a,b):
            if not case:continue
            for ent,end,details in case["calls"]:
                calls.append(dict(base,pc=case["trace"].seat,pid=case["trace"].pid,process_birth=case["trace"].birth,
                    producer=case["trace"].rings[ent.lane][0],call=ent.call,parent=ent.parent,caller_rva=hex(ent.v[4]),
                    tap=TAPS[ent.kind-128],entry_qpc=ent.q,exit_qpc=end.q if end else "",returned=end.v[0] if end and end.flags&16 else "",
                    local_evidence=json.dumps([(d.kind,d.flags,d.v) for d in details],separators=(",",":"))))
    wrows=[]
    for k,d in wounds.items():
        ep=next((q[0] for q in d["bindings"] if q[0]),None)
        host_debits=sum(0<=after<before for _,_,before,after in d["host"])
        row=dict(host_id=k[-3],guest_id=k[-2],wound=k[-1],episode=ep,source_records=len(d["source"]),source_health=json.dumps(d["source"]),host_health=json.dumps(d["host"]),
                 signed_health=json.dumps(d["health_payload"]),supplied_weapon_contact_and_direction=json.dumps(d["impact"]),
                 host_measured_debits=host_debits,host_results=len(d["host"]),evidence="one" if host_debits==1 else "duplicate" if host_debits>1 else "unconfirmed")
        candidates=set()
        for bound_ep,phase,wire,_,_ in d["bindings"]:
            candidates.update(case_refs[(tuple(k[:4]),k[-3],k[-2],bound_ep,1,wire)])
        if len(candidates)==1:files[next(iter(candidates))].append(dict(window="wound",**row))
        wrows.append(row)
    put_csv(folder/"trace-wounds.csv",wrows);put_csv(folder/"trace-local-calls.csv",calls)
    linked={(r["pc"],r["pid"],r["process_birth"],r["call"]) for r in calls};unbound=[]
    for t in traces:
        for e in t.edges:
            if e.kind not in (128,128+4,128+5,128+6,128+8) or (*t.identity,e.call) in linked:continue
            unbound.append(dict(peer=t.seat,pid=t.pid,birth=t.birth,scope=e.scope,call=e.call,parent=e.parent,
                tap=TAPS[e.kind-128],qpc=e.q,caller_rva=hex(e.v[4]),first_divergence="undetermined",
                reason="no unique signed stage or accepted allocation/generation"))
    put_csv(folder/"trace-unbound-calls.csv",unbound)
    put_csv(folder/"trace-snapshots.csv",[dict(peer=t.seat,pid=t.pid,birth=t.birth,**p) for t in traces for p in t.samples])
    for (mode,family,key),rows in files.items():put_csv(folder/"trace-cases"/mode/family/(key+".csv"),rows)
    put_csv(folder/"trace-divergences.csv",[dict(mode=m,family=f,episode=e,wire=w,first_observed=d,evidence=v,unmeasured=n) for m,f,e,w,d,v,n in divs])
    out=["# Melee trace comparison","",f"{len(traces)} process mappings, {len(pairs)} signed stage comparisons and {len(files)} case files.","","## Capture integrity",""]
    out.append(f"{len(unbound)} observed intent, physical search or commit calls lack a unique signed stage. Their local identities are in trace-unbound-calls.csv.")
    out.extend("- "+e for e in errors)
    for t in traces:
        disabled=[n for i,n in enumerate(TAPS) if not t.enabled&(1<<i)]
        out += [f"- {t.seat} PID {t.pid}, birth {t.birth}, {'exit finalized' if t.clean else 'open/crash-readable header'}, SHA-256 {t.digest}.",
                f"  Plugin {t.plugin}, game {t.image}. Disabled taps {', '.join(disabled) or 'none'}.",
                f"  Records / high water / drops per ring {', '.join(f'{w}/{h}/{d}' for _,w,h,d in t.rings)}.",
                f"  Loss {', '.join(t.loss) or 'none'}. Alternated episodes recorded by host {t.native} native, {t.bystander} bystander."]
    out+=["","## Clock alignment","",f"{ambiguous} incomplete or ambiguous brackets excluded."]
    for key,fit in fits.items():
        out.append(f"- {key[1]} to {key[2]} | "+(f"{fit['count']} complete brackets, slope {fit['slope']:.9f}, uncertainty ±{1000*fit['uncertainty']:.3f} ms." if fit else "insufficient clock span."))
    if not any(fits.values()):out.append("No interval has enough matched clock brackets.")
    out+=["","## Results by route and family","","| Effective route | Family | Joined / observed stages | Both thresholds met / eligible actor windows | Missing actor windows |","|---|---|---:|---:|---:|"]
    for (m,f),n in sorted(counts.items()):out.append(f"| {m} | {f} | {n['joined']}/{n['stages']} | {n['pass']}/{n['eligible']} | {n['missing']} |")
    out+=["","## First observed divergence","","| Route | Family | Episode | Wire | First observed difference | Evidence | Unmeasured boundaries |","|---|---|---:|---:|---|---|---|"]
    for row in divs:out.append("| "+" | ".join(str(x).replace("|","/") for x in row)+" |")
    out+=["","A missing boundary leaves the earliest cause unresolved. Native addresses and generation numbers are local to each process. Distances use metres and yaw uses degrees.",
          "","## Disconnect timeline",""]
    resets=[r for r in timeline if r["event"] in ("reset request","reset applied") or (r["event"]=="timeout" and r["flags"]) or r["detail"]=="Leave"]
    if not resets:out.append("No retained Leave, timeout or reset.")
    nearby=[]
    for row in resets:
        for sample in timeline:
            local=(sample["peer"],sample["pid"],sample["birth"])==(row["peer"],row["pid"],row["birth"])
            if local:delta=sample["seconds"]-row["seconds"]
            elif sample["pc1_seconds"]!="" and row["pc1_seconds"]!="" and sample["room"] and sample["room"]==row["room"]:
                delta=sample["pc1_seconds"]-row["pc1_seconds"]
            else:continue
            if abs(delta)<=6:nearby.append(dict(sample,trigger_peer=row["peer"],reset_qpc=row["qpc"],relative_ms=round(1000*delta,3)))
        out.append(f"- {row['peer']} PID {row['pid']} QPC {row['qpc']}, {row['event']} {row['detail']}.")
    put_csv(folder/"trace-disconnect.csv",nearby)
    for t in traces:
        for room in {r["room"] for r in timeline if r["peer"]==t.seat and r["room"] and all(r["room"][:2])}:
            sent=[r for r in timeline if r["pid"]==t.pid and r["birth"]==t.birth and r["room"]==room and r["event"]=="send" and r["flags"]==1 and (r["b"]&0xffffffff)!=0xffffffff]
            received={r["a"] for r in timeline if r["peer"]!=t.seat and r["room"]==room and r["event"]=="accepted" and r["flags"]==1}
            matched=[r for r in sent if r["a"] in received]
            if not matched:continue
            last=max(matched,key=lambda r:r["a"]);missing=[r for r in sent if r["a"]>last["a"] and r["a"] not in received]
            if missing:
                outbound=min(missing,key=lambda r:r["qpc"])
                inbound=[r for r in timeline if r["peer"]==t.seat and r["pid"]==t.pid and r["birth"]==t.birth and
                         r["room"]==room and r["interval"]==outbound["interval"] and r["event"]=="accepted" and r["flags"]==1 and r["qpc"]>outbound["qpc"]]
                proof=(f" The same PC accepted reverse-direction control at QPC {inbound[0]['qpc']}, {1000*(inbound[0]['seconds']-outbound['seconds']):.2f} ms later."
                       if inbound else " Retained reverse-direction evidence does not order the two receive gaps.")
                out.append(f"- {t.seat} last acknowledged-by-receipt control sequence {last['a']}. First later successful send without a peer acceptance {outbound['a']} at local QPC {outbound['qpc']}."+proof)
    out+=["","The full timeline retains each peer's native QPC, worker and movement summaries, send results and validation reasons. Geometric windows without both eligible rigs are excluded from pass counts. Per-action CSVs are under trace-cases. Measured wound debits are in trace-wounds.csv."]
    (folder/"trace-summary.md").write_text("\n".join(out)+"\n",encoding="utf-8")
    return dict(traces=len(traces),stages=len(pairs),cases=len(files),errors=errors,matched=sum(bool(a and b) for a,b,_ in pairs),clocks=sum(bool(f) for f in fits.values()))

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("--session",type=Path,required=True)
    args=parser.parse_args()
    if not args.session.is_dir():parser.error("session directory does not exist")
    result=analyze(args.session);print(json.dumps(result,indent=2));print(args.session/"trace-summary.md")
    return 0 if result["traces"] and not result["errors"] else 2

if __name__=="__main__":sys.exit(main())
