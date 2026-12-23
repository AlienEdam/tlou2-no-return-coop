"""Correlate a saved game WER, its minidump and merged-archive file operations.

Native Process Monitor CSV exports may use a UTC timestamp column, or its Time of
Day column with NoReturnCoop.archive-io.clock.json containing startUtc
(offset-aware ISO timestamp in the trace's local time zone). Input is per machine.
Only associations observed in that machine's trace are reported.
"""
import bisect
import csv
from datetime import datetime, timedelta, timezone
import json
import mmap
import ntpath
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names
import re
import struct

TRACE = "NoReturnCoop.archive-io.csv"
CLOCK = "NoReturnCoop.archive-io.clock.json"
ARCHIVE = "modloader-merge.psarc"
FILE_EPOCH = 11644473600

def stamp(s):
    s=re.sub(r"(\.\d{6})\d+",r"\1",s).replace("Z","+00:00")
    dt=datetime.fromisoformat(s)
    if dt.tzinfo is None:raise ValueError("Archive I/O clock needs a UTC offset")
    return dt

def wer(path):
    raw=path.read_bytes()
    enc="utf-16" if raw[:2] in (b"\xff\xfe",b"\xfe\xff") else "utf-8-sig"
    fields=dict(l.split("=",1) for l in raw.decode(enc).splitlines() if "=" in l)
    app=fields.get("AppPath","")
    if ntpath.basename(app).lower()!="tlou-ii.exe" or "EventTime" not in fields:return None
    guid=fields.get("AppSessionGuid","")
    prefix=guid.split("-")[0]
    pid=int(fields["ProcessId"],0) if "ProcessId" in fields else int(prefix,16) if re.fullmatch("[0-9a-fA-F]{8}",prefix) else 0
    signatures={fields[k]:fields.get(k[:-4]+"Value") for k in fields if k.startswith("Sig[") and k.endswith(".Name")}
    tick=int(fields["EventTime"])
    when=tick/1e7-FILE_EPOCH
    tail="".join(guid.split("-")[3:])
    created=int.from_bytes(bytes.fromhex(tail),"little")/1e7-FILE_EPOCH if re.fullmatch(r"[0-9a-fA-F]{16}",tail) else 0
    return dict(reportId=fields.get("ReportIdentifier",""),pid=pid,time=when,app=app,
                created=created if 0<created<=when else None,
                code=signatures.get("Exception Code",fields.get("Sig[6].Value","")),
                offset=signatures.get("Exception Offset",fields.get("Sig[7].Value","")),
                archive=ntpath.normpath(ntpath.join(ntpath.dirname(app),"mods",ARCHIVE)))

def dump_evidence(path,report):
    """Read only the matching process's crash stack, object and referenced archive path."""
    def un(fmt,pos):return struct.unpack_from("<"+fmt,d,pos)
    with path.open("rb") as file,mmap.mmap(file.fileno(),0,access=mmap.ACCESS_READ) as d:
        if d[:4]!=b"MDMP":return None
        count,directory=un("II",8)
        streams={k:(offset,size) for k,size,offset in (un("III",directory+i*12) for i in range(count))}
        if not {3,4,5,6,15}<=streams.keys():return None
        misc=streams[15][0];_,flags,pid=un("III",misc)
        if not flags&1 or pid!=report["pid"]:return None
        when=report["time"]; dump_time=un("I",20)[0]
        if abs(when-dump_time)>90:return None
        created=un("I",misc+12)[0] if flags&2 else None
        if created and (when<created-1 or when-created>180):return None
        mh=streams[4][0];mods={}
        for i in range(un("I",mh)[0]):
            base,size,_,_,name=un("QIIII",mh+4+i*108)
            n=un("I",name)[0]
            module=ntpath.basename(d[name+4:name+4+n].decode("utf-16-le")).lower()
            mods[module]=(base,size)
        ex=streams[6][0];tid=un("I",ex)[0];code=un("I",ex+8)[0];ip=un("Q",ex+24)[0]
        game=mods.get("tlou-ii.exe");loader=mods.get("modloader.asi")
        if not game or not loader or not game[0]<=ip<sum(game):return None
        if report["code"] and int(report["code"],16)!=code:return None
        if report["offset"] and int(report["offset"],16)!=ip-game[0]:return None
        th=streams[3][0];stack=None
        for i in range(un("I",th)[0]):
            off=th+4+i*48
            if un("I",off)[0]==tid:stack=un("QII",off+24);break
        if not stack:return None
        ml=streams[5][0];ranges=sorted(un("QII",ml+4+i*16) for i in range(un("I",ml)[0]))
        starts=[r[0] for r in ranges]
        def mem(addr,n):
            i=bisect.bisect_right(starts,addr)-1
            if i<0:return b""
            va,size,off=ranges[i];delta=addr-va
            return d[off+delta:off+delta+n] if delta+n<=size else b""
        stackbase,size,off=stack
        stackbytes=d[off:off+size];throws=[];paths=[]
        expected=ntpath.normcase(report["archive"])
        for i in range(0,len(stackbytes)-64,8):
            if stackbytes[i:i+4]==b"\x63\x73\x6d\xe0" and struct.unpack_from("<I",stackbytes,i+24)[0]==4:
                magic,obj,metadata,image=struct.unpack_from("<4Q",stackbytes,i+32)
                ob=mem(obj,32)
                if magic in (0x19930520,0x19930521,0x19930522) and image==loader[0] and image<=metadata<image+loader[1] and len(ob)==32:
                    vptr=struct.unpack_from("<Q",ob)[0]
                    if image<=vptr<image+loader[1]:
                        throws.append((stackbase+i,struct.unpack_from("<i",ob,24)[0]))
            addr=struct.unpack_from("<Q",stackbytes,i)[0]
            length,capacity=struct.unpack_from("<QQ",stackbytes,i+16)
            if not (len(ARCHIVE)<=length<=1024 and length<=capacity<=32768):continue
            for width,enc in [(1,"utf8"),(2,"utf-16-le")]:
                buf=mem(addr,length*width)
                if len(buf)!=length*width:continue
                try:value=buf.decode(enc)
                except UnicodeError:continue
                if ntpath.normcase(ntpath.normpath(value))==expected:paths.append(stackbase+i);break
        if len(throws)!=1 or not paths:return None
        return dict(dump=path.name,tid=tid,processCreated=created,terminalCode=f"0x{code:08X}",terminalGameRva=hex(ip-game[0]),
                    initiatingModule="modloader.asi",initiatingException="MSVC C++",exceptionObjectCode=throws[0][1],
                    archivePathOnFaultingStack=True)

def io_rows(folder):
    path=recording_names.recorded(folder/TRACE)
    if not path.is_file():return None
    clock=path.with_name(path.name.replace(".csv", ".clock.json")); anchor=None
    if clock.is_file():anchor=stamp(json.loads(clock.read_bytes())["startUtc"])
    prev=None;day=anchor.date() if anchor else None
    with path.open(encoding="utf-8-sig",newline="") as f:
        for index,row in enumerate(csv.DictReader(f)):
            raw=row.get("Utc") or row.get("Timestamp UTC")
            if raw:when=stamp(raw).timestamp()
            else:
                if not anchor:raise ValueError("Procmon Time of Day needs a dated archive-io.clock.json with UTC offset")
                raw=re.sub(r"(\.\d{6})\d+",r"\1",row["Time of Day"].strip())
                for fmt in ("%H:%M:%S.%f","%I:%M:%S.%f %p","%H:%M:%S","%I:%M:%S %p"):
                    try:tm=datetime.strptime(raw,fmt).time();break
                    except ValueError:pass
                else:raise ValueError(f"Unrecognized Procmon time {raw}")
                moment=datetime.combine(day,tm,anchor.tzinfo)
                if prev is not None and moment.timestamp()<prev-12*3600:
                    day+=timedelta(days=1);moment+=timedelta(days=1)
                when=moment.timestamp()
            prev=when
            if not row.get("PID","").isdecimal():continue
            if row.get("Operation","").casefold() not in ("process start","process exit") and ntpath.basename(row.get("Path","")).casefold()!=ARCHIVE:continue
            yield dict(order=index,time=when,pid=int(row["PID"]),process=row.get("Process Name",""),path=ntpath.normcase(ntpath.normpath(row.get("Path",""))),
                       op=row.get("Operation","").casefold(),result=row.get("Result","").upper(),
                       detail=row.get("Detail",""),handle=row.get("Handle",""))

def correlate(folder):
    events=sorted(io_rows(folder),key=lambda r:(r["time"],r["order"]));available=recording_names.recorded(folder/TRACE).is_file()
    results=[];seen=set()
    for w in sorted(folder.rglob("Report.wer")):
        r=wer(w)
        if not r or not r["pid"] or (r["pid"],r["time"]) in seen:continue
        if r["created"] and r["time"]-r["created"]>180:continue
        seen.add((r["pid"],r["time"]))
        evidence=None
        for d in folder.rglob(f"tlou-ii.exe.{r['pid']}.dmp"):
            evidence=dump_evidence(d,r)
            if evidence:break
        live={};failures=[];success=[];later=[];starts={}
        target=ntpath.normcase(r["archive"])
        start=r["created"] or (evidence or {}).get("processCreated") or r["time"]-30
        for e in events:
            key=(e["pid"],e["process"].casefold(),e["handle"])
            if e["op"] in ("process exit","process start"):
                live={k:v for k,v in live.items() if k[0]!=e["pid"]}
                if e["op"]=="process start":starts[e["pid"]]=e["time"]
                continue
            if e["path"]!=target:continue
            game_process=(ntpath.basename(e["process"]).casefold()=="tlou-ii.exe" or not e["process"] and r["created"])
            relevant=(e["pid"]==r["pid"] and game_process and
                      start<=e["time"]<=r["time"]+0.001 and r["time"]-e["time"]<=30)
            if e["op"]=="createfile" and e["result"]=="SUCCESS":
                live.setdefault(key,[]).append(e)
                if relevant:success.append(e["time"])
                if (r["time"]<e["time"]<=r["time"]+300 and ntpath.basename(e["process"]).casefold()=="tlou-ii.exe"
                        and (e["pid"]!=r["pid"] or starts.get(e["pid"],0)>r["time"])):
                    later.append(dict(pid=e["pid"],atUtc=datetime.fromtimestamp(e["time"],timezone.utc).isoformat(),detail=e["detail"]))
            elif e["op"]=="closefile" and e["result"]=="SUCCESS" and live.get(key):
                live[key].pop(0)
            elif relevant and e["op"]=="createfile" and e["result"] not in ("SUCCESS","REPARSE"):
                holders=[dict(pid=k[0],process=v[-1]["process"],observedOpenCount=len(v),
                              openDetail=v[-1]["detail"] if k[2] or len(v)==1 else None)
                         for k,v in live.items() if v]
                failures.append(dict(atUtc=datetime.fromtimestamp(e["time"],timezone.utc).isoformat(),result=e["result"],
                                     detail=e["detail"],observedHolders=holders))
        if not evidence and not failures and not success:continue
        results.append(dict(report=w.relative_to(folder).as_posix(),reportId=r["reportId"],pid=r["pid"],
                            werUtc=datetime.fromtimestamp(r["time"],timezone.utc).isoformat(),archive=r["archive"],
                            dumpEvidence=evidence,ioTracePresent=available,failedOpens=failures,
                            successfulOpens=[datetime.fromtimestamp(v,timezone.utc).isoformat() for v in success],laterSuccessfulArchiveOpens=later,
                            holderEvidence="observed at failed open" if any(f["observedHolders"] for f in failures)
                                           else "no observed holder at failure" if failures else "unavailable"))
    return results
