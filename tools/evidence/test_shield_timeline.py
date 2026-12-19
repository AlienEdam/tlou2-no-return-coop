from pathlib import Path
import sys,io,contextlib
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parent))
import shield_timeline as st

def write(path,host,owner,unknown=False):
    version=41+host; shift=10000*host
    rows=[]
    def record(t,kind,actor=0,peer=0,gen=0,flags=0,args=(),label='',reason='',valid=0):
        args=tuple(args)+(0,)*(7-len(args))
        rows.append((t,st.ROW.pack(t+shift,version,t,actor,peer,*args,kind,gen,flags,valid,*[1.0]*12,label.encode(),reason.encode())))
    me,them=(51,62) if host else (62,51)
    gen=10+host
    record(400,1,flags=int(host),args=(3,4,1,1))
    for i in range(12):
        record(500+i*1000,8,args=(i+1,0,11+host))
        record(510+i*1000,9,args=(i+1,510+i*1000+shift,11+int(not host)))
    record(550,2,flags=1,args=(43,))
    record(1000,7,51,62,args=(31,30,2,st.sid('meatshield-knee-grab-left'),0,19,1),label='published' if owner else 'received')
    record(1004,7,51,62,args=(31,30,2,44,1000+shift,19,1),label='waited',reason='busy')
    record(1100,3,me,them,gen,16+32+2+8,(89,0,0,0,0,19,1),valid=3)
    if owner:
        record(1110,2,me,0,gen,2,(43,))
        record(1120,2,flags=0,args=(43,))
        record(1300,2,me,0,gen,2,(43,))
        if not unknown:record(2000,2,flags=1,args=(43,))
    record(1600,7,51,62,flags=1,args=(32,30,2,44,0,19,1),label='signed END')
    record(1650,6,me,0,gen,label='gun attempt')
    record(1710,6,me,0,gen+1,label='recycled')
    record(1950,4,22,0,43,int(owner),valid=3)
    record(1960,5,me,them,gen,8,(0,0,3,4,0,19,1),label='body',valid=7)
    record(2150,3,me,them,gen,4096+128+16+32+5,(0,0,0,0,0,19,1),label='ordinary' if not host else '',valid=11)
    record(2700,3,me,them,gen,5,(0,0,0,0,0,19,1),valid=3)
    record(9800,6,me,0,gen,label='tail')
    record(10200,6,me,0,gen,label='outside')
    path.write_bytes(st.HEADER.pack(0x31444c45494853,288,len(rows),len(rows),0,0,0,0,0,0)+b''.join(d for _,d in sorted(rows)))

def check(folder):
    paths=[folder/'seat0.bin',folder/'seat1.bin']
    for host in (False,True):
        for unknown in (False,True):
            for i,p in enumerate(paths):write(p,bool(i),host==bool(i),unknown)
            indexes=[st.index(p) for p in paths]
            assert len(indexes[int(host)][1])==1
            with contextlib.redirect_stderr(io.StringIO()):
                lines=list(st.timeline(paths,indexes,int(host),indexes[int(host)][1][0]))
            assert lines[0]['remoteGeneration']==10+int(not host)
            assert lines[0]['grab']['end']==(None if unknown else 2000+10000*host)
            assert sum(x.get('boundary') in ('first free host sample','first ordinary guest sample') for x in lines)==(0 if unknown else 2)
            assert sum(x.get('label')=='tail' for x in lines)==2
            assert sum(x.get('label')=='outside' for x in lines)==(2 if unknown else 0)
            assert not any(x.get('label')=='recycled' for x in lines)
            assert any(x.get('shield')=='unknown' for x in lines)
            assert any(x.get('detail')=='busy' for x in lines)
            assert sum(x.get('boundary')=='dead' for x in lines)==2
    print('PASS r640 two seat directions, signed END, unknown gap, boundaries, death, identity and eight second tail')

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as folder:
        check(Path(folder))
