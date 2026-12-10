"""Verify the retail character-to-character locator writer and the first horizontal departures."""
import argparse
import json
import math
import struct
from pathlib import Path

from archive_rows import rows
from retail_witness import Image


def verify(image):
    for at, prefix, target in ((0x16ebde,"4c8d0d",0xed38a0),(0x16ebea,"488d15",0x2d231b8),
                                (0xed38b6,"488d05",0x2d23390)):
        image.verify(at,prefix)
        assert at+7+struct.unpack("<i",image.read(at+3,4))[0]==target
    name=b"ProcessCharacterJointFollower\0"
    assert image.read(0x2d231b8,len(name))==name
    for address, data in {
        0xed3601:"488b8150020000", 0xed3627:"398894000000480f44f8",
        0xed3631:"488b8340020000", 0xed3650:"398894000000",
        0xed3698:"49be89cfd8a1d7d8fe05", 0xed36f2:"c5205c542420",
        0xed36fe:"c5785705dafbe401", 0xed375b:"8b9360020000",
        0xed3775:"488d542440488bce", 0xed3805:"c5a858c7c5f811442440c5797f5c2450c5f877",
        0x1dc93c9:"4881c100010000", 0x1dc93e0:"48ffa0400200",
    }.items():
        image.verify(address,data)
    for at, to in ((0xed36ed,0x1611020),(0xed3764,0x1353b80),(0xed3818,0x1dc93c0),(0x1dc93d0,0x133e810)):
        image.call(at,to)
    assert struct.unpack("<Q",image.read(0x2d235a0,8))[0] == 0x140ed35e0
    assert struct.unpack("<4f",image.read(0x2d23210,16)) == (0,0,0,1)
    return dict(sha256=image.sha256,registeredType=name[:-1].decode(),factory="+0xed38a0",
                update="+0xed35e0",apReference="0x05fed8d7a1d8cf89",
                otherWorldJoint="+0xed3764",worldLocatorWrite="+0xed3818 -> +0x1dc93c0",
                destination="receiving character +0x100",notification="virtual +0x240",
                executedOnHistoricalFrame=None)


def departure(file, first, later, generation):
    samples = {}
    for lane,row in rows(file,["draws.*","binary.poses.*","samples.*"]):
        if lane=="draws.*":
            pos=row["rig"]
            if isinstance(pos,list) and len(pos)>=3:
                samples.setdefault(row["frame"],pos)
        elif lane=="samples.*":
            a=row["infected"]
            if a.get("renderedXYZQuat"):
                samples.setdefault(a["renderFrame"],a["renderedXYZQuat"])
        elif row.get("role")==1 and row.get("generation")==generation and row.get("pose"):
            samples.setdefault(row["frame"],row["pose"])
    a,b=samples[first],samples[later]
    a,b=a[:3],b[:3]
    dx,dz=b[0]-a[0],b[2]-a[2]
    vx,vz=-a[0],-a[2]
    angle=math.degrees(math.atan2(abs(vx*dz-vz*dx),vx*dx+vz*dz))
    return dict(frames=[first,later],positions=[a,b],metres=math.dist(a,b),horizontalDegreesFromOrigin=angle)


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("retail",type=Path)
    ap.add_argument("evidence",type=Path)
    a=ap.parse_args()
    report=verify(Image(a.retail))
    report["departure119"]=departure(a.evidence/"119-LAN.json",82587,82588,167833)
    report["departure149"]=departure(a.evidence/"149-LAN.json",11402,11405,35845)
    (a.evidence/"native-finisher.json").write_text(json.dumps(report,indent=2),encoding="utf8")
    for name in ("departure119","departure149"):
        print(name,report[name])
