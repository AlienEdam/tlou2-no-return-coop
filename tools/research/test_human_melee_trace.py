"""Check the emitted production-hook fixture and independent two-seat gate controls."""
from collections import Counter, defaultdict
from copy import deepcopy
import json
from pathlib import Path
import sys

from read_human_melee_trace import CLASSES, Evidence, assess, identity, summarize

STATUS = {"host PC":{"role":"host"}, "guest PC":{"role":"guest"}}


def native_log(path):
    data=defaultdict(list)
    stores=[]
    with path.open(encoding="ascii") as f:
        for line in f:
            batch=json.loads(line)
            ext=batch.get("humanMeleeTrace")
            if not ext: continue
            stores.extend(ext["stores"])
            for event in ext["events"]:
                if event["call"]:data[event["call"]].append(event)
    assert {bool(s[13]) for s in stores if s[15]!=s[16]}=={False,True}, "missing changed body or matrix from native writer routes"
    assert all(s[1] and s[2] and s[3] and s[4] and s[5] for s in stores), "unbound reserved store"
    cases=list(data.values())
    assert len(cases)==10, ("8 ordinary, one half-bound, one declined, recycled selection excluded",len(cases))
    ledger=Evidence()
    lo,hi=map(int,Path(str(path)+".ledger-us").read_text().split())
    with Path(str(path)+".ledger").open() as stream:
        for line in stream:
            ledger.read_losses(json.loads(line)["humanMeleeTrace"],"host")
    recorded=ledger.losses["host"]
    assert sum(l["count"] for l in recorded)==1200 and all(lo<=l["firstUs"]<=l["lastUs"]<=hi for l in recorded)
    assert all(l["life"] and l["call"] for l in recorded)
    assert sum(l["count"] for l in recorded if l["call"]==l["lastCall"])==1024
    assert sum(l["count"] for l in recorded if l["lastCall"]>l["call"])==176
    by_class=Counter()
    for suffix,kept,dropped in ((".background",2,0),(".overflow",512,16)):
        blocks=[json.loads(line)["humanMeleeTrace"] for line in Path(str(path)+suffix).read_text().splitlines()]
        assert sum(len(b["events"]) for b in blocks)==kept and sum(b["drops"][0] for b in blocks)==dropped,(suffix,blocks[:0])
    for rows in cases[:8]:
        entry, = [r for r in rows if r["event"]=="entry"]
        ret, = [r for r in rows if r["event"]=="return"]
        by_class[identity(entry),entry["seat"]]+=1
        if not entry["seat"] and not entry["playerRole"]:
            signed, = [r for r in rows if r["event"]=="signed"]
            assert signed["wireChannel"]==3 and signed["issuerHost"]==entry["host"] and all(signed["wire"][:2])
        assert ret["allocation"] and ret["generation"] and entry["reference"] is not None
        for i,role in enumerate(ret["roles"]):
            assert role[5:10]==[ret["allocation"],ret["generation"],entry["move"],entry["move"]+1+i,1],role
            clip, = [r for r in rows if r["event"]=="clip" and r["actor"]==role[0]]
            assert clip["roles"][i][10]==2 and clip["clip"]==role[8]
            channel, = [r for r in rows if r["event"]=="alignment" and r["actor"]==role[1]]
            assert channel["reference"] and channel["locator"] and channel["clip"]==role[8]
        assert {r["actor"] for r in rows if r["event"]=="firstDraw"}=={r[0] for r in ret["roles"]},("completed draws",entry["call"],[r["event"] for r in rows])
        assert sum(r["event"]=="contact" for r in rows)==1
        assert sum(r["event"]=="release" for r in rows)==1
        if entry["playerRole"]==1:assert ret["reason"],"name the declining human-first selector"
    assert all(by_class[c,slot]==1 for c in CLASSES for slot in (0,1)),by_class
    delayed=deepcopy(cases[0])
    ret=next(e for e in delayed if e["event"]=="return")
    witness=deepcopy(ret);witness.update(event="bound",us=ret["us"]+1)
    ret["roles"][1][5:10]=[0,0,0,0,0]
    assert any("role 1 lacks matching" in s for s in summarize("host PC",delayed)["startIssues"])
    delayed.append(witness)
    assert not any("role 1 lacks matching" in s for s in summarize("host PC",delayed)["startIssues"])
    witness["generation"]+=1
    assert any("role 1 lacks matching" in s for s in summarize("host PC",delayed)["startIssues"])
    partial=summarize("host PC",cases[-2])
    assert any("controller" in s for s in partial["issues"]) and any("resource" in s for s in partial["issues"])
    assert any("stock returned no" in s for s in summarize("host PC",cases[-1])["issues"])
    return cases


def signed_control(physical, mirror):
    # Start with actual hook output. Add synthetic cross-machine signing and completed poses
    # independently to test the gate's joins without claiming these occurred in a game.
    base=deepcopy(physical)
    base[:]=[e for e in base if e["event"]!="signed"]
    other=deepcopy(mirror)
    life=base[0]["life"]
    owner_host=base[0]["host"]
    for rows,author in ((base,True),(other,False)):
        for e in rows:
            e["life"]=list(life)
            npc=1-e["playerRole"]
            e["roles"][npc][1]=life[6 if e["host"] else 7]
            if e["event"]=="alignment" and e["clip"]==e["roles"][npc][8]:e["actor"]=e["roles"][npc][1]
        ret=next(e for e in rows if e["event"]=="return")
        wire=[71,17,0,ret["move"],ret["move"],0]
        ret.update(wireChannel=1,issuerHost=owner_host)
        if author:
            signed=deepcopy(ret);signed.update(event="signed",wire=wire);rows.append(signed)
        else:ret["wire"]=wire
        for i,role in enumerate(ret["roles"]):
            if any(e["event"]=="firstDraw" and e["actor"]==role[0] for e in rows):continue
            draw=deepcopy(ret);draw.update(event="firstDraw",actor=role[0],locator=role[11],reason="");rows.append(draw)
    return base,other


def gate(pair, coverage=80, losses=0, ledger=(), steps=()):
    d=Evidence()
    for rows in pair:
        e=rows[0];seat="host PC" if e["host"] else "guest PC"
        d.events[seat,tuple(e["life"])].extend(rows)
        d.batches[seat]=1
        if losses:
            d.read_losses(dict(v=1,drops=[0,0,losses,0,0,0]),seat)
    d.steps.extend(steps)
    if ledger:
        counts=[sum(l[7] for l in ledger if l[0]==i) for i in range(6)]
        d.read_losses(dict(v=2,drops=counts,losses=ledger),"guest PC")
    return assess(d,dict(meleeOver2Ms=100,strictMs=coverage),STATUS)


def controls(cases):
    cls=CLASSES[0]
    phys=next(rs for rs in cases[:8] if identity(rs[0])==cls and rs[0]["seat"]==0)
    copy=next(rs for rs in cases[:8] if identity(rs[0])==cls and rs[0]["seat"]==1)
    pair=signed_control(phys,copy)
    assert gate(pair)["gate"]=="PASS",gate(pair)["classes"][cls]["actions"][0]["reasons"]
    assert gate(pair,79.99)["gate"]=="FAIL" and gate(pair,losses=1)["gate"]=="FAIL"
    owner, observer = pair
    first=observer[0]
    life=list(first["life"])
    time=first["us"]
    other_life=life.copy();other_life[5]+=1
    def scoped(scope,lo,hi,which=None,call=0,cls=-1,n=1):
        return [2,scope,lo,hi,which,call,cls,n]
    assert gate(pair,ledger=[scoped(1,time,time,other_life)])["gate"]=="PASS"
    assert gate(pair,ledger=[scoped(1,time,time,life,first["call"])])["gate"]=="FAIL"
    assert gate(pair,ledger=[scoped(1,time,time,life,90000)])["gate"]=="PASS"
    next_class=CLASSES[1]
    second=signed_control(*(next(rows for rows in cases[:8] if identity(rows[0])==next_class and rows[0]["seat"]==seat) for seat in (0,1)))
    combined=gate([*pair,*second],ledger=[scoped(1,time,time,life,first["call"])])
    assert combined["gate"]=="PASS" and combined["classes"][next_class]["complete"] and not combined["classes"][cls]["complete"]
    assert gate(pair,ledger=[scoped(1,time,time)])["gate"]=="FAIL"
    assert gate(pair,ledger=[scoped(1,time,time,cls=2)])["gate"]=="PASS"
    assert gate(pair,ledger=[scoped(1,1,time-1)])["gate"]=="PASS"
    later=max(e["us"] for e in observer)+100
    assert gate(pair,ledger=[scoped(1,later,later)])["gate"]=="PASS"
    open_pair=deepcopy(pair)
    open_pair[1][:]=[e for e in open_pair[1] if e["event"]!="release"]
    assert gate(open_pair,ledger=[scoped(1,later,later)])["gate"]=="FAIL"
    assert gate(pair,ledger=[scoped(5,time,time,life,90000,0)])["gate"]=="FAIL"
    assert gate(pair,ledger=[scoped(5,time,time,other_life,90000,2)])["gate"]=="PASS"
    step=dict(seat="guest PC",life=tuple(life),previousUs=time-100,us=time+100,frame=2,move=0,
              binding=(0,0,0,0),generation=0,overMs=1.,proved=True,ordered=True,writer="observed")
    hit=scoped(2,time,time,life)
    affected=gate(pair,ledger=[hit,hit],steps=[step])
    assert affected["provedWriterMs"]==79 and affected["over2Ms"]==100 and affected["gate"]=="FAIL"
    assert affected["classes"][cls]["complete"] and not affected["writerSteps"][0]["proved"]
    assert gate(pair,coverage=81,ledger=[hit],steps=[step])["gate"]=="PASS"
    assert gate(pair,ledger=[scoped(2,time,time,other_life)],steps=[step])["gate"]=="PASS"
    print("PASS r365 scoped trace losses preserve unrelated classes and debit only affected writer intervals")
    # The same stock allocation may emit a coarse publication and other signed phases.
    # The received stage must still identify exactly one physical call on this life.
    multi=deepcopy(pair)
    signed=next(e for e in multi[0] if e["event"]=="signed")
    coarse=deepcopy(signed);coarse["wireChannel"]=3
    later=deepcopy(signed);later["wire"][1]+=1;later["wire"][2]+=1
    multi[0].extend([coarse,later])
    row=gate(multi)
    assert row["gate"]=="PASS" and row["classes"][cls]["actions"][0]["matchedStage"]==(1,bool(signed["host"]),*signed["wire"])
    duplicate=deepcopy(multi[0])
    for e in duplicate:e["call"]+=10000
    assert gate([*multi,duplicate])["gate"]=="FAIL"
    for case in ("wrong wire","flipped observer","missing resource","recycled allocation","missing body","missing signature","observer only"):
        p=deepcopy(pair)
        rows=p[1];ret=next(r for r in rows if r["event"]=="return")
        if case=="wrong wire":ret["wire"][1]+=1
        if case=="flipped observer":
            next(r for r in rows if r["event"]=="firstDraw")["locator"][3:]=[0,1,0,0]
        if case=="missing resource":
            c=next(r for r in rows if r["event"]=="clip")
            for role in c["roles"]:role[10]=0
        if case=="recycled allocation":ret["generation"]+=1
        if case=="missing body":ret["roles"][1][5]=0
        if case=="missing signature":p[0][:]=[r for r in p[0] if r["event"]!="signed"]
        if case=="observer only":p=p[1:]
        scored=gate(p)
        if case in ("flipped observer","missing resource"):
            assert scored["gate"]=="PASS" and scored["classes"][cls]["actions"][0]["decision"]=="would-refuse",case
        else: assert scored["gate"]=="FAIL",case
    assert assess(Evidence(),{},STATUS)["gate"]=="FAIL"
    d=Evidence()
    life=tuple(pair[0][0]["life"]);source=("host PC",100,20)
    store=[list(life),1,2,3,4,5,6,7,8,9,10,"frame group matrix commit",11,1,1,[0,0,0],[3,0,0],[3,0,0],[3,0,0]]
    writers=defaultdict(list)
    batch={"humanMeleeTrace":{"v":1,"drops":[0]*6,"events":[],"stores":[store]}}
    d.batch(batch,source,True,writers,{life})
    assert writers[life][0]["binding"]==(1,2,4,5)
    print("PASS r365 reader verifies all four classes, placement refusals and native evidence")


if __name__=="__main__":
    controls(native_log(Path(sys.argv[1])))
