#pragma once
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
    return actor&&enemies::worldActive&&!enemy_animation::host&&!native_join::practiceProfile&&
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

enum class Input {None,World,Local,BoundFrame,Matrix};
template<class Read=NativeRead> struct Probe {
    enemy_motion::WriterCall call{};
    Id scope{},resource{};
    bool checkParent{};
    tw_player_root_commit::Parent parent{};
    bool Bound()const{
        const auto& a=call.actor;
        Id rig{},model{},asset{};
        return scope==enemies::scopeVersion.load()&&enemies::worldActive&&!enemy_animation::host&&
            guest_combat::Actor{{a.handle,a.generation,0},a.guestId}.Matches(a.bodyAddress)&&
            mem::Read(a.bodyAddress+0x1c0,rig)&&rig==a.rigAddress&&
            mem::Read(rig+0x28,asset)&&asset==resource&&
            mem::Read(a.bodyAddress+0x1b0,model)&&model==a.model;
    }
    void SampleState(Id now,bool ownership){
        if(call.actor.kind!=enemy_motion::Human&&call.beginUs&&(call.site==enemy_motion::RootLocalSetter||
                call.actor.kind==static_cast<unsigned>(infected_archetype::Kind::Stalker)))
            call.setterState=enemies::SampleRootState(call.actor,now,true,ownership,call.firstFrame);
    }
    void Begin(Id receiver,Input kind,const char* label,Id returnAddress,Id input,bool deferState=false){
        if(!receiver||!enemies::worldActive||enemy_animation::host||native_join::practiceProfile)return;
        const bool matrix=kind==Input::Matrix;
        Id rig{};
        if(matrix){
            if(receiver<0x40)return;
            rig=receiver-0x40;
        }else if(!mem::Read(receiver+0x1c0,rig))return;
        auto a=enemy_motion::journal.WatchedRig(rig);
        if(!a.handle)return;
        const auto refuse=[&](const char* reason){enemy_motion::journal.HumanWriter(a,reason);++enemy_motion::journal.writerInvalid;};
        const auto start=Read::Time();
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
        call.otherAtEntry=Read::Position(a.bodyAddress,!matrix);
        const auto value=Read::Position(a.bodyAddress,matrix);
        if(!value||!Bound()){refuse("refused: entry readback");return;}
        if(a.kind==enemy_motion::Human){
            const auto now=GetTickCount64();
            if(enemy_motion::streamBody==a.bodyAddress)call.humanOrigin="host stream";
            else if(r97_melee::Owns(scope,a.guestId,now)||playback_options::Holds(a.bodyAddress,now))
                call.humanOrigin="signed action";
            else call.humanOrigin=call.callerRva?"native local":"refused: unknown caller";
        }
        call.before=*value;call.beginUs=start;
        if constexpr(requires { Read::Uptime(); })SampleState(Read::Uptime(),!deferState);
        else SampleState(GetTickCount64(),!deferState);
    }
    void End(){
        if(!call.beginUs)return;
        const auto position=Bound()?Read::Position(call.actor.bodyAddress,call.matrix):std::nullopt;
        call.lastFrame=Read::Frame();
        call.endUs=Read::Time();
        if(!position||!Bound()||call.lastFrame<call.firstFrame||call.endUs<call.beginUs){
            enemy_motion::journal.HumanWriter(call.actor,"refused: exit readback or binding");
            ++enemy_motion::journal.writerInvalid;return;
        }
        if(checkParent&&call.submittedInWorld){
            tw_player_root_commit::Parent again{};
            call.submittedInWorld=mem::Read(call.actor.bodyAddress+0x100,again)&&tw_player_root_commit::SameParent(parent,again);
        }
        call.after=*position;
        enemies::host_root::ObservedWrite(call);
        enemy_motion::journal.Writer(call);
    }
};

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
    if(destination<0x40||!enemy_motion::journal.MayWatch(destination-0x40)){
        stock(destination,source,invalidate);return;
    }
    const auto error=GetLastError();
    Probe<Read> probe;
    probe.Begin(destination,Input::Matrix,"frame group matrix commit",caller,source?source+0x30:0);
    SetLastError(error);stock(destination,source,invalidate);const auto after=GetLastError();
    probe.End();SetLastError(after);
}
inline void __fastcall Publish(Id destination,Id source,bool invalidate){
    AroundMatrix(destination,source,invalidate,reinterpret_cast<Id>(_ReturnAddress()),stockMatrix);
}
}
