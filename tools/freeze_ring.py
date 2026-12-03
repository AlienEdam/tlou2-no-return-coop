"""Read a closed Standalone freeze journal using its versioned SEH site catalogue."""
import argparse
import csv
import json
from pathlib import Path
import struct

OPS = ("between-callbacks", "vm-callback", "signed-collect", "signed-service", "signed-stage",
       "controller-readback", "reach", "native-submit", "post-submit-readback")
KEYS = ("tick", "threadId", "encounter", "callbackId", "serviceId", "invocationId", "frameSerial",
        "symbol", "spawner", "occurrence", "episode", "phase", "wire", "operation", "entry", "open")
EXCEPTION_KEYS = ("tick", "threadId", "site", "code", "moduleBase", "faultRva", "faultAddress")

def decode(path, catalog=None):
    data=Path(path).read_bytes()
    words=memoryview(data).cast("Q")
    if len(words)!=268+1+512*17+1+2048*8+2 or struct.unpack_from("<2Q",data)!=(0x31474e495246524e,1):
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
        e["module"]="process image" if base and base==words[-2] else "NoReturnStandalone.asi" if base and base==words[-1] else None
        e["faultOrigin"]=("inside engine call" if e["module"]=="process image" else
                          "own guarded read" if e["site"] in (9,26,87) else "other or unknown")
        origin=sites.get(e["site"])
        if origin:e.update(source=origin["file"],parentLine=int(origin["r205Line"]))
    return dict(pid=words[2],processCreationFiletime=words[3],encounter=words[4],gameFrameTick=words[6],
                gameTid=words[9],networkTid=words[10],statusTid=words[11],renderTids=[n for n in words[12:268] if n],
                events=events,exceptions=exceptions)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("journal",type=Path)
    print(json.dumps(decode(parser.parse_args().journal),indent=2))
