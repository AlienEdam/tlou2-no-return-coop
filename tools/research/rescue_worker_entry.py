"""Check the synchronous retail entry, replay its argument layout and audit closed tickets."""
import argparse
from collections import Counter
import hashlib
import json
import struct
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names

from archive_rows import rows
from retail_witness import Image

ROOTS = (0x18418,0x190d0,0x18148,0x18060,0x18368,0x187e8)
BANK_SHA = "758b9d96a400f5db54530b291fbeb36b1bb387660033e1ab1da0cb4f48b01948"
CHECKS_SHA = "d0c42d9a5ac3a9781a7fb6f28a03f7ca1989764f53d799abde8710ea5898ca66"
SOURCE = b"t2r/src/game/scriptx/melee/buddy-standing/imports/buddy-standing-macros.dcx"
LINES = (1322,1323,1324,1326,1334,1342,1343,1345,1346,1348,1350,1351,1353,1379,1381,1383)
DEBUG = (27,47,68,106,150,172,194,220,246,266,350,372,483,511,547,572)
HANDLERS = {0:0x135695a,12:0x1356521,27:0x13568a2,28:0x13568f8,29:0x13563c1,
            45:0x1356111,46:0x135611b,47:0x1356134,48:0x1356305,67:0x13567c4}


def check_entry(image):
    calls = [(0xe409f9,0xe3f760), (0xe427b1,0xe3f760), (0xe3ff18,0x1355de0),
             (0x1355dff,0x1355e10), (0x1356060,0x2872b20), (0x13568e9,0x1355e10)]
    for site, target in calls:
        image.call(site, target)
    # Check operand locations independently of the synthetic frame in the C++ suite.
    for site, op in {
        0xe3f968:"4d8bbef8010000498bb600020000",            # rating common's two process pointers
        0xe3fdb1:"4d85ff7409498b87c0000000eb03488bc2488945b8",
        0xe3fdc6:"4885f67409488b86c0000000eb03488bc2488945c0",
        0xe3fefe:"488b140b",                              # selected predicate from the list
        0xe3ff07:"4c8d4db041b810000000488d8da0000000",    # args, count sixteen, result
        0x1355de6:"4c894c2428488bd944894424204c8bca",    # wrapper forwards argv, count, lambda
        0x1355e4b:"4d8bf1",0x1355e98:"4533e4448965b08bbd90040000897db44c8975b8",
        0x1356019:"c4c17c1016c4e3f916d001c4e1f97ed148894c2430",
        0x135604b:"4c8d04c500000000488bd6488d8d50010000",
        0x1356094:"488b542430",0x13560a0:"448b7db0460fb634fa420fb674fa01420fb65cfa02420fb67cfa03",
        0x13560f7:"ff45b04183fe5d0f8765080000438b8cb0cc6935014903c8ffe1",
        0x135693a:"41ff12",0x14b6b10:"418b060fb614c10fb66cc1010fb674c102440fb67cc103ffc0",
        0x13567c4:"488b44ddc8488944f5c8488b84ddd0010000488984f5d0010000e9b1f8ffff",
        0x135695a:"488b54ddc8488b5c2440488913eb1d",
    }.items():
        image.verify(site, op)
    for opcode, handler in HANDLERS.items():
        assert struct.unpack("<I", image.read(0x13569cc+4*opcode,4))[0] == handler
    return dict(calls=[[hex(a), hex(b)] for a,b in calls], firstFetch="+0x13560a0",
                frame="rbp-0x50", code="rdx", pcOffset=0, lambdaOffset=8, registersOffset=24,
                firstArgument=49, oldFetch="+0x14b6b10", handlerCount=len(HANDLERS))


def bank(path, expected):
    # These archived script banks are small. The native image and JSON journals are streamed.
    b=path.read_bytes()
    if hashlib.sha256(b).hexdigest()!=expected:
        raise ValueError(f"unexpected script bank {path}")
    return b


class Program:
    def __init__(self,data,offset):
        self.data=data
        self.code,self.pool=struct.unpack_from("<QQ",data,offset)
        self.size=struct.unpack_from("<I",data,offset+52)[0]

    def word(self,pc):
        assert 0<=pc<self.size
        return tuple(self.data[self.code+pc*8:self.code+pc*8+4])

    def constant(self,index):
        return struct.unpack_from("<Q",self.data,self.pool+8*index)[0]


def frame(argv):
    # Native frame root is RBP-0x50. The copied argv begins at RBP+0x150
    # and register storage at RBP-0x38. A real root starts with PC zero.
    mem=bytearray(0x250)
    struct.pack_into("<IIQ",mem,0,0,len(argv),0x12345678)
    for i,arg in enumerate(argv):
        struct.pack_into("<Q",mem,0x1a0+8*i,arg)
    return list(struct.unpack_from("<65Q",mem,24))


def evaluate(program, argv, child=None):
    r=frame(argv)
    assert r[49:49+len(argv)]==argv
    visits=[]; failures=[]; nested=[]
    pc=0
    for _ in range(800):
        visits.append(pc)
        op,d,a,b=program.word(pc); here=pc;pc+=1
        if op==0:
            return dict(value=r[a],pcs=visits,failures=failures,child=nested)
        if op==67:r[d]=r[a]
        elif op==12:r[d]=a+256*b
        elif op==29:r[d]=int(r[a]==r[b])
        elif op==48:r[d]=int(not r[a])
        elif op==49:r[d]=r[a]&r[b]
        elif op==90:r[d]=int(r[a]!=r[b])
        elif op in (21,63,64,65,74):r[d]=program.constant(a)
        elif op==38:
            def number(x):
                return struct.unpack("<f",struct.pack("<I",x&0xffffffff))[0]
            r[d]=int(number(r[a])<=number(r[b]))
        elif op==45 or op==46 and r[a] or op==47 and not r[a]:pc=d+256*b
        elif op in (46,47):pass
        elif op in (27,28):
            if child is not None and here in DEBUG:
                assert op==28 and b==3 and program.data[r[50]:r[50]+len(SOURCE)+1]==SOURCE+b"\0"
                assert r[51]==LINES[DEBUG.index(here)]
                failures.append(r[51]);r[d]=0
            elif child is not None and here==161:
                assert op==27 and r[49]==argv[1] and r[50]==1
                obs=evaluate(child,r[49:51])
                nested.append(obs);r[d]=obs["value"]
            elif child is None and here in (11,15):
                r[d]=0  # benign weapon lookups, outside the null path
            elif child is not None and here<=150:
                # Favour all earlier native gates. Inputs are controlled, never imputed to play.
                r[d]=0 if here in (56,93,137) else 1
            else:raise ValueError(f"unmodeled call at {here}")
        else:raise ValueError(f"unmodeled opcode {op} at {here}")
    raise ValueError("unexpected termination")


def script_controls(root_bytes,child_bytes):
    child=Program(child_bytes,0x28980)
    assert child.size==495
    zero=evaluate(child,[0,1]); ordinary=evaluate(child,[731,1])
    assert zero["pcs"]==[0,1,2,3,4,5,6,493,494] and zero["value"]==0 and ordinary["value"]==1
    results=[]
    for offset in ROOTS:
        prog=Program(root_bytes,offset)
        assert prog.size==578 and all(prog.word(i)==(67,i,49+i,0) for i in range(16))
        for pc,line in zip(DEBUG,LINES):
            assert prog.word(pc)==(28,17,17,3)
            assert prog.word(pc-4)==(12,20,line&255,line>>8)
        argv=[900,0,732]+[0]*13
        argv[13]=1
        helper=evaluate(prog,argv,child)
        argv[13]=0
        earlier=evaluate(prog,argv,child)
        assert helper["value"]==earlier["value"]==0 and helper["failures"]==[1342]
        assert earlier["failures"]==[1322] and not earlier["child"]
        results.append(dict(offset=hex(offset),firstPc=helper["pcs"][0],lastPc=helper["pcs"][-1],
                            noWithNullHelper=helper["failures"],sameNullWithNoAttackData=earlier["failures"]))
    return dict(nullChildPcs=zero["pcs"],nonnullMaskOne=ordinary["value"],roots=results)


def tickets(root):
    out=[]
    for seat in ("LAN","PC1"):
        for _,s in rows(recording_names.recorded(root/seat/"NoReturnCoop.status.json"),["enemies.rescueSearchTickets.searches.*"]):
            out.append(dict(seat=seat,ticket=s["ticket"],press=s["press"],requested=s["requestedMove"],
                source=s["source"],gathered=s["count"],found=s["found"],unlisted=s["unlisted"],
                entries=[{k:e[k] for k in ("move","predicate","worker","caller","accepted","declined","scriptYes","scriptNo")}
                         for e in s["entries"]],oldObservations=[dict(outcome=f["outcome"],reason=f["bindRefusal"],
                         role=f["bindRole"],rootRefusal=f["rootRefusal"],lastPc=f["lastRootPc"],
                         scriptActors=[f["helper"]["actor"],f["defender"]["actor"]]) for f in s["failedConditions"]]))
    totals=Counter()
    for t in out:
        k=(t["seat"],t["source"])
        totals[k]+=sum(e["scriptNo"] for e in t["entries"])
        assert t["unlisted"]==0 and t["found"]==0
        if t["source"]=="explicit move":
            assert len(t["oldObservations"])==1
            f=t["oldObservations"][0]
            if t["seat"]=="LAN":assert f["outcome"]=="root unmatched" and f["rootRefusal"] is None and all(f["scriptActors"])
            else:assert f["reason"]=="rating participant unavailable" and f["role"]=="helper" and f["scriptActors"][0]==0
        else:assert t["requested"]==0 and not t["oldObservations"] and all(e["move"] for e in t["entries"])
    assert totals=={("LAN","explicit move"):12,("PC1","explicit move"):4,("PC1","selected set"):18}
    return out


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for field in ("retail","root_bank","child_bank","session","output"):p.add_argument(field,type=Path)
    a=p.parse_args()
    image=Image(a.retail)
    report=dict(retailSha256=image.sha256,entry=check_entry(image),scripts=script_controls(
        bank(a.root_bank,BANK_SHA),bank(a.child_bank,CHECKS_SHA)),tickets=tickets(a.session))
    a.output.write_text(json.dumps(report,sort_keys=True,indent=2)+"\n",encoding="utf8")
    print("Checked both rating lanes, six root programs, the null-helper counterexample and 34 measured worker NOs.")
