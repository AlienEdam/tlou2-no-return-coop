// SPDX-License-Identifier: GPL-3.0-only
// Included inside partner_backpack, after the draw mask readers.
namespace orientation {
using namespace backpack_job;
using Body=native_join::Body;
using Phase=partner_hideout::InventoryPhase;
using Frame=tw_player_root_commit::Frame;
using measure::Point;
using Axes=std::array<Point,3>;
inline constexpr unsigned Capacity=384;
inline std::atomic<bool> enabled{true}; // Offline A/B only. No live switch.
struct Source {
    unsigned stream{},seq{},lower{},upper{};
    float fraction{};
    Id us{},selectedDraw{};
};
struct Request {
    Source source{};
    Handle owner{};
    Ptr actor{};
    Phase phase{};
    bool loose{},placed{};
    player_math::Quaternion relative{};
    void Stage(Handle h,Ptr body,Source key,const partner_hideout::Inventory& v){
        if(!enabled.load(std::memory_order_relaxed))return;
        *this={key,h,body,v.phase,v.bag.off,partner_hideout::Track(v.bag),v.bag.rotation};
    }
};
struct Clip {
    Id sid{};
    unsigned source{};
    float frame{};
    std::uint16_t count{};
    bool bench{},advanced{};
};
struct Program {
    std::array<Clip,8> clips{};
    unsigned count{};
    bool complete{};
};
struct Skin {measure::Rows inverse{},rows{};player_math::Matrix world{};};
struct Row {
    Id id{},tick{};
    Request request{};
    Binding binding{};
    Ptr control{},asset{};
    unsigned hierarchy{};
    player_math::Quaternion player{},prop{};
    Frame attachment{};
    DrawState loose{},worn{};
    bool playerKnown{},propKnown{},frameKnown{},drawn{},drawLoose{};
    Axes basis{};
    Program program{};
};
struct Slot {std::atomic_flag busy{};Row row{};};
struct History {
    std::array<Slot,Capacity> slots{};
    std::atomic<Id> count{},missed{};
    std::atomic<unsigned> tail{};
    template<class Fn> bool Edit(Id id,Fn op){
        auto& slot=slots[(id-1)%Capacity];
        if(slot.busy.test_and_set(std::memory_order_acquire)){++missed;return false;}
        const bool ok=op(slot.row);
        slot.busy.clear(std::memory_order_release);
        return ok;
    }
    bool Copy(Id id,Row& row){
        return id&&Edit(id,[&](const Row& item){
            if(item.id!=id)return false;
            row=item;return true;
        });
    }
};
inline History history[2]{};
static_assert(sizeof(history)<=512*1024);

// Inverse bind maps a model vector to joint space. Invert its linear
// part, then apply the submitted skin and world transforms as directions.
inline bool Basis(const Skin& s,Axes& out){
    using measure::Dot;using measure::Cross;
    const auto& m=s.inverse;
    const Point x{m[0],m[4],m[8]},y{m[1],m[5],m[9]},z{m[2],m[6],m[10]};
    const Axes cof{Cross(y,z),Cross(z,x),Cross(x,y)};
    const float det=Dot(x,cof[0]);
    if(!std::isfinite(det)||std::abs(det)<1e-7f)return false;
    for(unsigned axis=0;axis<3;++axis){
        const Point bind{cof[0][axis]/det,cof[1][axis]/det,cof[2][axis]/det};
        Point local{};
        for(unsigned j=0;j<3;++j)local[j]=Dot({s.rows[4*j],s.rows[4*j+1],s.rows[4*j+2]},bind);
        for(unsigned j=0;j<3;++j)out[axis][j]=Dot({s.world[j],s.world[4+j],s.world[8+j]},local);
        if(!backpack_track::Bounded(out[axis],100))return false;
    }
    return std::abs(Dot(out[0],Cross(out[1],out[2])))>1e-7f;
}
inline Id Palette(Ticket t,const Binding& binding,bool loose,Ptr asset,const Skin& skin,Id now){
    if(!t.row||t.row!=active[t.seat].load(std::memory_order_acquire))return 0;
    Axes axes{};if(!Basis(skin,axes))return 0;
    return history[t.seat].Edit(t.row,[&](Row& r){
        if(t.row!=r.id||t.row!=active[t.seat].load()||now<r.tick||now-r.tick>180||
           !drawing::SameDrawBinding(r.binding,binding)||(loose&&asset!=r.asset))return false;
        r.basis=axes;r.drawn=true;r.drawLoose=loose;return true;
    })?t.row:0;
}
inline bool BenchClip(Id sid,unsigned source){
    using namespace nr_clip_packages;
    for(auto it=std::lower_bound(std::begin(Clips),std::end(Clips),sid);it!=std::end(Clips)&&*it==sid;++it){
        const auto i=it-std::begin(Clips);
        if(Namespaces[i]==source&&std::string_view(Names[Packages[i]]).find("workbench")!=std::string_view::npos)return true;
    }
    return false;
}
// Read the native bag program, never its owner's craft hint. As in the
// player blend observer the builder returns the word after the header.
inline Program Decode(Ptr list,Ptr result,unsigned hierarchy){
    Ptr base{};unsigned capacity{},end{};
    if(!list||!result||!mem::Read(list,base)||!base||!mem::Read(list+8,capacity)||
       !mem::Read(list+12,end)||end>capacity||base>UINTPTR_MAX-4ull*capacity||
       result<base+4||(result-base)%4)return {};
    const auto first=(result-base)/4-1;
    thread_local std::array<unsigned,1280> words;
    if(first>=end||end-first>words.size()||!mem::ReadBytes(result-4,words.data(),4*(end-first)))return {};
    Program p{};
    for(unsigned i=0;i<end-first;){
        const unsigned op=words[i]&65535,n=words[i]>>16;
        if(!n||n>end-first-i||(i==0)!=(op==3)||(op==3&&n!=2))return {};
        if(op==4){p.complete=n==2&&i+n==end-first;return p.complete?p:Program{};}
        if(op==7){
            if(n!=6||p.count==p.clips.size())return {};
            auto& c=p.clips[p.count++];
            const Ptr art=words[i+2]|(Ptr(words[i+3])<<32);
            Ptr data{};unsigned rig{};
            c.frame=std::bit_cast<float>(words[i+5]);
            if(!art||!mem::Read(art+0x18,c.sid)||!c.sid||!mem::Read(art+0x50,c.source)||
               !mem::Read(art+0x38,data)||!data||!mem::Read(data+4,rig)||rig!=hierarchy||
               !mem::Read(data+0x22,c.count)||!c.count||!std::isfinite(c.frame)||c.frame<0||c.frame>c.count-1)return {};
            c.bench=BenchClip(c.sid,c.source);
        }
        i+=n;
    }
    return {};
}
inline bool Current(unsigned seat,const Row& r,Ptr control,Ptr ctx){
    Ptr ac{},asset{},group{},resource{};
    const auto& b=r.binding;
    return control&&control==r.control&&b.prop&&r.asset&&r.hierarchy&&ctx&&mem::Read(ctx,asset)&&asset==r.asset&&
        Same(mem::Seat(seat),b.owner)&&SameInstance(Bound(b.owner),b)&&mem::Read(b.prop+0x1b8,ac)&&ac==control&&
        mem::Read(b.prop+0x1c0,group)&&group&&mem::Read(group+0x28,resource)&&resource==asset;
}
inline void AfterProgram(Ticket t,Ptr ac,Ptr ctx,Ptr list,Ptr result){
    const auto error=GetLastError();
    auto& h=history[t.seat];Row r{},prev{};
    if(t.row&&t.row==active[t.seat].load()&&h.Copy(t.row,r)&&GetTickCount64()-r.tick<=180&&Current(t.seat,r,ac,ctx)){
        auto p=Decode(list,result,r.hierarchy);
        if(p.complete&&h.Copy(t.row-1,prev)&&prev.control==ac&&prev.asset==r.asset&&SameInstance(prev.binding,r.binding)&&
           r.request.source.stream==prev.request.source.stream&&r.tick-prev.tick<=180){
            for(unsigned i=0;i<p.count;++i)for(unsigned j=0;j<prev.program.count;++j){
                auto& a=p.clips[i];const auto& b=prev.program.clips[j];
                if(a.sid==b.sid&&a.source==b.source&&a.count==b.count&&a.frame>b.frame)a.advanced=true;
            }
        }
        if(Current(t.seat,r,ac,ctx))h.Edit(t.row,[&](Row& row){
            if(t.row!=active[t.seat].load()||row.id!=t.row)return false;
            row.program=p;return true;
        });
    }
    SetLastError(error);
}

inline void Close(){
    for(unsigned i=0;i<2;++i){active[i].store(0,std::memory_order_release);controls[i].store(0,std::memory_order_relaxed);}
}
// This is the only sampling pass on the movement thread. Both ordinary
// movement decisions have returned. Never substitute a render root for a bound one.
template<class BoundReader>
inline void Sample(unsigned seat,const Request& request,Id now,BoundReader read,decltype(&WornPart) costume){
    auto& h=history[seat];
    if(!enabled.load(std::memory_order_relaxed)||!request.actor||!request.source.us)return;
    if(request.loose||partner_hideout::Acting(request.phase))h.tail=16;
    else if(h.tail.load())--h.tail;
    else return;
    Row r{};r.request=request;r.tick=now;
    if(!Same(request.owner,mem::Seat(seat)))return;
    const auto b=drawing::DrawBinding(request.owner,false);
    if(!b.actor||b.actor!=request.actor)return;
    r.binding=b;
    Body body{};
    if(read(b.actor,body)&&native_join::ValidBody(body)){r.player=Rotation(body);r.playerKnown=true;}
    if(b.prop){
        Frame again{};
        const bool frame=mem::Read(b.prop+0x100,r.attachment);
        if(read(b.prop,body)&&native_join::ValidBody(body)){r.prop=Rotation(body);r.propKnown=true;}
        r.frameKnown=frame&&mem::Read(b.prop+0x100,again)&&!std::memcmp(&again,&r.attachment,sizeof again)&&
            native_join::ValidBody(again.parent.pose)&&native_join::ValidBody(again.local);
        DrawParts parts{};
        if(Parts(b.prop,parts))r.loose=SubmittedPart(parts);
        const auto mesh=MeshOf(b);r.asset=mesh.asset;r.hierarchy=mesh.hierarchy;
        if(!mem::Read(b.prop+0x1b8,r.control)||!mesh.rows)r.control=0;
    }else r.loose=DrawState::Hidden;
    r.worn=SubmittedWorn(b,costume);
    const auto live=drawing::DrawBinding(request.owner,false);
    if(!drawing::SameDrawBinding(live,b)||live.active!=b.active||live.visible!=b.visible||!Same(request.owner,mem::Seat(seat)))return;
    r.id=++h.count;
    if(!h.Edit(r.id,[&](Row& dst){dst=r;return true;}))return;
    after.store(AfterProgram,std::memory_order_release);
    controls[seat].store(r.control,std::memory_order_relaxed);
    active[seat].store(r.id,std::memory_order_release);
}
struct Pending {
    Request seats[2]{};
    Pending(){Close();}
    void Finish()const{
        const auto error=GetLastError();
        if(enabled.load(std::memory_order_relaxed)&&(seats[0].actor||seats[1].actor)){
            const auto now=GetTickCount64();
            for(unsigned i=0;i<2;++i)Sample(i,seats[i],now,ReadBoundWorld,WornPart);
        }
        SetLastError(error);
    }
};

inline void Truth(std::ostream& out,bool known,bool value){out<<(known?(value?"true":"false"):"null");}
inline void Vector(std::ostream& out,const auto& values,bool known=true){
    if(!known){out<<"null";return;}
    out<<'[';bool first=true;
    for(auto x:values){if(!first)out<<',';first=false;out<<x;}
    out<<']';
}
inline void WriteRow(std::ostream& out,const Row& r,unsigned seat){
    const auto& k=r.request.source;
    out<<"{\"row\":"<<r.id<<",\"tickMs\":"<<r.tick<<",\"stream\":"<<k.stream<<",\"seq\":"<<k.seq<<",\"sourceUs\":"<<k.us;
    if(seat)out<<",\"lower\":"<<k.lower<<",\"upper\":"<<k.upper<<",\"fraction\":"<<k.fraction;
    else if(k.selectedDraw)out<<",\"selectedDrawRow\":"<<k.selectedDraw;
    out<<",\"actorGeneration\":"<<r.binding.owner.generation<<",\"bagGeneration\":"<<r.binding.propHandle.generation
       <<",\"bagArt\":\""<<r.binding.art<<"\",\"phase\":"<<unsigned(r.request.phase)<<",\"playerBound\":";
    Vector(out,r.player,r.playerKnown);out<<",\"bagBound\":";Vector(out,r.prop,r.propKnown);
    out<<",\"relative\":";Vector(out,r.request.relative,r.request.placed);
    out<<",\"attachment\":";
    if(r.frameKnown){
        const auto& p=r.attachment.parent;
        out<<"{\"names\":";Vector(out,p.names);out<<",\"handle\":\""<<p.handle<<"\",\"parentPose\":";
        Vector(out,p.pose.v);out<<",\"localOffset\":";Vector(out,r.attachment.local.v);out<<'}';
    }else out<<"null";
    out<<",\"looseVisible\":";Truth(out,r.loose!=DrawState::Unavailable,r.loose==DrawState::Visible);
    out<<",\"wornVisible\":";Truth(out,r.worn!=DrawState::Unavailable,r.worn==DrawState::Visible);
    out<<",\"drawnModel\":"<<(r.drawn?(r.drawLoose?"\"loose\"":"\"worn\""):"null")<<",\"spinecWorldBasis\":";
    if(r.drawn){out<<'[';Vector(out,r.basis[0]);out<<',';Vector(out,r.basis[1]);out<<',';Vector(out,r.basis[2]);out<<']';}
    else out<<"null";
    const auto& p=r.program;
    bool bench=false,advance=false;
    out<<",\"bagClips\":";
    if(p.complete){
        out<<'[';
        for(unsigned i=0;i<p.count;++i){
            if(i)out<<',';
            const auto& c=p.clips[i];bench|=c.bench;advance|=c.bench&&c.advanced;
            out<<"{\"sid\":\""<<c.sid<<"\",\"namespace\":"<<c.source<<",\"frame\":"<<c.frame
               <<",\"phase\":"<<(c.count>1?c.frame/(c.count-1):0.f)<<",\"workbench\":"<<(c.bench?"true":"false")
               <<",\"advanced\":"<<(c.advanced?"true":"false")<<'}';
        }
        out<<']';
    }else out<<"null";
    out<<",\"stockWorkbenchRunning\":";
    Truth(out,p.complete&&(!bench||(advance&&r.drawn&&r.drawLoose)),advance);
    out<<'}';
}
inline void Write(std::ostream& out){
    out<<"{\"capacityPerSeat\":"<<Capacity<<",\"historyBytes\":"<<sizeof(history);
    for(unsigned i=0;i<2;++i){
        auto& h=history[i];const auto end=h.count.load();
        out<<(i?",\"observer\":{":",\"owner\":{")<<"\"total\":"<<end<<",\"busy\":"<<h.missed.load()<<",\"rows\":[";
        bool first=true;
        for(Id id=end>Capacity?end-Capacity+1:1;id<=end;++id){
            Row row{};if(!h.Copy(id,row))continue;
            if(!first)out<<',';
            first=false;WriteRow(out,row,i);
        }
        out<<"]}";
    }
    out<<'}';
}
}
