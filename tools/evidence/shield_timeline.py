"""Read two shield.v2 files. Local intervals always print, even without a peer."""
import collections, json, math, struct, sys
from pathlib import Path

ROW = struct.Struct("<12Q4I48s")
MAGIC = 0x32444c45494853
Event = collections.namedtuple("Event", "tick scope frame actor peer a b c d e f g kind gen flags valid payload")
KINDS = "invalid room physical victim player writer gun stage owner received request returned commit".split()
TRI = ["unknown", "no", "yes"]
SETTERS = ("frame", "world pose", "local pose", "world rotation", "local rotation", "world position", "local position", "matrix translation", "navigation pose")
RESULT = ("unknown","returned","player replay suppressed","replay gate refused","guest discharge suppressed","guest launch suppressed","guest attempt suppressed","launch consumed","launch unconfirmed","launch refused")
def sid(name):
    value = 14695981039346656037
    for byte in name.encode():
        value = ((value ^ byte) * 1099511628211) & ((1 << 64)-1)
    return value

GRABS = {sid("meatshield-"+family+"-grab"+direction+ending) for family in ("knee","stealth-attack")
         for direction in ("","-left","-right","-forward","-back","-front") for ending in ("","-intro")}

def read(path):
    data = Path(path).read_bytes()
    records = [Event(*v) for v in ROW.iter_unpack(data[:len(data)//ROW.size*ROW.size])]
    checks = [(i,r) for i,r in enumerate(records) if r.kind==12 and r.scope==MAGIC]
    if not checks or checks[0][0]: raise ValueError("missing shield.v2 header")
    end,h = checks[-1]
    print(path, dict(written=h.frame, filtered=h.a, queueLost=h.actor, unreadable=h.peer, missed=h.b,
                     truncated=h.c, diskLost=h.d, closed=bool(h.flags), sparseBudget=len(data)>=60000000, capReached=len(data)>=64000000, partialBytes=len(data)%ROW.size), file=sys.stderr)
    rows = [(i>end,r) for i,r in enumerate(records) if 0<r.kind<12]
    intervals, active = [], {}
    for provisional,r in sorted(rows,key=lambda item:item[1].valid>>4):
        room = (r.a,r.b,r.c,r.d,r.flags,r.e) if r.kind==1 else None
        if r.scope not in active or (room and active[r.scope]["room"]!=room):
            active[r.scope] = dict(id=len(intervals),room=room,scope=r.scope,rows=[])
            intervals.append(active[r.scope])
        try: active[r.scope]["rows"].append(decode(r,provisional))
        except (IndexError,struct.error): print(path,"unreadable row",r.scope,r.valid>>4,file=sys.stderr)
    for part in intervals: prepare(part)
    return intervals

def decode(r,provisional):
    f,k = r.flags,r.kind
    out = dict(tick=r.tick,order=r.valid>>4,kind=KINDS[k],actor=r.actor,gen=r.gen)
    if provisional: out["provisional"]=True
    def point(i):
        if r.valid>>i&1: return struct.unpack_from("<3f",r.payload,12*i)
    def text(raw): return raw.split(b"\0")[0].decode(errors="replace")
    if k==1: out.update(loss=[r.f,r.g,r.peer],frame=r.frame)
    if k==2: out.update(stock=TRI[f],holder=r.a,link=r.b,frame=r.frame)
    if k==3:
        out.update(peer=r.peer,key=(r.f,r.g),frame=r.frame,flag=TRI[f&3],npc=TRI[f>>2&3],alive=bool(f&16),
                   visible=bool(f&32),behavior=r.a if f&64 else None,action=r.b or None,active=bool(f&256),
                   actionBits=[bool(f&512),bool(f&1024)] if f&128 else None,localTarget=bool(f&2048),
                   body=point(0),rig=point(1),wire=point(2),ageMs=r.d if r.d<2**63 else None,sourceGen=r.e)
    if k==4: out.update(physical=bool(f&1),body=point(0),rig=point(1),visible=bool(f&4) if f&2 else None,frame=r.frame)
    if k in (5,6,11): out.update(call=r.a,serial=r.b or None)
    if k==5:
        i=f&15
        args=struct.unpack_from("<%df"%(r.valid&15),r.payload)
        out.update(setter=SETTERS[i],space="bound" if not i and not f&32 else "local" if i in (2,4,6) else "world",
                   ordinaryRequest=bool(f&16),worldComparable=bool(f&32 or i in (1,5,7,8)),argument=args if args and all(map(math.isfinite,args)) else None)
    if k in (6,7): out.update(label=text(r.payload[:20]),detail=text(r.payload[20:]))
    if k==7: out.update(peer=r.peer,wire=r.a,episode=r.b,phase=r.c,move=r.d,arrival=r.e,ended=bool(f),key=(r.f,r.g))
    if k in (8,9,10): out.update(seq=(r.c,r.a),received=r.b,position=point(0),cached=bool(f))
    if k==11: out.update(result=RESULT[f])
    return out

def prepare(part):
    calls, pending, attempts = {}, collections.defaultdict(list), {}
    grabs = part["grabs"] = []
    hold = None
    for r in part["rows"]:
        k,t,life = r["kind"],r["tick"],(r["actor"],r["gen"])
        if k in ("gun","writer"): calls[r["call"]]=r; r["returned"]=None
        if k=="returned" and r["call"] in calls and not r.get("provisional"):
            call=calls[r["call"]]
            call.update(returned=t,result=r["result"],serial=r["serial"] or call["serial"])
            if call["kind"]=="writer": pending[life].append(call)
        if k=="victim":
            writers=sorted(pending.pop(life,[]),key=lambda c:c["order"])
            r["candidateCalls"]=[c["call"] for c in writers]
            for c in writers:
                c.update(nextDraw=t,nextRig=r["rig"],drawVisible=r["visible"],drawProvisional=r.get("provisional",False))
                if c["argument"] and "rotation" not in c["setter"] and c["worldComparable"] and r["rig"]:
                    c["distanceM"]=math.dist(c["argument"][:3],r["rig"])
        if r.get("provisional"): continue
        stock=r.get("stock")
        if hold and ((k=="victim" and life[0]==hold["life"][0] and life!=hold["life"]) or
                     (r.get("holder") and r["holder"]!=hold["holder"]) or (stock=="yes" and life!=hold["life"])):
            hold["interrupted"]=t; hold=None
        if stock=="unknown" and hold: hold["unknown"]+=1
        if stock=="yes":
            if not hold:
                hold=dict(start=t,life=life,holder=r["holder"],unknown=0)
                grabs.append(hold)
            hold["lastYes"]=t
        elif hold and stock=="no":
            hold.update(firstNo=t,noOrder=r["order"],release=[hold["lastYes"],t]); hold=None
        if k=="stage" and r["label"]=="published" and r["move"] in GRABS and not r["ended"]:
            attempts.setdefault((r["actor"],r["peer"],r["episode"] or r["wire"]),r)
    if hold: hold["interrupted"]="interval ended"
    for (host,guest,episode),r in attempts.items():
        actor=host if part["room"] and part["room"][4] else guest
        match=[g for g in grabs if g["life"][0]==actor and "lastYes" in g and g["start"]-2000<=r["tick"]<=g["lastYes"]]
        if len(match)==1: match[0].setdefault("attempts",[]).append(episode)
        else: grabs.append(dict(start=r["tick"],life=(actor,None),attempts=[episode],stageOnly=True))

def bound(a,b):
    sent={r["seq"]:r["tick"] for r in a if r["kind"]=="owner" and not r.get("provisional")}
    return max((sent[r["seq"]]-r["received"]-32 for r in b if r["kind"]=="received" and r["seq"] in sent
                and r["received"] and not r.get("provisional")),default=None)

def summary(part,others,g):
    start=g["start"]-2000
    end=g.get("firstNo",g.get("lastYes",g["start"]))
    local=[r for r in part["rows"] if start<=r["tick"]<=end+8000]
    (a,gen),room,peers=g["life"],part["room"],[]
    conflicts=[]
    for other in others:
        if not room or not room[5] or other["room"]!=room[:4]+(1-room[4],1): continue
        lo,hi=bound(local,other["rows"]),bound(other["rows"],local)
        if lo is None or hi is None or lo> -hi: continue
        rows=[r for r in other["rows"] if start+hi<=r["tick"]<=end+8000-lo]
        def committed(records):
            return [r for r in records if r["kind"]=="victim" and not r.get("provisional")]
        ours=[r for r in committed(local) if r["actor"]==a and (not gen or r["gen"]==gen)]
        pairs={(r["peer"],r["key"]) for r in ours}
        matches=[r for r in committed(rows) if r["peer"]==a and (r["actor"],r["key"]) in pairs]
        if not matches: continue
        keys={(r["actor"],r["key"]) for r in matches}
        ours=[r for r in ours if (r["peer"],r["key"]) in keys]
        hosts,guests=(ours,matches) if room[4] else (matches,ours)
        generations={r["gen"] for r in hosts if r["gen"]}
        sources={r["sourceGen"] for r in guests if r["sourceGen"]}
        lives={(r["actor"],r["gen"]) for r in matches}
        if len(generations|sources)>1 or len(lives)>1 or len({r["gen"] for r in ours})>1:
            conflicts.append(dict(interval=other["id"],hostGenerations=sorted(generations),
                                  guestSourceGenerations=sorted(sources),peerLives=sorted(lives)))
            continue
        peers.append((other["id"],rows,lives.pop(),lo,-hi))
    def marks(rows,life,host,lo,hi):
        loss=[r["loss"] for r in rows if "loss" in r]
        result=dict(life=life,orders=[rows[0]["order"],rows[-1]["order"]] if rows else None,queueUnreadableMissed=[b-a for a,b in zip(loss[0],loss[-1])] if len(loss)>1 else None)
        request=None
        for r in rows:
            if "firstNo" not in g or r.get("provisional") or (r["actor"],r["gen"])!=life or r["tick"]+hi<end: continue
            def mark(name):
                result.setdefault(name,dict(tick=r["tick"],holderClock=[r["tick"]+lo,r["tick"]+hi],
                    overlapsNo=r["tick"]+lo<=end,order=r["order"],distanceM=None if r.get("drawProvisional") else r.get("distanceM")))
            if r["tick"]==end and lo==hi==0 and r["order"]<g["noOrder"]: continue
            if r["kind"]=="victim" and r["alive"]:
                if host and r["npc"]=="no" and not r["active"] and r["body"]: mark("eligibleHostBody")
                if r["visible"] and r["rig"]:
                    mark("visibleRig")
                    if request and request["worldComparable"] and "requestToVisibleRigM" not in result:
                        result["requestToVisibleRigM"]=math.dist(request["argument"][:3],r["rig"])
                        result["requestToVisibleRigDraw"]=dict(tick=r["tick"],order=r["order"])
            if not host and not request and r.get("ordinaryRequest") and "rotation" not in r["setter"] and r["argument"]:
                request=r
                mark("ordinaryGuestRequest")
        return result
    out=dict(grab=g,interval=part["id"],local=marks(local,g["life"],room and room[4],0,0),peerInterval=None)
    if conflicts: out["identityConflicts"]=conflicts
    elif len(peers)==1:
        i,rows,life,lo,hi=peers[0]
        out.update(peerInterval=i,offsetMs=[lo,hi],peer=marks(rows,life,not room[4],lo,hi))
    return out

def main(paths):
    print("Candidate calls cover seven transform setters, observed rig matrices and host navigation. Unbound and direct memory writes are outside coverage. A missing return is unknown.",file=sys.stderr)
    sides=[]
    for path in paths:
        try: sides.append(read(path))
        except (OSError,ValueError) as error:
            print(path,error,file=sys.stderr)
            sides.append([])
    for side,parts in enumerate(sides):
        for p in parts:
            print(json.dumps(dict(side=side,interval=p["id"],scope=p["scope"],room=p["room"])))
            for g in p["grabs"]: print(json.dumps(summary(p,sides[1-side],g)))
            for r in p["rows"]: print(json.dumps(r,allow_nan=False))
if __name__=="__main__": main(sys.argv[1:])
