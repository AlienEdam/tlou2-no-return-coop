#pragma once
#include "pin_match.hpp"
#include "partner_backpack_vm.hpp"
#include "enemy_animation.hpp"
#include "segment_lossless.hpp"
#include "runner_swing_names.hpp"
#include "stalker_swings.hpp"
#include "player_pose_math.hpp"
#include "lib/join-run/native_memory.hpp"
#pragma warning(push)
#pragma warning(disable:4324) // Native poses in frame and slot arrays require 16-byte alignment.

// The retail infected renderer copies these model rows out of a per-job scratch buffer.
// They are independent of the smaller, actor-owned core pose used by the ordinary NPC lane.
namespace standalone::enemy_segments {
namespace a=enemy_animation;
namespace p=nr_enemy::pose;
using a::Map;using Clock=std::uint64_t;using Row=std::array<float,16>;
constexpr unsigned Parts=7,MaxRows=872,MaxCore=80,Header=72,Mac=32,Chunk=1200-Header-Mac,MaxBytes=60000;
constexpr Clock FreshMs=350,OfferMs=1600,SampleMs=55;
constexpr unsigned MaxPacketsPerTick=12;
inline bool SupportedSpawner(std::uint64_t s){return infected_archetype::Runner(s)||infected_archetype::Stalker(s);}
struct Geometry {
    std::uint64_t look{},topology{};std::uint32_t skeleton{};std::uint16_t count{},core{};
    std::array<std::array<std::uint16_t,3>,Parts> spans{};
    bool operator==(const Geometry&)const=default;
};
inline bool Valid(const Geometry& g){
    if(!g.look||!g.topology||!g.skeleton||!((g.count==179&&g.core==66)||(g.count==181&&g.core==69))||
       g.spans[0]!=std::array<std::uint16_t,3>{0,g.count,g.core})return false;
    unsigned end{};
    for(const auto& s:g.spans){if(s[0]!=end||!s[1]||s[2]>s[1])return false;end+=s[1];}
    // The actual two runner layouts from probes 14–16. The final two unanimated sections
    // can trade order across looks and never inherit model rows from another layout.
    return end<=MaxRows&&g.spans[1][1]==172&&g.spans[1][2]==124&&g.spans[2][1]==50&&g.spans[2][2]==50&&
        g.spans[3][1]==97&&g.spans[3][2]==95&&g.spans[4][1]==304&&g.spans[4][2]==131&&!g.spans[5][2]&&!g.spans[6][2];
}
inline void PutGeometry(p::Out& o,const Geometry& g){
    o.Put(g.look,8);o.Put(g.topology,8);o.Put(g.skeleton,4);o.Put(g.count,2);o.Put(g.core,2);
    for(const auto& span:g.spans)for(auto v:span)o.Put(v,2);
}
inline Geometry GeometryFrom(p::In& in){
    Geometry g;g.look=in.Get(8);g.topology=in.Get(8);g.skeleton=static_cast<std::uint32_t>(in.Get(4));
    g.count=static_cast<std::uint16_t>(in.Get(2));g.core=static_cast<std::uint16_t>(in.Get(2));
    for(auto& span:g.spans)for(auto& v:span)v=static_cast<std::uint16_t>(in.Get(2));return g;
}
constexpr unsigned Required=1u|2u|16u,Allowed=31u;
struct Frame {
    std::array<p::LocalJoint,MaxCore> locals{};
    std::array<Row,MaxRows> rows{};
    p::NativePose root{};std::uint32_t sampled{},serial{};unsigned mask{};
};
inline void PutBlock(p::Out& o,const void* data,std::size_t size){
    const auto* b=static_cast<const std::uint8_t*>(data);o.bytes.insert(o.bytes.end(),b,b+size);
}
inline bool ReadBlock(p::In& in,void* dst,std::size_t size){
    if(!in.ok||in.at>in.bytes.size()||size>in.bytes.size()-in.at)return false;
    std::memcpy(dst,in.bytes.data()+in.at,size);in.at+=size;return true;
}
inline std::vector<std::uint8_t> Encode(const Geometry& g,const Frame& f){
    if(!Valid(g)||(f.mask&Required)!=Required||(f.mask&~Allowed)||!p::Finite(f.root))return {};
    p::Out o;o.bytes.reserve(MaxBytes);PutGeometry(o,g);o.Put(f.sampled,4);o.Put(f.mask,1);PutBlock(o,&f.root,sizeof(f.root));
    PutBlock(o,f.locals.data(),sizeof(p::LocalJoint)*g.core);
    for(unsigned i=0;i<Parts;++i)if(f.mask&(1u<<i))PutBlock(o,f.rows.data()+g.spans[i][0],sizeof(Row)*g.spans[i][1]);
    return o.bytes;
}
inline bool Decode(std::span<const std::uint8_t> b,const Geometry& g,Frame& f){
    if(b.size()>MaxBytes||!Valid(g))return false;p::In in{b};
    if(GeometryFrom(in)!=g)return false;f.sampled=static_cast<std::uint32_t>(in.Get(4));f.mask=static_cast<unsigned>(in.Get(1));
    if((f.mask&Required)!=Required||(f.mask&~Allowed)||!ReadBlock(in,&f.root,sizeof(f.root))||!p::Finite(f.root)||
       !ReadBlock(in,f.locals.data(),sizeof(p::LocalJoint)*g.core))return false;
    const auto finite=[](const float* v,unsigned n){for(unsigned i=0;i<n;++i)if(!std::isfinite(v[i])||std::fabs(v[i])>1000000.f)return false;return true;};
    for(unsigned i=0;i<g.core;++i){const auto& l=f.locals[i];if(!finite(l.scale.data(),4)||!p::Unit(l.rotation)||!finite(l.position.data(),4))return false;}
    for(unsigned i=0;i<Parts;++i)if(f.mask&(1u<<i)){
        const auto& s=g.spans[i];auto* rows=f.rows.data()+s[0];if(!ReadBlock(in,rows,sizeof(Row)*s[1]))return false;
        for(unsigned j=0;j<s[1];++j)if(!finite(rows[j].data(),16))return false;
    }
    return in.ok&&in.at==b.size();
}
struct Binding {Map map{};Geometry g{};std::uintptr_t handle{},instance{},resource{},hier{},names{},locals{},models{};};
inline bool Live(const Binding& b){
    std::uintptr_t instance{},resource{},hier{},names{},locals{},models{},handle{};std::uint64_t look{};std::uint32_t flags{};
    std::uint32_t skeleton{},count{};
    return b.map.actor&&a::StillMapped(b.map,b.handle)&&a::Family(b.map.actor)==1&&nr_enemy::Read(b.map.actor+0xc,flags)&&!(flags&1)&&
        nr_enemy::Read(b.map.actor+0x80,handle)&&handle==b.handle&&nr_enemy::Read(b.map.actor+0x180,look)&&look==b.map.look&&
        nr_enemy::Read(b.map.actor+0x1c0,instance)&&instance==b.instance&&
        nr_enemy::Read(instance+0x28,resource)&&resource==b.resource&&nr_enemy::Read(resource+0x50,hier)&&hier==b.hier&&
        nr_enemy::Read(resource+0x34,skeleton)&&skeleton==b.g.skeleton&&nr_enemy::Read(resource+0x48,count)&&count==b.g.count&&
        nr_enemy::Read(resource+0x68,names)&&names==b.names&&nr_enemy::Read(instance+0xe0,locals)&&locals==b.locals&&
        nr_enemy::Read(instance+0xf0,models)&&models==b.models;
}
inline bool Bind(const Map& m,Binding& b){
    if(!m.actor||!m.peerId||!SupportedSpawner(m.spawner)||a::Family(m.actor)!=1)return false;
    b={};b.map=m;b.g.look=m.look;std::uint32_t n{},table{},nodes{},offset{};std::uint8_t segments{};
    if(!nr_enemy::Read(m.actor+0x80,b.handle)||!nr_enemy::Read(m.actor+0x1c0,b.instance)||!nr_enemy::Read(b.instance+0x28,b.resource)||
       !nr_enemy::Read(b.resource+0x50,b.hier)||!nr_enemy::Read(b.resource+0x68,b.names)||!nr_enemy::Read(b.instance+0xe0,b.locals)||
       !nr_enemy::Read(b.instance+0xf0,b.models)||!nr_enemy::Read(b.resource+0x34,b.g.skeleton)||!nr_enemy::Read(b.resource+0x48,n)||
       (n!=179&&n!=181)||!nr_enemy::Read(b.hier+0x16,segments)||segments!=Parts||!nr_enemy::Read(b.hier+0x2c,table)||
       !table||table>=0x1000000||!nr_enemy::Read(b.hier+0x3c,nodes)||!nodes||nodes>=0x1000000||
       !nr_enemy::Read(b.hier+nodes+0x14,offset)||!offset||offset>=0x1000000)return false;
    b.g.count=static_cast<std::uint16_t>(n);
    for(unsigned i=0;i<Parts;++i){const auto at=b.hier+table+32u*i;auto& s=b.g.spans[i];
        if(!nr_enemy::Read(at,s[0])||!nr_enemy::Read(at+0x10,s[1])||!nr_enemy::Read(at+0x12,s[2]))return false;}
    b.g.core=b.g.spans[0][2];std::uint64_t hash=14695981039346656037ULL;
    const auto mix=[&](std::uint64_t v,unsigned size){for(unsigned i=0;i<size;++i)hash=(hash^static_cast<std::uint8_t>(v>>(8*i)))*1099511628211ULL;};
    for(unsigned i=0;i<n;++i){std::uint64_t name{};std::int32_t parent{};
        if(!nr_enemy::Read(b.names+16u*i,name)||!nr_enemy::Read(b.hier+nodes+offset+16u*i+4,parent)||parent< -1||parent>=static_cast<int>(n))return false;
        mix(name,8);mix(static_cast<std::uint32_t>(parent),4);}
    b.g.topology=hash;return Valid(b.g)&&Live(b);
}
struct Job {std::uintptr_t rows{},locals{};unsigned first{},length{};};
inline bool Plan(const Binding& b,std::uintptr_t ctx,std::uintptr_t source,unsigned seg,unsigned flags,Job& job){
    if(seg>=5||!(flags&8)||!ctx||!source)return false;
    std::uintptr_t resource{},hier{},entries{},lo{},mo{},header{},models{},locals{};std::uint32_t table{},done{};
    std::uint16_t first{},len{},animated{},jobFirst{},jobCount{};
    if(!nr_enemy::Read(ctx+0x10,resource)||resource!=b.resource||!nr_enemy::Read(resource+0x50,hier)||hier!=b.hier||
       !nr_enemy::Read(ctx+0x40,entries)||!nr_enemy::Read(entries,lo)||!nr_enemy::Read(entries+8,mo)||
       (!lo&&!mo)||(lo&&lo!=b.locals)||(mo&&mo!=b.models)||!nr_enemy::Read(ctx+0xc8,done)||(done&(1u<<seg))||
       !nr_enemy::Read(hier+0x2c,table)||!table||table>=0x1000000)return false;
    const auto entry=hier+table+32u*seg;
    if(!nr_enemy::Read(entry,first)||!nr_enemy::Read(entry+0x10,len)||!nr_enemy::Read(entry+0x12,animated)||
       b.g.spans[seg]!=std::array<std::uint16_t,3>{first,len,animated}||!nr_enemy::Read(source+0x38,header)||
       !nr_enemy::Read(header,jobFirst)||!nr_enemy::Read(header+0x10,jobCount)||first<jobFirst)return false;
    const auto start=static_cast<unsigned>(first-jobFirst);
    if(start>=jobCount||len>jobCount-start||!nr_enemy::Read(source+0x58,models)||models<0x10000||(models&15)||
       models>UINTPTR_MAX-64ull*(start+1+len)||(!seg&&(!nr_enemy::Read(source+0x50,locals)||locals<0x10000||(locals&15)||
       locals>UINTPTR_MAX-sizeof(p::LocalJoint)*b.g.core)))return false;
    job={models+64ull*(start+1),locals,first,len};return true;
}
struct Prepared {
    Frame f{};std::array<player_math::Affine,MaxRows> bones{};std::array<bool,MaxRows> usable{};
};
inline void Prepare(const Frame& f,const Geometry& g,Prepared& out){
    out.f=f;
    for(unsigned s=0;s<5;++s)if(f.mask&(1u<<s)){
        const auto& range=g.spans[s];
        for(unsigned j=range[0];j<unsigned(range[0])+range[1];++j){
            auto m=player_math::IdentityMatrix;
            for(unsigned r=0;r<3;++r)for(unsigned c=0;c<4;++c)m[c*4+r]=f.rows[j][r*4+c];
            out.usable[j]=player_math::DecomposeAffine(m,out.bones[j]);
        }
    }
}
inline void Blend(const Geometry& g,const Prepared& x,const Prepared& y,float t,Frame& out){
    if(t<=0){out=x.f;return;}if(t>=1){out=y.f;return;}
    out=y.f;out.mask=x.f.mask&y.f.mask;
    for(unsigned i=0;i<g.core;++i){const auto& l=x.f.locals[i];const auto& r=y.f.locals[i];
        out.locals[i]={p::Lerp4(l.scale,r.scale,t),p::Nlerp(l.rotation,r.rotation,t),p::Lerp4(l.position,r.position,t)};}
    for(unsigned s=0;s<5;++s)if(out.mask&(1u<<s)){
        const auto& range=g.spans[s];
        for(unsigned i=range[0];i<unsigned(range[0])+range[1];++i){
            if(!x.usable[i]||!y.usable[i]){out.rows[i]=t<.5f?x.f.rows[i]:y.f.rows[i];continue;}
            player_math::Affine w;w.rigid=player_math::BlendPose(x.bones[i].rigid,y.bones[i].rigid,t);
            for(unsigned k=0;k<6;++k)w.upper[k]=x.bones[i].upper[k]+(y.bones[i].upper[k]-x.bones[i].upper[k])*t;
            const auto m=player_math::MatrixFromAffine(w);
            for(unsigned r=0;r<3;++r)for(unsigned c=0;c<4;++c)out.rows[i][r*4+c]=m[c*4+r];
            for(unsigned k=12;k<16;++k)out.rows[i][k]=x.f.rows[i][k]+(y.f.rows[i][k]-x.f.rows[i][k])*t;
        }
    }
}
struct Slot {
    SRWLOCK mutex=SRWLOCK_INIT;std::atomic<std::uintptr_t> lo{},mo{};
    Binding binding{};Map checked{};Clock scanned{},offered{},peerAt{},lastSample{},began{},published{},received{},previousAt{},presented{};
    std::uint64_t ticket{},peerTicket{};std::uintptr_t context{};unsigned version{},latest{},cycle{},verifiedParts{};bool onHost{},baseApplied{};
    std::uint32_t fromSerial{};float mix{};
    Frame stage{},ready{};std::array<Prepared,2> incoming{};
    void Reset(const Binding& next,bool host,std::uint64_t lease){
        ++version;binding=next;onHost=host;ticket=lease;peerTicket=0;context=0;baseApplied=false;verifiedParts=0;
        offered=peerAt=lastSample=began=published=received=previousAt=presented=0;stage.mask=ready.mask=0;
        lo.store(next.locals);mo.store(next.models);
    }
};
inline std::array<Slot,a::Slots> slots{};
inline std::atomic<std::uint64_t> nextTicket{1},captured{},sent{},received{},applied{},optionalWrites{},expired{},incompatible{},bad{},bytesSent{};
inline std::atomic<std::uint32_t> sequence{};
inline std::atomic<std::uint64_t> renderPeakUs{},decodePeakUs{},encodePeakUs{},decodeBudgetDrops{};
struct Guard {
    SRWLOCK* ptr{};explicit Guard(SRWLOCK& lock){if(TryAcquireSRWLockExclusive(&lock))ptr=&lock;}
    void Unlock(){if(ptr){ReleaseSRWLockExclusive(ptr);ptr=nullptr;}}
    ~Guard(){Unlock();}
    explicit operator bool()const{return ptr!=nullptr;}
};
inline void Scan(Clock now){
    static unsigned cursor{};if(!a::active.load())return;
    // Keep the map writer independent of the animation and socket threads. A dead or moved
    // slot is also rejected by Live/CurrentMap at every use, before this scan reaches it.
    const unsigned size=(std::min)(a::count.load(),a::Slots);
    if(!size)return;
    for(unsigned i=0;i<(std::min)(4u,size);++i){
        const unsigned index=cursor++%size;Map m;if(!a::GetMap(index,m))continue;
        auto& s=slots[index];Guard lock(s.mutex);if(!lock)continue;
        if(s.checked==m&&s.onHost==a::host.load()&&s.scanned&&now-s.scanned<500)continue;
        s.scanned=now;s.checked=m;if(s.binding.map==m&&s.onHost==a::host.load()&&Live(s.binding))continue;
        Binding b{};if(!Bind(m,b))b={};
        s.Reset(b,a::host.load(),++nextTicket);
    }
}
inline bool ActivePair(const Slot& s,Clock now){return s.peerTicket&&s.peerAt&&now>=s.peerAt&&now-s.peerAt<=OfferMs;}
inline bool Presenting(const Map& m,Clock now){
    unsigned index{};Map owner;if(!a::Find(m.actor,0,0,index,owner)||owner!=m)return false;
    auto& s=slots[index];Guard lock(s.mutex);
    return lock&&s.binding.map==m&&s.baseApplied&&s.presented&&now>=s.presented&&now-s.presented<=55&&
        Live(s.binding)&&a::GuestControls(m)&&!paired_melee::channel.Protect(m,now);
}
inline bool CopyJob(const Binding& b,const Job& job,unsigned seg,Frame& f,bool write){
    if(!job.length||job.first>=MaxRows||job.length>MaxRows-job.first||b.g.core>MaxCore)return false;
    const auto bytes=sizeof(Row)*job.length,localBytes=sizeof(p::LocalJoint)*b.g.core;
    if(write){
        if(!a::Writable(job.rows,bytes)||(!seg&&(!a::Writable(job.locals,localBytes)||
           (job.rows<job.locals+localBytes&&job.locals<job.rows+bytes))))return false;
        __try{
            std::memcpy(reinterpret_cast<void*>(job.rows),f.rows.data()+job.first,bytes);
            if(!seg)std::memcpy(reinterpret_cast<void*>(job.locals),f.locals.data(),localBytes);
            return true;
        }__except(NR_FREEZE_FILTER(60, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
    return native_join::native::ReadBytes(job.rows,f.rows.data()+job.first,bytes)&&
           (seg||native_join::native::ReadBytes(job.locals,f.locals.data(),localBytes));
}
inline bool RowsMatch(const Job& j,const Frame& expected){
    __try{return std::memcmp(reinterpret_cast<const void*>(j.rows),expected.rows.data()+j.first,sizeof(Row)*j.length)==0;}
    __except(NR_FREEZE_FILTER(61, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline std::atomic<std::uint64_t> verifiedBase{},changedRows{};
inline void Trace(const Slot& s,const Frame& f,unsigned mask,bool host){
    const auto& m=s.binding.map;if(!runner_trace::Runner(m.id))return;
    // Three deterministic visible-part rows fingerprint the actual palette. Keep each half
    // in an exact integer float so private trace comparison is lossless even past 2^24.
    std::uint32_t crc=2166136261u;
    for(const unsigned part:{0u,1u,4u}){
        const auto& span=s.binding.g.spans[part];const auto& row=f.rows[span[0]+span[1]/2];
        crc=(crc^nr_pose_transport::Crc({reinterpret_cast<const std::uint8_t*>(row.data()),sizeof(row)}))*16777619u;
    }
    const unsigned count=(mask&1u)+((mask>>1)&1u)+((mask>>2)&1u)+((mask>>3)&1u)+((mask>>4)&1u);
    const auto from=host?f.serial:s.fromSerial;
    runner_trace::Push(runner_trace::Kind::Segment,host?1u:2u,m.id,m.spawner,f.serial,
        {static_cast<float>(count),static_cast<float>(mask),static_cast<float>(m.occurrence),static_cast<float>(from&65535),
         static_cast<float>(from>>16),host?1.f:s.mix,static_cast<float>(crc&65535),static_cast<float>(crc>>16)});
}
inline bool Select(Slot& s,Clock now){
    if(!s.received||!s.previousAt||now<s.received||now-s.received>220||s.received-s.previousAt>220)return false;
    const auto& y=s.incoming[s.latest];const auto& x=s.incoming[s.latest^1];
    const auto us=static_cast<std::int32_t>(y.f.sampled-x.f.sampled);
    float d2{};for(unsigned i=0;i<3;++i){const float d=x.f.root.position[i]-y.f.root.position[i];d2+=d*d;}
    if(us<=0||us>240000||d2>=2.25f)return false;
    const float t=(std::min)(1.f,static_cast<float>(now-s.received)*1000.f/static_cast<float>(us));
    Blend(s.binding.g,x,y,t,s.stage);s.fromSerial=x.f.serial;s.mix=t;return true;
}
using CopyOut=std::uint64_t(__fastcall*)(void*,void*,void*,unsigned,unsigned);
inline CopyOut original{};
inline std::uint64_t __fastcall Hook(void* ctx,void* other,void* input,unsigned seg,unsigned flags){
    std::uint64_t bagResult{};
    if(partner_backpack::ObserveBagPalette(original,ctx,other,input,seg,flags,bagResult))return bagResult;
    if(!a::active.load()||seg>=5||!(flags&8)||!input)return original(ctx,other,input,seg,flags);
    const auto error=GetLastError();const auto c=reinterpret_cast<std::uintptr_t>(ctx),src=reinterpret_cast<std::uintptr_t>(input);
    std::uintptr_t entries{},lo{},mo{};unsigned index=a::Slots,version{},cycle{};Job job;bool record=false,checkRows=false;
    if(nr_enemy::Read(c+0x40,entries)&&nr_enemy::Read(entries,lo)&&nr_enemy::Read(entries+8,mo)){
        const unsigned count=(std::min)(a::count.load(),a::Slots);
        for(unsigned i=0;i<count;++i)if((lo&&slots[i].lo.load()==lo)||(mo&&slots[i].mo.load()==mo)){index=i;break;}
    }
    if(index<a::Slots){
        const a::Timing timing{renderPeakUs};
        auto& s=slots[index];Guard lock(s.mutex);const auto now=GetTickCount64();
        if(lock&&s.onHost==a::host.load()&&Live(s.binding)&&Plan(s.binding,c,src,seg,flags,job)){
            if(s.onHost){
                if(ActivePair(s,now)){
                    if(!seg){
                        if(s.context&&now>=s.began&&now-s.began<=150&&(s.stage.mask&Required)==Required){
                            s.ready=s.stage;s.ready.serial=++sequence;s.published=now;++captured;Trace(s,s.ready,s.ready.mask,true);
                        }
                        s.context=0;s.stage.mask=0;
                        if((!s.lastSample||now-s.lastSample>=SampleMs)&&a::ReadRoot(s.binding.map.actor,s.stage.root)){
                            s.lastSample=s.began=now;s.context=c;++s.cycle;s.stage.sampled=static_cast<std::uint32_t>(a::Micros());
                        }
                    }
                    record=s.context==c&&now>=s.began&&now-s.began<=150;version=s.version;cycle=s.cycle;
                }
            }else if(a::GuestControls(s.binding.map)&&!paired_melee::channel.Protect(s.binding.map,now)){
                if(!seg){s.baseApplied=false;s.presented=0;s.verifiedParts=0;s.context=c;s.began=now;s.stage.mask=0;++s.cycle;Select(s,now);}
                if(s.context==c&&now>=s.began&&now-s.began<=150&&(!seg||s.baseApplied)&&(s.stage.mask&(1u<<seg))&&
                   Live(s.binding)&&a::GuestControls(s.binding.map)&&!paired_melee::channel.Protect(s.binding.map,now)&&CopyJob(s.binding,job,seg,s.stage,true)){
                    if(!seg){s.baseApplied=true;++applied;}else ++optionalWrites;
                    version=s.version;cycle=s.cycle;checkRows=true;
                }
            }else if(!s.onHost){s.baseApplied=false;s.context=0;s.presented=0;}
        }
    }
    // The retail copy-out owns scratch for this invocation. Never retain a row pointer or hold a lock across it.
    SetLastError(error);const auto result=original(ctx,other,input,seg,flags);const auto outgoing=GetLastError();
    if(record||checkRows){
        auto& s=slots[index];Guard lock(s.mutex);
        const a::Timing timing{renderPeakUs};
        if(lock&&s.version==version&&s.cycle==cycle&&s.context==c&&Live(s.binding)){
            if(record&&s.onHost&&CopyJob(s.binding,job,seg,s.stage,false))s.stage.mask|=1u<<seg;
            if(checkRows&&!s.onHost&&s.baseApplied){
                if(!RowsMatch(job,s.stage)){s.baseApplied=false;s.presented=0;++changedRows;}
                else{
                    const auto before=s.verifiedParts;s.verifiedParts|=1u<<seg;
                    if(!seg){s.presented=GetTickCount64();++verifiedBase;}
                    if((before&Required)!=Required&&(s.verifiedParts&Required)==Required)Trace(s,s.stage,s.verifiedParts,false);
                }
            }
        }
    }
    SetLastError(outgoing);return result;
}
struct Packet {
    std::uint8_t kind{},count{},index{};std::uint64_t hostBoot{},guestBoot{},spawner{},guestId{},hostId{},ticket{};
    std::uint32_t run{},encounter{},serial{};std::uint16_t occurrence{},total{};
};
inline bool Marker(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='S'&&w[2]=='G'&&w[3]=='1';}
inline bool ReadPacket(std::span<const std::uint8_t> w,Packet& h){
    if(w.size()<=Header+Mac||w.size()>1200||!Marker(w))return false;p::In in{w.first(Header)};
    if(in.Get(4)!=0x3147534e||in.Get(1)!=1)return false;
    h.kind=static_cast<std::uint8_t>(in.Get(1));h.count=static_cast<std::uint8_t>(in.Get(1));h.index=static_cast<std::uint8_t>(in.Get(1));
    h.hostBoot=in.Get(8);h.guestBoot=in.Get(8);h.run=static_cast<unsigned>(in.Get(4));h.encounter=static_cast<unsigned>(in.Get(4));
    h.spawner=in.Get(8);h.occurrence=static_cast<std::uint16_t>(in.Get(2));h.total=static_cast<std::uint16_t>(in.Get(2));
    h.serial=static_cast<std::uint32_t>(in.Get(4));h.guestId=in.Get(8);h.hostId=in.Get(8);h.ticket=in.Get(8);
    return in.ok&&in.at==Header&&h.hostBoot&&h.guestBoot&&h.run&&h.encounter&&h.spawner&&h.hostId&&h.guestId&&h.ticket&&
        ((h.kind==1&&!h.serial&&h.total==66)||(h.kind==2&&h.serial))&&h.total&&h.total<=MaxBytes+nr_pose_transport::EnvelopeBytes&&
        h.count==(h.total+Chunk-1)/Chunk&&h.count<=63&&h.index<h.count&&
        w.size()-Header-Mac==(std::min)(std::size_t(Chunk),std::size_t(h.total)-h.index*Chunk);
}
template<class Sign> std::vector<std::uint8_t> PacketBytes(const Packet& h,std::span<const std::uint8_t> payload,Sign& sign){
    p::Out o;o.bytes.reserve(Header+payload.size()+Mac);
    o.Put(0x3147534e,4);o.Put(1,1);o.Put(h.kind,1);o.Put(h.count,1);o.Put(h.index,1);
    o.Put(h.hostBoot,8);o.Put(h.guestBoot,8);o.Put(h.run,4);o.Put(h.encounter,4);o.Put(h.spawner,8);o.Put(h.occurrence,2);o.Put(h.total,2);
    o.Put(h.serial,4);o.Put(h.guestId,8);o.Put(h.hostId,8);o.Put(h.ticket,8);
    o.bytes.insert(o.bytes.end(),payload.begin(),payload.end());
    const auto mac=sign(std::span<const std::uint8_t>(o.bytes));o.bytes.insert(o.bytes.end(),mac.begin(),mac.end());return o.bytes;
}
inline Packet For(const nr_enemy::Link& link,const Slot& s,unsigned kind,unsigned total,std::uint32_t serial){
    const auto& m=s.binding.map;Packet h;h.kind=static_cast<std::uint8_t>(kind);h.count=static_cast<std::uint8_t>((total+Chunk-1)/Chunk);
    h.hostBoot=link.hostBoot;h.guestBoot=link.joinBoot;h.run=link.run;h.encounter=link.encounter;h.spawner=m.spawner;h.occurrence=m.occurrence;
    h.total=static_cast<std::uint16_t>(total);h.serial=serial;h.guestId=link.host?m.peerId:m.id;h.hostId=link.host?m.id:m.peerId;
    h.ticket=link.host?s.peerTicket:s.ticket;return h;
}
inline bool Matches(const Packet& h,const nr_enemy::Link& l,const Map& m,std::uint64_t scope){
    return m.scope==scope&&h.hostBoot==l.hostBoot&&h.guestBoot==l.joinBoot&&h.run==l.run&&h.encounter==l.encounter&&
        h.spawner==m.spawner&&h.occurrence==m.occurrence&&h.guestId==(l.host?m.peerId:m.id)&&h.hostId==(l.host?m.id:m.peerId);
}
struct Assembly {
    std::uint64_t lease{},bits{};std::uint32_t serial{};unsigned length{};Clock at{};
    std::array<std::uint8_t,MaxBytes+nr_pose_transport::EnvelopeBytes> data{};
    std::span<const std::uint8_t> Add(const Packet& h,std::span<const std::uint8_t> payload,Clock now){
        if(lease!=h.ticket){serial=0;lease=h.ticket;}
        if(serial&&h.serial<serial)return {};
        if(serial!=h.serial){serial=h.serial;bits=0;length=h.total;at=now;}
        if(length!=h.total||now<at||now-at>FreshMs||bits&(1ULL<<h.index))return {};
        std::memcpy(data.data()+h.index*Chunk,payload.data(),payload.size());bits|=1ULL<<h.index;
        return bits==(1ULL<<h.count)-1?std::span<const std::uint8_t>(data.data(),length):std::span<const std::uint8_t>{};
    }
};
inline std::array<Assembly,a::Slots> assembly{};
inline nr_pose_transport::Codec codec{};
struct Sending{Map owner{};Packet header{};unsigned slot{},version{};Clock sampled{};std::vector<std::uint8_t> payload;};
inline Sending tx{};
inline unsigned cursor{};
inline std::uint64_t workerScope{};
inline std::array<std::uint32_t,a::Slots> sentFrame{};
// One short burst supports fragmented frames. Repeated sends in one worker tick never
// refill it. Control, core motion and combat have their own earlier opportunities to send.
struct ByteBudget {
    static constexpr unsigned Burst=1200*MaxPacketsPerTick,PerMs=512;
    unsigned left{Burst};Clock at{};bool started{};
    void Tick(Clock now){
        if(!started||now<at){left=Burst;started=true;}
        else left=(std::min)(Burst,left+static_cast<unsigned>((std::min)(now-at,Clock{Burst/PerMs+1}))*PerMs);
        at=now;
    }
};
inline ByteBudget budget{};
inline Clock decodeWindow{};inline unsigned decodedInWindow{};
inline void Worker(std::uint64_t scope){
    if(scope==workerScope)return;workerScope=scope;tx={};sentFrame={};cursor=0;budget={};decodeWindow=0;decodedInWindow=0;
    for(auto& x:assembly){x.lease=0;x.serial=0;x.bits=0;}
}
template<class Verify> bool Receive(std::span<const std::uint8_t> w,const nr_enemy::Link& l,std::uint64_t scope,Clock now,Verify&& verify){
    if(!Marker(w))return false;Worker(scope);Packet h;
    if(!l.Fresh(now)||!a::active.load()||!ReadPacket(w,h)||((h.kind==1)!=l.host)||!verify(w.first(w.size()-Mac),w.last(Mac))){++bad;return true;}
    unsigned index{};Map m;if(!a::Find(0,h.spawner,h.occurrence,index,m)||!Matches(h,l,m,scope))return true;
    Geometry g{};unsigned version{};auto& s=slots[index];const auto data=w.subspan(Header,w.size()-Header-Mac);
    {
        Guard lock(s.mutex);if(!lock||s.binding.map!=m||s.onHost!=l.host)return true;
        g=s.binding.g;version=s.version;
        if(l.host){
            p::In in{data};const auto other=GeometryFrom(in);
            if(h.ticket<s.peerTicket)return true;
            if(!in.ok||in.at!=data.size()||other!=g){
                ++incompatible;s.peerTicket=h.ticket;s.peerAt=0;s.context=0;s.stage.mask=s.ready.mask=0;s.published=0;return true;
            }
            if(h.ticket!=s.peerTicket){s.context=0;s.stage.mask=0;s.ready.mask=0;s.published=0;}
            s.peerTicket=h.ticket;s.peerAt=now;return true;
        }
        if(h.ticket!=s.ticket)return true;
    }
    const auto joined=assembly[index].Add(h,data,now);if(joined.empty())return true;
    if(!decodeWindow||now<decodeWindow||now-decodeWindow>=15){decodeWindow=now;decodedInWindow=0;}
    if(decodedInWindow>=2){++decodeBudgetDrops;return true;}++decodedInWindow;
    const a::Timing timing{decodePeakUs};
    static thread_local std::vector<std::uint8_t> raw;static thread_local Frame f;static thread_local Prepared prepared;
    if(!codec.Unpack(joined,MaxBytes,raw)||!Decode(raw,g,f)){++bad;return true;}
    f.serial=h.serial;Prepare(f,g,prepared);
    Guard lock(s.mutex);if(!lock||s.version!=version||s.binding.map!=m||s.ticket!=h.ticket||!a::CurrentMap(m))return true;
    s.latest^=1u;s.incoming[s.latest]=prepared;s.previousAt=s.received;s.received=now;++received;return true;
}
template<class Sign,class Transmit> void Send(const nr_enemy::Link& l,std::uint64_t scope,Clock now,Sign&& sign,Transmit&& transmit){
    Worker(scope);if(!l.Fresh(now)||!a::active.load()||a::host.load()!=l.host)return;
    const unsigned size=(std::min)(a::count.load(),a::Slots);if(!size)return;
    if(!l.host){
        for(unsigned i=0;i<size;++i){
            const unsigned index=cursor++%size;auto& s=slots[index];Packet h;Geometry g;
            {
                Guard lock(s.mutex);
                if(!lock||s.onHost||!s.binding.map.actor||s.binding.map.scope!=scope||
                   (s.offered&&now>=s.offered&&now-s.offered<600)||!a::CurrentMap(s.binding.map))continue;
                g=s.binding.g;h=For(l,s,1,66,0);s.offered=now;
            }
            p::Out o;PutGeometry(o,g);const auto packet=PacketBytes(h,o.bytes,sign);transmit(packet);break;
        }
        return;
    }
    if(tx.payload.empty()){
        for(unsigned i=0;i<size;++i){
            const unsigned index=cursor++%size;auto& s=slots[index];static thread_local Frame f;Geometry g;Packet h;
            {
                Guard lock(s.mutex);if(!lock||!s.onHost||s.binding.map.scope!=scope||!ActivePair(s,now)||!s.published||
                    now<s.published||now-s.published>180||!s.ready.mask||sentFrame[index]==s.ready.serial||!a::CurrentMap(s.binding.map))continue;
                f=s.ready;g=s.binding.g;tx.owner=s.binding.map;tx.slot=index;tx.version=s.version;tx.sampled=s.published;
                h=For(l,s,2,1,f.serial);sentFrame[index]=f.serial;
            }
            const a::Timing timing{encodePeakUs};const auto raw=Encode(g,f);if(!raw.empty())tx.payload=codec.Pack(raw,MaxBytes);
            if(tx.payload.empty()||tx.payload.size()>UINT16_MAX){tx.payload.clear();++bad;return;}
            h.total=static_cast<std::uint16_t>(tx.payload.size());h.count=static_cast<std::uint8_t>((h.total+Chunk-1)/Chunk);tx.header=h;break;
        }
    }
    if(tx.payload.empty())return;
    {
        auto& s=slots[tx.slot];Guard lock(s.mutex);if(!lock)return;
        if(s.version!=tx.version||s.binding.map!=tx.owner||s.peerTicket!=tx.header.ticket||!ActivePair(s,now)||
           !a::CurrentMap(tx.owner)||now<tx.sampled||now-tx.sampled>240){tx.payload.clear();++expired;return;}
    }
    budget.Tick(now);
    for(unsigned i=0;i<MaxPacketsPerTick&&tx.header.index<tx.header.count;++i){
        const auto at=std::size_t(tx.header.index)*Chunk;const auto bytes=std::span<const std::uint8_t>(tx.payload);
        const auto part=bytes.subspan(at,(std::min)(std::size_t(Chunk),bytes.size()-at));
        const auto wireBytes=static_cast<unsigned>(Header+part.size()+Mac);if(wireBytes>budget.left)return;
        const auto pkt=PacketBytes(tx.header,part,sign);if(!transmit(pkt))return;budget.left-=wireBytes;++tx.header.index;bytesSent+=pkt.size();
    }
    if(tx.header.index==tx.header.count){tx.payload.clear();++sent;}
}
inline bool Install(std::uintptr_t base){
    constexpr std::uintptr_t addr=0x1699bd0;
    if(!::standalone::pin_match::Matches(base,{"present enemy segments",addr,0x60,0x2ee98b21d70a7495ULL})||MH_CreateHook(reinterpret_cast<void*>(base+addr),reinterpret_cast<void*>(&Hook),
        reinterpret_cast<void**>(&original))!=MH_OK)return false;
    a::presentedSegments=&Presenting;return true;
}
inline std::string Status(){
    return "{\"captured\":"+std::to_string(captured.load())+",\"sent\":"+std::to_string(sent.load())+",\"received\":"+std::to_string(received.load())+
        ",\"baseWrites\":"+std::to_string(applied.load())+",\"verifiedBase\":"+std::to_string(verifiedBase.load())+
        ",\"changedRows\":"+std::to_string(changedRows.load())+",\"extensionWrites\":"+std::to_string(optionalWrites.load())+
        ",\"incompatibleOffers\":"+std::to_string(incompatible.load())+",\"expired\":"+std::to_string(expired.load())+
        ",\"invalid\":"+std::to_string(bad.load())+",\"wireBytes\":"+std::to_string(bytesSent.load())+
        ",\"renderPeakUs\":"+std::to_string(renderPeakUs.load())+",\"decodePeakUs\":"+std::to_string(decodePeakUs.load())+
        ",\"encodePeakUs\":"+std::to_string(encodePeakUs.load())+",\"decodeBudgetDrops\":"+std::to_string(decodeBudgetDrops.load())+"}";
}
}
#pragma warning(pop)
