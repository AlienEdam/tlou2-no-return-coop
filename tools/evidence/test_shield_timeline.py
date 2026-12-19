"""Synthetic intervals use different clocks and the production binary layout."""
import struct, tempfile
from pathlib import Path
from shield_timeline import ROW, MAGIC, GRABS, read, summary

def fixture(path,host,switch=False,owner=0):
    rows=[]
    def put(t,k,actor=0,gen=0,flags=0,args=(),data=b"",valid=0,peer=0,scope=1):
        rows.append(ROW.pack(t+host*10000,scope,t,actor,peer,*args,*([0]*(7-len(args))),k,gen,flags,len(rows)*16+valid,data))
    put(0,12,scope=MAGIC)
    a,b=(51,62) if host else (62,51)
    def begin(start,scope):
        put(start,1,flags=host,args=(3,4,1,1,1),scope=scope)
        put(start+100,8,args=(scope,0,11+host),scope=scope)
        put(start+110,9,args=(scope,start+110+host*10000,12-host),scope=scope)
        draw(start+300,True,scope)
    def draw(t,visible,scope=1):
        put(t,3,a,4,21+32*visible,(0,0,0,0,0,19,1),struct.pack("<6f",1,0,0,1,0,0),3,b,scope)
    begin(1,1)
    if host==owner:
        put(600,2,a,4,2,(43,))
        put(650,2,args=(43,))
        put(700,2,flags=1,args=(44 if switch else 43,))
    if not host:
        for t,kind,arg,call in [(710,19,(0,0,0,1),10),(720,21,(9,0,0),11)]:
            put(t,5,a,4,kind,(call,),struct.pack("<%df"%len(arg),*arg),len(arg))
            put(t+1,11,a,4,1,(call,))
    draw(800,False)
    draw(950,True)
    begin(1200,2)
    if host==owner:
        put(1600,2,a,4,2,(43,),scope=2)
        put(1700,2,a,5,2,(43,),scope=2)
        put(1800,2,flags=1,args=(43,),scope=2)
        for i in (30,40,50):
            put(400*i,7,51,0,0,(i,i,0,min(GRABS)),b"published",peer=62,scope=2)
    put(0,12,scope=MAGIC)
    put(30000,2,scope=2)
    path.write_bytes(b"".join(rows)+b"tail")
    return read(path)

with tempfile.TemporaryDirectory() as d:
    for owner,switch in [(0,False),(0,True),(1,False)]:
        guest,host=[fixture(Path(d)/str(i),i,switch,owner) for i in (0,1)]
        (p,later),peer=(host,guest) if owner else (guest,host)
        x=summary(p,peer,p["grabs"][0])
        assert x["peerInterval"]==0 and summary(p,peer+peer,p["grabs"][0])["peerInterval"] is None
        assert [g["attempts"][0] for g in later["grabs"] if g.get("stageOnly")]==[30,40,50]
        assert later["rows"][-1]["provisional"] and later["grabs"][0]["interrupted"]==1700+10000*owner
        assert summary(later,peer,later["grabs"][0])["peerInterval"]==1
        for side in (guest,host):
            victims=[r for r in side[0]["rows"] if r["kind"]=="victim"]
            for r in victims: r["provisional"]=True
            assert summary(p,peer,p["grabs"][0])["peerInterval"] is None
            for r in victims: del r["provisional"]
        wire=next(r for r in guest[0]["rows"] if r["kind"]=="victim")
        wire["sourceGen"]=99
        conflict=summary(p,peer,p["grabs"][0])
        assert conflict["peerInterval"] is None and conflict["identityConflicts"][0]["hostGenerations"]==[4]
        wire["sourceGen"]=4
        assert summary(p,peer,p["grabs"][0])["peerInterval"]==0
        hidden=guest[0]["rows"][-2]
        assert hidden["candidateCalls"]==[10,11] and hidden["actionBits"] is None
        if switch:
            assert "interrupted" in x["grab"] and "release" not in x["grab"] and "visibleRig" not in x["peer"]
            continue
        assert x["grab"]["release"]==[600+10000*owner,700+10000*owner] and x["grab"]["unknown"]==1
        h,g=(x["local"],x["peer"]) if owner else (x["peer"],x["local"])
        assert h["eligibleHostBody"]["tick"]==10800 and h["visibleRig"]["tick"]==10950
        assert g["visibleRig"]["tick"]==950 and g["ordinaryGuestRequest"]["distanceM"]==g["requestToVisibleRigM"]==8
        assert g["ordinaryGuestRequest"]["overlapsNo"]==bool(owner)
        if not owner:
            rows=guest[0]["rows"]
            late=next(r for r in rows if r["tick"]==950)
            first=dict(late,tick=705,order=g["ordinaryGuestRequest"]["order"]-1,rig=(4,0,0))
            rows.insert(next(i for i,r in enumerate(rows) if r["tick"]>705),first)
            result=summary(p,peer,p["grabs"][0])["local"]
            assert result["visibleRig"]["tick"]==705 and result["requestToVisibleRigM"]==8
            assert result["requestToVisibleRigDraw"]==dict(tick=950,order=late["order"])
    print("PASS r645 first visible draw and measured post-request draw distinguished")
    print("PASS r645 committed victim identity and contradictory generation on both seats")
    print("PASS r640 hidden rigs, 8 m discrepancy, reconnect, interrupted holder, attempts, rotation, losses and crash tail")

    from shield_timeline import Event, decode, prepare, ENDINGS, sid, ending, partner_events
    def physical(t,state,parts,action=0,controller=1,gen=4):
        return decode(Event(t,9,t,62 if state==2 else 0,0,43,4,65536|parts,action,5,6,controller,
                            2,gen,state|(4 if state==2 else 0),16*t,struct.pack("<4Q4I",5,62,0,0,43,4,0,0)),False)
    for name in ENDINGS:
        part=dict(room=(1,2,3,4,0,1),rows=[physical(1,2,34),physical(3,2,34|512,sid(name),22),
                   physical(4,0,82),physical(5,1,1),physical(6,1,1)])
        prepare(part)
        g,=part["grabs"]
        assert g["family"]=="infected" and g["lastYes"]==3 and g["firstNo"]==5
        events=partner_events(g,[dict(order=1,kind="contact",cause="bullet",tick=12,actor=51,
                                      gen=4,hp=(73,0),serial=7)],(51,4),-10,-10)
        result=ending(part,g,events)
        assert result["cause"]=="unknown" and result["holderRelease"]==[3,5]
        events[0]["hostConfirmedAt"]=3
        result=ending(part,g,events)
        assert result["signs"][name]==3 and result["signs"]["inner.retired"]==4
        assert result["guestContactToControllerClearMs"]==[3,3] and result["guestContactToClearanceMs"]==[1,3] and result["firstAcceptedInput"] is None
        assert len(result["actions"])==3 and result["actions"][1]["roles"][0][-1]
        partial=ending(dict(rows=part["rows"][:3]),g,events)
        assert partial["guestContactToClearanceMs"] is None and partial["signs"]["inner.retired"]==4
        events[0]["inside"]=False
        assert ending(part,g,events)["confirmedKill"]=="unknown"
    print("PASS r654 infected holder, retirement, four stock names, role changes, bounded contact interval and unknown input")

    from shield_timeline import confirm_deaths
    part=dict(rows=[physical(100,2,34),physical(300,2,34),physical(400,1,1)])
    prepare(part)
    g,=part["grabs"]
    death=dict(kind="confirmedDeath",tick=240,actor=62,peer=51,key=(8,1),gen=4,serial=7,cause="bullet")
    for serial in (0,7):
        events=partner_events(g,[dict(kind="contact",cause="bullet",tick=200,actor=51,gen=4,
                                     hp=(73,0),serial=serial)],(51,4),-20,20)
        for rows in ([],[dict(death,serial=8)],[dict(death,gen=5)],[dict(death,provisional=True)],
                     [dict(death,key=(8,2))],[dict(death,peer=50)],[dict(death,actor=61)],[dict(death,cause="melee")]):
            confirm_deaths(events,g,rows,51,(8,1))
            result=ending(part,g,events)
            assert result["cause"]=="unknown" and result["guestContactToClearanceMs"] is None
            assert result["holderRelease"]==[300,400] and result["zeroCandidates"]==events
        confirm_deaths(events,g,[death],51,(8,1))
        result=ending(part,g,events)
        assert result["cause"]==result["inputFreedom"]=="unknown"
        assert result["confirmedKill"]==("partner bullet" if serial else "unknown")
        assert result["guestContactToClearanceMs"]==([80,220] if serial else None)
    assert ending(dict(rows=part["rows"]+[physical(190,0,0)]),g,events)["confirmedKill"]=="unknown"
    late=dict(rows=[physical(10100,2,34),physical(10300,2,34),physical(10400,1,1),
                    dict(kind="victim",tick=10416,order=10416,actor=62,gen=4,
                         family="infected",alive=True,flag="no"),dict(death,tick=10500,order=10500)])
    prepare(late)
    hold,=late["grabs"]
    shots=partner_events(hold,[dict(kind="contact",cause="bullet",tick=200,actor=51,gen=4,
                                    hp=(73,0),serial=7)],(51,4),9958,10042)
    confirm_deaths(shots,hold,late["rows"],51,(8,1))
    result=ending(late,hold,shots)
    assert result["confirmedKill"]=="partner bullet" and shots[0]["hostConfirmedAt"]==10500
    assert result["guestContactToClearanceMs"]==[58,242] and result["firstAcceptedInput"] is None
    assert result["cause"]==result["inputFreedom"]=="unknown" and "deadDraw" not in result["signs"]
    print("PASS late host receipt confirms only the kill after observed clearance")
    for flags,expected in [(["no","no"],"unknown"),(["no","yes","no"],"unknown"),(["yes","no"],210)]:
        part2=dict(rows=part["rows"][:1]+[dict(kind="victim",tick=t,order=t,actor=62,gen=4,
                   family="infected",alive=True,flag=flag) for t,flag in zip((150,210,290),flags)]+part["rows"][1:])
        assert ending(part2,g,[])["signs"]["flagClear"]==expected
    print("PASS r654 independent flag clear, unconfirmed serial 0 and 7, exact host death and separate release")
