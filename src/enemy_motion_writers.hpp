#pragma once
#include "enemies.hpp"
#include "guest_hit_owners.hpp"
#include "retail_pins.hpp"

namespace standalone::motion_writes {
namespace mem=native_join::native;
using enemy_motion::Id;
using enemy_motion::Point;
inline std::optional<Point> PointAt(Id address){
    Point p{};
    if(address&&mem::Read(address,p)&&std::all_of(p.begin(),p.end(),[](float n){return std::isfinite(n);}))return p;
    return {};
}
struct NativeRead {
    static Id Frame(){return enemies::WaveFrame();}
    static Id Time(){return enemy_motion::Micros(tw_movement::NowMs());}
    static std::optional<Point> Position(Id actor,bool matrix){
        tw_movement::Locator pose{};
        if(matrix?animation::TraceSkeleton(actor,pose):animation::TraceBody(actor,pose))return pose.position;
        return {};
    }
};

template<class Read=NativeRead> struct Probe {
    enemy_motion::WriterCall call{};
    Id scope{},resource{};
    bool Bound()const{
        const auto& a=call.actor;
        Id rig{},model{},asset{};
        return scope==enemies::scopeVersion.load()&&enemies::worldActive&&!enemy_animation::host&&
            guest_combat::Actor{{a.handle,a.generation,0},a.guestId}.Matches(a.bodyAddress)&&
            mem::Read(a.bodyAddress+0x1c0,rig)&&rig==a.rigAddress&&
            mem::Read(rig+0x28,asset)&&asset==resource&&
            mem::Read(a.bodyAddress+0x1b0,model)&&model==a.model;
    }
    void Begin(Id receiver,bool matrix,const char* label,Id returnAddress,Id input){
        if(!receiver||!enemies::worldActive||enemy_animation::host||native_join::practiceProfile)return;
        Id rig{};
        if(matrix){
            if(receiver<0x40)return;
            rig=receiver-0x40;
        }else if(!mem::Read(receiver+0x1c0,rig))return;
        auto a=enemy_motion::journal.WatchedRig(rig);
        if(!a.handle)return;
        const auto start=Read::Time();
        scope=enemies::scopeVersion.load();
        a.bodyAddress=mem::Resolve({a.handle,a.generation,0});
        if(!a.bodyAddress||(!matrix&&a.bodyAddress!=receiver)||
           !mem::Read(a.bodyAddress+0x1b0,a.model)||!a.model||
           !mem::Read(rig+0x28,resource)||!resource){++enemy_motion::journal.writerInvalid;return;}
        call.actor=a;
        call.firstFrame=Read::Frame();
        if(!call.firstFrame||!Bound()){++enemy_motion::journal.writerInvalid;return;}
        call.callerRva=returnAddress>=mem::game&&returnAddress-mem::game<0x4000000?returnAddress-mem::game:0;
        call.matrix=matrix;call.site=label;
        call.submitted=PointAt(input);
        if(!matrix&&call.callerRva==retail::motion_writer::RootLocalPoseReturn){
            call.site="UpdateRootLocator local pose";
            call.navigationResult=PointAt(a.bodyAddress+0x1d60);
        }else if(matrix&&call.callerRva==retail::motion_writer::JobMatrixReturn){
            call.site="animation job 0x40 matrix commit";
        }
        call.otherAtEntry=Read::Position(a.bodyAddress,!matrix);
        const auto value=Read::Position(a.bodyAddress,matrix);
        if(!value||!Bound()){++enemy_motion::journal.writerInvalid;return;}
        call.before=*value;call.beginUs=start;
    }
    void End(){
        if(!call.beginUs)return;
        const auto position=Bound()?Read::Position(call.actor.bodyAddress,call.matrix):std::nullopt;
        call.lastFrame=Read::Frame();
        call.endUs=Read::Time();
        if(!position||!Bound()||call.lastFrame<call.firstFrame||call.endUs<call.beginUs){
            ++enemy_motion::journal.writerInvalid;return;
        }
        call.after=*position;
        enemy_motion::journal.Writer(call);
    }
};

using MatrixCommit=void(__fastcall*)(Id,Id,bool);
inline MatrixCommit stockMatrix{};
inline void __fastcall Publish(Id destination,Id source,bool invalidate){
    if(destination<0x40||!enemy_motion::journal.MayWatch(destination-0x40)){
        stockMatrix(destination,source,invalidate);return;
    }
    const auto error=GetLastError();
    Probe probe;
    probe.Begin(destination,true,"frame group matrix commit",reinterpret_cast<Id>(_ReturnAddress()),source?source+0x30:0);
    SetLastError(error);stockMatrix(destination,source,invalidate);const auto after=GetLastError();
    probe.End();SetLastError(after);
}
}
