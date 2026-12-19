"""Read two shield.v2 files. Local intervals always print, even without a peer."""
import collections, json, math, struct, sys
from pathlib import Path

ROW = struct.Struct("<12Q4I48s")
MAGIC = 0x32444c45494853
Event = collections.namedtuple("Event", "tick scope frame actor peer a b c d e f g kind gen flags valid payload")
KINDS = "invalid room physical victim player writer gun stage owner received request returned commit contact selected confirmedDeath".split()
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

PART = "unreadable empty live vacant reused retired partial changed invalid seatChanged".split()
ENDINGS = ("meatshield-death","player-end-meatshield","meatshield-player-abort","meatshield-abort")
NAMES = {sid(s):s for s in ENDINGS+("ellie-meatshield-escape-human","abby-meatshield-escape-human","melee-npc-meatshield-kick")}
for group in ("knee","stealth-attack"):
    for direction in ("","-left","-right","-forward","-back","-front"):
        for suffix in ("","-intro"):
            name="meatshield-"+group+"-grab"+direction+suffix
            NAMES[sid(name)]=name

def read(path):
    data = Path(path).read_bytes()
    records = [Event(*v) for v in ROW.iter_unpack(data[:len(data)//ROW.size*ROW.size])]
    checks = [(i,r) for i,r in enumerate(records) if r.kind==12 and r.scope==MAGIC]
    if not checks or checks[0][0]: raise ValueError("missing shield.v2 header")
    end,h = checks[-1]
    print(path, dict(written=h.frame, filtered=h.a, queueLost=h.actor, unreadable=h.peer, missed=h.b,
                     truncated=h.c, diskLost=h.d, closed=bool(h.flags), sparseBudget=len(data)>=60000000, capReached=len(data)>=64000000, partialBytes=len(data)%ROW.size), file=sys.stderr)
    if h.gen==2:
        if not h.flags or not end or records[end-1].kind!=16 or records[end-1].scope!=MAGIC:
            raise ValueError("missing shield loss table")
        table=records[end-1]
        counts=table[2:12]+struct.unpack("<6Q",table.payload)
        losses={name:counts[i] for i,name in enumerate(KINDS) if i not in (0,12)}
        if sum(losses.values())!=h.actor+h.d+h.g:
            raise ValueError("inconsistent shield loss table")
        print(dict(lostByKind=losses,lostRows=sum(losses.values()),capped=bool(h.valid)),file=sys.stderr)
    if h.gen in (1,2):
        print(dict(contention=h.e,full=h.f,historyOverflow=h.g),file=sys.stderr)
    rows = [(i>end,r) for i,r in enumerate(records) if 0<r.kind<len(KINDS) and r.kind!=12]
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
    if k==2:
        out.update(stock=TRI[f&3],holder=r.a,link=r.b,frame=r.frame,
                   family="infected" if f>>2==1 else "human" if f&3==2 else None)
        if r.c&65536:
            roles=struct.unpack("<4Q4I",r.payload)
            out.update(outer=PART[r.c&15],inner=PART[r.c>>4&15],zeroHP=TRI[r.c>>8&3],
                       controller=("unknown","empty","active")[r.g&3],action=r.d or None,
                       name=NAMES.get(r.d),generation=r.e&0xffffffff,phase=r.e>>32 if r.g&4 else None,
                       chain=[r.f,r.g>>32] if r.g&4 else None,incompleteRoles=bool(r.g&8),
                       roles=[[roles[i],roles[i+4],bool(r.g&(16<<i))] for i in range(4)])
    if k==13:
        out.update(cause=("unknown","bullet","melee","other","melee contact")[f],serial=r.a,
                   hp=struct.unpack_from("<2f",r.payload) if f in (1,2) else None)
    if k==15:
        out.update(cause=("unknown","bullet","melee")[f],serial=r.a,peer=r.peer,key=(r.f,r.g))
    if k==14: out.update(move=r.a,name=NAMES.get(r.a))
    if k==3:
        out.update(family="infected" if f&4096 else "human",peer=r.peer,key=(r.f,r.g),frame=r.frame,flag=TRI[f&3],npc=TRI[f>>2&3],alive=bool(f&16),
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
                     (r.get("holder") and r["holder"]!=hold["holder"]) or (stock=="yes" and (life!=hold["life"] or r["family"]!=hold["family"]))):
            hold["interrupted"]=t; hold=None
        if stock=="unknown" and hold: hold["unknown"]+=1
        if stock=="yes":
            if not hold:
                hold=dict(start=t,startOrder=r["order"],life=life,holder=r["holder"],family=r["family"],unknown=0)
                grabs.append(hold)
            hold["lastYes"]=t; hold["lastOrder"]=r["order"]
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
        pairs={(r["peer"],r["key"]) for r in ours if r["family"]==g.get("family","human")}
        matches=[r for r in committed(rows) if r["peer"]==a and r["family"]==g.get("family","human") and (r["actor"],r["key"]) in pairs]
        if not matches: continue
        keys={(r["actor"],r["key"]) for r in matches}
        ours=[r for r in ours if (r["peer"],r["key"]) in keys]
        hosts,guests=(ours,matches) if room[4] else (matches,ours)
        generations={r["gen"] for r in hosts if r["gen"]}
        sources={r["sourceGen"] for r in guests if r["sourceGen"]}
        lives={(r["actor"],r["gen"]) for r in matches}
        if len(keys)>1 or len(pairs)>1 or len(generations|sources)>1 or len(lives)>1 or len({r["gen"] for r in ours})>1:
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
        if not g.get("stageOnly") and sources==generations and len(sources)==1 and gen and life[1]:
            out["partner"] = partner_events(g,rows,life,lo,hi)
            if room[4]:
                confirm_deaths(out["partner"],g,local,life[0],next(iter(keys))[1])
    if not g.get("stageOnly"):
        draws=[r for r in local if r["kind"]=="victim" and r["family"]==g["family"]
               and (r["actor"],r["gen"])==g["life"] and not r.get("provisional")]
        keys={r["key"] for r in draws}
        out["occurrence"]=next(iter(keys)) if len(keys)==1 else None
        out["bound"]=bool(room and room[5] and out["occurrence"] and out["occurrence"][0] and gen)
        if not out["bound"]: out.pop("partner",None)
        out.update(ending(part,g,out.get("partner",[])))
    return out

def partner_events(g,rows,life,lo,hi):
    events=[]
    for r in rows:
        if r["kind"] not in ("contact","selected") or r.get("provisional") or (r["actor"],r["gen"])!=life: continue
        first,last=r["tick"]+lo,r["tick"]+hi
        if first>g["lastYes"] or last<g["start"]: continue
        events.append(dict(event=r.get("cause","selection"),holderClock=[first,last],hp=r.get("hp"),
                           serial=r.get("serial"),move=r.get("move"),
                           inside=g["start"]<=first and last<=g["lastYes"]))
    return events

def confirm_deaths(events,g,host_rows,guest_id,key):
    # A host wound or an unrelated corpse cannot acknowledge a guest serial.
    for e in events:
        if not e["serial"] or not e["hp"] or not e["hp"][0]>0 or e["hp"][1]!=0: continue
        hits=[r for r in host_rows if r["kind"]=="confirmedDeath" and not r.get("provisional")
              and (r["actor"],r["gen"])==g["life"] and r["peer"]==guest_id and r["key"]==key
              and r["serial"]==e["serial"] and r["cause"]==e["event"]
              and r["tick"]>=e["holderClock"][0]]
        if len(hits)==1: e["hostConfirmedAt"]=hits[0]["tick"]


def ending(part,g,events):
    signs,actions={},[]
    key=origin=None
    flag=None
    for r in part["rows"]:
        if r["order"]<g["startOrder"] or r.get("provisional"): continue
        t=r["tick"]
        if isinstance(g.get("interrupted"),int) and t>=g["interrupted"]: break
        if r["kind"]=="victim" and r["actor"]==g["life"][0] and (r["gen"]!=g["life"][1] or r["family"]!=g["family"]): break
        if r["kind"]=="victim" and (r["actor"],r["gen"])==g["life"]:
            if not r["alive"]: signs.setdefault("deadDraw",t)
            if r["flag"]=="no":
                signs.setdefault("flagClear",t if flag=="yes" else "unknown")
            if r["flag"]!="unknown": flag=r["flag"]
        if "controllerClear" in signs and r.get("physical") and r["gen"]==g["holder"] and r["body"]:
            if origin is None: origin=r["body"]
            elif math.dist(origin,r["body"])>=0.05:
                signs["firstTravel5cm"]=t
                break
        if r["kind"]!="physical": continue
        if (r["holder"] and r["holder"]!=g["holder"]) or (r["order"]>g["lastOrder"] and r["stock"]=="yes"): break
        if "controllerClear" in signs and (r.get("controller")!="empty" or r["stock"]!="no"): break
        if r.get("zeroHP")=="yes": signs.setdefault("zeroHP",t)
        if r["order"]>g["lastOrder"]:
            if r["stock"]=="unknown": signs.setdefault("unknown",t)
            for field in ("outer","inner"):
                if field in r and r[field]!="live" and (field=="outer" or r["outer"]=="live"):
                    signs.setdefault(field+"."+r[field],t)
        if "controller" not in r: continue
        sample={k:r[k] for k in ("controller","action","name","generation","phase","chain","roles","incompleteRoles")}
        if sample!=key:
            actions.append(dict(tick=t,**sample))
            key=sample
        if r["name"] in ENDINGS: signs.setdefault(r["name"],t)
        if r["order"]>g["lastOrder"] and r["controller"]=="empty": signs.setdefault("actionEmpty",t)
        if r["order"]>=g.get("noOrder",math.inf) and r["controller"]=="empty" and r["stock"]=="no":
            signs.setdefault("controllerClear",t)
    signs.setdefault("flagClear","unknown")
    candidates=[e for e in events if e["hp"] and e["hp"][0]>0 and e["hp"][1]==0]
    confirmed=[e for e in candidates if e["inside"] and e["serial"] and "hostConfirmedAt" in e
            and not any(r.get("stock")=="unknown" and not r.get("provisional")
                        and e["holderClock"][0]<=r["tick"]<=e["holderClock"][1] for r in part["rows"])]
    hit=confirmed[0]["holderClock"] if len(confirmed)==1 else None
    clear=signs.get("controllerClear")
    # The receipt identifies the kill. Neither the death time nor the
    # reason for clearing the hold can be inferred from its arrival.
    window=None
    if hit and clear is not None and clear>=g["lastYes"]:
        window=[max(0,g["lastYes"]-hit[1]),clear-hit[0]]
    return dict(signs=signs,actions=actions,zeroCandidates=candidates,
                holderRelease=[g["lastYes"],clear] if clear is not None and clear>=g["lastYes"] else None,
                cause="unknown", firstAcceptedInput=None, inputFreedom="unknown",
                confirmedKill="partner "+confirmed[0]["event"] if hit else "unknown",
                guestContact=hit, guestContactToClearanceMs=window,
                intervalDefinition="from the guest's contact to the observed clearance",
                clearanceDefinition="last linked to first empty link and empty action controller",
                guestContactToControllerClearMs=[clear-hit[1],clear-hit[0]] if hit and clear is not None else None,
                movementEvidence="5 cm body travel after empty link and controller, input acceptance unknown",
                guestContactToTravelMs=[signs["firstTravel5cm"]-v for v in reversed(hit)] if hit and "firstTravel5cm" in signs else None)

def main(paths):
    verbose="--rows" in paths
    paths=[p for p in paths if p!="--rows"]
    if len(paths)!=2: raise SystemExit("shield_timeline.py [--rows] A.bin B.bin")
    print("Candidate calls cover seven transform setters, observed rig matrices and host navigation. Unbound and direct memory writes are outside coverage. A missing return is unknown.",file=sys.stderr)
    sides=[]
    for path in paths:
        try: sides.append(read(path))
        except (OSError,ValueError) as error:
            print(path,error,file=sys.stderr)
            sides.append([])
    for side,parts in enumerate(sides):
        for p in parts:
            for g in p["grabs"]:
                if verbose or not g.get("stageOnly"):
                    result=summary(p,sides[1-side],g)
                    if not g.get("stageOnly"):
                        print(f"Side {side} victim {g['life']} holder release (ms) "
                              f"link {g.get('release') or 'unknown'}, "
                              f"link and controller {result['holderRelease'] or 'unknown'}",file=sys.stderr)
                    print(json.dumps(dict(side=side,scope=p["scope"],room=p["room"],**result),allow_nan=False))
            if verbose:
                for r in p["rows"]: print(json.dumps(r,allow_nan=False))
if __name__=="__main__": main(sys.argv[1:])
