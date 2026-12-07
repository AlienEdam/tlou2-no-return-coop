"""Binary trace writer used by the offline scorecard fixtures."""
import struct

import melee_trace as mt


def words(a,b=0):
    return struct.unpack("<Q",struct.pack("<2f",a,b))[0]


class Mapping:
    def __init__(self,host):
        self.host=host
        self.pid=121 if host else 994
        self.scope=900 if host else 17
        self.birth=self.pid*17
        self.tick=120000 if host else 60000
        self.data=bytearray(mt.HEADER+sum(n*w for n,w in mt.RINGS)+mt.CASE_ROWS*mt.CASE_WIDTH+8)
        self.counts=[0]*10
        self.cases={}
        self.name=f"NoReturnStandalone.trace.{self.pid}.{self.birth}.bin"
        struct.pack_into("<QII4Q",self.data,0,mt.MAGIC,1,mt.HEADER,self.pid,self.birth,1000,0x1450000+self.scope)
        self.data[48:112]=b"a"*64
        self.data[112:176]=b"b"*64
        struct.pack_into("<11Q",self.data,176,mt.TAPMASK,mt.TAPMASK,mt.TAPMASK,1 if host else 2,9,7,14,29,self.scope,1,1)
        self.edge(1,1 if host else 2,0,0,[9,7,14,29,91])
        self.control(17,0,[1,2,3],self.tick)
        self.control(7,0,[9,7,14+(29<<32)],self.tick+1)

    def append(self,lane,kind,flags,q,values):
        cap,width=mt.RINGS[lane]
        self.counts[lane]+=1
        seq=self.counts[lane]
        raw=bytearray(width)
        struct.pack_into("<QIHHQ",raw,0,seq,0,kind,flags,q)
        struct.pack_into("<"+"Q"*len(values),raw,24,*values)
        struct.pack_into("<I",raw,8,mt.checksum(raw[12:]))
        pos=mt.HEADER+sum(n*w for n,w in mt.RINGS[:lane])+((seq-1)%cap)*width
        self.data[pos:pos+width]=raw
        struct.pack_into("<6Q",self.data,320+48*lane,100+lane,seq,min(seq,cap),max(0,seq-cap),int(seq>cap),max(0,seq-cap))
        return seq

    def edge(self,kind,flags,call,parent,args,lane=0):
        self.tick+=1
        return self.append(lane,kind,flags,self.tick,[32,self.scope,call,parent]+args)

    def control(self,kind,flags,data,q):
        return self.append(9,kind,flags,q,data)

    def tally(self,ep,pose,lane,seq):
        row=self.cases.setdefault(ep,[2,self.scope,59,61,ep,1,0,0,lane,seq,lane,seq])
        row[7 if pose else 6]+=1
        row[10:]=[lane,seq]

    def pose(self,wire,ep,move,role,render,mask,x,phase,clip):
        gen=7+self.host
        actor=self.scope*100+role
        pair=1200+wire
        uid=self.counts[8]+111
        q=self.tick+render
        head=[uid,2,self.scope,wire,ep,move,55,59,61,4,1,pair,wire,render,role,actor,gen,mask,mt.checksum(b"world pose"),0,q]
        body=[uid,2,actor*30,clip,words(phase,1),1,words(x,0),words(0,0),words(0,0),words(1),
              words(x,0),words(0,0),words(0,0),words(1),wire]
        seq=self.append(8,13,0,q,head)
        self.append(8,13,1,q,body)
        self.tally(ep,True,8,seq)

    def stage(self,ep,wire,index,family=1,route=0,wrong=False,rescue=False):
        move=444+family
        role=int(family==5)
        alloc=self.scope*10000+ep
        start=wire*500+self.scope
        root=start+1
        find=start+2
        commit=start+3
        flags=1 if self.host else 3
        self.edge(128,1,root,0,[alloc,0,0,0,0x2341])
        self.edge(128+4,1,find,root,[alloc,0,0,0,0x101])
        self.edge(7,1,find,root,[move+int(wrong),alloc,0,0,0])
        self.edge(256+4,17,find,root,[1])
        self.edge(128+8,1,commit,root,[alloc,0,0,0,0x121])
        self.edge(7,1,commit,root,[move,alloc,0,0,0])
        self.edge(20,4,commit,root,[alloc,8,0,0])
        self.edge(256+8,17,commit,root,[alloc])
        tag=start+50
        num=self.edge(2,flags,tag,commit,[wire,ep,55,59,61])
        self.tally(ep,False,0,num)
        self.edge(4,flags,tag,commit,[move,move if index else 0,move,index+(4<<32),family])
        self.edge(3,role,tag,commit,[99,101,move,(8<<32)+7,0])
        self.edge(6,15,0,0,[wire,ep,alloc,8,1])
        self.edge(10,8,0,0,[1200+wire,wire,0,0,59])
        if self.host:self.edge(5,route,0,0,[wire,ep,59,61,role])
        self.edge(256,17,root,0,[1])
        for role_n in (0,1):
            self.pose(wire,ep,move,role_n,100,1|2|4|8,role_n+(0.4 if wrong else 0),.5,100+role_n)
            self.pose(wire,ep,move,role_n,101,32|64,role_n,.75,100+role_n)
            self.pose(wire,ep,move,role_n,102,128,role_n+1.5,.75,100+role_n)
            self.pose(wire,ep,move,role_n,103,128,role_n+1.5,.75,100+role_n)
        if rescue and not self.host:
            self.edge(20,30,alloc,8,[59,61,move,7,1])
            self.edge(20,31,alloc,8,[59,61,1,10,0])

    def save(self,folder):
        folder.mkdir(exist_ok=True,parents=True)
        start=mt.HEADER+sum(n*w for n,w in mt.RINGS)
        for i,row in enumerate(self.cases.values()):struct.pack_into("<12Q",self.data,start+mt.CASE_WIDTH*i,*row)
        path=folder/self.name
        path.write_bytes(self.data)
        return path
