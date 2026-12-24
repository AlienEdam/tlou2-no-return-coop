#pragma once
#include "shield_observe.hpp"
#include "enemies.hpp"
#include "guest_hit_owners.hpp"
#include "retail_pins.hpp"
#include "tw_player_root_commit.hpp"

namespace standalone::motion_writes {
namespace mem=native_join::native;
using enemy_motion::Id;
using enemy_motion::Point;
inline bool WatchingBody(Id actor){
    Id rig{};
    return actor&&enemies::worldActive&&!native_join::practiceProfile&&
        mem::Read(actor+0x1c0,rig)&&enemy_motion::journal.MayWatch(rig);
}
inline std::optional<Point> PointAt(Id address){
    Point p{};
    if(address&&mem::Read(address,p)&&std::all_of(p.begin(),p.end(),[](float n){return std::isfinite(n);}))return p;
    return {};
}
struct NativeRead {
    static Id Uptime(){return GetTickCount64();}
    static Id Frame(){return enemies::WaveFrame();}
    static Id Time(){return enemy_motion::Micros(tw_movement::NowMs());}
    static std::optional<Point> Position(Id actor,bool matrix){
        tw_movement::Locator pose{};
        if(matrix?animation::TraceSkeleton(actor,pose):animation::TraceBody(actor,pose))return pose.position;
        return {};
    }
};

// This bracket has its own actor list and lifetime. The ordinary journal stops
// watching an infected at death, precisely when the first physics write can occur.
struct CorpseWrite {
    paired_corpse::Body body{};paired_corpse::Write w{};bool matrix{};
    bool Current()const{
        Id rig{};return body.scope==enemies::scopeVersion.load()&&guest_combat::Actor{{body.slot,body.generation,0},body.id}.Matches(body.body)&&
            mem::Read(body.body+0x1c0,rig)&&rig==body.rig;
    }
    bool Read(paired_corpse::Pose& p)const{
        tw_movement::Locator pose{};
        if(!(matrix?animation::TraceSkeleton(body.body,pose):animation::TraceBody(body.body,pose)))return false;
        p={pose.position,pose.rotation};return true;
    }
    CorpseWrite(Id address,bool isMatrix,const char* site,Id caller,Id input,unsigned lanes):matrix(isMatrix){
        if(!paired_corpse::journal.MayWatch(address))return;
        melee_trace::ErrorState preserve;
        Id rig=address;if(!matrix&&!mem::Read(address+0x1c0,rig))return;
        const auto b=paired_corpse::journal.Lookup(rig,GetTickCount64());
        if(!b||(!matrix&&address!=b->body))return;
        body=*b;if(!Current()||!Read(w.before))return;
        w.frame=enemies::WaveFrame();w.begin=NativeRead::Time();w.site=site;
        w.caller=caller>=mem::game&&caller-mem::game<0x4000000?caller-mem::game:0;
        w.lanes=lanes;w.inputRead=input&&lanes&&lanes<=w.input.size()&&mem::ReadBytes(input,w.input.data(),lanes*sizeof(float));
        if(const auto physics=enemies::ReadPuppetPhysics(body.body)){
            w.physicsRead=true;w.physics=physics->composite;w.motion=physics->motion;
        }
    }
    ~CorpseWrite(){
        if(!w.site)return;
        melee_trace::ErrorState preserve;
        if(w.frame!=enemies::WaveFrame()||!Current()||!Read(w.after)||!Current())return;
        w.end=NativeRead::Time();paired_corpse::journal.Writer(body,w);
    }
};
enum class Input {None,World,Local,BoundFrame,Matrix};
template<class Read=NativeRead> struct Probe {
    enemy_motion::WriterCall call{};
    Id scope{},resource{};
    bool checkParent{},traceOnly{};
    tw_player_root_commit::Parent parent{};
    bool Bound()const{
        const auto& a=call.actor;
        Id rig{},model{},asset{};
        return scope==enemies::scopeVersion.load()&&enemies::worldActive&&a.host==enemy_animation::host&&
            guest_combat::Actor{{a.handle,a.generation,0},a.host?a.hostId:a.guestId}.Matches(a.bodyAddress)&&
            mem::Read(a.bodyAddress+0x1c0,rig)&&rig==a.rigAddress&&
            mem::Read(rig+0x28,asset)&&asset==resource&&
            mem::Read(a.bodyAddress+0x1b0,model)&&model==a.model;
    }
    static bool Retired(const enemy_motion::Actor& a){
        Id actor{},rig{};unsigned gen{};
        return (mem::Read(a.handle+8,actor)&&actor!=a.bodyAddress)||
            (a.bodyAddress&&((mem::Read(a.bodyAddress+0x94,gen)&&gen!=a.generation)||
                            (mem::Read(a.bodyAddress+0x1c0,rig)&&rig!=a.rigAddress)));
    }
    static void Missing(const enemy_motion::Actor& a,Id first,Id last){
        if(a.kind==enemy_motion::Human&&shield_trace::enabled.load())++shield_trace::invalid;
        if(a.kind==enemy_motion::Human&&human_melee_trace::enabled.load(std::memory_order_relaxed)&&!Retired(a))
            human_melee_trace::journal.Lost(human_melee_trace::BindingLost,human_melee_trace::WriterEvidence,enemy_motion::TraceLife(a),0,first,last);
    }
    std::optional<Point> Position(bool matrix)const{
        if(traceOnly&&!matrix){
            const auto pose=infected_melee_frame::ReadWorldInput(call.actor.bodyAddress+0x100);
            return pose?std::optional{pose->position}:std::nullopt;
        }
        return Read::Position(call.actor.bodyAddress,matrix);
    }
    void SampleState(Id now,bool ownership){
        if(call.actor.kind!=enemy_motion::Human&&call.beginUs&&(call.site==enemy_motion::RootLocalSetter||
                call.actor.kind==static_cast<unsigned>(infected_archetype::Kind::Stalker)))
            call.setterState=enemies::SampleRootState(call.actor,now,true,ownership,call.firstFrame);
    }
    void Begin(Id receiver,Input kind,const char* label,Id returnAddress,Id input,bool deferState=false,bool overrideWrite=false){
        if(!receiver||!enemies::worldActive||native_join::practiceProfile)return;
        const bool matrix=kind==Input::Matrix;
        Id rig{};
        if(matrix){
            if(receiver<0x40)return;
            rig=receiver-0x40;
        }else if(!mem::Read(receiver+0x1c0,rig))return;
        auto a=enemy_motion::journal.WatchedRig(rig);
        if(!a.handle&&human_melee_trace::enabled.load(std::memory_order_relaxed)){
            a=enemy_motion::journal.TraceRig(rig);traceOnly=a.handle!=0;
        }
        if(!a.handle)return;
        const auto start=Read::Time();
        const auto originalBinding=a;
        const auto refuse=[&](const char* reason){
            Missing(originalBinding,start,Read::Time());
            if(!traceOnly){enemy_motion::journal.HumanWriter(a,reason);++enemy_motion::journal.writerInvalid;}
        };
        scope=enemies::scopeVersion.load();
        a.bodyAddress=mem::Resolve({a.handle,a.generation,0});
        if(!a.bodyAddress||(!matrix&&a.bodyAddress!=receiver)||
           !mem::Read(a.bodyAddress+0x1b0,a.model)||!a.model||
           !mem::Read(rig+0x28,resource)||!resource){refuse("refused: binding or rig resource");return;}
        call.actor=a;
        call.firstFrame=Read::Frame();
        if(!call.firstFrame||!Bound()){refuse("refused: frame or binding");return;}
        call.callerRva=returnAddress>=mem::game&&returnAddress-mem::game<0x4000000?returnAddress-mem::game:0;
        call.matrix=matrix;call.site=label;
        if(kind==Input::BoundFrame){
            tw_player_root_commit::Frame argument{};
            if(input&&mem::Read(input,argument)){
                const auto& v=argument.local.v;
                if(std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2])){
                    call.submitted=Point{v[0],v[1],v[2]};
                    call.submittedInWorld=tw_player_root_commit::Unparented(argument.parent);
                }
            }
        }else if(kind!=Input::None){
            call.submitted=PointAt(input);
            checkParent=kind==Input::Local;
            call.submittedInWorld=call.submitted&&(!checkParent||
                (mem::Read(a.bodyAddress+0x100,parent)&&tw_player_root_commit::Unparented(parent)));
        }
        if(!matrix&&call.callerRva==retail::motion_writer::RootLocalPoseReturn){
            call.site=enemy_motion::RootLocalSetter;
            call.navigationResult=PointAt(a.bodyAddress+0x1d60);
        }else if(matrix&&call.callerRva==retail::motion_writer::JobMatrixReturn){
            call.site=enemy_motion::JobMatrixStore;
        }else if(matrix&&call.callerRva==retail::motion_writer::ActorMatrixReturn){
            call.site=enemy_motion::ActorMatrixStore;
        }
        call.otherAtEntry=Position(!matrix);
        const auto value=Position(matrix);
        if(!value||!Bound()){refuse("refused: entry readback");return;}
        if(overrideWrite)call.humanOrigin="host stream";
        else if(a.kind==enemy_motion::Human){
            const auto now=GetTickCount64();
            if(enemy_motion::streamBody==a.bodyAddress)call.humanOrigin="host stream";
            else if(r97_melee::Owns(scope,a.guestId,now)||playback_options::Holds(a.bodyAddress,now))
                call.humanOrigin="signed action";
            else call.humanOrigin=call.callerRva?"native local":"refused: unknown caller";
        }
        call.before=*value;call.beginUs=start;
        call.pairBefore=enemy_motion::CurrentPair(a);
        if(overrideWrite||a.host)return;
        if constexpr(requires { Read::Uptime(); })SampleState(Read::Uptime(),!deferState);
        else SampleState(GetTickCount64(),!deferState);
    }
    void End(bool observationOnly=false){
        if(!call.beginUs)return;
        const auto position=Bound()?Position(call.matrix):std::nullopt;
        if(position)call.pairAfter=enemy_motion::CurrentPair(call.actor);
        call.lastFrame=Read::Frame();
        call.endUs=Read::Time();
        if(!position||!Bound()||call.lastFrame<call.firstFrame||call.endUs<call.beginUs){
            Missing(call.actor,call.beginUs,call.endUs);
            if(traceOnly)return;
            enemy_motion::journal.HumanWriter(call.actor,"refused: exit readback or binding");
            ++enemy_motion::journal.writerInvalid;return;
        }
        if(checkParent&&call.submittedInWorld){
            tw_player_root_commit::Parent again{};
            call.submittedInWorld=mem::Read(call.actor.bodyAddress+0x100,again)&&tw_player_root_commit::SameParent(parent,again);
        }
        call.after=*position;
        if(traceOnly){enemy_motion::Journal::TraceWriter(call);return;}
        if(!observationOnly)enemies::host_root::ObservedWrite(call);
        enemy_motion::journal.Writer(call);
    }
};

// Submit through the original writer, preserving the ABI and all non-spatial
// fields of its argument. An attaching BoundFrame belongs to stock immediately.
inline constexpr std::array HostWriters{root_write::Writer::HostFrame,root_write::Writer::HostWorldPose,
    root_write::Writer::HostLocalPose,root_write::Writer::HostWorldRotation,root_write::Writer::HostLocalRotation,
    root_write::Writer::HostWorldPosition,root_write::Writer::HostLocalPosition};
struct HostArgument {
    alignas(16) tw_player_root_commit::Frame frame{};
    alignas(16) enemies::RootPose spatial{};
    alignas(16) std::array<float,4> lane{};
};
template<unsigned I,class Observe>
const void* PrepareHostArgument(HostArgument& out,const void* input,const enemies::RootPose& pose,Id actor,Observe observe){
    constexpr auto writer=HostWriters[I];
    if(!input||!root_write::Pose(writer,nr_enemy::pose::Finite(pose)&&std::isfinite(pose.position[3]),actor))return nullptr;
    const auto address=reinterpret_cast<Id>(input);
    if constexpr(I==0){
        if(!mem::Read(address,out.frame)||!tw_player_root_commit::Unparented(out.frame.parent)||
           !root_write::Pose(writer,std::isfinite(out.frame.local.v[3]),actor))return nullptr;
        std::copy_n(pose.position.begin(),3,out.frame.local.v.begin());
        std::copy(pose.rotation.begin(),pose.rotation.end(),out.frame.local.v.begin()+4);
        return &out.frame;
    }else if constexpr(I<=2){
        if(!mem::Read(address,out.spatial)||!root_write::Pose(writer,std::isfinite(out.spatial.position[3]),actor))return nullptr;
        observe(out.spatial);
        std::copy_n(pose.position.begin(),3,out.spatial.position.begin());
        out.spatial.rotation=pose.rotation;
        return &out.spatial;
    }else{
        if(!mem::Read(address,out.lane))return nullptr;
        if constexpr(I<=4)out.lane=pose.rotation;
        else{
            if(!root_write::Pose(writer,std::isfinite(out.lane[3]),actor))return nullptr;
            std::copy_n(pose.position.begin(),3,out.lane.begin());
        }
        return out.lane.data();
    }
}
// The hook index determines both space and readable extent. A parented
// BoundFrame supplies a local value, never a measured world transform.
template<unsigned I> rescue_alignment::Row Argument(Id value){
    static_assert(I<7);
    rescue_alignment::Row row;row.detail=I;
    if constexpr(I==2||I==4||I==6)row.flags|=rescue_alignment::Local;
    if(!value)return row;
    if constexpr(I==0){
        tw_player_root_commit::Frame frame{};
        if(mem::Read(value,frame)){
            if(!tw_player_root_commit::Unparented(frame.parent))row.flags|=rescue_alignment::Local;
            row.Pose(frame.local.v.data(),frame.local.v.data()+4);
        }
    }else if constexpr(I<=2){
        r97_roots::Pose p{};if(mem::Read(value,p))row.Pose(p);
    }else if constexpr(I<=4){
        std::array<float,4> q{};if(mem::Read(value,q))row.Pose(nullptr,q.data());
    }else{
        std::array<float,3> p{};if(mem::Read(value,p))row.Pose(p.data(),nullptr);
    }
    return row;
}
template<unsigned I,class Stock> Id TraceSetter(const char* name,Id actor,Id caller,Id asked,Id actual,Stock stock){
    if(!rescue_alignment::journal.Match(actor))return stock();
    const auto incoming=GetLastError();
    rescue_alignment::Operation op(name,actor,caller-mem::game);
    auto arg=Argument<I>(asked);
    op.Emit("asked",arg);
    op.Emit("issued",asked==actual?arg:Argument<I>(actual));
    SetLastError(incoming);
    const auto result=stock();
    rescue_alignment::ErrorGuard preserve;
    op.Emit("finished");
    if(rescue_alignment::journal.Match(actor)&&op.ticket.binding==rescue_alignment::journal.binding){
        const auto out=Argument<0>(actor+0x100);
        if(out.flags&rescue_alignment::Full)op.Emit("readback",out);
    }
    return result;
}
template<unsigned I,class Stock> bool HostTransform(Id actor,const void* input,Id caller,Stock stock,Id& result){
    namespace hr=enemies::host_root;
    if(!hr::Enabled()||!input)return false;
    Id rig{};hr::Body body{};hr::Map map{};
    if(!mem::Read(actor+0x1c0,rig)||!hr::ForRig(rig,body,map)||map.actor!=actor)return false;
    const auto saved=GetLastError();DWORD after=saved;
    const bool wrote=hr::Drive(body,map,host_motion::Site::Setter,GetTickCount64(),
        [&](const auto& pose,const auto& current){
            HostArgument prepared{};
            const auto selected=PrepareHostArgument<I>(prepared,input,pose,actor,[&](const auto& original){hr::Proposal(body,original);});
            Probe<> probe;
            if(selected)probe.Begin(actor,Input::None,"host transform override",caller,0,false,true);
            probe.call.disposition="host body setter";probe.call.replaced=true;
            if(!selected||!current()||!root_write::Current(HostWriters[I],mem::Resolve({map.handle,map.generation,0})==actor,actor))return false;
            SetLastError(saved);
            result=TraceSetter<I>("host override",actor,caller,reinterpret_cast<Id>(input),reinterpret_cast<Id>(selected),
                [&]{return stock(actor,selected);});
            after=GetLastError();probe.End(true);return true;
        });
    SetLastError(wrote?after:saved);(void)caller;return wrote;
}
using MatrixCommit=void(__fastcall*)(Id,Id,bool);
inline MatrixCommit stockMatrix{};
template<class Read=NativeRead,class Stock>
inline Id AroundBody(Id actor,Input input,const char* label,Id caller,Id value,Stock&& stock){
    const auto error=GetLastError();
    if(!WatchingBody(actor)){SetLastError(error);return stock();}
    Probe<Read> probe;
    probe.Begin(actor,input,label,caller,value);
    SetLastError(error);const auto result=stock();const auto after=GetLastError();
    probe.End();SetLastError(after);return result;
}
template<class Read=NativeRead,class Stock>
inline void AroundMatrix(Id destination,Id source,bool invalidate,Id caller,Stock&& stock){
    namespace hr=enemies::host_root;
    if(destination>=0x40 && source && hr::Enabled()){
        hr::Body body{};hr::Map map{};
        const auto saved=GetLastError();DWORD after=saved;
        if(hr::ForRig(destination-0x40,body,map)&&hr::Drive(body,map,host_motion::Site::Matrix,GetTickCount64(),
                [&](const auto& pose,const auto& current){
            alignas(16) player_math::Matrix matrix{};player_math::Affine local{};Id rig{};
            if(!mem::Read(source,matrix)||!root_write::Pose(root_write::Writer::EnemyRig,player_math::DecomposeAffine(matrix,local),map.actor))return false;
            local.rigid={pose.position,pose.rotation};
            matrix=player_math::MatrixFromAffine(local);
            Probe<Read> probe;
            probe.Begin(destination,Input::Matrix,"host matrix override",caller,reinterpret_cast<Id>(&matrix)+0x30,false,true);
            probe.call.disposition="host rig matrix";probe.call.replaced=true;
            if(!root_write::Pose(root_write::Writer::EnemyRig,animation::ValidRoot(matrix)&&player_math::UsableRigRoot(matrix),map.actor)||!current()||
               !root_write::Current(root_write::Writer::EnemyRig,mem::Resolve({map.handle,map.generation,0})==map.actor&&
                   mem::Read(map.actor+0x1c0,rig)&&rig==destination-0x40,map.actor))return false;
            shield_trace::Call call(map.actor,7,reinterpret_cast<BYTE*>(&matrix)+0x30);
            SetLastError(saved);stock(destination,reinterpret_cast<Id>(&matrix),invalidate);after=GetLastError();call.End();
            probe.End(true);return true;
        })){SetLastError(after);return;}
        SetLastError(saved);
    }
    if(destination<0x40||!enemy_motion::journal.MayWatch(destination-0x40)){
        stock(destination,source,invalidate);return;
    }
    const auto error=GetLastError();
    Probe<Read> probe;
    probe.Begin(destination,Input::Matrix,"frame group matrix commit",caller,source?source+0x30:0);
    shield_trace::Call call(probe.call.beginUs?probe.call.actor.bodyAddress:0,7,reinterpret_cast<void*>(source?source+0x30:0));
    SetLastError(error);stock(destination,source,invalidate);const auto after=GetLastError();call.End();
    probe.End();SetLastError(after);
}
inline void __fastcall Publish(Id destination,Id source,bool invalidate){
    const auto caller=reinterpret_cast<Id>(_ReturnAddress());
    CorpseWrite witness(destination>=0x40?destination-0x40:0,true,"rig matrix commit",caller,source,16);
    partner_input::Context trace{};
    if(destination>=0x40&&destination-0x40==partner_input::fastRig.load(std::memory_order_relaxed)){
        trace=partner_input::Current();
        Id rig{};
        if(!trace.life.actor||!mem::Read(trace.life.actor+0x1c0,rig)||!rig||rig!=destination-0x40)trace={};
        partner_input::Native(trace,partner_input::Stage::RigInput,reinterpret_cast<void*>(source),16);
    }
    const auto body=rescue_alignment::journal.Match(destination-0x40,true);
    rescue_alignment::Operation op("rig commit",body,caller-mem::game);
    auto observe=[&](const char* event,Id at){
        rescue_alignment::ErrorGuard preserve;
        Id rig{};player_math::Matrix matrix{};player_math::Affine local{};
        if(at&&mem::Read(body+0x1c0,rig)&&rig==destination-0x40&&
           mem::Read(at,matrix)&&player_math::DecomposeAffine(matrix,local))
            op.Pose(event,local.rigid);
    };
    if(body)observe("asked",source);
    AroundMatrix(destination,source,invalidate,caller,[&](Id dest,Id actual,bool dirty){
        if(body)observe("issued",actual);
        stockMatrix(dest,actual,dirty);
        if(body)op.Emit("finished");
    });
    if(body)observe("readback",destination);
    partner_input::Native(trace,partner_input::Stage::RigOutput,reinterpret_cast<void*>(destination),16);
}
}
